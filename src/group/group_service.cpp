#include "group_service.h"
#include "chat.h"
#include "group_policy.h"
#include <charconv>

#include <algorithm>

using RecordsZjx::currentTimestamp;
using RecordsZjx::uniqueRecordId;

/* 统一处理验证窗口提交的事项，accept 表示同意还是拒绝。
 * 从本人待办中匹配记录，再检查群和目标用户。
 * 同意入群时建立成员关系，拒绝时清理事项；同一事项发给多名管理者时同步清理副本。
 * 群邀请还会结合被邀请人的确认设置，将管理员审批和本人确认衔接起来。
 */
OperationResultZjx GroupServiceZjx::handleGroupRequest(
    const FriendRequestZjx& request, bool accept) {
    const auto* user = state_.currentUser();
    if (!user) return {false, "请先登录"};
    if (request.type() == VerificationType::Friend) return {false, "请选择群验证消息"};
    auto ownRequests = state_.storage.loadFriendRequests(user->id());
    const auto same = [&](const FriendRequestZjx& item) {
        return item.type() == request.type() && item.service() == request.service() &&
               item.fromUserId() == request.fromUserId() && item.groupId() == request.groupId() &&
               item.targetUserId() == request.targetUserId() &&
               item.createdTimestamp() == request.createdTimestamp();
    };
    const auto found = std::find_if(ownRequests.begin(), ownRequests.end(), same);
    if (found == ownRequests.end()) return {false, "验证消息不存在或已处理"};
    ownRequests.erase(found);
    state_.storage.saveFriendRequests(user->id(), ownRequests);
    if (!accept) return {true, "已拒绝验证消息"};

    const auto* group = state_.findGroup(request.service(), request.groupId());
    const auto* target = state_.findUser(request.targetUserId());
    if (!group || !target) return {false, "群聊或目标用户不存在"};
    // 申请发出后管理者可能被降级，处理时按当前身份重新判断。
    if (request.type() == VerificationType::GroupInvite) {
        if (target->id() != user->id() ||
            !memberRole(request.fromUserId(), request.service(), request.groupId())) {
            return {false, "邀请已失效"};
        }
    } else {
        const auto role = memberRole(user->id(), request.service(), request.groupId());
        if (!role || !groupPolicy(request.service()).canManage(*role)) {
            return {false, "当前身份没有审批权限"};
        }
    }
    const auto clearParallelRequests = [&](VerificationType type) {
        for (const auto& account : state_.users) {
            auto pending = state_.storage.loadFriendRequests(account.id());
            const auto end = std::remove_if(pending.begin(), pending.end(), [&](const auto& item) {
                return item.type() == type && item.service() == request.service() &&
                       item.groupId() == request.groupId() && item.targetUserId() == target->id();
            });
            if (end == pending.end()) continue;
            pending.erase(end, pending.end());
            state_.storage.saveFriendRequests(account.id(), pending);
        }
    };
    if (memberRole(target->id(), request.service(), request.groupId())) {
        return {false, "目标用户已经在群聊中"};
    }
    if (request.type() == VerificationType::GroupJoin) {
        addGroupMember(target->id(), request.service(), request.groupId(),
                       GroupRole::Member, true);
        clearParallelRequests(VerificationType::GroupJoin);
        state_.notifyUser(target->id(), ChatNotificationKind::Contacts);
        return {true, "已同意入群申请"};
    }

    if (request.type() == VerificationType::GroupInviteApproval &&
        !memberRole(request.fromUserId(), request.service(), request.groupId())) {
        return {false, "邀请人已退群"};
    }
    if (request.type() == VerificationType::GroupInviteApproval &&
        target->requiresGroupInviteValidation()) {
        clearParallelRequests(VerificationType::GroupInviteApproval);
        FriendRequestZjx invitation = request;
        invitation.setType(VerificationType::GroupInvite);
        queueRequest(target->id(), invitation);
        return {true, "管理员已同意，等待好友确认入群"};
    }

    addGroupMember(target->id(), request.service(), request.groupId(),
                   GroupRole::Member, true);
    if (request.type() == VerificationType::GroupInviteApproval) {
        clearParallelRequests(VerificationType::GroupInviteApproval);
    }
    state_.notifyUser(target->id(), ChatNotificationKind::Contacts);
    return {true, "已同意加入群聊"};
}

