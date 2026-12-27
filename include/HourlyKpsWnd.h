#pragma once
#include "PanelPopup.h"
#include "KeyStats.h"

struct HourlyView
{
    static constexpr int Height = 344;
    std::array<unsigned long long, 24> hours{};
    CKeyStats::PeriodCounts counts{};
    int currentHour{};
    void Draw(const panel::View& v) const;
};

class CHourlyKpsWnd : public CPanelPopup
{
protected:
    void Refresh() override;
    void Render(const panel::View& v) const override { m_view.Draw(v); }
private:
    HourlyView m_view;
};
