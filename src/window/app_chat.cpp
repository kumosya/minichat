#include "core.h"
#include "chat.h"
#include "friend.h"
#include "group.h"
#include "user.h"
#include "window.h"

#include <commctrl.h>
#include <richedit.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <ctime>
#include <sstream>
#include <unordered_map>

using namespace app_internal;

/* 聊天页搜索框内容变化时调用，同时查找用户和已加入的群。
 * 用户与群整理为 SearchEntryZjx，user 标记决定选择结果后打开资料卡还是直接聊天。
 * updatingSearch_ 表示程序正在重建候选项，期间再次触发的编辑通知直接返回。
 * 更新完成后恢复输入文字、光标和焦点，用户可以接着输入。
 */
void AppWindowZjx::refreshChatSearch() {
    if (updatingSearch_) return;
    const std::string query = text(chatSearch_);
    visibleSearchResults_.clear();
    for (const auto& result : platform_.searchUsers(query)) {
        SearchEntryZjx entry;
        entry.user = true;
        entry.userResult = result;
        visibleSearchResults_.push_back(std::move(entry));
    }
    for (const auto& result : platform_.chat.searchChatTargets(query)) {
        if (!result.session().isGroup()) continue;
        SearchEntryZjx entry;
        entry.chatResult = result;
        visibleSearchResults_.push_back(std::move(entry));
    }
    updatingSearch_ = true;
    SendMessageW(chatSearch_, CB_RESETCONTENT, 0, 0);
    for (const auto& entry : visibleSearchResults_) {
        const auto& result = entry.chatResult;
        std::wstring row = entry.user
            ? wide(entry.userResult.user().nickname()) + L" [" + wide(entry.userResult.serviceAccountId()) +
                  L"]（" + ServiceDirectoryZjx::displayName(entry.userResult.service()) + L" 用户）"
            : wide(result.displayName()) + L"（" + ServiceDirectoryZjx::displayName(result.session().service()) + L" 群聊）";
        SendMessageW(chatSearch_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
    }
    const std::wstring queryText = wide(query);
    SetWindowTextW(chatSearch_, queryText.c_str());
    COMBOBOXINFO info{};
    info.cbSize = sizeof(info);
    if (GetComboBoxInfo(chatSearch_, &info) && info.hwndItem) {
        SetFocus(info.hwndItem);
        SendMessageW(info.hwndItem, EM_SETSEL, queryText.size(), queryText.size());
    }
    SendMessageW(chatSearch_, CB_SHOWDROPDOWN, visibleSearchResults_.empty() ? FALSE : TRUE, 0);
    updatingSearch_ = false;
}

// 选择用户时打开资料卡，选择群聊时直接进入对应会话。
void AppWindowZjx::activateSearchResult() {
    const auto selected = SendMessageW(chatSearch_, CB_GETCURSEL, 0, 0);
    if (selected == CB_ERR || static_cast<std::size_t>(selected) >= visibleSearchResults_.size()) return;
    const auto& entry = visibleSearchResults_[static_cast<std::size_t>(selected)];
    if (entry.user) {
        UserCardDialogZjx dialog(instance_, window_, platform_);
        if (dialog.show(entry.userResult)) refreshDashboard();
    } else {
        const auto& result = entry.chatResult;
        activateChat(result.session().service(), result.session().isGroup(), result.session().targetId());
    }
    SetWindowTextW(chatSearch_, L"");
}

/* 重建左侧会话列表，名称、排序与未读数由平台统一计算。
 * preserveSelection 为 true 时，先保存当前会话，再按服务、会话种类和目标恢复选中项。
 * 列表项通过 LB_SETITEMDATA 保存数据索引，显示文字变化后仍能准确找到记录。
 * 讨论组在列表里使用父群入口，消息区继续显示原来打开的讨论组。
 */
void AppWindowZjx::refreshChatSessions(bool preserveSelection) {
    std::optional<ChatSessionViewZjx> previous = preserveSelection ? currentChat_ : std::nullopt;
    visibleChatSessions_ = platform_.chat.chatSessions();
    SendMessageW(chatList_, LB_RESETCONTENT, 0, 0);
    int restoreIndex = -1;
    for (std::size_t index = 0; index < visibleChatSessions_.size(); ++index) {
        const auto& view = visibleChatSessions_[index];
        std::wstring row;
        if (view.unreadCount()) row += L"(" + std::to_wstring(view.unreadCount()) + L") ";
        row += wide(view.displayName()) + L"  [" + ServiceDirectoryZjx::displayName(view.session().service()) + L"]";
        const auto item = SendMessageW(chatList_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
        SendMessageW(chatList_, LB_SETITEMDATA, item, static_cast<LPARAM>(index));
        if (previous && sameChat(view, previous->session().service(), previous->session().isGroup(),
                                 previous->session().targetId())) {
            restoreIndex = static_cast<int>(index);
            currentChat_ = view;
        }
    }
    // 讨论组在会话列表中归属于父群，刷新后仍保留正在查看的讨论组。
    if (restoreIndex < 0 && previous && previous->session().isGroup()) {
        const auto info = platform_.groups.groupInfo(previous->session().service(),
                                              previous->session().targetId());
        if (info && !info->parentGroupId().empty()) {
            for (std::size_t index = 0; index < visibleChatSessions_.size(); ++index) {
                if (sameChat(visibleChatSessions_[index], previous->session().service(), true,
                             info->parentGroupId())) {
                    restoreIndex = static_cast<int>(index);
                    currentChat_ = previous;
                    break;
                }
            }
        }
    }
    if (restoreIndex >= 0) SendMessageW(chatList_, LB_SETCURSEL, restoreIndex, 0);
    else if (previous) {
        currentChat_.reset();
        refreshCurrentChat();
    }
}

// 将列表中选中的项目转换为对应的会话记录。
std::optional<ChatSessionViewZjx> AppWindowZjx::selectedChatSession() const {
    const auto selected = SendMessageW(chatList_, LB_GETCURSEL, 0, 0);
    if (selected == LB_ERR) return std::nullopt;
    const auto index = static_cast<std::size_t>(SendMessageW(chatList_, LB_GETITEMDATA, selected, 0));
    return index < visibleChatSessions_.size() ? std::optional<ChatSessionViewZjx>(visibleChatSessions_[index])
                                               : std::nullopt;
}

// 切换到选中的会话，标记已读，再更新消息区和会话列表。
void AppWindowZjx::selectChatSession() {
    const auto selected = selectedChatSession();
    if (!selected) return;
    currentChat_ = selected;
    platform_.chat.markChatRead(selected->session().service(), selected->session().isGroup(),
                           selected->session().targetId());
    refreshCurrentChat();
    refreshChatSessions(true);
}

/* 更新正在查看的会话。currentChat_ 保存目标服务、好友或群的 ID 等信息。
 * 空会话时清空消息区并关闭输入；有效会话根据私聊或群聊调整标题、宽度和成员栏。
 * 群聊还会核对当前成员资格，退出或被移出群之后返回空会话状态。
 * 最后读取消息，交给统一渲染器显示，并保存消息文字范围供右键菜单定位。
 */
void AppWindowZjx::refreshCurrentChat() {
    const bool pageVisible = page_ == Page::Dashboard &&
                             dashboardSection_ == DashboardSection::Chat;
    if (!currentChat_) {
        setText(chatTitle_, L"选择一个会话开始聊天");
        setText(chatLog_, L"");
        ShowWindow(chatManageButton_, SW_HIDE);
        ShowWindow(chatMemberTitle_, SW_HIDE);
        ShowWindow(chatMemberList_, SW_HIDE);
        visibleChatMembers_.clear();
        visibleChatMessages_.clear();
        visibleMessageRanges_.clear();
        MoveWindow(chatLog_, scaled(335), scaled(205), scaled(715), scaled(330), TRUE);
        EnableWindow(chatMessage_, FALSE);
        EnableWindow(chatSendButton_, FALSE);
        EnableWindow(chatEmojiButton_, FALSE);
        return;
    }
    const auto& session = currentChat_->session();
    if (session.isGroup() && !platform_.groups.isMember(session.service(), session.targetId())) {
        currentChat_.reset();
        refreshCurrentChat();
        return;
    }
    std::wstring title = wide(currentChat_->displayName()) + L"  [" + ServiceDirectoryZjx::displayName(session.service()) + L"]";
    if (!session.isGroup()) {
        title += platform_.contacts.isBlacklisted(session.targetId())
                     ? L"  黑名单，消息不会送达"
                     : (platform_.userOnline(session.targetId()) ? L"  在线" : L"  离线，可留言");
    }
    setText(chatTitle_, title);
    ShowWindow(chatManageButton_, pageVisible && session.isGroup() ? SW_SHOW : SW_HIDE);
    ShowWindow(chatMemberTitle_, pageVisible && session.isGroup() ? SW_SHOW : SW_HIDE);
    ShowWindow(chatMemberList_, pageVisible && session.isGroup() ? SW_SHOW : SW_HIDE);
    MoveWindow(chatLog_, scaled(335), scaled(205), scaled(session.isGroup() ? 500 : 715),
               scaled(330), TRUE);
    EnableWindow(chatMessage_, TRUE);
    EnableWindow(chatSendButton_, TRUE);
    EnableWindow(chatEmojiButton_, TRUE);
    const auto* user = platform_.currentUser();
    if (!user) return;
    visibleChatMessages_ = platform_.chat.messages(session.service(), session.isGroup(), session.targetId());
    // 范围数组与消息数组一一对应，鼠标点击某段文字时可以反查是哪一条消息。
    visibleMessageRanges_ = RichMessageRendererZjx::render(chatLog_, visibleChatMessages_, user->id());
    refreshChatMembers();
}

// 加载当前群的成员，在成员列表中显示昵称、角色和在线状态。
void AppWindowZjx::refreshChatMembers() {
    visibleChatMembers_.clear();
    SendMessageW(chatMemberList_, LB_RESETCONTENT, 0, 0);
    if (!currentChat_ || !currentChat_->session().isGroup()) return;
    const auto& session = currentChat_->session();
    visibleChatMembers_ = platform_.groups.groupMembers(session.service(), session.targetId());
    SetWindowTextW(chatMemberTitle_,
                   (L"群成员（" + std::to_wstring(visibleChatMembers_.size()) + L"）").c_str());
    for (const auto& member : visibleChatMembers_) {
        std::wstring row = platform_.userOnline(member.first.id()) ? L"[在线] " : L"[离线] ";
        row += wide(member.first.nickname()) + L" [" + wide(GroupRoleCatalogZjx::name(member.second)) + L"]";
        SendMessageW(chatMemberList_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
    }
}

// 绘制一行群成员，包括选中背景、圆形头像和成员文字。
void AppWindowZjx::drawChatMemberItem(const DRAWITEMSTRUCT& item) {
    if (item.itemID == static_cast<UINT>(-1) ||
        item.itemID >= visibleChatMembers_.size()) return;
    const auto& member = visibleChatMembers_[item.itemID].first;
    const bool selected = (item.itemState & ODS_SELECTED) != 0;
    const COLORREF background = GetSysColor(selected ? COLOR_HIGHLIGHT : COLOR_WINDOW);
    const COLORREF foreground = GetSysColor(selected ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT);
    HBRUSH brush = CreateSolidBrush(background);
    FillRect(item.hDC, &item.rcItem, brush);
    DeleteObject(brush);

    const int padding = scaled(6);
    const int avatarSize = scaled(36);
    HBITMAP avatar = AvatarUtilsZjx::circularBitmap(
        member.avatarPath(), wide(member.nickname()), avatarSize);
    if (avatar) {
        HDC memory = CreateCompatibleDC(item.hDC);
        const auto previous = SelectObject(memory, avatar);
        BitBlt(item.hDC, item.rcItem.left + padding,
               item.rcItem.top + (item.rcItem.bottom - item.rcItem.top - avatarSize) / 2,
               avatarSize, avatarSize, memory, 0, 0, SRCCOPY);
        SelectObject(memory, previous);
        DeleteDC(memory);
        DeleteObject(avatar);
    }

    const auto label = app_internal::listItemText(item.hwndItem, item.itemID);
    RECT textRect = item.rcItem;
    textRect.left += padding * 2 + avatarSize;
    SetBkMode(item.hDC, TRANSPARENT);
    SetTextColor(item.hDC, foreground);
    const auto previousFont = SelectObject(item.hDC, uiFont_);
    DrawTextW(item.hDC, label.c_str(), -1, &textRect,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(item.hDC, previousFont);
    if (item.itemState & ODS_FOCUS) DrawFocusRect(item.hDC, &item.rcItem);
}

/* 从资料卡或通讯录进入指定会话。
 * service 表示服务，group 区分私聊和群聊，targetId 对应好友主 ID 或群号。
 * 先让平台激活会话，再切到聊天页、定位列表项目并标记已读。
 * 讨论组沿用父群列表入口，同时保留讨论组自己的目标 ID，最后把焦点交给输入框。
 */
void AppWindowZjx::activateChat(ServiceType service, bool group, const std::string& targetId) {
    platform_.chat.activateChat(service, group, targetId);
    const int chatIndex = dashboardIndex(DashboardSection::Chat);
    SendMessageW(dashboardTabs_, TCM_SETCURSEL, chatIndex, 0);
    showDashboardTab(chatIndex);
    refreshChatSessions(false);
    bool selected = false;
    for (std::size_t index = 0; index < visibleChatSessions_.size(); ++index) {
        if (sameChat(visibleChatSessions_[index], service, group, targetId)) {
            currentChat_ = visibleChatSessions_[index];
            SendMessageW(chatList_, LB_SETCURSEL, index, 0);
            platform_.chat.markChatRead(service, group, targetId);
            selected = true;
            break;
        }
    }
    if (!selected && group) {
        const auto info = platform_.groups.groupInfo(service, targetId);
        if (info && !info->parentGroupId().empty()) {
            ChatSessionViewZjx child;
            child.setSession({service, true, targetId});
            child.setDisplayName(info->name());
            child.setParentGroupId(info->parentGroupId());
            currentChat_ = child;
            platform_.chat.markChatRead(service, true, targetId);
            for (std::size_t index = 0; index < visibleChatSessions_.size(); ++index) {
                if (sameChat(visibleChatSessions_[index], service, true, info->parentGroupId())) {
                    SendMessageW(chatList_, LB_SETCURSEL, index, 0);
                    break;
                }
            }
        }
    }
    refreshCurrentChat();
    refreshChatSessions(true);
    SetFocus(chatMessage_);
}

/* 聊天框的统一文字发送入口，按钮发送和 Ctrl+Enter 都调用这里。
 * content 是输入框正文，表情字符也作为正文处理；会话信息决定调用群聊还是私聊接口。
 * 平台负责身份、内容和权限校验，并将消息写入文件、更新会话、通知接收方。
 * 返回成功时清空输入并重读记录；校验失败时显示原因并保留原文字供用户修改。
 */
void AppWindowZjx::sendChatMessage(const std::string& content) {
    if (!currentChat_) {
        MessageBoxW(window_, L"请先选择一个会话。", L"发送消息", MB_OK | MB_ICONWARNING);
        return;
    }
    const auto session = currentChat_->session();
    const auto result = session.isGroup()
        ? platform_.chat.sendGroupMessage(session.service(), session.targetId(), content)
        : platform_.chat.sendPrivateMessage(session.service(), session.targetId(), content);
    if (!result.first) {
        showResult(result, false);
        return;
    }
    setText(chatMessage_, L"");
    refreshChatSessions(true);
    refreshCurrentChat();
}

/* 将右键位置转换为消息记录，再处理消息菜单。
 * 鼠标右键使用坐标定位字符，键盘打开菜单则使用当前选区的起点。
 * 遍历 visibleMessageRanges_ 找到包含该字符的范围，数组下标就是消息下标。
 * 普通消息提供复制、引用和本地删除，群聊额外提供 @发送者；系统消息单独返回。
 */
void AppWindowZjx::showMessageContextMenu(POINT screenPoint) {
    if (!currentChat_ || visibleChatMessages_.empty()) return;
    LONG character = -1;
    if (screenPoint.x == -1 && screenPoint.y == -1) {
        CHARRANGE selection{};
        SendMessageW(chatLog_, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&selection));
        character = selection.cpMin;
        POINT caret{};
        GetCaretPos(&caret);
        ClientToScreen(chatLog_, &caret);
        screenPoint = caret;
    } else {
        POINT client = screenPoint;
        ScreenToClient(chatLog_, &client);
        POINTL richPoint{client.x, client.y};
        character = static_cast<LONG>(SendMessageW(
            chatLog_, EM_CHARFROMPOS, 0, reinterpret_cast<LPARAM>(&richPoint)));
    }
    std::size_t messageIndex = visibleMessageRanges_.size();
    for (std::size_t index = 0; index < visibleMessageRanges_.size(); ++index) {
        if (character >= visibleMessageRanges_[index].start &&
            character < visibleMessageRanges_[index].end) {
            messageIndex = index;
            break;
        }
    }
    if (messageIndex >= visibleChatMessages_.size()) return;
    const auto& selectedMessage = visibleChatMessages_[messageIndex];
    if (selectedMessage.senderUserId() == "system" || selectedMessage.kind() == "system") return;
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IdContextDeleteMessage, L"删除记录");
    AppendMenuW(menu, MF_STRING, IdContextCopyMessage, L"复制");
    AppendMenuW(menu, MF_STRING, IdContextQuoteMessage, L"引用");
    if (currentChat_->session().isGroup()) {
        const std::wstring sender = wide(selectedMessage.senderDisplay().empty()
            ? selectedMessage.senderUserId() : selectedMessage.senderDisplay());
        const std::wstring mention = L"@" + sender;
        AppendMenuW(menu, MF_STRING, IdContextMention, mention.c_str());
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IdContextCopyAvatar, L"复制头像");
    AppendMenuW(menu, MF_STRING, IdContextViewAvatar, L"查看头像");
    const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY,
                                       screenPoint.x, screenPoint.y, 0, window_, nullptr);
    DestroyMenu(menu);
    const auto& message = visibleChatMessages_[messageIndex];
    if (command == IdContextDeleteMessage) {
        const auto& session = currentChat_->session();
        const auto result = platform_.chat.deleteMessage(session.service(), session.isGroup(),
                                                     session.targetId(), message.id());
        if (!result.first) showResult(result, false);
        refreshCurrentChat();
    } else if (command == IdContextCopyMessage) {
        copyToClipboard(window_, wide(message.content()));
    } else if (command == IdContextQuoteMessage) {
        std::wstring sender = message.senderUserId() == "system"
            ? L"系统"
            : wide(message.senderDisplay().empty() ? message.senderUserId() : message.senderDisplay());
        if (message.senderDisplay().empty()) {
            const auto profile = platform_.userProfile(message.senderUserId());
            if (profile) {
                sender = wide(profile->nickname());
            }
        }
        const std::wstring quoted = L"「引用 " + sender + L"：" + wide(message.content()) + L"」\r\n";
        SendMessageW(chatMessage_, EM_REPLACESEL, TRUE,
                     reinterpret_cast<LPARAM>(quoted.c_str()));
        SetFocus(chatMessage_);
    } else if (command == IdContextMention) {
        const std::wstring sender = wide(message.senderDisplay().empty()
            ? message.senderUserId() : message.senderDisplay());
        const std::wstring mention = L"@" + sender + L" ";
        SendMessageW(chatMessage_, EM_REPLACESEL, TRUE,
                     reinterpret_cast<LPARAM>(mention.c_str()));
        SetFocus(chatMessage_);
    } else if (command == IdContextCopyAvatar || command == IdContextViewAvatar) {
        const auto profile = platform_.userProfile(message.senderUserId());
        if (!profile) return;
        if (command == IdContextViewAvatar) showAvatar(profile->id());
        else {
            HBITMAP bitmap = AvatarUtilsZjx::circularBitmap(profile->avatarPath(),
                                                            wide(profile->nickname()), scaled(220));
            AvatarUtilsZjx::copyBitmap(window_, bitmap);
            if (bitmap) DeleteObject(bitmap);
        }
    }
}

/* 为选中的群成员生成右键菜单。
 * 先找到本人在群中的角色，再调用群策略判断可执行的管理操作。
 * QQ 型群的群主可以任免管理员，移出成员还要比较操作者与目标的角色。
 * 头像和 @入口供成员日常使用；管理成功后刷新聊天成员、会话及通讯录。
 */
void AppWindowZjx::showChatMemberContextMenu(POINT screenPoint) {
    if (!currentChat_ || !currentChat_->session().isGroup()) return;
    const auto selected = SendMessageW(chatMemberList_, LB_GETCURSEL, 0, 0);
    if (selected == LB_ERR || static_cast<std::size_t>(selected) >= visibleChatMembers_.size()) return;
    const auto& selectedMember = visibleChatMembers_[static_cast<std::size_t>(selected)];
    const auto& user = selectedMember.first;
    GroupRole actorRole = GroupRole::Member;
    bool actorFound = false;
    const auto* current = platform_.currentUser();
    for (const auto& member : visibleChatMembers_) {
        if (current && member.first.id() == current->id()) {
            actorRole = member.second;
            actorFound = true;
            break;
        }
    }
    const auto info = platform_.groups.groupInfo(currentChat_->session().service(),
                                          currentChat_->session().targetId());
    if (!info) return;
    const auto& policy = groupPolicy(info->service());
    HMENU menu = CreatePopupMenu();
    const std::wstring mentionLabel = L"@" + wide(user.nickname());
    AppendMenuW(menu, MF_STRING, IdContextMention, mentionLabel.c_str());
    AppendMenuW(menu, MF_STRING, IdContextViewAvatar, L"查看头像");
    AppendMenuW(menu, MF_STRING, IdContextCopyAvatar, L"复制头像");
    const bool canKick = actorFound &&
                         policy.canKick(actorRole, selectedMember.second);
    const bool canChangeAdmin = actorRole == GroupRole::Owner &&
                                policy.supportsAdmins() &&
                                selectedMember.second != GroupRole::Owner;
    if (canKick || canChangeAdmin) AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    if (canKick) AppendMenuW(menu, MF_STRING, IdContextKickMember, L"踢出成员");
    if (canChangeAdmin) {
        AppendMenuW(menu, MF_STRING,
                    selectedMember.second == GroupRole::Admin
                        ? IdContextDemoteMember : IdContextPromoteMember,
                    selectedMember.second == GroupRole::Admin
                        ? L"取消管理员身份" : L"设为管理员");
    }
    const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY,
                                       screenPoint.x, screenPoint.y, 0, window_, nullptr);
    DestroyMenu(menu);
    if (command == IdContextMention) {
        const std::wstring mention = L"@" + wide(user.nickname()) + L" ";
        SendMessageW(chatMessage_, EM_REPLACESEL, TRUE,
                     reinterpret_cast<LPARAM>(mention.c_str()));
        SetFocus(chatMessage_);
    } else if (command == IdContextViewAvatar) showAvatar(user.id());
    else if (command == IdContextCopyAvatar) {
        HBITMAP bitmap = AvatarUtilsZjx::circularBitmap(user.avatarPath(),
                                                        wide(user.nickname()), scaled(220));
        AvatarUtilsZjx::copyBitmap(window_, bitmap);
        if (bitmap) DeleteObject(bitmap);
    } else if (command == IdContextKickMember || command == IdContextPromoteMember ||
               command == IdContextDemoteMember) {
        const auto session = currentChat_->session();
        const auto result = command == IdContextKickMember
            ? platform_.groups.kickMember(session.service(), session.targetId(), user.id())
            : platform_.groups.setAdministrator(session.service(), session.targetId(), user.id(),
                                         command == IdContextPromoteMember);
        showResult(result, false);
        if (result.first) {
            refreshCurrentChat();
            refreshChatSessions(true);
            refreshContacts();
        }
    }
}

