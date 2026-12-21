#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace app_internal {
UINT windowDpi(HWND window);
bool showModal(HINSTANCE instance, HWND parent, const wchar_t* className, WNDPROC procedure,
               const wchar_t* title, int width, int height, void* state);
}
