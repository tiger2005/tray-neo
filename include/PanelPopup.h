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
    virtual int RefreshMs() const { return 1000; }
    virtual void Render(const panel::View& view) const = 0;
    enum class Part { None, Settings, Close, Tab, Link, Row, Background, Hour, Day, Previous, Next };
    struct Target
    {
        Part part{ Part::None };
        int index{};
        bool operator==(Target other) const { return part == other.part && index == other.index; }
    };
    virtual Target ContentAt(CPoint) const = 0;
    virtual void Activate(Target target) = 0;
    virtual bool Key(UINT) { return false; }
    virtual void PanelVisible(bool) {}
    enum class Focus { None, Link, Settings, Dismiss, Tabs, Content, Background };
    virtual Focus FirstFocus() const { return Focus::Settings; }
    virtual Focus LastFocus() const { return Focus::Dismiss; }
    void ClearPointer() { m_mouse = CPoint(-1, -1); }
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
    afx_msg void OnLButtonUp(UINT flags, CPoint point);
    afx_msg void OnCaptureChanged(CWnd* next);
    afx_msg void OnCancelMode();
    afx_msg void OnRButtonDown(UINT flags, CPoint point);
    afx_msg BOOL OnSetCursor(CWnd*, UINT, UINT);

    Target TargetAt(CPoint pt) const;
    void CancelPress();
    void CheckDrag(CPoint pt);
    Target m_pressed{};
    CRect m_clickArea;
    void OpenSettings();
    HWND m_owner{};
    CRect m_anchor{};
    panel::Palette m_colors{ true };
    panel::Fonts m_fonts;
    bool m_zh{}, m_tracking{}, m_fading{}, m_closing{};
    int m_duration{}, m_refreshMs{};
    ULONGLONG m_shown{}, m_changed{};
    CPoint m_mouse{ -1, -1 };
};
