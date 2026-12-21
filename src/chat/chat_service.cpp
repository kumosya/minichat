#include "chat_service.h"
#include "chat.h"

#include <algorithm>
#include <cctype>
#include <tuple>
#include <iterator>

using RecordsZjx::currentTimestamp;
using RecordsZjx::uniqueRecordId;

// 两类聊天共用个人删除标记和清空时间。拉黑期间未送达的私聊只在发送方显示。
std::vector<ChatMessageZjx> ChatServiceZjx::messages(
    ServiceType service, bool group, const std::string& targetId) const {
    const auto* user = state_.currentUser();
    if (!user || (group && !groups_.isMember(service, targetId))) return {};
    if (!group && !state_.findUser(targetId)) return {};
    std::int64_t clearedBefore = 0;
    for (const auto& session : state_.storage.loadChatSessions(user->id())) {
        if (session.matches(service, group, targetId)) {
            clearedBefore = session.clearedBefore();
            break;
        }
    }
    auto records = group ? state_.storage.loadGroupMessages(service, targetId)
                         : state_.storage.loadPrivateMessages(service, user->id(), targetId);
    const auto deleted = state_.storage.loadDeletedMessages(user->id());
    const std::set<std::string> deletedKeys(deleted.begin(), deleted.end());
    records.erase(std::remove_if(records.begin(), records.end(), [&](const auto& message) {
        return message.timestamp() <= clearedBefore ||
               (!message.delivered() && message.senderUserId() != user->id()) ||
               deletedKeys.count(messageKey(service, group, targetId, message.id()));
    }), records.end());

    // 私聊对方只有一人，读取一次备注即可。群聊按各自的发送人显示昵称。
    const auto remark = group ? std::string{} : contacts_.friendRemark(service, targetId);
    for (auto& message : records) {
        if (message.senderUserId() == "system") continue;
        const auto* sender = state_.findUser(message.senderUserId());
        if (!sender) continue;
        message.setSenderDisplay(!remark.empty() && sender->id() == targetId ? remark : sender->nickname());
        message.setAvatarPath(sender->avatarPath());
    }
    return records;
}

/* 保存一次私聊，service 和 friendUserId 确定会话，content 与 kind 表示正文及消息类型。
 * 先校验登录、正文长度和关系条件；temporary 允许走临时会话，微博也具有独立的私聊规则。
 * 双方任一黑名单命中时，记录 delivered 为 false，接收者的读取流程据此过滤。
 * 正常发送先保存正文，再更新双方会话并发出通知。接收者离线时，正文继续保存在文件中。
 */
OperationResultZjx ChatServiceZjx::sendPrivateMessage(
    ServiceType service, const std::string& friendUserId, const std::string& content,
    const std::string& kind, bool temporary) {
    const auto* user = state_.currentUser();
    if (!user) return {false, "请先登录"};
    if (content.empty()) return {false, "消息不能为空"};
    if (content.size() > 4096) return {false, "消息不能超过 4 KiB"};
    if (!user->hasAccount(service)) return {false, "请先开通当前服务"};
    if (!temporary && service != ServiceType::Weibo && !contacts_.isFriend(service, friendUserId)) {
        return {false, "请选择一个用户"};
    }
    const auto* target = state_.findUser(friendUserId);
    if (!target || !target->hasAccount(service)) return {false, "对方未开通当前服务"};
    const auto targetBlacklist = state_.storage.loadBlacklist(friendUserId);
    const bool blocked = contacts_.isBlacklisted(friendUserId) ||
                         std::find(targetBlacklist.begin(), targetBlacklist.end(), user->id()) !=
                             targetBlacklist.end();
    const auto now = currentTimestamp();
    ChatMessageZjx message(now, user->id(), content, kind, !blocked,
                           uniqueRecordId("message", user->id()));
    // 文件是消息的保存依据，通知只负责催促在线窗口读取，因此先写文件再通知。
    state_.storage.appendPrivateMessage(service, user->id(), friendUserId, message);
    // 发送者刚写出的消息视为已读；接收者只更新活动时间，等待打开会话后再标记已读。
    state_.touchSession(user->id(), service, false, friendUserId, now, true);
    if (!blocked) {
        state_.touchSession(friendUserId, service, false, user->id(), now);
        state_.notifyUser(friendUserId, ChatNotificationKind::Messages);
    }
    return {true, blocked ? "双方存在黑名单关系，消息仅自己可见" :
                          (state_.storage.isOnline(friendUserId) ? "Message delivered" : "Offline message saved")};
}

