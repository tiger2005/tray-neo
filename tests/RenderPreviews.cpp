#include "RenderTest.h"
#include "HistoryChartWnd.h"
#include "HourlyKpsWnd.h"

metrics::Readings Fixture(int t)
{
    auto wave = [&](int period, int seed) {
        return .5 + .5 * std::sin((t + seed) * 6.283185 / period);
    };
    auto pulse = [&](int center, double sigma) {
        double x = (t - center) / sigma;
        return std::exp(-.5 * x * x);
    };
    double cpu = 12 + 10 * wave(16, 2) + 16 * wave(5, 1) + 48 * pulse(28, 6) + 32 * pulse(83, 4);
    double gpu = 5 + 6 * wave(8, 3) + 14 * wave(18, 4) + 56 * pulse(62, 12) + 28 * pulse(96, 3);
    double mem = 44 + 2.5 * wave(41, 4) + 1.2 * wave(5, 3) + (t > 32 ? 11 : 0) + (t > 83 ? 7 : 0);
    double disk = 2 + 4 * wave(7, 4) + 72 * pulse(17, 1.1) + 43 * pulse(21, 1.2)
                + 45 * pulse(53, 2) + 23 * pulse(77, 1.5) + 60 * pulse(104, 1.);
    double down = .25 + 1.7 * wave(9, 3) + 10 * pulse(35, 2) + 7 * pulse(39, 1.3)
                + 5 * pulse(68, 4) + 8.4 * pulse(92, 2) + 2 * pulse(120, 4);
    double up = .04 + .4 * wave(12, 2) + 4 * pulse(21, 4) + 3 * pulse(52, 2) + 3.6 * pulse(99, 1.7);
    if (t == 120) return { 34, 16, 63, 5, 2621440., 328704. };
    return {cpu, gpu, mem, disk, down * 1048576., up * 1048576.};
}

static metrics::NetworkLoad FixtureLoad()
{
    metrics::History history;
    for (int t = 116; t <= 120; ++t) history.Record({t, Fixture(t)});
    metrics::Readings values{};
    metrics::NetworkLoad load{};
    CHECK(history.Latest(values, load, 120));
    return load;
}

