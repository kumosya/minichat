#pragma once

#include "chat_service.h"
#include "feed_service.h"

// 先创建共享状态，再按依赖顺序创建服务。服务内部持有引用，因此平台固定在原地址。
class SocialPlatformZjx {
    PlatformStateZjx state_;

public:
    explicit SocialPlatformZjx(const std::filesystem::path& dataRoot)
        : state_(dataRoot), contacts(state_), groups(state_, contacts),
          chat(state_, contacts, groups), feed(state_, contacts) {}
    SocialPlatformZjx(const SocialPlatformZjx&) = delete;
    SocialPlatformZjx& operator=(const SocialPlatformZjx&) = delete;

    ContactServiceZjx contacts;
    GroupServiceZjx groups;
    ChatServiceZjx chat;
    FeedServiceZjx feed;

    const UserZjx* currentUser() const { return state_.currentUser(); }
    std::set<ServiceType> activeServices() const { return state_.activeServices(); }

    OperationResultZjx handleVerificationRequest(const FriendRequestZjx& request, bool accept) {
        if (request.type() != VerificationType::Friend) return groups.handleGroupRequest(request, accept);
        return accept ? contacts.acceptFriendRequest(request.service(), request.fromUserId())
                      : contacts.rejectFriendRequest(request.service(), request.fromUserId());
    }

    OperationResultZjx registerUser(const std::string& accountId,
                                    const std::string& password,
                                    const std::string& nickname,
                                    std::int64_t birthTimestamp,
                                    const std::string& location,
                                    ServiceType initialService,
                                    const std::string& avatarSelection = "default:1");
    RegistrationResultZjx registerGeneratedUser(
        const std::string& password, const std::string& nickname,
        std::int64_t birthTimestamp, const std::string& location,
        ServiceType initialService, const std::string& avatarSelection = "default:1");
    OperationResultZjx login(ServiceType service,
                             const std::string& accountId,
                             const std::string& password);
    void logout();
    bool isLoggedIn() const;
    OperationResultZjx openService(ServiceType service,
                                   const std::string& accountId);
    void setNotificationPort(unsigned short port);
    bool userOnline(const std::string& userId) const;
    std::vector<UserSearchResultZjx> searchUsers(const std::string& query) const;
    std::optional<UserZjx> userProfile(const std::string& userId) const;
    OperationResultZjx updateProfile(const std::string& nickname,
                                     const std::string& avatarSelection = {});
    OperationResultZjx updatePersonalInfo(const std::string& nickname,
                                          std::int64_t birthTimestamp,
                                          const std::string& location);
    OperationResultZjx changePassword(const std::string& currentPassword,
                                      const std::string& newPassword);
    OperationResultZjx setGroupInviteValidation(bool required);
    OperationResultZjx deleteCurrentAccount();

private:
    void notifyProfileChange(const UserZjx& user) const;
    const UserZjx* accountOwner(ServiceType service, const std::string& accountId) const;
    std::string nextGeneratedUserId() const;
    static bool validId(const std::string& id);
};
