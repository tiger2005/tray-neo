#include "pch.h"
#include "OptionsDlg.h"

namespace
{
    constexpr int ErrorNone = -1, ErrorEmpty = -2;
    constexpr int RowHeight = 40;
    constexpr UINT FirstField = IDC_THRESHOLD_FIRST;
    using panel::Line;
    using panel::Text;

    CRect WorkAreaFor(HMONITOR monitor)
    {
        MONITORINFO info{sizeof(info)};
        if (::GetMonitorInfo(monitor, &info)) return CRect(info.rcWork);
        CRect work;
        ::SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0);
        return work;
    }
}

BEGIN_MESSAGE_MAP(COptionsDlg, CDialog)
    ON_WM_PAINT()
    ON_WM_ERASEBKGND()
    ON_WM_CTLCOLOR()
    ON_WM_LBUTTONDOWN()
    ON_WM_HSCROLL()
    ON_MESSAGE(WM_DPICHANGED, &COptionsDlg::OnDpiChanged)
END_MESSAGE_MAP()

COptionsDlg::COptionsDlg(CWnd* parent, LANGID hostLanguage, bool dark)
    : CDialog(IDD_OPTIONS_DIALOG, parent), m_hostLanguage(hostLanguage), m_dark(dark), m_p(dark),
      m_fieldColor(dark ? RGB(57,57,57) : RGB(244,244,244)), m_fieldBrush(m_fieldColor)
{
}

BOOL COptionsDlg::OnInitDialog()
{
    CDialog::OnInitDialog();
    // Buffer the dialog together with its native edits and buttons.
    ModifyStyleEx(0, WS_EX_COMPOSITED);
    for (int i = 0; i < int(_countof(m_lang)); ++i)
    {
        m_lang[i].AttachTo(this, IDC_LANGUAGE_AUTO + i, BS_AUTORADIOBUTTON | (i ? 0 : WS_GROUP));
        m_lang[i].SetCheck(i == static_cast<int>(m_data.language) ? BST_CHECKED : BST_UNCHECKED);
    }
    for (int i = 0; i < int(_countof(m_spacing)); ++i)
    {
        m_spacing[i].AttachTo(this, IDC_SPACING_FIRST + i, BS_AUTORADIOBUTTON | (i ? 0 : WS_GROUP));
        m_spacing[i].SetCheck(m_data.tray_gap == SpacingOptions[i].columns ? BST_CHECKED : BST_UNCHECKED);
    }
    m_kps.AttachTo(this, IDC_SHOW_KPS_CHECK, BS_AUTOCHECKBOX | WS_GROUP | WS_TABSTOP);
    m_max.AttachTo(this, IDC_REPLACE_MAX_CHECK, BS_AUTOCHECKBOX | WS_TABSTOP);
    m_kps.SetCheck(m_data.show_kps);
    m_max.SetCheck(m_data.tray_replace_max);
    auto createField = [&](int k, double initial) {
        auto& edit = m_fields[k];
        edit.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_RIGHT,
                    CRect(0,0,1,1), this, FirstField + k);
        edit.SetLimitText(24);
        CString value;
        value.Format(L"%.15g", initial);
        edit.SetWindowText(value);
    };
    for (int i = 0; i < metrics::Count; ++i)
    {
        m_columns[i].AttachTo(this, IDC_COLUMN_FIRST + i, BS_AUTOCHECKBOX | WS_GROUP | WS_TABSTOP);
        m_columns[i].SetCheck(m_data.Visible(i));
        createField(2*i, m_data.thresholds[i].warning);
        createField(2*i+1, m_data.thresholds[i].critical);
    }
    for (int d = 0; d < 2; ++d)
        createField(ThresholdFields + d, m_data.reference_mb_s[d]);
    // One native radio group gives the switcher a single Tab stop and arrow navigation.
    m_previewDown.AttachTo(this, IDC_PREVIEW_DOWNLOAD, BS_AUTORADIOBUTTON | WS_GROUP);
    m_previewUp.AttachTo(this, IDC_PREVIEW_UPLOAD, BS_AUTORADIOBUTTON);
    const bool uploadOnly = !m_data.Visible(metrics::Download) && m_data.Visible(metrics::Upload);
    (uploadOnly ? m_previewUp : m_previewDown).SetCheck(BST_CHECKED);
    m_strength.AttachTo(this, m_data.net_log_strength);
    createField(StrengthField, m_data.net_log_strength);
    m_cancel.AttachTo(this, IDCANCEL, BS_PUSHBUTTON | WS_GROUP | WS_TABSTOP);
    m_save.AttachTo(this, IDOK, BS_DEFPUSHBUTTON | WS_TABSTOP);
    m_close.AttachTo(this, IDC_CLOSE_OPTIONS, BS_PUSHBUTTON | WS_TABSTOP);
    SetDefID(IDOK);
    const HWND parent = ::GetWindow(m_hWnd, GW_OWNER);
    const HWND anchor = parent ? parent : m_hWnd;
    Arrange(::GetDpiForWindow(anchor), WorkAreaFor(::MonitorFromWindow(anchor, MONITOR_DEFAULTTONEAREST)));
    m_ready = true;
    m_lang[static_cast<int>(m_data.language)].SetFocus();
    return FALSE;
}

