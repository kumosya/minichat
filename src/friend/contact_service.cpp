#include "contact_service.h"
#include "chat.h"

#include <algorithm>
#include <iterator>

using RecordsZjx::currentTimestamp;

std::vector<FriendInfoZjx> ContactServiceZjx::friends(ServiceType service) const {
    std::vector<FriendInfoZjx> result;
    const auto* user = state_.currentUser();
    if (!user) return result;
    for (const auto& item : state_.storage.loadFriends(user->id())) {
        if (item.service() == service) result.push_back(item);
    }
    return result;
}

std::vector<FriendRequestZjx> ContactServiceZjx::friendRequests() const {
    const auto* user = state_.currentUser();
    return user ? state_.storage.loadFriendRequests(user->id()) : std::vector<FriendRequestZjx>{};
}

bool ContactServiceZjx::isFriend(ServiceType service, const std::string& userId) const {
    const auto contacts = friends(service);
    return std::any_of(contacts.begin(), contacts.end(), [&](const auto& item) {
        return item.friendUserId() == userId;
    });
}

std::string ContactServiceZjx::friendRemark(ServiceType service, const std::string& userId) const {
    const auto contacts = friends(service);
    const auto found = std::find_if(contacts.begin(), contacts.end(), [&](const auto& item) {
        return item.friendUserId() == userId;
    });
    return found == contacts.end() ? std::string{} : found->remark();
}

// 在同一个服务中，对两名用户的好友主 ID 求交集。
std::vector<UserZjx> ContactServiceZjx::mutualFriends(ServiceType service,
                                                      const std::string& otherUserId) const {
    std::vector<UserZjx> result;
    const auto* user = state_.currentUser();
    const auto* other = state_.findUser(otherUserId);
    if (!user || !other) return result;
    std::set<std::string> ownIds;
    std::set<std::string> otherIds;
    for (const auto& item : state_.storage.loadFriends(user->id())) {
        if (item.service() == service) ownIds.insert(item.friendUserId());
    }
    for (const auto& item : state_.storage.loadFriends(other->id())) {
        if (item.service() == service) otherIds.insert(item.friendUserId());
    }
    std::vector<std::string> commonIds;
    std::set_intersection(ownIds.begin(), ownIds.end(), otherIds.begin(), otherIds.end(),
                          std::back_inserter(commonIds));
    for (const auto& id : commonIds) {
        if (const auto* found = state_.findUser(id)) result.push_back(*found);
    }
    return result;
}

// 将好友申请保存到接收者的文件中，再通知在线的接收窗口。
OperationResultZjx ContactServiceZjx::sendFriendRequest(
    ServiceType service, const std::string& friendUserId, const std::string& remark) {
    const auto* user = state_.currentUser();
    const auto* target = state_.findUser(friendUserId);
    if (!user || !target) return {false, "用户不存在"};
    if (user->id() == target->id()) return {false, "不能添加自己为好友"};
    if (!user->hasAccount(service)) return {false, "请先激活服务"};
    if (!target->hasAccount(service)) return {false, "对方未开通此服务"};
    const auto existing = state_.storage.loadFriends(user->id());
    if (std::any_of(existing.begin(), existing.end(), [&](const FriendInfoZjx& item) {
            return item.service() == service && item.friendUserId() == friendUserId;
        })) {
        return {false, "朋友已存在"};
    }
    auto requests = state_.storage.loadFriendRequests(target->id());
    if (std::any_of(requests.begin(), requests.end(), [&](const FriendRequestZjx& request) {
            return request.type() == VerificationType::Friend && request.service() == service &&
                   request.fromUserId() == user->id();
        })) {
        return {false, "好友申请已发送"};
    }
    requests.emplace_back(VerificationType::Friend, service, user->id(), remark, currentTimestamp());
    state_.storage.saveFriendRequests(target->id(), requests);
    state_.notifyUser(target->id(), ChatNotificationKind::FriendRequests);
    return {true, state_.storage.isOnline(target->id())
                      ? "好友申请已发送，对方当前在线"
                      : "好友申请已保存，对方登录后可收到"};
}

