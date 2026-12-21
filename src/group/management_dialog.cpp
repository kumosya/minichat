#include "modal.h"
#include "friend.h"
#include "group.h"
#include "user.h"
#include "window.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>
#include <windowsx.h>

namespace {
enum ControlId {
    IdSearch = 101,
    IdMembers,
    IdInvite,
    IdSwitch,
    IdDiscussion,
    IdJoinMode,
    IdInviteMode,
    IdQuestion,
    IdAnswer,
    IdSaveRules,
    IdLeave,
    IdClose
};

enum ContextId { IdKick = 1001, IdPromote, IdDemote, IdViewAvatar, IdCopyAvatar };

constexpr const wchar_t* JoinModeLabelsZjx[] = {
    L"直接加群", L"发送申请后加群", L"回答问题并发送验证消息",
    L"正确回答问题后加群", L"正确回答问题并发送验证消息", L"禁止其他人加入"
};
constexpr const char* JoinModeValuesZjx[] = {
    "direct", "apply", "question_verify", "question", "question_and_verify", "forbidden"
};
constexpr const wchar_t* InviteModeLabelsZjx[] = {
    L"自由拉人", L"需要发送验证消息", L"禁止拉人"
};
constexpr const char* InviteModeValuesZjx[] = {"free", "verify", "forbidden"};

using app_internal::wide;

using app_internal::text;

struct DialogStateZjx {
    HINSTANCE instance = nullptr;
    HWND parent = nullptr;
    HWND window = nullptr;
    HWND summary = nullptr;
    HWND policy = nullptr;
    HWND search = nullptr;
    HWND members = nullptr;
    HWND joinModeLabel = nullptr;
    HWND inviteModeLabel = nullptr;
    HWND joinMode = nullptr;
    HWND inviteMode = nullptr;
    HWND question = nullptr;
    HWND answer = nullptr;
    HWND saveRules = nullptr;
    HWND switchButton = nullptr;
    HWND discussionButton = nullptr;
    HWND leaveButton = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    SocialPlatformZjx* platform = nullptr;
    ServiceType service = ServiceType::QQ;
    std::string groupId;
    std::vector<std::pair<UserZjx, GroupRole>> allMembers;
    std::vector<std::pair<UserZjx, GroupRole>> visibleMembers;
    bool changed = false;
    bool rulesVisible = false;
};

int scaled(const DialogStateZjx& state, int value) {
    return MulDiv(value, static_cast<int>(state.dpi), 96);
}

HWND addControl(DialogStateZjx& state, DWORD exStyle, const wchar_t* type, const wchar_t* caption,
                DWORD style, int x, int y, int width, int height, int id = 0) {
    HWND control = CreateWindowExW(exStyle, type, caption, WS_CHILD | WS_VISIBLE | style,
                                   scaled(state, x), scaled(state, y), scaled(state, width),
                                   scaled(state, height), state.window,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), state.instance,
                                   nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(state.font), TRUE);
    return control;
}

int findValue(const char* const* values, std::size_t size, const std::string& value) {
    for (std::size_t index = 0; index < size; ++index) {
        if (value == values[index]) return static_cast<int>(index);
    }
    return 0;
}

GroupRole currentRole(const DialogStateZjx& state, bool& found) {
    found = false;
    const auto* current = state.platform->currentUser();
    if (!current) return GroupRole::Member;
    for (const auto& member : state.allMembers) {
        if (member.first.id() == current->id()) {
            found = true;
            return member.second;
        }
    }
    return GroupRole::Member;
}

void setQuestionHints(DialogStateZjx& state) {
    SendMessageW(state.question, EM_SETCUEBANNER, TRUE,
                 reinterpret_cast<LPARAM>(L"请输入入群问题"));
    SendMessageW(state.answer, EM_SETCUEBANNER, TRUE,
                 reinterpret_cast<LPARAM>(L"请输入正确答案"));
}

void updateQuestionControls(DialogStateZjx& state) {
    const int selected = static_cast<int>(SendMessageW(state.joinMode, CB_GETCURSEL, 0, 0));
    const std::string mode = selected >= 0 ? JoinModeValuesZjx[selected] : std::string{};
    const auto rules = groupPolicy(state.service).joinRules(mode);
    const bool showQuestion = state.rulesVisible && rules.question;
    const bool showAnswer = state.rulesVisible && rules.checkAnswer;
    ShowWindow(state.question, showQuestion ? SW_SHOW : SW_HIDE);
    ShowWindow(state.answer, showAnswer ? SW_SHOW : SW_HIDE);
    setQuestionHints(state);
}

