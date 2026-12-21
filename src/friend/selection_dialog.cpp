#include "modal.h"
#include "friend.h"
#include "window_text.h"

#include <vector>

namespace {
enum ControlId { IdFriends = 100, IdOk, IdCancel };

struct DialogStateZjx {
    HINSTANCE instance = nullptr;
    HWND parent = nullptr;
    HWND window = nullptr;
    HWND friends = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    SocialPlatformZjx* platform = nullptr;
    ServiceType service = ServiceType::QQ;
    std::string groupId;
    std::vector<std::string> candidates;
    std::vector<std::string> selected;
    bool accepted = false;
};

int scaled(const DialogStateZjx& state, int value) {
    return MulDiv(value, static_cast<int>(state.dpi), 96);
}

using app_internal::wide;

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
            state->font = CreateFontW(-MulDiv(12, static_cast<int>(state->dpi), 72),
                                      0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            CreateWindowExW(0, L"STATIC", L"选择要邀请的好友（可多选）", WS_CHILD | WS_VISIBLE,
                            scaled(*state, 20), scaled(*state, 18), scaled(*state, 340),
                            scaled(*state, 28), window, nullptr, state->instance, nullptr);
            state->friends = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_EXTENDEDSEL | LBS_NOINTEGRALHEIGHT,
                scaled(*state, 20), scaled(*state, 52), scaled(*state, 410), scaled(*state, 250),
                window, reinterpret_cast<HMENU>(IdFriends),
                state->instance, nullptr);
            HWND ok = CreateWindowExW(0, L"BUTTON", L"邀请", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                      scaled(*state, 220), scaled(*state, 320),
                                      scaled(*state, 100), scaled(*state, 38), window,
                                      reinterpret_cast<HMENU>(IdOk), state->instance, nullptr);
            HWND cancel = CreateWindowExW(0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE,
                                          scaled(*state, 330), scaled(*state, 320),
                                          scaled(*state, 100), scaled(*state, 38), window,
                                          reinterpret_cast<HMENU>(IdCancel), state->instance, nullptr);
            SendMessageW(state->friends, WM_SETFONT, reinterpret_cast<WPARAM>(state->font), TRUE);
            SendMessageW(ok, WM_SETFONT, reinterpret_cast<WPARAM>(state->font), TRUE);
            SendMessageW(cancel, WM_SETFONT, reinterpret_cast<WPARAM>(state->font), TRUE);
            const auto members = state->platform->groups.groupMembers(state->service, state->groupId);
            for (const auto& contact : state->platform->contacts.friends(state->service)) {
                bool alreadyMember = false;
                for (const auto& member : members) {
                    if (member.first.id() == contact.friendUserId()) alreadyMember = true;
                }
                if (alreadyMember) continue;
                const auto profile = state->platform->userProfile(contact.friendUserId());
                if (!profile) continue;
                state->candidates.push_back(profile->id());
                std::wstring label = wide(contact.remark().empty() ? profile->nickname() : contact.remark());
                label += L"（" + wide(profile->nickname()) + L" / " + wide(profile->id()) + L"）";
                SendMessageW(state->friends, LB_ADDSTRING, 0,
                             reinterpret_cast<LPARAM>(label.c_str()));
            }
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wParam) == IdOk) {
                const int count = static_cast<int>(SendMessageW(state->friends, LB_GETSELCOUNT, 0, 0));
                if (count <= 0) {
                    MessageBoxW(window, L"请至少选择一名好友。", L"邀请好友", MB_OK | MB_ICONWARNING);
                    return 0;
                }
                std::vector<int> indexes(static_cast<std::size_t>(count));
                SendMessageW(state->friends, LB_GETSELITEMS, count,
                             reinterpret_cast<LPARAM>(indexes.data()));
                for (const int index : indexes) {
                    if (index >= 0 && static_cast<std::size_t>(index) < state->candidates.size()) {
                        state->selected.push_back(state->candidates[static_cast<std::size_t>(index)]);
                    }
                }
                state->accepted = true;
                DestroyWindow(window);
            } else if (LOWORD(wParam) == IdCancel) {
                DestroyWindow(window);
            }
            return 0;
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

bool FriendSelectionDialogZjx::show(HINSTANCE instance, HWND parent, SocialPlatformZjx& platform,
                                    ServiceType service, const std::string& groupId,
                                    std::vector<std::string>& selectedUserIds) {
    const wchar_t* className = L"SocialPlatformFriendSelectionDialogZjx";
    DialogStateZjx state;
    state.instance = instance;
    state.parent = parent;
    state.platform = &platform;
    state.service = service;
    state.groupId = groupId;
    state.dpi = app_internal::windowDpi(parent);
    const int width = scaled(state, 470);
    const int height = scaled(state, 410);
    if (!app_internal::showModal(instance, parent, className, dialogProc,
                                 L"邀请好友入群", width, height, &state)) return false;
    if (state.accepted) selectedUserIds = std::move(state.selected);
    return state.accepted;
}
