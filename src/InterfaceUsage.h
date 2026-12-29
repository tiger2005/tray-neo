#pragma once
// Used only by the native reader. Receive byte-count events in memory, keep
// local interface addresses and per-PID totals, and never create a trace file.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <evntrace.h>
#include <evntcons.h>
#include "NetworkCounters.h"
#include <algorithm>
#include <array>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "iphlpapi.lib")

namespace network
{
    struct LocalAddress
    {
        DWORD index;
        size_t size;
        std::array<BYTE, 16> bytes;
    };

    inline std::vector<LocalAddress> LocalAddresses()
    {
        std::vector<LocalAddress> result;
        MIB_UNICASTIPADDRESS_TABLE* table{};
        if (GetUnicastIpAddressTable(AF_UNSPEC, &table) != NO_ERROR) return result;
        for (ULONG i = 0; i < table->NumEntries; ++i)
        {
            const auto& row = table->Table[i];
            const bool ipv4 = row.Address.si_family == AF_INET;
            LocalAddress local{row.InterfaceIndex, ipv4 ? 4u : 16u, {}};
            if (ipv4) memcpy(local.bytes.data(), &row.Address.Ipv4.sin_addr, 4);
            else memcpy(local.bytes.data(), &row.Address.Ipv6.sin6_addr, 16);
            result.push_back(local);
        }
        FreeMibTable(table);
        return result;
    }

    // Ignore loopback, traffic between two local addresses and ambiguous
    // address assignments. Only an address owned by one adapter is useful.
    inline DWORD LocalInterface(const std::vector<LocalAddress>& local, size_t size,
                                const BYTE* first, const BYTE* second)
    {
        DWORD index = 0;
        for (const auto& a : local)
        {
            if (a.size != size) continue;
            const bool left = memcmp(a.bytes.data(), first, size) == 0;
            const bool right = memcmp(a.bytes.data(), second, size) == 0;
            if (left && right) return 0;
            if (!left && !right) continue;
            if (index) return 0;
            index = a.index;
        }
        return index;
    }

    class InterfaceUsage
    {
    public:
        InterfaceUsage() = default;
        InterfaceUsage(const InterfaceUsage&) = delete;
        InterfaceUsage& operator=(const InterfaceUsage&) = delete;
        ~InterfaceUsage() { Stop(); }

        DWORD Start()
        {
            static const GUID provider{0x7dd42a49,0x5329,0x4832,{0x8d,0xfd,0x43,0xd9,0x79,0x15,0x3a,0x88}};
            auto& p = m_props.session;
            p.Wnode.BufferSize = sizeof(m_props);
            p.Wnode.Flags = WNODE_FLAG_TRACED_GUID;
            p.Wnode.ClientContext = 1;
            p.BufferSize = 32;
            p.MinimumBuffers = 4;
            p.MaximumBuffers = 16;
            p.LogFileMode = EVENT_TRACE_REAL_TIME_MODE | EVENT_TRACE_NO_PER_PROCESSOR_BUFFERING;
            p.FlushTimer = 1;
            p.LoggerNameOffset = offsetof(Properties, name);
            wchar_t name[80];
            swprintf_s(name, L"TrayNeo.AdapterUsage.%lu", GetCurrentProcessId());
            TRACEHANDLE session{};
            DWORD err = StartTraceW(&session, name, &p);
            if (err) return err;
            m_session = session;
            // Restrict the manifest provider to TCP and UDP byte counts for
            // IPv4 and IPv6. No connect, disconnect, DNS or payload events.
            struct Filter { BOOLEAN include; BYTE reserved; USHORT count; USHORT ids[8]; };
            Filter filter{TRUE, 0, 8, {10,11,26,27,42,43,58,59}};
            EVENT_FILTER_DESCRIPTOR descriptor{reinterpret_cast<ULONGLONG>(&filter),
                                               sizeof(filter), EVENT_FILTER_TYPE_EVENT_ID};
            ENABLE_TRACE_PARAMETERS enable{};
            enable.Version = ENABLE_TRACE_PARAMETERS_VERSION_2;
            enable.EnableFilterDesc = &descriptor;
            enable.FilterDescCount = 1;
            err = EnableTraceEx2(m_session, &provider, EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                                 TRACE_LEVEL_INFORMATION, 0, 0, 0, &enable);
            if (err) { Stop(); return err; }
            EVENT_TRACE_LOGFILEW file{};
            file.LoggerName = name;
            file.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD;
            file.Context = this;
            file.EventRecordCallback = &Record;
            file.BufferCallback = &Buffer;
            m_buffer = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            if (!m_buffer) { err = GetLastError(); Stop(); return err; }
            m_consumer = OpenTraceW(&file);
            if (m_consumer == INVALID_PROCESSTRACE_HANDLE)
            {
                err = GetLastError();
                Stop();
                return err;
            }
            m_worker = std::thread([this] { ProcessTrace(&m_consumer, 1, nullptr, nullptr); });
            return ERROR_SUCCESS;
        }