bool GroupServiceZjx::addGroupMember(const std::string& userId, ServiceType service,
                                     const std::string& groupId, GroupRole role,
                                     bool announce) {
    const auto* target = state_.findUser(userId);
    if (!target || !state_.findGroup(service, groupId)) return false;
    auto memberships = state_.storage.loadMemberships(userId);
    if (std::any_of(memberships.begin(), memberships.end(), [&](const auto& item) {
            return item.service() == service && item.groupId() == groupId;
        })) return false;

    const auto now = currentTimestamp();
    memberships.push_back({service, groupId, role, now});
    state_.storage.saveMemberships(userId, memberships);
    if (!announce) return true;

    state_.storage.appendGroupMessage(service, groupId, {now, "system",
        target->nickname() + "加入了群聊", "system", true, uniqueRecordId("system", userId)});

    std::set<std::string> recipients;
    for (const auto& member : groupMembers(service, groupId)) {
        state_.touchSession(member.first.id(), service, true, groupId, now,
                     member.first.id() == userId);
        recipients.insert(member.first.id());
    }
    if (state_.currentUserId) recipients.erase(*state_.currentUserId);
    state_.notifyUsers(recipients, ChatNotificationKind::All);
    return true;
}

std::vector<GroupInfoZjx> GroupServiceZjx::list(ServiceType service) const {
    std::vector<GroupInfoZjx> result;
    for (const auto& group : state_.groups) if (group.service() == service) result.push_back(group);
    return result;
}

std::vector<GroupInfoZjx> GroupServiceZjx::joinedGroups(ServiceType service) const {
    std::vector<GroupInfoZjx> result;
    const auto* user = state_.currentUser();
    if (!user) return result;
    const auto memberships = state_.storage.loadMemberships(user->id());
    for (const auto& membership : memberships) {
        if (membership.service() != service) continue;
        if (const auto* group = state_.findGroup(service, membership.groupId())) result.push_back(*group);
    }
    return result;
}

std::optional<GroupRole> GroupServiceZjx::memberRole(
    const std::string& userId, ServiceType service, const std::string& groupId) const {
    for (const auto& item : state_.storage.loadMemberships(userId)) {
        if (item.service() == service && item.groupId() == groupId) return item.role();
    }
    return std::nullopt;
}

bool GroupServiceZjx::isMember(ServiceType service, const std::string& groupId) const {
    const auto* user = state_.currentUser();
    return user && memberRole(user->id(), service, groupId).has_value();
}

// 同一个人申请加入同一个群时，管理者的列表只保留一条待办。
bool GroupServiceZjx::queueRequest(const std::string& recipient,
                                   const FriendRequestZjx& request) const {
    auto pending = state_.storage.loadFriendRequests(recipient);
    for (const auto& item : pending) {
        if (item.type() == request.type() && item.service() == request.service() &&
            item.groupId() == request.groupId() && item.targetUserId() == request.targetUserId()) {
            return false;
        }
    }
    pending.push_back(request);
    state_.storage.saveFriendRequests(recipient, pending);
    state_.notifyUser(recipient, ChatNotificationKind::FriendRequests);
    return true;
}

bool GroupServiceZjx::queueForManagers(const FriendRequestZjx& request) const {
    const auto& policy = groupPolicy(request.service());
    bool queued = false;
    for (const auto& member : groupMembers(request.service(), request.groupId())) {
        if (policy.canManage(member.second) && queueRequest(member.first.id(), request)) {
            queued = true;
        }
    }
    return queued;
}

