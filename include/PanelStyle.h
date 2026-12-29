#pragma once
#include "pch.h"
#include "MetricHistory.h"
#include <gdiplus.h>

namespace panel
{
    namespace motion
    {
        constexpr int FadeMs = 110, SlideMs = 150, ToggleMs = 70;
        enum class Easing { Standard, Entrance, Exit };
        bool Enabled();
        double Progress(ULONGLONG elapsed, int duration, Easing easing = Easing::Standard);
    }
    constexpr int WidthDp = 480;
    // Carbon Gray 100 / Gray 10. Status colors are independent of series colors.
    struct Palette
    {
        explicit Palette(bool dark);
        COLORREF surface, layer, hover, border, grid, text, secondary, link, linkHover;
        COLORREF focus, interactive, subtle, off, live, caution, danger, warning, critical, inverse, onInverse;
        COLORREF line[metrics::Count];
    };

    struct Scale
    {
        int dpi;
        int operator()(int dp) const { return MulDiv(dp, dpi, 96); }
    };

    void Font(CFont& font, int px, int weight, bool mono = false, bool zh = false);
    struct Ink
    {
        int top{}, height{}, line{};
        CRect Bounds(int left, int y, int right) const
        {
            return CRect(left, y - top, right, y - top + line);
        }
    };
    Ink MeasureInk(CDC& dc, CFont& font, wchar_t sample);

    struct LabelFont : CFont
    {
        void Create(int px, int weight, bool zh);
        Ink ink;
    };
    void Text(CDC& dc, CFont& font, const CString& text, CRect bounds, COLORREF color, UINT align = DT_LEFT);
    void Text(CDC& dc, LabelFont& font, const CString& text, CRect bounds, COLORREF color, UINT align = DT_LEFT);
    int Width(CDC& dc, CFont& font, const CString& text);
    void Line(CDC& dc, int x, int y, int w, int h, COLORREF color);

    struct Fonts
    {
        LabelFont title, label, caption;
        CFont axis, value, rate, unit, tab, activeTab;
        void Create(Scale s, bool zh);
    };

    struct Rate
    {
        CString number;
        CString unit;
    };
    Rate Speed(double bytes, bool compact);
    CString Percent(double value, bool replaceMax = false);
    CString Clock(time_t t);
    void Chevron(CDC& dc, CPoint center, Scale s, bool right, COLORREF color);
    void FocusRing(CDC& dc, CRect r, int thickness, COLORREF color);
    void Marker(CDC& dc, CPoint center, int radius, COLORREF color, COLORREF ring, int rim);

    // One matched startup/shutdown pair for the UI or an offscreen test.
    class GraphicsSession
    {
    public:
        GraphicsSession();
        ~GraphicsSession();
        bool Ready() const { return m_token != 0; }
        GraphicsSession(const GraphicsSession&) = delete;
        GraphicsSession& operator=(const GraphicsSession&) = delete;
    private:
        ULONG_PTR m_token{};
    };

    struct HeaderLayout
    {
        HeaderLayout(CRect bounds, Scale s);
        CRect link, settings, close;
    };

    struct View
    {
        CDC& dc;
        CRect bounds;
        Scale s;
        const Palette& colors;
        Fonts& fonts;
        CPoint mouse;
        bool zh;
        const wchar_t* Label(const wchar_t* cn, const wchar_t* en) const { return zh ? cn : en; }
        void Header(const CString& title, const CString& period, bool bars, bool live = true, int actionsWidth = 0) const;
        void TimeTag(CPoint center, const CString& text, const CRect& limits) const;
    };
}
