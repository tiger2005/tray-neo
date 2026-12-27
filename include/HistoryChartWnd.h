#pragma once
#include "PanelPopup.h"
#include "HistoryRanges.h"

// Geometry is shared by pointer hit tests, drawing and the offscreen checks.
struct HistoryLayout
{
    HistoryLayout(CRect client, panel::Scale scale);
    CRect tab[ranges::Count], link, rows[5], plot[5], axis;
    int RangeAt(CPoint pt) const;
};

class HistoryView
{
public:
    static constexpr int Height = 492;
    void Prepare(const metrics::History& source, time_t now, int seconds, int pixels);
    void Draw(const panel::View& v, bool linked, double indicator, double thumb) const;
    int HitTest(const HistoryLayout& layout, CPoint mouse, int row) const;
private:
    time_t m_end{};
    int m_seconds{};
    std::vector<metrics::Sample> m_samples;
    std::array<std::vector<int>, metrics::Count> m_points;
    double m_netMax{};
    double Position(time_t time) const;
    void Trace(const panel::View& v, int series, CRect plot, int hover, COLORREF background) const;
};

class CHistoryChartWnd : public CPanelPopup
{
public:
    explicit CHistoryChartWnd(const metrics::History& history) : m_history(history) {}
protected:
    void Refresh() override;
    void Render(const panel::View& v) const override;
    bool HasChartControls() const override { return true; }
    bool ActionAt(CPoint pt) const override;
    void Click(CPoint pt) override;
    bool Key(UINT code) override;
private:
    const metrics::History& m_history;
    HistoryView m_view;
    double m_fromTab{}, m_fromThumb{};
    void SetOptions(int seconds, bool linked);
    double Tab() const;
    double Thumb() const;
};
