#include "modal.h"
#include "window.h"

#include <windowsx.h>

namespace {
constexpr int IdListZjx = 101;
constexpr int IdCloseZjx = 102;
constexpr int IdViewProfileZjx = 1001;
constexpr int IdPrivateChatZjx = 1002;
constexpr int IdToggleFollowZjx = 1003;
constexpr int IdAddFriendZjx = 1004;
constexpr int IdToggleBlacklistZjx = 1005;

struct RelationsDialogStateZjx {
    HINSTANCE instance = nullptr;
    HWND parent = nullptr;
    HWND window = nullptr;
    HWND summary = nullptr;
    HWND list = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    SocialPlatformZjx* platform = nullptr;
    bool followers = false;
    std::vector<UserZjx> users;
    std::string selectedUserId;
    WeiboRelationActionZjx action = WeiboRelationActionZjx::None;
};

int scale(const RelationsDialogStateZjx& state, int value) {
    return MulDiv(value, static_cast<int>(state.dpi), 96);
}

void refresh(RelationsDialogStateZjx& state) {
    state.users = state.followers
        ? state.platform->feed.followers(ServiceType::Weibo)
        : state.platform->feed.followedUsers(ServiceType::Weibo);
    SetWindowTextW(state.summary,
        (std::wstring(state.followers ? L"粉丝 " : L"关注 ") +
         std::to_wstring(state.users.size())).c_str());
    SendMessageW(state.list, LB_RESETCONTENT, 0, 0);
    for (std::size_t index = 0; index < state.users.size(); ++index) {
        const auto& user = state.users[index];
        const bool following = state.platform->feed.isFollowing(user.id());
        const bool followedBy = state.platform->feed.isFollowedBy(user.id());
        std::wstring relation = following && followedBy
            ? L"互相关注" : (following ? L"已关注" : L"关注了你");
        const std::wstring row = app_internal::wide(user.nickname()) + L"    " + relation;
        const auto item = SendMessageW(state.list, LB_ADDSTRING, 0,
                                       reinterpret_cast<LPARAM>(row.c_str()));
        SendMessageW(state.list, LB_SETITEMDATA, item, static_cast<LPARAM>(index));
    }
}

std::optional<std::size_t> selectedIndex(const RelationsDialogStateZjx& state) {
    const auto selected = SendMessageW(state.list, LB_GETCURSEL, 0, 0);
    if (selected == LB_ERR) return std::nullopt;
    const auto index = static_cast<std::size_t>(
        SendMessageW(state.list, LB_GETITEMDATA, selected, 0));
    return index < state.users.size() ? std::optional<std::size_t>(index) : std::nullopt;
}

void showResult(RelationsDialogStateZjx& state,
                const OperationResultZjx& result) {
    MessageBoxW(state.window, app_internal::wide(result.second).c_str(),
                result.first ? L"操作成功" : L"操作失败",
                MB_OK | (result.first ? MB_ICONINFORMATION : MB_ICONWARNING));
    if (result.first) refresh(state);
}

void showContextMenu(RelationsDialogStateZjx& state, POINT screenPoint) {
    const auto index = selectedIndex(state);
    if (!index) return;
    const auto user = state.users[*index];
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IdViewProfileZjx, L"查看资料");
    AppendMenuW(menu, MF_STRING, IdPrivateChatZjx, L"私聊");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IdToggleFollowZjx,
                state.platform->feed.isFollowing(user.id()) ? L"取消关注" : L"关注");
    if (!state.platform->contacts.isFriend(ServiceType::Weibo, user.id())) {
        AppendMenuW(menu, MF_STRING, IdAddFriendZjx, L"添加好友");
    }
    AppendMenuW(menu, MF_STRING, IdToggleBlacklistZjx,
                state.platform->contacts.isBlacklisted(user.id()) ? L"移出黑名单" : L"加入黑名单");
    const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY,
                                       screenPoint.x, screenPoint.y, 0,
                                       state.window, nullptr);
    DestroyMenu(menu);
    if (command == IdViewProfileZjx || command == IdPrivateChatZjx) {
        state.selectedUserId = user.id();
        state.action = command == IdViewProfileZjx
            ? WeiboRelationActionZjx::ViewProfile
            : WeiboRelationActionZjx::PrivateChat;
        DestroyWindow(state.window);
    } else if (command == IdToggleFollowZjx) {
        showResult(state, state.platform->feed.setFollowing(
            user.id(), !state.platform->feed.isFollowing(user.id())));
    } else if (command == IdAddFriendZjx) {
        showResult(state, state.platform->contacts.sendFriendRequest(
            ServiceType::Weibo, user.id(), ""));
    } else if (command == IdToggleBlacklistZjx) {
        const bool blocked = state.platform->contacts.isBlacklisted(user.id());
        if (blocked || MessageBoxW(state.window,
                L"拉黑后双方会自动取消关注，确定继续吗？", L"加入黑名单",
                MB_YESNO | MB_ICONWARNING) == IDYES) {
            showResult(state, state.platform->contacts.setBlacklist(user.id(), !blocked));
        }
    }
}

