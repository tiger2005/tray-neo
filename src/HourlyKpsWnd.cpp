#include "pch.h"
#include "HourlyKpsWnd.h"

namespace
{
    CString CountText(unsigned long long count)
    {
        CString value;
        value.Format(L"%llu", count);
        for (int i = value.GetLength() - 3; i > 0; i -= 3)
            value.Insert(i, L',');
        return value;
    }

    CString ShortCount(double count)
    {
        CString value;
        const wchar_t* units[] = { L"", L"K", L"M", L"B", L"T" };
        int i = 0;
        while (count >= 1000 && i < 4) { count /= 1000; ++i; }
        value.Format(count == std::floor(count) || count >= 100 ? L"%.0f%s" : L"%.1f%s", count, units[i]);
        return value;
    }

    double TopTick(unsigned long long peak)
    {
        const double raw = (std::max)(4., double(peak)) / 4.;
        const double scale = std::pow(10., std::floor(std::log10(raw)));
        for (int step : {1, 2, 5, 10})
            if (step * scale >= raw) return step * scale * 4.;
        return raw * 4.;
    }

    CString Change(unsigned long long n, unsigned long long previous)
    {
        if (!previous) return L"—";
        const double delta = std::round((double(n) / previous - 1.) * 100.);
        if (delta > 999) return L">999%";
        if (delta == 0) return L"0%";
        CString text;
        text.Format(L"%+.0f%%", delta);
        return text;
    }
}

void CHourlyKpsWnd::Refresh()
{
    auto& stats = CKeyStats::Instance();
    const auto buckets = stats.GetHourlyKps();
    m_view.hours.fill(0);
    const auto size = (std::min)(buckets.size(), m_view.hours.size());
    std::copy(buckets.end() - size, buckets.end(), m_view.hours.end() - size);
    m_view.counts = stats.GetPeriodCounts();
    SYSTEMTIME now;
    GetLocalTime(&now);
    m_view.currentHour = now.wHour;
}

void HourlyView::Draw(const panel::View& v) const
{
    using panel::Line;
    using panel::Text;
    const auto s = v.s;
    auto& dc = v.dc;
    auto& f = v.fonts;
    const auto& p = v.colors;
    v.Header(v.Label(L"按键统计", L"Key activity"), v.Label(L"最近 24 小时", L"Last 24 hours"), true);
    const CRect plot(s(52), s(88), v.bounds.right - s(16), s(224));
    const double ceiling = TopTick(*(std::max_element)(hours.begin(), hours.end()));
    auto edge = [&](int i) { return plot.left + MulDiv(plot.Width(), i, 24); };
    int hover = -1;
    if (plot.PtInRect(v.mouse))
        for (int i = 0; i < 24; ++i)
            if (v.mouse.x >= edge(i)) hover = i;

    const int selected = hover < 0 ? 23 : hover;
    const auto hourAt = [&](int i) { return (currentHour + i + 1) % 24; };
    CString interval;
    interval.Format(L"%02d:00 – %02d:00", hourAt(selected), hourAt(selected + 1));
    Text(dc, f.caption, v.Label(L"每小时按键次数", L"Keystrokes per hour"), CRect(s(16), s(52), s(215), s(80)), p.secondary);
    Text(dc, f.unit, interval, CRect(s(208), s(52), s(352), s(80)), p.secondary, DT_RIGHT);
    CString selectedCount = CountText(hours[selected]);
    if (panel::Width(dc, f.rate, selectedCount) > plot.right - s(360))
        selectedCount = ShortCount(double(hours[selected]));
    Text(dc, f.rate, selectedCount, CRect(s(360), s(52), plot.right, s(80)), p.text, DT_RIGHT);
    for (int step = 0; step <= 4; ++step)
    {
        const int y = plot.bottom - step * plot.Height() / 4;
        Line(dc, plot.left, y, plot.Width(), 1, step ? p.grid : p.border);
        Text(dc, f.axis, ShortCount(ceiling * step / 4), CRect(s(4), y - s(10), plot.left - s(8), y + s(10)), p.secondary, DT_RIGHT);
    }
    for (int i = 0; i < 24; ++i)
    {
        const int x = edge(i), width = edge(i + 1) - x, mid = x + width / 2;
        const COLORREF color = i == 23 ? p.line[metrics::Upload] : p.line[metrics::Download];
        if (i == hover)
            Line(dc, x, plot.top, width, plot.Height(), p.hover);
        if (hours[i])
        {
            const int h = (std::max)(1, int(std::round(plot.Height() * (double(hours[i]) / ceiling))));
            Line(dc, x + s(2), plot.bottom - h, width - 2 * s(2), h, i == hover ? p.text : color);
        }
        if (i % 3 == 0 || i == 23)
        {
            CString label;
            label.Format(L"%02d", hourAt(i));
            Text(dc, f.axis, label, CRect(mid - s(14), plot.bottom + s(3), mid + s(14), s(252)),
                 i == 23 ? color : p.secondary, DT_CENTER);
        }
    }

    const auto& c = counts;
    const unsigned long long values[] = { c.hour, c.day, c.month, c.year };
    const unsigned long long previous[] = { hours[22], c.prev_day, c.prev_month, c.prev_year };
    const wchar_t* captions[] = { v.Label(L"本小时", L"This hour"), v.Label(L"今天", L"Today"),
                                  v.Label(L"本月", L"This month"), v.Label(L"今年", L"This year") };
    const int top = s(256);
    Line(dc, 0, top, v.bounds.Width(), v.bounds.bottom - top, p.surface);
    Line(dc, 0, top, v.bounds.Width(), 1, p.grid);
    for (int i = 0; i < 4; ++i)
    {
        const int x = v.bounds.Width() * i / 4;
        const int left = x + s(14), right = v.bounds.Width() * (i + 1) / 4 - s(6);
        if (i) Line(dc, x, top + s(12), 1, s(64), p.grid);
        Text(dc, f.caption, captions[i], CRect(left, top + s(8), right, top + s(28)), p.secondary);
        CString value = CountText(values[i]);
        if (panel::Width(dc, f.rate, value) > right - left) value = ShortCount(double(values[i]));
        Text(dc, f.rate, value, CRect(left, top + s(27), right, top + s(56)), p.text);
        const auto delta = Change(values[i], previous[i]);
        COLORREF direction = !previous[i] || delta == L"0%" ? p.secondary :
                             values[i] > previous[i] ? p.live : p.critical;
        Text(dc, f.unit, delta, CRect(left, top + s(56), right, top + s(78)), direction);
    }
}
