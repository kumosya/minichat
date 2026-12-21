#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using OperationResultZjx = std::pair<bool, std::string>;

enum class ServiceType {
    QQ,
    WeChat,
    Weibo,
    WeShop,
    WeSing,
    WeWalk,
    WeSmile
};

namespace ServiceDirectoryZjx {
std::string name(ServiceType service);
std::wstring displayName(ServiceType service);
bool parse(const std::string& value, ServiceType& service);
std::vector<ServiceType> availableServices();
}

// 验证消息分别发给好友、群管理者或受邀用户。
enum class VerificationType { Friend, GroupJoin, GroupInvite, GroupInviteApproval };

namespace VerificationTypeCatalogZjx {
std::string name(VerificationType type);
bool parse(const std::string& value, VerificationType& type);
}

enum class GroupRole { Member, Admin, Owner };

namespace GroupRoleCatalogZjx {
std::string name(GroupRole role);
bool parse(const std::string& value, GroupRole& role);
}

enum class PostVisibility {
    Public,
    Friends,
    Private
};

namespace PostVisibilityPolicyZjx {
std::string name(PostVisibility visibility);
bool parse(const std::string& value, PostVisibility& visibility);
}

namespace DateTimeZjx {
bool dateToTimestamp(int year, int month, int day, std::int64_t& timestamp);
std::wstring formatDate(std::int64_t timestamp);
std::wstring formatDateTime(std::int64_t timestamp);
}

namespace PasswordHashZjx {
std::string md5(const std::string& value);
bool matches(const std::string& value, const std::string& digest);
}