static void Render(bool dark, int dpi, bool linked, bool zh, const CString& stem)
{
    const panel::Scale s{dpi};
    const panel::Palette p(dark);
    panel::Fonts fonts;
    fonts.Create(s, zh);
    tm date{};
    date.tm_year = 126; date.tm_mon = 11; date.tm_mday = 25;
    date.tm_hour = 15; date.tm_min = 2; date.tm_sec = 30; date.tm_isdst = -1;
    const time_t now = std::mktime(&date);
    metrics::History history;
    for (int i = 0; i <= 120; ++i) history.Record({now - 120 + i, Fixture(i)});
    HistoryView graph;
    const CRect r(0,0,s(panel::WidthDp),s(HistoryView::Height));
    HistoryLayout layout(r, s);
    for (int i = 0; i < ranges::Count; ++i)
        CHECK(layout.RangeAt(layout.tab[i].CenterPoint()) == i);
    graph.Prepare(history, now, 120, layout.axis.Width());
    Canvas popup(r.Width(), r.Height(), p.layer);
    CPoint mouse = linked ? CPoint(s(303),s(197)) : CPoint(-1,-1);
    graph.Draw({popup.dc,r,s,p,fonts,mouse,zh}, linked, 2, linked ? 1. : 0.);
    popup.dc.Draw3dRect(r, p.border, p.border);
    popup.Save(stem + L"-history.png");

    HourlyView hourly;
    hourly.currentHour = 15;
    hourly.hours = { 2710, 3220, 1678, 720, 1480, 2410, 1260, 280, 85, 0, 0, 0, 0, 0, 0,
                     0, 60, 818, 1420, 2760, 2380, 710, 3150, 1896 };
    hourly.counts = {1896, 13194, 610851, 5129880, 12048, 672399, 0};
    const CRect hr(0,0,s(panel::WidthDp),s(HourlyView::Height));
    Canvas bar(hr.Width(),hr.Height(),p.surface);
    hourly.Draw({bar.dc,hr,s,p,fonts,linked ? CPoint(s(367),s(152)) : CPoint(-1,-1),zh});
    bar.dc.Draw3dRect(hr, p.border, p.border);
    bar.Save(stem + L"-hourly.png");

    hourly.calendar = true;
    hourly.activity.today = int(_mkgmtime(&date) / 86400);
    for (int i = 0; i < 25; ++i)
        if (i != 7)
            hourly.activity.days[hourly.activity.today - i] = i == 0 ? hourly.counts.day :
                (i % 8 == 4 ? 0 : 750 + (i * 3849 + i * i * 433) % 26539);
    Canvas calendar(hr.Width(), hr.Height(), p.surface);
    hourly.Draw({calendar.dc, hr, s, p, fonts, {-1,-1}, zh});
    calendar.dc.Draw3dRect(hr, p.border, p.border);
    calendar.Save(stem + L"-calendar.png");

    for (int row = 0; row < usage::Charts; ++row)
    {
        usage::Timeline apps;
        usage::Frame frame;
        const bool net = row == metrics::Download;
        frame.time = net ? now - 85 : now;
        auto& rank = frame.lists[row];
        rank.status = usage::Status::Ready;
        const wchar_t* names[] = { L"msedge.exe", L"Code.exe", L"OneDrive.exe", L"explorer.exe", L"Teams.exe" };
        const int processes[] = { 16, 8, 2, 1, 4 };
        const double main[] = { 16.7, 6.8, 4.9, 2.1, 1.2 };
        const double recv[] = { 10326822, 752103, 602037, 84122, 18290 };
        const double send[] = { 61823, 28721, 79832, 211, 13412 };
        for (int i = 0; i < usage::Top; ++i)
        {
            double amount = row == metrics::Memory ? main[i]*156748321 : main[i];
            if (row == metrics::Gpu) amount *= .4;
            if (net || row == metrics::Disk) amount = recv[i];
            rank.rows.push_back({names[i], processes[i], amount, row >= metrics::Disk ? send[i] : 0.});
        }
        apps.Publish(std::move(frame));
        Canvas details(r.Width(), r.Height(), p.layer);
        const CPoint point = net ? CPoint(layout.axis.left + MulDiv(35,layout.axis.Width(),120),s(120))
                                 : CPoint(-1,-1);
        graph.Draw({details.dc, r, s, p, fonts, point, zh}, linked, 2, net ? 1. : 0., {row, &apps});
        details.dc.Draw3dRect(r,p.border,p.border);
        CString path;
        path.Format(L"%s-detail%d.png", stem.GetString(), row);
        details.Save(path);
    }

    TrayStrip strip;
    SettingData cfg;
    // Wide spacing plus a full KPS cell can exceed 368 DIP after GDI rounding.
    const int canvasWidth = s(400);
    Canvas tasks(canvasWidth,s(136),p.surface);
    for (int n = 0; n < 3; ++n)
    {
        cfg.show_kps = n > 0;
        cfg.tray_replace_max = n == 2;
        const int width = strip.Measure(tasks.dc, dpi, cfg);
        const int x = (canvasWidth-width)/2, y = s(8 + n * 44);
        CHECK(x > 0);
        if (cfg.show_kps)
        {
            auto without = cfg;
            without.show_kps = false;
            CHECK(width - strip.Measure(tasks.dc, dpi, without) == s(KpsGauge::Width) + s(16));
        }
        const auto data = n == 0 ? Fixture(120) : metrics::Readings{ 100, 92, 85, -1, 999*1048576., 999*1024. };
        auto load = FixtureLoad();
        if (n > 0) load = {data[metrics::Download], data[metrics::Upload]};
        CRect kps = strip.Draw(tasks.dc, CRect(x,y,x+width,y+s(n==2 ? 26 : 32)),dpi,dark,cfg,data,
                               n==1 ? 23. : 6., n==1 ? 23 : 6, 0, false, load);
        CHECK(bool(kps.IsRectEmpty()) == !cfg.show_kps);
        CHECK(!cfg.show_kps || kps.left == x);
    }
    // Measure each column independently. The gap before download must be the
    // same as the gap within CPU/GPU, for every visibility combination.
    SettingData single;
    int columns[metrics::Count]{};
    for (int id = 0; id < metrics::Count; ++id)
    {
        single.tray_columns = 1 << id;
        columns[id] = strip.Measure(tasks.dc, dpi, single) - 2 * s(4);
    }
    for (int mask = 1; mask <= SettingData::AllColumns; ++mask)
    {
        cfg.tray_columns = mask;
        cfg.tray_replace_max = false;
        int previous = 0;
        int count = 0, content = 2 * s(4);
        for (int id = 0; id < metrics::Count; ++id)
            if (cfg.Visible(id)) { ++count; content += columns[id]; }
        for (const auto spacing : Spacings)
        {
            const int gap = spacing.columns;
            cfg.tray_gap = gap;
            const int width = strip.Measure(tasks.dc, dpi, cfg);
            auto without = cfg;
            without.show_kps = false;
            const int systemWidth = strip.Measure(tasks.dc, dpi, without);
            CHECK(systemWidth == content + (count - 1) * s(gap));
            CHECK(width - systemWidth == s(KpsGauge::Width) + s(spacing.gauge));
            CHECK(TrayStrip::FallbackWidth(cfg) - TrayStrip::FallbackWidth(without) == KpsGauge::Width + spacing.gauge);
            CHECK(width > previous && width <= canvasWidth);
            if (mask == SettingData::AllColumns)
                std::printf("%d DPI, gap %d, width %d px\n", dpi, gap, width);
            previous = width;
        }
    }
    tasks.Save(stem + L"-taskbar.png");
}


