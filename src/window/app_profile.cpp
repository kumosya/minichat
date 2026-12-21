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
#include <ctime>
#include <sstream>
#include <unordered_map>

using namespace app_internal;

/* 将当前用户资料填入“我”页，账号字段使用当前选中服务的独立映射。
 * 生成新的圆形头像位图，替换控件显示后回收旧位图，减少图形资源占用。
 * 已开通服务以名称展示，悬停提示保存各服务具体账号；日期交给时间工具格式化。
 * 微博额外显示关注和粉丝数量，其他服务沿用共同的个人资料区。
 */
void AppWindowZjx::refreshProfile() {
    const auto* user = platform_.currentUser();
    if (!user) return;
    HBITMAP nextAvatar = AvatarUtilsZjx::circularBitmap(
        user->avatarPath(), wide(user->nickname()), scaled(140));
    HBITMAP oldAvatar = reinterpret_cast<HBITMAP>(
        SendMessageW(profileAvatar_, STM_SETIMAGE, IMAGE_BITMAP,
                     reinterpret_cast<LPARAM>(nextAvatar)));
    profileAvatarBitmap_ = nextAvatar;
    if (oldAvatar && oldAvatar != nextAvatar) DeleteObject(oldAvatar);
    ShowWindow(profileAvatar_, page_ == Page::Dashboard &&
                               dashboardSection_ == DashboardSection::Profile
                                   ? SW_SHOW : SW_HIDE);
    InvalidateRect(profileAvatar_, nullptr, TRUE);
    const ServiceType currentService = selectedService(currentService_);
    const std::wstring accountLabel = ServiceDirectoryZjx::displayName(currentService) + L"号";
    setText(profileLabels_,
            L"昵称\r\n\r\n" + accountLabel +
            L"\r\n\r\n出生日期\r\n\r\n注册时间\r\n\r\n所在地\r\n\r\n已开通服务");
    std::wstring serviceNames;
    profileServiceTipText_.clear();
    for (const auto& item : user->serviceIds()) {
        if (!serviceNames.empty()) serviceNames += L"、";
        serviceNames += ServiceDirectoryZjx::displayName(item.first);
        if (!profileServiceTipText_.empty()) profileServiceTipText_ += L"\r\n";
        profileServiceTipText_ += ServiceDirectoryZjx::displayName(item.first) + L" ID：" + wide(item.second);
    }
    const auto account = user->serviceIds().find(currentService);
    std::wostringstream values;
    values << wide(user->nickname()) << L"\r\n\r\n"
           << (account == user->serviceIds().end() ? wide(user->id()) : wide(account->second))
           << L"\r\n\r\n"
           << DateTimeZjx::formatDate(user->birthTimestamp()) << L"\r\n\r\n"
           << DateTimeZjx::formatDateTime(user->registeredTimestamp()) << L"\r\n\r\n"
           << wide(user->location()) << L"\r\n\r\n";
    setText(profileDetails_, values.str());
    setText(profileServices_, serviceNames);
    TOOLINFOW serviceTip{};
    serviceTip.cbSize = sizeof(serviceTip);
    serviceTip.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    serviceTip.hwnd = window_;
    serviceTip.uId = reinterpret_cast<UINT_PTR>(profileServices_);
    serviceTip.lpszText = profileServiceTipText_.data();
    SendMessageW(profileServiceTooltip_, TTM_UPDATETIPTEXTW, 0,
                 reinterpret_cast<LPARAM>(&serviceTip));
    const bool weibo = currentService == ServiceType::Weibo;
    const std::size_t followingCount = weibo
        ? platform_.feed.followedUsers(ServiceType::Weibo).size() : 0;
    const std::size_t followerCount = weibo
        ? platform_.feed.followers(ServiceType::Weibo).size() : 0;
    SetWindowTextW(profileFollowingButton_,
                   (L"关注 " + std::to_wstring(followingCount)).c_str());
    SetWindowTextW(profileFollowersButton_,
                   (L"粉丝 " + std::to_wstring(followerCount)).c_str());
    SetWindowTextW(profileInvitePermission_, user->requiresGroupInviteValidation()
        ? L"拉群需要验证" : L"允许直接拉群");
    const bool pageVisible = page_ == Page::Dashboard &&
                             dashboardSection_ == DashboardSection::Profile;
    ShowWindow(profileFollowingButton_, pageVisible && weibo ? SW_SHOW : SW_HIDE);
    ShowWindow(profileFollowersButton_, pageVisible && weibo ? SW_SHOW : SW_HIDE);
    ShowWindow(profileInvitePermission_, pageVisible ? SW_SHOW : SW_HIDE);
}

/* followers 为 true 时查看粉丝，为 false 时查看本人关注的账号。
 * 关系窗口返回用户选定的操作和主 ID，本函数据此打开资料卡或进入微博私聊。
 * 返回主页面后重新读取关系数量，当前正显示动态页时一并刷新动态内容。
 */