CRect COptionsDlg::Field(int index) const
{
    if (index == StrengthField)
        return CRect(m_s(384), m_s(632), m_s(464), m_s(664));
    if (index >= ThresholdFields)
    {
        const int left = index == ThresholdFields ? 16 : 248;
        return CRect(m_s(left), m_s(552), m_s(left + 216), m_s(584));
    }
    const int x = index % 2 ? 352 : 224;
    const int y = RowTop + index / 2 * RowHeight + 4;
    return CRect(m_s(x), m_s(y), m_s(x + 112), m_s(y + 32));
}

void COptionsDlg::FormFonts::Create(panel::Scale s, bool zh)
{
    heading.Create(s(20), FW_NORMAL, zh);
    body.Create(s(14), FW_NORMAL, zh);
    caption.Create(s(12), FW_NORMAL, zh);
}

void COptionsDlg::Arrange(int dpi, const CRect& work)
{
    const int fit = (std::min)(int(work.Width() * 96 / Width), int(work.Height() * 96 / Height));
    m_s.dpi = (std::max)(1, (std::min)(dpi > 0 ? dpi : 96, fit));
    const auto s = m_s;
    const int w = s(Width), h = s(Height);
    SetWindowPos(nullptr, work.CenterPoint().x - w/2, work.CenterPoint().y - h/2, w, h,
                 SWP_NOACTIVATE | SWP_NOZORDER);
    auto place = [&](CWnd& ctrl, int x, int y, int right, int bottom) {
        ctrl.MoveWindow(CRect(s(x),s(y),s(right),s(bottom)), FALSE);
    };
    m_close.MoveWindow(CRect(s(Width - 48), 1, w - 1, s(48)), FALSE);
    auto placeRow = [&](auto& buttons, int top) {
        int left = 128;
        for (auto& button : buttons)
        {
            place(button, left, top, left + 104, top + 32);
            left += 112;
        }
    };
    placeRow(m_lang, 56);
    placeRow(m_spacing, 96);
    place(m_kps, 16, 212, 240, 244);
    place(m_max, 248, 212, 464, 244);
    place(m_strength, 24, 632, 344, 664);
    panel::Font(m_input, s(14), FW_NORMAL);
    m_latin.Create(s, false);
    m_sc.Create(s, true);
    CClientDC dc(this);
    auto* previous = dc.SelectObject(&m_input);
    const int line = dc.GetTextExtent(L"123").cy;
    dc.SelectObject(previous);
    for (int i = 0; i < metrics::Count; ++i)
    {
        const int y = RowTop + i * RowHeight;
        place(m_columns[i], 16, y+1, 212, y + RowHeight - 1);
    }
    for (int k = 0; k < FieldCount; ++k)
    {
        auto rect = Field(k);
        rect.DeflateRect(s(16), 0);
        rect.top = rect.CenterPoint().y - line / 2;
        rect.bottom = rect.top + line;
        m_fields[k].SetFont(&m_input, FALSE);
        m_fields[k].SetMargins(0, 0);
        m_fields[k].MoveWindow(rect, FALSE);
    }
    place(m_cancel, 0, Height - 64, Width/2, Height);
    place(m_save, Width/2, Height - 64, Width, Height);
    Localize();
    RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_NOERASE);
}

