#include "RenderTest.h"
#include "HistoryChartWnd.h"
#include "HourlyKpsWnd.h"
#include <chrono>
#include <sstream>
#include "../src/HostNetwork.h"

namespace
{
    using namespace usage;
    void CheckAdapterSelection()
    {
        using namespace network;
        CHECK(ConfigPath(L"C:\\TM\\plugins\\") == L"C:\\TM\\config.ini");
        CHECK(ConfigPath(L"C:\\other").empty());
        Settings settings;
        std::istringstream input("\xEF\xBB\xBF[general]\r\nshow_all_interface = false\n"
            "connections_hide = \"Test Adapter\"\n[connection]\n"
            "auto_select = false\nselect_all = false\nconnection_name = Tunnel\n");
        CHECK(ReadSettings(input, settings) && settings.name == L"Tunnel" && !settings.automatic);
        CHECK(settings.hidden == L"\"Test Adapter\"");
        HostNetwork host;
        host.Reset(settings);
        std::vector<Adapter> rows{{1,L"Ethernet",40000,40000,true}, {2,L"Tunnel",1000,1000,true}};
        const auto tunnel = host.Choose(rows, {}, 1000);
        CHECK(tunnel.indices.size() == 1 && tunnel.indices[0] == 2 && tunnel.name == L"Tunnel");
        for (int i=2; i<=3; ++i)
        {
            rows[0].received += 900;
            rows[1].received += 100;
            CHECK(host.Choose(rows, {100.,0.}, i*1000) == tunnel);
        }
        settings.automatic = true;
        host.Reset(settings);
        CHECK(host.Choose(rows, {}, 4000) == tunnel);
        for (int i=5; i<=6; ++i)
        {
            rows[0].received += 400;
            rows[1].sent += 700;
            auto selection = host.Choose(rows, {400.,0.}, i*1000);
            CHECK(selection.indices.size() == 1 && selection.indices[0] == (i == 5 ? 2 : 1));
        }
        settings.all = true;
        settings.automatic = false;
        host.Reset(settings);
        auto combined = host.Choose(rows, {}, 7000);
        CHECK(combined.indices.size() == 2 && combined.name.empty());
        settings.all = false;
        settings.name = L"Removed";
        host.Reset(settings);
        CHECK(host.Choose(rows, {}, 8000).indices.empty());
        CHECK(tunnel.name == L"Tunnel");
    }

    void CheckRanking()
    {
        Processes older, current;
        for (int i = 1; i <= 2; ++i)
        {
            auto& p = older[i];
            p.name = i == 1 ? L"Browser.exe" : L"browser.exe";
            p.created = 100 + i;
            p.cpu = 10000000;
            p.bytes = 1048576;
            p.read = p.written = p.received = p.sent = 100;
            auto& n = current[i] = p;
            n.cpu += 10000000;
            n.read += 100;
            n.written += 400;
            n.received += 512;
            n.sent += 128;
            n.engines = { {L"3D", 11.}, {L"Video", 6.} };
        }
        older[8] = older[1];
        current[8] = current[1];
        current[8].name = L"replacement.exe";
        current[8].created += 10;
        for (DWORD i = 9; i < 21; ++i)
        {
            current[i].name = std::to_wstring(i);
            current[i].bytes = 100. * i;
        }
        auto first = Rank(0, {}, older, 0, 4, Status::Starting);
        CHECK(first.lists[metrics::Cpu].status == Status::Starting);
        CHECK(first.lists[metrics::Memory].rows.size() == 1);
        auto frame = Rank(10, older, current, 2, 4, Status::Ready);
        auto& lists = frame.lists;
        for (int i = 0; i < Charts; ++i)
        {
            CHECK(lists[i].status == Status::Ready);
            CHECK(lists[i].rows.size() == (i == metrics::Memory ? Top : 1));
            CHECK(lists[i].rows.front().processes == 2);
        }
        CHECK(lists[metrics::Memory].rows[0].first == 2097152);
        CHECK(lists[metrics::Memory].rows[2].first == 2000);
        CHECK(lists[metrics::Cpu].rows[0].first == 25.);
        CHECK(lists[metrics::Gpu].rows[0].first == 22.);
        CHECK(lists[metrics::Disk].rows[0].Total() == 500.);
        CHECK(lists[metrics::Download].rows[0].first == 512.);
        CHECK(lists[metrics::Download].rows[0].second == 128.);
        auto reset = Rank(12, current, older, 2, 4, Status::Unavailable);
        CHECK(reset.lists[metrics::Gpu].status == Status::Unavailable);
        CHECK(reset.lists[metrics::Cpu].rows.empty() && reset.lists[metrics::Download].rows.empty());
        Timeline data;
        data.Publish(frame);
        const auto pinned = data.At(10);
        CHECK(pinned && !data.At(9) && !data.At(11));
        CHECK(data.At(12, 2) == pinned && !data.At(13, 2) && !data.At(9, 2));
        frame.lists[0].rows.clear();
        data.Publish(frame);
        CHECK(!pinned->lists[0].rows.empty() && data.At(10)->lists[0].rows.empty());
        data.Expire(3610);
        CHECK(data.At(10));
        data.Expire(3611);
        CHECK(!data.At(10));
        data.Publish(frame);
        data.Publish(first);
        CHECK(!data.At(10) && data.At(0));
    }