// Isolate the actual 28 dp taskbar gauge at 200% for a side-by-side check.
static void PreviewGauges(const CString& dir)
{
    const panel::Scale s{192};
    SettingData cfg;
    cfg.show_kps = true;
    TrayStrip strip;
    const int cell = s(56), row = s(48);
    Canvas sheet(4 * cell, 2 * row, RGB(0,0,0));
    const int width = strip.Measure(sheet.dc, s.dpi, cfg);
    for (int theme = 0; theme < 2; ++theme)
    {
        const bool dark = theme == 0;
        const panel::Palette p(dark);
        sheet.dc.FillSolidRect(0, theme * row, 4 * cell, row, p.surface);
        const int levels[] = { 0, 6, 12, 19 };
        for (int i = 0; i < 4; ++i)
        {
            const int x = i * cell + (cell - s(KpsGauge::Width)) / 2;
            const int y = theme * row + s(8);
            const int saved = sheet.dc.SaveDC();
            sheet.dc.IntersectClipRect(x, y, x + s(KpsGauge::Width), y + s(32));
            auto hit = strip.Draw(sheet.dc, CRect(x - s(4), y, x - s(4) + width, y + s(32)),
                                  s.dpi, dark, cfg, Fixture(120), levels[i], levels[i]);
            CHECK(hit.Width() == s(4) + s(KpsGauge::Width) + s(16) / 2);
            sheet.dc.RestoreDC(saved);
        }
    }
    sheet.Save(dir + L"\\kps.png");
}

// Steady low rates, a file transfer and both reference speeds in KiB/s.
static void PreviewNetworkColors(const CString& dir)
{
    const panel::Scale s{144};
    SettingData cfg;
    cfg.tray_gap = 8;
    cfg.tray_columns = (1 << metrics::Download) | (1 << metrics::Upload);
    constexpr int kib[][2] = { {0,0}, {5,3}, {20,5}, {100,25}, {1024,256}, {20480,5120} };
    const int cell = s(112), row = s(56), width = cell * _countof(kib);
    TrayStrip strip;
    Canvas sheet(width, 2*row, RGB(0,0,0));
    const int w = strip.Measure(sheet.dc, s.dpi, cfg);
    CHECK(w < cell);
    for (int theme = 0; theme < 2; ++theme)
    {
        const bool dark = theme == 0;
        const panel::Palette palette(dark);
        const int y = theme * row + s(12);
        sheet.dc.FillSolidRect(0, theme*row, width, row, palette.surface);
        for (int i = 0; i < _countof(kib); ++i)
        {
            const int x = i*cell + (cell - w)/2;
            if (i) panel::Line(sheet.dc, i*cell, y, 1, s(32), palette.grid);
            metrics::NetworkLoad load{};
            metrics::Readings data{};
            for (int d = 0; d < 2; ++d)
                data[metrics::Download+d] = load[d] = kib[i][d] * 1024.;
            strip.Draw(sheet.dc, CRect(x, y, x+w, y+s(32)), s.dpi, dark, cfg, data, 0., 0, 0, false, load);
        }
    }
    sheet.Save(dir + L"\\network-colors.png");
}

