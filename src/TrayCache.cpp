#include "pch.h"
#include "TrayCache.h"
#include "DataManager.h"
#include <cstring>

namespace
{
    int CacheableDepth(CDC& dc, const CRect& r)
    {
        // Only ordinary GDI back buffers. TrafficMonitor's Direct2D bridge
        // uses an ARGB DIB and its own alpha-aware text rendering.
        if (r.IsRectEmpty() || r.Width() > 4096 || r.Height() > 256 ||
            ::GetObjectType(dc.m_hDC) != OBJ_MEMDC || dc.GetMapMode() != MM_TEXT ||
            ::GetGraphicsMode(dc.m_hDC) != GM_COMPATIBLE || ::GetLayout(dc.m_hDC) != 0)
            return 0;
        CRect clip;
        if (dc.GetClipBox(clip) != SIMPLEREGION || (r & clip) != r) return 0;
        BITMAP bitmap{};
        const auto handle = ::GetCurrentObject(dc.m_hDC, OBJ_BITMAP);
        if (!::GetObject(handle, sizeof(bitmap), &bitmap)) return 0;
        if (bitmap.bmBitsPixel == 24 || (bitmap.bmBitsPixel == 32 && !bitmap.bmBits))
            return bitmap.bmBitsPixel;
        return 0;
    }
}

bool TrayCache::Layout::operator==(const Layout& b) const
{
    return width == b.width && height == b.height && dpi == b.dpi && depth == b.depth &&
           columns == b.columns && gap == b.gap && dark == b.dark &&
           gauge == b.gauge && replaceMax == b.replaceMax;
}

bool TrayCache::Capture(CImage& image, CDC& dc)
{
    const auto hdc = image.GetDC();
    const bool ok = ::BitBlt(hdc, 0, 0, m_layout.width, m_layout.height, dc.m_hDC,
                             m_rect.left, m_rect.top, SRCCOPY) != FALSE;
    image.ReleaseDC();
    return ok;
}

bool TrayCache::Begin(CDC& dc, CRect rect, int dpi, bool dark, const SettingData& cfg)
{
    m_enabled = false;
    const int depth = CacheableDepth(dc, rect);
    if (!depth) return m_valid = false;
    const Layout key{rect.Width(), rect.Height(), dpi, depth, cfg.tray_columns,
                     cfg.tray_gap, dark, cfg.show_kps, cfg.tray_replace_max};
    if (!(key == m_layout)) m_valid = false;
    if (key.width != m_layout.width || key.height != m_layout.height)
    {
        m_layout = {};
        for (auto image : { &m_background[0], &m_background[1], &m_labels, &m_frame })
        {
            image->Destroy();
            if (!image->Create(key.width, -key.height, 32)) return false;
        }
    }
    m_rect = rect;
    m_layout = key;
    // ClearType and antialiased arcs depend on the exact pixels underneath.
    // Compare the fresh host background, including nonuniform skins.
    m_front ^= 1;
    if (!Capture(m_background[m_front], dc) || !::GdiFlush()) return m_valid = false;
    m_enabled = true;
    m_dirty = false;
    if (!m_valid || std::memcmp(m_background[0].GetBits(), m_background[1].GetBits(),
                                size_t(key.width) * key.height * sizeof(DWORD)) != 0)
        return m_valid = false;
    // One transfer for the common case: the whole strip is unchanged.
    m_valid = m_frame.BitBlt(dc.m_hDC, rect.left, rect.top) != FALSE;
    return m_valid;
}

void TrayCache::SaveLabels(CDC& dc)
{
    if (m_enabled) m_enabled = Capture(m_labels, dc);
}

TrayCache::Reuse TrayCache::Restore(CDC& dc, int id, int left, int right, const Cell& next)
{
    if (!m_enabled) return m_valid ? Reuse::All : Reuse::None;
    auto& old = m_cells[id];
    Reuse reuse = Reuse::None;
    if (m_valid)
    {
        // A new opaque track can cover the old one. A disappearing track
        // needs the clean background, just like a shrinking number.
        if (old.ink == next.ink && old.text == next.text && old.level == next.level &&
            (next.length >= 0 || old.length < 0))
        {
            if (old.length == next.length && old.bar == next.bar) return Reuse::All;
            reuse = Reuse::Reading;
        }
        else if (right > left && !m_labels.BitBlt(dc.m_hDC, left, m_rect.top, right - left,
                                                  m_layout.height, left - m_rect.left, 0, SRCCOPY))
        {
            // Keep the previous pixels rather than drawing over them. Retry
            // with a full direct render on the next host paint.
            m_enabled = false;
            return Reuse::All;
        }
    }
    old = next;
    m_dirty = true;
    return reuse;
}

void TrayCache::Finish(CDC& dc)
{
    if (!m_enabled) m_valid = false;
    else if (m_dirty) m_valid = Capture(m_frame, dc);
}
