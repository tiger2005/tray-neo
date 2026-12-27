#include "RenderTest.h"

// Read the pixels produced by the real taskbar renderer.
static void CheckSpacing(int dpi)
{
    const panel::Scale s{dpi};
    const panel::Palette p(true);
    TrayStrip strip;
    SettingData cfg;
    cfg.show_kps = true;
    Canvas sample(s(120), s(40), p.surface);
    const auto readings = Fixture(120);
    const int x = s(4), y = s(4), h = s(32);
    for (int column : {metrics::Cpu, metrics::Memory})
    {
        cfg.tray_columns = 1 << column;
        for (const auto spacing : Spacings)
        {
            cfg.tray_gap = spacing.columns;
            const int width = strip.Measure(sample.dc, dpi, cfg);
            const CRect rect(x, y, x + width, y + h);
            sample.dc.FillSolidRect(rect, p.surface);
            const CRect hit = strip.Draw(sample.dc, rect, dpi, true, cfg, readings, 6., 6);
            const int gaugeEnd = x + s(4) + s(KpsGauge::Width);
            const int first = gaugeEnd + s(spacing.gauge);
            CHECK(hit.left == x && hit.right == gaugeEnd + s(spacing.gauge) / 2);
            CHECK(hit.PtInRect(CPoint(hit.right - 1, y)) && !hit.PtInRect(CPoint(hit.right, y)));
            const int trackY = rect.bottom - s(2);
            CHECK(sample.dc.GetPixel(first + s(2) - 1, trackY) == p.surface);
            CHECK(sample.dc.GetPixel(first + s(2), trackY) == p.line[column]);

            // Label, number and track must have two balanced gaps. Allow one
            // physical pixel for rounding when an odd height is distributed.
            std::vector<int> gaps;
            int blank = 0;
            for (int row = y; row < rect.bottom; ++row)
            {
                bool ink = false;
                for (int col = first; col < rect.right; ++col)
                    if (sample.dc.GetPixel(col, row) != p.surface) { ink = true; break; }
                if (!ink) ++blank;
                else if (blank) { gaps.push_back(blank); blank = 0; }
            }
            CHECK(gaps.size() == 3 && gaps.front() == 2 * s(1) && blank == 0);
            CHECK(gaps[1] >= s(4) && std::abs(gaps[1] - gaps[2]) <= 1);
        }
    }
}

// Labels, readings and tracks must all share the same rows.
static void CheckAlignment(int dpi)
{
    const panel::Scale s{dpi};
    const panel::Palette p(true);
    TrayStrip strip;
    Canvas canvas(s(136), s(44), p.surface);
    SettingData cfg;
    cfg.tray_gap = 8;
    auto draw = [&](int id, int height) {
        cfg.tray_columns = 1 << id;
        const int width = strip.Measure(canvas.dc, dpi, cfg);
        const CRect r(s(4), s(4), s(4) + width, s(4) + s(height));
        canvas.dc.FillSolidRect(r, p.surface);
        strip.Draw(canvas.dc, r, dpi, true, cfg, Fixture(120), 0., 0);
        std::vector<int> starts;
        bool prev = false;
        for (int y = r.top-1; y <= r.bottom; ++y)
        {
            bool ink = false;
            for (int x = r.left; x < r.right; ++x)
                if (canvas.dc.GetPixel(x,y) != p.surface) { ink = true; break; }
            if (y == r.top-1 || y == r.bottom) CHECK(!ink);
            if (ink && !prev) starts.push_back(y - r.top);
            prev = ink;
        }
        return starts;
    };
    for (int height : {26, 28, 32})
    {
        const auto usage = draw(metrics::Cpu, height);
        CHECK(usage.size() == (height < 28 ? 2 : 3));
        if (height >= 28) CHECK(usage[2] == s(height) - s(2));
        for (int id : {metrics::Download, metrics::Upload})
        {
            const auto rate = draw(id, height);
            CHECK(rate == usage);
        }
    }
}

static void CheckTrayColors()
{
    using namespace panel::motion;
    CHECK(Progress(55, FadeMs, Easing::Entrance) > Progress(55, FadeMs));
    CHECK(Progress(55, FadeMs, Easing::Exit) < Progress(55, FadeMs));
    TrayColor color;
    const panel::Palette p(true);
    CHECK(color.Update(p.text, 0, true) == p.text && !color.Changing());
    CHECK(color.Update(p.warning, 100, true) == p.text && color.Changing());
    const auto mid = color.Update(p.warning, 155, true);
    CHECK(mid != p.text && mid != p.warning);
    CHECK(color.Update(p.critical, 155, true) == mid);
    CHECK(color.Update(p.critical, 265, true) == p.critical && !color.Changing());
    CHECK(color.Update(p.text, 300, false) == p.text && !color.Changing());
}