void refreshMembers(DialogStateZjx& state) {
    state.visibleMembers.clear();
    std::string query = text(state.search);
    std::transform(query.begin(), query.end(), query.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    SendMessageW(state.members, LB_RESETCONTENT, 0, 0);
    for (const auto& member : state.allMembers) {
        std::string candidate = member.first.nickname() + " " + member.first.id();
        std::transform(candidate.begin(), candidate.end(), candidate.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        if (!query.empty() && candidate.find(query) == std::string::npos) continue;
        state.visibleMembers.push_back(member);
        std::wstring row = state.platform->userOnline(member.first.id()) ? L"[在线] " : L"[离线] ";
        row += wide(member.first.nickname()) + L"（" + wide(member.first.id()) + L"）[" +
               wide(GroupRoleCatalogZjx::name(member.second)) + L"]";
        SendMessageW(state.members, LB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(row.c_str()));
    }
}

void refresh(DialogStateZjx& state) {
    const auto info = state.platform->groups.groupInfo(state.service, state.groupId);
    if (!info) {
        DestroyWindow(state.window);
        return;
    }
    state.allMembers = state.platform->groups.groupMembers(state.service, state.groupId);
    const std::wstring summary = wide(info->name()) + L"（" + ServiceDirectoryZjx::displayName(info->service()) +
                                 L" / " + wide(info->id()) + L"）";
    SetWindowTextW(state.summary, summary.c_str());
    SetWindowTextW(state.policy,
                   state.platform->groups.groupPolicyDescription(state.service, state.groupId).c_str());
    refreshMembers(state);
    SetWindowTextW(state.leaveButton,
                   state.platform->groups.isGroupOwner(state.service, state.groupId) ? L"解散群聊" : L"退出群聊");
    bool actorFound = false;
    const GroupRole actorRole = currentRole(state, actorFound);
    const bool owner = actorFound && actorRole == GroupRole::Owner;
    const auto& policy = groupPolicy(info->service());
    state.rulesVisible = actorFound && policy.canManage(actorRole) &&
                         policy.configurable() && !info->isSubgroup();
    for (HWND control : {state.joinModeLabel, state.inviteModeLabel,
                         state.joinMode, state.inviteMode, state.saveRules}) {
        if (control) ShowWindow(control, state.rulesVisible ? SW_SHOW : SW_HIDE);
    }
    ShowWindow(state.switchButton, owner && !info->isSubgroup() ? SW_SHOW : SW_HIDE);
    ShowWindow(state.discussionButton,
               policy.supportsSubgroups() && !info->isSubgroup() ? SW_SHOW : SW_HIDE);
    if (state.rulesVisible) {
        SendMessageW(state.joinMode, CB_SETCURSEL,
                     findValue(JoinModeValuesZjx, std::size(JoinModeValuesZjx), info->joinMode()), 0);
        SendMessageW(state.inviteMode, CB_SETCURSEL,
                     findValue(InviteModeValuesZjx, std::size(InviteModeValuesZjx), info->inviteMode()), 0);
        SetWindowTextW(state.question, wide(info->joinQuestion()).c_str());
        SetWindowTextW(state.answer, wide(info->joinAnswer()).c_str());
        EnableWindow(state.saveRules, TRUE);
    }
    updateQuestionControls(state);
}

void showResult(DialogStateZjx& state, const OperationResultZjx& result) {
    MessageBoxW(state.window, wide(result.second).c_str(), result.first ? L"操作成功" : L"操作失败",
                MB_OK | (result.first ? MB_ICONINFORMATION : MB_ICONWARNING));
    if (result.first) {
        state.changed = true;
        refresh(state);
    }
}

std::string selectedUserId(const DialogStateZjx& state) {
    const auto selected = SendMessageW(state.members, LB_GETCURSEL, 0, 0);
    if (selected == LB_ERR) return {};
    const auto index = static_cast<std::size_t>(selected);
    return index < state.visibleMembers.size() ? state.visibleMembers[index].first.id() : std::string{};
}

void drawMember(DialogStateZjx& state, const DRAWITEMSTRUCT& item) {
    if (item.itemID == static_cast<UINT>(-1) || item.itemID >= state.visibleMembers.size()) return;
    const auto& user = state.visibleMembers[item.itemID].first;
    const bool selected = (item.itemState & ODS_SELECTED) != 0;
    HBRUSH background = CreateSolidBrush(GetSysColor(selected ? COLOR_HIGHLIGHT : COLOR_WINDOW));
    FillRect(item.hDC, &item.rcItem, background);
    DeleteObject(background);
    const int avatarSize = scaled(state, 36);
    const int padding = scaled(state, 6);
    HBITMAP bitmap = AvatarUtilsZjx::circularBitmap(user.avatarPath(), wide(user.nickname()), avatarSize);
    if (bitmap) {
        HDC memory = CreateCompatibleDC(item.hDC);
        const auto previous = SelectObject(memory, bitmap);
        BitBlt(item.hDC, item.rcItem.left + padding,
               item.rcItem.top + (item.rcItem.bottom - item.rcItem.top - avatarSize) / 2,
               avatarSize, avatarSize, memory, 0, 0, SRCCOPY);
        SelectObject(memory, previous);
        DeleteDC(memory);
        DeleteObject(bitmap);
    }
    const auto label = app_internal::listItemText(item.hwndItem, item.itemID);
    RECT textRect = item.rcItem;
    textRect.left += avatarSize + padding * 2;
    SetBkMode(item.hDC, TRANSPARENT);
    SetTextColor(item.hDC, GetSysColor(selected ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
    const auto previousFont = SelectObject(item.hDC, state.font);
    DrawTextW(item.hDC, label.c_str(), -1, &textRect,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(item.hDC, previousFont);
    if (item.itemState & ODS_FOCUS) DrawFocusRect(item.hDC, &item.rcItem);
}

void showMemberMenu(DialogStateZjx& state, POINT point) {
    const std::string userId = selectedUserId(state);
    const auto profile = state.platform->userProfile(userId);
    if (!profile) return;
    GroupRole targetRole = GroupRole::Member;
    for (const auto& member : state.visibleMembers) {
        if (member.first.id() == userId) {
            targetRole = member.second;
            break;
        }
    }
    bool actorFound = false;
    const GroupRole actorRole = currentRole(state, actorFound);
    const auto info = state.platform->groups.groupInfo(state.service, state.groupId);
    if (!info) return;
    const auto& policy = groupPolicy(info->service());
    HMENU menu = CreatePopupMenu();
    bool hasManagementAction = false;
    if (actorFound && policy.canKick(actorRole, targetRole)) {
        AppendMenuW(menu, MF_STRING, IdKick, L"踢出成员");
        hasManagementAction = true;
    }
    if (actorRole == GroupRole::Owner && policy.supportsAdmins() &&
        targetRole != GroupRole::Owner) {
        AppendMenuW(menu, MF_STRING,
                    targetRole == GroupRole::Admin ? IdDemote : IdPromote,
                    targetRole == GroupRole::Admin ? L"取消管理员身份" : L"设为管理员");
        hasManagementAction = true;
    }
    if (hasManagementAction) AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IdViewAvatar, L"查看头像");
    AppendMenuW(menu, MF_STRING, IdCopyAvatar, L"复制头像");
    const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY,
                                       point.x, point.y, 0, state.window, nullptr);
    DestroyMenu(menu);
    if (command == IdKick) {
        showResult(state, state.platform->groups.kickMember(state.service, state.groupId, userId));
    } else if (command == IdPromote) {
        showResult(state, state.platform->groups.setAdministrator(state.service, state.groupId, userId, true));
    } else if (command == IdDemote) {
        showResult(state, state.platform->groups.setAdministrator(state.service, state.groupId, userId, false));
    } else if (command == IdViewAvatar) {
        std::string ignored;
        AvatarDialogZjx::show(state.instance, state.window, profile->avatarPath(), false, ignored);
    } else if (command == IdCopyAvatar) {
        HBITMAP bitmap = AvatarUtilsZjx::circularBitmap(
            profile->avatarPath(), wide(profile->nickname()), scaled(state, 220));
        AvatarUtilsZjx::copyBitmap(state.window, bitmap);
        if (bitmap) DeleteObject(bitmap);
    }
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
        case WM_CREATE:
            state->font = CreateFontW(-MulDiv(12, static_cast<int>(state->dpi), 72), 0, 0, 0,
                                      FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                      DEFAULT_PITCH, L"Microsoft YaHei UI");
            state->summary = addControl(*state, 0, L"STATIC", L"", SS_LEFT,
                                        24, 18, 650, 28);
            state->policy = addControl(*state, 0, L"STATIC", L"", SS_LEFT,
                                       24, 50, 650, 42);
            state->search = addControl(*state, WS_EX_CLIENTEDGE, L"EDIT", L"",
                                       ES_AUTOHSCROLL, 24, 100, 650, 34, IdSearch);
            SendMessageW(state->search, EM_SETCUEBANNER, TRUE,
                         reinterpret_cast<LPARAM>(L"搜索群成员昵称或账号"));
            state->members = addControl(*state, WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWFIXED |
                    LBS_HASSTRINGS,
                24, 144, 650, 245, IdMembers);
            SendMessageW(state->members, LB_SETITEMHEIGHT, 0, scaled(*state, 48));
            state->joinModeLabel = addControl(*state, 0, L"STATIC", L"加群方式",
                                              SS_LEFT, 24, 408, 90, 28);
            state->joinMode = addControl(*state, 0, L"COMBOBOX", L"",
                CBS_DROPDOWNLIST | WS_VSCROLL, 120, 402, 220, 220, IdJoinMode);
            for (const auto* label : JoinModeLabelsZjx) {
                SendMessageW(state->joinMode, CB_ADDSTRING, 0,
                             reinterpret_cast<LPARAM>(label));
            }
            state->inviteModeLabel = addControl(*state, 0, L"STATIC", L"拉人方式",
                                                SS_LEFT, 358, 408, 90, 28);
            state->inviteMode = addControl(*state, 0, L"COMBOBOX", L"",
                CBS_DROPDOWNLIST | WS_VSCROLL, 454, 402, 220, 250, IdInviteMode);
            for (const auto* label : InviteModeLabelsZjx) {
                SendMessageW(state->inviteMode, CB_ADDSTRING, 0,
                             reinterpret_cast<LPARAM>(label));
            }
            state->question = addControl(*state, WS_EX_CLIENTEDGE, L"EDIT", L"",
                                         ES_AUTOHSCROLL, 24, 447, 315, 34, IdQuestion);
            state->answer = addControl(*state, WS_EX_CLIENTEDGE, L"EDIT", L"",
                                       ES_AUTOHSCROLL, 359, 447, 210, 34, IdAnswer);
            setQuestionHints(*state);
            state->saveRules = addControl(*state, 0, L"BUTTON", L"保存规则", 0,
                                          579, 447, 95, 34, IdSaveRules);
            addControl(*state, 0, L"BUTTON", L"邀请好友", 0, 24, 503, 112, 38, IdInvite);
            state->switchButton = addControl(*state, 0, L"BUTTON", L"切换群模式", 0,
                                             148, 503, 122, 38, IdSwitch);
            state->discussionButton = addControl(*state, 0, L"BUTTON", L"创建讨论组", 0,
                                                 282, 503, 122, 38, IdDiscussion);
            state->leaveButton = addControl(*state, 0, L"BUTTON", L"退出群聊", 0,
                                             416, 503, 112, 38, IdLeave);
            addControl(*state, 0, L"BUTTON", L"关闭", 0, 562, 503, 112, 38, IdClose);
            refresh(*state);
            return 0;
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            if (id == IdSearch && HIWORD(wParam) == EN_CHANGE) {
                refreshMembers(*state);
            } else if (id == IdJoinMode && HIWORD(wParam) == CBN_SELCHANGE) {
                updateQuestionControls(*state);
            } else if (id == IdInvite) {
                std::vector<std::string> userIds;
                if (FriendSelectionDialogZjx::show(state->instance, window, *state->platform,
                                                   state->service, state->groupId, userIds)) {
                    int successCount = 0;
                    std::string failure;
                    const auto info = state->platform->groups.groupInfo(state->service, state->groupId);
                    std::string messageText;
                    if (!info) return 0;
                    bool found = false;
                    const auto role = currentRole(*state, found);
                    if (!found) return 0;
                    const auto& policy = groupPolicy(info->service());
                    const bool needsMessage = std::any_of(userIds.begin(), userIds.end(),
                        [&](const auto& id) {
                            const auto profile = state->platform->userProfile(id);
                            const auto action = policy.invitation(role, info->inviteMode(),
                                profile && profile->requiresGroupInviteValidation());
                            return action == InviteAction::ApproveByManager ||
                                   action == InviteAction::ConfirmByFriend;
                        });
                    if (needsMessage && !TextInputDialogZjx::show(
                            state->instance, window, L"群聊验证消息",
                            L"请输入发送给审批人或被邀请人的验证消息", messageText)) return 0;
                    for (const auto& userId : userIds) {
                        const auto result = state->platform->groups.inviteFriendToGroup(
                            state->service, state->groupId, userId, messageText);
                        if (result.first) ++successCount;
                        else if (failure.empty()) failure = result.second;
                    }
                    showResult(*state, {successCount > 0,
                        successCount > 0 ? "已邀请 " + std::to_string(successCount) + " 名好友"
                                         : failure});
                }
            } else if (id == IdSaveRules) {
                const int join = static_cast<int>(
                    SendMessageW(state->joinMode, CB_GETCURSEL, 0, 0));
                const int invite = static_cast<int>(
                    SendMessageW(state->inviteMode, CB_GETCURSEL, 0, 0));
                if (join >= 0 && invite >= 0) {
                    showResult(*state, state->platform->groups.updateGroupAccessRules(
                        state->service, state->groupId, JoinModeValuesZjx[join],
                        InviteModeValuesZjx[invite], text(state->question), text(state->answer)));
                }
            } else if (id == IdSwitch) {
                std::vector<ServiceType> targets;
                for (const auto service : state->platform->activeServices()) {
                    if (service != state->service) targets.push_back(service);
                }
                ServiceType target = ServiceType::QQ;
                if (!ServiceSelectionDialogZjx::show(state->instance, window,
                        L"选择群模式", targets, target)) return 0;
                const auto result = state->platform->groups.switchGroupPolicy(
                    state->service, state->groupId, target);
                MessageBoxW(state->window, wide(result.message()).c_str(),
                            result.success() ? L"操作成功" : L"操作失败",
                            MB_OK | (result.success() ? MB_ICONINFORMATION : MB_ICONWARNING));
                if (result.success()) {
                    state->service = result.service();
                    state->groupId = result.groupId();
                    state->changed = true;
                    refresh(*state);
                }
            } else if (id == IdDiscussion) {
                std::string name;
                if (TextInputDialogZjx::show(state->instance, window, L"创建临时讨论组",
                                          L"请输入讨论组名称", name)) {
                    showResult(*state, state->platform->groups.createSubgroup(
                        state->service, state->groupId, name));
                }
            } else if (id == IdLeave) {
                const bool owner = state->platform->groups.isGroupOwner(state->service, state->groupId);
                const wchar_t* prompt = owner ? L"解散后所有成员都将退出，确定继续吗？"
                                              : L"确定退出这个群聊吗？";
                if (MessageBoxW(window, prompt, owner ? L"解散群聊" : L"退出群聊",
                                MB_YESNO | MB_ICONWARNING) == IDYES) {
                    const auto result = owner
                        ? state->platform->groups.dissolveGroup(state->service, state->groupId)
                        : state->platform->groups.leaveGroup(state->service, state->groupId);
                    MessageBoxW(window, wide(result.second).c_str(),
                                result.first ? L"操作成功" : L"操作失败",
                                MB_OK | (result.first ? MB_ICONINFORMATION : MB_ICONWARNING));
                    if (result.first) {
                        state->changed = true;
                        DestroyWindow(window);
                    }
                }
            } else if (id == IdClose) {
                DestroyWindow(window);
            }
            return 0;
        }
        case WM_CONTEXTMENU:
            if (reinterpret_cast<HWND>(wParam) == state->members) {
                POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                if (point.x != -1 && point.y != -1) {
                    POINT client = point;
                    ScreenToClient(state->members, &client);
                    const auto hit = SendMessageW(state->members, LB_ITEMFROMPOINT, 0,
                                                   MAKELPARAM(client.x, client.y));
                    if (HIWORD(hit) == 0) {
                        SendMessageW(state->members, LB_SETCURSEL, LOWORD(hit), 0);
                    }
                } else {
                    const auto selected = SendMessageW(state->members, LB_GETCURSEL, 0, 0);
                    RECT rect{};
                    if (selected != LB_ERR && SendMessageW(
                            state->members, LB_GETITEMRECT, selected,
                            reinterpret_cast<LPARAM>(&rect)) != LB_ERR) {
                        point = {rect.left, rect.bottom};
                        ClientToScreen(state->members, &point);
                    }
                }
                showMemberMenu(*state, point);
                return 0;
            }
            break;
        case WM_DRAWITEM: {
            const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (item && item->hwndItem == state->members) {
                drawMember(*state, *item);
                return TRUE;
            }
            break;
        }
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

GroupManagementDialogZjx::GroupManagementDialogZjx(HINSTANCE instance, HWND parent,
                                             SocialPlatformZjx& platform)
    : instance_(instance), parent_(parent), platform_(platform) {}

bool GroupManagementDialogZjx::show(ServiceType service, const std::string& groupId) {
    const wchar_t* className = L"SocialPlatformGroupManagementDialog";
    DialogStateZjx state;
    state.instance = instance_;
    state.parent = parent_;
    state.platform = &platform_;
    state.service = service;
    state.groupId = groupId;
    state.dpi = app_internal::windowDpi(parent_);
    const int width = MulDiv(720, static_cast<int>(state.dpi), 96);
    const int height = MulDiv(620, static_cast<int>(state.dpi), 96);
    if (!app_internal::showModal(instance_, parent_, className, dialogProc,
                                 L"群管理", width, height, &state)) return false;
    return state.changed;
}
