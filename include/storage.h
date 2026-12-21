#pragma once

#include "models.h"

class StorageZjx {  // 存储
public:
    explicit StorageZjx(std::filesystem::path root);

    void initialize() const;
    std::vector<UserZjx> loadUsers() const;
    void saveUsers(const std::vector<UserZjx>& users) const;
    std::string storeAvatar(const std::string& userId,
                            const std::filesystem::path& sourcePath) const;
    void deleteUserFiles(const std::string& userId) const;
    std::vector<FriendInfoZjx> loadFriends(const std::string& userId) const;
    void saveFriends(const std::string& userId,
                     const std::vector<FriendInfoZjx>& friends) const;
    std::vector<std::string> loadBlacklist(const std::string& userId) const;
    void saveBlacklist(const std::string& userId,
                       const std::vector<std::string>& userIds) const;
    std::vector<FriendRequestZjx> loadFriendRequests(const std::string& userId) const;
    void saveFriendRequests(const std::string& userId,
                            const std::vector<FriendRequestZjx>& requests) const;
    void setOnline(const std::string& userId, bool online, unsigned short port = 0) const;
    bool isOnline(const std::string& userId) const;
    unsigned short onlinePort(const std::string& userId) const;
    std::vector<ChatMessageZjx> loadPrivateMessages(ServiceType service,
                                                    const std::string& firstUserId,
                                                    const std::string& secondUserId) const;
    void appendPrivateMessage(ServiceType service, const std::string& firstUserId,
                              const std::string& secondUserId,
                              const ChatMessageZjx& message) const;
    void clearPrivateMessages(ServiceType service, const std::string& firstUserId,
                              const std::string& secondUserId) const;
    std::vector<ChatSessionZjx> loadChatSessions(const std::string& userId) const;
    void saveChatSessions(const std::string& userId,
                          const std::vector<ChatSessionZjx>& sessions) const;
    std::vector<ChatMessageZjx> loadGroupMessages(ServiceType service,
                                                  const std::string& groupId) const;
    void appendGroupMessage(ServiceType service, const std::string& groupId,
                            const ChatMessageZjx& message) const;
    void moveGroupMessages(ServiceType sourceService, const std::string& sourceGroupId,
                           ServiceType targetService, const std::string& targetGroupId) const;
    void clearGroupMessages(ServiceType service, const std::string& groupId) const;
    std::vector<std::string> loadDeletedMessages(const std::string& userId) const;
    void saveDeletedMessages(const std::string& userId,
                             const std::vector<std::string>& messageKeys) const;
    std::vector<GroupInfoZjx> loadGroupCatalog() const;
    void saveGroupCatalog(const std::vector<GroupInfoZjx>& groups) const;
    std::vector<GroupMembershipZjx> loadMemberships(const std::string& userId) const;
    void saveMemberships(const std::string& userId,
                         const std::vector<GroupMembershipZjx>& memberships) const;
    std::vector<SocialPostZjx> loadSocialPosts() const;
    void saveSocialPosts(const std::vector<SocialPostZjx>& posts) const;
    std::vector<std::pair<std::string, std::string>> loadSocialLikes() const;
    void saveSocialLikes(const std::vector<std::pair<std::string, std::string>>& likes) const;
    std::vector<SocialCommentZjx> loadSocialComments() const;
    void saveSocialComments(const std::vector<SocialCommentZjx>& comments) const;
    std::vector<std::string> loadFollowing(const std::string& userId) const;
    void saveFollowing(const std::string& userId,
                       const std::vector<std::string>& followedUserIds) const;
    std::map<std::string, std::int64_t> loadSocialReadState(
        const std::string& userId) const;
    void saveSocialReadState(const std::string& userId,
                             const std::map<std::string, std::int64_t>& state) const;

private:
    std::filesystem::path root_;
    std::filesystem::path userFile(const std::string& userId, const std::string& folder) const;
    std::filesystem::path privateChatFile(ServiceType service, const std::string& firstUserId,
                                          const std::string& secondUserId) const;
    std::filesystem::path groupChatFile(ServiceType service, const std::string& groupId) const;
};
