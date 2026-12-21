#include "core.h"
#include "chat.h"

#include <algorithm>
#include <cctype>

using RecordsZjx::currentTimestamp;

bool SocialPlatformZjx::validId(const std::string& id) {
    return !id.empty() && id.size() <= 32 &&
           std::all_of(id.begin(), id.end(), [](unsigned char ch) { return std::isalnum(ch); });
}

// 注册、登录和开通服务都按同一组“服务 + 账号”查找所属用户。
const UserZjx* SocialPlatformZjx::accountOwner(ServiceType service,
                                                const std::string& accountId) const {
    for (const auto& user : state_.users) {
        const auto it = user.serviceIds().find(service);
        if (it != user.serviceIds().end() && it->second == accountId) return &user;
    }
    return nullptr;
}

/* 使用指定账号注册用户，返回值的 first 表示成功与否，second 保存提示文字。
 * 先校验账号格式、密码、昵称和账号归属，再记录主 ID、个人资料与密码摘要。
 * 初始服务为 QQ 或微博时同步建立两个服务映射，其他服务建立各自的账号项。
 * 保存用户前创建空的好友、群关系和申请文件；用户保存抛出异常时撤回本次内存追加。
 */
OperationResultZjx SocialPlatformZjx::registerUser(
    const std::string& accountId, const std::string& password, const std::string& nickname,
    std::int64_t birthTimestamp, const std::string& location, ServiceType initialService,
    const std::string& avatarSelection) {
    if (!validId(accountId)) return {false, "账号应为 1 至 32 位字母或数字"};
    if (password.size() < 4) return {false, "密码至少需要 4 个字符"};
    if (nickname.empty()) return {false, "请填写昵称"};
    if (state_.findUser(accountId) || accountOwner(initialService, accountId)) {
        return {false, "该账号已注册"};
    }

    // 校验成功后再复制头像，头像路径和账号资料只需一起写入一次。
    std::string avatar = avatarSelection.empty() ? "default:1" : avatarSelection;
    if (avatar.rfind("default:", 0) != 0) {
        try {
            avatar = state_.storage.storeAvatar(accountId, std::filesystem::u8path(avatar));
        } catch (const std::exception& error) {
            return {false, error.what()};
        }
    }
    UserZjx user(accountId, nickname, birthTimestamp, currentTimestamp(), location,
                 PasswordHashZjx::md5(password), avatar);
    user.bindAccount(initialService, accountId);
    state_.storage.saveFriends(user.id(), {});
    state_.storage.saveMemberships(user.id(), {});
    state_.storage.saveFriendRequests(user.id(), {});
    state_.users.push_back(user);
    try {
        state_.storage.saveUsers(state_.users);
    } catch (...) {
        state_.users.pop_back();
        throw;
    }
    return {true, "注册成功"};
}

// 找出已有数字账号的最大值，再加一作为新账号，起始号码为 10001。
std::string SocialPlatformZjx::nextGeneratedUserId() const {
    unsigned long long next = 10001;
    for (const auto& user : state_.users) {
        if (user.id().empty() || !std::all_of(user.id().begin(), user.id().end(), [](unsigned char ch) {
                return std::isdigit(ch) != 0;
            })) continue;
        try {
            next = std::max(next, std::stoull(user.id()) + 1);
        } catch (...) {
            // 非法或溢出的旧账号不参与号码生成。
        }
    }
    return std::to_string(next);
}

// 自动生成账号，处理头像选择，并返回注册结果和新账号。
RegistrationResultZjx SocialPlatformZjx::registerGeneratedUser(
    const std::string& password, const std::string& nickname, std::int64_t birthTimestamp,
    const std::string& location, ServiceType initialService,
    const std::string& avatarSelection) {
    const std::string accountId = nextGeneratedUserId();
    const auto result = registerUser(accountId, password, nickname, birthTimestamp,
                                     location, initialService, avatarSelection);
    return {result.first, result.second, result.first ? accountId : std::string{}};
}

