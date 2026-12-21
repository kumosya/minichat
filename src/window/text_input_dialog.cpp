#include "modal.h"
#include "window.h"

#include <string>

namespace {
constexpr int IdValue = 101;
constexpr int IdConfirm = 102;
constexpr int IdCancel = 103;

struct DialogStateZjx {
    HWND parent = nullptr;
    HWND edit = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    std::wstring title;
    std::wstring label;
    std::string value;
    bool accepted = false;
};

using app_internal::utf8;

LRESULT CALLBACK dialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<DialogStateZjx*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        state = static_cast<DialogStateZjx*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (!state) return DefWindowProcW(window, message, wParam, lParam);
    switch (message) {
        case WM_CREATE: {
            const auto s = [&](int value) { return MulDiv(value, static_cast<int>(state->dpi), 96); };
            state->font = CreateFontW(-MulDiv(12, static_cast<int>(state->dpi), 72), 0, 0, 0,
                                      FW_NORMAL, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            const auto add = [&](const wchar_t* type, const wchar_t* text, DWORD style,
                                 int x, int y, int width, int height, int id) {
                HWND control = CreateWindowExW(type == std::wstring(L"EDIT") ? WS_EX_CLIENTEDGE : 0,
                    type, text, WS_CHILD | WS_VISIBLE | style, s(x), s(y), s(width), s(height), window,
                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
                SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(state->font), TRUE);
                return control;
            };
            add(L"STATIC", state->label.c_str(), SS_LEFT, 24, 24, 350, 28, 0);
            state->edit = add(L"EDIT", L"", ES_AUTOHSCROLL, 24, 58, 350, 34, IdValue);
            add(L"BUTTON", L"确定", BS_DEFPUSHBUTTON, 98, 112, 90, 36, IdConfirm);
            add(L"BUTTON", L"取消", 0, 210, 112, 90, 36, IdCancel);
            SetFocus(state->edit);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wParam) == IdConfirm) {
                const auto value = app_internal::windowText(state->edit);
                if (value.empty()) {
                    MessageBoxW(window, L"名称不能为空。", L"输入错误", MB_OK | MB_ICONWARNING);
                    return 0;
                }
                state->value = utf8(value);
                state->accepted = true;
                DestroyWindow(window);
                return 0;
            }
            if (LOWORD(wParam) == IdCancel) {
                DestroyWindow(window);
                return 0;
            }
            break;
        case WM_CLOSE:
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            DeleteObject(state->font);
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}

bool TextInputDialogZjx::show(HINSTANCE instance, HWND parent, const std::wstring& title,
                           const std::wstring& label, std::string& value) {
    const wchar_t* className = L"SocialPlatformTextInputDialog";
    DialogStateZjx state;
    state.parent = parent;
    state.title = title;
    state.label = label;
    state.dpi = app_internal::windowDpi(parent);
    const int width = MulDiv(420, static_cast<int>(state.dpi), 96);
    const int height = MulDiv(210, static_cast<int>(state.dpi), 96);
    if (!app_internal::showModal(instance, parent, className, dialogProc,
                                 title.c_str(), width, height, &state)) return false;
    if (state.accepted) value = state.value;
    return state.accepted;
}