    int Serial(int year, int month, int day)
    {
        tm date{};
        date.tm_year = year - 1900;
        date.tm_mon = month - 1;
        date.tm_mday = day;
        return int(_mkgmtime(&date) / 86400);
    }

    void CheckCalendar()
    {
        const int now = Serial(2024, 3, 31);
        const int feb = Serial(2024, 2, 29);
        for (int dpi : { 96, 120, 144, 192 })
        {
            panel::Scale s{ dpi };
            HourLayout hours(CRect(0, 0, s(480), s(344)), s);
            for (int hour = 0; hour < 24; ++hour)
            {
                CHECK(hours.At({hours.Edge(hour),s(120)}) == hour);
                CHECK(hours.At({hours.Edge(hour + 1)-1,s(120)}) == hour);
                CHECK(HourLayout::DaysAgo(hour, 0) == (hour < 23));
                CHECK(HourLayout::DaysAgo(hour, 23) == 0);
            }
            CalendarLayout march(s, now, now);
            CHECK(!march.ShiftMonth(1) && march.ShiftMonth(-1) == feb);
            CalendarLayout leap(s, now, feb);
            CHECK(leap.end - leap.start == 29 && leap.offset == 3);
            CHECK(leap.DayAt(leap.Cell(feb).CenterPoint()) == feb);
            CalendarLayout oldest(s, now, now - 480);
            CHECK(oldest.selected == now - 365 && !oldest.ShiftMonth(-1));
            for (int i = 0; i < CKeyStats::DayLimit; ++i)
            {
                CalendarLayout cal(s, now, now - i);
                const auto r = cal.Cell(now-i);
                CHECK(r.top >= s(120) && r.bottom <= s(324) && r.right <= s(296));
                CHECK(cal.DayAt(r.CenterPoint()) == now - i);
            }
        }

        auto& keys = CKeyStats::Instance();
        const int today = keys.GetCalendar().today;
        const std::wstring file = g_data.GetConfigPath() + L".days.ini";
        auto save = [&](const wchar_t* section, const wchar_t* key, const std::wstring& value) {
            CHECK(WritePrivateProfileStringW(section, key, value.c_str(), file.c_str()));
        };
        CHECK(WritePrivateProfileStringW(L"kps_daily", nullptr, nullptr, file.c_str()));
        save(L"kps_totals", L"day_serial", std::to_wstring(today-1));
        save(L"kps_totals", L"day_keys", L"4321");
        save(L"kps_totals", L"prev_day_serial", std::to_wstring(today-2));
        save(L"kps_totals", L"prev_day_keys", L"0");
        save(L"kps_daily", std::to_wstring(today+1).c_str(), L"5");
        save(L"kps_daily", std::to_wstring(today-366).c_str(), L"1");
        save(L"kps_daily", std::to_wstring(today-365).c_str(), L"105");
        keys.LoadHourlyFromIni(file.c_str());
        auto restored = keys.GetCalendar();
        CHECK(restored.days.size() == 4 && restored.days.at(today-1) == 4321);
        CHECK(restored.days.at(today-2) == 0 && restored.days.at(today-365) == 105);
        CHECK(restored.days.at(today) == 0);
        keys.SaveHourlyToIni(file.c_str());
        keys.LoadHourlyFromIni(file.c_str());
        CHECK(keys.GetCalendar().days == restored.days);
    }

