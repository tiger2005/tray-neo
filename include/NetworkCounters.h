#pragma once
#include <windows.h>

// Versioned, fixed-width layout shared by the Win32 plugin and the x64
// counter reader. No names, endpoints, payloads or pointers cross this boundary.
namespace network
{
    struct Bytes { ULONGLONG received, sent; };

    inline bool Read(HANDLE process, Bytes& bytes)
    {
        using Query = LONG (NTAPI*)(HANDLE, ULONG, void*, ULONG, ULONG*);
        static const auto query = reinterpret_cast<Query>(
            GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess"));
        constexpr ULONG ProcessNetworkIoCounters = 114;
        ULONG length{};
        return query && query(process, ProcessNetworkIoCounters, &bytes, sizeof(bytes), &length) == 0 &&
               length == sizeof(bytes);
    }

    struct Entry
    {
        DWORD pid, valid;
        ULONGLONG created;
        Bytes bytes;
    };
    constexpr DWORD Version = 2, Capacity = 4096, MaxAdapters = 256;
    struct Batch
    {
        DWORD version, count;
        LONG stop;
        DWORD reserved0;
        DWORD owner, adapterCount, error, reserved;
        DWORD adapters[MaxAdapters];
        Entry items[Capacity];
    };
    static_assert(sizeof(Entry) == 32 && sizeof(Batch) == 32 + 4 * MaxAdapters + 32 * Capacity, "Network counter ABI");
}
