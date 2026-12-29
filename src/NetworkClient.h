#pragma once
#include "AppUsage.h"
#include "NetworkCounters.h"
#include "HostNetwork.h"

namespace network
{
    inline bool Native()
    {
        static const bool available = [] {
            Bytes bytes{};
            return Read(GetCurrentProcess(), bytes);
        }();
        return available;
    }

    // Owned by the single sampler worker. No timer, named pipe or shared
    // global object. Requests and replies are both bounded by the worker.
    class Client
    {
    public:
        Client() = default;
        Client(const Client&) = delete;
        Client& operator=(const Client&) = delete;
        ~Client() { Stop(); }
        usage::Status Collect(usage::Processes& data, const usage::Processes& previous,
                              const Selection& selection)
        {
            using usage::Status;
            const bool scoped = !selection.indices.empty();
            if (!scoped && Native()) return Status::Ready;
            if (data.empty() || selection.indices.size() > MaxAdapters) return Status::Unavailable;
            const bool start = !m_child;
            if (GetTickCount64() < m_retry || (start && !Launch()))
            {
                if (GetTickCount64() >= m_retry) Fail();
                return m_missing ? Status::MissingReader : Status::Unavailable;
            }
            m_batch->adapterCount = DWORD(selection.indices.size());
            std::copy(selection.indices.begin(), selection.indices.end(), m_batch->adapters);
            DWORD count = 0;
            for (const auto& entry : data)
            {
                if (count == Capacity) break;
                m_batch->items[count++] = {entry.first, FALSE, entry.second.created, {}};
            }
            m_batch->count = count;
            const HANDLE events[]{ m_ready, m_child };
            if (!SetEvent(m_request) ||
                WaitForMultipleObjects(2, events, FALSE, start ? 2000 : 350) != WAIT_OBJECT_0)
            {
                Fail();
                return Status::Unavailable;
            }
            if (m_batch->error == ERROR_ACCESS_DENIED) return Status::AccessDenied;
            if (m_batch->error) return scoped ? Status::FilterUnavailable : Status::Unavailable;
            for (DWORD i = 0; i < count; ++i)
            {
                const auto& item = m_batch->items[i];
                if (!item.valid) continue;
                auto found = data.find(item.pid);
                if (found == data.end() || found->second.created != item.created) continue;
                found->second.received = double(item.bytes.received);
                found->second.sent = double(item.bytes.sent);
                // ETW returns interval counts. Keep Rank's cumulative contract
                // only for the same process on the same interface selection.
                if (scoped)
                {
                    const auto prior = previous.find(item.pid);
                    if (prior != previous.end() && prior->second.created == item.created &&
                        metrics::Valid(prior->second.received) && metrics::Valid(prior->second.sent))
                    {
                        found->second.received += prior->second.received;
                        found->second.sent += prior->second.sent;
                    }
                }
            }
            return Status::Ready;
        }

    private:
        HANDLE m_child{}, m_request{}, m_ready{};
        Batch* m_batch{};
        ULONGLONG m_retry{};
        bool m_missing{};

        void Stop()
        {
            if (m_batch)
            {
                InterlockedExchange(&m_batch->stop, 1);
                if (m_request) SetEvent(m_request);
                UnmapViewOfFile(m_batch);
                m_batch = nullptr;
            }
            for (HANDLE handle : {m_child, m_request, m_ready})
                if (handle) CloseHandle(handle);
            m_child = m_request = m_ready = nullptr;
        }

        void Fail()
        {
            Stop();
            m_retry = GetTickCount64() + 60000;
        }

        bool Launch()
        {
#ifndef _WIN64
            BOOL wow{};
            if (!IsWow64Process(GetCurrentProcess(), &wow) || !wow) return false;
#endif
            wchar_t file[MAX_PATH];
            const DWORD length = GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase), file, MAX_PATH);
            if (!length || length >= MAX_PATH) return false;
            std::wstring path(file, length);
            path.resize(path.find_last_of(L"\\/") + 1);
            if (path.empty()) return false;
            path += L"TrayNeoNet-x64.exe";
            m_missing = GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES;
            if (m_missing) return false;

            SIZE_T size{};
            InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
            if (!size) return false;
            std::vector<BYTE> storage(size);
            STARTUPINFOEXW info{};
            info.StartupInfo.cb = sizeof(info);
            info.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
            if (!InitializeProcThreadAttributeList(info.lpAttributeList, 1, 0, &size)) return false;
            SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
            HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0, sizeof(Batch), nullptr);
            m_request = CreateEventW(&sa, FALSE, FALSE, nullptr);
            m_ready = CreateEventW(&sa, FALSE, FALSE, nullptr);
            if (mapping)
                m_batch = static_cast<Batch*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Batch)));
            HANDLE shared[]{mapping, m_request, m_ready};
            // Restrict inheritance to these three objects, even when the host
            // has unrelated inheritable handles open.
            if (m_batch && m_request && m_ready &&
                UpdateProcThreadAttribute(info.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                          shared, sizeof(shared), nullptr, nullptr))
            {
                m_batch->version = Version;
                m_batch->owner = GetCurrentProcessId();
                wchar_t args[128];
                swprintf_s(args, L"TrayNeoNet-x64.exe %u %u %u",
                           HandleToULong(mapping), HandleToULong(m_request), HandleToULong(m_ready));
                PROCESS_INFORMATION pi{};
                if (CreateProcessW(path.c_str(), args, nullptr, nullptr, TRUE,
                                   CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr,
                                   &info.StartupInfo, &pi))
                {
                    CloseHandle(pi.hThread);
                    m_child = pi.hProcess;
                }
            }
            if (mapping) CloseHandle(mapping);
            if (m_request) SetHandleInformation(m_request, HANDLE_FLAG_INHERIT, 0);
            if (m_ready) SetHandleInformation(m_ready, HANDLE_FLAG_INHERIT, 0);
            DeleteProcThreadAttributeList(info.lpAttributeList);
            return m_child != nullptr;
        }
    };
}