// Compare identical download rates at linear, balanced and logarithmic settings.
static void PreviewNetworkStrength(const CString& dir)
{
    const panel::Scale s{144};
    constexpr int kib[] = {0, 5, 100, 1024, 5120, 10240, 20480};
    const int cell = s(64), row = s(48), label = s(64), width = label + cell * _countof(kib);
    Canvas sheet(width, 6*row, RGB(0,0,0));
    SettingData cfg;
    cfg.tray_columns = 1 << metrics::Download;
    TrayStrip strip;
    const int w = strip.Measure(sheet.dc, s.dpi, cfg);
    CHECK(w <= cell);
    CFont font;
    panel::Font(font, s(14), FW_NORMAL, true);
    for (int n = 0; n < 6; ++n)
    {
        const bool dark = n < 3;
        const panel::Palette palette(dark);
        cfg.net_log_strength = n % 3 * 50;
        const int top = n*row, y = top + s(8);
        sheet.dc.FillSolidRect(0, top, width, row, palette.surface);
        CString text;
        text.Format(L"%d%%", cfg.net_log_strength);
        panel::Text(sheet.dc, font, text, CRect(0,top,label,top+row), palette.text, DT_CENTER);
        panel::Line(sheet.dc, label, y, 1, s(32), palette.grid);
        for (int i = 0; i < _countof(kib); ++i)
        {
            const int x = label + i*cell + (cell-w)/2;
            metrics::Readings data{};
            data[metrics::Download] = kib[i]*1024.;
            strip.Draw(sheet.dc, CRect(x,y,x+w,y+s(32)), s.dpi, dark, cfg, data, 0., 0,
                       0, false, {data[metrics::Download], 0.});
        }
    }
    sheet.Save(dir + L"\\network-strength.png");
}

// Compact taskbar at 125%. Simulate one sample per second and sixty paints
// per sample, including a quiet interval, a download spike and an upload.
static void PreviewNetwork(const CString& dir)
{
    const panel::Scale s{120};
    TrayStrip strip[2];
    SettingData cfg;
    cfg.show_kps = true;
    cfg.tray_gap = 8;
    const int w = s(368), h = s(48);
    metrics::History history;
    constexpr int kib[][2] = { {0,0}, {5,3}, {20,5}, {64,8}, {100,25},
                               {256,64}, {1024,256}, {12288,1024}, {24576,8192}, {0,0} };
    constexpr int fps = 60;
    for (int frame = 0; frame < fps * _countof(kib); ++frame)
    {
        Canvas sample(w, h*2, RGB(0,0,0));
        auto values = Fixture(120);
        values[metrics::Download] = kib[frame / fps][0] * 1024.;
        values[metrics::Upload] = kib[frame / fps][1] * 1024.;
        const int second = frame / fps;
        if (frame % fps == 0) history.Record({second, values});
        metrics::NetworkLoad load{};
        CHECK(history.Latest(values, load, second));
        for (int i = 0; i < 2; ++i)
        {
            const bool dark = i == 0;
            const int width = strip[i].Measure(sample.dc, s.dpi, cfg);
            const int x = (w - width) / 2, y = i*h + s(8);
            CHECK(x >= 0);
            sample.dc.FillSolidRect(0, i*h, w, h, panel::Palette(dark).surface);
            strip[i].Draw(sample.dc, CRect(x, y, x+width, y+s(32)), s.dpi, dark,
                          cfg, values, 6., 6, frame * 1000 / fps, true, load);
        }
        CString name;
        name.Format(L"\\network%03d.png", frame);
        sample.Save(dir + name);
        if (frame == 47 * fps / 10) CHECK(::CopyFile(dir + name, dir + L"\\alignment.png", FALSE));
    }
}

static void PreviewSpacing(const CString& dir)
{
    const panel::Scale s{192};
    const panel::Palette p(true);
    panel::LabelFont label;
    label.Create(s(14), FW_NORMAL, true);
    Canvas sheet(s(456), s(168), p.surface);
    TrayStrip strip;
    SettingData cfg;
    cfg.show_kps = true;
    const wchar_t* names[] = { L"紧凑", L"标准", L"宽松" };
    for (int i = 0; i < 3; ++i)
    {
        cfg.tray_gap = 8 + 4 * i;
        const int width = strip.Measure(sheet.dc, s.dpi, cfg);
        const int x = s(68), y = s(i * 56 + 12);
        CHECK(x + width <= s(456 - 12));
        if (i) panel::Line(sheet.dc, s(16), y-s(12), s(424), 1, p.subtle);
        panel::Text(sheet.dc, label, names[i], CRect(s(16), y, s(64), y+s(32)), p.secondary);
        strip.Draw(sheet.dc, CRect(x, y, x + width, y+s(32)), s.dpi, true, cfg, Fixture(120),
                   6., 6, 0, false, FixtureLoad());
    }
    sheet.Save(dir + L"\\spacing.png");
}

