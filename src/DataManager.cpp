#include "pch.h"
#include "DataManager.h"
#include "HistoryRanges.h"

CDataManager g_data;

TraySpacing SpacingFor(int gap)
{
    for (const auto& option : SpacingOptions)
        if (option.columns == gap) return option;
    return SpacingOptions[1];
}

namespace
{
    constexpr const wchar_t* MetricKeys[] = {
        L"cpu", L"gpu", L"mem", L"hdd", L"net_down", L"net_up"
    };
    constexpr const wchar_t* ReferenceKeys[] = {
        L"net_down_reference_mb_s", L"net_up_reference_mb_s"
    };
    static_assert(_countof(MetricKeys) == metrics::Count, "Each metric needs an INI key");

    CString ThresholdKey(int metric, const wchar_t* level)
    {
        CString key;
        key.Format(L"thr_%s_%s", MetricKeys[metric], level);
        return key;
    }

    // KPS totals share the file but own separate sections.
    class ConfigSection
    {
    public:
        explicit ConfigSection(const std::wstring& path) : m_path(path.c_str()) {}

        CString Read(const wchar_t* key) const
        {
            wchar_t buffer[64]{};
            DWORD n = GetPrivateProfileStringW(L"config", key, L"", buffer, _countof(buffer), m_path);
            if (n == _countof(buffer) - 1) return {};
            CString value(buffer);
            value.Trim();
            return value;
        }

        int ReadInt(const wchar_t* key, int fallback) const
        {
            return GetPrivateProfileIntW(L"config", key, fallback, m_path);
        }

        void Write(const wchar_t* key, const wchar_t* value) const
        {
            WritePrivateProfileStringW(L"config", key, value, m_path);
        }

        void Write(const wchar_t* key, int number) const
        {
            wchar_t text[16];
            swprintf_s(text, L"%d", number);
            Write(key, text);
        }

        void Write(const wchar_t* key, double number) const
        {
            wchar_t text[32];
            swprintf_s(text, L"%.15g", number);
            Write(key, text);
        }

    private:
        const wchar_t* m_path;
    };

    bool ParseNumber(const wchar_t* text, double& value)
    {
        if (!text || !*text) return false;
        wchar_t* end = nullptr;
        value = std::wcstod(text, &end);
        return end != text && !*end && metrics::Valid(value);
    }
}

bool SettingData::ParseThreshold(const wchar_t* text, int metric, double& value)
{
    double number;
    if (!ParseNumber(text, number) || (metric < metrics::Download && number > 100.)) return false;
    value = number;
    return true;
}

bool SettingData::ParseReference(const wchar_t* text, double& value)
{
    double number;
    if (!ParseNumber(text, number) || number <= 0.) return false;
    value = number;
    return true;
}

bool SettingData::ParseLogStrength(const wchar_t* text, int& percent)
{
    if (!text || *text < L'0' || *text > L'9') return false;
    wchar_t* end = nullptr;
    const long number = std::wcstol(text, &end, 10);
    if (*end || number < 0 || number > 100) return false;
    percent = static_cast<int>(number);
    return true;
}

CDataManager::~CDataManager()
{
    SaveConfig();
}

void CDataManager::LoadConfig(const std::wstring& configDir)
{
    wchar_t path[MAX_PATH]{};
    const auto length = GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase), path, _countof(path));
    if (!length || length >= _countof(path)) return;

    std::wstring file(path);
    if (!configDir.empty())
    {
        const auto name = file.substr(file.find_last_of(L"\\/") + 1);
        file = configDir;
        if (file.back() != L'\\' && file.back() != L'/') file += L'\\';
        file += name;
    }
    m_configPath = file + L".ini";
    const ConfigSection ini(m_configPath);

    // Start from the same defaults as a new dialog on every load.
    SettingData next;
    const int duration = ini.ReadInt(L"history_seconds", next.history_seconds);
    next.history_seconds = (std::max)(ranges::All[0].seconds,
        (std::min)(duration, ranges::All[ranges::Count - 1].seconds));
    next.chart_linked_tooltip = ini.ReadInt(L"chart_linked_tooltip", next.chart_linked_tooltip) != 0;
    // Only an explicit opt-in may start the sampler before the panel opens.
    next.background_sampling = ini.Read(L"background_sampling") == L"1";
    for (int i = 0; i < metrics::Count; ++i)
    {
        auto limits = next.thresholds[i];
        SettingData::ParseThreshold(ini.Read(ThresholdKey(i, L"warn")), i, limits.warning);
        SettingData::ParseThreshold(ini.Read(ThresholdKey(i, L"crit")), i, limits.critical);
        if (limits.warning <= limits.critical) next.thresholds[i] = limits;
    }
    for (size_t d = 0; d < next.reference_mb_s.size(); ++d)
        SettingData::ParseReference(ini.Read(ReferenceKeys[d]), next.reference_mb_s[d]);
    SettingData::ParseLogStrength(ini.Read(L"net_log_strength"), next.net_log_strength);

    const auto language = ini.Read(L"ui_language");
    if (!language.CompareNoCase(L"zh-CN")) next.language = UiLanguage::Chinese;
    if (!language.CompareNoCase(L"en-US")) next.language = UiLanguage::English;
    const int columns = ini.ReadInt(L"tray_columns", next.tray_columns);
    if (columns > 0 && columns <= SettingData::AllColumns) next.tray_columns = columns;
    next.tray_gap = SpacingFor(ini.ReadInt(L"tray_gap", next.tray_gap)).columns;
    next.tray_replace_max = ini.ReadInt(L"tray_replace_max", next.tray_replace_max) != 0;
    next.show_kps = ini.ReadInt(L"show_kps", next.show_kps) != 0;
    settings = next;
}

void CDataManager::SaveChartOptions() const
{
    if (m_configPath.empty()) return;
    const ConfigSection ini(m_configPath);
    ini.Write(L"history_seconds", settings.history_seconds);
    ini.Write(L"chart_linked_tooltip", int(settings.chart_linked_tooltip));
    ini.Write(L"background_sampling", int(settings.background_sampling));
}

void CDataManager::SaveConfig() const
{
    if (m_configPath.empty()) return;
    SaveChartOptions();
    const ConfigSection ini(m_configPath);
    for (int i = 0; i < metrics::Count; ++i)
    {
        ini.Write(ThresholdKey(i, L"warn"), settings.thresholds[i].warning);
        ini.Write(ThresholdKey(i, L"crit"), settings.thresholds[i].critical);
    }
    for (size_t d = 0; d < settings.reference_mb_s.size(); ++d)
        ini.Write(ReferenceKeys[d], settings.reference_mb_s[d]);
    ini.Write(L"net_log_strength", settings.net_log_strength);
    ini.Write(L"ui_language", settings.language == UiLanguage::Chinese ? L"zh-CN" :
                             settings.language == UiLanguage::English ? L"en-US" : L"auto");
    ini.Write(L"tray_gap", settings.tray_gap);
    ini.Write(L"tray_columns", settings.tray_columns);
    ini.Write(L"tray_replace_max", int(settings.tray_replace_max));
    ini.Write(L"show_kps", int(settings.show_kps));
}
