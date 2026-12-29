#pragma once
#include "PanelPopup.h"
#include "KeyStats.h"

struct CalendarLayout
{
    CalendarLayout(panel::Scale scale, int today, int selected);
    CRect Cell(int serial) const;
    int DayAt(CPoint point) const;
    int ShiftMonth(int direction) const;
    panel::Scale s;
    CRect prev, next;
    int start, end, offset, oldest, latest;
    int selected;
    tm month;
};

struct HourLayout
{
    HourLayout(CRect bounds, panel::Scale s)
        : plot(s(52), s(88), bounds.right - s(16), s(224)) {}
    CRect plot;
    int Edge(int hour) const { return plot.left + MulDiv(plot.Width(), hour, 24); }
    int At(CPoint point) const;
    static int DaysAgo(int column, int currentHour) { return 23 - column > currentHour ? 1 : 0; }
};

struct HourlyView
{
    static constexpr int Height = 344;
    std::array<unsigned long long, 24> hours{};
    CKeyStats::PeriodCounts counts{};
    int currentHour{};
    bool calendar{};
    int cursor{}; // zero follows today
    CKeyStats::Calendar activity;
    void Draw(const panel::View& v) const;
    static CRect Tab(CRect bounds, panel::Scale s, int index);
private:
    void DrawDays(const panel::View& v) const;
};

class CHourlyKpsWnd : public CPanelPopup
{
protected:
    void Refresh() override;
    void Render(const panel::View& v) const override;
    Target ContentAt(CPoint pt) const override;
    void Activate(Target target) override;
    bool Key(UINT code) override;
    Focus LastFocus() const override { return m_view.calendar ? Focus::Content : Focus::Tabs; }
    void PanelVisible(bool) override { m_view.calendar = false; m_view.cursor = 0; }
private:
    void ShowDays(bool enabled);
    void SelectDay(int day);
    HourlyView m_view;
};
