#include "pch.h"
#include "PanelPopup.h"
#include "TrayNeo.h"

namespace
{
    constexpr UINT FocusLeftMessage = WM_APP + 1;
    constexpr UINT_PTR RefreshTimer = 1, MotionTimer = 2;
    using namespace panel::motion;
}

BEGIN_MESSAGE_MAP(CPanelGraphics, CWnd)
    ON_WM_DESTROY()
END_MESSAGE_MAP()

bool CPanelGraphics::Ensure(HWND owner)
{
    if (!owner || ::GetWindowThreadProcessId(owner, nullptr) != ::GetCurrentThreadId()) return false;
    if (GetSafeHwnd() && ::GetParent(m_hWnd) == owner) return m_session != nullptr;

    // If settings were opened first from a different host window, transfer
    // the existing session to the panel owner without stopping GDI+.
    auto session = m_session;
    if (GetSafeHwnd() && !DestroyWindow()) return false;

    // No rendering or input here. Windows destroys this zero-sized child
    // when the host recreates its taskbar or exits.
    const auto cls = AfxRegisterWndClass(0);
    if (!CreateEx(WS_EX_NOPARENTNOTIFY, cls, L"", WS_CHILD | WS_DISABLED,
                  0, 0, 0, 0, owner, nullptr))
        return false;
    if (!session) session = std::make_shared<panel::GraphicsSession>();
    if (!session->Ready())
    {
        DestroyWindow();
        return false;
    }
    m_session = std::move(session);
    return true;
}

std::shared_ptr<panel::GraphicsSession> CPanelGraphics::ForDialog(HWND owner)
{
    // A modal loop can outlive the taskbar. Hold its own reference without
    // changing an active panel's owner. Parentless hosts get a scoped session.
    if (m_session || Ensure(owner)) return m_session;
    return std::make_shared<panel::GraphicsSession>();
}

void CPanelGraphics::OnDestroy()
{
    m_session.reset();
    CWnd::OnDestroy();
}

BEGIN_MESSAGE_MAP(CPanelPopup, CWnd)
    ON_WM_PAINT()
    ON_WM_DESTROY()
    ON_WM_ERASEBKGND()
    ON_WM_TIMER()
    ON_WM_KILLFOCUS()
    ON_MESSAGE(FocusLeftMessage, &CPanelPopup::OnFocusLeft)
    ON_WM_GETDLGCODE()
    ON_WM_KEYDOWN()
    ON_WM_MOUSEMOVE()
    ON_WM_MOUSELEAVE()
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_WM_CAPTURECHANGED()
    ON_WM_CANCELMODE()
    ON_WM_RBUTTONDOWN()
    ON_WM_SETCURSOR()
END_MESSAGE_MAP()

bool CPanelPopup::Open(HWND owner, CRect anchor, bool dark, bool zh, int dpi, int height)
{
    if (m_closing || !::IsWindow(owner) || GetSafeHwnd()) return false;
    MONITORINFO monitor{ sizeof(monitor) };
    if (!GetMonitorInfo(MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST), &monitor))
        return false;
    CRect work(monitor.rcWork);
    CRect bar;
    ::GetWindowRect(owner, &bar);
    // Fit short displays and high scaling without losing the bottom controls.
    const int fit = (std::min)(work.Width() * 96 / panel::WidthDp, work.Height() * 96 / height);
    m_scale.dpi = (std::max)(1, (std::min)(dpi > 0 ? dpi : 96, fit));
    const auto s = m_scale;
    const int w = s(panel::WidthDp), h = s(height), gap = s(8);
    int x = anchor.CenterPoint().x - w / 2;
    int y = bar.top - h - gap;
    if (bar.Height() > bar.Width())
    {
        x = bar.left > work.CenterPoint().x ? bar.left - gap - w : bar.right + gap;
        y = anchor.CenterPoint().y - h / 2;
    }
    else if (y < work.top && bar.bottom + gap + h <= work.bottom)
        y = bar.bottom + gap;
    x = (std::max)(int(work.left), (std::min)(x, int(work.right) - w));
    y = (std::max)(int(work.top), (std::min)(y, int(work.bottom) - h));

    m_owner = owner;
    m_anchor = anchor;
    m_zh = zh;
    m_colors = panel::Palette(dark);
    m_fonts.Create(s, zh);
    m_focus = Focus::None;
    m_mouse = CPoint(-1, -1);
    m_tracking = false;
    m_progress = 1.;
    m_motion = panel::motion::Enabled();
    const CString cls = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursor(nullptr, IDC_ARROW));
    const DWORD flags = WS_EX_TOOLWINDOW | WS_EX_TOPMOST | (m_motion ? WS_EX_LAYERED : 0);
    if (!CreateEx(flags, cls, L"Tray Neo", WS_POPUP, x, y, w, h, owner, 0))
        return false;

    PanelVisible(true);
    Refresh();
    m_refreshMs = RefreshMs();
    SetTimer(RefreshTimer, m_refreshMs, nullptr);
    m_fading = m_motion && ::SetLayeredWindowAttributes(m_hWnd, 0, 0, LWA_ALPHA);
    if (m_motion && !m_fading)
        ::SetWindowLongPtr(m_hWnd, GWL_EXSTYLE, flags & ~WS_EX_LAYERED);
    if (m_fading && !SetTimer(MotionTimer, 15, nullptr))
    {
        ::SetLayeredWindowAttributes(m_hWnd, 0, 255, LWA_ALPHA);
        m_fading = false;
    }
    m_shown = GetTickCount64();
    ShowWindow(SW_SHOW);
    if (GetSafeHwnd()) SetFocus();
    return GetSafeHwnd() != nullptr;
}

