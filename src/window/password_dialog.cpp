#include "modal.h"
#include "window.h"

namespace {
enum ControlIdZjx {
    IdCurrentPasswordZjx = 101,
    IdNewPasswordZjx,
    IdConfirmPasswordZjx,
    IdSavePasswordZjx,
    IdCancelPasswordZjx
};

struct PasswordDialogStateZjx {
    HINSTANCE instance = nullptr;
    HWND parent = nullptr;
    HWND window = nullptr;
    HWND currentPassword = nullptr;
    HWND newPassword = nullptr;
    HWND confirmPassword = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    std::string currentValue;
    std::string newValue;
    bool accepted = false;
};

int scaled(const PasswordDialogStateZjx& state, int value) {
    return MulDiv(value, static_cast<int>(state.dpi), 96);
}

HWND addControl(PasswordDialogStateZjx& state, DWORD exStyle, const wchar_t* type,
                const wchar_t* caption, DWORD style, int x, int y, int width,
                int height, int id) {
    HWND control = CreateWindowExW(
        exStyle, type, caption, WS_CHILD | WS_VISIBLE | style,
        scaled(state, x), scaled(state, y), scaled(state, width), scaled(state, height),
        state.window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        state.instance, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(state.font), TRUE);
    return control;
}

using app_internal::text;

LRESULT CALLBACK dialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<PasswordDialogStateZjx*>(
        GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        state = static_cast<PasswordDialogStateZjx*>(
            reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        state->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (!state) return DefWindowProcW(window, message, wParam, lParam);

    switch (message) {
        case WM_CREATE:
            state->font = CreateFontW(-MulDiv(12, static_cast<int>(state->dpi), 72),
                                      0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            addControl(*state, 0, L"STATIC", L"原密码", SS_LEFT,
                       28, 30, 110, 30, 0);
            state->currentPassword = addControl(
                *state, WS_EX_CLIENTEDGE, L"EDIT", L"",
                ES_PASSWORD | ES_AUTOHSCROLL, 145, 24, 280, 34, IdCurrentPasswordZjx);
            addControl(*state, 0, L"STATIC", L"新密码", SS_LEFT,
                       28, 82, 110, 30, 0);
            state->newPassword = addControl(
                *state, WS_EX_CLIENTEDGE, L"EDIT", L"",
                ES_PASSWORD | ES_AUTOHSCROLL, 145, 76, 280, 34, IdNewPasswordZjx);
            addControl(*state, 0, L"STATIC", L"确认新密码", SS_LEFT,
                       28, 134, 110, 30, 0);
            state->confirmPassword = addControl(
                *state, WS_EX_CLIENTEDGE, L"EDIT", L"",
                ES_PASSWORD | ES_AUTOHSCROLL, 145, 128, 280, 34, IdConfirmPasswordZjx);
            addControl(*state, 0, L"BUTTON", L"修改", BS_DEFPUSHBUTTON,
                       145, 195, 120, 38, IdSavePasswordZjx);
            addControl(*state, 0, L"BUTTON", L"取消", 0,
                       285, 195, 120, 38, IdCancelPasswordZjx);
            SetFocus(state->currentPassword);
            return 0;
        case WM_COMMAND:
            if (LOWORD(wParam) == IdSavePasswordZjx) {
                const std::string current = text(state->currentPassword);
                const std::string next = text(state->newPassword);
                const std::string confirmation = text(state->confirmPassword);
                if (current.empty()) {
                    MessageBoxW(window, L"请输入原密码。", L"输入错误",
                                MB_OK | MB_ICONWARNING);
                    return 0;
                }
                if (next.size() < 4) {
                    MessageBoxW(window, L"新密码至少需要 4 个字符。", L"输入错误",
                                MB_OK | MB_ICONWARNING);
                    return 0;
                }
                if (next != confirmation) {
                    MessageBoxW(window, L"两次输入的新密码不一致。", L"输入错误",
                                MB_OK | MB_ICONWARNING);
                    return 0;
                }
                state->currentValue = current;
                state->newValue = next;
                state->accepted = true;
                DestroyWindow(window);
                return 0;
            }
            if (LOWORD(wParam) == IdCancelPasswordZjx) {
                DestroyWindow(window);
                return 0;
            }
            break;
        case WM_CLOSE:
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            if (state->font) DeleteObject(state->font);
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}

bool PasswordDialogZjx::show(HINSTANCE instance, HWND parent,
                             std::string& currentPassword, std::string& newPassword) {
    const wchar_t* className = L"SocialPlatformPasswordDialogZjx";
    PasswordDialogStateZjx state;
    state.instance = instance;
    state.parent = parent;
    state.dpi = app_internal::windowDpi(parent);
    const int width = scaled(state, 470);
    const int height = scaled(state, 290);
    if (!app_internal::showModal(instance, parent, className, dialogProc,
                                 L"修改密码", width, height, &state)) return false;
    if (!state.accepted) return false;
    currentPassword = state.currentValue;
    newPassword = state.newValue;
    return true;
}
