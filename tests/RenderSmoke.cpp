// Run from the repository root. Produces native GDI/GDI+ PNGs from fixtures.
// No plugin initialization, input listener, desktop capture or live network data.
#include "RenderTest.h"
#include "HistoryChartWnd.h"
#include "HistoryRanges.h"
#include "HourlyKpsWnd.h"
#include "TrayNeo.h"

// No host instance or live input is needed for window dispatch checks.
static int settingsRequests{};
void CTrayNeo::ShowPanelOptions(HWND) { ++settingsRequests; }

static CWinApp app;

static void CheckData()
{
    SettingData lang;
    CHECK(lang.Chinese(0, 0x0804) && !lang.Chinese(0, 0x0409));
    CHECK(lang.Chinese(0x0804, 0x0409) && !lang.Chinese(0x0409, 0x0804));
    lang.language = UiLanguage::Chinese;
    CHECK(lang.Chinese(0x0409, 0x0409));
    lang.language = UiLanguage::English;
    CHECK(!lang.Chinese(0x0804, 0x0804));
    KpsGauge gauge;
    gauge.Set(4, 0, true);
    CHECK(gauge.Level(0) == 4.);
    gauge.Set(24, 10, true);
    CHECK(gauge.Count() == 24 && gauge.Level(10) == 4.);
    const double mid = gauge.Level(85);
    CHECK(mid > 4. && mid < 16.);
    gauge.Set(0, 85, true);
    CHECK(gauge.Level(85) == mid && gauge.Level(235) == 0.);
    gauge.Set(23, 250, true);
    CHECK(gauge.Level(400) == 16. && gauge.Count() == 23);
    gauge.Set(2, 400, false);
    CHECK(gauge.Level(400) == 2.);
    metrics::History history;
    std::vector<metrics::Sample> frames;
    metrics::Readings current;
    metrics::NetworkLoad load{};
    CHECK(!history.Latest(current, load, 1));
    metrics::History cadence;
    cadence.Record({10, {}}, 100);
    cadence.Record({10, {31.}}, 300);
    cadence.Snapshot(frames, 10, 30);
    CHECK(cadence.RefreshMs() == 200 && frames.size() == 1 && frames[0].values[0] == 31.);
    cadence.Record({16, {}}, 6300);
    cadence.Record({22, {}}, 12300);
    cadence.Snapshot(frames, 22, 30);
    CHECK(cadence.RefreshMs() == 1000 && frames.back().Fresh(28) && !frames.back().Fresh(30));
    CHECK(frames[1].Fresh(22) && !frames[1].Fresh(32));
    cadence.Record({52, {}}, 42300);
    cadence.Record({82, {}}, 72300);
    cadence.Snapshot(frames, 82, 60);
    CHECK(frames.back().Fresh(112) && !frames.back().Fresh(115));
    for (int i = 1; i <= 3710; ++i)
        history.Record({ i, { 5., 0., 0., 0., i == 2111 ? 900. : 0., 4. } });
    history.Record({3710, {88., 9.}});
    CHECK(history.Latest(current, load, 3710) && current[0] == 88.);
    for (auto& r : ranges::All)
    {
        history.Snapshot(frames, 3710, r.seconds);
        CHECK(frames.size() == r.seconds + 1 && frames.back().values[1] == 9.);
        CHECK(frames.front().time == 3710 - r.seconds);
    }
    auto points = metrics::Reduce(frames, metrics::Download, [](time_t t) { return int(t / 12); });
    CHECK(std::is_sorted(points.begin(), points.end()));
    CHECK(points.size() <= 4 * 301);
    CHECK(std::any_of(points.begin(), points.end(), [&](int i) { return frames[i].time == 2111; }));
    history.Record({3720, {48., -1.}});
    history.Snapshot(frames, 3720, 30);
    CHECK(metrics::Nearest(frames, 3715, 1.) == -1);
    CHECK(metrics::Nearest(frames, 3720, 1.) == int(frames.size()) - 1);
    history.Record({100, {0., -1.}});
    history.Snapshot(frames, 100, 3600);
    CHECK(frames.size() == 1 && frames.front().time == 100);
    CHECK(panel::Percent(-1.) == L"—" && panel::Percent(100., true) == L"MAX");
    for (double n : {0., 1023999., 10485760., 1099511627776., 1e18})
    {
        auto r = panel::Speed(n, true);
        CHECK(r.number.GetLength() + r.unit.GetLength() <= 4);
    }
}

