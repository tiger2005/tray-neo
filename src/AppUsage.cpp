#include "pch.h"
#include "AppUsage.h"
#include "NetworkClient.h"
#include <chrono>
#include <tlhelp32.h>
#include <psapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <map>

#pragma comment(lib, "pdh.lib")

namespace usage
{
    namespace
    {
        struct Handle
        {
            HANDLE value;
            ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
        };

        ULONGLONG Ticks(FILETIME t)
        {
            return (ULONGLONG(t.dwHighDateTime) << 32) | t.dwLowDateTime;
        }

        Processes ReadProcesses(bool nativeNetwork)
        {
            Processes data;
            Handle snapshot{ CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0) };
            PROCESSENTRY32W e{ sizeof(e) };
            if (snapshot.value == INVALID_HANDLE_VALUE || !Process32FirstW(snapshot.value, &e))
                return data;
            do
            {
                if (!e.th32ProcessID || !*e.szExeFile) continue;
                Handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID) };
                FILETIME created, exit, kernel, user;
                if (!process.value || !GetProcessTimes(process.value, &created, &exit, &kernel, &user)) continue;
                auto& c = data[e.th32ProcessID];
                c.name = e.szExeFile;
                c.created = Ticks(created);
                c.cpu = Ticks(kernel) + Ticks(user);
                PROCESS_MEMORY_COUNTERS_EX mem{};
                if (GetProcessMemoryInfo(process.value, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem), sizeof(mem)))
                    c.bytes = double(mem.PrivateUsage);
                IO_COUNTERS io{};
                if (GetProcessIoCounters(process.value, &io))
                {
                    c.read = double(io.ReadTransferCount);
                    c.written = double(io.WriteTransferCount);
                }
                network::Bytes net{};
                if (nativeNetwork && network::Native() && network::Read(process.value, net))
                {
                    c.received = double(net.received);
                    c.sent = double(net.sent);
                }
            } while (Process32NextW(snapshot.value, &e));
            return data;
        }

        class Engines
        {
        public:
            Engines()
            {
                if (PdhOpenQueryW(nullptr, 0, &m_query) == ERROR_SUCCESS)
                    PdhAddEnglishCounterW(m_query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &m_counter);
            }
            ~Engines() { if (m_query) PdhCloseQuery(m_query); }

            Status Read(Processes& data)
            {
                if (!m_counter || PdhCollectQueryData(m_query) != ERROR_SUCCESS)
                    return Status::Unavailable;
                if (!m_ready) { m_ready = true; return Status::Starting; }
                DWORD size = 0, count = 0;
                if (PdhGetFormattedCounterArrayW(m_counter, PDH_FMT_DOUBLE, &size, &count, nullptr) != PDH_MORE_DATA ||
                    !size || size > 16 * 1024 * 1024)
                    return Status::Unavailable;
                m_buffer.resize(size);
                auto items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(m_buffer.data());
                if (PdhGetFormattedCounterArrayW(m_counter, PDH_FMT_DOUBLE, &size, &count, items) != ERROR_SUCCESS)
                    return Status::Unavailable;
                bool valid = false;
                for (DWORD i = 0; i < count; ++i)
                {
                    const auto& v = items[i].FmtValue;
                    const auto name = items[i].szName;
                    if (!name || wcsncmp(name, L"pid_", 4) != 0 || v.CStatus > PDH_CSTATUS_NEW_DATA ||
                        !metrics::Valid(v.doubleValue)) continue;
                    wchar_t* engine = nullptr;
                    const DWORD pid = wcstoul(name + 4, &engine, 10);
                    const auto it = data.find(pid);
                    if (it == data.end() || !engine || *engine != L'_') continue;
                    valid = true;
                    if (v.doubleValue > 0)
                        it->second.engines.emplace_back(engine, v.doubleValue);
                }
                return valid ? Status::Ready : Status::Unavailable;
            }
        private:
            PDH_HQUERY m_query{};
            PDH_HCOUNTER m_counter{};
            bool m_ready{};
            std::vector<BYTE> m_buffer;
        };

        struct Less
        {
            bool operator()(const std::wstring& a, const std::wstring& b) const
            { return _wcsicmp(a.c_str(), b.c_str()) < 0; }
        };
        struct Totals
        {
            int count{};
            double cpu{}, bytes{}, read{}, written{}, received{}, sent{}, gpu{};
            std::map<std::wstring, double> engines;
        };
    }

    Frame Rank(time_t when, const Processes& before, const Processes& now,
               double seconds, DWORD processors, Status gpu)
    {
        using namespace metrics;
        Frame result{};
        result.time = when;
        auto& lists = result.lists;
        if (now.empty()) return result;
        const bool baseline = seconds > 0 && !before.empty();
        if (!baseline)
            for (int index : { Cpu, Disk, Download }) lists[index].status = Status::Starting;
        lists[Gpu].status = gpu;

        std::map<std::wstring, Totals, Less> apps;
        for (const auto& entry : now)
        {
            const auto& c = entry.second;
            auto& a = apps[c.name];
            ++a.count;
            if (Valid(c.bytes))
            {
                a.bytes += c.bytes;
                lists[Memory].status = Status::Ready;
            }
            auto it = before.find(entry.first);
            if (!baseline || it == before.end() || c.created != it->second.created) continue;
            const auto& prev = it->second;
            if (processors && c.cpu >= prev.cpu)
            {
                a.cpu += double(c.cpu - prev.cpu) / (100000. * seconds * processors);
                lists[Cpu].status = Status::Ready;
            }
            // Combine the same engine across child processes before taking
            // the busiest engine. Different engines can run concurrently.
            if (gpu == Status::Ready)
                for (const auto& item : c.engines)
                    a.gpu = (std::max)(a.gpu, a.engines[item.first] += item.second);
            if (Valid(prev.read) && Valid(prev.written) && c.read >= prev.read && c.written >= prev.written)
            {
                a.read += (c.read - prev.read) / seconds;
                a.written += (c.written - prev.written) / seconds;
                lists[Disk].status = Status::Ready;
            }
            if (Valid(prev.received) && Valid(prev.sent) && c.received >= prev.received && c.sent >= prev.sent)
            {
                a.received += (c.received - prev.received) / seconds;
                a.sent += (c.sent - prev.sent) / seconds;
                lists[Download].status = Status::Ready;
            }
        }
        for (const auto& entry : apps)
        {
            const auto& a = entry.second;
            auto add = [&](int index, double first, double second = 0.) {
                if (first + second > 0)
                    lists[index].rows.push_back({entry.first, a.count, first, second});
            };
            add(Cpu, (std::min)(100., a.cpu));
            add(Gpu, (std::min)(100., a.gpu));
            add(Memory, a.bytes);
            add(Disk, a.read, a.written);
            add(Download, a.received, a.sent);
        }
        for (auto& list : lists)
        {
            auto& rows = list.rows;
            const size_t keep = (std::min)(rows.size(), size_t(Top));
            std::partial_sort(rows.begin(), rows.begin() + keep, rows.end(), [](const App& a, const App& b) {
                return a.Total() == b.Total() ? a.name < b.name : a.Total() > b.Total();
            });
            rows.resize(keep);
            rows.shrink_to_fit();
        }
        return result;
    }

    void Timeline::Trim(time_t now)
    {
        if (!m_frames.empty() && now < m_frames.back()->time) m_frames.clear();
        while (!m_frames.empty() && now - m_frames.front()->time > 3600) m_frames.pop_front();
    }

    void Timeline::Expire(time_t now)
    {
        std::lock_guard<std::mutex> guard(m_lock);
        Trim(now);
    }

    void Timeline::Publish(Frame frame)
    {
        auto item = std::make_shared<Frame>(std::move(frame));
        std::lock_guard<std::mutex> guard(m_lock);
        Trim(item->time);
        if (!m_frames.empty() && m_frames.back()->time == item->time) m_frames.pop_back();
        m_frames.push_back(std::move(item));
    }

    std::shared_ptr<const Frame> Timeline::At(time_t time, int maxAge) const
    {
        std::lock_guard<std::mutex> guard(m_lock);
        auto it = std::upper_bound(m_frames.begin(), m_frames.end(), time,
            [](time_t t, const std::shared_ptr<const Frame>& f) { return t < f->time; });
        if (it == m_frames.begin()) return {};
        --it;
        return time - (*it)->time <= maxAge ? *it : nullptr;
    }

    struct Source
    {
        Engines gpu;
        Processes previous;
        using Clock = std::chrono::steady_clock;
        Clock::time_point tick{};
        network::Client reader;
        network::HostNetwork host;
        network::Selection selection;
        std::shared_ptr<const std::wstring> label;

        Frame Collect(time_t when, const std::shared_ptr<const std::wstring>& config,
                      const metrics::NetworkLoad& rates)
        {
            const auto now = Clock::now();
            auto target = config ? host.Read(*config, rates) : network::Selection{};
            const bool changed = !(selection == target);
            if (changed)
            {
                selection = std::move(target);
                label = selection.name.empty() ? nullptr : std::make_shared<const std::wstring>(selection.name);
                for (auto& p : previous) p.second.sent = p.second.received = -1;
            }
            auto data = ReadProcesses(!config);
            const auto networkStatus = config && selection.indices.empty() ? Status::UnknownAdapter :
                                       reader.Collect(data, previous, selection);
            const auto state = gpu.Read(data);
            auto frame = Rank(when, previous, data, std::chrono::duration<double>(now - tick).count(),
                              GetActiveProcessorCount(ALL_PROCESSOR_GROUPS), state);
            frame.adapter = label;
            auto& list = frame.lists[metrics::Download];
            if (networkStatus != Status::Ready) list.status = networkStatus;
            else if (changed) list.status = Status::Starting;
            previous = std::move(data);
            tick = now;
            return frame;
        }
    };

    struct Sampler::State
    {
        std::atomic<bool> visible{ false }, background{ false }, busy{ false }, reset{ false };
        Timeline history;
        // Only the single outstanding work item touches the PDH query or baseline.
        std::unique_ptr<Source> source;
        time_t last{ -1 };

        struct Job
        {
            std::shared_ptr<State> state;
            time_t time;
            HMODULE module;
            bool sample;
            metrics::NetworkLoad rates;
            std::shared_ptr<const std::wstring> config;
        };

        static void CALLBACK Run(PTP_CALLBACK_INSTANCE callback, void* context)
        {
            std::unique_ptr<Job> job(static_cast<Job*>(context));
            if (job->module) FreeLibraryWhenCallbackReturns(callback, job->module);
            State& state = *job->state;
            try
            {
                const auto now = job->time;
                if (state.reset.exchange(false) || now < state.last || now - state.last > metrics::MaxGap)
                    state.source.reset();
                if (job->sample && (state.visible || state.background))
                {
                    if (!state.source) state.source.reset(new Source);
                    auto frame = state.source->Collect(now, job->config, job->rates);
                    if (!state.reset) state.history.Publish(std::move(frame));
                }
                if (!job->sample || state.reset || (!state.visible && !state.background))
                    state.source.reset();
                state.last = now;
            }
            catch (...)
            {
                // Fail closed on unavailable counters or allocation pressure.
                state.source.reset();
            }
            state.busy = false;
        }
    };

    Sampler::Sampler() : m_state(std::make_shared<State>()) {}
    bool Sampler::Background() const { return m_state->background.load(); }
    bool Sampler::Busy() const { return m_state->busy.load(); }
    const Timeline& Sampler::History() const { return m_state->history; }

    void Sampler::Visible(bool state)
    {
        m_state->visible = state;
        if (!state) ReleaseIfIdle();
    }

    void Sampler::Background(bool state)
    {
        m_state->background = state;
        if (!state) ReleaseIfIdle();
    }

    void Sampler::ReleaseIfIdle()
    {
        if (m_state->visible || Background()) return;
        // Release the native reader and PDH query on the worker even if the
        // next host callback is 30 seconds away. Never join it on the UI.
        m_state->reset = true;
        Dispatch(0, true);
    }

    void Sampler::ConfigDirectory(const wchar_t* folder)
    {
        const auto path = network::ConfigPath(folder ? folder : L"");
        std::lock_guard<std::mutex> lock(m_dispatch);
        m_hostConfig = path.empty() ? nullptr : std::make_shared<const std::wstring>(path);
    }

    void Sampler::Record(time_t now, metrics::NetworkLoad rates)
    {
        Dispatch(now, false, rates);
    }

    void Sampler::Dispatch(time_t now, bool release, metrics::NetworkLoad rates)
    {
        // DataRequired is the only clock. Sample even on subsecond callbacks,
        // but do not queue work when the preceding reading is still running.
        std::unique_lock<std::mutex> guard(m_dispatch, std::try_to_lock);
        if (!guard || Busy()) return;
        const bool active = m_state->visible || Background();
        if (release && active) return;
        if (!active)
        {
            if (!release) m_state->history.Expire(now);
            if (!m_active) return;
        }
        // Keep both the state and plugin code alive until after the callback
        // returns. No callback waits in DllMain or references a popup HWND.
        auto job = new (std::nothrow) State::Job{m_state, now, nullptr, active, rates, m_hostConfig};
        if (!job) return;
        const auto module = reinterpret_cast<HMODULE>(&__ImageBase);
        if (module != GetModuleHandleW(nullptr) &&
            !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                                reinterpret_cast<LPCWSTR>(module), &job->module))
        {
            delete job;
            return;
        }
        m_state->busy = true;
        if (TrySubmitThreadpoolCallback(State::Run, job, nullptr)) m_active = active;
        else
        {
            m_state->busy = false;
            if (job->module) FreeLibrary(job->module);
            delete job;
        }
    }
}