LRESULT CALLBACK dialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<RelationsDialogStateZjx*>(
        GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        state = static_cast<RelationsDialogStateZjx*>(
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
            state->summary = CreateWindowExW(0, L"STATIC", L"",
                WS_CHILD | WS_VISIBLE | SS_LEFT, scale(*state, 24), scale(*state, 20),
                scale(*state, 400), scale(*state, 30), window, nullptr,
                state->instance, nullptr);
            state->list = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                scale(*state, 24), scale(*state, 58), scale(*state, 400), scale(*state, 270),
                window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IdListZjx)),
                state->instance, nullptr);
            {
                HWND close = CreateWindowExW(0, L"BUTTON", L"关闭",
                    WS_CHILD | WS_VISIBLE, scale(*state, 174), scale(*state, 345),
                    scale(*state, 100), scale(*state, 38), window,
                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(IdCloseZjx)),
                    state->instance, nullptr);
                for (HWND control : {state->summary, state->list, close}) {
                    SendMessageW(control, WM_SETFONT,
                                 reinterpret_cast<WPARAM>(state->font), TRUE);
                }
            }
            refresh(*state);
            return 0;
        case WM_CONTEXTMENU:
            if (reinterpret_cast<HWND>(wParam) == state->list) {
                POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                if (point.x != -1 && point.y != -1) {
                    POINT client = point;
                    ScreenToClient(state->list, &client);
                    const auto hit = SendMessageW(state->list, LB_ITEMFROMPOINT, 0,
                                                  MAKELPARAM(client.x, client.y));
                    if (HIWORD(hit) == 0) {
                        SendMessageW(state->list, LB_SETCURSEL, LOWORD(hit), 0);
                    }
                }
                showContextMenu(*state, point);
                return 0;
            }
            break;
        case WM_COMMAND:
            if (LOWORD(wParam) == IdListZjx && HIWORD(wParam) == LBN_DBLCLK) {
                const auto index = selectedIndex(*state);
                if (index) {
                    state->selectedUserId = state->users[*index].id();
                    state->action = WeiboRelationActionZjx::PrivateChat;
                    DestroyWindow(window);
                }
                return 0;
            }
            if (LOWORD(wParam) == IdCloseZjx) {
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

WeiboRelationActionZjx WeiboRelationsDialogZjx::show(
    HINSTANCE instance, HWND parent, SocialPlatformZjx& platform, bool followers,
    std::string& selectedUserId) {
    const wchar_t* className = L"SocialPlatformWeiboRelationsDialogZjx";
    RelationsDialogStateZjx state;
    state.instance = instance;
    state.parent = parent;
    state.platform = &platform;
    state.followers = followers;
    state.dpi = app_internal::windowDpi(parent);
    const int width = scale(state, 470);
    const int height = scale(state, 445);
    if (!app_internal::showModal(instance, parent, className, dialogProc,
                                 followers ? L"我的粉丝" : L"我的关注", width, height, &state)) return WeiboRelationActionZjx::None;
    selectedUserId = state.selectedUserId;
    return state.action;
}