std::string ChatServiceZjx::messageKey(ServiceType service, bool group,
                                       const std::string& targetId,
                                       const std::string& messageId) {
    return ServiceDirectoryZjx::name(service) + "|" + (group ? "group" : "private") + "|" +
           targetId + "|" + messageId;
}

OperationResultZjx ChatServiceZjx::deleteMessage(
    ServiceType service, bool group, const std::string& targetId,
    const std::string& messageId) {
    const auto* user = state_.currentUser();
    if (!user || messageId.empty()) return {false, "消息不存在"};
    const auto records = messages(service, group, targetId);
    if (std::none_of(records.begin(), records.end(), [&](const auto& message) {
            return message.id() == messageId;
        })) return {false, "消息不存在或已删除"};
    auto deleted = state_.storage.loadDeletedMessages(user->id());
    const auto key = messageKey(service, group, targetId, messageId);
    if (std::find(deleted.begin(), deleted.end(), key) == deleted.end()) deleted.push_back(key);
    state_.storage.saveDeletedMessages(user->id(), deleted);
    return {true, "该条记录已从本地删除"};
}

std::int64_t ChatServiceZjx::latestActivity(const std::string& userId, ServiceType service,
                                            bool group, const std::string& targetId) const {
    const auto messages = group ? state_.storage.loadGroupMessages(service, targetId)
                                : state_.storage.loadPrivateMessages(service, userId, targetId);
    std::int64_t latest = 0;
    for (const auto& message : messages) latest = std::max(latest, message.timestamp());
    return latest;
}

/* 为会话列表生成可显示的数据：名称、最后活动时间、未读数以及父群信息。
 * 已读时间决定哪些消息算新消息，清除时间和逐条删除标记共同决定个人可见记录。
 * 群消息还参考加入时间，统计从本人入群以后开始；讨论组的活动和未读归并到父群。
 * 整理完成后按活动时间排序，界面直接使用结果生成左侧会话列表。
 */
