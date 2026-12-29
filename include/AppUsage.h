#pragma once
#include "MetricHistory.h"
#include <atomic>
#include <memory>
#include <string>
#include <unordered_map>

namespace usage
{
    // Network is a single chart with two columns. Disk uses process read/write
    // throughput and must not be presented as a share of the host's busy time.
    constexpr int Charts = metrics::Download + 1;
    constexpr int Top = 5;
    enum class Status { Starting, Unavailable, Ready, MissingReader, UnknownAdapter, FilterUnavailable, AccessDenied };

    struct App
    {
        std::wstring name;
        int processes{};
        double first{}, second{};
        double Total() const { return first + second; }
    };

    struct Ranking
    {
        Status status{ Status::Unavailable };
        std::vector<App> rows;
    };

    struct Frame
    {
        time_t time{};
        std::array<Ranking, Charts> lists;
        std::shared_ptr<const std::wstring> adapter;
    };

    // Cumulative counters. A PID is only comparable across two readings
    // when its creation time also matches. Negative sensor values are missing.
    struct Counters
    {
        std::wstring name;
        ULONGLONG created{}, cpu{};
        double bytes{ -1 }, read{ -1 }, written{ -1 }, received{ -1 }, sent{ -1 };
        std::vector<std::pair<std::wstring, double>> engines;
    };
    using Processes = std::unordered_map<DWORD, Counters>;
    Frame Rank(time_t when, const Processes& before, const Processes& now,
               double seconds, DWORD processors, Status gpu);

    class Timeline
    {
    public:
        void Publish(Frame frame);
        void Expire(time_t now);
        std::shared_ptr<const Frame> At(time_t time, int maxAge = 0) const;
    private:
        void Trim(time_t now);
        mutable std::mutex m_lock;
        std::deque<std::shared_ptr<const Frame>> m_frames;
    };

    // DataRequired schedules at most one sample. Neither the monitoring
    // thread nor the popup waits for process enumeration or GPU counters.
    class Sampler
    {
    public:
        Sampler();
        Sampler(const Sampler&) = delete;
        Sampler& operator=(const Sampler&) = delete;
        void ConfigDirectory(const wchar_t* folder);
        void Record(time_t now, metrics::NetworkLoad rates = {});
        void Visible(bool state);
        void Background(bool state);
        bool Background() const;
        bool Busy() const;
        const Timeline& History() const;

    private:
        struct State;
        void ReleaseIfIdle();
        void Dispatch(time_t now, bool release, metrics::NetworkLoad rates = {});
        std::shared_ptr<const std::wstring> m_hostConfig;
        std::shared_ptr<State> m_state;
        std::mutex m_dispatch;
        bool m_active{};
    };
}
