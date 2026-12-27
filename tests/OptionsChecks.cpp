#include "RenderTest.h"
#include "OptionsDlg.h"

// Exercise the visible dialog path off screen without activating a user window.
static void CheckLanguageSwitch()
{
    struct Probe : COptionsDlg
    {
        using COptionsDlg::COptionsDlg;
        int paints{}, batches{};
        bool paused{};
        LRESULT WindowProc(UINT message, WPARAM w, LPARAM l) override
        {
            if (message == WM_SETREDRAW)
            {
                paused = w == FALSE;
                if (paused) ++batches;
            }
            if (message == WM_PAINT)
            {
                CHECK(!paused);
                ++paints;
            }
            return COptionsDlg::WindowProc(message, w, l);
        }
    };
    Probe dialog(nullptr, 0x0409, true);
    CHECK(dialog.Create(IDD_OPTIONS_DIALOG));
    CHECK(dialog.GetExStyle() & WS_EX_COMPOSITED);
    dialog.ModifyStyleEx(0, WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW);
    dialog.SetWindowPos(nullptr, -32000, -32000, 0, 0,
                        SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    dialog.SetDlgItemText(IDC_LOG_STRENGTH, L"73");
    dialog.SetDlgItemText(IDC_THRESHOLD_FIRST, L"68.25");
    dialog.CheckRadioButton(IDC_PREVIEW_DOWNLOAD, IDC_PREVIEW_UPLOAD, IDC_PREVIEW_UPLOAD);
    dialog.RedrawWindow();
    auto select = [&](int id, bool zh, bool changed) {
        dialog.paints = dialog.batches = 0;
        dialog.GetDlgItem(id)->SendMessage(BM_CLICK);
        CHECK(dialog.GetCheckedRadioButton(IDC_LANGUAGE_AUTO, IDC_LANGUAGE_ENGLISH) == id);
        CHECK(dialog.IsWindowVisible() && !dialog.paused);
        CHECK(dialog.batches == int(changed) && dialog.paints == int(changed));
        CString text;
        dialog.GetDlgItemText(IDOK, text);
        CHECK(text == (zh ? L"保存" : L"Save"));
        dialog.GetDlgItemText(IDC_THRESHOLD_FIRST, text);
        CHECK(text == L"68.25" && dialog.GetDlgItemInt(IDC_LOG_STRENGTH) == 73);
        CHECK(dialog.IsDlgButtonChecked(IDC_PREVIEW_UPLOAD) == BST_CHECKED);
    };
    select(IDC_LANGUAGE_ENGLISH, false, false);
    select(IDC_LANGUAGE_CHINESE, true, true);
    const DWORD before = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    for (int i = 0; i < 25; ++i)
    {
        select(IDC_LANGUAGE_AUTO, false, true);
        select(IDC_LANGUAGE_CHINESE, true, true);
    }
    const DWORD after = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    CHECK(after <= before + 1);
    std::printf("50 language switches, one form paint each, GDI objects %lu -> %lu\n", before, after);
    dialog.DestroyWindow();
}

static void CheckOptions(bool dark, int dpi)
{
    struct Probe : COptionsDlg
    {
        using COptionsDlg::COptionsDlg;
        using COptionsDlg::Arrange;
        using COptionsDlg::TryApply;
        using COptionsDlg::DrawForm;
    };
    Probe dialog(nullptr, 0x0409, dark);
    dialog.m_data.show_kps = true;
    dialog.m_data.history_seconds = 90;
    CHECK(dialog.Create(IDD_OPTIONS_DIALOG));
    CHECK(!dialog.IsWindowVisible());
    const panel::Scale s{dpi};
    dialog.Arrange(dpi, CRect(0,0,s(1280),s(960)));
    auto click = [&](int item) {
        dialog.GetDlgItem(item)->SendMessage(BM_CLICK);
    };
    auto label = [&](int item) {
        CString text;
        dialog.GetDlgItemText(item, text);
        return text;
    };
    CHECK(label(IDOK) == L"Save");
    CHECK(label(IDC_PREVIEW_DOWNLOAD) == L"Download" && label(IDC_PREVIEW_UPLOAD) == L"Upload");
    click(IDC_LANGUAGE_CHINESE);
    CHECK(label(IDOK) == L"保存");
    CHECK(label(IDC_PREVIEW_DOWNLOAD) == L"下载" && label(IDC_PREVIEW_UPLOAD) == L"上传");
    CHECK(dialog.m_data.language == UiLanguage::Chinese);
    click(IDC_LANGUAGE_AUTO);
    CHECK(label(IDOK) == L"Save");
    click(dark ? IDC_LANGUAGE_CHINESE : IDC_LANGUAGE_ENGLISH);
    CHECK(dialog.m_data.Chinese(0) == dark);
    CHECK(dialog.m_data.history_seconds == 90);

    CRect bounds;
    dialog.GetClientRect(bounds);
    const panel::Palette palette(dark);
    Canvas directions(bounds.Width(), s(304), palette.layer);
    auto renderOptions = [&](Canvas& canvas, bool upload) {
        // Render the resting state consistently, independent of the last test input.
        dialog.SendMessage(WM_UPDATEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS));
        dialog.DrawForm(canvas.dc);
        for (HWND ctrl = ::GetWindow(dialog.m_hWnd, GW_CHILD); ctrl; ctrl = ::GetWindow(ctrl, GW_HWNDNEXT))
        {
            CRect r;
            ::GetWindowRect(ctrl, r);
            dialog.ScreenToClient(r);
            CHECK(r.left >= 0 && r.right <= bounds.right && r.top >= 0 && r.bottom <= bounds.bottom);
            const int saved = canvas.dc.SaveDC();
            canvas.dc.IntersectClipRect(r);
            canvas.dc.SetViewportOrg(r.TopLeft());
            ::SendMessage(ctrl, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(canvas.dc.m_hDC), PRF_CLIENT | PRF_ERASEBKGND);
            canvas.dc.RestoreDC(saved);
        }
        // The current label uses plain text. Only the other direction is blue.
        for (int id : {IDC_PREVIEW_DOWNLOAD, IDC_PREVIEW_UPLOAD})
        {
            CRect tab;
            dialog.GetDlgItem(id)->GetWindowRect(tab);
            dialog.ScreenToClient(tab);
            const bool active = (id == IDC_PREVIEW_UPLOAD) == upload;
            CHECK(canvas.dc.GetPixel(tab.CenterPoint().x, tab.top + s(2)) == palette.layer);
            CHECK(canvas.dc.GetPixel(tab.left, tab.CenterPoint().y) == palette.layer);
            int pixels = 0, blue = 0;
            tab.DeflateRect(s(4), s(8));
            for (int y = tab.top; y < tab.bottom; ++y)
                for (int x = tab.left; x < tab.right; ++x)
                {
                    const auto c = canvas.dc.GetPixel(x, y);
                    if (c == palette.layer) continue;
                    ++pixels;
                    blue += int(GetBValue(c)) - int(GetRValue(c));
                }
            CHECK(pixels > 0 && (blue > 20*pixels) == !active);
        }
        directions.dc.BitBlt(0, upload ? s(152) : 0, bounds.Width(), s(152),
                             &canvas.dc, 0, s(584), SRCCOPY);
    };
    Canvas canvas(bounds.Width(), bounds.Height(), palette.layer);
    renderOptions(canvas, false);
    CString path;
    path.Format(L"Bin\\tests\\options-%s-%d.png", dark ? L"zh" : L"en", dpi);
    canvas.Save(path);

    CWnd* slider = dialog.GetDlgItem(IDC_LOG_SLIDER);
    CHECK(slider && label(IDC_LOG_STRENGTH) == L"50");
    auto previewBars = [&]() {
        Canvas view(bounds.Width(), bounds.Height(), RGB(0,0,0));
        dialog.DrawForm(view.dc);
        std::vector<COLORREF> pixels;
        for (int x = s(16); x < s(464); ++x) pixels.push_back(view.dc.GetPixel(x, s(200)-1));
        return pixels;
    };
    const auto balanced = previewBars();
    auto shades = [&]() {
        Canvas view(bounds.Width(), bounds.Height(), RGB(0,0,0));
        dialog.DrawForm(view.dc);
        std::array<COLORREF, 7> colors{};
        for (int i = 0; i < int(colors.size()); ++i)
            colors[i] = view.dc.GetPixel(s(48 + 64*i), s(712)-1);
        CHECK(colors.front() == panel::Palette(dark).grid);
        CHECK(colors.back() == panel::Palette(dark).interactive);
        return colors;
    };
    const auto balancedRow = shades();
    CHECK(slider->SendMessage(TBM_GETPOS) == 50);
    CHECK(::GetNextDlgTabItem(dialog.m_hWnd, slider->m_hWnd, FALSE) == dialog.GetDlgItem(IDC_LOG_STRENGTH)->m_hWnd);
    auto arrow = [&](UINT key, int expected) {
        slider->SendMessage(WM_KEYDOWN, key, 1);
        slider->SendMessage(WM_KEYUP, key, 1);
        CHECK(slider->SendMessage(TBM_GETPOS) == expected);
        CHECK(dialog.GetDlgItemInt(IDC_LOG_STRENGTH) == expected);
    };
    arrow(VK_HOME, 0);
    const auto linear = previewBars();
    const auto linearRow = shades();
    CHECK(linearRow != balancedRow);
    CHECK(linear != balanced);
    arrow(VK_RIGHT, 1);
    arrow(VK_PRIOR, 11);
    arrow(VK_END, 100);
    const auto logarithmic = previewBars();
    const auto logRow = shades();
    CHECK(logRow != linearRow && logRow != balancedRow);
    CHECK(logarithmic != balanced && logarithmic != linear);
    arrow(VK_LEFT, 99);
    arrow(VK_NEXT, 89);
    CRect rail;
    slider->GetClientRect(rail);
    const auto point = [&](int pct) {
        return MAKELPARAM(s(12) + MulDiv(rail.Width()-2*s(12), pct, 100), rail.CenterPoint().y);
    };
    slider->SendMessage(WM_LBUTTONDOWN, MK_LBUTTON, point(20));
    CHECK(label(IDC_LOG_STRENGTH) == L"20");
    const auto duringDrag = shades();
    slider->SendMessage(WM_MOUSEMOVE, MK_LBUTTON, point(65));
    CHECK(label(IDC_LOG_STRENGTH) == L"65");
    CHECK(shades() != duringDrag && ::GetCapture() == slider->m_hWnd);
    slider->SendMessage(WM_LBUTTONUP, 0, point(75));
    CHECK(label(IDC_LOG_STRENGTH) == L"75" && ::GetCapture() != slider->m_hWnd);
    slider->SendMessage(WM_LBUTTONDOWN, MK_LBUTTON, point(76));
    slider->SendMessage(WM_LBUTTONUP, 0, point(76));
    CHECK(label(IDC_LOG_STRENGTH) == L"75");
    dialog.SetDlgItemText(IDC_LOG_STRENGTH, L"50");
    CHECK(previewBars() == balanced);
    CHECK(shades() == balancedRow);
    constexpr int down = IDC_THRESHOLD_FIRST + 2 * metrics::Count, up = down + 1;
    auto checkDirection = [&](bool upload) {
        auto* selected = dialog.GetDlgItem(upload ? IDC_PREVIEW_UPLOAD : IDC_PREVIEW_DOWNLOAD);
        CHECK(dialog.IsDlgButtonChecked(IDC_PREVIEW_DOWNLOAD) == (upload ? BST_UNCHECKED : BST_CHECKED));
        CHECK(dialog.IsDlgButtonChecked(IDC_PREVIEW_UPLOAD) == (upload ? BST_CHECKED : BST_UNCHECKED));
        CHECK(::GetNextDlgTabItem(dialog.m_hWnd, dialog.GetDlgItem(up)->m_hWnd, FALSE) == selected->m_hWnd);
        CHECK(::GetNextDlgTabItem(dialog.m_hWnd, selected->m_hWnd, FALSE) == slider->m_hWnd);
        CRect a, b;
        dialog.GetDlgItem(IDC_PREVIEW_DOWNLOAD)->GetWindowRect(a);
        dialog.GetDlgItem(IDC_PREVIEW_UPLOAD)->GetWindowRect(b);
        CHECK(a.right < b.left && a.top == b.top && a.bottom == b.bottom && a.Height() == s(32));
        CPoint slash((a.right + b.left)/2, a.CenterPoint().y);
        dialog.ScreenToClient(&slash);
        CHECK(::ChildWindowFromPoint(dialog.m_hWnd, slash) == dialog.m_hWnd);
        dialog.SendMessage(WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(slash.x, slash.y));
        CHECK(dialog.IsDlgButtonChecked(selected->GetDlgCtrlID()) == BST_CHECKED);
    };
    auto focusField = [&](int id) {
        dialog.SendMessage(WM_COMMAND, MAKEWPARAM(id, EN_SETFOCUS),
                           reinterpret_cast<LPARAM>(dialog.GetDlgItem(id)->m_hWnd));
    };
    checkDirection(false);
    focusField(up);
    dialog.SetDlgItemText(up, L"10");
    CHECK(shades() == balancedRow);
    dialog.SetDlgItemText(up, L"5");
    click(IDC_PREVIEW_UPLOAD);
    checkDirection(true);
    const auto uploadRow = shades();
    CHECK(uploadRow != balancedRow && previewBars() == balanced);
    Canvas uploadView(bounds.Width(), bounds.Height(), palette.layer);
    renderOptions(uploadView, true);
    panel::Line(directions.dc, s(16), s(152), s(448), 1, palette.grid);
    directions.dc.Draw3dRect(0, 0, bounds.Width(), s(304), palette.grid, palette.grid);
    path.Format(L"Bin\\tests\\directions-%s-%d.png", dark ? L"zh" : L"en", dpi);
    directions.Save(path);
    dialog.SetDlgItemText(up, L"20");
    CHECK(shades() == balancedRow);
    dialog.SetDlgItemText(up, L"5");
    CHECK(shades() == uploadRow);
    focusField(down);
    dialog.SetDlgItemText(down, L"2");
    CHECK(shades() == uploadRow);
    dialog.SetDlgItemText(down, L"20");
    click(dark ? IDC_LANGUAGE_ENGLISH : IDC_LANGUAGE_CHINESE);
    checkDirection(true);
    CHECK(shades() == uploadRow);
    click(dark ? IDC_LANGUAGE_CHINESE : IDC_LANGUAGE_ENGLISH);
    arrow(VK_HOME, 0);
    CHECK(shades() != uploadRow);
    dialog.SetDlgItemText(IDC_LOG_STRENGTH, L"50");
    CHECK(shades() == uploadRow);
    click(IDC_PREVIEW_DOWNLOAD);
    checkDirection(false);
    CHECK(shades() == balancedRow);
    auto previewUnderline = [&](int id) {
        CWnd* item = dialog.GetDlgItem(id);
        CRect r;
        item->GetClientRect(r);
        Canvas view(r.Width(), r.Height(), palette.layer);
        item->SendMessage(WM_PRINTCLIENT, reinterpret_cast<WPARAM>(view.dc.m_hDC), PRF_CLIENT);
        // Pressing or focusing a direction must leave the edges unframed.
        CHECK(view.dc.GetPixel(0, r.CenterPoint().y) == palette.layer);
        CHECK(view.dc.GetPixel(r.right-1, r.CenterPoint().y) == palette.layer);
        const auto color = view.dc.GetPixel(r.CenterPoint().x, r.CenterPoint().y + s(7));
        return color;
    };
    auto* uploadButton = dialog.GetDlgItem(IDC_PREVIEW_UPLOAD);
    const LPARAM inside = MAKELPARAM(s(8),s(16));
    uploadButton->SendMessage(WM_MOUSEMOVE, 0, inside);
    CHECK(previewUnderline(IDC_PREVIEW_UPLOAD) == palette.linkHover);
    uploadButton->SendMessage(WM_LBUTTONDOWN, MK_LBUTTON, inside);
    CHECK(previewUnderline(IDC_PREVIEW_UPLOAD) == palette.text);
    uploadButton->SendMessage(WM_LBUTTONUP, 0, inside);
    uploadButton->SendMessage(WM_MOUSELEAVE);
    checkDirection(true);
    CHECK(previewUnderline(IDC_PREVIEW_UPLOAD) == palette.layer);
    click(IDC_PREVIEW_DOWNLOAD);
    dialog.SendMessage(WM_UPDATEUISTATE, MAKEWPARAM(UIS_CLEAR, UISF_HIDEFOCUS));
    dialog.GetDlgItem(IDC_PREVIEW_DOWNLOAD)->SetFocus();
    CHECK(previewUnderline(IDC_PREVIEW_DOWNLOAD) == palette.text);
    auto switchWithKey = [&](int id, UINT key) {
        MSG msg{};
        msg.hwnd = dialog.GetDlgItem(id)->m_hWnd;
        msg.message = WM_KEYDOWN;
        msg.wParam = key;
        msg.lParam = 1;
        CHECK(::IsDialogMessage(dialog.m_hWnd, &msg));
    };
    switchWithKey(IDC_PREVIEW_DOWNLOAD, VK_RIGHT);
    checkDirection(true);
    CHECK(shades() == uploadRow);
    switchWithKey(IDC_PREVIEW_UPLOAD, VK_LEFT);
    checkDirection(false);
    CHECK(shades() == balancedRow);
    dialog.SetDlgItemText(IDC_THRESHOLD_FIRST, L"");
    arrow(VK_END, 100);
    CHECK(shades() == logRow && !dialog.TryApply());
    dialog.SetDlgItemText(IDC_THRESHOLD_FIRST, L"70");
    dialog.SetDlgItemText(IDC_LOG_STRENGTH, L"50");
    for (auto invalid : { L"", L"-1", L"10.5", L"101", L"NaN", L"5x" })
    {
        dialog.SetDlgItemText(IDC_LOG_STRENGTH, invalid);
        CHECK(!dialog.TryApply() && dialog.m_data.net_log_strength == 50);
    }
    dialog.SetDlgItemText(IDC_LOG_STRENGTH, L"36");
    CHECK(slider->SendMessage(TBM_GETPOS) == 36);
    CHECK(dialog.TryApply() && dialog.m_data.net_log_strength == 36);
    CHECK(g_data.settings.net_log_strength == 50);
    click(IDC_SPACING_FIRST);
    CHECK(dialog.GetCheckedRadioButton(IDC_SPACING_FIRST, IDC_SPACING_FIRST + 2) == IDC_SPACING_FIRST);
    CHECK(dialog.m_data.tray_gap == 8 && dialog.m_data.Chinese(0) == dark);
    click(IDC_SPACING_FIRST + 2);
    CHECK(dialog.GetCheckedRadioButton(IDC_SPACING_FIRST, IDC_SPACING_FIRST + 2) == IDC_SPACING_FIRST + 2);
    CHECK(dialog.m_data.tray_gap == 16 && dialog.m_data.Chinese(0) == dark);
    for (int i = 0; i < metrics::Count; ++i) click(IDC_COLUMN_FIRST + i);
    CHECK(shades() != balancedRow);
    CHECK(!dialog.TryApply());
    click(IDC_COLUMN_FIRST + metrics::Cpu);
    CHECK(dialog.m_data.tray_columns == 1);
    click(IDC_REPLACE_MAX_CHECK);
    CHECK(dialog.m_data.tray_replace_max);
    click(IDC_SHOW_KPS_CHECK);
    CHECK(!dialog.m_data.show_kps);
    dialog.SetDlgItemText(IDC_THRESHOLD_FIRST, L"101");
    CHECK(!dialog.TryApply());
    dialog.SetDlgItemText(IDC_THRESHOLD_FIRST, L"91");
    CHECK(!dialog.TryApply());
    dialog.SetDlgItemText(IDC_THRESHOLD_FIRST, L"55");
    dialog.SetDlgItemText(IDC_THRESHOLD_FIRST + 8, L"1.5x");
    CHECK(!dialog.TryApply());
    dialog.SetDlgItemText(IDC_THRESHOLD_FIRST + 8, L"1.5");
    CHECK(label(down) == L"20" && label(up) == L"5");
    for (auto invalid : {L"", L"0", L"-3", L"1.4MB", L"NaN", L"Infinity", L"1e500"})
    {
        dialog.SetDlgItemText(down, invalid);
        CHECK(!dialog.TryApply());
    }
    dialog.SetDlgItemText(down, L" 12.5 ");
    dialog.SetDlgItemText(up, L"0");
    CHECK(!dialog.TryApply() && dialog.m_data.reference_mb_s[0] == 20.);
    dialog.SetDlgItemText(up, L"0.875");
    CHECK(dialog.TryApply());
    CHECK(dialog.m_data.reference_mb_s[0] == 12.5 && dialog.m_data.reference_mb_s[1] == .875);
    CHECK(dialog.m_data.thresholds[metrics::Cpu].warning == 55.);
    CHECK(dialog.m_data.thresholds[metrics::Download].warning == 1.5);
    CHECK(dialog.m_data.net_log_strength == 36);
    dialog.DestroyWindow();
    Probe cancel(nullptr, 0x0409, dark);
    cancel.m_data.net_log_strength = 72;
    cancel.m_data.tray_columns = 1 << metrics::Upload;
    CHECK(cancel.Create(IDD_OPTIONS_DIALOG));
    CHECK(cancel.IsDlgButtonChecked(IDC_PREVIEW_UPLOAD) == BST_CHECKED);
    cancel.GetDlgItem(IDC_PREVIEW_DOWNLOAD)->SendMessage(BM_CLICK);
    CHECK(cancel.m_data.tray_columns == (1 << metrics::Upload));
    CHECK(cancel.GetDlgItem(IDC_LOG_SLIDER)->SendMessage(TBM_GETPOS) == 72);
    cancel.SetDlgItemText(IDC_LOG_STRENGTH, L"3");
    cancel.GetDlgItem(IDCANCEL)->SendMessage(BM_CLICK);
    CHECK(cancel.m_data.net_log_strength == 72 && g_data.settings.net_log_strength == 50);
    if (cancel.GetSafeHwnd()) cancel.DestroyWindow();
}

void CheckOptionsDialog()
{
    CheckLanguageSwitch();
    CheckOptions(true, 96);
    CheckOptions(false, 120);
    CheckOptions(true, 144);
    CheckOptions(false, 192);
}