// 读取用户在指定服务中的账号，打开资料卡并处理资料卡中的操作。
void AppWindowZjx::showFriendCard(const std::string& userId, ServiceType service) {
    const auto profile = platform_.userProfile(userId);
    if (!profile) return;
    const auto account = profile->serviceIds().find(service);
    if (account == profile->serviceIds().end()) return;
    UserCardDialogZjx dialog(instance_, window_, platform_);
    if (dialog.show({*profile, service, account->second})) refreshDashboard();
}

// 好友右键菜单负责资料、头像和黑名单；聊天列表还提供清除与移除会话。
void AppWindowZjx::showFriendContextMenu(ServiceType service, const std::string& userId,
                                      POINT screenPoint, bool fromChatList) {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IdContextProfile, L"用户资料");
    AppendMenuW(menu, MF_STRING, IdContextCopyName, L"复制昵称");
    AppendMenuW(menu, MF_STRING, IdContextViewAvatar, L"查看头像");
    AppendMenuW(menu, MF_STRING, IdContextCopyAvatar, L"复制头像");
    if (fromChatList) AppendMenuW(menu, MF_STRING, IdContextClear, L"清除聊天记录");
    AppendMenuW(menu, MF_STRING, IdContextBlacklist,
                platform_.contacts.isBlacklisted(userId) ? L"移出黑名单" : L"加入黑名单");
    if (fromChatList) AppendMenuW(menu, MF_STRING, IdContextHide, L"从消息列表移除");
    const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY,
                                       screenPoint.x, screenPoint.y, 0, window_, nullptr);
    DestroyMenu(menu);
    if (command == IdContextProfile) showFriendCard(userId, service);
    else if (command == IdContextCopyName) {
        const auto profile = platform_.userProfile(userId);
        if (profile) copyToClipboard(window_, wide(profile->nickname()));
    } else if (command == IdContextViewAvatar) showAvatar(userId);
    else if (command == IdContextCopyAvatar) {
        const auto profile = platform_.userProfile(userId);
        if (profile) {
            HBITMAP bitmap = AvatarUtilsZjx::circularBitmap(profile->avatarPath(),
                                                            wide(profile->nickname()), scaled(220));
            AvatarUtilsZjx::copyBitmap(window_, bitmap);
            if (bitmap) DeleteObject(bitmap);
        }
    }
    else if (command == IdContextClear) {
        showResult(platform_.chat.clearMessages(service, false, userId), false);
        refreshCurrentChat();
    } else if (command == IdContextBlacklist) {
        showResult(platform_.contacts.setBlacklist(userId, !platform_.contacts.isBlacklisted(userId)));
    } else if (command == IdContextHide) {
        platform_.chat.hideChat(service, false, userId);
        if (currentChat_ && sameChat(*currentChat_, service, false, userId)) currentChat_.reset();
        refreshChatSessions(false);
        refreshCurrentChat();
    }
}

