// Only inherited handles are passed on the command line. Per-interface
// accounting stays out of TrafficMonitor and ends when the parent exits.
#include "InterfaceUsage.h"
#include <memory>
#include <cstdlib>

namespace
{
    void Collect(network::Batch& batch)
    {
        const DWORD count = batch.count;
        if (count > network::Capacity) return;
        for (DWORD i = 0; i < count; ++i)
        {
            auto& item = batch.items[i];
            HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, item.pid);
            if (!process) continue;
            FILETIME created, exit, kernel, user;
            if (GetProcessTimes(process, &created, &exit, &kernel, &user) &&
                ((ULONGLONG(created.dwHighDateTime) << 32) | created.dwLowDateTime) == item.created)
                item.valid = network::Read(process, item.bytes);
            CloseHandle(process);
        }
    }
}

int wmain(int argc, wchar_t** argv)
{
    if (argc != 4) return 1;
    auto handle = [](const wchar_t* s) { return reinterpret_cast<HANDLE>(wcstoull(s, nullptr, 10)); };
    const auto mapping = handle(argv[1]), request = handle(argv[2]), ready = handle(argv[3]);
    auto* batch = static_cast<network::Batch*>(
        MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(network::Batch)));
    if (!batch || batch->version != network::Version) return 2;
    const auto parent = OpenProcess(SYNCHRONIZE, FALSE, batch->owner);
    HANDLE handles[]{request, parent};
    std::unique_ptr<network::InterfaceUsage> usage;
    DWORD initError{};
    try
    {
        while (WaitForMultipleObjects(parent ? 2 : 1, handles, FALSE, 65000) == WAIT_OBJECT_0 &&
               !InterlockedCompareExchange(&batch->stop, 0, 0))
        {
            const DWORD n = batch->adapterCount, count = batch->count;
            if (n > network::MaxAdapters || count > network::Capacity) break;
            batch->error = 0;
            if (n)
            {
                if (!usage && !initError)
                {
                    usage.reset(new network::InterfaceUsage);
                    initError = usage->Start();
                    if (initError) usage.reset();
                }
                network::InterfaceUsage::Totals totals;
                if (!usage || !usage->Take({batch->adapters, batch->adapters+n}, totals))
                    batch->error = initError ? initError : ERROR_NOT_FOUND;
                else
                {
                    for (DWORD i = 0; i < count; ++i)
                    {
                        auto& item = batch->items[i];
                        const auto found = totals.find(item.pid);
                        item.bytes = found == totals.end() ? network::Bytes{} : found->second;
                        item.valid = TRUE;
                    }
                }
            }
            else
            {
                usage.reset();
                network::Bytes probe{};
                if (network::Read(GetCurrentProcess(), probe)) Collect(*batch);
                else batch->error = ERROR_NOT_SUPPORTED;
            }
            if (!SetEvent(ready)) break;
        }
    }
    catch (...) {} // Close the session before leaving the helper.
    usage.reset();
    if (parent) CloseHandle(parent);
    UnmapViewOfFile(batch);
    return 0;
}