LRESULT COptionsDlg::OnDpiChanged(WPARAM w, LPARAM l)
{
    if (m_ready)
    {
        CRect suggested(reinterpret_cast<RECT*>(l));
        Arrange(LOWORD(w), WorkAreaFor(::MonitorFromRect(&suggested, MONITOR_DEFAULTTONEAREST)));
    }
    return 0;
}

void COptionsDlg::Localize()
{
    m_zh = m_data.Chinese(m_hostLanguage);
    auto& fonts = Fonts();
    SetWindowText(Label(L"Tray Neo 设置", L"Tray Neo settings"));
    m_lang[0].SetWindowText(Label(L"跟随主程序", L"Automatic"));
    m_lang[1].SetWindowText(L"简体中文");
    m_lang[2].SetWindowText(L"English");
    m_spacing[0].SetWindowText(Label(L"紧凑", L"Compact"));
    m_spacing[1].SetWindowText(Label(L"标准", L"Standard"));
    m_spacing[2].SetWindowText(Label(L"宽松", L"Relaxed"));
    m_kps.SetWindowText(Label(L"显示 KPS（统计按键次数）", L"Show KPS (count key presses)"));
    m_max.SetWindowText(Label(L"将 100% 显示为 MAX", L"Show MAX at 100%"));
    m_strength.SetWindowText(Label(L"对数映射强度 (%)", L"Log scale strength (%)"));
    const auto* down = Label(L"下载", L"Download");
    const auto* up = Label(L"上传", L"Upload");
    m_previewDown.SetWindowText(down);
    m_previewUp.SetWindowText(up);
    CClientDC dc(this);
    // Small breadcrumb spacing, with 32-DIP hit areas and a non-interactive slash.
    const int pad = m_s(4), top = m_s(592), bottom = m_s(624);
    const int right = m_s(464) + pad;
    const int upLeft = right - panel::Width(dc, fonts.caption, up) - 2*pad;
    m_previewSlash.SetRect(upLeft - panel::Width(dc, fonts.caption, L"/"), top, upLeft, bottom);
    const int downLeft = m_previewSlash.left - panel::Width(dc, fonts.caption, down) - 2*pad;
    m_previewLabel.SetRect(m_s(176), top, downLeft - m_s(8), bottom);
    m_previewDown.MoveWindow(CRect(downLeft, top, m_previewSlash.left, bottom), FALSE);
    m_previewUp.MoveWindow(CRect(upLeft, top, right, bottom), FALSE);
    const wchar_t* names[] = { L"CPU (%)", L"GPU (%)", Label(L"内存 (%)", L"Memory (%)"),
                               Label(L"磁盘 (%)", L"Disk (%)"), Label(L"下载 (MB/s)", L"Download (MB/s)"),
                               Label(L"上传 (MB/s)", L"Upload (MB/s)") };
    for (int i = 0; i < metrics::Count; ++i) m_columns[i].SetWindowText(names[i]);
    m_cancel.SetWindowText(Label(L"取消", L"Cancel"));
    m_save.SetWindowText(Label(L"保存", L"Save"));
    m_close.SetWindowText(Label(L"关闭", L"Close"));
}

BOOL COptionsDlg::OnEraseBkgnd(CDC*) { return TRUE; }

void COptionsDlg::OnPaint()
{
    CPaintDC dc(this);
    if (m_ready) DrawForm(dc);
}

