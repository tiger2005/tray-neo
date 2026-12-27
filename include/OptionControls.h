#pragma once
#include "pch.h"
#include <afxcmn.h>

class COptionsDlg;

// Use real Win32 button roles, keyboard handling, checked states and tab order.
// Only the painting is shared with the native Carbon panel.
class COptionButton final : public CButton
{
public:
    void AttachTo(COptionsDlg* parent, UINT id, DWORD style);
    static bool IsPreviewDirection(UINT id)
    {
        return id == IDC_PREVIEW_DOWNLOAD || id == IDC_PREVIEW_UPLOAD;
    }
protected:
    LRESULT WindowProc(UINT msg, WPARAM w, LPARAM l) override;
private:
    void Paint(CDC& dc);
    COptionsDlg* m_dialog{};
    bool m_hover{};
};

class CStrengthSlider final : public CSliderCtrl
{
public:
    void AttachTo(COptionsDlg* parent, int value);
protected:
    LRESULT WindowProc(UINT msg, WPARAM w, LPARAM l) override;
private:
    void Paint(CDC& dc);
    CRect Track() const;
    int ValueAt(int x) const;
    void Select(int value);
    COptionsDlg* m_dialog{};
    int m_dragOffset{};
};
