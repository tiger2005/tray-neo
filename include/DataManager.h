#pragma once
#include "MetricHistory.h"
#include <string>

enum class UiLanguage { Auto, Chinese, English };

struct TraySpacing
{
    int columns, afterGauge;
};

constexpr TraySpacing SpacingOptions[] = { {8, 12}, {12, 16}, {16, 24} };
TraySpacing SpacingFor(int gap);

struct Threshold
{
    double warning, critical;
};

struct SettingData
{
    // Order follows metrics::Index. Usage is in percent, rates in MB/s.
    std::array<Threshold, metrics::Count> thresholds{{
        {70, 90}, {70, 90}, {80, 95}, {80, 95}, {1, 5}, {1, 5}
    }};
    std::array<double, 2> reference_mb_s{20., 5.};
    int net_log_strength{50};

    static bool ParseThreshold(const wchar_t* text, int metric, double& value);
    static bool ParseReference(const wchar_t* text, double& value);
    static bool ParseLogStrength(const wchar_t* text, int& percent);

    UiLanguage language{UiLanguage::Auto};
    bool Chinese(LANGID host, LANGID system = GetUserDefaultUILanguage()) const
    {
        if (language != UiLanguage::Auto) return language == UiLanguage::Chinese;
        return PRIMARYLANGID(PRIMARYLANGID(host) ? host : system) == LANG_CHINESE;
    }

    static constexpr int AllColumns = (1 << metrics::Count) - 1;
    int tray_columns{AllColumns};
    int tray_gap{SpacingOptions[1].columns};
    bool tray_replace_max{};
    bool show_kps{};
    bool Visible(int index) const { return (tray_columns & (1 << index)) != 0; }

    // History panel controls save immediately.
    int history_seconds{120};
    bool chart_linked_tooltip{};
    bool background_sampling{};
};

class CDataManager
{
public:
    ~CDataManager();
    void LoadConfig(const std::wstring& configDir);
    void SaveConfig() const;
    void SaveChartOptions() const;
    const std::wstring& GetConfigPath() const { return m_configPath; }

    SettingData settings;

private:
    std::wstring m_configPath;
};

extern CDataManager g_data;