// 搜索入群和受邀入群是两个入口。受邀人从待办确认，搜索时只执行群策略允许的申请流程。
OperationResultZjx GroupServiceZjx::joinGroup(
    ServiceType service, const std::string& groupId, const std::string& answer,
    const std::string& message) {
    const auto* user = state_.currentUser();
    auto* group = state_.findGroup(service, groupId);
    if (!user || !group) return {false, "未找到群聊"};
    if (!user->hasAccount(service)) return {false, "请先开通服务"};
    if (isMember(service, groupId)) return {false, "已经是群成员了"};
    const auto& policy = groupPolicy(service);
    const auto rules = policy.joinRules(group->joinMode());
    if (!rules.allowed) return {false, policy.configurable() ? "该群禁止申请加入" : "需要推荐才能入群"};
    if (group->ownerUserId().empty()) {
        group->setOwnerUserId(user->id());
        state_.storage.saveGroupCatalog(state_.groups);
        addGroupMember(user->id(), service, groupId, GroupRole::Owner, false);
        return {true, "已成为群主"};
    }
    if (rules.question && answer.empty()) return {false, "请回答入群问题"};
    if (rules.checkAnswer && answer != group->joinAnswer()) return {false, "入群问题回答错误"};
    if (rules.approval) {
        std::string remark = message;
        if (rules.question) {
            if (!remark.empty()) remark += "；";
            remark += "问题回答：" + answer;
        }
        const bool queued = queueForManagers({VerificationType::GroupJoin, service, user->id(),
                                              remark, currentTimestamp(), groupId, user->id()});
        return {queued, queued ? "入群申请已发送" : "入群申请已在处理中"};
    }
    addGroupMember(user->id(), service, groupId, GroupRole::Member, true);
    return {true, "已加入群聊"};
}

std::string GroupServiceZjx::nextGroupId(ServiceType service) const {
    unsigned long long next = 1007;
    for (const auto& group : state_.groups) {
        if (group.service() != service || group.isSubgroup()) continue;
        unsigned long long id = 0;
        const auto& text = group.id();
        const auto end = text.data() + text.size();
        const auto parsed = std::from_chars(text.data(), end, id);
        if (parsed.ec == std::errc{} && parsed.ptr == end) next = std::max(next, id + 1);
    }
    return std::to_string(next);
}

// 生成群号、保存群定义，并把创建者加入群中担任群主。
OperationResultZjx GroupServiceZjx::createGroup(ServiceType service,
                                                const std::string& name) {
    const auto* user = state_.currentUser();
    if (!user) return {false, "请先登录"};
    if (service != ServiceType::QQ && service != ServiceType::WeChat &&
        service != ServiceType::Weibo) {
        return {false, "当前仅支持创建 QQ 群、微信群和微博群"};
    }
    if (!user->hasAccount(service)) return {false, "请先开通当前服务"};
    if (name.empty()) return {false, "群聊名称不能为空"};
    const auto id = nextGroupId(service);
    state_.groups.emplace_back(id, service, name, user->id());
    state_.storage.saveGroupCatalog(state_.groups);
    addGroupMember(user->id(), service, id, GroupRole::Owner, false);
    return {true, "群聊创建成功，群号：" + id};
}

// 邀请当前服务的好友，结合群规则和对方设置决定直接入群或发送验证。
OperationResultZjx GroupServiceZjx::inviteFriendToGroup(
    ServiceType service, const std::string& groupId, const std::string& friendUserId,
    const std::string& message) {
    const auto* user = state_.currentUser();
    const auto* target = state_.findUser(friendUserId);
    const auto* group = state_.findGroup(service, groupId);
    if (!user || !target || !group) return {false, "群聊或好友不存在"};
    const auto role = memberRole(user->id(), service, groupId);
    if (!role) return {false, "你不是该群成员"};
    if (!contacts_.isFriend(service, friendUserId)) return {false, "只能邀请当前服务的好友"};
    if (!target->hasAccount(service)) return {false, "好友未开通当前服务"};
    if (memberRole(friendUserId, service, groupId)) return {false, "好友已经在群聊中"};

    const auto action = groupPolicy(service).invitation(*role, group->inviteMode(),
                                                        target->requiresGroupInviteValidation());
    switch (action) {
        case InviteAction::Deny:
            return {false, "该群禁止普通成员拉人"};
        case InviteAction::ApproveByManager: {
            const bool sent = queueForManagers({VerificationType::GroupInviteApproval, service,
                user->id(), message, currentTimestamp(), groupId, friendUserId});
            return {sent, sent ? "拉人请求已发送给群主和管理员" : "拉人请求已在处理中"};
        }
        case InviteAction::ConfirmByFriend: {
            const bool sent = queueRequest(friendUserId, {VerificationType::GroupInvite, service,
                user->id(), message, currentTimestamp(), groupId, friendUserId});
            return {sent, sent ? "群聊邀请已发送，等待好友确认" : "群聊邀请已在处理中"};
        }
        case InviteAction::Join:
            if (!addGroupMember(friendUserId, service, groupId, GroupRole::Member, true)) {
                return {false, "好友已在群中或群聊已失效"};
            }
            return {true, "好友已加入群聊"};
    }
    return {false, "邀请方式无效"};
}

