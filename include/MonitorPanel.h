#pragma once
#include "PluginInterface.h"
#include "TrayStrip.h"
#include "TrayCache.h"
#include "PanelPopup.h"
#include "AppUsage.h"
#include <memory>

class CHistoryChartWnd;
class CHourlyKpsWnd;

class CMonitorPanel : public IPluginItem
{
public:
    CMonitorPanel();
    ~CMonitorPanel();

    const wchar_t* GetItemName() const override;
    const wchar_t* GetItemId() const override { return L"SDp1aY7x"; }
    const wchar_t* GetItemLableText() const override { return L""; }
    const wchar_t* GetItemValueText() const override { return L""; }
    const wchar_t* GetItemValueSampleText() const override { return L""; }
    bool IsCustomDraw() const override { return true; }
    int GetItemWidth() const override;
    int GetItemWidthEx(void* hDC) const override;
    void DrawItem(void* hDC, int x, int y, int w, int h, bool dark_mode) override;
    int IsDoubleLineExclusive() const override { return 1; }
    int OnMouseEvent(MouseEventType type, int x, int y, void* hWnd, int flag) override;

    void Record(ITrafficMonitor& app);
    void ConfigureSampling(const wchar_t* path, bool background)
    {
        m_apps.ConfigDirectory(path);
        if (m_apps.Background() != background) m_apps.Background(background);
    }
    void CloseKpsPopup();
    bool Dark() const { return m_dark_mode; }

private:
    metrics::History m_history;
    usage::Sampler m_apps;
    mutable TrayStrip m_strip;
    TrayCache m_cache;
    KpsGauge m_kps;
    ULONGLONG m_nextMotionCheck{};
    bool m_animate{};
    bool m_dark_mode{ true };
    int m_dpi{ 96 };
    CRect m_last_rc{ 0, 0, 0, 0 }, m_last_kps_rc{ 0, 0, 0, 0 };
    std::unique_ptr<CHistoryChartWnd> m_chart;
    std::unique_ptr<CHourlyKpsWnd> m_hourly;
};
