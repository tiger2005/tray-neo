#include "pch.h"
#include "TrayStrip.h"
#include "TrayCache.h"
#include "DataManager.h"
#pragma comment(lib, "msimg32.lib")

namespace
{
    const wchar_t* const Labels[] = { L"CPU", L"GPU", L"RAM", L"DISK", L"NET↓", L"NET↑" };

    COLORREF MixColor(COLORREF a, COLORREF b, double amount)
    {
        auto mix = [amount](int x, int y) { return int(x + (y - x) * amount + .5); };
        return RGB(mix(GetRValue(a), GetRValue(b)),
                   mix(GetGValue(a), GetGValue(b)),
                   mix(GetBValue(a), GetBValue(b)));
    }

    COLORREF NetworkColor(const panel::Palette& p, double bytes, double referenceMB, int strength)
    {
        if (!metrics::Valid(bytes) || !std::isfinite(referenceMB) || referenceMB <= 0.)
            return p.grid;
        // Mix the original linear and logarithmic curves before rounding to
        // RGB. The linear share keeps faster rates distinguishable.
        const double fraction = (std::min)(1., bytes / metrics::BytesPerMB / referenceMB);
        if (strength <= 0) return MixColor(p.grid, p.interactive, fraction);
        constexpr int doublings = 16;
        constexpr double span = (1u << doublings) - 1.;
        const double logarithmic = std::log2(1. + span * fraction) / doublings;
        const double weight = (std::min)(100, strength) / 100.;
        const double intensity = (1. - weight) * fraction + weight * logarithmic;
        return MixColor(p.grid, p.interactive, intensity);
    }
}

COLORREF TrayColor::Update(COLORREF target, ULONGLONG now, bool animate)
{
    using namespace panel::motion;
    if (!animate || m_to == CLR_INVALID)
        return m_from = m_to = target;
    const auto elapsed = now - m_changed;
    if (elapsed >= FadeMs) m_from = m_to;
    const COLORREF current = Changing()
        ? MixColor(m_from, m_to, Progress(elapsed, FadeMs)) : m_to;
    if (target != m_to)
    {
        // A single RGB step has no intermediate shade worth scheduling.
        if (std::abs(GetRValue(target) - GetRValue(current)) <= 1 &&
            std::abs(GetGValue(target) - GetGValue(current)) <= 1 &&
            std::abs(GetBValue(target) - GetBValue(current)) <= 1)
            return m_from = m_to = target;
        m_from = current;
        m_to = target;
        m_changed = now;
    }
    return current;
}

double KpsGauge::Level(ULONGLONG now) const
{
    if (m_from == m_to) return m_to;
    const double t = panel::motion::Progress(now - m_changed, panel::motion::SlideMs);
    return m_from + (m_to - m_from) * t;
}

void KpsGauge::Set(int count, ULONGLONG now, bool animate)
{
    const double target = (std::min)(count, Full);
    if (target != m_to || !animate)
    {
        m_from = animate && m_count >= 0 ? Level(now) : target;
        m_to = target;
        m_changed = now;
    }
    m_count = count;
}

void TrayStrip::Prepare(CDC& dc, int dpi, int height)
{
    const panel::Scale s{ dpi };
    const int size = (std::max)(7, (std::min)(s(14), height / 2));
    const int label = (std::max)(6, (std::min)(s(12), height * 2 / 5));
    if (m_labelSize == label && m_size == size) return;
    panel::Font(m_label, label, FW_NORMAL, true);
    panel::Font(m_count, label, FW_SEMIBOLD);
    panel::Font(m_value, size, FW_SEMIBOLD);
    m_labelInk = panel::MeasureInk(dc, m_label, L'H');
    m_valueInk = panel::MeasureInk(dc, m_value, L'0');
    m_labelSize = label;
    m_size = size;
}