OperationResultZjx GroupServiceZjx::leaveGroup(ServiceType service,
                                               const std::string& groupId) {
    const auto* user = state_.currentUser();
    auto* group = state_.findGroup(service, groupId);
    if (!user || !group) return {false, "Group not found"};
    if (group->ownerUserId() == user->id()) return {false, "Owner cannot leave before transferring ownership"};
    std::set<std::string> recipients;
    for (const auto& member : groupMembers(service, groupId)) recipients.insert(member.first.id());
    auto memberships = state_.storage.loadMemberships(user->id());
    const auto size = memberships.size();
    memberships.erase(std::remove_if(memberships.begin(), memberships.end(), [&](const auto& item) {
                          return item.service() == service && item.groupId() == groupId;
                      }),
                      memberships.end());
    if (memberships.size() == size) return {false, "Not a member of this group"};
    state_.storage.saveMemberships(user->id(), memberships);
    recipients.erase(user->id());
    state_.notifyUsers(recipients, ChatNotificationKind::Contacts);
    return {true, "Left group"};
}

bool GroupServiceZjx::isGroupOwner(ServiceType service, const std::string& groupId) const {
    const auto* user = state_.currentUser();
    const auto* group = state_.findGroup(service, groupId);
    return user && group && group->ownerUserId() == user->id();
}

// 群主解散群时，一并清理成员关系、会话以及下属讨论组。
OperationResultZjx GroupServiceZjx::dissolveGroup(ServiceType service,
                                                  const std::string& groupId) {
    const auto* user = state_.currentUser();
    const auto* group = state_.findGroup(service, groupId);
    if (!user || !group) return {false, "Group not found"};
    if (group->ownerUserId() != user->id()) return {false, "Only the group owner can dissolve it"};
    std::set<std::string> removedIds{groupId};
    if (group->parentGroupId().empty()) {
        for (const auto& candidate : state_.groups) {
            if (candidate.service() == service && candidate.parentGroupId() == groupId) {
                removedIds.insert(candidate.id());
            }
        }
    }
    std::set<std::string> recipients;
    for (const auto& removedId : removedIds) {
        for (const auto& member : groupMembers(service, removedId)) recipients.insert(member.first.id());
    }
    for (const auto& account : state_.users) {
        auto memberships = state_.storage.loadMemberships(account.id());
        memberships.erase(std::remove_if(memberships.begin(), memberships.end(), [&](const auto& item) {
                              return item.service() == service && removedIds.count(item.groupId()) != 0;
                          }), memberships.end());
        state_.storage.saveMemberships(account.id(), memberships);
    }
    state_.groups.erase(std::remove_if(state_.groups.begin(), state_.groups.end(), [&](const auto& candidate) {
                      return candidate.service() == service && removedIds.count(candidate.id()) != 0;
    }), state_.groups.end());
    state_.storage.saveGroupCatalog(state_.groups);
    recipients.erase(user->id());
    state_.notifyUsers(recipients, ChatNotificationKind::Contacts);
    return {true, "Group dissolved"};
}