/* 按服务和申请者主 ID 找到一条待处理的好友申请。
 * 接收者和申请者各有自己的好友文件，因此双方都要补上对应关系。
 * 接收者一侧初始备注使用申请者昵称，申请者一侧使用申请中填写的备注。
 * 两份关系保存后移除申请，并通知申请者刷新通讯录；当前窗口由调用方更新。
 */
OperationResultZjx ContactServiceZjx::acceptFriendRequest(
    ServiceType service, const std::string& fromUserId) {
    const auto* user = state_.currentUser();
    const auto* sender = state_.findUser(fromUserId);
    if (!user || !sender) return {false, "未找到发送消息的人"};
    auto requests = state_.storage.loadFriendRequests(user->id());
    const auto request = std::find_if(requests.begin(), requests.end(), [&](const auto& item) {
        return item.type() == VerificationType::Friend && item.service() == service &&
               item.fromUserId() == fromUserId;
    });
    if (request == requests.end()) return {false, "未找到好友申请"};

    auto recipientFriends = state_.storage.loadFriends(user->id());
    auto senderFriends = state_.storage.loadFriends(sender->id());
    const auto recipientHasFriend = std::any_of(recipientFriends.begin(), recipientFriends.end(),
        [&](const FriendInfoZjx& item) { return item.service() == service && item.friendUserId() == sender->id(); });
    const auto senderHasFriend = std::any_of(senderFriends.begin(), senderFriends.end(),
        [&](const FriendInfoZjx& item) { return item.service() == service && item.friendUserId() == user->id(); });
    if (!recipientHasFriend) recipientFriends.push_back({service, sender->id(), sender->nickname()});
    if (!senderHasFriend) senderFriends.push_back({service, user->id(), request->remark()});
    state_.storage.saveFriends(sender->id(), senderFriends);
    state_.storage.saveFriends(user->id(), recipientFriends);
    requests.erase(request);
    state_.storage.saveFriendRequests(user->id(), requests);
    state_.notifyUser(sender->id(), ChatNotificationKind::Contacts);
    return {true, "已接受好友请求"};
}

OperationResultZjx ContactServiceZjx::rejectFriendRequest(
    ServiceType service, const std::string& fromUserId) {
    const auto* user = state_.currentUser();
    if (!user) return {false, "Please log in first"};
    auto requests = state_.storage.loadFriendRequests(user->id());
    const auto oldSize = requests.size();
    requests.erase(std::remove_if(requests.begin(), requests.end(), [&](const auto& item) {
        return item.type() == VerificationType::Friend && item.service() == service &&
               item.fromUserId() == fromUserId;
    }), requests.end());
    if (requests.size() == oldSize) return {false, "未找到好友申请"};
    state_.storage.saveFriendRequests(user->id(), requests);
    return {true, "已拒绝好友请求"};
}

// 备注属于当前用户，在对应服务的好友记录中修改并保存。
OperationResultZjx ContactServiceZjx::updateFriend(ServiceType service,
                                                   const std::string& friendUserId,
                                                   const std::string& remark) {
    const auto* user = state_.currentUser();
    if (!user) return {false, "请先登录"};
    auto items = state_.storage.loadFriends(user->id());
    for (auto& item : items) {
        if (item.service() == service && item.friendUserId() == friendUserId) {
            item.setRemark(remark);
            state_.storage.saveFriends(user->id(), items);
            return {true, "好友备注已更新"};
        }
    }
    return {false, "未找到该好友"};
}

// 好友关系按服务保存。双方各删掉这一条关系，保留其他服务上的好友和原有聊天记录。
OperationResultZjx ContactServiceZjx::removeFriend(
    ServiceType service, const std::string& friendUserId) {
    const auto* user = state_.currentUser();
    if (!user || !state_.findUser(friendUserId)) return {false, "未找到该好友"};
    const auto removeLink = [&](const std::string& owner, const std::string& other) {
        auto items = state_.storage.loadFriends(owner);
        const auto end = std::remove_if(items.begin(), items.end(), [&](const auto& item) {
            return item.service() == service && item.friendUserId() == other;
        });
        if (end == items.end()) return false;
        items.erase(end, items.end());
        state_.storage.saveFriends(owner, items);
        return true;
    };
    if (!removeLink(user->id(), friendUserId)) return {false, "未找到该好友"};
    removeLink(friendUserId, user->id());
    state_.notifyUser(friendUserId, ChatNotificationKind::Contacts);
    return {true, "已删除好友"};
}

