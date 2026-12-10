#pragma once

#include <Windows.h>
#include <ShellScalingApi.h>

#include "ui_theme.h"

#pragma comment(lib, "Shcore.lib")

namespace voicestick {

inline UINT GetDpiForHwnd(HWND hwnd) {
    if (hwnd) {
        UINT dpi = GetDpiForWindow(hwnd);
        if (dpi != 0) return dpi;
    }
    HDC dc = GetDC(nullptr);
    UINT dpi = static_cast<UINT>(GetDeviceCaps(dc, LOGPIXELSX));
    ReleaseDC(nullptr, dc);
    return dpi != 0 ? dpi : 96;
}

inline int ScalePx(int px, UINT dpi) {
    return MulDiv(px, static_cast<int>(dpi), 96);
}

inline float ScaleF(int px, UINT dpi) {
    return static_cast<float>(ScalePx(px, dpi));
}

// Per-Monitor DPI-aware work area for the monitor that contains `hwnd`.
// Falls back to the primary monitor work area if the monitor cannot be determined.
inline RECT GetWorkAreaForWindow(HWND hwnd) {
    HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(monitor, &mi)) {
        return mi.rcWork;
    }
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    return work;
}

inline HFONT CreateUiFont(UINT dpi) {
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof(metrics);
    // The UI is localized to Simplified Chinese; keep the system size and weight
    // but use a font that covers the Chinese glyphs consistently on Windows 10/11.
    auto make_font = [](NONCLIENTMETRICSW& m) -> HFONT {
        lstrcpynW(m.lfMessageFont.lfFaceName, UiFontFamily().c_str(), LF_FACESIZE);
        const int scale = UiFontScalePercent();
        if (scale != 100) {
            m.lfMessageFont.lfHeight = MulDiv(m.lfMessageFont.lfHeight, scale, 100);
        }
        return CreateFontIndirectW(&m.lfMessageFont);
    };
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi)) {
        return make_font(metrics);
    }
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0)) {
        return make_font(metrics);
    }
    return reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
}

} // namespace voicestick
