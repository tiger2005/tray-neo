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

    CString FormatValue(int row, double value)
    {
        CString text;
        if (row == metrics::Memory)
        {
            const double mb = value / metrics::BytesPerMB;
            if (mb >= 1024) text.Format(L"%.2f GB", mb / 1024);
            else text.Format(L"%.1f MB", mb);
        }
        else if (row == metrics::Disk || row == metrics::Download)
        {
            if (value < 1024) text.Format(L"%.0f B/s", value);
            else
            {
                const auto rate = panel::Speed(value, false);
                text = rate.number + L" " + rate.unit;
            }
        }
        else if (value > 0 && value < .1) text = L"<0.1%";
        else text.Format(L"%.1f%%", value);
        return text;
    }

    void DrawApps(const panel::View& v, int row, const usage::Frame* frame, bool past, bool info)
    {
        const auto s = v.s;
        const auto& p = v.colors;
        auto& dc = v.dc;
        auto& f = v.fonts;
        const auto* list = frame ? &frame->lists[row] : nullptr;
        const bool disk = row == metrics::Disk, dual = disk || row == metrics::Download;
        const int right = v.bounds.right - s(16);
        auto cell = [&](int left, int end, int top) {
            return CRect(s(left), s(top), s(end), s(top + 40));
        };
        Line(dc, 1, s(216), v.bounds.Width()-2, s(256)-s(216), p.subtle);
        Text(dc, f.label, v.Label(L"应用排行", L"Top apps"), cell(16, 172, 216), p.text);
        Text(dc, f.caption, v.Label(L"进程数", L"Processes"), cell(172, 240, 216), p.secondary, DT_RIGHT);
        const wchar_t* labels[] = { L"CPU", L"GPU", v.Label(L"专用字节", L"Private bytes"),
                                   v.Label(L"写入", L"Write"), v.Label(L"上传", L"Upload") };
        if (dual)
            Text(dc, f.caption, disk ? v.Label(L"读取", L"Read") : v.Label(L"下载", L"Download"),
                 cell(250, 352, 216), p.secondary, DT_RIGHT);
        Text(dc, f.caption, labels[row], cell(360, 464, 216), p.secondary, DT_RIGHT);
        if (!list || list->rows.empty())
        {
            const wchar_t* hint = v.Label(L"正在采样…", L"Collecting samples...");
            if (!list && past) hint = v.Label(L"此时没有应用记录", L"No app sample at this time");
            if (list && list->status == usage::Status::Unavailable)
                hint = v.Label(L"系统未提供此项应用数据", L"App counters unavailable");
            if (list && list->status == usage::Status::MissingReader)
                hint = v.Label(L"缺少 TrayNeoNet-x64.exe", L"TrayNeoNet-x64.exe is missing");
            if (list && list->status == usage::Status::UnknownAdapter)
                hint = v.Label(L"等待主程序的网卡信息", L"Waiting for the host interface");
            if (list && list->status == usage::Status::FilterUnavailable)
                hint = v.Label(L"无法统计所选网卡的应用流量", L"App counters unavailable for this interface");
            if (list && list->status == usage::Status::AccessDenied)
                hint = v.Label(L"没有按网卡统计流量的权限", L"No permission to measure per-interface usage");
            if (list && list->status == usage::Status::Ready)
                hint = v.Label(L"本次采样没有活动", L"No activity in this sample");
            Text(dc, f.label, hint, CRect(s(16), s(256), right, s(456)), p.secondary, DT_CENTER);
        }
        else
        {
            int top = 256;
            for (const auto& app : list->rows)
            {
                const CRect band = cell(1, 479, top);
                if (band.PtInRect(v.mouse)) dc.FillSolidRect(band, p.hover);
                Text(dc, f.label, app.name.c_str(), cell(16, 176, top), p.text, DT_END_ELLIPSIS);
                CString count;
                count.Format(L"%d", app.processes);
                Text(dc, f.axis, count, cell(184, 240, top), p.secondary, DT_RIGHT);
                if (dual)
                    Text(dc, f.tab, FormatValue(row, app.first), cell(250, 352, top), p.text, DT_RIGHT);
                else
                {
                    const int x = s(264), y = band.CenterPoint().y - s(2);
                    const int width = s(88);
                    Line(dc, x, y, width, s(4), p.subtle);
                    Line(dc, x, y, (std::max)(1, int(std::round(width * app.first / list->rows[0].first))),
                         s(4), p.line[row]);
                }
                Text(dc, f.tab, FormatValue(row, dual ? app.second : app.first), cell(360, 464, top), p.text, DT_RIGHT);
                Line(dc, s(16), band.bottom - 1, right - s(16), 1, p.subtle);
                top += 40;
            }
        }

        const wchar_t* notes[] = {
            v.Label(L"占全部逻辑处理器的比例", L"Share of total CPU capacity"),
            v.Label(L"各应用最忙的 GPU 引擎", L"Busiest GPU engine per app"),
            v.Label(L"应用独占的提交内存", L"Private committed memory"),
            v.Label(L"进程总 I/O，含非磁盘读写", L"Process I/O includes non-disk transfers"),
            v.Label(L"全部网卡，按收发总速率排序", L"All interfaces, sorted by combined rate")
        };
        const CRect footer(s(16), s(456), s(336), v.bounds.bottom);
        Line(dc, 1, footer.top, v.bounds.Width() - 2, footer.Height() - 1, p.surface);
        CString note = notes[row];
        if (row == metrics::Download)
        {
            if (!list || list->status == usage::Status::UnknownAdapter)
                note = v.Label(L"跟随主程序的网络连接", L"Follow the host connection");
            else if (frame->adapter)
            {
                note = frame->adapter->c_str();
                note += v.Label(L" · 按收发总速率排序", L" · Combined rate");
            }
        }
        if (info) note = v.Label(L"关闭面板后继续采样，仅在内存保留 1 小时",
                                 L"Keep sampling while closed. Last hour in memory.");
        Text(dc, f.caption, note, footer, p.secondary, DT_END_ELLIPSIS);
    }

    void Toggle(const panel::View& v, CRect link, const wchar_t* caption, double thumb)
    {
        using namespace Gdiplus;
        const auto& p = v.colors;
        auto& dc = v.dc;
        const auto s = v.s;
        const int y = link.CenterPoint().y, x = link.right - s(48);
        Text(dc, v.fonts.caption, caption, CRect(link.left, link.top, x - s(8), link.bottom), p.secondary, DT_RIGHT);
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

    }

    void Controls(const panel::View& v, const HistoryLayout& layout, int selected,
                  double indicator, double thumb, bool detail)
    {
        using namespace Gdiplus;
        const auto& p = v.colors;
        auto& dc = v.dc;
        const auto s = v.s;
        const auto link = layout.link;
        if (detail)
        {
            const auto ink = link.PtInRect(v.mouse) ? p.linkHover : p.link;
            const auto back = v.Label(L"返回概览", L"All charts");
            const int right = link.right - s(16);
            panel::Chevron(dc, {right - panel::Width(dc, v.fonts.caption, back) - s(12), link.CenterPoint().y},
                           s, false, ink);
            Text(dc, v.fonts.caption, back, CRect(link.left, link.top, right, link.bottom), ink, DT_RIGHT);
        }
        else Toggle(v, link, v.Label(L"联动", L"Link"), thumb);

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

HistoryLayout::HistoryLayout(CRect client, panel::Scale s, int detail)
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
        if (detail >= 0)
        {
            rows[i].SetRectEmpty();
            plot[i].SetRectEmpty();
            if (i == detail)
            {
                rows[i].SetRect(1, s(88), client.right - 1, s(184));
                plot[i].SetRect(s(128), s(104), client.right - s(16), s(168));
            }
            continue;
        }
        int top = s(88 + 72 * i);
        rows[i].SetRect(1, top, client.right - 1, i == 4 ? s(460) : s(88 + 72 * (i + 1)));
        plot[i].SetRect(s(128), top + s(12), client.right - s(16), rows[i].bottom - s(12));
    }
    axis.SetRect(s(128), detail < 0 ? rows[4].bottom : s(184), client.right - s(16),
                 detail < 0 ? client.bottom : s(216));
    background.SetRect(client.right - s(144), s(456), client.right - 1, client.bottom);
}