static void CheckColorPixels(int dpi, bool dark)
{
    const panel::Scale s{dpi};
    const panel::Palette p(dark);
    Canvas canvas(s(80), s(40), p.surface);
    SettingData cfg;
    cfg.tray_columns = 1 << metrics::Cpu;
    TrayStrip strip;
    const int w = strip.Measure(canvas.dc, dpi, cfg);
    const CRect r(s(4), s(4), s(4) + w, s(36));
    const int x = r.left + s(4) + s(2), y = r.bottom - s(2);
    auto draw = [&](int ms, double percent, bool animate=true) {
        auto values = Fixture(120);
        values[metrics::Cpu] = percent;
        canvas.dc.FillSolidRect(r,p.surface);
        strip.Draw(canvas.dc, r, dpi, dark, cfg, values, 0., 0, ms, animate);
        const auto c = canvas.dc.GetPixel(x, y);
        CHECK(canvas.dc.GetPixel(x+s(6), y) == c); // solid across the fill
        return c;
    };
    CHECK(draw(0, 55) == p.line[metrics::Cpu]);
    CHECK(draw(100, 78) == p.line[metrics::Cpu]);
    const auto mid = draw(155, 78);
    CHECK(mid != p.line[metrics::Cpu] && mid != p.warning);
    CHECK(strip.AnimatedBounds().PtInRect(r.CenterPoint()));
    CHECK(strip.AnimatedBounds().PtInRect(CPoint(x,y)));
    CHECK(draw(210, 78) == p.warning && strip.AnimatedBounds().IsRectEmpty());
    CHECK(draw(220, 95) == p.warning);
    CHECK(draw(330, 95) == p.critical && strip.AnimatedBounds().IsRectEmpty());
    CHECK(draw(340, 55, false) == p.line[metrics::Cpu] && strip.AnimatedBounds().IsRectEmpty());
    CHECK(draw(350, 95) == p.line[metrics::Cpu]);
    strip.Draw(canvas.dc, r, dpi, !dark, cfg, Fixture(120), 0., 0, 360, true);
    CHECK(canvas.dc.GetPixel(x,y) == panel::Palette(!dark).line[metrics::Cpu]);
    CHECK(strip.AnimatedBounds().IsRectEmpty());
}

static void CheckNetworkWindows()
{
    metrics::History history;
    metrics::Readings values{};
    metrics::NetworkLoad load{};
    auto record = [&](int second, double down, double up) {
        history.Record({second, {0., 0., 0., 0., down, up}});
    };
    auto read = [&](int now) { CHECK(history.Latest(values, load, now)); };
    record(70, 90., 50.);
    read(70);
    CHECK(load[0] == 90. && load[1] == 50.);
    record(95, 12., 7.);
    record(96, 0., 0.);
    record(97, 6., -1.);
    record(98, 12., 4.);
    record(99, std::numeric_limits<double>::quiet_NaN(), 2.);
    record(100, 100., 100.);
    record(100, 6., 2.); // replaces the same second
    read(100);
    CHECK(values[metrics::Download] == 6. && values[metrics::Upload] == 2.);
    CHECK(load[0] == 6. && load[1] == 2.);
    read(101); // repaint before the next sample must not change color
    CHECK(load[0] == 6. && load[1] == 2.);
    record(101, 8., 4.);
    read(101);
    CHECK(load[0] == 8. && load[1] == 3.);
    read(106);
    CHECK(load[0] == 0. && load[1] == 0.);
    record(125, -1., 1.);
    read(125);
    CHECK(load[0] == 0. && load[1] == 1.);
    record(42, 2., 0.);
    read(42);
    CHECK(load[0] == 2. && load[1] == 0.);
}

