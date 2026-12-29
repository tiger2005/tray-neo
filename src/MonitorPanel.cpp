#include "pch.h"
#include "MonitorPanel.h"
#include "DataManager.h"
#include "TrayNeo.h"
#include "HistoryChartWnd.h"
#include "HourlyKpsWnd.h"
#include "KeyStats.h"
#include <chrono>

namespace
{
    // TrafficMonitor owns the HDC. Borrow it without registering a wrapper
    // in MFC's handle maps, then clear both slots before ~CDC runs.
    class BorrowedDC final : public CDC
    {
    public:
        explicit BorrowedDC(HDC dc)
        {
            SetOutputDC(dc);
            SetAttribDC(dc);
        }

        ~BorrowedDC() override
        {
            ReleaseAttribDC();
            ReleaseOutputDC();
        }
    };

    metrics::Readings ReadValues(ITrafficMonitor& app)
    {
        using Host = ITrafficMonitor;
        return { app.GetMonitorValue(Host::MI_CPU), app.GetMonitorValue(Host::MI_GPU_USAGE),
                 app.GetMonitorValue(Host::MI_MEMORY), app.GetMonitorValue(Host::MI_HDD_USAGE),
                 app.GetMonitorValue(Host::MI_DOWN), app.GetMonitorValue(Host::MI_UP) };
    }

    int TaskbarDpi(ITrafficMonitor& app)
    {
        const int dpi = app.GetDPI(ITrafficMonitor::DPI_TASKBAR);
        return dpi > 0 ? dpi : 96;
    }
}

CMonitorPanel::CMonitorPanel() = default;

CMonitorPanel::~CMonitorPanel()
{
    if (m_chart) m_chart->Close();
    CloseKpsPopup();
}

const wchar_t* CMonitorPanel::GetItemName() const
{
    return CTrayNeo::Instance().IsChinese() ? L"系统资源" : L"System activity";
}

int CMonitorPanel::GetItemWidth() const
{
    return TrayStrip::FallbackWidth(g_data.settings);
}

int CMonitorPanel::GetItemWidthEx(void* hDC) const
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    auto* app = CTrayNeo::Instance().GetApp();
    if (!hDC || !app) return 0;
    BorrowedDC dc(static_cast<HDC>(hDC));
    return m_strip.Measure(dc, TaskbarDpi(*app), g_data.settings);
}

void CMonitorPanel::Record(ITrafficMonitor& app)
{
    const auto now = std::time(nullptr);
    const auto values = ReadValues(app);
    m_history.Record({now, values}, GetTickCount64());
    m_apps.Record(now, {values[metrics::Download], values[metrics::Upload]});
}

void CMonitorPanel::DrawItem(void* hDC, int x, int y, int w, int h, bool dark)
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    auto* app = CTrayNeo::Instance().GetApp();
    if (!hDC || !app || w <= 0 || h <= 0) return;
    m_last_rc.SetRect(x, y, x + w, y + h);
    m_dpi = TaskbarDpi(*app);
    m_dark_mode = dark;
    auto& cfg = g_data.settings;
    // Keep frame timing independent of the coarse Windows tick counter.
    using namespace std::chrono;
    const auto now = ULONGLONG(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
    if (now >= m_nextMotionCheck)
    {
        m_animate = panel::motion::Enabled();
        m_nextMotionCheck = now + 1000;
    }
    int count = 0;
    double level = 0.;
    if (cfg.show_kps)
    {
        count = int(CKeyStats::Instance().GetKps());
        if (count != m_kps.Count() || !m_animate)
            m_kps.Set(count, now, m_animate);
        level = m_kps.Level(now);
    }
    metrics::Readings values;
    metrics::NetworkLoad load{};
    if (!m_history.Latest(values, load, std::time(nullptr))) values = ReadValues(*app);
    auto& plugin = CTrayNeo::Instance();
    {
        BorrowedDC dc(static_cast<HDC>(hDC));
        m_last_kps_rc = m_strip.Draw(dc, m_last_rc, m_dpi, dark, cfg, values, level, count,
                                     now, m_animate, load, plugin.DrawingTaskbar() ? &m_cache : nullptr);
    }
    CRect moving = m_strip.AnimatedBounds();
    if (m_animate && cfg.show_kps && CKeyStats::Instance().HasRecentActivity())
        moving |= m_last_kps_rc;
    plugin.OnTrayFrame(moving);
}

void CMonitorPanel::CloseKpsPopup()
{
    if (m_hourly) m_hourly->Close();
    m_kps = {};
}

int CMonitorPanel::OnMouseEvent(MouseEventType type, int x, int y, void* hWnd, int)
{
    AFX_MANAGE_STATE(AfxGetStaticModuleState());
    auto* app = CTrayNeo::Instance().GetApp();
    HWND owner = static_cast<HWND>(hWnd);
    if (type != MT_LCLICKED || !app || !::IsWindow(owner)) return 0;
    const bool kps = g_data.settings.show_kps && m_last_kps_rc.PtInRect(CPoint(x,y));
    const bool same = kps ? (m_hourly && m_hourly->GetSafeHwnd()) : (m_chart && m_chart->GetSafeHwnd());
    if (m_hourly) m_hourly->Close();
    if (m_chart) m_chart->Close();
    if (same) return 1;
    if (!CTrayNeo::Instance().PreparePanel(owner)) return 0;

    CRect anchor = kps ? m_last_kps_rc : m_last_rc;
    ::MapWindowPoints(owner, nullptr, reinterpret_cast<POINT*>(&anchor), 2);
    const bool zh = CTrayNeo::Instance().IsChinese();
    if (kps)
    {
        if (!m_hourly) m_hourly.reset(new CHourlyKpsWnd());
        return m_hourly->Open(owner, anchor, m_dark_mode, zh, m_dpi, HourlyView::Height);
    }
    if (!m_chart) m_chart.reset(new CHistoryChartWnd(m_history, &m_apps));
    return m_chart->Open(owner, anchor, m_dark_mode, zh, m_dpi, HistoryView::Height);
}
