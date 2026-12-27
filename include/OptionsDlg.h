#pragma once
#include "DataManager.h"
#include "OptionControls.h"
#include "TrayStrip.h"

class COptionsDlg : public CDialog
{
public:
    COptionsDlg(CWnd* parent, LANGID hostLanguage, bool dark);
    SettingData m_data;

protected:
    BOOL OnInitDialog() override;
    BOOL OnCommand(WPARAM w, LPARAM l) override;
    void OnOK() override;
    void DrawForm(CDC& dc);
    bool TryApply();
    void Arrange(int dpi, const CRect& work);
    afx_msg void OnPaint();
    afx_msg BOOL OnEraseBkgnd(CDC*);
    afx_msg HBRUSH OnCtlColor(CDC* dc, CWnd* wnd, UINT kind);
    afx_msg LRESULT OnDpiChanged(WPARAM w, LPARAM l);
    afx_msg void OnLButtonDown(UINT flags, CPoint point);
    afx_msg void OnHScroll(UINT code, UINT pos, CScrollBar* control);
    DECLARE_MESSAGE_MAP()

private:
    friend class COptionButton;
    friend class CStrengthSlider;
    void Localize();
    CRect Field(int index) const;
    void RefreshPreview();
    void DrawNetworkPreview(CDC& dc, SettingData preview);
    bool ReadFields(SettingData& out, int& error) const;
    const wchar_t* Label(const wchar_t* zh, const wchar_t* en) const { return m_zh ? zh : en; }

    LANGID m_hostLanguage;
    bool m_zh{}, m_dark{}, m_ready{};
    int m_error{ -1 };
    CRect m_previewLabel, m_previewSlash;
    static constexpr int Width = 480, Height = 832, RowTop = 280;
    static constexpr int ThresholdFields = 2 * metrics::Count;
    static constexpr int StrengthField = ThresholdFields + 2, FieldCount = StrengthField + 1;
    static_assert(IDC_THRESHOLD_FIRST + StrengthField == IDC_LOG_STRENGTH, "Keep edit IDs contiguous");
    panel::Scale m_s{96};
    panel::Palette m_p;
    panel::GraphicsSession m_graphics;
    COLORREF m_fieldColor;
    CBrush m_fieldBrush;
    // Cached at the current DPI. Changing the language only selects a set.
    struct FormFonts
    {
        panel::LabelFont heading, body, caption;
        void Create(panel::Scale s, bool zh);
    };
    FormFonts m_latin, m_sc;
    FormFonts& Fonts() { return m_zh ? m_sc : m_latin; }
    CFont m_input;
    COptionButton m_lang[3], m_spacing[_countof(SpacingOptions)];
    COptionButton m_kps, m_max, m_columns[metrics::Count], m_save, m_cancel, m_close;
    CEdit m_fields[FieldCount];
    COptionButton m_previewDown, m_previewUp;
    CStrengthSlider m_strength;
    TrayStrip m_strip;
};
