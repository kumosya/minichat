#include "platform_state.h"
#include "chat.h"

#include <algorithm>
#include <atomic>
#include <chrono>

namespace RecordsZjx {
std::int64_t currentTimestamp() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string uniqueRecordId(const std::string& prefix, const std::string& userId) {
    static std::atomic<unsigned long long> sequence{0};
    const auto ticks = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    return prefix + "-" + userId + "-" + std::to_string(ticks) + "-" +
           std::to_string(sequence.fetch_add(1));
}
}  // namespace RecordsZjx

/* 建立平台的业务环境，dataRoot 指定本次使用的数据目录。
 * StorageZjx 负责准备目录和默认群，平台接着读入用户集合与群定义。
 * 好友、群成员和消息文件在对应业务操作中加载，内存集合与这些文件共同表达平台状态。
 */
PlatformStateZjx::PlatformStateZjx(const std::filesystem::path& dataRoot)
    : storage(dataRoot) {
    storage.initialize();
    users = storage.loadUsers();
    groups = storage.loadGroupCatalog();
}

namespace {
// 同一份查找逻辑适用于只读和可写容器，返回的指针保留容器元素的 const 属性。
template<class Container, class Predicate>
auto findRecord(Container& items, Predicate matches) {
    const auto it = std::find_if(items.begin(), items.end(), matches);
    return it == items.end() ? nullptr : &*it;
}
}

const UserZjx* PlatformStateZjx::currentUser() const {
    return currentUserId ? findUser(*currentUserId) : nullptr;
}

UserZjx* PlatformStateZjx::mutableCurrentUser() {
    return currentUserId ? findUser(*currentUserId) : nullptr;
}

const UserZjx* PlatformStateZjx::findUser(const std::string& userId) const {
    return findRecord(users, [&](const auto& user) { return user.id() == userId; });
}

UserZjx* PlatformStateZjx::findUser(const std::string& userId) {
    return findRecord(users, [&](const auto& user) { return user.id() == userId; });
}

// 当前用户开通的所有服务都沿用本次登录身份，供界面切换。
std::set<ServiceType> PlatformStateZjx::activeServices() const {
    std::set<ServiceType> result;
    const auto* user = currentUser();
    if (user) {
        for (const auto& service : user->serviceIds()) result.insert(service.first);
    }
    return result;
}

void PlatformStateZjx::notifyUser(const std::string& userId, ChatNotificationKind kind) const {
    ChatNotificationServerZjx::notify(storage.onlinePort(userId), kind);
}

void PlatformStateZjx::notifyUsers(const std::set<std::string>& userIds,
                                 ChatNotificationKind kind) const {
    for (const auto& userId : userIds) notifyUser(userId, kind);
}

std::set<std::string> PlatformStateZjx::usersWithService(ServiceType service) const {
    std::set<std::string> result;
    for (const auto& user : users) {
        if (user.hasAccount(service)) result.insert(user.id());
    }
    return result;
}

// 汇总好友和同群用户，作为在线状态变化时的通知对象。
std::set<std::string> PlatformStateZjx::relatedUsers(const std::string& userId) const {
    std::set<std::string> result;
    for (const auto& contact : storage.loadFriends(userId)) result.insert(contact.friendUserId());
    const auto memberships = storage.loadMemberships(userId);
    for (const auto& candidate : users) {
        if (candidate.id() == userId) continue;
        const auto candidateMemberships = storage.loadMemberships(candidate.id());
        if (std::any_of(memberships.begin(), memberships.end(), [&](const auto& membership) {
                return std::any_of(candidateMemberships.begin(), candidateMemberships.end(),
                                   [&](const auto& other) {
                    return membership.service() == other.service() &&
                           membership.groupId() == other.groupId();
                });
            })) {
            result.insert(candidate.id());
        }
    }
    result.erase(userId);
    return result;
}

void PlatformStateZjx::touchSession(const std::string& userId, ServiceType service, bool group,
                                  const std::string& targetId, std::int64_t activity,
                                  bool markSeen) const {
    auto sessions = storage.loadChatSessions(userId);
    auto found = std::find_if(sessions.begin(), sessions.end(), [&](const auto& session) {
        return session.matches(service, group, targetId);
    });
    if (found == sessions.end()) {
        sessions.push_back({service, group, targetId, activity, markSeen ? activity : 0, 0, false});
    } else {
        found->setLastActivity(std::max(found->lastActivity(), activity));
        if (markSeen) found->setLastSeen(activity);
        found->setHidden(false);
    }
    storage.saveChatSessions(userId, sessions);
}

const GroupInfoZjx* PlatformStateZjx::findGroup(ServiceType service, const std::string& id) const {
    return findRecord(groups, [&](const auto& group) { return group.matches(service, id); });
}

GroupInfoZjx* PlatformStateZjx::findGroup(ServiceType service, const std::string& id) {
    return findRecord(groups, [&](const auto& group) { return group.matches(service, id); });
}