static void CheckConfig()
{
    auto& cfg = g_data.settings;
    CHECK(g_data.GetConfigPath().empty() && !SettingData{}.background_sampling);
    // Test only the executable's own RenderSmoke.exe.ini in the build folder.
    g_data.LoadConfig(L"");
    cfg = SettingData{};
    cfg.thresholds[metrics::Download] = {0.123456789, 5.25};
    cfg.language = UiLanguage::Chinese;
    cfg.tray_columns = 19;
    cfg.tray_gap = 16;
    cfg.reference_mb_s = {33.125, .75};
    cfg.net_log_strength = 37;
    g_data.SaveConfig();
    cfg.reference_mb_s = {};
    cfg.net_log_strength = 100;
    cfg.language = UiLanguage::Auto;
    cfg.tray_columns = SettingData::AllColumns;
    cfg.tray_gap = 12;
    g_data.LoadConfig(L"");
    CHECK(cfg.language == UiLanguage::Chinese && cfg.tray_columns == 19 && cfg.tray_gap == 16);
    CHECK(cfg.reference_mb_s[0] == 33.125 && cfg.reference_mb_s[1] == .75);
    CHECK(cfg.net_log_strength == 37);
    CHECK(cfg.thresholds[metrics::Download].warning == 0.123456789);
    CHECK(cfg.thresholds[metrics::Download].critical == 5.25);
    for (int pct : {0, 100})
    {
        cfg.net_log_strength = pct;
        g_data.SaveConfig();
        cfg.net_log_strength = 50;
        g_data.LoadConfig(L"");
        CHECK(cfg.net_log_strength == pct);
    }
    for (auto invalid : {L"-1", L"101", L"12.5", L"3x", L"999999999999999999999", L""})
    {
        CHECK(WritePrivateProfileString(L"config", L"net_log_strength", invalid, g_data.GetConfigPath().c_str()));
        cfg.net_log_strength = 73;
        g_data.LoadConfig(L"");
        CHECK(cfg.net_log_strength == 50);
    }
    CHECK(WritePrivateProfileString(L"config", L"net_log_strength", nullptr, g_data.GetConfigPath().c_str()));
    cfg.net_log_strength = 1;
    g_data.LoadConfig(L"");
    CHECK(cfg.net_log_strength == 50);
    const auto path = g_data.GetConfigPath();
    const auto* ini = path.c_str();
    // Older versions have no key. Do not inherit an earlier opt-in on reload.
    for (const wchar_t* value : {static_cast<const wchar_t*>(nullptr), L"", L"1foo", L"2", L"-1"})
    {
        CHECK(WritePrivateProfileStringW(L"config", L"background_sampling", value, ini));
        cfg.background_sampling = true;
        g_data.LoadConfig(L"");
        CHECK(!cfg.background_sampling);
    }
    for (bool enabled : {true, false})
    {
        cfg.background_sampling = enabled;
        g_data.SaveConfig();
        cfg.background_sampling = !enabled;
        g_data.LoadConfig(L"");
        CHECK(cfg.background_sampling == enabled);
    }
    CHECK(WritePrivateProfileString(L"config", L"net_down_reference_mb_s", L"12foo", ini));
    g_data.LoadConfig(L"");
    CHECK(cfg.reference_mb_s[0] == 20. && cfg.reference_mb_s[1] == .75);
    CHECK(WritePrivateProfileString(L"config", L"net_down_reference_mb_s", nullptr, g_data.GetConfigPath().c_str()));
    CHECK(WritePrivateProfileString(L"config", L"net_up_reference_mb_s", L"0", g_data.GetConfigPath().c_str()));
    g_data.LoadConfig(L"");
    CHECK(cfg.reference_mb_s == SettingData{}.reference_mb_s);

    CHECK(WritePrivateProfileString(L"config", L"thr_cpu_warn", L"bad", ini));
    CHECK(WritePrivateProfileString(L"config", L"thr_gpu_crit", L"120", ini));
    CHECK(WritePrivateProfileString(L"config", L"thr_mem_warn", L"99", ini));
    CHECK(WritePrivateProfileString(L"config", L"thr_net_up_crit", L"-5", ini));
    CHECK(WritePrivateProfileString(L"config", L"thr_net_down_warn", L"0", ini));
    CHECK(WritePrivateProfileString(L"config", L"tray_gap", L"9", ini));
    g_data.LoadConfig(L"");
    CHECK(cfg.thresholds[metrics::Cpu].warning == 70.);
    CHECK(cfg.thresholds[metrics::Gpu].critical == 90.);
    CHECK(cfg.thresholds[metrics::Memory].warning == 80.);
    CHECK(cfg.thresholds[metrics::Upload].critical == 5.);
    CHECK(cfg.thresholds[metrics::Download].warning == 0.);
    CHECK(cfg.tray_gap == 12);
}

