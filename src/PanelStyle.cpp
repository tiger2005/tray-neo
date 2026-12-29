#include "pch.h"
#include "PanelStyle.h"
#include "CarbonIcons.h"
#pragma comment(lib, "gdiplus.lib")

namespace panel
{
    bool motion::Enabled()
    {
        BOOL enabled = FALSE;
        HIGHCONTRAST hc{ sizeof(hc) };
        return !GetSystemMetrics(SM_REMOTESESSION)
            && SystemParametersInfo(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0) && enabled
            && SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0)
            && !(hc.dwFlags & HCF_HIGHCONTRASTON);
    }

    // @carbon/motion productive curves. CSS time
    // is the curve's x-coordinate, not its Bezier parameter.
    double motion::Progress(ULONGLONG elapsed, int duration, Easing easing)
    {
        if (elapsed == 0) return 0.;
        if (elapsed >= ULONGLONG(duration)) return 1.;
        auto cubic = [](double u, double a, double b) {
            const double v = 1. - u;
            return 3. * u * v * (v * a + u * b) + u * u * u;
        };
        const double x = double(elapsed) / duration;
        const double x1 = easing == Easing::Entrance ? 0. : .2;
        const double x2 = easing == Easing::Exit ? 1. : .38;
        double lo = 0, hi = 1;
        for (int i = 0; i < 15; ++i)
        {
            const double mid = (lo + hi) * .5;
            if (cubic(mid, x1, x2) < x) lo = mid;
            else hi = mid;
        }
        return cubic((lo + hi) * .5, 0., .9);
    }

    static constexpr COLORREF Hex(unsigned hex)
    {
        return RGB(hex >> 16, (hex >> 8) & 255, hex & 255);
    }

    Palette::Palette(bool dark)
    {
        const auto pair = [dark](unsigned night, unsigned day) { return Hex(dark ? night : day); };
        surface = pair(0x161616, 0xf4f4f4);
        layer = pair(0x262626, 0xffffff);
        hover = pair(0x333333, 0xe8e8e8);
        // @carbon/themes 11.88, Gray 100 and Gray 10, first layer.
        border = pair(0x6f6f6f, 0x8d8d8d);
        subtle = pair(0x393939, 0xc6c6c6);
        grid = pair(0x525252, 0xe0e0e0);
        text = pair(0xf4f4f4, 0x161616);
        secondary = pair(0xc6c6c6, 0x525252);
        link = pair(0x78a9ff, 0x0f62fe);
        linkHover = pair(0xa6c8ff, 0x0043ce);
        focus = pair(0xffffff, 0x0f62fe);
        interactive = pair(0x4589ff, 0x0f62fe);
        off = pair(0x6f6f6f, 0x8d8d8d);
        live = pair(0x42be65, 0x24a148);
        caution = Hex(0xf1c21b);
        danger = pair(0xfa4d56, 0xda1e28);
        warning = pair(0xffb784, 0xba4e00);
        critical = pair(0xff8389, 0xda1e28);
        inverse = pair(0xf4f4f4, 0x393939);
        onInverse = pair(0x161616, 0xffffff);
        // Carbon Charts: fixed 4-category (dark option 2, light option 3)
        // and 2-category (option 4) groups. Text uses separate contrast tokens.
        line[metrics::Cpu] = pair(0x4589ff, 0x009d9a);
        line[metrics::Gpu] = pair(0x08bdba, 0x002d9c);
        line[metrics::Memory] = pair(0xd4bbff, 0xa56eff);
        line[metrics::Disk] = pair(0xfff1f1, 0x9f1853);
        line[metrics::Download] = pair(0x4589ff, 0x1192e8);
        line[metrics::Upload] = pair(0xbae6ff, 0x005d5d);
    }

    GraphicsSession::GraphicsSession()
    {
        Gdiplus::GdiplusStartupInput input;
        if (Gdiplus::GdiplusStartup(&m_token, &input, nullptr) != Gdiplus::Ok)
            m_token = 0;
    }

    GraphicsSession::~GraphicsSession()
    {
        if (m_token) Gdiplus::GdiplusShutdown(m_token);
    }

    void Font(CFont& font, int px, int weight, bool mono, bool zh)
    {
        // These are the fonts' GDI family names. The semibold faces are
        // registered as separate families, so never synthesize a bold face.
        const bool bold = weight >= FW_SEMIBOLD;
        const auto* latin = bold ? L"Tray Neo Sans SmBld" : L"Tray Neo Sans";
        const auto* chinese = bold ? L"Tray Neo SC SmBld" : L"Tray Neo SC";
        if (font.GetSafeHandle()) font.DeleteObject();
        font.CreateFont(-px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
            mono ? L"Tray Neo Mono" : zh ? chinese : latin);
    }

    Ink MeasureInk(CDC& dc, CFont& font, wchar_t sample)
    {
        auto* previous = dc.SelectObject(&font);
        TEXTMETRIC tm{};
        dc.GetTextMetrics(&tm);
        MAT2 identity{};
        identity.eM11.value = identity.eM22.value = 1;
        GLYPHMETRICS gm{};
        const DWORD result = ::GetGlyphOutlineW(dc.m_hDC, sample, GGO_METRICS, &gm, 0, nullptr, &identity);
        dc.SelectObject(previous);
        if (result != GDI_ERROR && gm.gmBlackBoxY)
            return { int(tm.tmAscent - gm.gmptGlyphOrigin.y), int(gm.gmBlackBoxY), int(tm.tmHeight) };
        return { int(tm.tmInternalLeading), int(tm.tmAscent - tm.tmInternalLeading), int(tm.tmHeight) };
    }

    void LabelFont::Create(int px, int weight, bool zh)
    {
        Font(*this, px, weight, false, zh);
        ink = {};
        if (zh)
        {
            // Plex SC has unequal padding above and below the visible glyphs.
            // Measure one representative ideograph per face/size for a stable baseline.
            CClientDC dc(nullptr);
            ink = MeasureInk(dc, *this, L'按');
        }
    }

    void Fonts::Create(Scale s, bool zh)
    {
        title.Create(s(16), FW_SEMIBOLD, zh); // heading-compact-02
        label.Create(s(14), FW_NORMAL, zh);   // body-compact-01
        caption.Create(s(12), FW_NORMAL, zh); // label-01
        Font(axis, s(12), FW_NORMAL, true);         // code-01
        Font(value, s(28), FW_NORMAL);             // heading-04
        Font(rate, s(16), FW_SEMIBOLD);            // heading-compact-02
        Font(unit, s(12), FW_NORMAL);              // label-01
        Font(tab, s(14), FW_NORMAL);               // body-compact-01
        Font(activeTab, s(14), FW_SEMIBOLD);       // heading-compact-01
    }

    void Text(CDC& dc, CFont& font, const CString& text, CRect bounds, COLORREF color, UINT align)
    {
        if (bounds.IsRectEmpty()) return;
        auto* old = dc.SelectObject(&font);
        dc.SetTextColor(color);
        dc.DrawText(text, bounds, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | align);
        dc.SelectObject(old);
    }

    void Text(CDC& dc, LabelFont& font, const CString& text, CRect bounds, COLORREF color, UINT align)
    {
        if (font.ink.height && !bounds.IsRectEmpty())
            bounds = font.ink.Bounds(bounds.left, bounds.CenterPoint().y - font.ink.height / 2, bounds.right);
        Text(dc, static_cast<CFont&>(font), text, bounds, color, align);
    }

    int Width(CDC& dc, CFont& font, const CString& text)
    {
        auto* old = dc.SelectObject(&font);
        const int result = dc.GetTextExtent(text).cx;
        dc.SelectObject(old);
        return result;
    }

    void Line(CDC& dc, int x, int y, int w, int h, COLORREF color)
    {
        if (w > 0 && h > 0) dc.FillSolidRect(x, y, w, h, color);
    }

    Rate Speed(double bytes, bool compact)
    {
        if (!metrics::Valid(bytes)) return {L"—", L""};
        static const wchar_t* shortUnits[] = {L"K", L"M", L"G", L"T"};
        static const wchar_t* units[] = {L"KB/s", L"MB/s", L"GB/s", L"TB/s"};
        double v = bytes / 1024.;
        int unit = 0;
        while (v >= 999.5 && unit < 3) { v /= 1024.; ++unit; }
        if (v >= 999.5) return {L"999", compact ? L"T" : L"TB/s"};
        Rate result;
        result.number.Format(unit && v < 9.95 ? L"%.1f" : L"%.0f", v);
        result.unit = compact ? shortUnits[unit] : units[unit];
        return result;
    }

    CString Percent(double value, bool replaceMax)
    {
        if (!metrics::Valid(value)) return L"—";
        if (value >= 100) return replaceMax ? L"MAX" : L"100%";
        CString result;
        result.Format(L"%d%%", static_cast<int>(value));
        return result;
    }

    CString Clock(time_t t)
    {
        tm local{};
        if (localtime_s(&local, &t) != 0) return L"—";
        CString result;
        result.Format(L"%02d:%02d:%02d", local.tm_hour, local.tm_min, local.tm_sec);
        return result;
    }

    void Chevron(CDC& dc, CPoint center, Scale s, bool right, COLORREF color)
    {
        Gdiplus::Graphics g(dc.m_hDC);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::Pen pen(Gdiplus::Color(GetRValue(color), GetGValue(color), GetBValue(color)),
                         1.25f * s.dpi / 96);
        const int dx = right ? s(2) : -s(2);
        Gdiplus::Point line[] = { {center.x - dx, center.y - s(4)}, {center.x + dx, center.y},
                                   {center.x - dx, center.y + s(4)} };
        g.DrawLines(&pen, line, 3);
    }

    void FocusRing(CDC& dc, CRect r, int thickness, COLORREF color)
    {
        for (int i = 0; i < thickness; ++i)
        {
            dc.Draw3dRect(r, color, color);
            r.DeflateRect(1, 1);
        }
    }

    void Marker(CDC& dc, CPoint center, int radius, COLORREF color, COLORREF ring, int rim)
    {
        using namespace Gdiplus;
        Graphics g(dc.m_hDC);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        auto dot = [&](int r, COLORREF c) {
            SolidBrush brush(Color(GetRValue(c), GetGValue(c), GetBValue(c)));
            g.FillEllipse(&brush, center.x - r, center.y - r, 2 * r, 2 * r);
        };
        if (rim) dot(radius + rim, ring);
        dot(radius, color);
    }

    HeaderLayout::HeaderLayout(CRect bounds, Scale s)
    {
        close.SetRect(bounds.right - s(48), 1, bounds.right - 1, s(48) - 1);
        settings.SetRect(bounds.right - s(96), 1, close.left, close.bottom);
        link.SetRect(settings.left - s(92), 1, settings.left, close.bottom);
    }

    void View::Header(const CString& titleText, const CString& period, bool bars, bool live, int actionsWidth) const
    {
        const auto& p = colors;
        const int h = s(48), y = h / 2;
        dc.FillSolidRect(bounds, p.layer);
        Line(dc, 0, 0, bounds.Width(), h, p.surface);
        Line(dc, 0, h - 1, bounds.Width(), 1, p.subtle);
        const HeaderLayout actions(bounds, s);
        if (actions.settings.PtInRect(mouse)) dc.FillSolidRect(actions.settings, p.hover);
        if (actions.close.PtInRect(mouse)) dc.FillSolidRect(actions.close, p.hover);
        carbon::Draw(dc, bars ? carbon::Chart : carbon::Activity, CPoint(s(26), y), s(20), p.text);
        carbon::Draw(dc, carbon::Settings, actions.settings.CenterPoint(), s(20), p.text);
        carbon::Draw(dc, carbon::Close, actions.close.CenterPoint(), s(20), p.text);
        const int right = actions.settings.left - s(16);
        Line(dc, actions.settings.left, s(16), 1, s(16), p.border);
        int left = period.IsEmpty() ? actions.link.left : right - Width(dc, fonts.caption, period);
        if (actionsWidth) left = actions.settings.left - actionsWidth;
        Text(dc, fonts.caption, period, CRect(left - 1, 0, right, h), p.secondary, DT_RIGHT);
        if (live)
        {
            CString status = Label(L"实时", L"Live");
            const int end = left - s(16);
            left = end - Width(dc, fonts.caption, status);
            Text(dc, fonts.caption, status, CRect(left - 1, 0, end, h), p.secondary, DT_RIGHT);
            Marker(dc, CPoint(left - s(12), y), s(4), p.live, 0, 0);
            left -= s(16);
        }
        Text(dc, fonts.title, titleText, CRect(s(44), 0, left - s(8), h), p.text);
    }

    void View::TimeTag(CPoint center, const CString& text, const CRect& limits) const
    {
        int w = Width(dc, fonts.unit, text) + s(16);
        int x = (std::max)(int(limits.left), (std::min)(int(limits.right) - w, int(center.x) - w / 2));
        CRect box(x, center.y - s(11), x + w, center.y + s(11));
        dc.FillSolidRect(box, colors.inverse);
        Text(dc, fonts.unit, text, box, colors.onInverse, DT_CENTER);
    }
}
