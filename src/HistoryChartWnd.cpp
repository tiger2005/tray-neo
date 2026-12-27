#include "pch.h"
#include "HistoryChartWnd.h"
#include "CarbonIcons.h"
#include "DataManager.h"

namespace
{
    Gdiplus::Color Ink(COLORREF c, BYTE alpha = 255)
    {
        return Gdiplus::Color(alpha, GetRValue(c), GetGValue(c), GetBValue(c));
    }

    using panel::Line;
    using panel::Text;

    void Controls(const panel::View& v, const HistoryLayout& layout, int selected,
                  double indicator, double thumb)
    {
        using namespace Gdiplus;
        const auto& p = v.colors;
        auto& dc = v.dc;
        const auto s = v.s;
        const CRect link = layout.link;
        const int y = link.CenterPoint().y, x = link.right - s(48);
        Text(dc, v.fonts.caption, v.Label(L"联动", L"Link"), CRect(link.left, link.top, x - s(8), link.bottom), p.secondary, DT_RIGHT);
        const int knob = x + s(8) + int(std::round(s(16) * thumb));
        {
            Graphics g(dc.m_hDC);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            const int r = s(8);
            Pen track(Ink(thumb > .5 ? p.live : p.off), REAL(2 * r));
            track.SetLineCap(LineCapRound, LineCapRound, DashCapFlat);
            g.DrawLine(&track, x + r, y, x + s(24), y);
            SolidBrush white(Color(255,255,255));
            const REAL diameter = REAL(s(10));
            g.FillEllipse(&white, knob - diameter/2, y - diameter/2, diameter, diameter);
        }
        if (thumb > .9)
            carbon::Draw(dc, carbon::Check, CPoint(knob, y), s(10), p.live);

        for (int i = 0; i < ranges::Count; ++i)
        {
            const auto& r = layout.tab[i];
            const bool hot = r.PtInRect(v.mouse);
            auto& font = i == selected ? v.fonts.activeTab : v.fonts.tab;
            Text(dc, font, ranges::All[i].tab, r, (selected == i || hot) ? p.text : p.secondary, DT_CENTER);
            Line(dc, r.left, r.bottom - s(2), r.Width(), s(2), hot ? p.border : p.subtle);
        }
        if (selected < 0) return; // A custom duration is shown beside the axis.
        // Interpolate both ends. Tabs have content-dependent widths, and
        // rounding to device pixels matters at 125% and 150% scaling.
        const int from = (std::max)(0, (std::min)(ranges::Count - 1, int(indicator)));
        const auto& a = layout.tab[from];
        const auto& b = layout.tab[(std::min)(from + 1, ranges::Count - 1)];
        auto tween = [&](int x1, int x2) { return x1 + int(std::round((indicator - from) * (x2 - x1))); };
        const int left = tween(a.left, b.left);
        Line(dc, left, a.bottom - s(2), tween(a.right, b.right) - left, s(2), p.interactive);
    }
}

HistoryLayout::HistoryLayout(CRect client, panel::Scale s)
{
    link = panel::HeaderLayout(client, s).link;
    // Line tabs: 40dp high, 16dp inline padding, 1dp gap, 2dp indicator.
    constexpr int widths[] = { 56, 52, 52, 52, 60, 60, 60, 48 };
    static_assert(_countof(widths) == ranges::Count, "Missing tab width");
    int x = 16;
    for (int i = 0; i < ranges::Count; ++i)
    {
        tab[i].SetRect(s(x), s(48), s(x + widths[i]), s(88));
        x += widths[i] + 1;
    }
    for (int i = 0; i < 5; ++i)
    {
        int top = s(88 + 72 * i);
        rows[i].SetRect(1, top, client.right - 1, i == 4 ? s(460) : s(88 + 72 * (i + 1)));
        plot[i].SetRect(s(128), top + s(12), client.right - s(16), rows[i].bottom - s(12));
    }
    axis.SetRect(plot[0].left, rows[4].bottom, plot[0].right, client.bottom);
}

int HistoryLayout::RangeAt(CPoint pt) const
{
    for (int i = 0; i < ranges::Count; ++i)
        if (tab[i].PtInRect(pt)) return i;
    return -1;
}

double HistoryView::Position(time_t time) const
{
    return 1. - double(m_end - time) / m_seconds;
}