std::vector<ChatSessionViewZjx> ChatServiceZjx::chatSessions() const {
    std::vector<ChatSessionViewZjx> result;
    const auto* user = state_.currentUser();
    if (!user) return result;
    auto sessions = state_.storage.loadChatSessions(user->id());
    const auto blacklist = state_.storage.loadBlacklist(user->id());
    const auto deleted = state_.storage.loadDeletedMessages(user->id());
    const std::set<std::string> deletedKeys(deleted.begin(), deleted.end());
    const auto isDeleted = [&](const ChatSessionZjx& session, const ChatMessageZjx& message) {
        return !deletedKeys.empty() && deletedKeys.count(messageKey(
            session.service(), session.isGroup(), session.targetId(), message.id()));
    };
    std::map<std::pair<ServiceType, std::string>, std::int64_t> joinedAt;
    for (const auto& membership : state_.storage.loadMemberships(user->id())) {
        joinedAt[{membership.service(), membership.groupId()}] = membership.joinedTimestamp();
    }
    std::set<std::tuple<ServiceType, bool, std::string>> known;
    for (const auto& session : sessions) {
        known.insert({session.service(), session.isGroup(), session.targetId()});
    }
    for (const auto service : state_.activeServices()) {
        for (const auto& contact : contacts_.friends(service)) {
            const auto key = std::make_tuple(service, false, contact.friendUserId());
            if (known.insert(key).second) {
                sessions.push_back({service, false, contact.friendUserId(),
                                    latestActivity(user->id(), service, false, contact.friendUserId()),
                                    0, 0, false});
            }
        }
        for (const auto& group : groups_.joinedGroups(service)) {
            const auto key = std::make_tuple(service, true, group.id());
            if (known.insert(key).second) {
                sessions.push_back({service, true, group.id(),
                                    latestActivity(user->id(), service, true, group.id()),
                                    0, 0, false});
            }
        }
    }
    std::map<std::pair<ServiceType, std::string>, std::int64_t> childActivity;
    std::map<std::pair<ServiceType, std::string>, std::size_t> childUnread;
    for (const auto& session : sessions) {
        if (!session.isGroup()) continue;
        const auto* group = state_.findGroup(session.service(), session.targetId());
        if (group && group->isSubgroup() && joinedAt.count({session.service(), session.targetId()})) {
            childActivity[{session.service(), group->parentGroupId()}] =
                std::max(childActivity[{session.service(), group->parentGroupId()}], session.lastActivity());
            for (const auto& message : state_.storage.loadGroupMessages(session.service(),
                                                                  session.targetId())) {
                if (!isDeleted(session, message) && message.timestamp() > session.lastSeen() &&
                    message.timestamp() > session.clearedBefore() &&
                    message.timestamp() > joinedAt[{session.service(), session.targetId()}] &&
                    message.senderUserId() != user->id() && message.delivered()) {
                    ++childUnread[{session.service(), group->parentGroupId()}];
                }
            }
        }
    }
    for (auto session : sessions) {
        if (session.isHidden()) continue;
        ChatSessionViewZjx view;
        view.setSession(session);
        std::vector<ChatMessageZjx> messages;
        if (session.isGroup()) {
            const auto* group = state_.findGroup(session.service(), session.targetId());
            if (!group || !joinedAt.count({session.service(), session.targetId()})) continue;
            if (!group->parentGroupId().empty()) continue;
            view.setDisplayName(group->name());
            view.setParentGroupId(group->parentGroupId());
            messages = state_.storage.loadGroupMessages(session.service(), session.targetId());
            const auto child = childActivity.find({session.service(), session.targetId()});
            if (child != childActivity.end()) {
                view.setSessionLastActivity(std::max(view.session().lastActivity(), child->second));
            }
            view.addUnreadCount(childUnread[{session.service(), session.targetId()}]);
        } else {
            const auto* target = state_.findUser(session.targetId());
            if (!target) continue;
            view.setDisplayName(target->nickname());
            messages = state_.storage.loadPrivateMessages(session.service(), user->id(), session.targetId());
        }
        const bool blockedPrivate = !session.isGroup() &&
            std::find(blacklist.begin(), blacklist.end(), session.targetId()) != blacklist.end();
        for (const auto& message : messages) {
            if (message.timestamp() <= session.clearedBefore() || isDeleted(session, message)) continue;
            if (!blockedPrivate && message.timestamp() > session.lastSeen() &&
                (!session.isGroup() ||
                 message.timestamp() > joinedAt[{session.service(), session.targetId()}]) &&
                message.senderUserId() != user->id() &&
                message.delivered()) view.addUnreadCount();
            view.setSessionLastActivity(std::max(view.session().lastActivity(), message.timestamp()));
        }
        result.push_back(std::move(view));
    }
    std::sort(result.begin(), result.end(), [](const auto& left, const auto& right) {
        if (left.session().lastActivity() != right.session().lastActivity()) {
            return left.session().lastActivity() > right.session().lastActivity();
        }
        if (left.displayName() != right.displayName()) return left.displayName() < right.displayName();
        if (left.session().service() != right.session().service()) {
            return ServiceDirectoryZjx::name(left.session().service()) <
                   ServiceDirectoryZjx::name(right.session().service());
        }
        if (left.session().isGroup() != right.session().isGroup()) {
            return left.session().isGroup() < right.session().isGroup();
        }
        return left.session().targetId() < right.session().targetId();
    });
    return result;
}