// 打开群管理窗口，操作完成后同步更新群资料和聊天区。
void AppWindowZjx::showGroupManagement(ServiceType service, const std::string& groupId) {
    GroupManagementDialogZjx dialog(instance_, window_, platform_);
    if (dialog.show(service, groupId)) {
        refreshDashboard();
        refreshCurrentChat();
    }
}

// 根据群身份和操作入口，显示群资料、管理及会话相关菜单。
void AppWindowZjx::showGroupContextMenu(ServiceType service, const std::string& groupId,
                                     POINT screenPoint, bool fromChatList) {
    const auto info = platform_.groups.groupInfo(service, groupId);
    if (!info) return;
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IdContextCopyName, L"复制群聊名");
    AppendMenuW(menu, MF_STRING, IdContextCopyId, L"复制群聊号");
    AppendMenuW(menu, MF_STRING, IdContextGroupInfo, L"显示群聊信息");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IdContextGroupManage, L"群管理");
    if (!info->isSubgroup() && platform_.groups.isGroupOwner(service, groupId)) {
        AppendMenuW(menu, MF_STRING, IdContextSwitchPolicy, L"切换群模式");
    }
    const auto& policy = groupPolicy(info->service());
    if (!info->isSubgroup() && policy.supportsSubgroups()) {
        AppendMenuW(menu, MF_STRING, IdContextCreateDiscussion, L"创建讨论组");
    }
    if (fromChatList) {
        AppendMenuW(menu, MF_STRING, IdContextClear, L"清除聊天记录");
        AppendMenuW(menu, MF_STRING, IdContextHide, L"从消息列表移除");
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING,
                platform_.groups.isGroupOwner(service, groupId) ? IdContextDissolve : IdContextLeave,
                platform_.groups.isGroupOwner(service, groupId) ? L"解散群聊" : L"离开群聊");
    const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY,
                                       screenPoint.x, screenPoint.y, 0, window_, nullptr);
    DestroyMenu(menu);
    if (command == IdContextCopyName) copyToClipboard(window_, wide(info->name()));
    else if (command == IdContextCopyId) copyToClipboard(window_, wide(info->id()));
    else if (command == IdContextGroupInfo) {
        GroupCardDialogZjx dialog(instance_, window_, platform_);
        if (dialog.show(service, groupId)) activateChat(service, true, groupId);
    } else if (command == IdContextGroupManage) showGroupManagement(service, groupId);
    else if (command == IdContextSwitchPolicy) {
        std::vector<ServiceType> targets;
        for (const auto candidate : platform_.activeServices()) {
            if (candidate != service) targets.push_back(candidate);
        }
        ServiceType target = ServiceType::QQ;
        if (!ServiceSelectionDialogZjx::show(instance_, window_, L"选择群模式",
                                             targets, target)) return;
        const auto result = platform_.groups.switchGroupPolicy(service, groupId, target);
        showResult({result.success(), result.message()}, false);
        if (result.success() && currentChat_ &&
            sameChat(*currentChat_, service, true, groupId)) {
            currentChat_.reset();
        }
        if (result.success()) {
            refreshCurrentServices(result.service());
            configureDashboardTabs(result.service(), true);
            activateChat(result.service(), true, result.groupId());
        }
    } else if (command == IdContextCreateDiscussion) {
        std::string name;
        if (TextInputDialogZjx::show(instance_, window_, L"创建临时讨论组", L"请输入讨论组名称", name)) {
            showResult(platform_.groups.createSubgroup(service, groupId, name));
        }
    } else if (command == IdContextClear) {
        showResult(platform_.chat.clearMessages(service, true, groupId), false);
        refreshCurrentChat();
    } else if (command == IdContextHide) {
        platform_.chat.hideChat(service, true, groupId);
        if (currentChat_ && sameChat(*currentChat_, service, true, groupId)) currentChat_.reset();
        refreshChatSessions(false);
        refreshCurrentChat();
    } else if (command == IdContextLeave || command == IdContextDissolve) {
        const wchar_t* prompt = command == IdContextDissolve
                                    ? L"解散后所有成员都将退出，确定继续吗？"
                                    : L"确定离开这个群聊吗？";
        if (MessageBoxW(window_, prompt, command == IdContextDissolve ? L"解散群聊" : L"离开群聊",
                        MB_YESNO | MB_ICONWARNING) == IDYES) {
            showResult(command == IdContextDissolve ? platform_.groups.dissolveGroup(service, groupId)
                                                    : platform_.groups.leaveGroup(service, groupId));
        }
    }
}

void AppWindowZjx::showContactContextMenu(POINT screenPoint) {
    const auto entry = selectedContact();
    if (!entry) return;
    if (entry->group) showGroupContextMenu(entry->service, entry->targetId, screenPoint, false);
    else showFriendContextMenu(entry->service, entry->targetId, screenPoint, false);
}

// 判断选中的会话是好友还是群，转到相应的右键菜单。
void AppWindowZjx::showChatContextMenu(POINT screenPoint) {
    const auto session = selectedChatSession();
    if (!session) return;
    if (session->session().isGroup()) {
        showGroupContextMenu(session->session().service(), session->session().targetId(), screenPoint, true);
    } else {
        showFriendContextMenu(session->session().service(), session->session().targetId(), screenPoint, true);
    }
}