void HistoryView::Prepare(const metrics::History& source, time_t now, int seconds, int pixels)
{
    m_end = now;
    m_seconds = seconds;
    source.Snapshot(m_samples, m_end, seconds);
    m_netMax = 1024;
    for (const auto& sample : m_samples)
        for (int i : {metrics::Download, metrics::Upload})
            if (metrics::Valid(sample.values[i])) m_netMax = (std::max)(m_netMax, sample.values[i]);

    for (int i = 0; i < metrics::Count; ++i)
        m_points[i] = metrics::Reduce(m_samples, i, [&](time_t t) { return int(std::round(Position(t) * pixels)); });
}

void HistoryView::Trace(const panel::View& v, int series, CRect plot, int hover, COLORREF bg) const
{
    using namespace Gdiplus;
    const bool traffic = series >= metrics::Download;
    const auto color = v.colors.line[series];
    const double ceiling = traffic ? m_netMax : 100.;
    auto point = [&](int index) -> PointF {
        const auto& sample = m_samples[index];
        double f = (std::min)(1., sample.values[series] / ceiling);
        return { REAL(plot.left + Position(sample.time) * plot.Width()), REAL(plot.bottom - f * plot.Height()) };
    };
    Graphics g(v.dc.m_hDC);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Pen stroke(Ink(color), 1.5f * v.s.dpi / 96);
    stroke.SetLineJoin(LineJoinRound);
    SolidBrush wash(Ink(color, traffic ? 20 : 27)), dot(Ink(color)), ring(Ink(bg));
    std::vector<PointF> path;
    path.reserve(m_points[series].size() + 2);
    auto flush = [&] {
        if (path.empty()) return;
        if (path.size() == 1)
        {
            const REAL r = REAL(v.s(1));
            g.FillEllipse(&dot, path[0].X - r, path[0].Y - r, 2*r, 2*r);
        }
        else
        {
            const int n = static_cast<int>(path.size());
            path.emplace_back(path.back().X, REAL(plot.bottom));
            path.emplace_back(path.front().X, REAL(plot.bottom));
            g.FillPolygon(&wash, path.data(), n + 2);
            g.DrawLines(&stroke, path.data(), n);
        }
        path.clear();
    };
    for (int i : m_points[series])
    {
        // Break at a real gap, not at the larger interval between reduced points.
        if (i && m_samples[i].time - m_samples[i - 1].time > 2) flush();
        if (metrics::Valid(m_samples[i].values[series])) path.push_back(point(i));
        else flush();
    }
    flush();
    const int marker = hover >= 0 ? hover : static_cast<int>(m_samples.size()) - 1;
    if (marker >= 0 && metrics::Valid(m_samples[marker].values[series]))
    {
        const auto pt = point(marker);
        REAL r = REAL(v.s(hover >= 0 ? 4 : 3));
        REAL edge = r + v.s(1);
        g.FillEllipse(&ring, pt.X - edge, pt.Y - edge, 2*edge, 2*edge);
        g.FillEllipse(&dot, pt.X - r, pt.Y - r, 2*r, 2*r);
    }
}

int HistoryView::HitTest(const HistoryLayout& layout, CPoint mouse, int row) const
{
    if (row < 0 || row >= 5 || m_samples.empty()) return -1;
    const auto r = layout.plot[row];
    if (mouse.x < r.left || mouse.x > r.right || r.Width() < 1) return -1;
    const double step = double(m_seconds) / r.Width();
    const double target = double(m_end) - (r.right - mouse.x) * step;
    if (step <= 1.) return metrics::Nearest(m_samples, target, .55);
    // Several seconds can map to a single pixel. Select the visible trace
    // nearest the pointer, so a one-second maximum is still inspectable.
    int best = -1;
    const bool net = row == metrics::Download;
    double distance = 1e12;
    const double limit = net ? m_netMax : 100.;
    auto it = std::lower_bound(m_samples.begin(), m_samples.end(), target - step * .5,
        [](const metrics::Sample& sample, double t) { return sample.time < t; });
    for (; it != m_samples.end() && it->time <= target + step * .5; ++it)
    {
        for (int id = row; id <= (net ? int(metrics::Upload) : row); ++id)
        {
            if (!metrics::Valid(it->values[id])) continue;
            const double y = r.bottom - r.Height() * (std::min)(1., it->values[id] / limit);
            const double delta = std::abs(mouse.y - y) + std::abs(it->time - target) / step;
            if (delta < distance)
            {
                best = int(it - m_samples.begin());
                distance = delta;
            }
        }
    }
    return best;
}