static void CheckViews()
{
    const panel::Scale scale{96};
    const CRect bounds(0, 0, panel::WidthDp, HistoryView::Height);
    const HistoryLayout layout(bounds, scale);
    metrics::History history;
    for (int t = 0; t <= 3600; ++t)
        history.Record({t, {3, 0, 5, 6, t == 1803 ? 12000000. : 10., 0}});
    HistoryView graph;
    graph.Prepare(history, 3600, 3600, layout.axis.Width());
    const CRect plot = layout.plot[metrics::Download];
    CHECK(graph.HitTest(layout, CPoint(plot.CenterPoint().x, plot.top), metrics::Download) == 1803);
    CHECK(graph.HitTest(layout, CPoint(plot.CenterPoint().x, plot.bottom), metrics::Download) != 1803);
    CHECK(graph.HitTest(layout, CPoint(plot.left - 1, plot.top), metrics::Download) == -1);

    // Dispatch into a private, never-shown test HWND without a running host.
    CHistoryChartWnd popup(history);
    auto click = [&](CPoint pt) {
        popup.SendMessage(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(pt.x, pt.y));
        popup.SendMessage(WM_LBUTTONUP, 0, MAKELPARAM(pt.x, pt.y));
    };
    const auto cls = AfxRegisterWndClass(0);
    CHECK(popup.CreateEx(0, cls, L"Tray Neo test", WS_POPUP, 0, 0,
                         bounds.Width(), bounds.Height(), nullptr, 0));
    auto& cfg = g_data.settings;
    cfg.history_seconds = 90;
    cfg.chart_linked_tooltip = true;
    g_data.SaveChartOptions();
    cfg.history_seconds = 30;
    g_data.LoadConfig(L"");
    CHECK(cfg.history_seconds == 90 && ranges::Preset(90) == -1);
    CHECK(ranges::Step(90, false) == 60 && ranges::Step(90, true) == 120);
    click(layout.link.CenterPoint());
    g_data.LoadConfig(L"");
    CHECK(!cfg.chart_linked_tooltip && cfg.history_seconds == 90);
    for (int i = 0; i < ranges::Count; ++i)
    {
        auto pt = layout.tab[i].CenterPoint();
        click(pt);
        CHECK(cfg.history_seconds == ranges::All[i].seconds);
    }
    auto key = [&](UINT v) { popup.SendMessage(WM_KEYDOWN, v, 1); };
    key(VK_RIGHT);
    CHECK(cfg.history_seconds == 30);
    key(VK_LEFT);
    CHECK(cfg.history_seconds == 3600);
    key(VK_TAB);
    key(VK_SPACE);
    CHECK(popup.DetailRow() == metrics::Cpu);
    key(VK_UP);
    CHECK(popup.DetailRow() == metrics::Download);
    key(VK_ESCAPE);
    CHECK(popup.GetSafeHwnd() && popup.DetailRow() == -1);
    key(VK_TAB);
    key(VK_SPACE);
    CHECK(cfg.chart_linked_tooltip);
    click(layout.link.CenterPoint());
    CHECK(!cfg.chart_linked_tooltip);
    key('L');
    CHECK(cfg.chart_linked_tooltip);
    g_data.LoadConfig(L"");
    CHECK(cfg.history_seconds == 3600 && cfg.chart_linked_tooltip);
    key(VK_ESCAPE);
    CHECK(!popup.GetSafeHwnd());

    const panel::HeaderLayout actions(bounds, scale);
    CHECK(layout.link.right == actions.settings.left && actions.settings.right == actions.close.left);
    CHourlyKpsWnd hourly;
    for (CPanelPopup* panel : {static_cast<CPanelPopup*>(&popup), static_cast<CPanelPopup*>(&hourly)})
    {
        const auto create = [&] {
            CHECK(panel->CreateEx(0, cls, L"Test", WS_POPUP, 0, 0, bounds.Width(), bounds.Height(), nullptr, 0));
        };
        const int before = settingsRequests;
        create();
        const LPARAM gear = MAKELPARAM(actions.settings.left+1, 24);
        const LPARAM close = MAKELPARAM(actions.close.left+1, 24);
        panel->SendMessage(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(actions.close.left-1, 24));
        panel->SendMessage(WM_LBUTTONUP, 0, close);
        CHECK(panel->GetSafeHwnd() && settingsRequests == before);
        panel->SendMessage(WM_LBUTTONDOWN, MK_LBUTTON, gear);
        CHECK(panel->GetSafeHwnd() && settingsRequests == before);
        panel->SendMessage(WM_LBUTTONUP, 0, gear);
        CHECK(!panel->GetSafeHwnd() && settingsRequests == before+1);
        create();
        panel->SendMessage(WM_LBUTTONDOWN, MK_LBUTTON, close);
        CHECK(panel->GetSafeHwnd());
        panel->SendMessage(WM_LBUTTONUP, 0, close);
        CHECK(!panel->GetSafeHwnd() && settingsRequests == before+1);
    }
    CHECK(hourly.CreateEx(0, cls, L"Test", WS_POPUP, 0, 0, bounds.Width(), HourlyView::Height, nullptr, 0));
    hourly.SendMessage(WM_KEYDOWN, VK_TAB, 1);
    hourly.SendMessage(WM_KEYDOWN, VK_RETURN, 1);
    CHECK(!hourly.GetSafeHwnd() && settingsRequests == 3);

    Canvas sample(400, 48, RGB(0,0,0));
    panel::Fonts f;
    f.Create(scale, true);
    auto face = [&](CFont& font, LPCWSTR expected) {
        auto* old = sample.dc.SelectObject(&font);
        wchar_t name[LF_FACESIZE]{};
        CHECK(sample.dc.GetTextFace(LF_FACESIZE, name));
        if (wcscmp(name, expected)) std::wprintf(L"Font: %s, expected: %s\n", name, expected);
        CHECK(!wcscmp(name, expected));
        sample.dc.SelectObject(old);
    };
    face(f.tab, L"Tray Neo Sans");
    face(f.activeTab, L"Tray Neo Sans SmBld");
    face(f.axis, L"Tray Neo Mono");
    face(f.title, L"Tray Neo SC SmBld");
    face(f.caption, L"Tray Neo SC");
}


