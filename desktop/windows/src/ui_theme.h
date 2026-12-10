#pragma once

#include <string>

namespace voicestick {

inline std::wstring& UiFontFamilyRef() {
    static std::wstring family = L"Microsoft YaHei UI";
    return family;
}
inline int& UiFontScaleRef() {
    static int scale = 100;
    return scale;
}
inline const std::wstring& UiFontFamily() { return UiFontFamilyRef(); }
inline int UiFontScalePercent() { return UiFontScaleRef(); }
inline void SetUiFont(std::wstring family, int scale_percent) {
    if (!family.empty()) UiFontFamilyRef() = std::move(family);
    if (scale_percent < 70) scale_percent = 70;
    if (scale_percent > 200) scale_percent = 200;
    UiFontScaleRef() = scale_percent;
}

}  // namespace voicestick
