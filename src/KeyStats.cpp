#include "pch.h"
#include "KeyStats.h"
#include <ctime>
#include <cstdio>
#include <string>

CKeyStats& CKeyStats::Instance()
{
    // 有意不析构：避免 DLL 卸载时静态对象的析构顺序问题
    static CKeyStats* instance = new CKeyStats();
    return *instance;
}

CKeyStats::CKeyStats()
{
    InitializeCriticalSection(&m_cs);
}

void CKeyStats::Start()
{
    if (m_thread != nullptr)
        return;
    m_thread = CreateThread(nullptr, 0, InputThreadProc, this, 0, &m_thread_id);
}

void CKeyStats::Stop()
{
    if (m_thread == nullptr)
        return;
    PostThreadMessageW(m_thread_id, WM_QUIT, 0, 0);
    WaitForSingleObject(m_thread, 2000);
    CloseHandle(m_thread);
    m_thread = nullptr;
    m_thread_id = 0;
}

// ── Raw Input 采集 ──
// 在独立线程里建一个 message-only 窗口，用 RIDEV_INPUTSINK 注册键盘设备：
// 不需要前台焦点也能收到 WM_INPUT，且不安装全局钩子、不注入其他进程。
static const wchar_t* kRawInputWndClass = L"TrayNeoRawInputWnd";

DWORD WINAPI CKeyStats::InputThreadProc(LPVOID)
{
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = RawInputWndProc;
    wc.hInstance = reinterpret_cast<HINSTANCE>(&__ImageBase);
    wc.lpszClassName = kRawInputWndClass;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return 0;

    HWND hwnd = CreateWindowExW(0, kRawInputWndClass, L"", 0, 0, 0, 0, 0,
        HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    if (hwnd == nullptr)
    {
        UnregisterClassW(kRawInputWndClass, wc.hInstance);
        return 0;
    }

    RAWINPUTDEVICE rid{};
    rid.usUsagePage = 0x01;   // Generic Desktop Controls
    rid.usUsage = 0x06;       // Keyboard
    rid.dwFlags = RIDEV_INPUTSINK;
    rid.hwndTarget = hwnd;
    if (!RegisterRawInputDevices(&rid, 1, sizeof(rid)))
    {
        DestroyWindow(hwnd);
        UnregisterClassW(kRawInputWndClass, wc.hInstance);
        return 0;
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    // 注销设备：RIDEV_REMOVE 才是“反注册”，没有 UnregisterRawInputDevices
    rid.dwFlags = RIDEV_REMOVE;
    rid.hwndTarget = nullptr;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));

    DestroyWindow(hwnd);
    UnregisterClassW(kRawInputWndClass, wc.hInstance);
    return 0;
}

