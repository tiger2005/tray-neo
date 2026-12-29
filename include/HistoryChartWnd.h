#pragma once
#include "PanelPopup.h"
#include "HistoryRanges.h"
#include "AppUsage.h"

// Geometry is shared by pointer hit tests, drawing and the offscreen checks.
struct HistoryLayout
{
    HistoryLayout(CRect client, panel::Scale scale, int detail = -1);
    CRect background;
    int RowAt(CPoint pt) const;
    CRect tab[ranges::Count], link, rows[5], plot[5], axis;
    int RangeAt(CPoint pt) const;
};

class HistoryView
{
public:
    static constexpr int Height = 492;
    void Prepare(const metrics::History& source, time_t now, int seconds, int pixels);
    struct Detail
    {
        int row;
        const usage::Timeline* history;
    };
    void Draw(const panel::View& v, bool linked, double indicator, double thumb,
              Detail detail = { -1, nullptr }) const;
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
    explicit CHistoryChartWnd(const metrics::History& history, usage::Sampler* apps = nullptr)
        : m_history(history), m_apps(apps) {}
    int DetailRow() const { return m_detail; }
protected:
    void Refresh() override;
    int RefreshMs() const override { return m_history.RefreshMs(); }
    void Render(const panel::View& v) const override;
    void PanelVisible(bool visible) override;
    Focus FirstFocus() const override { return Focus::Link; }
    Focus LastFocus() const override { return m_detail < 0 ? Focus::Content : Focus::Background; }
    Target ContentAt(CPoint pt) const override;
    void Activate(Target target) override;
    bool Key(UINT code) override;
private:
    const metrics::History& m_history;
    HistoryView m_view;
    usage::Sampler* m_apps;
    int m_detail{ -1 }, m_cursor{};
    void Select(int row);
    void ToggleBackground();
    double m_fromTab{}, m_fromThumb{};
    void SetOptions(int seconds, bool linked);
    double Tab() const;
    double Thumb() const;
};
