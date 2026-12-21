#pragma once

#include "contact_service.h"

class GroupServiceZjx {
public:
    explicit GroupServiceZjx(PlatformStateZjx& state,
                             const ContactServiceZjx& contacts)
        : state_(state), contacts_(contacts) {}

    OperationResultZjx handleGroupRequest(
        const FriendRequestZjx& request, bool accept);
    std::vector<GroupInfoZjx> list(ServiceType service) const;
    std::vector<GroupInfoZjx> joinedGroups(ServiceType service) const;
    bool isMember(ServiceType service, const std::string& groupId) const;
    OperationResultZjx joinGroup(ServiceType service,
                                 const std::string& groupId, const std::string& answer = {},
                                 const std::string& message = {});
    OperationResultZjx createGroup(ServiceType service, const std::string& name);
    OperationResultZjx inviteFriendToGroup(
        ServiceType service, const std::string& groupId, const std::string& friendUserId,
        const std::string& message = {});
    OperationResultZjx leaveGroup(ServiceType service,
                                  const std::string& groupId);
    bool isGroupOwner(ServiceType service, const std::string& groupId) const;
    OperationResultZjx dissolveGroup(ServiceType service,
                                     const std::string& groupId);
    std::vector<std::pair<UserZjx, GroupRole>> groupMembers(
        ServiceType service, const std::string& groupId) const;
    OperationResultZjx kickMember(ServiceType service,
                                  const std::string& groupId,
                                  const std::string& targetUserId);
    OperationResultZjx setAdministrator(ServiceType service,
                                        const std::string& groupId, const std::string& targetUserId, bool enabled);
    OperationResultZjx updateGroupAccessRules(
        ServiceType service, const std::string& groupId,
        const std::string& joinMode, const std::string& inviteMode,
        const std::string& question, const std::string& answer);
    GroupSwitchResultZjx switchGroupPolicy(ServiceType service, const std::string& groupId,
                                           ServiceType targetService);
    OperationResultZjx createSubgroup(ServiceType service,
                                      const std::string& parentGroupId,
                                      const std::string& name);
    std::wstring groupPolicyDescription(ServiceType service,
                                        const std::string& groupId) const;
    std::optional<GroupInfoZjx> groupInfo(ServiceType service,
                                          const std::string& groupId) const;

private:
    PlatformStateZjx& state_;
    const ContactServiceZjx& contacts_;
    std::string nextGroupId(ServiceType service) const;
    std::optional<GroupRole> memberRole(const std::string& userId, ServiceType service,
                                        const std::string& groupId) const;
    bool queueRequest(const std::string& recipient, const FriendRequestZjx& request) const;
    bool queueForManagers(const FriendRequestZjx& request) const;
    bool addGroupMember(const std::string& userId, ServiceType service,
                        const std::string& groupId, GroupRole role, bool announce);
};