TrayStrip::Layout TrayStrip::Arrange(CDC& dc, int dpi, const SettingData& cfg)
{
    const panel::Scale s{ dpi };
    if (m_measuredDpi != dpi)
    {
        Prepare(dc, dpi, s(32));
        // Reserve each group's widest label and value, independent of live data.
        const int label = panel::Width(dc, m_label, Labels[metrics::Disk]);
        m_maxWidth = (std::max)({ label, panel::Width(dc, m_value, L"MAX"),
                                  panel::Width(dc, m_value, L"99%") });
        m_defaultWidth = (std::max)(m_maxWidth, panel::Width(dc, m_value, L"100%"));
        m_netWidth = (std::max)(panel::Width(dc, m_label, Labels[metrics::Download]),
                                panel::Width(dc, m_value, L"999M"));
        m_measuredDpi = dpi;
    }
    return Compose(dpi, cfg, cfg.tray_replace_max ? m_maxWidth : m_defaultWidth, m_netWidth);
}

int TrayStrip::FallbackWidth(const SettingData& cfg)
{
    return Compose(96, cfg, cfg.tray_replace_max ? 30 : 36, 36).width;
}

TrayStrip::Layout TrayStrip::Compose(int dpi, const SettingData& cfg, int usage, int network)
{
    const panel::Scale s{ dpi };
    Layout layout;
    const auto spacing = SpacingFor(cfg.tray_gap);
    int x = s(4);
    if (cfg.show_kps)
    {
        layout.gauge = {x, x + s(KpsGauge::Width)};
        // Only the gauge starts a separate group. Give it the next Carbon
        // spacing step, including when the first system column is hidden.
        const int gap = cfg.tray_columns ? s(spacing.afterGauge) : 0;
        layout.gaugeHitEnd = layout.gauge.right + gap / 2;
        x = layout.gauge.right + gap;
    }
    bool first = true;
    for (int i = 0; i < metrics::Count; ++i)
    {
        if (!cfg.Visible(i)) continue;
        const bool net = i >= metrics::Download;
        if (!first) x += s(spacing.columns);
        const int width = net ? network : usage;
        layout.slots[i] = {x, x + width};
        x += width;
        first = false;
    }
    layout.width = x + s(4);
    return layout;
}

int TrayStrip::Measure(CDC& dc, int dpi, const SettingData& settings)
{
    return Arrange(dc, dpi, settings).width;
}

// Small semicircular Carbon gauge. The foreground has flat ends and
// a 0..16 scale. Only the arc saturates; the count is independent.
// AlphaBlend keeps the host background intact and needs no per-frame
// GDI+ startup when both popups are closed.
void TrayStrip::Gauge(CDC& dc, CRect box, panel::Scale s,
                      const panel::Palette& p, double level, const CString& value, COLORREF fill)
{
    const int radius = (std::min)({ s(KpsGauge::Width / 2), box.Width() / 2, box.Height() - s(1) });
    if (radius <= 0) return;
    const int width = radius * 2;
    const int x = box.CenterPoint().x - radius;
    const int y = box.top + (box.Height() - radius) / 2;
    const int thickness = (std::max)(2, s(3));
    const double fraction = (std::max)(0., (std::min)(1., level / KpsGauge::Full));

    // Cache coverage and angle per device pixel. Only the color changes
    // while the value animates. The mask is rebuilt on a DPI/height change.
    if (m_radius != radius || m_thickness != thickness)
    {
        m_gauge.Destroy();
        m_mask.clear();
        m_mask.reserve(width * radius);
        if (!m_gauge.Create(width, -radius, 32, CImage::createAlphaChannel))
        {
            m_radius = 0;
            return;
        }
        m_radius = radius;
        m_thickness = thickness;
        constexpr double pi = 3.141592653589793;
        for (int row = 0; row < radius; ++row)
            for (int col = 0; col < width; ++col)
            {
                const double dx = radius - col - .5, dy = radius - row - .5;
                const double depth = radius - std::hypot(dx, dy);
                double a = (std::min)({1., depth + .5, thickness - depth + .5});
                m_mask.push_back({ float(std::atan2(dy, dx) / pi), BYTE(255 * (std::max)(0., a) + .5) });
            }
    }
    // 32-bit premultiplied BGRA. A subtle divider color separates the track
    // from arbitrary host wallpapers without an opaque backing tile.
    auto* pixel = static_cast<DWORD*>(m_gauge.GetBits());
    const double blend = 3.141592653589793 * (radius - thickness * .5);
    for (const auto& part : m_mask)
    {
        const double q = (std::max)(0., (std::min)(1., (fraction - part.angle) * blend + .5));
        auto channel = [&](int base, int active) {
            return DWORD((base + (active - base) * q) * part.coverage / 255. + .5);
        };
        *pixel++ = (DWORD(part.coverage) << 24) |
            (channel(GetRValue(p.grid), GetRValue(fill)) << 16) |
            (channel(GetGValue(p.grid), GetGValue(fill)) << 8) |
             channel(GetBValue(p.grid), GetBValue(fill));
    }
    m_gauge.AlphaBlend(dc.m_hDC, x, y);
    const int top = y + thickness + s(1);
    const CRect number(box.left, top, box.right, y + radius + s(2));
    panel::Text(dc, m_count, value, number, p.text, DT_CENTER);
}

