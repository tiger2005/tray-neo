#pragma once
#include "PanelStyle.h"
#include <memory>

// The host has no plugin shutdown callback. Anchor the shared session to
// the UI owner's lifetime, so GDI+ can stop before the DLL is unloaded.
class CPanelGraphics final : private CWnd
{
public:
    bool Ensure(HWND owner);
    std::shared_ptr<panel::GraphicsSession> ForDialog(HWND owner);

private:
    DECLARE_MESSAGE_MAP()
    afx_msg void OnDestroy();
    std::shared_ptr<panel::GraphicsSession> m_session;
};

// Owned by the item, not by its HWND. A closed popup can be opened again.
class CPanelPopup : public CWnd
{
public:
    bool Open(HWND owner, CRect anchor, bool dark, bool zh, int dpi, int height);
    void Close();

protected:
    virtual void Refresh() = 0;
    virtual void Render(const panel::View& view) const = 0;
    virtual void Click(CPoint) {}
    virtual bool Key(UINT) { return false; }
    virtual bool ActionAt(CPoint) const { return false; }
    virtual bool HasChartControls() const { return false; }
    enum class Focus { None, Link, Settings, Dismiss, Tabs };
    Focus m_focus{ Focus::None };
    void Animate(bool toggle);
    CRect Client() const;

    panel::Scale m_scale{ 96 };
    bool m_motion{};
    double m_progress{ 1.0 };

private:
    DECLARE_MESSAGE_MAP()
    afx_msg void OnPaint();
    afx_msg void OnDestroy();
    afx_msg BOOL OnEraseBkgnd(CDC*);
    afx_msg void OnTimer(UINT_PTR id);
    afx_msg void OnKillFocus(CWnd* next);
    afx_msg LRESULT OnFocusLeft(WPARAM, LPARAM);
    afx_msg UINT OnGetDlgCode();
    afx_msg void OnKeyDown(UINT code, UINT repeat, UINT flags);
    afx_msg void OnMouseMove(UINT flags, CPoint point);
    afx_msg void OnMouseLeave();
    afx_msg void OnLButtonDown(UINT flags, CPoint point);
    afx_msg void OnRButtonDown(UINT flags, CPoint point);
    afx_msg BOOL OnSetCursor(CWnd*, UINT, UINT);

    void OpenSettings();
    HWND m_owner{};
    CRect m_anchor{};
    panel::Palette m_colors{ true };
    panel::Fonts m_fonts;
    bool m_zh{}, m_tracking{}, m_fading{}, m_closing{};
    int m_duration{};
    ULONGLONG m_shown{}, m_changed{};
    CPoint m_mouse{ -1, -1 };
};
