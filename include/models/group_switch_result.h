#pragma once

#include "model_types.h"

// 切换群服务，成功时 groupId 是新群号，失败时 message 描述原因。
class GroupSwitchResultZjx {
public:
    GroupSwitchResultZjx() = default;
    GroupSwitchResultZjx(bool success, std::string message, ServiceType service,
                         std::string groupId)
        : success_(success), message_(std::move(message)), service_(service),
          groupId_(std::move(groupId)) {}
    bool success() const noexcept { return success_; }
    const std::string& message() const noexcept { return message_; }
    ServiceType service() const noexcept { return service_; }
    const std::string& groupId() const noexcept { return groupId_; }

private:
    bool success_ = false;
    std::string message_;
    ServiceType service_ = ServiceType::QQ;
    std::string groupId_;
};
