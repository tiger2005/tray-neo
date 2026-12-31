#include "pch.h"
#include "TrayNeo.h"
#include "DataManager.h"
#include "OptionsDlg.h"
#include "KeyStats.h"

namespace
{
    constexpr DWORD FrameMs = 16;

    // Our statically linked MFC has its own temporary handle maps. The
    // host's idle loop does not empty them. Keep wrappers valid until the
    // dialog (including nested modal calls) has finished using them.
    class ModalTempMaps
    {
    public:
        ModalTempMaps() { AfxLockTempMaps(); }
        ~ModalTempMaps() { AfxUnlockTempMaps(); }
        ModalTempMaps(const ModalTempMaps&) = delete;
        ModalTempMaps& operator=(const ModalTempMaps&) = delete;
    };

    void StartPeriodic(PTP_TIMER timer, DWORD periodMs)
    {
        const ULONGLONG due = -10000LL * periodMs;
        FILETIME first{ DWORD(due), DWORD(due >> 32) };
        SetThreadpoolTimer(timer, &first, periodMs, 0);
    }

    void CloseTimer(PTP_TIMER& timer)
    {
        if (!timer) return;
        SetThreadpoolTimer(timer, nullptr, 0, 0);
        WaitForThreadpoolTimerCallbacks(timer, TRUE);
        CloseThreadpoolTimer(timer);
        timer = nullptr;
    }
}

CTrayNeo::~CTrayNeo()
{
    CloseTimer(m_frameTimer);
    CloseTimer(m_saveTimer);
    // 仅在开启 KPS 统计时保存 24 小时桶（关闭时不写入任何按键数据）
    if (g_data.settings.show_kps)
    {
        const std::wstring& cfg = g_data.GetConfigPath();
        if (!cfg.empty())
            CKeyStats::Instance().SaveHourlyToIni(cfg.c_str());
    }
    CKeyStats::Instance().Stop();
    for (auto handle : m_fontHandles) RemoveFontMemResourceEx(handle);
}

CTrayNeo& CTrayNeo::Instance()
{
    // Construct after the config store so settings remain valid at shutdown.
    static CTrayNeo plugin;
    return plugin;
}

IPluginItem* CTrayNeo::GetItem(int index)
{
    return index == 0 ? &m_panel : nullptr;
}

void CTrayNeo::DataRequired()
{
    if (m_app) m_panel.Record(*m_app);
}

bool CTrayNeo::IsChinese() const
{
    return g_data.settings.Chinese(m_app ? m_app->GetLanguageId() : 0);
}

const wchar_t* CTrayNeo::GetInfo(PluginInfoIndex index)
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    switch (index)
    {
    case TMI_NAME:
        return L"Tray Neo";
    case TMI_DESCRIPTION:
        return IsChinese() ? L"在任务栏显示系统资源占用和历史趋势。" :
                             L"System activity and historical trends on the taskbar.";
    case TMI_AUTHOR:
        return L"tiger2005";
    case TMI_COPYRIGHT:
        return L"Copyright (C) 2026 tiger2005";
    case TMI_VERSION:
        return L"0.4.1";
    case ITMPlugin::TMI_URL:
        return L"https://github.com/tiger2005/tray-neo";
    default:
        break;
    }
    return L"";
}

void CTrayNeo::ShowPanelOptions(HWND owner)
{
    if (!::IsWindow(owner)) return;
    if (Instance().ShowOptionsDialog(owner) == OR_OPTION_CHANGED && ::IsWindow(owner))
        ::InvalidateRect(owner, nullptr, FALSE);
}

