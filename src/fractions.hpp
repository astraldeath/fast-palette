#pragma once

#include <string_view>

namespace palette {
inline std::wstring_view vulgar_fraction(wchar_t symbol) {
    switch (symbol) {
    case L'¼': return L"1/4";
    case L'½': return L"1/2";
    case L'¾': return L"3/4";
    case L'⅐': return L"1/7";
    case L'⅑': return L"1/9";
    case L'⅒': return L"1/10";
    case L'⅓': return L"1/3";
    case L'⅔': return L"2/3";
    case L'⅕': return L"1/5";
    case L'⅖': return L"2/5";
    case L'⅗': return L"3/5";
    case L'⅘': return L"4/5";
    case L'⅙': return L"1/6";
    case L'⅚': return L"5/6";
    case L'⅛': return L"1/8";
    case L'⅜': return L"3/8";
    case L'⅝': return L"5/8";
    case L'⅞': return L"7/8";
    default: return {};
    }
}
}
