#include "modal.h"
#include "window.h"

#include <algorithm>

namespace {
constexpr int IdSearchZjx = 101;
constexpr int IdConfirmZjx = 102;
constexpr int IdCancelZjx = 103;

struct SearchDialogStateZjx {
    HINSTANCE instance = nullptr;
    HWND parent = nullptr;
    HWND window = nullptr;
    HWND search = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    SocialPlatformZjx* platform = nullptr;
    std::vector<UserSearchResultZjx> results;
    std::string selectedUserId;
    bool updating = false;
    bool accepted = false;
};

int scale(const SearchDialogStateZjx& state, int value) {
    return MulDiv(value, static_cast<int>(state.dpi), 96);
}

using app_internal::text;

void refresh(SearchDialogStateZjx& state) {
    if (state.updating) return;
    const std::string query = text(state.search);
    state.results.clear();
    if (!query.empty()) {
        const auto* current = state.platform->currentUser();
        for (const auto& result : state.platform->searchUsers(query)) {
            if (result.service() == ServiceType::Weibo &&
                (!current || result.user().id() != current->id())) {
                state.results.push_back(result);
            }
        }
    }
    state.updating = true;
    SendMessageW(state.search, CB_RESETCONTENT, 0, 0);
    for (const auto& result : state.results) {
        const std::wstring label = app_internal::wide(result.user().nickname()) + L"（微博）";
        SendMessageW(state.search, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(label.c_str()));
    }
    SetWindowTextW(state.search, app_internal::wide(query).c_str());
    COMBOBOXINFO info{};
    info.cbSize = sizeof(info);
    if (GetComboBoxInfo(state.search, &info) && info.hwndItem) {
        SetFocus(info.hwndItem);
        SendMessageW(info.hwndItem, EM_SETSEL, query.size(), query.size());
    }
    SendMessageW(state.search, CB_SHOWDROPDOWN, state.results.empty() ? FALSE : TRUE, 0);
    state.updating = false;
}

LRESULT CALLBACK dialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<SearchDialogStateZjx*>(
        GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        state = static_cast<SearchDialogStateZjx*>(
            reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        state->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (!state) return DefWindowProcW(window, message, wParam, lParam);
    switch (message) {
        case WM_CREATE: {
            state->font = CreateFontW(-MulDiv(12, static_cast<int>(state->dpi), 72),
                                      0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            HWND label = CreateWindowExW(0, L"STATIC", L"输入微博昵称、账号或平台 ID",
                WS_CHILD | WS_VISIBLE | SS_LEFT, scale(*state, 24), scale(*state, 24),
                scale(*state, 360), scale(*state, 30), window, nullptr,
                state->instance, nullptr);
            SendMessageW(label, WM_SETFONT, reinterpret_cast<WPARAM>(state->font), TRUE);
            state->search = CreateWindowExW(0, L"COMBOBOX", L"",
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL,
                scale(*state, 24), scale(*state, 60), scale(*state, 360), scale(*state, 230),
                window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IdSearchZjx)),
                state->instance, nullptr);
            SendMessageW(state->search, WM_SETFONT,
                         reinterpret_cast<WPARAM>(state->font), TRUE);
            for (const auto& button : {
                     std::tuple<const wchar_t*, int, int>{L"确定", 98, IdConfirmZjx},
                     std::tuple<const wchar_t*, int, int>{L"取消", 210, IdCancelZjx}}) {
                HWND control = CreateWindowExW(0, L"BUTTON", std::get<0>(button),
                    WS_CHILD | WS_VISIBLE |
                        (std::get<2>(button) == IdConfirmZjx ? BS_DEFPUSHBUTTON : 0),
                    scale(*state, std::get<1>(button)), scale(*state, 118),
                    scale(*state, 90), scale(*state, 38), window,
                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(std::get<2>(button))),
                    state->instance, nullptr);
                SendMessageW(control, WM_SETFONT,
                             reinterpret_cast<WPARAM>(state->font), TRUE);
            }
            SetFocus(state->search);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wParam) == IdSearchZjx && HIWORD(wParam) == CBN_EDITCHANGE) {
                refresh(*state);
                return 0;
            }
            if (LOWORD(wParam) == IdConfirmZjx) {
                int selected = static_cast<int>(SendMessageW(state->search, CB_GETCURSEL, 0, 0));
                if (selected < 0 && state->results.size() == 1) selected = 0;
                if (selected < 0 || static_cast<std::size_t>(selected) >= state->results.size()) {
                    MessageBoxW(window, L"没有找到匹配的微博用户。", L"查找用户",
                                MB_OK | MB_ICONINFORMATION);
                    return 0;
                }
                state->selectedUserId = state->results[static_cast<std::size_t>(selected)].user().id();
                state->accepted = true;
                DestroyWindow(window);
                return 0;
            }
            if (LOWORD(wParam) == IdCancelZjx) {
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

bool WeiboUserSearchDialogZjx::show(HINSTANCE instance, HWND parent,
                                    SocialPlatformZjx& platform,
                                    std::string& selectedUserId) {
    const wchar_t* className = L"SocialPlatformWeiboUserSearchDialogZjx";
    SearchDialogStateZjx state;
    state.instance = instance;
    state.parent = parent;
    state.platform = &platform;
    state.dpi = app_internal::windowDpi(parent);
    const int width = scale(state, 430);
    const int height = scale(state, 220);
    if (!app_internal::showModal(instance, parent, className, dialogProc,
                                 L"查找微博用户", width, height, &state)) return false;
    if (!state.accepted) return false;
    selectedUserId = state.selectedUserId;
    return true;
}
