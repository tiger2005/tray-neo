#pragma once
#include <cstdlib>

namespace ranges
{
    struct Option
    {
        int seconds;
        const wchar_t* tab;
    };
    constexpr Option All[] = {
        {  30, L"30s" },
        {  60, L"1m"  },
        { 120, L"2m"  },
        { 300, L"5m"  },
        { 600, L"10m" },
        {1200, L"20m" },
        {1800, L"30m" },
        {3600, L"1h"  },
    };
    constexpr int Count = sizeof(All) / sizeof(All[0]);

    // A user-supplied INI duration can fall between two presets.
    inline int Index(int seconds)
    {
        int best = 0;
        for (int i = 1; i < Count; ++i)
            if (std::abs(seconds - All[i].seconds) < std::abs(seconds - All[best].seconds))
                best = i;
        return best;
    }

    inline int Preset(int seconds)
    {
        const int i = Index(seconds);
        return All[i].seconds == seconds ? i : -1;
    }

    inline int Step(int seconds, bool forward)
    {
        int i = Index(seconds);
        if (forward && All[i].seconds <= seconds) ++i;
        if (!forward && All[i].seconds >= seconds) --i;
        return All[(i + Count) % Count].seconds;
    }
}
