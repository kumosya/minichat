#include "modal.h"
#include "core.h"
#include "user.h"
#include "window.h"

#include <string>
#include <vector>

namespace {
enum ControlId {
    IdRemark = 101,
    IdPrimary = 102,
    IdSecondary = 103,
    IdTertiary = 104,
    IdClose = 105,
    IdCommonList = 106,
    IdTemporary = 107,
    IdAvatar = 108
};

using app_internal::wide;

using app_internal::utf8;

struct DialogStateZjx {
    HINSTANCE instance = nullptr;
    HWND parent = nullptr;
    HWND window = nullptr;
    HWND remark = nullptr;
    HWND primary = nullptr;
    HWND secondary = nullptr;
    HWND tertiary = nullptr;
    HWND commonLabel = nullptr;
    HWND commonList = nullptr;
    HFONT font = nullptr;
    HFONT titleFont = nullptr;
    HBITMAP avatarBitmap = nullptr;
    UINT dpi = 96;
    SocialPlatformZjx* platform = nullptr;
    UserSearchResultZjx result;
    std::vector<UserZjx> commonUsers;
    bool existingFriend = false;
    bool changed = false;
};

using app_internal::text;

void showResult(HWND owner, const OperationResultZjx& result) {
    MessageBoxW(owner, wide(result.second).c_str(), result.first ? L"操作成功" : L"操作失败",
                MB_OK | (result.first ? MB_ICONINFORMATION : MB_ICONWARNING));
}

HWND addControl(DialogStateZjx& state, DWORD exStyle, const wchar_t* type, const wchar_t* text,
                DWORD style, int x, int y, int width, int height, int id = 0) {
    const auto s = [&](int value) { return MulDiv(value, static_cast<int>(state.dpi), 96); };
    HWND control = CreateWindowExW(exStyle, type, text, WS_CHILD | WS_VISIBLE | style,
                                   s(x), s(y), s(width), s(height), state.window,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                   state.instance, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(state.font), TRUE);
    return control;
}

// 共同好友列表的显示
void populateCommonFriends(DialogStateZjx& state) {
    // 先清空列表，再从平台获取共同好友并显示
    state.commonUsers = state.platform->contacts.mutualFriends(state.result.service(), state.result.user().id());

    SendMessageW(state.commonList, LB_RESETCONTENT, 0, 0);
    for (std::size_t index = 0; index < state.commonUsers.size(); ++index) {
        const auto& user = state.commonUsers[index];
        std::wstring row = wide(user.nickname()) + L" (" + wide(user.id()) + L")";
        const auto item = SendMessageW(state.commonList, LB_ADDSTRING, 0,
                                       reinterpret_cast<LPARAM>(row.c_str()));
        SendMessageW(state.commonList, LB_SETITEMDATA, item, static_cast<LPARAM>(index));
    }
    if (state.commonUsers.empty()) {
        SendMessageW(state.commonList, LB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(L"暂无共同好友"));
    }
    ShowWindow(state.commonLabel, SW_SHOW);
    ShowWindow(state.commonList, SW_SHOW);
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
                                      FW_NORMAL, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            state->titleFont = CreateFontW(-MulDiv(18, static_cast<int>(state->dpi), 72), 0, 0, 0,
                                           FW_BOLD, FALSE, FALSE, FALSE,
                                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                           CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            HWND title = addControl(*state, 0, L"STATIC", wide(state->result.user().nickname()).c_str(),
                                    SS_LEFT, 28, 22, 300, 38);
            SendMessageW(title, WM_SETFONT, reinterpret_cast<WPARAM>(state->titleFont), TRUE);
            HWND avatar = addControl(*state, 0, L"STATIC", L"",
                                     SS_BITMAP | SS_CENTERIMAGE | SS_NOTIFY,
                                     350, 18, 82, 82, IdAvatar);
            state->avatarBitmap = AvatarUtilsZjx::circularBitmap(
                state->result.user().avatarPath(), wide(state->result.user().nickname()),
                MulDiv(72, static_cast<int>(state->dpi), 96));
            SendMessageW(avatar, STM_SETIMAGE, IMAGE_BITMAP,
                         reinterpret_cast<LPARAM>(state->avatarBitmap));
            const auto line = [&](const std::wstring& label, const std::wstring& value, int y,
                                  int valueWidth = 300) {
                addControl(*state, 0, L"STATIC", label.c_str(), SS_LEFT, 28, y, 100, 28);
                addControl(*state, 0, L"STATIC", value.c_str(), SS_LEFT, 132, y, valueWidth, 28);
            };
            line(ServiceDirectoryZjx::displayName(state->result.service()) + L"号",
                 wide(state->result.serviceAccountId()), 72, 200);
            line(L"来源服务", ServiceDirectoryZjx::displayName(state->result.service()), 106);
            line(L"出生日期", DateTimeZjx::formatDate(state->result.user().birthTimestamp()), 140);
            line(L"所在地", wide(state->result.user().location()), 174);
            line(L"状态", state->platform->userOnline(state->result.user().id()) ? L"在线" : L"离线", 208);
            addControl(*state, 0, L"STATIC", L"备注", SS_LEFT, 28, 252, 80, 28);
            state->remark = addControl(*state, WS_EX_CLIENTEDGE, L"EDIT",
                wide(state->platform->contacts.friendRemark(state->result.service(), state->result.user().id())).c_str(),
                ES_AUTOHSCROLL, 108, 246, state->existingFriend ? 218 : 324, 34, IdRemark);
            if (state->existingFriend) {
                state->primary = addControl(*state, 0, L"BUTTON", L"更改备注", 0,
                                            336, 245, 96, 36, IdPrimary);
                state->secondary = addControl(*state, 0, L"BUTTON", L"删除好友", 0,
                                              28, 302, 110, 38, IdSecondary);
                state->tertiary = addControl(*state, 0, L"BUTTON", L"查看共同好友", 0,
                                             150, 302, 140, 38, IdTertiary);
                addControl(*state, 0, L"BUTTON", L"关闭", 0, 302, 302, 130, 38, IdClose);
            } else {
                state->primary = addControl(*state, 0, L"BUTTON", L"添加好友", BS_DEFPUSHBUTTON,
                                            92, 302, 130, 38, IdPrimary);
                addControl(*state, 0, L"BUTTON", L"临时会话", 0, 232, 302, 100, 38, IdTemporary);
                addControl(*state, 0, L"BUTTON", L"取消", 0, 342, 302, 90, 38, IdClose);
            }
            state->commonLabel = addControl(*state, 0, L"STATIC", L"共同好友名片（双击查看）",
                                            SS_LEFT, 28, 366, 260, 28);
            state->commonList = addControl(*state, WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                                           WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                                           28, 398, 404, 105, IdCommonList);
            ShowWindow(state->commonLabel, SW_HIDE);
            ShowWindow(state->commonList, SW_HIDE);
            return 0;
        }
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            if (id == IdPrimary) {
                const auto result = state->existingFriend
                    ? state->platform->contacts.updateFriend(state->result.service(), state->result.user().id(),
                                                    text(state->remark))
                    : state->platform->contacts.sendFriendRequest(state->result.service(), state->result.user().id(),
                                                         text(state->remark));
                showResult(window, result);
                if (result.first) {
                    state->changed = true;
                    if (!state->existingFriend) DestroyWindow(window);
                }
                return 0;
            }
            if (id == IdSecondary && state->existingFriend) {
                if (MessageBoxW(window, L"确定删除该好友吗？", L"删除好友",
                                MB_YESNO | MB_ICONWARNING) == IDYES) {
                    const auto result = state->platform->contacts.removeFriend(
                        state->result.service(), state->result.user().id());
                    showResult(window, result);
                    if (result.first) {
                        state->changed = true;
                        DestroyWindow(window);
                    }
                }
                return 0;
            }
            // 共同好友列表的显示
            if (id == IdTertiary && state->existingFriend) {
                populateCommonFriends(*state);
                return 0;
            }
            if (id == IdTemporary && !state->existingFriend) {
                std::string message;
                if (TextInputDialogZjx::show(state->instance, window, L"临时会话",
                                          L"输入要发送给该用户的临时消息", message)) {
                    const auto result = state->platform->chat.sendPrivateMessage(
                        state->result.service(), state->result.user().id(), message, "temporary", true);
                    showResult(window, result);
                    if (result.first) {
                        state->changed = true;
                        DestroyWindow(window);
                    }
                }
                return 0;
            }
            if (id == IdCommonList && HIWORD(wParam) == LBN_DBLCLK && !state->commonUsers.empty()) {
                const auto selected = SendMessageW(state->commonList, LB_GETCURSEL, 0, 0);
                if (selected != LB_ERR) {
                    const auto index = static_cast<std::size_t>(
                        SendMessageW(state->commonList, LB_GETITEMDATA, selected, 0));
                    if (index < state->commonUsers.size()) {
                        const auto& user = state->commonUsers[index];
                        const auto account = user.serviceIds().find(state->result.service());
                        if (account != user.serviceIds().end()) {
                            UserCardDialogZjx nested(state->instance, window, *state->platform);
                            state->changed = nested.show({user, state->result.service(), account->second}) ||
                                             state->changed;
                        }
                    }
                }
                return 0;
            }
            if (id == IdClose) {
                DestroyWindow(window);
                return 0;
            }
            if (id == IdAvatar) {
                std::string ignored;
                AvatarDialogZjx::show(state->instance, window, state->result.user().avatarPath(),
                                      false, ignored);
                return 0;
            }
            break;
        }
        case WM_CLOSE:
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            DeleteObject(state->font);
            DeleteObject(state->titleFont);
            if (state->avatarBitmap) DeleteObject(state->avatarBitmap);
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}

UserCardDialogZjx::UserCardDialogZjx(HINSTANCE instance, HWND parent, SocialPlatformZjx& platform)
    : instance_(instance), parent_(parent), platform_(platform) {}

bool UserCardDialogZjx::show(const UserSearchResultZjx& result) {
    const wchar_t* className = L"SocialPlatformUserCardDialog";
    DialogStateZjx state;
    state.instance = instance_;
    state.parent = parent_;
    state.platform = &platform_;
    state.result = result;
    state.existingFriend = platform_.contacts.isFriend(result.service(), result.user().id());
    state.dpi = app_internal::windowDpi(parent_);
    const int width = MulDiv(480, static_cast<int>(state.dpi), 96);
    const int height = MulDiv(570, static_cast<int>(state.dpi), 96);
    if (!app_internal::showModal(instance_, parent_, className, dialogProc,
                                 L"用户资料卡", width, height, &state)) return false;
    return state.changed;
}
