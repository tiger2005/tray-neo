#include "pch.h"
#include "OptionsDlg.h"
#include "CarbonIcons.h"

namespace
{
    using panel::Line;
    using panel::Text;

    // Carbon button and field tokens on the second layer.
    COLORREF ButtonColor(bool primary, bool dark, bool hover, bool pressed)
    {
        if (primary) return pressed ? RGB(0,45,156) : hover ? RGB(0,80,230) : RGB(15,98,254);
        if (dark) return pressed ? RGB(57,57,57) : hover ? RGB(94,94,94) : RGB(111,111,111);
        return pressed ? RGB(111,111,111) : hover ? RGB(71,71,71) : RGB(57,57,57);
    }
}

void COptionButton::AttachTo(COptionsDlg* parent, UINT id, DWORD style)
{
    m_dialog = parent;
    Create(L"", WS_CHILD | WS_VISIBLE | style, CRect(0,0,1,1), parent, id);
}

LRESULT COptionButton::WindowProc(UINT msg, WPARAM w, LPARAM l)
{
    if (msg == WM_SETCURSOR && LOWORD(l) == HTCLIENT && IsPreviewDirection(GetDlgCtrlID()))
    {
        ::SetCursor(::LoadCursor(nullptr, GetCheck() == BST_CHECKED ? IDC_ARROW : IDC_HAND));
        return TRUE;
    }
    if (msg == WM_ERASEBKGND) return TRUE;
    if (msg == WM_PAINT)
    {
        CPaintDC dc(this);
        Paint(dc);
        return 0;
    }
    if (msg == WM_PRINTCLIENT && w)
    {
        Paint(*CDC::FromHandle(reinterpret_cast<HDC>(w)));
        return 0;
    }
    if (msg == WM_MOUSEMOVE && !m_hover)
    {
        TRACKMOUSEEVENT event{sizeof(event), TME_LEAVE, m_hWnd, 0};
        m_hover = ::TrackMouseEvent(&event) != FALSE;
        Invalidate(FALSE);
    }
    if (msg == WM_MOUSELEAVE) m_hover = false;
    const auto result = CButton::WindowProc(msg, w, l);
    if (GetSafeHwnd() && (msg == WM_MOUSELEAVE || msg == BM_SETCHECK || msg == BM_SETSTATE ||
        msg == WM_SETFOCUS || msg == WM_KILLFOCUS || msg == WM_UPDATEUISTATE || msg == WM_SETTEXT))
        Invalidate(FALSE);
    return result;
}

void COptionButton::Paint(CDC& dc)
{
    const auto& p = m_dialog->m_p;
    const bool dark = m_dialog->m_dark;
    CRect r;
    GetClientRect(r);
    const int id = GetDlgCtrlID();
    const bool pressed = (GetState() & BST_PUSHED) != 0;
    const bool checked = GetCheck() == BST_CHECKED;
    const bool focused = ::GetFocus() == m_hWnd &&
        !(SendMessage(WM_QUERYUISTATE) & UISF_HIDEFOCUS);
    const bool action = id == IDOK || id == IDCANCEL;
    const bool direction = IsPreviewDirection(id);
    auto& fonts = m_dialog->Fonts();
    const auto s = m_dialog->m_s;
    const int y = r.CenterPoint().y;
    CString text;
    GetWindowText(text);
    const int saved = dc.SaveDC();
    dc.SetBkMode(TRANSPARENT);
    const COLORREF bg = action ? ButtonColor(id == IDOK, dark, m_hover, pressed) :
                        m_hover && !direction ? p.hover : p.layer;
    dc.FillSolidRect(r, bg);
    if (direction)
    {
        const COLORREF color = checked || pressed ? p.text : m_hover ? p.linkHover : p.link;
        CRect label = r;
        label.DeflateRect(s(4), 0);
        Text(dc, fonts.caption, text, label, color, DT_CENTER);
        if ((!checked && m_hover) || focused || pressed)
            Line(dc, label.left, y+s(7), label.Width(), (std::max)(1,s(1)), color);
    }
    else if (action)
    {
        Text(dc, fonts.body, text, CRect(s(16), s(14), r.right - s(16), s(34)), RGB(255,255,255));
    }
    else if (id == IDC_CLOSE_OPTIONS)
    {
        carbon::Draw(dc, carbon::Close, r.CenterPoint(), s(20), p.text);
    }
    else
    {
        const bool radio = (id >= IDC_LANGUAGE_AUTO && id <= IDC_LANGUAGE_ENGLISH) ||
                           (id >= IDC_SPACING_FIRST && id < IDC_SPACING_FIRST + 3);
        if (radio)
        {
            const CPoint center(s(10), y);
            panel::Marker(dc, center, s(10) - s(1), bg, p.text, s(1));
            if (checked) panel::Marker(dc, center, s(4), p.text, bg, 0);
        }
        else
        {
            const CRect box(0, y-s(8), s(16), y+s(8));
            if (checked)
            {
                dc.FillSolidRect(box, p.text);
                carbon::Draw(dc, carbon::Check, box.CenterPoint(), s(16), dark ? RGB(22,22,22) : RGB(255,255,255));
            }
            else panel::FocusRing(dc, box, (std::max)(1, s(1)), p.text);
        }
        r.left = s(radio ? 28 : 24);
        Text(dc, id == IDC_LANGUAGE_CHINESE ? m_dialog->m_sc.body : fonts.body, text, r, p.text);
        r.left = 0;
    }
    if (focused && !direction)
    {
        panel::FocusRing(dc, r, s(2), p.focus);
        if (action)
        {
            r.DeflateRect(s(2), s(2));
            panel::FocusRing(dc, r, s(1), RGB(255,255,255));
        }
    }
    dc.RestoreDC(saved);
}

