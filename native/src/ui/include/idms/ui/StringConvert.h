#ifndef IDMS_UI_STRING_CONVERT_H_
#define IDMS_UI_STRING_CONVERT_H_

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <afxwin.h>

#include <string>

namespace idms {
namespace ui {

inline std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) {
        return std::wstring();
    }
    const int required = ::MultiByteToWideChar(
        CP_UTF8, 0UL, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (required <= 0) {
        return std::wstring();
    }
    std::wstring wide(static_cast<std::size_t>(required), L'\0');
    ::MultiByteToWideChar(
        CP_UTF8, 0UL, utf8.data(), static_cast<int>(utf8.size()), &wide[0], required);
    return wide;
}

inline std::string WideToUtf8(const wchar_t* wide) {
    if (wide == nullptr || wide[0] == L'\0') {
        return std::string();
    }
    const int required = ::WideCharToMultiByte(
        CP_UTF8, 0UL, wide, -1, nullptr, 0, nullptr, nullptr);
    if (required <= 1) {
        return std::string();
    }
    std::string utf8(static_cast<std::size_t>(required - 1), '\0');
    ::WideCharToMultiByte(
        CP_UTF8, 0UL, wide, -1, &utf8[0], required, nullptr, nullptr);
    return utf8;
}

inline CString ToCString(const std::string& utf8) {
    return CString(Utf8ToWide(utf8).c_str());
}

inline std::string ToUtf8(const CString& text) {
    return WideToUtf8(text.GetString());
}

}  // namespace ui
}  // namespace idms

#endif  // IDMS_UI_STRING_CONVERT_H_