void COptionsDlg::DrawNetworkPreview(CDC& dc, SettingData preview)
{
    const auto s = m_s;
    const auto metric = m_previewUp.GetCheck() == BST_CHECKED ? metrics::Upload : metrics::Download;
    const int d = metric - metrics::Download;
    dc.FillSolidRect(CRect(s(16),s(672),s(464),s(720)), m_p.surface);

    // Keep the low-speed examples recognizable, and spread them out for slow links.
    const double full = preview.reference_mb_s[d] * metrics::BytesPerMB;
    const double rates[] = { 0., (std::min)(5.*1024., full/32), (std::min)(100.*1024., full/16),
                             (std::min)(metrics::BytesPerMB, full/8), full/4, full/2, full };
    preview.show_kps = false;
    preview.tray_columns = 1 << metric;
    const int width = m_strip.Measure(dc, s.dpi, preview);
    metrics::Readings values{};
    metrics::NetworkLoad load{};
    for (int i = 0; i < _countof(rates); ++i)
    {
        const int x = s(16 + 64*i + 32) - width/2;
        values[metric] = load[d] = rates[i];
        m_strip.Draw(dc, CRect(x,s(680),x+width,s(712)), s.dpi, m_dark, preview,
                     values, 0., 0, 0, false, load);
    }
}

void COptionsDlg::DrawForm(CDC& dc)
{
    auto& fonts = Fonts();
    const auto s = m_s;
    const auto& p = m_p;
    const int w = s(Width);
    dc.SetBkMode(TRANSPARENT);
    dc.FillSolidRect(0, 0, w, s(Height), p.layer);
    CString title;
    GetWindowText(title);
    Text(dc, fonts.heading, title, CRect(s(16),0,w-s(56),s(48)), p.text);
    Text(dc, fonts.caption, Label(L"界面语言", L"Language"), CRect(s(16),s(56),s(124),s(88)), p.secondary);
    Text(dc, fonts.caption, Label(L"指标间距", L"Column spacing"), CRect(s(16),s(96),s(124),s(128)), p.secondary);
    Text(dc, fonts.caption, Label(L"任务栏预览", L"Taskbar preview"), CRect(s(16),s(136),s(224),s(152)), p.secondary);
    Text(dc, fonts.caption, Label(L"示例数据", L"Sample data"), CRect(s(224),s(136),s(464),s(152)), p.secondary, DT_RIGHT);
    dc.FillSolidRect(CRect(s(16),s(160),s(464),s(208)), p.surface);
    // Both previews use the taskbar renderer without touching live statistics.
    SettingData preview = m_data;
    int ignored{};
    ReadFields(preview, ignored);
    if (preview.tray_columns || preview.show_kps)
    {
        const int width = m_strip.Measure(dc, s.dpi, preview);
        const int x = (w - width) / 2;
        const metrics::NetworkLoad load{ 5. * metrics::BytesPerMB, 8. * 1024. };
        m_strip.Draw(dc, CRect(x,s(168),x+width,s(200)), s.dpi, m_dark, preview,
                     { 34., 16., 63., 100., load[0], load[1] }, 6, 6, 0, false, load);
    }
    const int header = s(RowTop - 32);
    dc.FillSolidRect(0, header, w, s(RowTop) - header, m_fieldColor);
    Text(dc, fonts.caption, Label(L"显示指标", L"Show in taskbar"), CRect(s(16),header,s(208),s(RowTop)), p.text);
    Text(dc, fonts.caption, Label(L"警告阈值", L"Warning"), CRect(s(224),header,s(320),s(RowTop)), p.text, DT_RIGHT);
    Text(dc, fonts.caption, Label(L"严重阈值", L"Critical"), CRect(s(352),header,s(448),s(RowTop)), p.text, DT_RIGHT);
    for (int i = 0; i < metrics::Count; ++i)
    {
        Line(dc, 0, s(RowTop + (i+1)*RowHeight) - 1, w, 1, p.grid);
    }
    Text(dc, fonts.caption, Label(L"下载参考带宽 (MB/s)", L"Download reference (MB/s)"),
         CRect(s(16),s(528),s(232),s(544)), p.secondary);
    Text(dc, fonts.caption, Label(L"上传参考带宽 (MB/s)", L"Upload reference (MB/s)"),
         CRect(s(248),s(528),s(464),s(544)), p.secondary);
    CString strengthLabel;
    m_strength.GetWindowText(strengthLabel);
    Text(dc, fonts.caption, strengthLabel, CRect(s(16),s(592),s(176),s(624)), p.secondary);
    Text(dc, fonts.caption, Label(L"预览", L"Preview"), m_previewLabel, p.secondary, DT_RIGHT);
    Text(dc, fonts.caption, L"/", m_previewSlash, p.text, DT_CENTER);
    Text(dc, m_input, L"0", CRect(s(16),s(632),s(28),s(664)), p.text);
    Text(dc, m_input, L"100", CRect(s(340),s(632),s(368),s(664)), p.text, DT_RIGHT);
    DrawNetworkPreview(dc, preview);
    for (int k = 0; k < FieldCount; ++k)
    {
        const auto field = Field(k);
        dc.FillSolidRect(field, m_fieldColor);
        const bool focused = ::GetFocus() == m_fields[k].m_hWnd;
        if (m_error == k || focused)
            panel::FocusRing(dc, field, s(2), m_error == k ? p.danger : p.focus);
        else
            Line(dc, field.left, field.bottom - 1, field.Width(), 1, RGB(141,141,141));
    }
    const auto* hint = Label(L"调低更易区分中高速，调高更易看清低速变化。0% 为线性映射。",
                             L"Lower for faster traffic, higher for slower traffic. 0% is linear.");
    if (m_error == ErrorEmpty)
        hint = Label(L"请至少选择一项系统指标。", L"Select at least one system metric.");
    else if (m_error == StrengthField)
        hint = Label(L"对数映射强度须为 0 到 100 的整数。", L"Enter a whole number from 0 to 100.");
    else if (m_error >= ThresholdFields)
        hint = Label(L"参考带宽必须大于 0。", L"Enter a reference speed greater than 0.");
    else if (m_error >= 0)
        hint = m_error / 2 < metrics::Download ?
            Label(L"请输入 0 到 100 的数值，警告阈值不能高于严重阈值。", L"Use 0 to 100. Warning must not exceed critical.") :
            Label(L"请输入非负数，警告阈值不能高于严重阈值。", L"Use nonnegative rates. Warning must not exceed critical.");
    Text(dc, fonts.caption, hint, CRect(s(16),s(Height-108),s(464),s(Height-72)), m_error == ErrorNone ? p.secondary : p.critical);
    panel::FocusRing(dc, CRect(0,0,w,s(Height)), 1, p.grid);
}

