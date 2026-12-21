#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <string>

// 界面只在读写 Windows 控件时转换编码，业务数据和文件始终使用 UTF-8。
namespace app_internal {
inline std::wstring wide(const std::string& value) {
    if (value.empty()) return {};
    const int count = MultiByteToWideChar(CP_UTF8, 0, value.data(),
                                          static_cast<int>(value.size()), nullptr, 0);
    std::wstring result(count, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                        result.data(), count);
    return result;
}

inline std::string utf8(const std::wstring& value) {
    if (value.empty()) return {};
    const int count = WideCharToMultiByte(CP_UTF8, 0, value.data(),
                                          static_cast<int>(value.size()), nullptr, 0,
                                          nullptr, nullptr);
    std::string result(count, '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                        result.data(), count, nullptr, nullptr);
    return result;
}

inline std::wstring windowText(HWND control) {
    // 缓冲区给结尾的零字符留一个位置，读取后只保留实际复制的文字。
    std::wstring value(GetWindowTextLengthW(control) + 1, L'\0');
    const int copied = GetWindowTextW(control, value.data(), static_cast<int>(value.size()));
    value.resize(copied);
    return value;
}

// 列表项可能包含长昵称和备注，按实际字符数分配缓冲区。
inline std::wstring listItemText(HWND list, UINT index) {
    const auto length = SendMessageW(list, LB_GETTEXTLEN, index, 0);
    if (length == LB_ERR) return {};
    std::wstring value(length + 1, L'\0');
    const auto copied = SendMessageW(list, LB_GETTEXT, index, reinterpret_cast<LPARAM>(value.data()));
    if (copied == LB_ERR) return {};
    value.resize(copied);
    return value;
}

inline std::string text(HWND control) {
    return utf8(windowText(control));
}
}  // namespace app_internal