void CStrengthSlider::AttachTo(COptionsDlg* parent, int value)
{
    m_dialog = parent;
    Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_GROUP | TBS_HORZ | TBS_NOTICKS,
           CRect(0,0,1,1), parent, IDC_LOG_SLIDER);
    SetRange(0, 100);
    SetLineSize(1);
    SetPageSize(10);
    SetPos(value);
}

CRect CStrengthSlider::Track() const
{
    CRect r;
    GetClientRect(r);
    const auto s = m_dialog->m_s;
    r.DeflateRect(s(12), 0);
    r.top = r.CenterPoint().y - s(4)/2;
    r.bottom = r.top + s(4);
    return r;
}

int CStrengthSlider::ValueAt(int x) const
{
    const auto track = Track();
    const int width = (std::max)(1, int(track.Width()));
    const int offset = x - track.left - m_dragOffset;
    return MulDiv((std::max)(0, (std::min)(width, offset)), 100, width);
}

void CStrengthSlider::Select(int value)
{
    value = (std::max)(0, (std::min)(100, value));
    if (value == GetPos()) return;
    SetPos(value);
    m_dialog->SendMessage(WM_HSCROLL, MAKEWPARAM(TB_THUMBTRACK, value), reinterpret_cast<LPARAM>(m_hWnd));
}

void CStrengthSlider::Paint(CDC& dc)
{
    CRect r;
    GetClientRect(r);
    const auto s = m_dialog->m_s;
    const auto& p = m_dialog->m_p;
    const bool focused = ::GetFocus() == m_hWnd;
    const bool active = ::GetCapture() == m_hWnd;
    const auto track = Track();
    const int fill = MulDiv(track.Width(), GetPos(), 100);
    dc.FillSolidRect(r, p.layer);
    dc.FillSolidRect(track, m_dialog->m_dark ? p.border : p.subtle);
    Line(dc, track.left, track.top, fill, track.Height(), focused || active ? p.interactive : p.text);
    const CPoint handle(track.left + fill, track.CenterPoint().y);
    if (focused && !active) panel::Marker(dc, handle, s(9), p.layer, p.focus, s(2));
    panel::Marker(dc, handle, s(active ? 10 : 7), active ? p.interactive : p.text, 0, 0);
}

LRESULT CStrengthSlider::WindowProc(UINT msg, WPARAM w, LPARAM l)
{
    switch (msg)
    {
    case WM_ERASEBKGND: return TRUE;
    case WM_PAINT:
    {
        CPaintDC dc(this);
        Paint(dc);
        return 0;
    }
    case WM_PRINTCLIENT:
        if (w) Paint(*CDC::FromHandle(reinterpret_cast<HDC>(w)));
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
    {
        const auto track = Track();
        const int delta = CPoint(l).x - track.left - MulDiv(track.Width(), GetPos(), 100);
        // Grabbing the edge of the handle should not change the value.
        m_dragOffset = std::abs(delta) <= m_dialog->m_s(7) ? delta : 0;
        SetFocus();
        SetCapture();
        Select(ValueAt(CPoint(l).x));
        Invalidate(FALSE);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (::GetCapture() == m_hWnd) Select(ValueAt(CPoint(l).x));
        return 0;
    case WM_LBUTTONUP:
        if (::GetCapture() == m_hWnd)
        {
            Select(ValueAt(CPoint(l).x));
            ::ReleaseCapture();
        }
        return 0;
    case WM_KEYDOWN:
    {
        const int step = (::GetKeyState(VK_SHIFT) & 0x8000) ? 10 : 1;
        switch (w)
        {
        case VK_HOME: Select(0); return 0;
        case VK_END: Select(100); return 0;
        case VK_LEFT: case VK_DOWN: Select(GetPos() - step); return 0;
        case VK_RIGHT: case VK_UP: Select(GetPos() + step); return 0;
        case VK_PRIOR: Select(GetPos() + 10); return 0;
        case VK_NEXT: Select(GetPos() - 10); return 0;
        }
        break;
    }
    }
    const auto result = CSliderCtrl::WindowProc(msg, w, l);
    if (GetSafeHwnd() && (msg == WM_SETFOCUS || msg == WM_KILLFOCUS || msg == WM_CAPTURECHANGED ||
                          msg == TBM_SETPOS)) Invalidate(FALSE);
    return result;
}
