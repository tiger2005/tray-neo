#include "RenderTest.h"
#include "TrayCache.h"
#include <cstring>

namespace
{
    // Compare RGB bytes, including untouched margins and the spaces between
    // columns. Canvas is a 24-bit DIB with a width divisible by four.
    BITMAP Pixels(CDC& dc)
    {
        BITMAP bitmap{};
        CHECK(::GetObject(::GetCurrentObject(dc.m_hDC, OBJ_BITMAP), sizeof(bitmap), &bitmap));
        CHECK(bitmap.bmBits && bitmap.bmBitsPixel == 24);
        return bitmap;
    }

    void CheckReuse()
    {
        Canvas image(128, 40, 0);
        const CRect area(4, 3, 124, 35);
        SettingData cfg;
        TrayCache cache;
        TrayCache::Cell cell{L"3K", RGB(200,200,200), 32, RGB(10,30,70)};
        auto update = [&](bool hit) {
            image.dc.FillSolidRect(area, RGB(16,16,16));
            image.dc.SetPixelV(75, 7, RGB(50,60,70));
            CHECK(cache.Begin(image.dc, area, 96, true, cfg) == hit);
            if (!hit) cache.SaveLabels(image.dc);
            const auto result = cache.Restore(image.dc, metrics::Download, 6, 56, cell);
            cache.Finish(image.dc);
            return result;
        };
        using Reuse = TrayCache::Reuse;
        CHECK(update(false) == Reuse::None);
        CHECK(update(true) == Reuse::All);
        cell.bar = RGB(75,100,225);
        CHECK(update(true) == Reuse::Reading);
        cell.text = L"2K";
        CHECK(update(true) == Reuse::None);
        cell.length = -1;
        CHECK(update(true) == Reuse::None);
        CHECK(update(true) == Reuse::All);
        image.dc.SetPixelV(75, 7, RGB(51,60,70));
        CHECK(!cache.Begin(image.dc, area, 96, true, cfg));
    }

    void CompareFrames()
    {
        TrayStrip reference, cached;
        TrayCache cache;
        Canvas a(1024, 96, 0), b(1024, 96, 0);
        const auto pa = Pixels(a.dc), pb = Pixels(b.dc);
        const auto bytes = size_t(pa.bmWidthBytes) * pa.bmHeight;
        SettingData cfg;
        metrics::Readings values{99, 8, 60, 12, 126000., 14000.};
        metrics::NetworkLoad load{50000., 4000.};
        ULONGLONG now = 10000;
        int frames = 0;
        for (int dpi : {96, 120, 144, 192, 96})
        {
            const panel::Scale s{dpi};
            bool dark = true;
            int height = s(32), x = 11, count = 0;
            double level = 0.;
            COLORREF bg = RGB(44,46,59);
            cfg = {};
            cfg.show_kps = true;
            auto compare = [&](int repeats, bool clipped = false) {
                int width = reference.Measure(a.dc, dpi, cfg);
                CHECK(cached.Measure(b.dc, dpi, cfg) == width);
                const CRect rect(x, 7, x + width, 7 + height);
                for (int frame = 0; frame < repeats; ++frame)
                {
                    auto paint = [&](TrayStrip& strip, CDC& dc, TrayCache* reuse) {
                        const int saved = dc.SaveDC();
                        dc.FillSolidRect(0, 0, 1024, 96, bg);
                        dc.FillSolidRect(x + 4, 12, width / 2, 8, RGB(32,55,77));
                        if (clipped) dc.IntersectClipRect(x + 5, 13, x + width / 2, 24);
                        auto hit = strip.Draw(dc, rect, dpi, dark, cfg, values, level, count,
                                              now, true, load, reuse);
                        dc.RestoreDC(saved);
                        return hit;
                    };
                    const auto hit = paint(reference, a.dc, nullptr);
                    CHECK(paint(cached, b.dc, &cache) == hit);
                    CHECK(reference.AnimatedBounds() == cached.AnimatedBounds());
                    CHECK(::GdiFlush());
                    CHECK(std::memcmp(pa.bmBits, pb.bmBits, bytes) == 0);
                    now += 17;
                    ++frames;
                }
            };
            compare(3);
            values[metrics::Cpu] = 3;
            values[metrics::Disk] = -1;
            values[metrics::Download] = 12000000.;
            load[0] = 9000000.;
            compare(10);
            load[1] = 4999999.;
            compare(4);
            load[1] = 0.;
            compare(10);
            count = 18;
            for (level = 0.; level < 16.; level += 1.25) compare(1);
            count = 0;
            level = 0.;
            compare(9);
            bg = RGB(6,18,40);
            compare(2);
            x += s(9);
            compare(2);
            compare(1, true);
            compare(2);
            dark = false;
            bg = RGB(238,240,244);
            compare(2);
            cfg.tray_gap = 8;
            cfg.show_kps = false;
            cfg.tray_replace_max = true;
            cfg.tray_columns &= ~(1 << metrics::Gpu);
            values[metrics::Cpu] = 100;
            values[metrics::Disk] = 25;
            cfg.net_log_strength = 100;
            compare(9);
            height = s(23);
            compare(2);
        }
        std::printf("Cache matches direct drawing in %d frames, including hit and animation bounds\n", frames);
    }
}

void CheckTrayCache()
{
    CheckReuse();
    CompareFrames();
}
