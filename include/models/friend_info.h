#pragma once

#include "model_types.h"

/* 当前用户视角下的一条好友关系，所属用户由好友文件所在路径确定。
 * 同一个人在 QQ 和微信中可以各有一条记录，备注也按对应服务保存。
 */
class FriendInfoZjx {
public:
    FriendInfoZjx() = default;
    FriendInfoZjx(ServiceType service, std::string friendUserId, std::string remark = {})
        : service_(service), friendUserId_(std::move(friendUserId)),
          remark_(std::move(remark)) {}
    ServiceType service() const noexcept { return service_; }
    const std::string& friendUserId() const noexcept { return friendUserId_; }
    const std::string& remark() const noexcept { return remark_; }
    void setRemark(std::string value) { remark_ = std::move(value); }

private:
    ServiceType service_ = ServiceType::QQ;
    std::string friendUserId_;
    std::string remark_;
};