    void CheckNavigation()
    {
        metrics::History data;
        Sampler session;
        CHistoryChartWnd chart(data, &session);
        CHourlyKpsWnd keys;
        const CRect bounds(0, 0, panel::WidthDp, HistoryView::Height);
        const auto cls = AfxRegisterWndClass(0);
        const HistoryLayout all(bounds, {96});
        auto down = [](CWnd& w, CPoint pt) { w.SendMessage(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(pt.x,pt.y)); };
        auto up = [](CWnd& w, CPoint pt) { w.SendMessage(WM_LBUTTONUP, 0, MAKELPARAM(pt.x,pt.y)); };
        auto click = [&](CWnd& w, CPoint pt) { down(w, pt); up(w, pt); };
        const auto key = [](CWnd& w, UINT v) { w.SendMessage(WM_KEYDOWN, v, 1); };
        const bool linked = g_data.settings.chart_linked_tooltip;
        const auto checkSaved = [&](bool enabled) {
            CHECK(session.Background() == enabled);
            CHECK(g_data.settings.background_sampling == enabled);
            g_data.LoadConfig(L"");
            CHECK(g_data.settings.background_sampling == enabled);
            CHECK(g_data.settings.chart_linked_tooltip == linked);
        };
        for (int pass = 0; pass < 100; ++pass)
        {
            CHECK(chart.CreateEx(0, cls, L"Test", WS_POPUP, 0, 0, bounds.Width(), bounds.Height(), nullptr, 0));
            const CPoint edge(150, all.rows[0].bottom - 1);
            down(chart, edge);
            CHECK(chart.DetailRow() == -1 && ::GetCapture() == chart.GetSafeHwnd());
            up(chart, {edge.x, edge.y + 1}); // one pixel away, different row
            CHECK(chart.DetailRow() == -1 && !::GetCapture());
            down(chart, edge);
            chart.SendMessage(WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(290, edge.y));
            up(chart, edge); // dragged away and back
            CHECK(chart.DetailRow() == -1);
            down(chart, edge);
            chart.SendMessage(WM_CANCELMODE);
            up(chart, edge);
            CHECK(chart.DetailRow() == -1);
            down(chart, edge);
            ::ReleaseCapture();
            up(chart, edge);
            CHECK(chart.DetailRow() == -1);
            down(chart, edge);
            chart.SendMessage(WM_KILLFOCUS);
            up(chart, edge);
            CHECK(chart.DetailRow() == -1);
            for (int row = 0; row < Charts; ++row)
            {
                const HistoryLayout detail(bounds, {96}, row);
                click(chart, all.plot[row].CenterPoint());
                CHECK(chart.DetailRow() == row);
                down(chart, detail.background.CenterPoint());
                CHECK(!session.Background());
                if (!pass) checkSaved(false);
                up(chart, detail.background.CenterPoint());
                CHECK(session.Background());
                if (!pass) checkSaved(true);
                click(chart, detail.background.CenterPoint());
                CHECK(!session.Background());
                if (!pass) checkSaved(false);
                click(chart, row % 2 ? detail.link.CenterPoint() : detail.plot[row].CenterPoint());
                CHECK(chart.DetailRow() == -1 && linked == g_data.settings.chart_linked_tooltip);
            }
            click(chart, all.rows[metrics::Memory].CenterPoint());
            chart.Close();
            CHECK(chart.DetailRow() == -1);
            CHECK(keys.CreateEx(0, cls, L"Test", WS_POPUP, 0, 0, bounds.Width(), HourlyView::Height, nullptr, 0));
            const auto tab = HourlyView::Tab(bounds, {96}, 1).CenterPoint();
            down(keys, tab);
            keys.SendMessage(WM_CANCELMODE);
            up(keys, tab);
            if (pass % 2) click(keys, tab);
            else click(keys, {68, 165});
            for (UINT v : { VK_PRIOR, VK_LEFT, VK_DOWN, VK_NEXT, VK_HOME, VK_ESCAPE }) key(keys, v);
            CHECK(keys.GetSafeHwnd());
            key(keys, VK_ESCAPE);
            CHECK(!keys.GetSafeHwnd());
        }
    }
}

void CheckActivity(bool live)
{
    CheckAdapterSelection();
    CheckRanking();
    CheckCalendar();
    CheckNavigation();
    std::puts("PASS: host adapter selection, top five, process group deltas, PID reuse, clock rollback, daily archive, 366 days, saved background sampling, release-only clicks, drag/capture cancellation, 100 popup pairs");
    if (!live) return;

    // Opt-in diagnostic. No process names, counters or user data leave memory.
    Sampler sampler;
    sampler.Record(0);
    CHECK(!sampler.History().At(0));
    sampler.Visible(true);
    for (int i = 1; i <= 4; ++i)
    {
        if (i > 1) Sleep(1000);
        const auto start = std::chrono::steady_clock::now();
        sampler.Record(i);
        auto elapsed = std::chrono::steady_clock::now() - start;
        const auto timeout = GetTickCount64() + 10000;
        while (sampler.Busy() && GetTickCount64() < timeout) Sleep(1);
        CHECK(!sampler.Busy());
        const auto total = std::chrono::steady_clock::now() - start;
        const auto f = sampler.History().At(i);
        CHECK(f);
        std::printf("Dispatch %d: %.3f ms, ready within %.2f ms; status/rows (0 warmup, 1 unavailable, 2 ready, 3 missing reader)", i,
                    std::chrono::duration<double, std::milli>(elapsed).count(),
                    std::chrono::duration<double, std::milli>(total).count());
        for (const auto& list : f->lists)
            std::printf(" %d/%zu", int(list.status), list.rows.size());
        std::puts("");
        if (i == 3) { sampler.Background(true); sampler.Visible(false); }
        if (i == 4)
        {
            // An additional host tick in the same second replaces the sample.
            // A slower host must retain the baseline across a six-second gap.
            auto previous = f;
            for (time_t time : {4, 10})
            {
                Sleep(200);
                sampler.Record(time);
                for (int n = 0; n < 5000 && sampler.Busy(); ++n) Sleep(1);
                const auto next = sampler.History().At(time);
                CHECK(!sampler.Busy() && next && next != previous);
                CHECK(next->lists[metrics::Cpu].status != Status::Starting);
                previous = next;
            }
            sampler.Background(false);
        }
    }
    for (int i = 0; i < 5000 && sampler.Busy(); ++i) Sleep(1);
    CHECK(!sampler.Busy() && sampler.History().At(4));
    sampler.Record(11);
    CHECK(!sampler.Busy() && sampler.History().At(10) && !sampler.History().At(11));
}