        void Stop()
        {
            if (m_session)
            {
                ControlTraceW(m_session, nullptr, &m_props.session, EVENT_TRACE_CONTROL_STOP);
                m_session = 0;
            }
            if (m_consumer != INVALID_PROCESSTRACE_HANDLE) CloseTrace(m_consumer);
            if (m_worker.joinable()) m_worker.join();
            m_consumer = INVALID_PROCESSTRACE_HANDLE;
            if (m_buffer) CloseHandle(m_buffer);
            m_buffer = nullptr;
        }

        using Totals = std::unordered_map<DWORD, Bytes>;
        bool Take(std::vector<DWORD> selected, Totals& result)
        {
            if (!m_session) return false;
            auto addresses = LocalAddresses();
            ResetEvent(m_buffer);
            if (ControlTraceW(m_session, nullptr, &m_props.session, EVENT_TRACE_CONTROL_FLUSH) != ERROR_SUCCESS)
                return false;
            WaitForSingleObject(m_buffer, 12);
            std::lock_guard<std::mutex> lock(m_mutex);
            const bool unchanged = m_selected == selected;
            m_local.swap(addresses);
            m_selected.swap(selected);
            const bool available = std::any_of(m_local.begin(), m_local.end(), [this](const LocalAddress& a) {
                return Includes(a.index);
            });
            if (unchanged && available) result.swap(m_totals);
            m_totals.clear();
            return available;
        }

    private:
        struct Properties { EVENT_TRACE_PROPERTIES session; wchar_t name[128]; };
        Properties m_props{};
        TRACEHANDLE m_session{}, m_consumer{INVALID_PROCESSTRACE_HANDLE};
        HANDLE m_buffer{};
        std::thread m_worker;
        std::mutex m_mutex;
        std::vector<LocalAddress> m_local;
        std::vector<DWORD> m_selected;
        Totals m_totals;

        bool Includes(DWORD index) const
        {
            return index && std::find(m_selected.begin(), m_selected.end(), index) != m_selected.end();
        }

        static ULONG WINAPI Buffer(EVENT_TRACE_LOGFILEW* file)
        {
            SetEvent(static_cast<InterfaceUsage*>(file->Context)->m_buffer);
            return TRUE;
        }

        static void WINAPI Record(EVENT_RECORD* event)
        {
            const auto& meta = event->EventHeader.EventDescriptor;
            const bool sent = meta.Id == 10 || meta.Id == 26 || meta.Id == 42 || meta.Id == 58;
            if (!sent && meta.Id != 11 && meta.Id != 27 && meta.Id != 43 && meta.Id != 59) return;
            const size_t size = (meta.Id & 16) ? 16 : 4;
            if (meta.Version != 0 || !event->UserData || event->UserDataLength < 8 + 2*size) return;
            const auto data = static_cast<const BYTE*>(event->UserData);
            DWORD pid, bytes;
            memcpy(&pid, data, 4);
            memcpy(&bytes, data + 4, 4);
            if (!pid || !bytes) return;
            auto& self = *static_cast<InterfaceUsage*>(event->UserContext);
            try
            {
                std::lock_guard<std::mutex> lock(self.m_mutex);
                if (!self.Includes(LocalInterface(self.m_local, size, data + 8, data + 8 + size))) return;
                auto& totals = self.m_totals[pid];
                (sent ? totals.sent : totals.received) += bytes;
            }
            catch (...) {} // never unwind through the OS callback
        }
    };
}
