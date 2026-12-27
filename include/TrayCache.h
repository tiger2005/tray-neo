#pragma once
#include "MetricHistory.h"
#include <atlimage.h>

struct SettingData;

// Private to one taskbar item. Never hold the host DC between draws.
class TrayCache
{
public:
    static constexpr int Gauge = metrics::Count;
    struct Cell
    {
        CString text;
        COLORREF ink;
        int length = -1; // no bar
        COLORREF bar = CLR_INVALID;
        double level = 0.; // gauge only
    };
    enum class Reuse { None, Reading, All };

    // Begin either restores a complete frame or asks the caller to draw the labels.
    bool Begin(CDC& dc, CRect rect, int dpi, bool dark, const SettingData& cfg);
    void SaveLabels(CDC& dc);
    Reuse Restore(CDC& dc, int id, int left, int right, const Cell& next);
    void Finish(CDC& dc);

private:
    bool Capture(CImage& image, CDC& dc);
    struct Layout
    {
        int width, height, dpi, depth, columns, gap;
        bool dark, gauge, replaceMax;
        bool operator==(const Layout& other) const;
    };
    Layout m_layout{};
    CRect m_rect;
    CImage m_background[2], m_labels, m_frame;
    int m_front{};
    Cell m_cells[metrics::Count + 1];
    bool m_enabled{}, m_valid{}, m_dirty{};
};