std::vector<std::pair<UserZjx, GroupRole>> GroupServiceZjx::groupMembers(
    ServiceType service, const std::string& groupId) const {
    std::vector<std::pair<UserZjx, GroupRole>> result;
    for (const auto& user : state_.users) {
        for (const auto& membership : state_.storage.loadMemberships(user.id())) {
            if (membership.service() == service && membership.groupId() == groupId) {
                result.push_back({user, membership.role()});
            }
        }
    }
    return result;
}

// 通过当前群策略核对操作者和目标的角色，再移除对应成员关系。
OperationResultZjx GroupServiceZjx::kickMember(ServiceType service,
                                               const std::string& groupId,
                                               const std::string& targetUserId) {
    const auto* actor = state_.currentUser();
    auto* group = state_.findGroup(service, groupId);
    const auto* target = state_.findUser(targetUserId);
    if (!actor || !group || !target) return {false, "Group or target user not found"};
    const auto actorRole = memberRole(actor->id(), service, groupId);
    auto targetMemberships = state_.storage.loadMemberships(targetUserId);
    const auto found = std::find_if(targetMemberships.begin(), targetMemberships.end(),
        [&](const auto& item) { return item.service() == service && item.groupId() == groupId; });
    if (!actorRole || found == targetMemberships.end()) return {false, "操作者或目标用户不在群中"};
    if (!groupPolicy(service).canKick(*actorRole, found->role())) return {false, "无权移除此成员"};
    std::set<std::string> recipients;
    for (const auto& member : groupMembers(service, groupId)) recipients.insert(member.first.id());
    targetMemberships.erase(found);
    state_.storage.saveMemberships(target->id(), targetMemberships);
    recipients.erase(actor->id());
    state_.notifyUsers(recipients, ChatNotificationKind::Contacts);
    return {true, "Member removed"};
}

// 提升和取消管理员共用同一套身份检查、消息记录和会话刷新流程。
OperationResultZjx GroupServiceZjx::setAdministrator(
    ServiceType service, const std::string& groupId, const std::string& targetUserId, bool enabled) {
    const auto* actor = state_.currentUser();
    const auto* target = state_.findUser(targetUserId);
    if (!actor || !target || !isGroupOwner(service, groupId)) return {false, "只有群主可以设置管理员"};
    if (!groupPolicy(service).supportsAdmins()) return {false, "当前群模式不支持管理员"};
    auto memberships = state_.storage.loadMemberships(targetUserId);
    for (auto& item : memberships) {
        if (item.service() != service || item.groupId() != groupId) continue;
        if (item.role() == GroupRole::Owner) return {false, "群主身份不能修改"};
        const auto newRole = enabled ? GroupRole::Admin : GroupRole::Member;
        if (item.role() == newRole) return {false, enabled ? "该成员已经是管理员" : "该成员不是管理员"};
        item.setRole(newRole);
        state_.storage.saveMemberships(targetUserId, memberships);
        const auto now = currentTimestamp();
        const auto text = target->nickname() + (enabled ? "被设置成管理员" : "的管理员身份已取消");
        state_.storage.appendGroupMessage(service, groupId,
            {now, "system", text, "system", true, uniqueRecordId("system", actor->id())});
        for (const auto& member : groupMembers(service, groupId)) {
            const auto& id = member.first.id();
            state_.touchSession(id, service, true, groupId, now, id == actor->id());
            if (id != actor->id()) state_.notifyUser(id, ChatNotificationKind::All);
        }
        return {true, enabled ? "已设置管理员" : "已取消管理员身份"};
    }
    return {false, "目标用户不是群成员"};
}