HBRUSH COptionsDlg::OnCtlColor(CDC* dc, CWnd* wnd, UINT kind)
{
    if (kind == CTLCOLOR_EDIT)
    {
        dc->SetTextColor(m_p.text);
        dc->SetBkColor(m_fieldColor);
        return static_cast<HBRUSH>(m_fieldBrush.GetSafeHandle());
    }
    return CDialog::OnCtlColor(dc, wnd, kind);
}

void COptionsDlg::OnLButtonDown(UINT flags, CPoint point)
{
    if (point.y < m_s(48))
    {
        SendMessage(WM_NCLBUTTONDOWN, HTCAPTION, GetMessagePos());
        return;
    }
    for (int k = 0; k < FieldCount; ++k)
        if (Field(k).PtInRect(point))
        {
            m_fields[k].SetFocus();
            m_fields[k].SetSel(0, -1);
            return;
        }
    CDialog::OnLButtonDown(flags, point);
}

void COptionsDlg::OnHScroll(UINT code, UINT pos, CScrollBar* control)
{
    if (m_ready && control && control->GetSafeHwnd() == m_strength.GetSafeHwnd())
    {
        SetDlgItemInt(IDC_LOG_STRENGTH, m_strength.GetPos());
        return;
    }
    CDialog::OnHScroll(code, pos, control);
}

bool COptionsDlg::ReadFields(SettingData& out, int& error) const
{
    // Keep previewing valid edits and focus the first invalid field on save.
    error = ErrorNone;
    auto read = [&](int index) {
        CString text;
        m_fields[index].GetWindowText(text);
        text.Trim();
        return text;
    };
    auto reject = [&](int index) {
        if (error == ErrorNone) error = index;
    };
    for (int i = 0; i < metrics::Count; ++i)
    {
        const int first = 2*i;
        Threshold limits{};
        if (!SettingData::ParseThreshold(read(first), i, limits.warning))
            reject(first);
        else if (!SettingData::ParseThreshold(read(first+1), i, limits.critical) || limits.critical < limits.warning)
            reject(first+1);
        else
            out.thresholds[i] = limits;
    }
    for (int d = 0; d < int(out.reference_mb_s.size()); ++d)
        if (!SettingData::ParseReference(read(ThresholdFields + d), out.reference_mb_s[d]))
            reject(ThresholdFields + d);
    if (!SettingData::ParseLogStrength(read(StrengthField), out.net_log_strength))
        reject(StrengthField);
    return error == ErrorNone;
}