// Optional demo frames. The panel is drawn at 150% with the production
// renderer. AlphaBlend simulates the popup's layered window on a flat surface.
static void Preview(const CString& dir)
{
    using namespace panel::motion;
    PreviewGauges(dir);
    PreviewSpacing(dir);
    PreviewNetworkColors(dir);
    PreviewNetworkStrength(dir);
    PreviewNetwork(dir);
    const panel::Scale s{144};
    const int w = s(panel::WidthDp), h = s(HistoryView::Height);
    const CRect r(0,0,w,h);
    const HistoryLayout layout(r,s);
    panel::Fonts fonts;
    fonts.Create(s, true);
    tm date{};
    date.tm_year = 126; date.tm_mon = 11; date.tm_mday = 25;
    date.tm_hour = 15; date.tm_min = 2; date.tm_sec = 30; date.tm_isdst = -1;
    const time_t end = std::mktime(&date);
    metrics::History history;
    for (int t = -180; t <= 120; ++t)
        history.Record({end - 120 + t, Fixture(t >= 0 ? t : (t+240) % 120)});
    TrayStrip strip;
    KpsGauge gauge;
    Canvas pair(w*2, h+s(56), RGB(0,0,0));
    for (int i = -2; i < 360; ++i)
    {
        const bool still = i < 0;
        const bool dark = still ? i == -2 : i < 180;
        const int ms = still ? 2500 : (i % 180) * 1000 / 60;
        const bool linked = still ? !dark : ms >= 1100;
        const int choice = still ? 2 : ms < 650 ? 2 : ms < 1900 ? 3 : 1;
        double indicator = choice;
        if (!still && ms >= 650 && ms < 1900)
            indicator = 2. + Progress(ms - 650, SlideMs);
        if (!still && ms >= 1900)
            indicator = 3. - 2. * Progress(ms - 1900, SlideMs);
        double thumb = linked ? Progress(ms - 1100, ToggleMs) : 0.;
        CPoint pointer(-1, -1);
        if (still && linked) pointer = CPoint(s(311),s(192));
        if (!still)
        {
            if (ms >= 500 && ms < 875) pointer = layout.tab[3].CenterPoint();
            else if (ms >= 960 && ms < 1250) pointer = layout.link.CenterPoint();
            else if (ms >= 1250 && ms < 1790) pointer = CPoint(s(210 + (ms - 1250) / 3),s(186));
            else if (ms >= 1800 && ms < 2100) pointer = layout.tab[1].CenterPoint();
            else if (ms >= 2120 && ms < 2810) pointer = CPoint(s(170 + (ms - 2120) / 3),s(418));
        }
        panel::Palette palette(dark);
        HistoryView view;
        view.Prepare(history, end, ranges::All[choice].seconds, layout.axis.Width());
        Canvas content(w,h,palette.layer);
        view.Draw({content.dc,r,s,palette,fonts,pointer,true}, linked, indicator, thumb);
        content.dc.Draw3dRect(r, palette.border, palette.border);
        Canvas output(w,h+s(56),palette.grid);
        const BYTE alpha = BYTE(255 * Progress(ms, FadeMs, Easing::Entrance) + .5);
        BLENDFUNCTION blend{AC_SRC_OVER,0,alpha,0};
        CHECK(::AlphaBlend(output.dc.m_hDC,0,0,w,h,content.dc.m_hDC,0,0,w,h,blend));
        output.dc.FillSolidRect(0,h+s(8),w,s(48),palette.surface);
        SettingData cfg;
        cfg.show_kps = true;
        int width = strip.Measure(output.dc,s.dpi,cfg);
        const int x = (w-width)/2;
        constexpr int demo[] = { 2, 6, 10, 14, 18, 12, 7, 4, 1, 3 };
        if (!ms) gauge = {};
        gauge.Set(still ? 6 : demo[ms / 300], ms, !still);
        strip.Draw(output.dc, CRect(x,h+s(16),x+width,h+s(48)), s.dpi, dark,
                   cfg, Fixture(120), gauge.Level(ms), gauge.Count(), still ? 0 : i * 1000 / 60, !still, FixtureLoad());
        CString name;
        if (still)
        {
            pair.dc.BitBlt(dark ? 0 : w,0,w,h+s(56),&output.dc,0,0,SRCCOPY);
            name = dark ? L"dark.png" : L"light.png";
        }
        else name.Format(L"frame%03d.png", i);
        output.Save(dir + L"\\" + name);
    }
    pair.Save(dir + L"\\preview.png");
}

void WritePreviews(const wchar_t* frameDir)
{
    if (frameDir) Preview(frameDir);
    Render(true, 96, false, true, L"Bin\\tests\\dark");
    Render(false, 120, true, true, L"Bin\\tests\\light");
    Render(true, 144, true, false, L"Bin\\tests\\en");
    Render(false, 192, false, true, L"Bin\\tests\\large");
}