void HistoryView::Draw(const panel::View& v, bool linked, double indicator, double thumb) const
{
    const auto& p = v.colors;
    auto& dc = v.dc;
    const auto s = v.s;
    const auto m = v.mouse;
    const HistoryLayout layout(v.bounds, s);
    const CRect axis = layout.axis;
    const bool fresh = !m_samples.empty() && m_end - m_samples.back().time <= 2;

    int row = -1, hover = -1, guide = 0;
    if (m.x >= axis.left && m.x <= axis.right)
    {
        for (int i = 0; i < 5; ++i)
            if (layout.rows[i].PtInRect(m)) row = i;
        if (row >= 0)
        {
            hover = HitTest(layout, m, row);
            if (hover >= 0)
                guide = axis.left + int(std::round(Position(m_samples[hover].time) * axis.Width()));
        }
    }
    v.Header(v.Label(L"系统资源", L"System activity"), L"", false, fresh && hover < 0);
    Line(dc, 0, s(48), v.bounds.Width(), s(40), p.surface);
    const int preset = ranges::Preset(m_seconds);
    Controls(v, layout, preset, indicator, thumb);
    const wchar_t* labels[] = { L"CPU", L"GPU", v.Label(L"内存", L"Memory"), v.Label(L"磁盘", L"Disk") };
    for (int i = 0; i < 5; ++i)
    {
        const auto r = layout.rows[i];
        const auto plot = layout.plot[i];
        const bool selected = hover >= 0 && (i == row || linked);
        const int index = selected ? hover : (fresh ? int(m_samples.size()) - 1 : -1);
        const auto value = [&](int id) { return index >= 0 ? m_samples[index].values[id] : -1.; };
        const COLORREF bg = i == row ? p.hover : p.layer;
        dc.FillSolidRect(r, bg);
        if (i == row) Line(dc, 1, r.top, s(2), r.Height(), p.interactive);
        Line(dc, s(16), r.bottom - 1, v.bounds.Width() - s(32), 1, p.grid);
        // All utilization plots use 0 / 50 / 100%. Both rates share one scale.
        for (int y : {int(plot.top), int(plot.CenterPoint().y), int(plot.bottom)})
            Line(dc, plot.left, y, plot.Width(), 1, p.grid);
        for (int j = 1; j < 4; ++j)
            for (int y = plot.top; y < plot.bottom; y += (std::max)(2, s(4)))
                Line(dc, plot.left + plot.Width() * j / 4, y, 1, s(2), p.grid);
        if (selected) Line(dc, guide, plot.top - s(4), 1, plot.Height() + s(8), p.secondary);

        if (i < 4)
        {
            const int y = r.top + s(20);
            static const carbon::Glyph icons[] = { carbon::Chip, carbon::Screen, carbon::Layers, carbon::Disk };
            carbon::Draw(dc, icons[i], CPoint(s(24), y), s(16), p.secondary);
            Text(dc, v.fonts.label, labels[i], CRect(s(40), y - s(12), s(120), y + s(12)), p.secondary);
            CString number = panel::Percent(value(i));
            const bool valid = number.Remove(L'%') != 0;
            const int top = r.top + s(29);
            const COLORREF color = p.text;
            Text(dc, v.fonts.value, number, CRect(s(16), top, s(112), top + s(34)), color);
            if (valid)
            {
                const int unit = s(18) + panel::Width(dc, v.fonts.value, number);
                Text(dc, v.fonts.unit, L"%", CRect(unit, top + s(12), s(112), top + s(30)), p.secondary);
            }
            Trace(v, i, plot, selected ? hover : -1, bg);
        }
        else
        {
            for (int id : {metrics::Download, metrics::Upload})
            {
                bool up = id == metrics::Upload;
                int y = r.CenterPoint().y + (up ? s(14) : -s(14));
                carbon::Draw(dc, up ? carbon::Up : carbon::Down, CPoint(s(24), y), s(16), p.line[id]);
                auto speed = panel::Speed(value(id), false);
                CRect n(s(36), y - s(12), s(72), y + s(12));
                Text(dc, v.fonts.rate, speed.number, n, p.text, DT_RIGHT);
                Text(dc, v.fonts.unit, speed.unit, CRect(s(76), y - s(10), s(119), y + s(12)), p.secondary);
                Trace(v, id, plot, selected ? hover : -1, bg);
            }
        }
    }

    CString axisLabel = v.Label(L"时间", L"Time");
    if (preset < 0) axisLabel.AppendFormat(L" (%ds)", m_seconds);
    Text(dc, v.fonts.caption, axisLabel, CRect(s(16), axis.top, axis.left, axis.bottom), p.secondary);
    if (hover >= 0)
        v.TimeTag(CPoint(guide, axis.CenterPoint().y), panel::Clock(m_samples[hover].time), axis);
    else
    {
        Text(dc, v.fonts.axis, panel::Clock(m_end - m_seconds), axis, p.secondary);
        Text(dc, v.fonts.axis, panel::Clock(m_end - m_seconds / 2), axis, p.secondary, DT_CENTER);
        Text(dc, v.fonts.axis, panel::Clock(m_end), axis, p.secondary, DT_RIGHT);
    }
}