void AppWindowZjx::showWeiboRelations(bool followers) {
    std::string userId;
    const auto action = WeiboRelationsDialogZjx::show(
        instance_, window_, platform_, followers, userId);
    if (action == WeiboRelationActionZjx::ViewProfile && !userId.empty()) {
        showFriendCard(userId, ServiceType::Weibo);
    } else if (action == WeiboRelationActionZjx::PrivateChat && !userId.empty()) {
        activateChat(ServiceType::Weibo, false, userId);
    }
    refreshProfile();
    if (dashboardSection_ == DashboardSection::Feed) refreshFeed();
}

// 注册时先保存头像选择，完成注册时再交给平台保存。
void AppWindowZjx::chooseRegistrationAvatar() {
    std::string selected;
    if (AvatarDialogZjx::choose(instance_, window_, registrationAvatar_, selected)) {
        registrationAvatar_ = selected;
        SetWindowTextW(registerAvatarButton_, selected.rfind("default:", 0) == 0
            ? (L"设置头像（默认 " + wide(selected.substr(8)) + L"）").c_str()
            : L"设置头像（已选择）");
    }
}

// 为当前用户选择头像，保存后更新相关页面。
void AppWindowZjx::chooseProfileAvatar() {
    const auto* user = platform_.currentUser();
    if (!user) return;
    std::string selected;
    if (AvatarDialogZjx::choose(instance_, window_, user->avatarPath(), selected)) {
        const auto result = platform_.updateProfile(user->nickname(), selected);
        if (!result.first) showResult(result, false);
        refreshDashboard();
    }
}

// 让用户修改昵称、生日和所在地，再调用平台接口保存。
void AppWindowZjx::editProfile() {
    const auto* user = platform_.currentUser();
    if (!user) return;
    std::string nickname;
    std::string location;
    std::int64_t birthTimestamp = 0;
    if (!ProfileDialogZjx::show(instance_, window_, *user, nickname,
                                birthTimestamp, location)) return;
    const auto result = platform_.updatePersonalInfo(nickname, birthTimestamp, location);
    showResult(result, result.first);
}

/* 打开密码窗口采集旧密码和新密码，具体校验和摘要保存由平台完成。
 * 保存成功后清空登录页先前保留的密码输入，后续登录由用户填写新的密码。
 * 修改结果通过统一结果窗口展示，当前用户的已登录身份继续保留。
 */
void AppWindowZjx::changePassword() {
    std::string currentPassword;
    std::string newPassword;
    if (!PasswordDialogZjx::show(instance_, window_, currentPassword, newPassword)) return;
    const auto result = platform_.changePassword(currentPassword, newPassword);
    if (result.first) setText(loginPassword_, L"");
    showResult(result, false);
}

/* 账号注销会影响资料与多类关系，因此先展示具体影响并让用户确认。
 * 确认后调用平台执行关联清理，并显示平台返回的结果文字。
 * 成功时清空当前聊天目标并返回登录页，避免界面继续展示刚被清理的账号数据。
 */
void AppWindowZjx::deleteAccount() {
    if (MessageBoxW(window_, L"注销后用户资料、好友关系、群主创建的群和动态将被删除，且无法恢复。\r\n确定继续吗？",
                    L"注销账号", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
    const auto result = platform_.deleteCurrentAccount();
    MessageBoxW(window_, wide(result.second).c_str(), result.first ? L"注销成功" : L"注销失败",
                MB_OK | (result.first ? MB_ICONINFORMATION : MB_ICONWARNING));
    if (result.first) {
        currentChat_.reset();
        showLoginPage();
    }
}

// 打开头像大图窗口；查看本人头像时还可以修改并保存。
void AppWindowZjx::showAvatar(const std::string& userId) {
    const auto profile = platform_.userProfile(userId);
    if (!profile) return;
    const auto* current = platform_.currentUser();
    std::string modified;
    if (AvatarDialogZjx::show(instance_, window_, profile->avatarPath(),
                              current && current->id() == userId, modified) && current &&
        current->id() == userId) {
        platform_.updateProfile(current->nickname(), modified);
        refreshDashboard();
    }
}

// 提供查看头像和复制头像到剪贴板的菜单。
void AppWindowZjx::showAvatarMenu(const std::string& userId, POINT screenPoint) {
    const auto profile = platform_.userProfile(userId);
    if (!profile) return;
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IdContextCopyAvatar, L"复制头像");
    AppendMenuW(menu, MF_STRING, IdContextViewAvatar, L"查看头像");
    const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY,
                                       screenPoint.x, screenPoint.y, 0, window_, nullptr);
    DestroyMenu(menu);
    if (command == IdContextViewAvatar) showAvatar(userId);
    else if (command == IdContextCopyAvatar) {
        HBITMAP bitmap = AvatarUtilsZjx::circularBitmap(profile->avatarPath(),
                                                        wide(profile->nickname()), scaled(220));
        AvatarUtilsZjx::copyBitmap(window_, bitmap);
        if (bitmap) DeleteObject(bitmap);
    }
}
