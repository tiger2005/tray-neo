#pragma once
#include "MetricHistory.h"
#include <iphlpapi.h>
#include <fstream>
#include <string>
#include <map>

#pragma comment(lib, "iphlpapi.lib")

namespace network
{
    struct Adapter
    {
        DWORD index;
        std::wstring name;
        DWORD received, sent;
        bool up;
    };

    struct Settings
    {
        bool automatic{true}, all{}, showAll{};
        std::wstring name, hidden;
    };

    struct Selection
    {
        std::vector<DWORD> indices;
        std::wstring name; // empty for the combined selection
        bool operator==(const Selection& other) const
        { return indices == other.indices && name == other.name; }
    };

    inline std::wstring Wide(const char* text, UINT page)
    {
        const int length = MultiByteToWideChar(page, 0, text, -1, nullptr, 0);
        if (!length) return {};
        std::wstring result(length, 0);
        MultiByteToWideChar(page, 0, text, -1, &result[0], length);
        result.pop_back();
        return result;
    }

    inline std::wstring ConfigPath(std::wstring directory)
    {
        while (!directory.empty() && (directory.back() == L'\\' || directory.back() == L'/'))
            directory.pop_back();
        const auto slash = directory.find_last_of(L"/\\");
        if (slash == std::wstring::npos || _wcsicmp(directory.c_str()+slash+1, L"plugins")) return {};
        return directory.substr(0, slash+1) + L"config.ini";
    }

    // TrafficMonitor stores this INI as UTF-8. Keep only the five connection
    // fields and retain the last good snapshot during a partial rewrite.
    inline bool ReadSettings(std::istream& stream, Settings& out)
    {
        Settings next;
        bool connection = false, general = false, haveName = false, haveMode = false;
        auto trim = [](const std::string& str) {
            const auto first = str.find_first_not_of(" \t\r");
            return first == std::string::npos ? std::string() :
                   str.substr(first, str.find_last_not_of(" \t\r") - first + 1);
        };
        std::string line;
        while (std::getline(stream, line))
        {
            if (line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);
            line = trim(line);
            if (line.empty()) continue;
            if (line.front() == '[')
            {
                connection = line == "[connection]";
                general = line == "[general]";
                continue;
            }
            if (!connection && !general) continue;
            const auto split = line.find('=');
            if (split == std::string::npos) continue;
            const auto key = trim(line.substr(0, split)), value = trim(line.substr(split+1));
            const bool enabled = value == "1" || !_stricmp(value.c_str(), "true");
            if (general)
            {
                if (key == "show_all_interface") next.showAll = enabled;
                if (key == "connections_hide") next.hidden = Wide(value.c_str(), CP_UTF8);
            }
            if (connection)
            {
                if (key == "auto_select") { next.automatic = enabled; haveMode = true; }
                if (key == "select_all") next.all = enabled;
                if (key == "connection_name") { next.name = Wide(value.c_str(), CP_UTF8); haveName = true; }
            }
        }
        if (!haveMode || (!haveName && !next.all)) return false;
        out = std::move(next);
        return true;
    }

    // Match the host's IP Helper table and the adapter list used by its menu.
    inline std::vector<Adapter> ReadAdapters(const Settings& settings)
    {
        ULONG size = 16384;
        std::vector<BYTE> buffer(size);
        std::vector<DWORD> visible;
        if (!settings.showAll)
        {
            auto adapters = reinterpret_cast<IP_ADAPTER_INFO*>(buffer.data());
            DWORD err = GetAdaptersInfo(adapters, &size);
            if (err == ERROR_BUFFER_OVERFLOW)
            {
                buffer.resize(size);
                adapters = reinterpret_cast<IP_ADAPTER_INFO*>(buffer.data());
                err = GetAdaptersInfo(adapters, &size);
            }
            if (err != NO_ERROR) return {};
            for (auto a = adapters; a; a = a->Next)
            {
                const auto name = Wide(a->Description, CP_ACP);
                if (settings.hidden.find(L"\"" + name + L"\"") == std::wstring::npos)
                    visible.push_back(a->Index);
            }
        }
        size = static_cast<ULONG>(buffer.size());
        auto table = reinterpret_cast<MIB_IFTABLE*>(buffer.data());
        DWORD err = GetIfTable(table, &size, FALSE);
        if (err == ERROR_INSUFFICIENT_BUFFER)
        {
            buffer.resize(size);
            table = reinterpret_cast<MIB_IFTABLE*>(buffer.data());
            err = GetIfTable(table, &size, FALSE);
        }
        if (err != NO_ERROR) return {};
        std::vector<Adapter> rows;
        for (DWORD i = 0; i < table->dwNumEntries; ++i)
        {
            const auto& row = table->table[i];
            if (!settings.showAll && std::find(visible.begin(), visible.end(), row.dwIndex) == visible.end()) continue;
            const std::string name(reinterpret_cast<const char*>(row.bDescr),
                                   (std::min)(row.dwDescrLen, DWORD(sizeof(row.bDescr))));
            rows.push_back({row.dwIndex, Wide(name.c_str(), CP_ACP), row.dwInOctets, row.dwOutOctets,
                            row.dwOperStatus == IF_OPER_STATUS_OPERATIONAL});
        }
        return rows;
    }