/* 使用“服务类型 + 服务账号”定位用户，再将输入密码的 MD5 与保存的摘要比较。
 * 同一用户的 QQ、微信等账号都映射到平台主 ID，state_.currentUserId 最终保存的是这个主 ID。
 * 校验通过后先退出原身份，再登记新用户在线，并通知好友和同群成员更新状态。
 * 返回结果只描述认证情况，窗口层随后登记 TCP 端口并显示主界面。
 */
OperationResultZjx SocialPlatformZjx::login(ServiceType service,
                                            const std::string& accountId,
                                            const std::string& password) {
    const auto* owner = accountOwner(service, accountId);
    if (!owner) return {false, "登录失败：所选平台或账号不存在，或该账号未开通此平台"};
    if (!PasswordHashZjx::matches(password, owner->passwordMd5())) {
        return {false, "登录失败：密码错误"};
    }
    logout();
    state_.currentUserId = owner->id();
    state_.storage.setOnline(owner->id(), true);
    state_.notifyUsers(state_.relatedUsers(owner->id()), ChatNotificationKind::Contacts);
    return {true, "登录成功"};
}

// 清理当前用户的在线记录，并通知好友和同群用户更新状态。
void SocialPlatformZjx::logout() {
    if (state_.currentUserId) {
        const std::string userId = *state_.currentUserId;
        const auto recipients = state_.relatedUsers(userId);
        state_.storage.setOnline(userId, false);
        state_.notifyUsers(recipients, ChatNotificationKind::Contacts);
    }
    state_.currentUserId.reset();
}

bool SocialPlatformZjx::isLoggedIn() const {
    return state_.currentUserId.has_value();
}

/* 将新服务账号加入当前用户的 serviceIds，前提是已登录且账号满足格式和归属要求。
 * service 是待开通的产品，accountId 是该产品的登录账号。
 * QQ 与微博采用共享号码，因此选择其中一个时同时写入两项；其他产品写入对应项。
 * 修改后保存用户集合，activeServices 便能读到新服务，窗口据此更新切换列表。
 */
OperationResultZjx SocialPlatformZjx::openService(ServiceType service,
                                                  const std::string& accountId) {
    auto* user = state_.mutableCurrentUser();
    if (!user) return {false, "请先登录"};
    if (user->hasAccount(service)) return {false, "当前服务已开通"};
    if (!validId(accountId)) return {false, "服务账号应为 1 至 32 位字母或数字"};
    if (accountOwner(service, accountId)) return {false, "该服务账号已被使用"};
    user->bindAccount(service, accountId);
    state_.storage.saveUsers(state_.users);
    return {true, "服务已开通并自动登录"};
}

void SocialPlatformZjx::setNotificationPort(unsigned short port) {
    const auto* user = state_.currentUser();
    if (user) state_.storage.setOnline(user->id(), true, port);
}

OperationResultZjx SocialPlatformZjx::setGroupInviteValidation(bool required) {
    auto* user = state_.mutableCurrentUser();
    if (!user) return {false, "请先登录"};
    user->setRequireGroupInviteValidation(required);
    state_.storage.saveUsers(state_.users);
    return {true, required ? "拉群邀请将先发送验证消息" : "拉群邀请可直接加入"};
}

bool SocialPlatformZjx::userOnline(const std::string& userId) const {
    return state_.findUser(userId) && state_.storage.isOnline(userId);
}