static void CheckPanelLifetime()
{
    CWnd owner;
    CPanelGraphics graphics;
    const auto cls = AfxRegisterWndClass(0);
    CHECK(!graphics.Ensure(nullptr));
    std::weak_ptr<panel::GraphicsSession> session;
    {
        auto scoped = graphics.ForDialog(nullptr);
        CHECK(scoped->Ready());
        session = scoped;
    }
    CHECK(session.expired());
    CWnd manager;
    CHECK(manager.CreateEx(0, cls, L"Test manager", WS_POPUP, 0, 0, 100, 30, nullptr, 0));
    for (int i = 0; i < 3; ++i)
    {
        CHECK(owner.CreateEx(0, cls, L"Test owner", WS_POPUP, 0, 0, 100, 30, nullptr, 0));
        // Open settings before a panel, then transfer the session to the taskbar.
        session = graphics.ForDialog(manager.GetSafeHwnd());
        CHECK(!session.expired() && session.lock()->Ready());
        CHECK(graphics.Ensure(owner.GetSafeHwnd()));
        CHECK(!::GetWindow(manager.GetSafeHwnd(), GW_CHILD));
        HWND child = ::GetWindow(owner.GetSafeHwnd(), GW_CHILD);
        CHECK(child && !::IsWindowVisible(child) && !::IsWindowEnabled(child));
        CHECK(graphics.Ensure(owner.GetSafeHwnd()));
        auto modal = graphics.ForDialog(manager.GetSafeHwnd());
        CHECK(modal == session.lock());
        CHECK(child == ::GetWindow(owner.GetSafeHwnd(), GW_CHILD) && !::GetWindow(child, GW_HWNDNEXT));
        CHECK(owner.DestroyWindow() && !::IsWindow(child));
        CHECK(!session.expired());
        modal.reset();
        CHECK(session.expired());
    }
    CHECK(manager.DestroyWindow());

    CHourlyKpsWnd popup;
    CHECK(popup.CreateEx(0, cls, L"Test", WS_POPUP, 0, 0, 100, 30, nullptr, 0));
    HWND window = popup.GetSafeHwnd();
    popup.SendMessage(WM_KILLFOCUS);
    CHECK(popup.GetSafeHwnd() == window);
    MSG pending{};
    CHECK(::PeekMessageW(&pending, window, WM_APP, 0xbfff, PM_REMOVE));
    ::DispatchMessageW(&pending);
    CHECK(!popup.GetSafeHwnd());
    popup.Close();
}

