#pragma once

#include "storage.h"

enum class ChatNotificationKind : unsigned char;

namespace RecordsZjx {
std::int64_t currentTimestamp();
std::string uniqueRecordId(const std::string& prefix, const std::string& userId);
}

// 每个平台实例只有一份状态，所有业务服务引用同一份登录身份和文件目录。
struct PlatformStateZjx {
    explicit PlatformStateZjx(const std::filesystem::path& dataRoot);

    StorageZjx storage;
    std::vector<UserZjx> users;
    std::vector<GroupInfoZjx> groups;
    std::optional<std::string> currentUserId;

    const UserZjx* currentUser() const;
    std::set<ServiceType> activeServices() const;
    UserZjx* mutableCurrentUser();
    const UserZjx* findUser(const std::string& userId) const;
    UserZjx* findUser(const std::string& userId);
    GroupInfoZjx* findGroup(ServiceType service, const std::string& groupId);
    const GroupInfoZjx* findGroup(ServiceType service, const std::string& groupId) const;
    void touchSession(const std::string& userId, ServiceType service, bool group,
                      const std::string& targetId, std::int64_t activity,
                      bool markSeen = false) const;
    void notifyUser(const std::string& userId, ChatNotificationKind kind) const;
    void notifyUsers(const std::set<std::string>& userIds, ChatNotificationKind kind) const;
    std::set<std::string> usersWithService(ServiceType service) const;
    std::set<std::string> relatedUsers(const std::string& userId) const;
};