static void CheckNetworkPixels(int dpi, bool dark)
{
    const panel::Scale s{dpi};
    const panel::Palette p(dark);
    Canvas canvas(s(80), s(40), p.surface);
    SettingData cfg;
    for (int id : {metrics::Download, metrics::Upload})
    {
        TrayStrip strip;
        cfg.tray_columns = 1 << id;
        const int w = strip.Measure(canvas.dc, dpi, cfg);
        const CRect r(s(4), s(4), s(4) + w, s(4) + s(32));
        const int left = r.left + s(4) + s(2), right = r.right - s(4) - s(2);
        const int y = r.bottom - s(2), d = id - metrics::Download;
        const CRect bar(left, y, right, r.bottom);
        const auto blue = dark ? RGB(69,137,255) : RGB(15,98,254);
        const auto half = dark ? RGB(76,110,169) : RGB(120,161,239);
        const double ref = cfg.reference_mb_s[d];
        auto render = [&](int ms, double fraction, bool animate = false) {
            auto values = Fixture(120);
            values[id] = 12. * metrics::BytesPerMB; // text stays critical
            metrics::NetworkLoad load{};
            load[d] = fraction * ref * metrics::BytesPerMB;
            canvas.dc.FillSolidRect(r, p.surface);
            strip.Draw(canvas.dc, r, dpi, dark, cfg, values, 0., 0, ms, animate, load);
            const auto ink = canvas.dc.GetPixel(left, y);
            for (int x = left; x < right; ++x)
            {
                CHECK(canvas.dc.GetPixel(x, y-1) == p.surface);
                for (int row = y; row < r.bottom; ++row)
                    CHECK(canvas.dc.GetPixel(x, row) == ink);
            }
            CHECK(canvas.dc.GetPixel(left-1,y) == p.surface && canvas.dc.GetPixel(right,y) == p.surface);
            return ink;
        };
        CHECK(render(0, -1.) == p.grid && render(0, 0.) == p.grid);
        CHECK(render(0, std::numeric_limits<double>::infinity()) == p.grid);
        CHECK(render(0, 0.) == (dark ? RGB(82,82,82) : RGB(224,224,224)));
        CHECK(cfg.net_log_strength == 50);
        const auto balanced = render(0, .25);
        const auto balancedFast = render(0, .50);
        const auto slow = render(0, 5./(ref*1024.));
        cfg.net_log_strength = 0;
        const auto linear = render(0, .25);
        CHECK(render(0, .50) == half && render(0, 0.) == p.grid && render(0, 1.) == blue);
        CHECK(slow != render(0, 5./(ref*1024.)));
        cfg.net_log_strength = 100;
        const auto logarithmic = render(0, .25);
        const auto fast = render(0, .50);
        auto channel = [dark](COLORREF color) { return dark ? int(GetBValue(color)) : 255 - GetRValue(color); };
        CHECK(channel(linear) < channel(balanced) && channel(balanced) < channel(logarithmic));
        CHECK(std::abs(2*channel(balanced) - channel(logarithmic) - channel(linear)) <= 2);
        CHECK(channel(balancedFast)-channel(balanced) > 2*(channel(fast)-channel(logarithmic)));
        for (int pct = 0; pct <= 100; ++pct)
        {
            cfg.net_log_strength = pct;
            const auto color = render(0, .25);
            const double expected = channel(linear) + (channel(logarithmic)-channel(linear))*pct/100.;
            CHECK(std::abs(channel(color) - expected) <= 1.);
        }
        CHECK(render(0, 1./257.) == half && render(0, 1.) == blue && render(0, 3.) == blue);
        const auto low = render(0, 5. / (ref * 1024.));
        CHECK(dark ? GetBValue(low) >= 125 : GetRValue(low) <= 171);
        CHECK(low != render(0, 1. / (ref * 1024.)) && low != render(0, 20. / (ref * 1024.)));
        // Walk the entire ramp at equal intervals of color intensity. Small
        // changes at low speeds must be as smooth as those near saturation.
        auto prev = render(0, 0.);
        for (int percent = 1; percent <= 100; ++percent)
        {
            const double fraction = (std::exp2(16. * percent / 100.) - 1.) / 65535.;
            const auto ink = render(0, fraction);
            const int rStep = GetRValue(prev) - GetRValue(ink);
            const int gStep = dark ? GetGValue(ink) - GetGValue(prev) : GetGValue(prev) - GetGValue(ink);
            const int bStep = GetBValue(ink) - GetBValue(prev);
            CHECK(ink != prev && rStep >= 0 && rStep <= 3 && gStep >= 0 && gStep <= 3 && bStep >= 0 && bStep <= 3);
            CHECK(strip.AnimatedBounds().IsRectEmpty());
            prev = ink;
        }
        cfg.reference_mb_s[d] = ref * 2.;
        CHECK(render(20, 2./257.) == half);
        cfg.reference_mb_s[d] = 0.;
        CHECK(render(40, 1.) == p.grid);
        cfg.reference_mb_s[d] = ref;
        CHECK(render(60, 1./1048576., true) != p.grid && strip.AnimatedBounds().IsRectEmpty());
        CHECK(render(70, 0., true) == p.grid && strip.AnimatedBounds().IsRectEmpty());
        CHECK(render(100, 1., true) == p.grid && strip.AnimatedBounds() == bar);
        const auto mid = render(155, 1., true);
        CHECK(mid != p.grid && mid != blue && strip.AnimatedBounds() == bar);
        CHECK(render(210, 1., true) == blue && strip.AnimatedBounds().IsRectEmpty());
        for (int ms : {226, 500, 1000, 2000})
            CHECK(render(ms, 1.2, true) == blue && strip.AnimatedBounds().IsRectEmpty());
        CHECK(render(2010, 0., true) == blue && strip.AnimatedBounds() == bar);
        CHECK(render(2120, 0., true) == p.grid && strip.AnimatedBounds().IsRectEmpty());
        CHECK(render(2130, 1./257.) == half && strip.AnimatedBounds().IsRectEmpty());
        cfg.net_log_strength = 50;
    }
}

void CheckTray()
{
    CheckTrayColors();
    CheckNetworkWindows();
    for (int dpi : {96, 120, 144, 192})
    {
        CheckSpacing(dpi);
        CheckAlignment(dpi);
        CheckColorPixels(dpi, true);
        CheckColorPixels(dpi, false);
        CheckNetworkPixels(dpi, true);
        CheckNetworkPixels(dpi, false);
    }
}