OperationResultZjx GroupServiceZjx::updateGroupAccessRules(
    ServiceType service, const std::string& groupId, const std::string& joinMode,
    const std::string& inviteMode, const std::string& question,
    const std::string& answer) {
    const auto* user = state_.currentUser();
    auto* group = state_.findGroup(service, groupId);
    if (!user || !group) return {false, "群聊不存在"};
    const auto& policy = groupPolicy(service);
    const auto role = memberRole(user->id(), service, groupId);
    if (!role || !policy.canManage(*role)) return {false, "只有群主和管理员可以修改入群规则"};
    if (!policy.configurable() || group->isSubgroup()) return {false, "该群使用固定入群规则"};
    static const std::set<std::string> joinModes{
        "direct", "apply", "question_verify", "question",
        "question_and_verify", "forbidden"};
    static const std::set<std::string> inviteModes{"free", "verify", "forbidden"};
    if (!joinModes.count(joinMode) || !inviteModes.count(inviteMode)) {
        return {false, "入群规则无效"};
    }
    const auto rules = policy.joinRules(joinMode);
    if (rules.question && question.empty()) return {false, "需要填写入群问题"};
    if (rules.checkAnswer && answer.empty()) return {false, "需要填写正确答案"};
    group->setAccessRules(joinMode, inviteMode, rules.question ? question : "",
                          rules.checkAnswer ? answer : "");
    state_.storage.saveGroupCatalog(state_.groups);
    return {true, "入群规则已保存"};
}

/* 群主将当前父群迁移到 targetService，返回结果携带迁移后的服务和群号。
 * 核对操作者和目标服务后，依次处理群号冲突、成员关系、会话、删除标记和消息文件。
 * 父群的 role、joinedTimestamp 原值保留，目标策略决定这些角色此刻具有哪些权限。
 * 原讨论组按当前实现解散，父群更新来源及策略后继续使用，相关成员收到综合刷新通知。
 */
GroupSwitchResultZjx GroupServiceZjx::switchGroupPolicy(
    ServiceType service, const std::string& groupId, ServiceType targetService) {
    auto* group = state_.findGroup(service, groupId);
    const auto* user = state_.currentUser();
    if (!group || !user) return {false, "Group not found", service, groupId};
    if (group->ownerUserId() != user->id()) {
        return {false, "Only the owner can switch policy", service, groupId};
    }
    if (targetService == service) {
        return {false, "目标群模式不能与当前模式相同", service, groupId};
    }
    if (!user->hasAccount(targetService)) {
        return {false, "请先开通目标服务", service, groupId};
    }
    if (group->isSubgroup()) return {false, "讨论组随父群管理", service, groupId};
    // 同一个群号可出现在多个服务中。目标位置已有同号群时，为迁入群分配新号。
    const auto targetGroupId = state_.findGroup(targetService, groupId) ? nextGroupId(targetService) : groupId;
    std::set<std::string> recipients;
    for (const auto& member : groupMembers(service, groupId)) recipients.insert(member.first.id());
    std::set<std::string> removedSubgroups;
    for (const auto& candidate : state_.groups) {
        if (candidate.service() == service && candidate.parentGroupId() == groupId) {
            removedSubgroups.insert(candidate.id());
        }
    }

    for (const auto& account : state_.users) {
        auto memberships = state_.storage.loadMemberships(account.id());
        memberships.erase(std::remove_if(memberships.begin(), memberships.end(),
            [&](const auto& item) {
                return item.service() == service && removedSubgroups.count(item.groupId()) != 0;
            }), memberships.end());
        // 父群关系只改定位字段，角色与加入时间继续沿用，用于权限和未读统计。
        for (auto& membership : memberships) {
            if (membership.service() == service && membership.groupId() == groupId) {
                membership.setService(targetService);
                membership.setGroupId(targetGroupId);
            }
        }
        state_.storage.saveMemberships(account.id(), memberships);

        auto sessions = state_.storage.loadChatSessions(account.id());
        sessions.erase(std::remove_if(sessions.begin(), sessions.end(), [&](const auto& session) {
            return session.isGroup() && session.service() == service &&
                   removedSubgroups.count(session.targetId()) != 0;
        }), sessions.end());
        for (auto& session : sessions) {
            if (session.matches(service, true, groupId)) {
                session.setService(targetService);
                session.setTargetId(targetGroupId);
            }
        }
        state_.storage.saveChatSessions(account.id(), sessions);

        auto deleted = state_.storage.loadDeletedMessages(account.id());
        // 本地删除标记包含旧服务和群号，迁移后同步换前缀，继续保留个人删除结果。
        const std::string oldPrefix = ServiceDirectoryZjx::name(service) + "|group|" + groupId + "|";
        const std::string newPrefix = ServiceDirectoryZjx::name(targetService) + "|group|" + targetGroupId + "|";
        deleted.erase(std::remove_if(deleted.begin(), deleted.end(), [&](const auto& key) {
            for (const auto& subgroupId : removedSubgroups) {
                const std::string prefix = ServiceDirectoryZjx::name(service) + "|group|" + subgroupId + "|";
                if (key.rfind(prefix, 0) == 0) return true;
            }
            return false;
        }), deleted.end());
        for (auto& key : deleted) {
            if (key.rfind(oldPrefix, 0) == 0) key = newPrefix + key.substr(oldPrefix.size());
        }
        state_.storage.saveDeletedMessages(account.id(), deleted);
    }

    for (const auto& subgroupId : removedSubgroups) {
        state_.storage.clearGroupMessages(service, subgroupId);
    }
    // 正文文件也按服务和群号分目录，随父群身份一起迁移到新位置。
    state_.storage.moveGroupMessages(service, groupId, targetService, targetGroupId);

    state_.groups.erase(std::remove_if(state_.groups.begin(), state_.groups.end(), [&](const auto& candidate) {
        return candidate.service() == service && removedSubgroups.count(candidate.id()) != 0;
    }), state_.groups.end());
    // vector 删除讨论组后，元素地址可能变化，因此重新查找父群再修改。
    group = state_.findGroup(service, groupId);
    if (!group) return {false, "Group migration failed", service, groupId};
    group->setService(targetService);
    group->setId(targetGroupId);
    state_.storage.saveGroupCatalog(state_.groups);
    recipients.erase(user->id());
    state_.notifyUsers(recipients, ChatNotificationKind::All);
    std::string message = "群已切换为 " + ServiceDirectoryZjx::name(targetService) + " 来源";
    if (targetGroupId != groupId) message += "，新群号：" + targetGroupId;
    if (!removedSubgroups.empty()) message += "，原有讨论组已解散";
    return {true, message, targetService, targetGroupId};
}

