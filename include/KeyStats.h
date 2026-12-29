#pragma once
#include <atomic>
#include <deque>
#include <map>
#include <set>
#include <vector>

// 全局键盘统计：通过 Raw Input（RIDEV_INPUTSINK）监听系统按键输入
// 不使用全局键盘钩子：不注入其他进程、不参与系统输入链，也就不会被
// LowLevelHooksTimeout 静默摘钩，且不会触发基于 SetWindowsHookEx 的主动防御规则
// - 每秒按键数（KPS）
// - 最近 366 个本地日历日的总次数，不保留各键计数
// - 24 小时整点按键计数柱状图数据
class CKeyStats
{
public:
    static CKeyStats& Instance();

    void Start();   // 启动 Raw Input 采集线程（隐藏消息窗口）
    void Stop();    // 停止采集线程

    // 从 INI 配置恢复 24 小时桶（插件初始化时调用）
    void LoadHourlyFromIni(const wchar_t* ini_path);
    // 把当前 24 小时桶写入 INI（插件退出时调用；期间跨小时时也建议主动保存一次）
    void SaveHourlyToIni(const wchar_t* ini_path) const;

    // 每秒按键数（浮点）：最近 1 秒滑动窗口内的按键次数（精确值）。
    // 显示的连续变化由绘制层滚动插值完成（参考 osu! RollingCounter）
    float GetKps();

    using Days = std::map<int, unsigned long long>;
    static constexpr int DayLimit = 366;
    struct Calendar
    {
        int today{};
        Days days; // Absent dates and observed zeroes are distinct.
    };
    Calendar GetCalendar() const;

    // 最近 2 秒内是否有按键（供高刷新线程判断是否需要主动重绘）
    bool HasRecentActivity();

    // 近 24 小时整点按键计数（从当前小时往前推 24 个桶；索引 0=23 小时前，23=当前小时）
    // 桶按系统本地时间的小时切分，跨小时/跨天自动滚动。
    std::vector<unsigned long long> GetHourlyKps() const;

    // 当前小时 / 日 / 月 / 年的按键次数（跨期自动清零）
    // prev_* 为上一个完整周期的总量（昨天 / 上月 / 去年），仅在确实相邻时有效，否则为 0
    struct PeriodCounts
    {
        unsigned long long hour{ 0 };
        unsigned long long day{ 0 };
        unsigned long long month{ 0 };
        unsigned long long year{ 0 };
        unsigned long long prev_day{ 0 };
        unsigned long long prev_month{ 0 };
        unsigned long long prev_year{ 0 };
    };
    PeriodCounts GetPeriodCounts() const;

private:
    CKeyStats();

    static DWORD WINAPI InputThreadProc(LPVOID param);
    static LRESULT CALLBACK RawInputWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void OnKeyDown(DWORD vk);
    void OnKeyUp(DWORD vk);

    // 返回当前本地小时 (0..23) 和本地日期（本地日历天数）
    struct HourDay { int hour; int day; };
    // 本地时间字段：周期统计需要年/月/日
    struct LocalTime { int year; int month; int day; int hour; int day_serial; };
    static LocalTime GetLocalTime();
    static HourDay GetLocalHourDay();
    void RollHourBuckets(HourDay now) const;
    // 年/月/日变化时清空对应周期的计数
    void RollPeriodCounts(const LocalTime& now) const;

    HANDLE m_thread{ nullptr };
    DWORD m_thread_id{ 0 };

    static const ULONGLONG kWindowMs = 1000;       // KPS 滑动窗口长度
    static const ULONGLONG kIdleFallbackMs = 2000; // 无输入多久后回退到低刷新率
    static const int kHourBuckets = 24;

    mutable CRITICAL_SECTION m_cs;   // 保护滑动窗口和各周期计数
    mutable Days m_days;             // 只归档已结束的日期，今天取自 m_period_day_keys
    mutable bool m_daysDirty{};
    std::set<DWORD> m_pressed_keys;      // 仅在采集线程访问，用于过滤按键自动重复
    std::deque<ULONGLONG> m_key_times;   // 滑动窗口内的按键时间戳
    std::atomic<ULONGLONG> m_last_key_tick{ 0 };  // 最后一次按键的时间戳

    // 小时桶：固定长度 24 的环形缓冲区；m_hour_bucket_index 指向"当前小时"的槽位
    // 每次查询/写入前 RollHourBuckets 保证按本地时间滚动。
    mutable unsigned long long m_hour_bucket[kHourBuckets]{};
    mutable int m_hour_bucket_index{ 0 };
    mutable int m_hour_bucket_day{ -1 };   // 桶所属的本地日期，-1 表示桶尚未初始化
    mutable int m_hour_bucket_hour{ -1 };  // 桶所属的本地小时

    // 周期统计：日/月/年 累计按键数，用序列号（day=本地天数, month=year*12+month-1, year=年）
    // 记录所属周期与上一个完整周期的总量，用于跨期清零与“昨天/上月/去年”展示
    mutable unsigned long long m_period_day_keys{ 0 };
    mutable unsigned long long m_period_month_keys{ 0 };
    mutable unsigned long long m_period_year_keys{ 0 };
    mutable int m_period_day_serial{ -1 };
    mutable int m_period_month_serial{ -1 };
    mutable int m_period_year_serial{ -1 };

    mutable unsigned long long m_prev_day_keys{ 0 };
    mutable unsigned long long m_prev_month_keys{ 0 };
    mutable unsigned long long m_prev_year_keys{ 0 };
    mutable int m_prev_day_serial{ -1 };
    mutable int m_prev_month_serial{ -1 };
    mutable int m_prev_year_serial{ -1 };
};
