#pragma once

#include "platform_state.h"

class ContactServiceZjx {
public:
    explicit ContactServiceZjx(const PlatformStateZjx& state)
        : state_(state) {}

    std::vector<FriendInfoZjx> friends(ServiceType service) const;
    std::vector<FriendRequestZjx> friendRequests() const;
    OperationResultZjx sendFriendRequest(ServiceType service,
                                         const std::string& friendUserId,
                                         const std::string& remark);
    OperationResultZjx acceptFriendRequest(ServiceType service,
                                           const std::string& fromUserId);
    OperationResultZjx rejectFriendRequest(ServiceType service,
                                           const std::string& fromUserId);
    bool isFriend(ServiceType service, const std::string& userId) const;
    std::string friendRemark(ServiceType service, const std::string& userId) const;
    std::vector<UserZjx> mutualFriends(ServiceType service,
                                       const std::string& otherUserId) const;
    OperationResultZjx updateFriend(ServiceType service,
                                    const std::string& friendUserId,
                                    const std::string& remark);
    OperationResultZjx removeFriend(ServiceType service,
                                    const std::string& friendUserId);
    std::vector<UserZjx> recommendedFriends(ServiceType source, ServiceType target) const;
    std::vector<UserZjx> commonFriends(ServiceType first, ServiceType second) const;
    OperationResultZjx setBlacklist(const std::string& userId, bool blocked);
    bool isBlacklisted(const std::string& userId) const;

private:
    const PlatformStateZjx& state_;
};