// 创建父群下的临时讨论组，使用“父群号-D序号”区分各个讨论组。
OperationResultZjx GroupServiceZjx::createSubgroup(
    ServiceType service, const std::string& parentGroupId, const std::string& name) {
    auto* parent = state_.findGroup(service, parentGroupId);
    const auto* user = state_.currentUser();
    if (!parent || !user) return {false, "Parent group not found"};
    if (!parent->parentGroupId().empty()) return {false, "Cannot create a discussion inside another discussion"};
    if (!groupPolicy(service).supportsSubgroups()) return {false, "Current policy does not support discussions"};
    if (!isMember(service, parentGroupId)) return {false, "Join the parent group first"};
    if (name.empty()) return {false, "Discussion name is required"};
    int suffix = 1;
    std::string id;
    do {
        id = parentGroupId + "-D" + std::to_string(suffix++);
    } while (state_.findGroup(service, id));
    state_.groups.emplace_back(id, service, name, user->id(), parentGroupId);
    state_.storage.saveGroupCatalog(state_.groups);
    addGroupMember(user->id(), service, id, GroupRole::Owner, false);
    return {true, "Temporary discussion created: " + id};
}

std::wstring GroupServiceZjx::groupPolicyDescription(ServiceType service,
                                                     const std::string& groupId) const {
    const auto* group = state_.findGroup(service, groupId);
    return group ? groupPolicy(service).description() : L"请选择群。";
}

std::optional<GroupInfoZjx> GroupServiceZjx::groupInfo(ServiceType service,
                                                       const std::string& groupId) const {
    const auto* group = state_.findGroup(service, groupId);
    return group ? std::optional<GroupInfoZjx>(*group) : std::nullopt;
}