void CHistoryChartWnd::Refresh()
{
    auto& cfg = g_data.settings;
    const auto layout = HistoryLayout(Client(), m_scale);
    m_view.Prepare(m_history, std::time(nullptr), cfg.history_seconds, layout.axis.Width());
}

double CHistoryChartWnd::Tab() const
{
    return m_fromTab + (ranges::Index(g_data.settings.history_seconds) - m_fromTab) * m_progress;
}

double CHistoryChartWnd::Thumb() const
{
    return m_fromThumb + (double(g_data.settings.chart_linked_tooltip) - m_fromThumb) * m_progress;
}

void CHistoryChartWnd::Render(const panel::View& v) const
{
    const auto& cfg = g_data.settings;
    m_view.Draw(v, cfg.chart_linked_tooltip, Tab(), Thumb());
    const HistoryLayout layout(v.bounds, v.s);
    if (m_focus == Focus::Link)
        panel::FocusRing(v.dc, layout.link, v.s(2), v.colors.focus);
    if (m_focus == Focus::Tabs)
        panel::FocusRing(v.dc, layout.tab[ranges::Index(cfg.history_seconds)], v.s(2), v.colors.focus);
}

bool CHistoryChartWnd::ActionAt(CPoint pt) const
{
    HistoryLayout layout(Client(), m_scale);
    return layout.link.PtInRect(pt) || layout.RangeAt(pt) >= 0;
}

void CHistoryChartWnd::SetOptions(int seconds, bool linked)
{
    auto& cfg = g_data.settings;
    if (cfg.history_seconds == seconds && cfg.chart_linked_tooltip == linked) return;
    m_fromTab = ranges::Preset(cfg.history_seconds) < 0 ? ranges::Index(seconds) : Tab();
    m_fromThumb = Thumb();
    const bool toggle = cfg.chart_linked_tooltip != linked;
    cfg.history_seconds = seconds;
    cfg.chart_linked_tooltip = linked;
    g_data.SaveChartOptions();
    Refresh();
    Animate(toggle);
}

void CHistoryChartWnd::Click(CPoint pt)
{
    HistoryLayout layout(Client(), m_scale);
    const auto& cfg = g_data.settings;
    if (layout.link.PtInRect(pt))
        SetOptions(cfg.history_seconds, !cfg.chart_linked_tooltip);
    else
    {
        const int index = layout.RangeAt(pt);
        if (index >= 0) SetOptions(ranges::All[index].seconds, cfg.chart_linked_tooltip);
    }
}

bool CHistoryChartWnd::Key(UINT code)
{
    const auto& cfg = g_data.settings;
    int seconds = cfg.history_seconds;
    if (code == 'L' || ((code == VK_RETURN || code == VK_SPACE) && m_focus == Focus::Link))
    {
        m_focus = Focus::Link;
        SetOptions(seconds, !cfg.chart_linked_tooltip);
        return true;
    }
    switch (code)
    {
    case VK_LEFT:
    case VK_RIGHT: seconds = ranges::Step(seconds, code == VK_RIGHT); break;
    case VK_HOME:  seconds = ranges::All[0].seconds; break;
    case VK_END:   seconds = ranges::All[ranges::Count - 1].seconds; break;
    default: return false;
    }
    m_focus = Focus::Tabs;
    SetOptions(seconds, cfg.chart_linked_tooltip);
    Invalidate(FALSE);
    return true;
}