int HistoryLayout::RowAt(CPoint pt) const
{
    for (int i = 0; i < usage::Charts; ++i)
        if (rows[i].PtInRect(pt)) return i;
    return -1;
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
        if (i && !m_samples[i - 1].Fresh(m_samples[i].time)) flush();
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

void HistoryView::Draw(const panel::View& v, bool linked, double indicator, double thumb, Detail detail) const
{
    const auto& p = v.colors;
    auto& dc = v.dc;
    const auto s = v.s;
    const auto m = v.mouse;
    const HistoryLayout layout(v.bounds, s, detail.row);
    const bool expanded = detail.row >= 0;
    const CRect axis = layout.axis;
    const bool fresh = !m_samples.empty() && m_samples.back().Fresh(m_end);

    const int row = layout.RowAt(m);
    const int hover = HitTest(layout, m, row);
    const int guide = hover < 0 ? 0 : axis.left + int(std::round(Position(m_samples[hover].time) * axis.Width()));
    v.Header(v.Label(L"系统资源", L"System activity"), L"", false, fresh && hover < 0);
    Line(dc, 0, s(48), v.bounds.Width(), s(40), p.surface);
    const int preset = ranges::Preset(m_seconds);
    Controls(v, layout, preset, indicator, thumb, expanded);
    const wchar_t* labels[] = { L"CPU", L"GPU", v.Label(L"内存", L"Memory"), v.Label(L"磁盘", L"Disk") };
    for (int i = 0; i < 5; ++i)
    {
        if (expanded && i != detail.row) continue;
        const auto r = layout.rows[i];
        const auto plot = layout.plot[i];
        const bool selected = hover >= 0 && (i == row || linked);
        const int index = selected ? hover : (fresh ? int(m_samples.size()) - 1 : -1);
        const auto value = [&](int id) { return index >= 0 ? m_samples[index].values[id] : -1.; };
        const COLORREF bg = i == row && !expanded ? p.hover : p.layer;
        dc.FillSolidRect(r, bg);
        if (i == row && !expanded)
        {
            Line(dc, 1, r.top, s(2), r.Height(), p.interactive);
            panel::Chevron(dc, {s(112), r.CenterPoint().y}, s, true, p.link);
        }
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
            const int y = r.CenterPoint().y - s(16);
            static const carbon::Glyph icons[] = { carbon::Chip, carbon::Screen, carbon::Layers, carbon::Disk };
            carbon::Draw(dc, icons[i], CPoint(s(24), y), s(16), p.secondary);
            Text(dc, v.fonts.label, labels[i], CRect(s(40), y - s(12), s(120), y + s(12)), p.secondary);
            CString number = panel::Percent(value(i));
            const bool valid = number.Remove(L'%') != 0;
            const int top = r.CenterPoint().y - s(7);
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
    if (expanded)
    {
        const bool gap = row >= 0 && m.x >= axis.left && m.x <= axis.right && hover < 0;
        const int index = hover >= 0 ? hover : (!gap && fresh ? int(m_samples.size()) - 1 : -1);
        const time_t t = index < 0 ? 0 : m_samples[index].time;
        const bool past = hover >= 0 || gap;
        // A live reading can arrive a few milliseconds before its app sample.
        // Only live mode may reuse a recent sample. Hover always matches the chart time.
        const auto frame = detail.history && index >= 0 ? detail.history->At(t, past ? 0 : m_samples[index].maxAge) : nullptr;
        DrawApps(v, detail.row, frame.get(), past, layout.background.PtInRect(m));
        Toggle(v, layout.background, v.Label(L"后台采样", L"Background"), thumb);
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
    const bool on = m_detail < 0 ? g_data.settings.chart_linked_tooltip : m_apps && m_apps->Background();
    return m_fromThumb + (double(on) - m_fromThumb) * m_progress;
}

void CHistoryChartWnd::Render(const panel::View& v) const
{
    const auto& cfg = g_data.settings;
    m_view.Draw(v, cfg.chart_linked_tooltip, Tab(), Thumb(),
                {m_detail, m_apps ? &m_apps->History() : nullptr});
    const HistoryLayout layout(v.bounds, v.s, m_detail);
    if (m_focus == Focus::Content)
        panel::FocusRing(v.dc, layout.rows[m_cursor], v.s(2), v.colors.focus);
    if (m_focus == Focus::Background)
        panel::FocusRing(v.dc, layout.background, v.s(2), v.colors.focus);
    if (m_focus == Focus::Link)
        panel::FocusRing(v.dc, layout.link, v.s(2), v.colors.focus);
    if (m_focus == Focus::Tabs)
        panel::FocusRing(v.dc, layout.tab[ranges::Index(cfg.history_seconds)], v.s(2), v.colors.focus);
}

CPanelPopup::Target CHistoryChartWnd::ContentAt(CPoint pt) const
{
    const HistoryLayout layout(Client(), m_scale, m_detail);
    if (layout.link.PtInRect(pt)) return {Part::Link, m_detail};
    if (m_detail >= 0 && layout.background.PtInRect(pt)) return {Part::Background, m_detail};
    const int range = layout.RangeAt(pt);
    if (range >= 0) return {Part::Tab, range};
    const int row = layout.RowAt(pt);
    if (row >= 0) return {Part::Row, row};
    return {};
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

void CHistoryChartWnd::PanelVisible(bool visible)
{
    m_detail = -1;
    m_cursor = 0;
    if (m_apps) m_apps->Visible(visible);
}

void CHistoryChartWnd::Select(int row)
{
    if (row >= 0) m_cursor = row;
    m_detail = row;
    m_progress = 1.;
    ClearPointer();
    Invalidate(FALSE);
}

void CHistoryChartWnd::ToggleBackground()
{
    if (!m_apps) return;
    m_fromTab = Tab();
    m_fromThumb = Thumb();
    g_data.settings.background_sampling = !m_apps->Background();
    m_apps->Background(g_data.settings.background_sampling);
    g_data.SaveChartOptions();
    Animate(true);
}

void CHistoryChartWnd::Activate(Target target)
{
    const auto& cfg = g_data.settings;
    switch (target.part)
    {
    case Part::Row: Select(m_detail >= 0 ? -1 : target.index); break;
    case Part::Background: ToggleBackground(); break;
    case Part::Link:
        if (m_detail >= 0) Select(-1);
        else SetOptions(cfg.history_seconds, !cfg.chart_linked_tooltip);
        break;
    case Part::Tab: SetOptions(ranges::All[target.index].seconds, cfg.chart_linked_tooltip); break;
    default: break;
    }
}

bool CHistoryChartWnd::Key(UINT code)
{
    const auto& cfg = g_data.settings;
    int seconds = cfg.history_seconds;
    const bool enter = code == VK_RETURN || code == VK_SPACE;
    if (m_detail >= 0 && (code == VK_ESCAPE || code == VK_BACK ||
        (enter && (m_focus == Focus::Link || m_focus == Focus::Content))))
    {
        m_focus = Focus::Content;
        Select(-1);
        return true;
    }
    if (m_detail >= 0 && enter && m_focus == Focus::Background)
    {
        ToggleBackground();
        return true;
    }
    if (m_detail < 0 && enter && m_focus == Focus::Content)
    {
        Select(m_cursor);
        return true;
    }
    if (code == VK_DOWN || code == VK_UP)
    {
        const int delta = code == VK_DOWN ? 1 : -1;
        m_cursor = m_focus != Focus::Content && m_detail < 0 ? (delta == 1 ? 0 : usage::Charts - 1)
                   : (m_cursor + delta + usage::Charts) % usage::Charts;
        m_focus = Focus::Content;
        if (m_detail >= 0) Select(m_cursor);
        Invalidate(FALSE);
        return true;
    }
    if (m_detail < 0 && (code == 'L' || (enter && m_focus == Focus::Link)))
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
