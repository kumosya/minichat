#include "core.h"
#include "chat.h"
#include "friend.h"
#include "group.h"
#include "user.h"
#include "window.h"

#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cctype>
#include <ctime>
#include <sstream>
#include <unordered_map>

using namespace app_internal;

/* 通讯录搜索限定在当前选中的服务，匹配用户账号、昵称及群名、群号。
 * 用户和群统一放入候选数组，选择时由 entry.user 决定后续操作。
 * 重建下拉内容前设置 updatingSearch_，避免程序回填文字再次进入搜索。
 * 最后恢复输入和焦点，有候选项时展开列表，供用户继续筛选。
 */
void AppWindowZjx::refreshContactSearch() {
    if (updatingSearch_) return;
    const std::string query = text(contactSearch_);
    visibleContactSearchResults_.clear();
    if (!query.empty()) {
        const ServiceType service = selectedService(currentService_);
        for (const auto& result : platform_.searchUsers(query)) {
            if (result.service() != service) continue;
            SearchEntryZjx entry;
            entry.user = true;
            entry.userResult = result;
            visibleContactSearchResults_.push_back(std::move(entry));
        }
        std::string needle = query;
        std::transform(needle.begin(), needle.end(), needle.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        for (const auto& group : platform_.groups.list(service)) {
            if (!group.parentGroupId().empty()) continue;
            std::string candidate = group.name() + " " + group.id();
            std::transform(candidate.begin(), candidate.end(), candidate.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            if (candidate.find(needle) == std::string::npos) continue;
            SearchEntryZjx entry;
            entry.chatResult.setSession({service, true, group.id()});
            entry.chatResult.setDisplayName(group.name());
            visibleContactSearchResults_.push_back(std::move(entry));
        }
    }
    updatingSearch_ = true;
    SendMessageW(contactSearch_, CB_RESETCONTENT, 0, 0);
    for (const auto& entry : visibleContactSearchResults_) {
        const std::wstring row = entry.user
            ? wide(entry.userResult.user().nickname()) + L" [" +
                  wide(entry.userResult.serviceAccountId()) + L"]（用户）"
            : wide(entry.chatResult.displayName()) + L" [" +
                  wide(entry.chatResult.session().targetId()) + L"]（群聊）";
        SendMessageW(contactSearch_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(row.c_str()));
    }
    const auto queryText = wide(query);
    SetWindowTextW(contactSearch_, queryText.c_str());
    COMBOBOXINFO info{};
    info.cbSize = sizeof(info);
    if (GetComboBoxInfo(contactSearch_, &info) && info.hwndItem) {
        SetFocus(info.hwndItem);
        SendMessageW(info.hwndItem, EM_SETSEL, queryText.size(), queryText.size());
    }
    SendMessageW(contactSearch_, CB_SHOWDROPDOWN,
                 visibleContactSearchResults_.empty() ? FALSE : TRUE, 0);
    updatingSearch_ = false;
}

/* 处理用户在搜索下拉框中选定的一项结果。
 * 用户结果打开资料卡；群结果先查看本人是否已经加入，已加入时直接进入聊天。
 * QQ 型群按 joinMode 决定是否填写入群回答和验证附言，再提交平台接口。
 * 微信群则提示通过成员推荐加入，候选项选择结束后清理搜索文字。
 */
void AppWindowZjx::activateContactSearchResult() {
    const auto selected = SendMessageW(contactSearch_, CB_GETCURSEL, 0, 0);
    if (selected == CB_ERR ||
        static_cast<std::size_t>(selected) >= visibleContactSearchResults_.size()) return;
    const auto entry = visibleContactSearchResults_[static_cast<std::size_t>(selected)];
    if (entry.user) {
        UserCardDialogZjx dialog(instance_, window_, platform_);
        if (dialog.show(entry.userResult)) refreshDashboard();
    } else {
        const auto& session = entry.chatResult.session();
        if (platform_.groups.isMember(session.service(), session.targetId())) {
            activateChat(session.service(), true, session.targetId());
        } else if (!groupPolicy(session.service()).configurable()) {
            MessageBoxW(window_, L"微信群只能由群成员推荐加入。", L"加入群聊",
                        MB_OK | MB_ICONINFORMATION);
        } else if (MessageBoxW(window_, L"是否申请加入这个群聊？", L"加入群聊",
                               MB_YESNO | MB_ICONQUESTION) == IDYES) {
            std::string answer;
            std::string verificationMessage;
            const auto group = platform_.groups.groupInfo(session.service(), session.targetId());
            if (!group) return;
            const auto rules = groupPolicy(group->service()).joinRules(group->joinMode());
            if (rules.question && !TextInputDialogZjx::show(
                    instance_, window_, L"回答入群问题", wide(group->joinQuestion()), answer)) return;
            if (rules.approval && !TextInputDialogZjx::show(
                    instance_, window_, L"入群验证", L"请输入发给群主和管理员的验证消息",
                    verificationMessage)) return;
            showResult(platform_.groups.joinGroup(session.service(), session.targetId(), answer,
                                            verificationMessage));
        }
    }
    SetWindowTextW(contactSearch_, L"");
}

/* 按当前服务重新生成通讯录树，数据来源是好友列表和已加入群列表。
 * 先保存选中项目并回收旧头像列表，再建立“好友”和“群聊”两个根节点。
 * 每个业务节点保存 visibleContacts_ 的索引，根节点用 0 表示分组。
 * 父群先建立，讨论组再挂到对应父群下，最后根据原目标恢复选中状态。
 */
void AppWindowZjx::refreshContacts() {
    const auto previous = selectedContact();
    const ServiceType service = selectedService(currentService_);
    const auto friends = platform_.contacts.friends(service);
    const auto groups = platform_.groups.joinedGroups(service);
    visibleContacts_.clear();
    TreeView_DeleteAllItems(contactsTree_);
    if (contactImageList_) ImageList_Destroy(contactImageList_);
    const int avatarSize = scaled(30);
    contactImageList_ = ImageList_Create(avatarSize, avatarSize, ILC_COLOR32 | ILC_MASK, 8, 8);
    TreeView_SetImageList(contactsTree_, contactImageList_, TVSIL_NORMAL);

    auto addAvatar = [&](const std::string& path, const std::wstring& fallback) {
        HBITMAP bitmap = AvatarUtilsZjx::circularBitmap(path, fallback, avatarSize);
        const int index = bitmap ? ImageList_Add(contactImageList_, bitmap, nullptr) : -1;
        if (bitmap) DeleteObject(bitmap);
        return index;
    };

    auto insert = [&](HTREEITEM parent, const std::wstring& label, const ContactEntryZjx& entry,
                      int imageIndex) {
        visibleContacts_.push_back(entry);
        TVINSERTSTRUCTW data{};
        data.hParent = parent;
        data.hInsertAfter = TVI_LAST;
        data.item.mask = TVIF_TEXT | TVIF_PARAM;
        if (imageIndex >= 0) data.item.mask |= TVIF_IMAGE | TVIF_SELECTEDIMAGE;
        data.item.pszText = const_cast<wchar_t*>(label.c_str());
        data.item.lParam = static_cast<LPARAM>(visibleContacts_.size());
        data.item.iImage = imageIndex;
        data.item.iSelectedImage = imageIndex;
        return TreeView_InsertItem(contactsTree_, &data);
    };
    auto insertRoot = [&](const std::wstring& label) {
        TVINSERTSTRUCTW data{};
        data.hParent = TVI_ROOT;
        data.hInsertAfter = TVI_LAST;
        data.item.mask = TVIF_TEXT | TVIF_PARAM;
        data.item.pszText = const_cast<wchar_t*>(label.c_str());
        data.item.lParam = 0;
        return TreeView_InsertItem(contactsTree_, &data);
    };

    const HTREEITEM friendsRoot = insertRoot(L"好友（" + std::to_wstring(friends.size()) + L"）");
    HTREEITEM restored = nullptr;
    for (const auto& item : friends) {
        const auto profile = platform_.userProfile(item.friendUserId());
        std::wstring label = item.remark().empty() ? (profile ? wide(profile->nickname()) : wide(item.friendUserId()))
                                                 : wide(item.remark());
        if (platform_.contacts.isBlacklisted(item.friendUserId())) label += L" [黑名单]";
        else label += platform_.userOnline(item.friendUserId()) ? L" [在线]" : L" [离线]";
        const ContactEntryZjx entry{service, false, item.friendUserId()};
        const int avatar = profile ? addAvatar(profile->avatarPath(), wide(profile->nickname())) : -1;
        const HTREEITEM treeItem = insert(friendsRoot, label, entry, avatar);
        if (previous && previous->service == service && !previous->group &&
            previous->targetId == item.friendUserId()) restored = treeItem;
    }
    TreeView_Expand(contactsTree_, friendsRoot, TVE_EXPAND);

    const HTREEITEM groupsRoot = insertRoot(L"群聊（" + std::to_wstring(groups.size()) + L"）");
    // 先建立父群节点，再按父群号把讨论组挂到对应节点下。
    std::unordered_map<std::string, HTREEITEM> parents;
    for (const auto& group : groups) {
        if (!group.parentGroupId().empty()) continue;
        const ContactEntryZjx entry{service, true, group.id()};
        const HTREEITEM item = insert(groupsRoot, wide(group.name()), entry,
                                      addAvatar("default:6", wide(group.name())));
        parents[group.id()] = item;
        if (previous && previous->service == service && previous->group &&
            previous->targetId == group.id()) restored = item;
    }
    for (const auto& group : groups) {
        if (group.parentGroupId().empty()) continue;
        const auto parent = parents.find(group.parentGroupId());
        const ContactEntryZjx entry{service, true, group.id()};
        const HTREEITEM item = insert(parent == parents.end() ? groupsRoot : parent->second,
                                      wide(group.name()), entry,
                                      addAvatar("default:5", wide(group.name())));
        if (parent != parents.end()) TreeView_Expand(contactsTree_, parent->second, TVE_EXPAND);
        if (previous && previous->service == service && previous->group &&
            previous->targetId == group.id()) restored = item;
    }
    TreeView_Expand(contactsTree_, groupsRoot, TVE_EXPAND);
    if (restored) TreeView_SelectItem(contactsTree_, restored);
    else refreshContactDetails();
}

// 读取树节点中保存的索引，取得对应的好友或群记录。
std::optional<AppWindowZjx::ContactEntryZjx> AppWindowZjx::selectedContact() const {
    const HTREEITEM selected = TreeView_GetSelection(contactsTree_);
    if (!selected) return std::nullopt;
    TVITEMW item{};
    item.mask = TVIF_PARAM;
    item.hItem = selected;
    if (!TreeView_GetItem(contactsTree_, &item) || item.lParam <= 0) return std::nullopt;
    const auto index = static_cast<std::size_t>(item.lParam - 1);
    return index < visibleContacts_.size() ? std::optional<ContactEntryZjx>(visibleContacts_[index])
                                           : std::nullopt;
}

/* 将通讯录树中的选中项目展示在右侧资料区。
 * 好友显示服务账号、生日、所在地、备注与在线情况，按钮用于删除、资料卡和私聊。
 * 群显示来源、群号、策略、群主及成员数量，群主得到解散入口，其他成员得到退出入口。
 * 空选择时清空详情并隐藏操作按钮，界面始终围绕当前目标展示可执行操作。
 */
void AppWindowZjx::refreshContactDetails() {
    const auto selected = selectedContact();
    const bool pageVisible = page_ == Page::Dashboard &&
                             dashboardSection_ == DashboardSection::Contacts;
    for (HWND button : {contactPrimaryButton_, contactSecondaryButton_, contactTertiaryButton_}) {
        ShowWindow(button, pageVisible && selected ? SW_SHOW : SW_HIDE);
    }
    if (!selected) {
        setText(contactTitle_, L"从左侧选择好友或群聊");
        setText(contactLabels_, L"");
        setText(contactDetails_, L"");
        return;
    }
    if (!selected->group) {
        const auto profile = platform_.userProfile(selected->targetId);
        if (!profile) return;
        const auto account = profile->serviceIds().find(selected->service);
        setText(contactLabels_,
                L"昵称\r\n\r\n" + ServiceDirectoryZjx::displayName(selected->service) +
                L"号\r\n\r\n出生日期\r\n\r\n所在地\r\n\r\n状态\r\n\r\n备注\r\n\r\n黑名单");
        const std::string remark = platform_.contacts.friendRemark(selected->service, profile->id());
        std::wostringstream details;
        details << wide(profile->nickname()) << L"\r\n\r\n"
                << (account == profile->serviceIds().end() ? L"-" : wide(account->second))
                << L"\r\n\r\n"
                << DateTimeZjx::formatDate(profile->birthTimestamp()) << L"\r\n\r\n"
                << wide(profile->location()) << L"\r\n\r\n"
                << (platform_.userOnline(profile->id()) ? L"在线" : L"离线") << L"\r\n\r\n"
                << (remark.empty() ? L"-" : wide(remark)) << L"\r\n\r\n"
                << (platform_.contacts.isBlacklisted(profile->id()) ? L"是" : L"否");
        setText(contactTitle_, wide(profile->nickname()));
        setText(contactDetails_, details.str());
        SetWindowTextW(contactPrimaryButton_, L"删除好友");
        SetWindowTextW(contactSecondaryButton_, L"查看名片");
        SetWindowTextW(contactTertiaryButton_, L"私聊");
    } else {
        const auto info = platform_.groups.groupInfo(selected->service, selected->targetId);
        if (!info) return;
        const auto members = platform_.groups.groupMembers(selected->service, selected->targetId);
        setText(contactLabels_,
                L"群聊名称\r\n\r\n服务\r\n\r\n群聊号\r\n\r\n管理模式\r\n\r\n群主 ID\r\n\r\n成员数\r\n\r\n类型\r\n\r\n群规则");
        std::wostringstream details;
        details << wide(info->name()) << L"\r\n\r\n"
                << ServiceDirectoryZjx::displayName(info->service()) << L"\r\n\r\n"
                << wide(info->id()) << L"\r\n\r\n"
                << wide(groupPolicy(info->service()).name()) << L"\r\n\r\n"
                << wide(info->ownerUserId()) << L"\r\n\r\n"
                << members.size() << L"\r\n\r\n"
                << (info->parentGroupId().empty() ? L"群聊" : L"临时讨论组")
                << L"\r\n\r\n" << platform_.groups.groupPolicyDescription(info->service(), info->id());
        setText(contactTitle_, wide(info->name()));
        setText(contactDetails_, details.str());
        SetWindowTextW(contactPrimaryButton_, L"进入聊天");
        SetWindowTextW(contactSecondaryButton_,
                       platform_.groups.isGroupOwner(info->service(), info->id()) ? L"解散群聊" : L"退出群聊");
        ShowWindow(contactTertiaryButton_, SW_HIDE);
    }
}