    class HostNetwork
    {
    public:
        Selection Read(const std::wstring& path, const metrics::NetworkLoad& host)
        {
            WIN32_FILE_ATTRIBUTE_DATA info{};
            if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &info) &&
                (path != m_path || CompareFileTime(&info.ftLastWriteTime, &m_written)))
            {
                std::ifstream file(path.c_str(), std::ios::binary);
                Settings next;
                if (file && ReadSettings(file, next))
                {
                    if (next.all != m_settings.all || next.automatic != m_settings.automatic ||
                        next.name != m_settings.name || next.showAll != m_settings.showAll ||
                        next.hidden != m_settings.hidden || path != m_path)
                        Reset(next);
                    m_path = path;
                    m_written = info.ftLastWriteTime;
                }
            }
            if (m_path != path || path.empty()) return {};
            return Choose(ReadAdapters(m_settings), host, GetTickCount64());
        }

        void Reset(const Settings& settings)
        {
            m_settings = settings;
            m_last.clear();
            m_index = m_candidate = Unknown;
            m_time = 0;
        }

        Selection Choose(const std::vector<Adapter>& rows, const metrics::NetworkLoad& host, ULONGLONG now)
        {
            if (rows.empty()) return {};
            const Adapter* named = nullptr;
            const Adapter* busiest = nullptr;
            std::map<DWORD, metrics::NetworkLoad> current;
            Selection all;
            for (const auto& a : rows)
            {
                if (a.name == m_settings.name) named = &a;
                if (a.up && (!busiest || a.received + a.sent > busiest->received + busiest->sent)) busiest = &a;
                current[a.index] = {double(a.received), double(a.sent)};
                current[0][0] += a.received;
                current[0][1] += a.sent;
                all.indices.push_back(a.index);
            }
            if (!current.count(m_index) || (m_index == 0 && m_settings.showAll))
            {
                m_index = Unknown;
                if (m_settings.all && !m_settings.showAll) m_index = 0;
                else if (named && (!m_settings.automatic || named->up)) m_index = named->index;
                else if (busiest && m_settings.automatic) m_index = busiest->index;
                m_candidate = Unknown;
            }
            // The SDK only exposes rates. Auto-selection and "select all"
            // can change in memory before the host saves config.ini. Require
            // two distinct matching intervals before correcting a stale choice.
            if (now > m_time && now-m_time <= metrics::MaxGap * 1000 && host[0]+host[1] > 0)
            {
                const double seconds = (now-m_time)/1000.;
                double best = .10, runnerUp = 1., active = 1.;
                DWORD choice = Unknown;
                for (const auto& item : current)
                {
                    if (!item.first && (m_settings.showAll || rows.size() == 1)) continue;
                    if (item.first && !m_settings.automatic && item.first != m_index) continue;
                    const auto old = m_last.find(item.first);
                    if (old == m_last.end()) continue;
                    const double rx = (item.second[0]-old->second[0])/seconds;
                    const double tx = (item.second[1]-old->second[1])/seconds;
                    if (rx < 0 || tx < 0) continue;
                    const double error = (std::abs(host[0]-rx) + std::abs(host[1]-tx))/(host[0]+host[1]);
                    if (item.first == m_index) active = error;
                    if (error < best) { if (choice != Unknown) runnerUp = best; best = error; choice = item.first; }
                    else if (error < runnerUp) runnerUp = error;
                }
                if (choice != Unknown && choice != m_index && active > .20 && runnerUp > best+.10)
                {
                    if (m_candidate == choice) m_index = choice;
                    m_candidate = choice;
                }
                else m_candidate = Unknown;
            }
            else m_candidate = Unknown;
            m_last = std::move(current);
            m_time = now;
            if (m_index == 0) return all;
            for (const auto& a : rows)
                if (a.index == m_index) return {{a.index}, a.name};
            return {};
        }

    private:
        static constexpr DWORD Unknown = MAXDWORD;
        Settings m_settings;
        FILETIME m_written{};
        std::wstring m_path;
        std::map<DWORD, metrics::NetworkLoad> m_last;
        ULONGLONG m_time{};
        DWORD m_index{Unknown}, m_candidate{Unknown};
    };
}
