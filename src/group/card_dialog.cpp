#include "modal.h"
#include "group.h"
#include "window_text.h"

#include <string>

namespace {
enum ControlId { IdEnterChat = 101, IdClose };

using app_internal::wide;

struct DialogStateZjx {
    HINSTANCE instance = nullptr;
    HWND window = nullptr;
    SocialPlatformZjx* platform = nullptr;
    ServiceType service = ServiceType::QQ;
    std::string groupId;
    HFONT font = nullptr;
    HFONT titleFont = nullptr;
    UINT dpi = 96;
    bool enterChat = false;
};

HWND addControl(DialogStateZjx& state, DWORD exStyle, const wchar_t* type, const wchar_t* caption,
                DWORD style, int x, int y, int width, int height, int id = 0) {
    const auto scale = [&](int value) { return MulDiv(value, static_cast<int>(state.dpi), 96); };
    HWND control = CreateWindowExW(exStyle, type, caption, WS_CHILD | WS_VISIBLE | style,
                                   scale(x), scale(y), scale(width), scale(height), state.window,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                   state.instance, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(state.font), TRUE);
    return control;
}

LRESULT CALLBACK dialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<DialogStateZjx*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        state = static_cast<DialogStateZjx*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        state->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (!state) return DefWindowProcW(window, message, wParam, lParam);
    switch (message) {
        case WM_CREATE: {
            state->font = CreateFontW(-MulDiv(12, static_cast<int>(state->dpi), 72), 0, 0, 0,
                                      FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                      DEFAULT_PITCH, L"Microsoft YaHei UI");
            state->titleFont = CreateFontW(-MulDiv(18, static_cast<int>(state->dpi), 72), 0, 0, 0,
                                           FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                           CLEARTYPE_QUALITY, DEFAULT_PITCH,
                                           L"Microsoft YaHei UI");
            const auto info = state->platform->groups.groupInfo(state->service, state->groupId);
            if (!info) {
                DestroyWindow(window);
                return 0;
            }
            HWND title = addControl(*state, 0, L"STATIC", wide(info->name()).c_str(), SS_LEFT,
                                    28, 22, 410, 38);
            SendMessageW(title, WM_SETFONT, reinterpret_cast<WPARAM>(state->titleFont), TRUE);
            const auto line = [&](const std::wstring& label, const std::wstring& value, int y) {
                addControl(*state, 0, L"STATIC", label.c_str(), SS_LEFT, 28, y, 100, 28);
                addControl(*state, 0, L"STATIC", value.c_str(), SS_LEFT, 132, y, 310, 28);
            };
            line(L"群聊号", wide(info->id()), 76);
            line(L"来源服务", ServiceDirectoryZjx::displayName(info->service()), 110);
            line(L"管理模式", wide(groupPolicy(info->service()).name()), 144);
            line(L"群主 ID", wide(info->ownerUserId()), 178);
            line(L"类型", info->parentGroupId().empty() ? L"群聊" : L"临时讨论组", 212);
            line(L"成员数", std::to_wstring(
                state->platform->groups.groupMembers(info->service(), info->id()).size()), 246);
            addControl(*state, 0, L"STATIC", L"群规则", SS_LEFT, 28, 286, 100, 28);
            addControl(*state, WS_EX_CLIENTEDGE, L"EDIT",
                       state->platform->groups.groupPolicyDescription(info->service(), info->id()).c_str(),
                       ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL,
                       28, 318, 414, 90);
            addControl(*state, 0, L"BUTTON", L"进入聊天", BS_DEFPUSHBUTTON,
                       104, 430, 120, 40, IdEnterChat);
            addControl(*state, 0, L"BUTTON", L"关闭", 0,
                       246, 430, 120, 40, IdClose);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wParam) == IdEnterChat) {
                state->enterChat = true;
                DestroyWindow(window);
            } else if (LOWORD(wParam) == IdClose) {
                DestroyWindow(window);
            }
            return 0;
        case WM_CLOSE:
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            DeleteObject(state->font);
            DeleteObject(state->titleFont);
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}

GroupCardDialogZjx::GroupCardDialogZjx(HINSTANCE instance, HWND parent, SocialPlatformZjx& platform)
    : instance_(instance), parent_(parent), platform_(platform) {}

bool GroupCardDialogZjx::show(ServiceType service, const std::string& groupId) {
    const wchar_t* className = L"SocialPlatformGroupCardDialog";
    DialogStateZjx state;
    state.instance = instance_;
    state.platform = &platform_;
    state.service = service;
    state.groupId = groupId;
    state.dpi = app_internal::windowDpi(parent_);
    const int width = MulDiv(500, static_cast<int>(state.dpi), 96);
    const int height = MulDiv(540, static_cast<int>(state.dpi), 96);
    if (!app_internal::showModal(instance_, parent_, className, dialogProc,
                                 L"群聊资料卡", width, height, &state)) return false;
    return state.enterChat;
}