void CPanelPopup::Close()
{
    // DestroyWindow can synchronously notify us of lost focus. The same
    // C++ object survives the HWND and is reused by the next Open.
    if (m_closing || !GetSafeHwnd()) return;
    m_closing = true;
    DestroyWindow();
    m_closing = false;
}

void CPanelPopup::OpenSettings()
{
    // The transient popup closes on focus loss. Only the host can own the dialog.
    HWND owner = m_owner;
    Close();
    CTrayNeo::ShowPanelOptions(owner);
}

void CPanelPopup::OnDestroy()
{
    CancelPress();
    PanelVisible(false);
    KillTimer(RefreshTimer);
    KillTimer(MotionTimer);
    CWnd::OnDestroy();
}

CRect CPanelPopup::Client() const
{
    CRect r;
    GetClientRect(r);
    return r;
}

BOOL CPanelPopup::OnEraseBkgnd(CDC*) { return TRUE; }

void CPanelPopup::OnPaint()
{
    CPaintDC target(this);
    CRect r = Client();
    if (r.IsRectEmpty()) return;
    CDC dc;
    CBitmap frame;
    if (!dc.CreateCompatibleDC(&target) || !frame.CreateCompatibleBitmap(&target, r.Width(), r.Height()))
        return;
    auto* old = dc.SelectObject(&frame);
    dc.SetBkMode(TRANSPARENT);
    const panel::View view{ dc, r, m_scale, m_colors, m_fonts, m_mouse, m_zh };
    Render(view);
    if (m_focus == Focus::Settings || m_focus == Focus::Dismiss)
    {
        const panel::HeaderLayout actions(r, m_scale);
        panel::FocusRing(dc, m_focus == Focus::Settings ? actions.settings : actions.close,
                         m_scale(2), m_colors.focus);
    }
    dc.Draw3dRect(r, m_colors.border, m_colors.border);
    target.BitBlt(0, 0, r.Width(), r.Height(), &dc, 0, 0, SRCCOPY);
    dc.SelectObject(old);
}

void CPanelPopup::Animate(bool toggle)
{
    m_duration = toggle ? ToggleMs : SlideMs;
    m_changed = GetTickCount64();
    m_progress = (m_motion && SetTimer(MotionTimer, 15, nullptr)) ? 0. : 1.;
    Invalidate(FALSE);
}

void CPanelPopup::OnTimer(UINT_PTR id)
{
    if (id == RefreshTimer)
    {
        const int interval = RefreshMs();
        if (interval != m_refreshMs && SetTimer(RefreshTimer, interval, nullptr))
            m_refreshMs = interval;
        Refresh();
        Invalidate(FALSE);
    }
    else if (id == MotionTimer)
    {
        const ULONGLONG now = GetTickCount64();
        if (m_fading)
        {
            const double a = Progress(now - m_shown, FadeMs, Easing::Entrance);
            ::SetLayeredWindowAttributes(m_hWnd, 0, static_cast<BYTE>(255 * a + 0.5), LWA_ALPHA);
            m_fading = a < 1.;
        }
        if (m_progress < 1.)
        {
            m_progress = Progress(now - m_changed, m_duration);
            Invalidate(FALSE);
        }
        if (!m_fading && m_progress == 1.) KillTimer(MotionTimer);
    }
    else CWnd::OnTimer(id);
}

void CPanelPopup::OnKillFocus(CWnd* next)
{
    CancelPress();
    CWnd::OnKillFocus(next);
    if (m_closing || !GetSafeHwnd()) return;
    CPoint pt;
    // Let the matching item click toggle or switch the two panels.
    if (next && next->GetSafeHwnd() == m_owner && ::GetCursorPos(&pt) && m_anchor.PtInRect(pt)) return;
    // Let Windows finish transferring focus before destroying this HWND.
    PostMessage(FocusLeftMessage);
}