static void CheckHeader(int dpi)
{
    const panel::Scale s{dpi};
    const CRect bounds(0, 0, s(panel::WidthDp), s(HistoryView::Height));
    const panel::HeaderLayout header(bounds, s);
    const panel::Palette palette(true);
    panel::Fonts fonts;
    fonts.Create(s, true);
    Canvas canvas(bounds.Width(), bounds.Height(), palette.layer);
    metrics::History history;
    history.Record({120, {}});
    HistoryView view;
    view.Prepare(history, 120, 60, HistoryLayout(bounds, s).axis.Width());
    view.Draw({canvas.dc, bounds, s, palette, fonts, {-1,-1}, true}, false, 1., 0.);
    auto center = [&](int left, int right) {
        int first = s(48), last = -1;
        for (int y = s(8); y < s(40); ++y)
            for (int x = left; x < right; ++x)
            {
                const COLORREF pixel = canvas.dc.GetPixel(x, y);
                if ((std::max)({GetRValue(pixel), GetGValue(pixel), GetBValue(pixel)}) < 64) continue;
                first = (std::min)(first, y);
                last = y;
                break;
            }
        CHECK(last >= first);
        return (first+last)/2.;
    };
    const int link = header.link.right - s(48);
    const int live = header.link.left - s(16) - panel::Width(canvas.dc, fonts.caption, L"实时");
    const double marker = center(live-s(20), live-s(5));
    const double toggle = center(link, link+s(32));
    CHECK(std::abs(center(live, header.link.left) - marker) <= 1.);
    CHECK(std::abs(center(header.link.left, link-s(4)) - toggle) <= 1.);
    CHECK(std::abs(center(s(44), s(140)) - center(s(12), s(40))) <= 1.);
    CHECK(std::abs(center(header.settings.left+s(8), header.close.left) -
                   center(header.close.left, header.close.right)) <= 1.);
}

int wmain(int argc, wchar_t** argv)
{
    if (!AfxWinInit(::GetModuleHandle(nullptr),nullptr,::GetCommandLine(),0)) return 1;
    panel::GraphicsSession graphics;
    for (auto name : { L"TrayNeoSans-Regular.ttf", L"TrayNeoSans-SemiBold.ttf", L"TrayNeoMono-Regular.ttf", L"TrayNeoSC-Regular.ttf", L"TrayNeoSC-SemiBold.ttf" })
    {
        CString path = CString(L"assets\\") + name;
        CFile file(path, CFile::modeRead | CFile::shareDenyNone);
        std::vector<BYTE> bytes(static_cast<size_t>(file.GetLength()));
        CHECK(file.Read(bytes.data(), UINT(bytes.size())) == bytes.size());
        DWORD count = 0;
        CHECK(AddFontMemResourceEx(bytes.data(), DWORD(bytes.size()), nullptr, &count));
    }
    CheckData();
    CheckConfig();
    CheckViews();
    CheckPanelLifetime();
    CheckActivity(argc == 2 && CString(argv[1]) == L"--sample");
    for (int dpi : {96, 120, 144, 192}) CheckHeader(dpi);
    CheckTray();
    CheckTrayCache();
    CheckOptionsDialog();
    WritePreviews(argc == 3 && CString(argv[1]) == L"--preview" ? argv[2] : nullptr);
    std::puts("PASS: direction switcher, panel settings buttons, SC alignment, 7 live shades, strength 0..100, slider, typing, cancel, persistence, 5s means, independent scales, load colors, idle, row alignment, spacing, language, KPS, history, fonts and keyboard");
    return 0;
}