void COptionsDlg::RefreshPreview()
{
    m_data.show_kps = m_kps.GetCheck() == BST_CHECKED;
    m_data.tray_replace_max = m_max.GetCheck() == BST_CHECKED;
    m_data.tray_columns = 0;
    for (int i = 0; i < metrics::Count; ++i)
        if (m_columns[i].GetCheck() == BST_CHECKED) m_data.tray_columns |= 1 << i;
    m_error = m_data.tray_columns ? ErrorNone : ErrorEmpty;
    Invalidate(FALSE);
}

BOOL COptionsDlg::OnCommand(WPARAM w, LPARAM l)
{
    const UINT id = LOWORD(w), code = HIWORD(w);
    if (m_ready && code == BN_CLICKED)
    {
        if (id == IDC_CLOSE_OPTIONS)
        {
            OnCancel();
            return TRUE;
        }
        if (id >= IDC_LANGUAGE_AUTO && id <= IDC_LANGUAGE_ENGLISH)
        {
            m_data.language = static_cast<UiLanguage>(id - IDC_LANGUAGE_AUTO);
            if (m_zh != m_data.Chinese(m_hostLanguage))
            {
                // WM_SETTEXT can repaint a native button immediately. Commit all
                // translated labels and the new preview geometry in one repaint.
                const bool visible = IsWindowVisible() != FALSE;
                if (visible) SetRedraw(FALSE);
                Localize();
                if (visible)
                {
                    SetRedraw(TRUE);
                    RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_NOERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
                }
            }
            return TRUE;
        }
        if (id >= IDC_SPACING_FIRST && id < IDC_SPACING_FIRST + _countof(m_spacing))
        {
            m_data.tray_gap = SpacingOptions[id - IDC_SPACING_FIRST].columns;
            Invalidate(FALSE);
            return TRUE;
        }
        if (COptionButton::IsPreviewDirection(id))
        {
            CheckRadioButton(IDC_PREVIEW_DOWNLOAD, IDC_PREVIEW_UPLOAD, id);
            InvalidateRect(CRect(m_s(16),m_s(672),m_s(464),m_s(720)), FALSE);
            return TRUE;
        }
        if (id == IDC_SHOW_KPS_CHECK || id == IDC_REPLACE_MAX_CHECK ||
            (id >= IDC_COLUMN_FIRST && id < IDC_COLUMN_FIRST + metrics::Count))
        {
            RefreshPreview();
            return TRUE;
        }
    }
    if (m_ready && id >= FirstField && id < FirstField + FieldCount)
    {
        if (code == EN_CHANGE)
        {
            if (id == IDC_LOG_STRENGTH)
            {
                CString text;
                m_fields[StrengthField].GetWindowText(text);
                int percent;
                if (SettingData::ParseLogStrength(text.Trim(), percent) && percent != m_strength.GetPos())
                    m_strength.SetPos(percent);
            }
            RefreshPreview();
        }
        if (code == EN_SETFOCUS || code == EN_KILLFOCUS) Invalidate(FALSE);
    }
    return CDialog::OnCommand(w,l);
}

bool COptionsDlg::TryApply()
{
    RefreshPreview();
    if (!m_data.tray_columns)
    {
        m_columns[0].SetFocus();
        return false;
    }
    SettingData result = m_data;
    if (!ReadFields(result, m_error))
    {
        auto& field = m_fields[m_error];
        field.SetFocus();
        field.SetSel(0, -1);
        Invalidate(FALSE);
        return false;
    }
    m_data = result;
    return true;
}

void COptionsDlg::OnOK()
{
    if (TryApply()) CDialog::OnOK();
}
