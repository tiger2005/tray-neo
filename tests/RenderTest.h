#pragma once
#include "pch.h"
#include "DataManager.h"
#include "TrayStrip.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); \
    std::exit(1); \
} } while (false)

// Keep the CImage DC attached only while drawing. Save consumes the canvas.
class Canvas
{
public:
    Canvas(int w, int h, COLORREF bg)
    {
        CHECK(m_image.Create(w, h, 24));
        dc.Attach(m_image.GetDC());
        dc.SetBkMode(TRANSPARENT);
        dc.FillSolidRect(0, 0, w, h, bg);
    }
    ~Canvas() { Release(); }
    void Save(const CString& path)
    {
        Release();
        CHECK(SUCCEEDED(m_image.Save(path, Gdiplus::ImageFormatPNG)));
    }
    CDC dc;

private:
    void Release()
    {
        if (!dc.GetSafeHdc()) return;
        dc.Detach();
        m_image.ReleaseDC();
    }
    CImage m_image;
};

struct SpacingCase { int columns, gauge; };
static constexpr SpacingCase Spacings[] = {{8, 12}, {12, 16}, {16, 24}};

metrics::Readings Fixture(int t);
void CheckOptionsDialog();
void CheckActivity(bool live);
void CheckTray();
void CheckTrayCache();
void WritePreviews(const wchar_t* frameDir);
