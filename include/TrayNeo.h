#pragma once
#include "PluginInterface.h"
#include "MonitorPanel.h"
#include <chrono>
#include <mutex>
#include <vector>

class CTrayNeo : public ITMPlugin
{
private:
    CTrayNeo() = default;

public:
    static CTrayNeo& Instance();
    static void ShowPanelOptions(HWND owner);
    ~CTrayNeo();
    bool IsChinese() const;
    ITrafficMonitor* GetApp() const { return m_app; }
    bool DrawingTaskbar() const { return m_drawingTaskbar; }
    bool PreparePanel(HWND owner) { return m_graphics.Ensure(owner); }
    void OnTrayFrame(const CRect& moving);

    IPluginItem* GetItem(int index) override;
    void DataRequired() override;
    const wchar_t* GetInfo(PluginInfoIndex index) override;
    OptionReturn ShowOptionsDialog(void* hParent) override;
    void OnExtenedInfo(ExtendedInfoIndex index, const wchar_t* data) override;
    void OnInitialize(ITrafficMonitor* pApp) override;

private:
    CPanelGraphics m_graphics;
    CMonitorPanel m_panel;
    ITrafficMonitor* m_app{};
    bool m_drawingTaskbar{};
    PTP_TIMER m_saveTimer{};
    PTP_TIMER m_frameTimer{};
    std::mutex m_frameLock;
    HWND m_frameWindow{};
    CRect m_frameRect{ 0, 0, 0, 0 };
    std::chrono::steady_clock::time_point m_lastPaint{}, m_retryAt{};

    std::vector<HANDLE> m_fontHandles;
    void LoadEmbeddedFonts();   // 从 DLL 资源加载内嵌字体
    void ApplyKpsSetting();
    void StopFramesLocked();
    static void CALLBACK RequestFrame(PTP_CALLBACK_INSTANCE, void* context, PTP_TIMER);
};

extern "C" __declspec(dllexport) ITMPlugin* TMPluginGetInstance();
