#include "modal.h"

namespace app_internal {
UINT windowDpi(HWND window) {
    HDC dc = GetDC(window);
    if (!dc) return 96;
    const int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(window, dc);
    return dpi > 0 ? static_cast<UINT>(dpi) : 96;
}

// 调用方持有弹窗状态，创建窗口时由 WM_NCCREATE 取回 state。
// 整个弹窗关闭后才返回，调用方可以直接读取用户选择。
bool showModal(HINSTANCE instance, HWND parent, const wchar_t* className, WNDPROC procedure,
               const wchar_t* title, int width, int height, void* state) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.hInstance = instance;
    wc.lpfnWndProc = procedure;
    wc.lpszClassName = className;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;

    RECT rect{};
    GetWindowRect(parent, &rect);
    HWND dialog = CreateWindowExW(WS_EX_DLGMODALFRAME, className, title,
        WS_CAPTION | WS_SYSMENU | WS_POPUP,
        rect.left + (rect.right - rect.left - width) / 2,
        rect.top + (rect.bottom - rect.top - height) / 2,
        width, height, parent, nullptr, instance, state);
    if (!dialog) return false;

    const bool restore = IsWindowEnabled(parent);
    if (restore) EnableWindow(parent, FALSE);
    ShowWindow(dialog, SW_SHOW);
    MSG message{};
    bool completed = true;
    while (IsWindow(dialog)) {
        const BOOL status = GetMessageW(&message, nullptr, 0, 0);
        if (status <= 0) {
            // WM_QUIT 属于主消息循环。先释放弹窗，再把退出码交给外层循环。
            if (IsWindow(dialog)) DestroyWindow(dialog);
            if (status == 0) PostQuitMessage(static_cast<int>(message.wParam));
            completed = false;
            break;
        }
        if (!IsDialogMessageW(dialog, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (restore && IsWindow(parent)) {
        EnableWindow(parent, TRUE);
        SetForegroundWindow(parent);
    }
    return completed;
}
}  // namespace app_internal