LRESULT CALLBACK CKeyStats::RawInputWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_INPUT)
    {
        UINT size = 0;
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT,
            nullptr, &size, sizeof(RAWINPUTHEADER)) == 0 && size > 0)
        {
            // 键盘报文很小，用栈缓冲避免每次按键都做堆分配
            BYTE buf[sizeof(RAWINPUT) + 64]{};
            if (size <= sizeof(buf) &&
                GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT,
                    buf, &size, sizeof(RAWINPUTHEADER)) == size)
            {
                const RAWINPUT* ri = reinterpret_cast<const RAWINPUT*>(buf);
                if (ri->header.dwType == RIM_TYPEKEYBOARD)
                {
                    const RAWKEYBOARD& kb = ri->data.keyboard;
                    // VKey == 0xFF 是“无对应按键”的伪事件；RI_KEY_BREAK 表示抬起
                    // 注意：Raw Input 不会像挂起的按键那样重复投递，无需额外去重
                    if (kb.VKey != 0xFF)
                    {
                        if ((kb.Flags & RI_KEY_BREAK) != 0)
                            Instance().OnKeyUp(kb.VKey);
                        else
                            Instance().OnKeyDown(kb.VKey);
                    }
                }
            }
        }
        // WM_INPUT 必须交给 DefWindowProc，系统才能回收原始输入缓冲区
        return DefWindowProcW(hWnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

void CKeyStats::OnKeyDown(DWORD vk)
{
    // Raw Input 本身不产生自动重复，这里保留按下状态过滤作为兜底
    if (!m_pressed_keys.insert(vk).second)
        return;

    ULONGLONG now = GetTickCount64();
    m_last_key_tick.store(now, std::memory_order_relaxed);

    LocalTime lt = GetLocalTime();
    HourDay hd;
    hd.hour = lt.hour;
    hd.day = lt.day_serial;

    EnterCriticalSection(&m_cs);
    m_key_times.push_back(now);
    while (!m_key_times.empty() && now - m_key_times.front() > kWindowMs)
        m_key_times.pop_front();
    RollHourBuckets(hd);
    RollPeriodCounts(lt);
    m_hour_bucket[m_hour_bucket_index]++;
    ++m_period_day_keys;
    ++m_period_month_keys;
    ++m_period_year_keys;
    LeaveCriticalSection(&m_cs);
}

void CKeyStats::OnKeyUp(DWORD vk)
{
    m_pressed_keys.erase(vk);
}

CKeyStats::LocalTime CKeyStats::GetLocalTime()
{
    // day_serial 与 hour 必须使用同一套“本地日历”：
    // 把本地时间字段当作 UTC 重新解析（_mkgmtime）再按天取整，
    // 若用 UTC 日期（t/86400）配本地小时，UTC 跨日时 hour_diff 会出现
    // ±24 的跳变，被误判为“超过 24 小时”而清空全部数据
    time_t t = time(nullptr);
    struct tm tmv;
    localtime_s(&tmv, &t);
    LocalTime r;
    r.year = tmv.tm_year + 1900;
    r.month = tmv.tm_mon + 1;
    r.day = tmv.tm_mday;
    r.hour = tmv.tm_hour;
    r.day_serial = static_cast<int>(_mkgmtime(&tmv) / 86400LL);
    return r;
}

CKeyStats::HourDay CKeyStats::GetLocalHourDay()
{
    LocalTime lt = GetLocalTime();
    HourDay r;
    r.hour = lt.hour;
    r.day = lt.day_serial;
    return r;
}

void CKeyStats::RollPeriodCounts(const LocalTime& now) const
{
    int cur_year_serial = now.year;
    int cur_month_serial = now.year * 12 + now.month - 1;
    int cur_day_serial = now.day_serial;

    // 跨年：先把上一年的总量记入 prev_year，再清零
    if (m_period_year_serial != cur_year_serial)
    {
        m_prev_year_serial = m_period_year_serial;
        m_prev_year_keys = m_period_year_keys;
        m_period_year_serial = cur_year_serial;
        m_period_year_keys = 0;
    }
    if (m_period_month_serial != cur_month_serial)
    {
        m_prev_month_serial = m_period_month_serial;
        m_prev_month_keys = m_period_month_keys;
        m_period_month_serial = cur_month_serial;
        m_period_month_keys = 0;
    }
    if (m_period_day_serial != cur_day_serial)
    {
        if (m_period_day_serial >= 0 && m_period_day_serial < cur_day_serial)
            m_days[m_period_day_serial] = m_period_day_keys;
        m_days.erase(m_days.begin(), m_days.lower_bound(cur_day_serial - DayLimit + 1));
        m_days.erase(m_days.lower_bound(cur_day_serial), m_days.end());
        m_daysDirty = true;
        m_prev_day_serial = m_period_day_serial;
        m_prev_day_keys = m_period_day_keys;
        m_period_day_serial = cur_day_serial;
        m_period_day_keys = 0;
    }
}

void CKeyStats::RollHourBuckets(HourDay now) const
{
    // 初次调用：当前小时作为桶起点
    if (m_hour_bucket_day < 0)
    {
        m_hour_bucket_day = now.day;
        m_hour_bucket_hour = now.hour;
        m_hour_bucket_index = 0;
        m_hour_bucket[0] = 0;
        for (int i = 1; i < kHourBuckets; i++)
            m_hour_bucket[i] = 0;
        return;
    }

    int hour_diff = (now.day - m_hour_bucket_day) * 24 + (now.hour - m_hour_bucket_hour);
    if (hour_diff <= 0)
        return;

    // 跨过的每个小时都把对应桶清零并推进 index
    if (hour_diff >= kHourBuckets)
    {
        // 跨天超过 24 小时，全部重置
        for (int i = 0; i < kHourBuckets; i++)
            m_hour_bucket[i] = 0;
        m_hour_bucket_index = 0;
        m_hour_bucket_day = now.day;
        m_hour_bucket_hour = now.hour;
        return;
    }

    for (int i = 0; i < hour_diff; i++)
    {
        m_hour_bucket_index = (m_hour_bucket_index + 1) % kHourBuckets;
        m_hour_bucket[m_hour_bucket_index] = 0;
    }
    m_hour_bucket_day = now.day;
    m_hour_bucket_hour = now.hour;
}

std::vector<unsigned long long> CKeyStats::GetHourlyKps() const
{
    EnterCriticalSection(&m_cs);
    RollHourBuckets(GetLocalHourDay());

    // 把环形缓冲区还原成有序序列：索引 0 = 23 小时前，23 = 当前小时
    std::vector<unsigned long long> ordered(kHourBuckets);
    for (int i = 0; i < kHourBuckets; i++)
    {
        int src = (m_hour_bucket_index + 1 + i) % kHourBuckets;
        ordered[i] = m_hour_bucket[src];
    }
    LeaveCriticalSection(&m_cs);
    return ordered;
}

CKeyStats::PeriodCounts CKeyStats::GetPeriodCounts() const
{
    LocalTime lt = GetLocalTime();
    HourDay hd;
    hd.hour = lt.hour;
    hd.day = lt.day_serial;

    EnterCriticalSection(&m_cs);
    RollHourBuckets(hd);
    RollPeriodCounts(lt);

    PeriodCounts r;
    r.hour = m_hour_bucket[m_hour_bucket_index];   // 当前小时的按键数
    r.day = m_period_day_keys;
    r.month = m_period_month_keys;
    r.year = m_period_year_keys;

    // 只有“上一个完整周期”确实与当前相邻时才展示，否则（例如程序停了几天）视为无数据
    int cur_day_serial = lt.day_serial;
    int cur_month_serial = lt.year * 12 + lt.month - 1;
    r.prev_day = (m_prev_day_serial == cur_day_serial - 1) ? m_prev_day_keys : 0;
    r.prev_month = (m_prev_month_serial == cur_month_serial - 1) ? m_prev_month_keys : 0;
    r.prev_year = (m_prev_year_serial == lt.year - 1) ? m_prev_year_keys : 0;

    LeaveCriticalSection(&m_cs);
    return r;
}

CKeyStats::Calendar CKeyStats::GetCalendar() const
{
    const auto now = GetLocalTime();
    EnterCriticalSection(&m_cs);
    RollPeriodCounts(now);
    Calendar result{ now.day_serial, m_days };
    result.days[result.today] = m_period_day_keys;
    LeaveCriticalSection(&m_cs);
    return result;
}

// ── INI 持久化 ──
// 存储格式（INI 段 [kps_hourly]）：
//   format = 2                 // 数据格式版本（旧版本没有该键，直接丢弃）
//   base_hour_day = <day>      // 桶锚定的本地日期（本地日历天数）
//   base_hour = <hour>         // 桶锚定的本地小时（0..23，即存档时的当前小时）
//   kps_i = <count>            // 距 base_hour 往前 i 小时（i=0 是当前小时，23 是最旧）
// Load 时按 i 还原到环形槽位（index=0 对应 base_hour），再滚动到当前小时。

void CKeyStats::LoadHourlyFromIni(const wchar_t* ini_path)
{
    if (ini_path == nullptr || *ini_path == L'\0')
        return;

    HourDay now = GetLocalHourDay();
    int format = GetPrivateProfileIntW(L"kps_hourly", L"format", 0, ini_path);
    int base_day = GetPrivateProfileIntW(L"kps_hourly", L"base_hour_day", -1, ini_path);
    int base_hour = GetPrivateProfileIntW(L"kps_hourly", L"base_hour", -1, ini_path);

    // Read one bounded section, even if the user has edited the INI by hand.
    wchar_t records[12288]{};
    Days days;
    GetPrivateProfileSectionW(L"kps_daily", records, _countof(records), ini_path);
    for (auto p = records; *p; p += wcslen(p) + 1)
    {
        int serial{};
        unsigned long long value{};
        if (swscanf_s(p, L"%d=%llu", &serial, &value) == 2 &&
            serial > now.day - DayLimit && serial < now.day)
            days[serial] = value;
    }

    EnterCriticalSection(&m_cs);
    m_days = std::move(days);
    m_daysDirty = false;

    // ── 周期统计（日/月/年 + 上一周期）：原样恢复，跨期由 RollPeriodCounts 处理 ──
    LocalTime lt = GetLocalTime();
    m_period_year_serial = GetPrivateProfileIntW(L"kps_totals", L"year_serial", -1, ini_path);
    m_period_month_serial = GetPrivateProfileIntW(L"kps_totals", L"month_serial", -1, ini_path);
    m_period_day_serial = GetPrivateProfileIntW(L"kps_totals", L"day_serial", -1, ini_path);
    m_period_year_keys = GetPrivateProfileIntW(L"kps_totals", L"year_keys", 0, ini_path);
    m_period_month_keys = GetPrivateProfileIntW(L"kps_totals", L"month_keys", 0, ini_path);
    m_period_day_keys = GetPrivateProfileIntW(L"kps_totals", L"day_keys", 0, ini_path);

    m_prev_year_serial = GetPrivateProfileIntW(L"kps_totals", L"prev_year_serial", -1, ini_path);
    m_prev_month_serial = GetPrivateProfileIntW(L"kps_totals", L"prev_month_serial", -1, ini_path);
    m_prev_day_serial = GetPrivateProfileIntW(L"kps_totals", L"prev_day_serial", -1, ini_path);
    m_prev_year_keys = GetPrivateProfileIntW(L"kps_totals", L"prev_year_keys", 0, ini_path);
    m_prev_month_keys = GetPrivateProfileIntW(L"kps_totals", L"prev_month_keys", 0, ini_path);
    m_prev_day_keys = GetPrivateProfileIntW(L"kps_totals", L"prev_day_keys", 0, ini_path);

    // Older INIs already have the previous complete day's exact count.
    if (m_prev_day_serial > now.day - DayLimit && m_prev_day_serial < now.day &&
        m_days.emplace(m_prev_day_serial, m_prev_day_keys).second)
        m_daysDirty = true;
    RollPeriodCounts(lt);

    if (format != 2 || base_day < 0 || base_hour < 0 || base_hour >= 24 || base_day > now.day)
    {
        // 无存档或旧格式（旧版按原始槽位写出，整体错位，直接丢弃）
        m_hour_bucket_day = now.day;
        m_hour_bucket_hour = now.hour;
        m_hour_bucket_index = 0;
        for (int i = 0; i < kHourBuckets; i++) m_hour_bucket[i] = 0;
        LeaveCriticalSection(&m_cs);
        return;
    }

    // 从存档恢复：kps_i 是“距 base_hour 往前 i 小时”
    // 环形语义为 slot = index - i（同 RollHourBuckets 中 slot 越大时间越晚的约定），
    // 因此必须写回到 (index - i) % 24，而不是直接写 bucket[i]
    m_hour_bucket_day = base_day;
    m_hour_bucket_hour = base_hour;
    m_hour_bucket_index = 0;
    for (int i = 0; i < kHourBuckets; i++)
    {
        wchar_t key[16];
        swprintf_s(key, L"kps_%d", i);
        unsigned long long v = static_cast<unsigned long long>(
            GetPrivateProfileIntW(L"kps_hourly", key, 0, ini_path));
        int slot = (m_hour_bucket_index - i + kHourBuckets) % kHourBuckets;
        m_hour_bucket[slot] = v;
    }

    RollHourBuckets(now);
    LeaveCriticalSection(&m_cs);
}

void CKeyStats::SaveHourlyToIni(const wchar_t* ini_path) const
{
    if (ini_path == nullptr || *ini_path == L'\0')
        return;

    EnterCriticalSection(&m_cs);
    RollHourBuckets(GetLocalHourDay());
    LocalTime lt = GetLocalTime();
    RollPeriodCounts(lt);

    // Only rewrite the archive when the local day changes. The normal
    // minute checkpoint already persists today's counter in kps_totals.
    if (m_daysDirty)
    {
        std::wstring section;
        for (const auto& day : m_days)
        {
            section += std::to_wstring(day.first) + L"=" + std::to_wstring(day.second);
            section.push_back(0);
        }
        section.push_back(0);
        if (WritePrivateProfileSectionW(L"kps_daily", section.c_str(), ini_path)) m_daysDirty = false;
    }
    wchar_t buf[32];
    WritePrivateProfileStringW(L"kps_hourly", L"format", L"2", ini_path);
    swprintf_s(buf, L"%d", m_hour_bucket_day);
    WritePrivateProfileStringW(L"kps_hourly", L"base_hour_day", buf, ini_path);
    swprintf_s(buf, L"%d", m_hour_bucket_hour);
    WritePrivateProfileStringW(L"kps_hourly", L"base_hour", buf, ini_path);
    for (int i = 0; i < kHourBuckets; i++)
    {
        // 按“距当前小时 i 小时”归一化写出：槽位 = index - i
        // （否则直接写原始槽位，加载时 index 被重置为 0，整份数据会被旋转错位）
        int slot = (m_hour_bucket_index - i + kHourBuckets) % kHourBuckets;
        wchar_t key[16], val[32];
        swprintf_s(key, L"kps_%d", i);
        swprintf_s(val, L"%llu", m_hour_bucket[slot]);
        WritePrivateProfileStringW(L"kps_hourly", key, val, ini_path);
    }

    // ── 周期统计（日/月/年 + 上一周期）─────────────────
    // 时：由当天的小时桶推导，无需单独存储
    auto write_total = [&](const wchar_t* serialKey, int serial, const wchar_t* keysKey,
                           unsigned long long keys)
    {
        swprintf_s(buf, L"%d", serial);
        WritePrivateProfileStringW(L"kps_totals", serialKey, buf, ini_path);
        swprintf_s(buf, L"%llu", keys);
        WritePrivateProfileStringW(L"kps_totals", keysKey, buf, ini_path);
    };

    write_total(L"year_serial", m_period_year_serial, L"year_keys", m_period_year_keys);
    write_total(L"month_serial", m_period_month_serial, L"month_keys", m_period_month_keys);
    write_total(L"day_serial", m_period_day_serial, L"day_keys", m_period_day_keys);

    write_total(L"prev_year_serial", m_prev_year_serial, L"prev_year_keys", m_prev_year_keys);
    write_total(L"prev_month_serial", m_prev_month_serial, L"prev_month_keys", m_prev_month_keys);
    write_total(L"prev_day_serial", m_prev_day_serial, L"prev_day_keys", m_prev_day_keys);

    LeaveCriticalSection(&m_cs);
}

float CKeyStats::GetKps()
{
    // 最近 1 秒窗口内的按键次数；窗口外的时间戳直接移除
    ULONGLONG now = GetTickCount64();
    EnterCriticalSection(&m_cs);
    while (!m_key_times.empty() && now - m_key_times.front() > kWindowMs)
        m_key_times.pop_front();
    float count = static_cast<float>(m_key_times.size());
    LeaveCriticalSection(&m_cs);
    return count;
}

bool CKeyStats::HasRecentActivity()
{
    // 以最后一次按键为准：无输入 2 秒后回退到宿主默认的低刷新率
    ULONGLONG last = m_last_key_tick.load(std::memory_order_relaxed);
    return last != 0 && GetTickCount64() - last <= kIdleFallbackMs;
}
