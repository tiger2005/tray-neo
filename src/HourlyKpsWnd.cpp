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

int HourLayout::At(CPoint point) const
{
    if (!plot.PtInRect(point)) return -1;
    for (int hour = 23; hour >= 0; --hour)
        if (point.x >= Edge(hour)) return hour;
    return -1;
}

void CHourlyKpsWnd::Refresh()
{
    auto& stats = CKeyStats::Instance();
    if (m_view.calendar)
    {
        m_view.activity = stats.GetCalendar();
        if (m_view.cursor <= m_view.activity.today - CKeyStats::DayLimit ||
            m_view.cursor > m_view.activity.today) m_view.cursor = 0;
        return;
    }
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
    v.Header(v.Label(L"按键统计", L"Key activity"), L"", true, !calendar, s(144));
    for (int i = 0; i < 2; ++i)
    {
        const auto tab = Tab(v.bounds, s, i);
        const bool active = (i == int(calendar));
        if (tab.PtInRect(v.mouse)) dc.FillSolidRect(tab, p.hover);
        Text(dc, f.label, i ? v.Label(L"日历", L"Calendar") : v.Label(L"24 小时", L"24 hours"),
             tab, active ? p.text : p.secondary, DT_CENTER);
        if (active) Line(dc, tab.left, tab.bottom - s(2), tab.Width(), s(2), p.interactive);
    }
    if (calendar) { DrawDays(v); return; }
    const HourLayout layout(v.bounds, s);
    const CRect plot = layout.plot;
    const double ceiling = TopTick(*(std::max_element)(hours.begin(), hours.end()));
    const int hover = layout.At(v.mouse);

    const int selected = hover < 0 ? 23 : hover;
    const auto hourAt = [&](int i) { return (currentHour + i + 1) % 24; };
    CString interval;
    interval.Format(L"%02d:00 – %02d:00", hourAt(selected), hourAt(selected + 1));
    const auto caption = hover < 0 ? v.Label(L"每小时按键次数", L"Keystrokes per hour") :
        (layout.DaysAgo(hover, currentHour) ? v.Label(L"昨天 · 查看日历", L"Yesterday · Open calendar")
                                           : v.Label(L"今天 · 查看日历", L"Today · Open calendar"));
    Text(dc, f.caption, caption, CRect(s(16), s(52), s(208), s(80)), hover < 0 ? p.secondary : p.link);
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
        const int x = layout.Edge(i), width = layout.Edge(i + 1) - x, mid = x + width / 2;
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


namespace
{
    tm Date(int serial)
    {
        // A serial represents local calendar fields encoded at UTC midnight.
        const time_t stamp = time_t(serial) * 86400;
        tm result{};
        gmtime_s(&result, &stamp);
        return result;
    }

    int MonthEnd(int first)
    {
        const int next = first + 32;
        return next - Date(next).tm_mday + 1;
    }
}

CalendarLayout::CalendarLayout(panel::Scale scale, int today, int cursor)
    : s(scale), oldest(today - CKeyStats::DayLimit + 1), latest(today),
      selected(cursor ? (std::max)(oldest, (std::min)(today, cursor)) : today)
{
    month = Date(selected);
    start = selected - month.tm_mday + 1;
    end = MonthEnd(start);
    offset = (start + 3) % 7; // Week begins on Monday. Day 0 was a Thursday.
    prev.SetRect(s(216), s(56), s(256), s(96));
    next.SetRect(s(256), s(56), s(296), s(96));
}

CRect CalendarLayout::Cell(int serial) const
{
    const int i = serial - start + offset;
    const int x = 16 + (i % 7) * 40, y = 120 + (i / 7) * 34;
    return CRect(s(x), s(y), s(x + 40), s(y + 34));
}

int CalendarLayout::DayAt(CPoint point) const
{
    for (int day = (std::max)(oldest, start); day < end && day <= latest; ++day)
        if (Cell(day).PtInRect(point)) return day;
    return 0;
}

int CalendarLayout::ShiftMonth(int direction) const
{
    const int first = direction < 0 ? start - Date(start - 1).tm_mday : end;
    const int last = direction < 0 ? start - 1 : MonthEnd(end) - 1;
    if (first > latest || last < oldest) return 0;
    return (std::max)(oldest, (std::min)({latest, last, first + month.tm_mday - 1}));
}

CRect HourlyView::Tab(CRect bounds, panel::Scale s, int index)
{
    const int end = panel::HeaderLayout(bounds, s).settings.left;
    return CRect(end - s(index ? 72 : 144), 1, end - s(index ? 0 : 72), s(48));
}

void HourlyView::DrawDays(const panel::View& v) const
{
    using panel::Line;
    using panel::Text;
    const auto s = v.s;
    const auto& p = v.colors;
    auto& dc = v.dc;
    auto& f = v.fonts;
    const CalendarLayout cal(s, activity.today, cursor);
    const int hover = cal.DayAt(v.mouse);
    const int chosen = hover ? hover : cal.selected;
    const wchar_t* months[] = { L"January", L"February", L"March", L"April", L"May", L"June",
                                 L"July", L"August", L"September", L"October", L"November", L"December" };
    CString title;
    if (v.zh) title.Format(L"%d 年 %d 月", 1900 + cal.month.tm_year, cal.month.tm_mon + 1);
    else title.Format(L"%s %d", months[cal.month.tm_mon], 1900 + cal.month.tm_year);
    Text(dc, f.title, title, CRect(s(16), s(56), s(210), s(96)), p.text);
    for (int dir : {-1, 1})
    {
        const CRect r = dir < 0 ? cal.prev : cal.next;
        const bool enabled = cal.ShiftMonth(dir) != 0;
        if (enabled && r.PtInRect(v.mouse)) dc.FillSolidRect(r, p.hover);
        panel::Chevron(dc, r.CenterPoint(), s, dir > 0, enabled ? p.text : p.border);
    }

    const wchar_t* week[] = { L"一", L"二", L"三", L"四", L"五", L"六", L"日" };
    const wchar_t* names[] = { L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa", L"Su" };
    for (int i = 0; i < 7; ++i)
        Text(dc, f.caption, v.Label(week[i], names[i]), CRect(s(16 + 40*i), s(92), s(56 + 40*i), s(116)),
             p.secondary, DT_CENTER);

    unsigned long long peak = 0;
    int activeDays = 0;
    const auto& days = activity.days;
    for (auto it = days.lower_bound(cal.start); it != days.end() && it->first < cal.end; ++it)
    {
        peak = (std::max)(peak, it->second);
        if (it->second) ++activeDays;
    }
    // Carbon sequential blue 20, 30, 40, 60 and 80. The count is also
    // displayed as text so a date's value never depends on color alone.
    const COLORREF blue[] = { RGB(208,226,255), RGB(166,200,255), RGB(120,169,255),
                              RGB(15,98,254), RGB(0,45,156) };
    for (int day = cal.start; day < cal.end; ++day)
    {
        auto cell = cal.Cell(day);
        cell.DeflateRect(s(2), s(2));
        const auto entry = days.find(day);
        COLORREF ink = day < cal.oldest || day > cal.latest ? p.border : p.secondary;
        if (entry != days.end() && entry->second > 0)
        {
            const int level = (std::min)(4, int(5. * entry->second / peak));
            dc.FillSolidRect(cell, blue[level]);
            ink = level < 3 ? RGB(22,22,22) : RGB(255,255,255);
        }
        else if (entry != days.end()) dc.FillSolidRect(cell, p.subtle);
        else if (day == hover) dc.FillSolidRect(cell, p.hover);
        CString label;
        label.Format(L"%d", day - cal.start + 1);
        Text(dc, f.tab, label, cell, ink, DT_CENTER);
        if (day == activity.today)
            Line(dc, cell.CenterPoint().x-s(5), cell.bottom-s(5), s(10), s(2), ink);
        if (day == chosen)
        {
            cell.InflateRect(s(2), s(2));
            panel::FocusRing(dc, cell, s(2), p.focus);
        }
    }

    Line(dc, s(312), s(64), 1, s(256), p.subtle);
    auto field = [&](int y, int h) { return CRect(s(328), s(y), s(464), s(y+h)); };
    CString selected;
    if (v.zh) selected.Format(L"%d 月 %d 日", cal.month.tm_mon + 1, chosen - cal.start + 1);
    else selected.Format(L"%s %d", months[cal.month.tm_mon], chosen - cal.start + 1);
    Text(dc, f.label, selected, field(64, 24), p.secondary);
    const auto entry = days.find(chosen);
    if (entry == days.end()) Text(dc, f.label, v.Label(L"暂无记录", L"No record"), field(92, 36), p.secondary);
    else
    {
        CString value = CountText(entry->second);
        if (panel::Width(dc, f.value, value) > s(136)) value = ShortCount(double(entry->second));
        Text(dc, f.value, value, field(88, 40), p.text);
    }
    Line(dc, s(328), s(144), s(136), 1, p.subtle);
    Text(dc, f.caption, v.Label(L"月内单日峰值", L"Peak day this month"), field(156, 20), p.secondary);
    Text(dc, f.rate, peak ? CountText(peak) : CString(L"—"), field(178, 22), p.text, DT_END_ELLIPSIS);
    Text(dc, f.caption, v.Label(L"月内活跃天数", L"Active days"), field(216, 20), p.secondary);
    Text(dc, f.rate, CountText(activeDays), field(238, 22), p.text);
    Text(dc, f.caption, v.Label(L"少", L"Low"), field(284, 22), p.secondary);
    Text(dc, f.caption, v.Label(L"多", L"High"), field(284, 22), p.secondary, DT_RIGHT);
    for (int i = 0; i < 5; ++i)
        Line(dc, s(356 + i * 16), s(288), s(14), s(14), blue[i]);
}

void CHourlyKpsWnd::Render(const panel::View& v) const
{
    m_view.Draw(v);
    if (m_focus == Focus::Tabs)
        panel::FocusRing(v.dc, HourlyView::Tab(v.bounds, v.s, int(m_view.calendar)), v.s(2), v.colors.focus);
}

void CHourlyKpsWnd::ShowDays(bool enabled)
{
    if (!enabled) m_view.cursor = 0;
    m_view.calendar = enabled;
    ClearPointer();
    Refresh();
    Invalidate(FALSE);
}

void CHourlyKpsWnd::SelectDay(int serial)
{
    if (!serial) return;
    const int today = m_view.activity.today;
    m_view.cursor = (std::max)(today - CKeyStats::DayLimit + 1, (std::min)(today, serial));
    m_focus = Focus::Content;
    ClearPointer();
    Invalidate(FALSE);
}

CPanelPopup::Target CHourlyKpsWnd::ContentAt(CPoint pt) const
{
    const auto bounds = Client();
    for (int i = 0; i < 2; ++i)
        if (HourlyView::Tab(bounds, m_scale, i).PtInRect(pt)) return {Part::Tab, i};
    if (!m_view.calendar)
    {
        const int hour = HourLayout(bounds, m_scale).At(pt);
        if (hour >= 0) return {Part::Hour, hour};
        return {};
    }
    const CalendarLayout cal(m_scale, m_view.activity.today, m_view.cursor);
    const int day = cal.DayAt(pt);
    if (day) return {Part::Day, day};
    if (cal.prev.PtInRect(pt) && cal.ShiftMonth(-1)) return {Part::Previous, cal.ShiftMonth(-1)};
    if (cal.next.PtInRect(pt) && cal.ShiftMonth(1)) return {Part::Next, cal.ShiftMonth(1)};
    return {};
}

void CHourlyKpsWnd::Activate(Target target)
{
    switch (target.part)
    {
    case Part::Tab: ShowDays(target.index != 0); break;
    case Part::Hour:
        ShowDays(true);
        SelectDay(m_view.activity.today - HourLayout::DaysAgo(target.index, m_view.currentHour));
        break;
    case Part::Previous:
    case Part::Next:
    case Part::Day: SelectDay(target.index); break;
    default: break;
    }
}

bool CHourlyKpsWnd::Key(UINT code)
{
    if (code == 'C' || (m_focus == Focus::Tabs &&
        (code == VK_LEFT || code == VK_RIGHT || code == VK_RETURN || code == VK_SPACE)))
    {
        m_focus = Focus::Tabs;
        ShowDays(!m_view.calendar);
        return true;
    }
    if (!m_view.calendar) return false;
    const CalendarLayout cal(m_scale, m_view.activity.today, m_view.cursor);
    switch (code)
    {
    case VK_LEFT: SelectDay(cal.selected - 1); break;
    case VK_RIGHT: SelectDay(cal.selected + 1); break;
    case VK_UP: SelectDay(cal.selected - 7); break;
    case VK_DOWN: SelectDay(cal.selected + 7); break;
    case VK_PRIOR: SelectDay(cal.ShiftMonth(-1)); break;
    case VK_NEXT: SelectDay(cal.ShiftMonth(1)); break;
    case VK_HOME: SelectDay(cal.latest); break;
    case VK_ESCAPE: m_focus = Focus::Tabs; ShowDays(false); break;
    default: return false;
    }
    return true;
}