/* 跨服务推荐：source 提供已有好友，target 是准备添加好友的服务。
 * 先把目标服务已有好友主 ID 放入 set，再遍历来源服务的好友逐个筛选。
 * 候选人需要开通目标服务，且目标好友集合中尚无该主 ID。
 * 返回用户资料供上层选择，真正建立关系仍通过目标服务的好友申请流程完成。
 */
std::vector<UserZjx> ContactServiceZjx::recommendedFriends(ServiceType source,
                                                           ServiceType target) const {
    std::vector<UserZjx> result;
    const auto* user = state_.currentUser();
    if (!user) return result;
    const auto all = state_.storage.loadFriends(user->id());
    std::set<std::string> existing;
    for (const auto& item : all) if (item.service() == target) existing.insert(item.friendUserId());
    for (const auto& item : all) {
        if (item.service() != source || existing.count(item.friendUserId())) continue;
        const auto* candidate = state_.findUser(item.friendUserId());
        if (candidate && candidate->hasAccount(target)) result.push_back(*candidate);
    }
    return result;
}

/* 查询本人在 first 和 second 两个服务中共同拥有的好友。
 * 分别用 set 收集好友主 ID，再用 set_intersection 计算交集，最后关联用户资料。
 * 比较依据是平台主 ID，因此 QQ 号码和微信独立账号仍能对应到同一名用户。
 * mutualFriends 则比较两名用户在同一服务中的好友，二者分别服务于不同查询场景。
 */
std::vector<UserZjx> ContactServiceZjx::commonFriends(ServiceType first,
                                                      ServiceType second) const {
    std::vector<UserZjx> result;
    const auto* user = state_.currentUser();
    if (!user) return result;
    const auto all = state_.storage.loadFriends(user->id());
    std::set<std::string> firstIds;
    std::set<std::string> secondIds;
    for (const auto& item : all) {
        if (item.service() == first) firstIds.insert(item.friendUserId());
        if (item.service() == second) secondIds.insert(item.friendUserId());
    }
    std::vector<std::string> common;
    std::set_intersection(firstIds.begin(), firstIds.end(), secondIds.begin(), secondIds.end(),
                          std::back_inserter(common));
    for (const auto& id : common) if (const auto* found = state_.findUser(id)) result.push_back(*found);
    return result;
}

bool ContactServiceZjx::isBlacklisted(const std::string& userId) const {
    const auto* user = state_.currentUser();
    if (!user) return false;
    const auto blocked = state_.storage.loadBlacklist(user->id());
    return std::find(blocked.begin(), blocked.end(), userId) != blocked.end();
}

// 修改个人黑名单，并同步处理已读状态以及双方微博关注关系。
OperationResultZjx ContactServiceZjx::setBlacklist(const std::string& userId, bool blocked) {
    const auto* user = state_.currentUser();
    if (!user || !state_.findUser(userId)) return {false, "未找到用户"};
    auto ids = state_.storage.loadBlacklist(user->id());
    const auto found = std::find(ids.begin(), ids.end(), userId);
    if (blocked) {
        if (found == ids.end()) ids.push_back(userId);
        state_.storage.saveBlacklist(user->id(), ids);
        auto sessions = state_.storage.loadChatSessions(user->id());
        for (auto& session : sessions) {
            if (!session.isGroup() && session.targetId() == userId) {
                session.setLastSeen(std::max(session.lastSeen(), session.lastActivity()));
            }
        }
        state_.storage.saveChatSessions(user->id(), sessions);
        auto following = state_.storage.loadFollowing(user->id());
        following.erase(std::remove(following.begin(), following.end(), userId), following.end());
        state_.storage.saveFollowing(user->id(), following);
        auto targetFollowing = state_.storage.loadFollowing(userId);
        targetFollowing.erase(std::remove(targetFollowing.begin(), targetFollowing.end(), user->id()),
                              targetFollowing.end());
        state_.storage.saveFollowing(userId, targetFollowing);
        state_.notifyUser(userId, ChatNotificationKind::All);
        return {true, "已加入黑名单"};
    }
    if (found != ids.end()) ids.erase(found);
    state_.storage.saveBlacklist(user->id(), ids);
    return {true, "已移出黑名单"};
}
