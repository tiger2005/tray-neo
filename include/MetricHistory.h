#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

namespace metrics
{
    enum Index { Cpu, Gpu, Memory, Disk, Download, Upload, Count };
    using Readings = std::array<double, Count>;
    // TrafficMonitor supports update intervals of 200 ms to 30 s.
    // Allow for a late callback and whole-second timestamp rounding.
    constexpr int MaxGap = 32;
    constexpr double BytesPerMB = 1024. * 1024.;

    // Five-second averages in bytes/s, ordered by Download and Upload.
    using NetworkLoad = std::array<double, 2>;

    struct Sample
    {
        time_t time;
        Readings values;
        int maxAge{ 2 }; // expected callback interval plus rounding tolerance

        bool Fresh(time_t at) const { return time <= at && at - time <= maxAge; }
    };

    // Negative readings are missing sensors. Zero is a real measurement.
    inline bool Valid(double v) { return std::isfinite(v) && v >= 0; }

    // Keep the last hour in memory independently of the selected viewport.
    // One timestamp per set of readings. TrafficMonitor may deliver these on
    // its monitoring thread while either of the UI windows is painting.
    class History
    {
    public:
        void Record(Sample sample, std::uint64_t tick = 0)
        {
            std::lock_guard<std::mutex> guard(m_mutex);
            if (!m_samples.empty() && sample.time < m_samples.back().time)
                m_samples.clear(); // system clock was set back
            // The plugin API supplies callbacks, not the configured interval.
            // Measure them independently of wall time and tolerate timer jitter.
            if (m_lastTick && tick > m_lastTick && tick - m_lastTick <= MaxGap * 1000)
            {
                const int ms = int(tick - m_lastTick);
                m_refreshMs = (std::max)(200, (std::min)(1000, (ms + 25) / 50 * 50));
                sample.maxAge = (std::max)(2, (std::min)(MaxGap, (ms + 500) / 1000 + 1));
                if (m_samples.size() == 1) m_samples.front().maxAge = sample.maxAge;
            }
            m_lastTick = tick;
            if (!m_samples.empty() && sample.time == m_samples.back().time)
                m_samples.back() = sample;
            else
                m_samples.push_back(sample);
            Trim(sample.time);
            UpdateNetworkLoad(sample.time);
        }

        int RefreshMs() const
        {
            std::lock_guard<std::mutex> guard(m_mutex);
            return m_refreshMs;
        }

        bool Latest(Readings& out, NetworkLoad& load, time_t now) const
        {
            std::lock_guard<std::mutex> guard(m_mutex);
            load = {};
            if (m_samples.empty() || m_samples.back().time > now)
                return false;
            out = m_samples.back().values;
            if (now - m_samples.back().time < AverageSeconds || m_samples.back().Fresh(now))
                load = m_load;
            return true;
        }

        void Snapshot(std::vector<Sample>& out, time_t end, int seconds) const
        {
            std::lock_guard<std::mutex> guard(m_mutex);
            auto byTime = [](const Sample& s, time_t t) { return s.time < t; };
            const auto begin = std::lower_bound(m_samples.begin(), m_samples.end(), end - seconds, byTime);
            const auto finish = std::lower_bound(begin, m_samples.end(), end + 1, byTime);
            out.assign(begin, finish);
        }

    private:
        static constexpr int AverageSeconds = 5;
        // Anchor the average to the latest sample. Extra paints during a
        // color transition must not evict a reading before its replacement.
        void UpdateNetworkLoad(time_t now)
        {
            m_load = {};
            int counts[2]{};
            for (auto it = m_samples.rbegin(); it != m_samples.rend(); ++it)
            {
                if (now - it->time >= AverageSeconds) break;
                for (size_t d = 0; d < m_load.size(); ++d)
                {
                    const double rate = it->values[Download + d];
                    if (Valid(rate)) m_load[d] += (rate - m_load[d]) / ++counts[d];
                }
            }
        }

        void Trim(time_t now)
        {
            while (!m_samples.empty() && now - m_samples.front().time > 3600)
                m_samples.pop_front();
        }

        mutable std::mutex m_mutex;
        std::deque<Sample> m_samples;
        NetworkLoad m_load{};
        std::uint64_t m_lastTick{};
        int m_refreshMs{ 1000 };
    };

    // Select the closest *actual* sample, not the index of a decimated point.
    inline int Nearest(const std::vector<Sample>& samples, double target, double tolerance)
    {
        if (samples.empty())
            return -1;
        auto it = std::lower_bound(samples.begin(), samples.end(), target,
            [](const Sample& s, double t) { return s.time < t; });
        if (it == samples.end() ||
            (it != samples.begin() && target - (it - 1)->time <= it->time - target))
            --it;
        return std::abs(it->time - target) <= tolerance ? static_cast<int>(it - samples.begin()) : -1;
    }

    // For each screen column retain first, min, max and last, in time order.
    // Indices always refer to the raw data, so thin spikes keep their time.
    template<class Column>
    std::vector<int> Reduce(const std::vector<Sample>& samples, int series, Column column)
    {
        std::vector<int> result;
        const int count = static_cast<int>(samples.size());
        for (int i = 0; i < count; )
        {
            const int first = i, x = column(samples[i].time);
            int lo = i, hi = i;
            const bool valid = Valid(samples[i].values[series]);
            while (++i < count && column(samples[i].time) == x &&
                   samples[i - 1].Fresh(samples[i].time) &&
                   Valid(samples[i].values[series]) == valid)
            {
                if (samples[i].values[series] < samples[lo].values[series]) lo = i;
                if (samples[i].values[series] > samples[hi].values[series]) hi = i;
            }
            if (lo > hi) std::swap(lo, hi);
            for (int index : {first, lo, hi, i - 1})
                if (result.empty() || result.back() != index)
                    result.push_back(index);
        }
        return result;
    }
}