ITMPlugin::OptionReturn CTrayNeo::ShowOptionsDialog(void* hParent)
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    ModalTempMaps tempMaps;
    HWND owner = static_cast<HWND>(hParent);
    auto graphics = m_graphics.ForDialog(owner);
    if (!graphics->Ready()) return OR_OPTION_UNCHANGED;
    COptionsDlg dlg(CWnd::FromHandle(owner), m_app ? m_app->GetLanguageId() : 0, m_panel.Dark());
    dlg.m_data = g_data.settings;
    if (dlg.DoModal() == IDOK)
    {
        auto& data = g_data.settings;
        const bool kpsChanged = data.show_kps != dlg.m_data.show_kps;
        // Chart options belong to the panel, including any custom duration.
        dlg.m_data.history_seconds = data.history_seconds;
        dlg.m_data.chart_linked_tooltip = data.chart_linked_tooltip;
        dlg.m_data.background_sampling = data.background_sampling;
        data = dlg.m_data;
        g_data.SaveConfig();
        if (kpsChanged)
        {
            const auto& path = g_data.GetConfigPath();
            if (!data.show_kps) m_panel.CloseKpsPopup();
            else if (!path.empty()) CKeyStats::Instance().LoadHourlyFromIni(path.c_str());
            ApplyKpsSetting();
            if (!data.show_kps && !path.empty()) CKeyStats::Instance().SaveHourlyToIni(path.c_str());
        }
        return ITMPlugin::OR_OPTION_CHANGED;
    }
    return ITMPlugin::OR_OPTION_UNCHANGED;
}

void CTrayNeo::OnExtenedInfo(ExtendedInfoIndex index, const wchar_t* data)
{
    switch (index)
    {
    case ITMPlugin::EI_DRAW_TASKBAR_WND:
        m_drawingTaskbar = data && data[0] == L'1';
        break;
    case ITMPlugin::EI_CONFIG_DIR:
        g_data.LoadConfig(data ? data : L"");
        m_panel.ConfigureSampling(data, g_data.settings.background_sampling);
        // 仅在开启 KPS 时恢复 24 小时桶（关闭时不读取也不统计任何按键）
        if (g_data.settings.show_kps)
        {
            const std::wstring& cfg = g_data.GetConfigPath();
            if (!cfg.empty())
                CKeyStats::Instance().LoadHourlyFromIni(cfg.c_str());
        }
        ApplyKpsSetting();
        break;
    default:
        break;
    }
}

void CTrayNeo::OnInitialize(ITrafficMonitor* pApp)
{
    m_app = pApp;
    LoadEmbeddedFonts();
    ApplyKpsSetting();
}

void CTrayNeo::ApplyKpsSetting()
{
    if (!g_data.settings.show_kps)
    {
        CloseTimer(m_saveTimer);
        CKeyStats::Instance().Stop();
        return;
    }
    CKeyStats::Instance().Start();
    // The existing minute checkpoint is independent of painting and visibility.
    if (m_saveTimer) return;
    m_saveTimer = CreateThreadpoolTimer([](PTP_CALLBACK_INSTANCE, void*, PTP_TIMER) {
        const auto& cfg = g_data.GetConfigPath();
        if (!cfg.empty()) CKeyStats::Instance().SaveHourlyToIni(cfg.c_str());
    }, nullptr, nullptr);
    if (m_saveTimer) StartPeriodic(m_saveTimer, 60000);
}

static BOOL CALLBACK EnumHostTaskbarProc(HWND hwnd, LPARAM lParam)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    // 插件 DLL 运行在宿主进程内，子窗口属于本进程的即为宿主的任务栏窗口
    if (pid == GetCurrentProcessId())
    {
        *reinterpret_cast<HWND*>(lParam) = hwnd;
        return FALSE;
    }
    return TRUE;
}