CRect TrayStrip::Draw(CDC& dc, CRect rect, int dpi, bool dark, const SettingData& cfg,
                      const metrics::Readings& values, double level, int count,
                      ULONGLONG now, bool animate, const metrics::NetworkLoad& load, TrayCache* cache)
{
    const int saved = dc.SaveDC();
    dc.IntersectClipRect(rect);
    dc.SetBkMode(TRANSPARENT);
    dc.SetTextAlign(TA_TOP | TA_LEFT | TA_NOUPDATECP);
    const panel::Palette p(dark);
    const panel::Scale s{ dpi };
    const auto layout = Arrange(dc, dpi, cfg);
    Prepare(dc, dpi, rect.Height());
    const bool bars = rect.Height() >= s(28);
    m_animatedBounds.SetRectEmpty();
    // Never blend between light and dark palettes or replay stale changes.
    const bool tween = animate && m_dark == dark && now - m_lastPaint <= 1000;
    m_dark = dark;
    m_lastPaint = now;
    const int thick = s(2);
    // Spend the former 1 DIP bottom inset above the strip. This shifts the
    // whole stack down without reducing either text gap or clipping the track.
    const int barTop = rect.bottom - thick;
    const int free = rect.Height() - m_labelInk.height - m_valueInk.height;
    const int pad = bars ? s(1) : (std::max)(0, free / 4);
    const int drop = (std::min)(pad, s(1));
    const int labelTop = rect.top + pad + drop;
    const int labelEnd = labelTop + m_labelInk.height;
    const int limit = bars ? barTop : rect.bottom - pad + drop;
    const int valueTop = labelEnd + (std::max)(0, (limit - labelEnd - m_valueInk.height) / 2);
    // Gauge centers its arc in the remaining box. Shift its top twice (the
    // label already moved once) to move that center by one inset.
    const int gaugeTop = labelEnd + (valueTop - labelEnd) / 2 + (bars ? drop : 0);

    // A single rounded mapping keeps labels, bars and hit regions aligned when
    // the host temporarily draws at the previous width after an option change.
    auto edge = [&](int pos) { return rect.left + MulDiv(pos, rect.Width(), layout.width); };
    // Separate the static headings from the readings. Even when every pixel
    // can be reused, advance the animation state and compute the hit regions.
    if (!cache || !cache->Begin(dc, rect, dpi, dark, cfg))
    {
        auto heading = [&](Layout::Span span, const wchar_t* text) {
            const auto box = m_labelInk.Bounds(edge(span.left), labelTop, edge(span.right));
            panel::Text(dc, m_label, text, box, p.secondary, DT_CENTER);
        };
        if (cfg.show_kps) heading(layout.gauge, L"KPS");
        for (int id = 0; id < metrics::Count; ++id)
            if (cfg.Visible(id)) heading(layout.slots[id], Labels[id]);
        if (cache) cache->SaveLabels(dc);
    }

    using Reuse = TrayCache::Reuse;
    CRect kpsRect(0, 0, 0, 0);
    if (cfg.show_kps)
    {
        const int left = edge(layout.gauge.left), right = edge(layout.gauge.right);
        const COLORREF target = count >= KpsGauge::Full ? p.danger : count >= KpsGauge::Warn ? p.caution : p.interactive;
        const COLORREF fill = m_gaugeColor.Update(target, now, tween);
        CString text;
        text.Format(L"%d", count);
        if (!cache || cache->Restore(dc, TrayCache::Gauge, left, right, {text, fill, -1, CLR_INVALID, level}) == Reuse::None)
            Gauge(dc, CRect(left, gaugeTop, right, rect.bottom), s, p, level, text, fill);
        kpsRect.SetRect(rect.left, rect.top, edge(layout.gaugeHitEnd), rect.bottom);
        if (m_gaugeColor.Changing()) m_animatedBounds |= kpsRect;
    }
    else m_gaugeColor = {};
    for (int id = 0; id < metrics::Count; ++id)
    {
        auto& colors = m_colors[id];
        if (!cfg.Visible(id))
        {
            colors = {};
            continue;
        }
        const int left = edge(layout.slots[id].left);
        const int right = edge(layout.slots[id].right);
        const bool net = id >= metrics::Download;
        const CRect body = m_valueInk.Bounds(left, valueTop, right);
        const double raw = values[id];
        const double check = net ? raw / metrics::BytesPerMB : raw;
        const auto& thresholds = cfg.thresholds[id];
        const bool valid = metrics::Valid(raw);
        const COLORREF target = !valid ? p.secondary : check >= thresholds.critical ? p.critical :
                                check >= thresholds.warning ? p.warning : p.text;
        TrayCache::Cell cell;
        cell.ink = colors.reading.Update(target, now, tween && valid);
        if (colors.reading.Changing()) m_animatedBounds |= body;
        if (net)
        {
            const auto speed = panel::Speed(raw, true);
            cell.text = speed.number + speed.unit;
        }
        else cell.text = panel::Percent(raw, cfg.tray_replace_max);

        const CRect track(left + s(2), barTop, right - s(2), rect.bottom);
        if (!bars || (!net && !valid) || track.IsRectEmpty())
            colors.bar = {};
        else if (net)
        {
            const int d = id - metrics::Download;
            const auto shade = NetworkColor(p, load[d], cfg.reference_mb_s[d], cfg.net_log_strength);
            cell.length = track.Width();
            cell.bar = colors.bar.Update(shade, now, tween);
        }
        else
        {
            cell.length = int(std::round(track.Width() * (std::min)(100., raw) / 100.));
            const COLORREF accent = raw >= thresholds.warning ? target : p.line[id];
            cell.bar = colors.bar.Update(accent, now, tween && cell.length > 0);
        }
        if (colors.bar.Changing()) m_animatedBounds |= track;

        const auto reuse = cache ? cache->Restore(dc, id, left, right, cell) : Reuse::None;
        if (reuse == Reuse::None)
            panel::Text(dc, m_value, cell.text, body, cell.ink, DT_CENTER);
        if (reuse == Reuse::All || cell.length < 0) continue;
        if (!net) dc.FillSolidRect(track, p.grid);
        panel::Line(dc, track.left, track.top, cell.length, thick, cell.bar);
    }
    if (cache) cache->Finish(dc);
    m_animatedBounds &= rect;
    if (saved) dc.RestoreDC(saved);
    return kpsRect;
}