std::vector<ChatSessionViewZjx> ChatServiceZjx::searchChatTargets(const std::string& query) const {
    if (query.empty()) return chatSessions();
    std::string needle = query;
    std::transform(needle.begin(), needle.end(), needle.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    const auto matches = [&](const std::string& value) {
        std::string lower = value;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        return lower.find(needle) != std::string::npos;
    };
    std::vector<ChatSessionViewZjx> result;
    const auto* user = state_.currentUser();
    if (!user) return result;
    for (const auto service : state_.activeServices()) {
        for (const auto& contact : contacts_.friends(service)) {
            const auto* target = state_.findUser(contact.friendUserId());
            if (target && (matches(target->nickname()) || matches(target->id()) || matches(contact.remark()))) {
                ChatSessionViewZjx view;
                view.setSession({service, false, target->id(), 0, 0, 0, false});
                view.setDisplayName(target->nickname());
                result.push_back(std::move(view));
            }
        }
        for (const auto& group : groups_.joinedGroups(service)) {
            if (matches(group.name()) || matches(group.id())) {
                ChatSessionViewZjx view;
                view.setSession({service, true, group.id(), 0, 0, 0, false});
                view.setDisplayName(group.name());
                view.setParentGroupId(group.parentGroupId());
                result.push_back(std::move(view));
            }
        }
    }
    return result;
}

// 会话第一次出现时补上最后活动时间，打开、隐藏、已读和清空都只写本人的会话文件。
void ChatServiceZjx::updateSession(ServiceType service, bool group,
                                   const std::string& targetId, SessionAction action) {
    const auto* user = state_.currentUser();
    if (!user) return;
    auto sessions = state_.storage.loadChatSessions(user->id());
    auto found = std::find_if(sessions.begin(), sessions.end(), [&](const auto& item) {
        return item.matches(service, group, targetId);
    });
    if (found == sessions.end()) {
        sessions.emplace_back(service, group, targetId, latestActivity(user->id(), service, group, targetId));
        found = std::prev(sessions.end());
    }
    if (action != SessionAction::Clear) found->setHidden(action == SessionAction::Hide);
    if (action == SessionAction::Read || action == SessionAction::Clear) {
        const auto now = currentTimestamp();
        found->setLastSeen(now);
        if (action == SessionAction::Clear) found->setClearedBefore(now);
    }
    state_.storage.saveChatSessions(user->id(), sessions);
}

OperationResultZjx ChatServiceZjx::clearMessages(
    ServiceType service, bool group, const std::string& targetId) {
    if (!state_.currentUser()) return {false, "请先登录"};
    if (group && !groups_.isMember(service, targetId)) return {false, "未加入该群"};
    if (!group && !state_.findUser(targetId)) return {false, "未找到用户"};
    updateSession(service, group, targetId, SessionAction::Clear);
    return {true, "聊天记录已清除"};
}

/* 将消息写入指定服务和群号对应的群聊文件。
 * 发送者需要具有成员关系，正文需要满足长度要求，随后生成时间与消息标识。
 * 正文保存后逐个更新群成员的会话活动，再通知相关在线窗口读取新记录。
 * 讨论组沿用群消息结构，会话列表中的父群归并由会话查询流程完成。
 */
OperationResultZjx ChatServiceZjx::sendGroupMessage(
    ServiceType service, const std::string& groupId, const std::string& content,
    const std::string& kind) {
    const auto* user = state_.currentUser();
    if (!user || !groups_.isMember(service, groupId)) return {false, "Join the group first"};
    if (content.empty()) return {false, "Message cannot be empty"};
    if (content.size() > 4096) return {false, "Message cannot exceed 4096 bytes"};
    const auto now = currentTimestamp();
    ChatMessageZjx message(now, user->id(), content, kind, true,
                           uniqueRecordId("message", user->id()));
    state_.storage.appendGroupMessage(service, groupId, message);
    const auto* group = state_.findGroup(service, groupId);
    for (const auto& member : groups_.groupMembers(service, groupId)) {
        state_.touchSession(member.first.id(), service, true, groupId, now, member.first.id() == user->id());
        if (group && !group->parentGroupId().empty()) {
            state_.touchSession(member.first.id(), service, true, group->parentGroupId(), now,
                         member.first.id() == user->id());
        }
        if (member.first.id() != user->id()) {
            state_.notifyUser(member.first.id(), ChatNotificationKind::Messages);
        }
    }
    return {true, "Group message saved"};
}