// 不依赖接口版本的兜底：在主/副任务栏的子窗口中按进程 ID 找宿主的任务栏窗口
static HWND FindHostTaskbarWnd()
{
    static const wchar_t* kTrayClasses[] = { L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd" };
    for (const wchar_t* cls : kTrayClasses)
    {
        HWND tray = FindWindow(cls, nullptr);
        if (tray == nullptr)
            continue;
        HWND found = nullptr;
        EnumChildWindows(tray, EnumHostTaskbarProc, reinterpret_cast<LPARAM>(&found));
        if (found != nullptr)
            return found;
    }
    return nullptr;
}

void CTrayNeo::StopFramesLocked()
{
    if (!m_frameWindow) return;
    SetThreadpoolTimer(m_frameTimer, nullptr, 0, 0);
    m_frameWindow = nullptr;
}

// Only the UI thread consults the host. A draw of the main skin or the
// settings preview must not arm or cancel the taskbar's animation.
void CTrayNeo::OnTrayFrame(const CRect& moving)
{
    if (!m_drawingTaskbar || !m_app) return;
    using namespace std::chrono;
    const auto now = steady_clock::now();
    std::lock_guard<std::mutex> guard(m_frameLock);
    if (moving.IsRectEmpty())
    {
        StopFramesLocked();
        return;
    }
    m_frameRect = moving;
    m_lastPaint = now;
    if (m_frameWindow || now < m_retryAt) return;

    // Resolve the host window once per animation. Back off while it is
    // being recreated. Older hosts lack the taskbar getter.
    HWND hwnd = m_app->GetAPIVersion() >= 1
        ? static_cast<HWND>(m_app->GetTaskbarWindowHwnd()) : nullptr;
    if (!hwnd) hwnd = FindHostTaskbarWnd();
    if (!hwnd || !IsWindowVisible(hwnd))
    {
        m_retryAt = now + seconds(1);
        return;
    }
    if (!m_frameTimer)
        m_frameTimer = CreateThreadpoolTimer(RequestFrame, this, nullptr);
    if (!m_frameTimer) return;
    m_frameWindow = hwnd;
    StartPeriodic(m_frameTimer, FrameMs);
}

void CALLBACK CTrayNeo::RequestFrame(PTP_CALLBACK_INSTANCE, void* context, PTP_TIMER)
{
    using namespace std::chrono;
    auto& self = *static_cast<CTrayNeo*>(context);
    std::lock_guard<std::mutex> guard(self.m_frameLock);
    HWND hwnd = self.m_frameWindow;
    if (!hwnd) return;
    const auto elapsed = steady_clock::now() - self.m_lastPaint;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    // Stop even if a removed item or hidden taskbar stops receiving paints.
    if (elapsed > milliseconds(250) || pid != GetCurrentProcessId() || !IsWindowVisible(hwnd))
    {
        self.StopFramesLocked();
        return;
    }
    // A normal host repaint may already have supplied this frame.
    if (elapsed >= milliseconds(FrameMs / 2))
        InvalidateRect(hwnd, &self.m_frameRect, FALSE);
}

void CTrayNeo::LoadEmbeddedFonts()
{
    if (!m_fontHandles.empty()) return;
    // 从 DLL 资源加载内嵌的 IBM Plex 和中文界面字体，注册到当前进程
    HMODULE hModule = reinterpret_cast<HMODULE>(&__ImageBase);
    static const UINT fontIds[] = {
        IDR_PLEX_SANS, IDR_PLEX_SANS_SEMIBOLD, IDR_PLEX_MONO,
        IDR_TRAY_SC, IDR_TRAY_SC_SEMIBOLD
    };
    for (UINT id : fontIds)
    {
        HRSRC hRes = FindResource(hModule, MAKEINTRESOURCE(id), RT_FONT);
        if (!hRes) continue;
        HGLOBAL hMem = LoadResource(hModule, hRes);
        if (!hMem) continue;
        void* pData = LockResource(hMem);
        DWORD size = SizeofResource(hModule, hRes);
        if (!pData || size == 0) continue;
        DWORD count = 0;
        if (auto handle = AddFontMemResourceEx(pData, size, nullptr, &count))
            m_fontHandles.push_back(handle);
    }
}

ITMPlugin* TMPluginGetInstance()
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    return &CTrayNeo::Instance();
}
