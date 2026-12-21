#pragma once

#include "model_types.h"

/* 统一保存验证消息，type 决定这条记录具体属于哪一种业务。
 * fromUserId 是发起者；群事项另外保存 groupId 和实际准备入群的 targetUserId。
 * createdTimestamp 参与事项定位，处理后从接收人的待办文件中清理对应记录。
 */
class FriendRequestZjx {
public:
    FriendRequestZjx() = default;
    FriendRequestZjx(VerificationType type, ServiceType service, std::string fromUserId,
                     std::string remark, std::int64_t createdTimestamp,
                     std::string groupId = {}, std::string targetUserId = {})
        : type_(type), service_(service), fromUserId_(std::move(fromUserId)),
          remark_(std::move(remark)), createdTimestamp_(createdTimestamp),
          groupId_(std::move(groupId)), targetUserId_(std::move(targetUserId)) {}
    VerificationType type() const noexcept { return type_; }
    ServiceType service() const noexcept { return service_; }
    const std::string& fromUserId() const noexcept { return fromUserId_; }
    const std::string& remark() const noexcept { return remark_; }
    std::int64_t createdTimestamp() const noexcept { return createdTimestamp_; }
    const std::string& groupId() const noexcept { return groupId_; }
    const std::string& targetUserId() const noexcept { return targetUserId_; }
    void setType(VerificationType value) noexcept { type_ = value; }

private:
    VerificationType type_ = VerificationType::Friend;
    ServiceType service_ = ServiceType::QQ;
    std::string fromUserId_;
    std::string remark_;
    std::int64_t createdTimestamp_ = 0;
    std::string groupId_;
    std::string targetUserId_;
};
