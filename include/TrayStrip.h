#pragma once
#include "PanelStyle.h"
#include <atlimage.h>

struct SettingData;
class TrayCache;

// The readout tracks the last complete one-second count immediately.
// Only the arc interpolates between values, at the host's paint rate.
class KpsGauge
{
public:
    static constexpr int Width = 28, Warn = 8, Full = 16;
    int Count() const { return m_count; }
    void Set(int count, ULONGLONG now, bool animate);
    double Level(ULONGLONG now) const;
private:
    int m_count{ -1 };
    double m_from{}, m_to{};
    ULONGLONG m_changed{};
};

// Each frame uses one solid color. Retarget from the current shade if
// another sample arrives before the preceding transition finishes.
class TrayColor
{
public:
    COLORREF Update(COLORREF target, ULONGLONG now, bool animate);
    bool Changing() const { return m_from != m_to; }
private:
    COLORREF m_from{ CLR_INVALID }, m_to{ CLR_INVALID };
    ULONGLONG m_changed{};
};

class TrayStrip
{
public:
    static int FallbackWidth(const SettingData& settings);
    int Measure(CDC& dc, int dpi, const SettingData& settings);
    const CRect& AnimatedBounds() const { return m_animatedBounds; }
    // Returns the hit rectangle of the optional KPS cell, in owner coordinates.
    CRect Draw(CDC& dc, CRect rect, int dpi, bool dark, const SettingData& settings,
               const metrics::Readings& values, double level, int count,
               ULONGLONG now = 0, bool animate = false, const metrics::NetworkLoad& load = {},
               TrayCache* cache = nullptr);
private:
    void Prepare(CDC& dc, int dpi, int height);
    panel::Ink m_labelInk, m_valueInk;
    struct Layout
    {
        struct Span { int left, right; };
        int width{}, gaugeHitEnd{};
        Span gauge{}, slots[metrics::Count]{};
    };
    static Layout Compose(int dpi, const SettingData& settings, int usage, int network);
    Layout Arrange(CDC& dc, int dpi, const SettingData& settings);
    void Gauge(CDC& dc, CRect box, panel::Scale s, const panel::Palette& p,
               double level, const CString& value, COLORREF fill);
    struct ColumnColors { TrayColor reading, bar; };
    ColumnColors m_colors[metrics::Count];
    TrayColor m_gaugeColor;
    CRect m_animatedBounds{ 0, 0, 0, 0 };
    bool m_dark{};
    ULONGLONG m_lastPaint{};
    struct ArcPixel { float angle; BYTE coverage; };
    std::vector<ArcPixel> m_mask;
    CImage m_gauge;
    int m_radius{}, m_thickness{};
    CFont m_label, m_value, m_count;
    int m_size{}, m_labelSize{};
    int m_measuredDpi{};
    int m_defaultWidth{}, m_maxWidth{}, m_netWidth{};
};
