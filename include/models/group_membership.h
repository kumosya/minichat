#pragma once

#include "model_types.h"

/* 用户与群之间的关系，用户主 ID 由保存该记录的文件路径确定。
 * service 和 groupId 定位群，role 保存角色，joinedTimestamp 为新成员未读统计提供起点。
 * 群切换服务时可以改定位字段，同时保留角色与加入时间。
 */
class GroupMembershipZjx {
public:
    GroupMembershipZjx() = default;
    GroupMembershipZjx(ServiceType service, std::string groupId, GroupRole role,
                       std::int64_t joinedTimestamp)
        : service_(service), groupId_(std::move(groupId)), role_(role),
          joinedTimestamp_(joinedTimestamp) {}
    ServiceType service() const noexcept { return service_; }
    const std::string& groupId() const noexcept { return groupId_; }
    GroupRole role() const noexcept { return role_; }
    std::int64_t joinedTimestamp() const noexcept { return joinedTimestamp_; }
    void setService(ServiceType value) noexcept { service_ = value; }
    void setGroupId(std::string value) { groupId_ = std::move(value); }
    void setRole(GroupRole value) noexcept { role_ = value; }

private:
    ServiceType service_ = ServiceType::QQ;
    std::string groupId_;
    GroupRole role_ = GroupRole::Member;
    std::int64_t joinedTimestamp_ = 0;
};