// 自动搜索中的搜索功能实现
std::vector<UserSearchResultZjx> SocialPlatformZjx::searchUsers(const std::string& query) const {
    std::vector<UserSearchResultZjx> results;
    if (query.empty()) return results;
    std::string needle = query;
    std::transform(needle.begin(), needle.end(), needle.begin(), [](unsigned char value) {
        return static_cast<char>(std::tolower(value));
    });
    const auto matches = [&](const std::string& value) {
        std::string candidate = value;
        std::transform(candidate.begin(), candidate.end(), candidate.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        return candidate.find(needle) != std::string::npos;
    };
    for (const auto& user : state_.users) {
        if (state_.currentUserId && user.id() == *state_.currentUserId) continue;
        for (const auto& account : user.serviceIds()) {
            if (matches(user.id()) || matches(user.nickname()) || matches(account.second)) {
                results.push_back({user, account.first, account.second});
            }
        }
    }
    std::sort(results.begin(), results.end(), [](const auto& left, const auto& right) {
        if (left.user().nickname() != right.user().nickname()) return left.user().nickname() < right.user().nickname();
        return ServiceDirectoryZjx::name(left.service()) < ServiceDirectoryZjx::name(right.service());
    });
    return results;
}

std::optional<UserZjx> SocialPlatformZjx::userProfile(const std::string& userId) const {
    const auto* user = state_.findUser(userId);
    return user ? std::optional<UserZjx>(*user) : std::nullopt;
}

void SocialPlatformZjx::notifyProfileChange(const UserZjx& user) const {
    auto recipients = state_.relatedUsers(user.id());
    if (user.hasAccount(ServiceType::Weibo)) {
        const auto weiboUsers = state_.usersWithService(ServiceType::Weibo);
        recipients.insert(weiboUsers.begin(), weiboUsers.end());
    }
    recipients.erase(user.id());
    state_.notifyUsers(recipients, ChatNotificationKind::All);
}

OperationResultZjx SocialPlatformZjx::updateProfile(
    const std::string& nickname, const std::string& avatarSelection) {
    auto* user = state_.mutableCurrentUser();
    if (!user) return {false, "请先登录"};
    if (nickname.empty()) return {false, "昵称不能为空"};
    std::string storedAvatar = user->avatarPath();
    if (!avatarSelection.empty()) {
        storedAvatar = avatarSelection.rfind("default:", 0) == 0
            ? avatarSelection : state_.storage.storeAvatar(user->id(), std::filesystem::u8path(avatarSelection));
    }
    user->setNickname(nickname);
    user->setAvatarPath(storedAvatar);
    state_.storage.saveUsers(state_.users);
    notifyProfileChange(*user);
    return {true, "个人资料已更新"};
}

OperationResultZjx SocialPlatformZjx::updatePersonalInfo(
    const std::string& nickname, std::int64_t birthTimestamp,
    const std::string& location) {
    auto* user = state_.mutableCurrentUser();
    if (!user) return {false, "请先登录"};
    if (nickname.empty()) return {false, "昵称不能为空"};
    if (birthTimestamp <= 0 || birthTimestamp > currentTimestamp()) {
        return {false, "出生日期无效或晚于今天"};
    }
    if (location.empty()) return {false, "请选择所在地"};

    user->setNickname(nickname);
    user->setBirthTimestamp(birthTimestamp);
    user->setLocation(location);
    state_.storage.saveUsers(state_.users);

    notifyProfileChange(*user);
    return {true, "个人信息已更新"};
}

// 先核对旧密码，再计算新密码摘要并保存用户资料。
OperationResultZjx SocialPlatformZjx::changePassword(
    const std::string& currentPassword, const std::string& newPassword) {
    auto* user = state_.mutableCurrentUser();
    if (!user) return {false, "请先登录"};
    if (!PasswordHashZjx::matches(currentPassword, user->passwordMd5())) {
        return {false, "原密码错误"};
    }
    if (newPassword.size() < 4) return {false, "新密码至少需要 4 个字符"};
    if (currentPassword == newPassword) return {false, "新密码不能与原密码相同"};
    user->setPasswordMd5(PasswordHashZjx::md5(newPassword));
    state_.storage.saveUsers(state_.users);
    return {true, "密码修改成功"};
}

// 注销时清理用户资料，以及涉及该用户的好友、群和动态等关联记录。
OperationResultZjx SocialPlatformZjx::deleteCurrentAccount() {
    const auto* current = state_.currentUser();
    if (!current) return {false, "请先登录"};
    const std::string userId = current->id();
    const auto recipients = state_.relatedUsers(userId);
    std::set<std::pair<ServiceType, std::string>> removedGroups;
    for (const auto& group : state_.groups) {
        if (group.ownerUserId() == userId) removedGroups.insert({group.service(), group.id()});
    }
    for (const auto& group : state_.groups) {
        if (!group.parentGroupId().empty() &&
            removedGroups.count({group.service(), group.parentGroupId()})) {
            removedGroups.insert({group.service(), group.id()});
        }
    }
    state_.groups.erase(std::remove_if(state_.groups.begin(), state_.groups.end(), [&](const auto& group) {
        return removedGroups.count({group.service(), group.id()}) != 0;
    }), state_.groups.end());
    state_.storage.saveGroupCatalog(state_.groups);
    for (const auto& account : state_.users) {
        if (account.id() == userId) continue;
        auto friends = state_.storage.loadFriends(account.id());
        friends.erase(std::remove_if(friends.begin(), friends.end(), [&](const auto& item) {
            return item.friendUserId() == userId;
        }), friends.end());
        state_.storage.saveFriends(account.id(), friends);
        auto requests = state_.storage.loadFriendRequests(account.id());
        requests.erase(std::remove_if(requests.begin(), requests.end(), [&](const auto& item) {
            return item.fromUserId() == userId;
        }), requests.end());
        state_.storage.saveFriendRequests(account.id(), requests);
        auto memberships = state_.storage.loadMemberships(account.id());
        memberships.erase(std::remove_if(memberships.begin(), memberships.end(), [&](const auto& item) {
            return removedGroups.count({item.service(), item.groupId()}) != 0;
        }), memberships.end());
        state_.storage.saveMemberships(account.id(), memberships);
        auto following = state_.storage.loadFollowing(account.id());
        following.erase(std::remove(following.begin(), following.end(), userId), following.end());
        state_.storage.saveFollowing(account.id(), following);
        auto blacklist = state_.storage.loadBlacklist(account.id());
        blacklist.erase(std::remove(blacklist.begin(), blacklist.end(), userId), blacklist.end());
        state_.storage.saveBlacklist(account.id(), blacklist);
    }
    auto posts = state_.storage.loadSocialPosts();
    std::set<std::string> removedPostIds;
    for (const auto& post : posts) {
        if (post.authorUserId() == userId) removedPostIds.insert(post.id());
    }
    posts.erase(std::remove_if(posts.begin(), posts.end(), [&](const auto& post) {
        return post.authorUserId() == userId;
    }), posts.end());
    state_.storage.saveSocialPosts(posts);
    auto comments = state_.storage.loadSocialComments();
    comments.erase(std::remove_if(comments.begin(), comments.end(), [&](const auto& comment) {
        return comment.authorUserId() == userId || removedPostIds.count(comment.postId()) != 0;
    }), comments.end());
    state_.storage.saveSocialComments(comments);
    auto likes = state_.storage.loadSocialLikes();
    likes.erase(std::remove_if(likes.begin(), likes.end(), [&](const auto& like) {
        return like.second == userId || removedPostIds.count(like.first) != 0;
    }), likes.end());
    state_.storage.saveSocialLikes(likes);
    state_.storage.setOnline(userId, false);
    state_.users.erase(std::remove_if(state_.users.begin(), state_.users.end(), [&](const auto& user) {
        return user.id() == userId;
    }), state_.users.end());
    state_.storage.saveUsers(state_.users);
    state_.storage.deleteUserFiles(userId);
    state_.currentUserId.reset();
    state_.notifyUsers(recipients, ChatNotificationKind::All);
    return {true, "账号已注销"};
}