LRESULT CPanelPopup::OnFocusLeft(WPARAM, LPARAM)
{
    if (::GetFocus() != GetSafeHwnd()) Close();
    return 0;
}

UINT CPanelPopup::OnGetDlgCode() { return DLGC_WANTALLKEYS; }

void CPanelPopup::OnKeyDown(UINT code, UINT repeat, UINT flags)
{
    CancelPress();
    if (code == VK_ESCAPE) { if (!Key(code)) Close(); }
    else if (code == VK_TAB)
    {
        const bool reverse = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
        const Focus first = FirstFocus();
        const Focus last = LastFocus();
        if (m_focus == Focus::None || m_focus == (reverse ? first : last))
            m_focus = reverse ? last : first;
        else
            m_focus = Focus(int(m_focus) + (reverse ? -1 : 1));
        Invalidate(FALSE);
    }
    else if ((code == VK_RETURN || code == VK_SPACE) && m_focus == Focus::Settings) OpenSettings();
    else if ((code == VK_RETURN || code == VK_SPACE) && m_focus == Focus::Dismiss) Close();
    else if (!Key(code)) CWnd::OnKeyDown(code, repeat, flags);
}

void CPanelPopup::OnMouseMove(UINT, CPoint point)
{
    CheckDrag(point);
    if (!m_tracking)
    {
        TRACKMOUSEEVENT e{ sizeof(e), TME_LEAVE, m_hWnd, 0 };
        m_tracking = ::TrackMouseEvent(&e) != FALSE;
    }
    if (m_mouse != point)
    {
        m_mouse = point;
        Invalidate(FALSE);
    }
}

void CPanelPopup::OnMouseLeave()
{
    m_tracking = false;
    m_mouse = CPoint(-1, -1);
    Invalidate(FALSE);
}

CPanelPopup::Target CPanelPopup::TargetAt(CPoint pt) const
{
    const auto bounds = Client();
    if (!bounds.PtInRect(pt)) return {};
    const panel::HeaderLayout actions(bounds, m_scale);
    if (actions.close.PtInRect(pt)) return {Part::Close};
    if (actions.settings.PtInRect(pt)) return {Part::Settings};
    return ContentAt(pt);
}

void CPanelPopup::CancelPress()
{
    m_pressed = {};
    if (m_hWnd && ::GetCapture() == m_hWnd) ::ReleaseCapture();
}

void CPanelPopup::OnCaptureChanged(CWnd* next)
{
    m_pressed = {};
    CWnd::OnCaptureChanged(next);
}

void CPanelPopup::OnCancelMode()
{
    CancelPress();
    CWnd::OnCancelMode();
}

void CPanelPopup::CheckDrag(CPoint pt)
{
    // Keep capture until button-up so a cancelled drag cannot click the taskbar.
    if (m_pressed.part != Part::None && !m_clickArea.PtInRect(pt)) m_pressed = {};
}

void CPanelPopup::OnLButtonDown(UINT, CPoint pt)
{
    const auto target = TargetAt(pt);
    if (target.part == Part::None) return;
    SetFocus();
    SetCapture();
    if (::GetCapture() != m_hWnd) return;
    const int dx = (std::max)(1, ::GetSystemMetricsForDpi(SM_CXDRAG, m_scale.dpi));
    const int dy = (std::max)(1, ::GetSystemMetricsForDpi(SM_CYDRAG, m_scale.dpi));
    m_clickArea.SetRect(pt.x - dx, pt.y - dy, pt.x + dx + 1, pt.y + dy + 1);
    m_pressed = target;
}

void CPanelPopup::OnLButtonUp(UINT, CPoint pt)
{
    if (::GetCapture() != m_hWnd) return;
    CheckDrag(pt);
    const Target target = m_pressed;
    CancelPress();
    if (!GetSafeHwnd() || target.part == Part::None || !(target == TargetAt(pt))) return;
    if (target.part == Part::Close) { Close(); return; }
    if (target.part == Part::Settings) { OpenSettings(); return; }
    m_focus = Focus::None;
    Activate(target);
    Invalidate(FALSE);
}

void CPanelPopup::OnRButtonDown(UINT, CPoint) { Close(); }

BOOL CPanelPopup::OnSetCursor(CWnd*, UINT, UINT)
{
    CPoint pt;
    ::GetCursorPos(&pt);
    ScreenToClient(&pt);
    ::SetCursor(::LoadCursor(nullptr, TargetAt(pt).part == Part::None ? IDC_ARROW : IDC_HAND));
    return TRUE;
}
