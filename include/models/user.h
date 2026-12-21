#pragma once

#include "model_types.h"

/* 平台用户的公共资料，一名用户只对应一个平台主 ID。
 * 各服务登录账号统一保存在 serviceIds，好友、群和消息关联时使用主 ID。
 * 资料对象负责保存数据，注册、修改和权限判断由 SocialPlatformZjx 完成。
 */
class UserZjx {
public:
    UserZjx() = default;
    UserZjx(std::string id, std::string nickname, std::int64_t birthTimestamp,
            std::int64_t registeredTimestamp, std::string location,
            std::string passwordMd5, std::string avatarPath = "default:1",
            bool requireGroupInviteValidation = false,
            std::map<ServiceType, std::string> serviceIds = {})
        : id_(std::move(id)), nickname_(std::move(nickname)),
          birthTimestamp_(birthTimestamp), registeredTimestamp_(registeredTimestamp),
          location_(std::move(location)), passwordMd5_(std::move(passwordMd5)),
          avatarPath_(std::move(avatarPath)),
          requireGroupInviteValidation_(requireGroupInviteValidation),
          serviceIds_(std::move(serviceIds)) {}

    const std::string& id() const noexcept { return id_; }
    const std::string& nickname() const noexcept { return nickname_; }
    std::int64_t birthTimestamp() const noexcept { return birthTimestamp_; }
    std::int64_t registeredTimestamp() const noexcept { return registeredTimestamp_; }
    const std::string& location() const noexcept { return location_; }
    const std::string& passwordMd5() const noexcept { return passwordMd5_; }
    const std::string& avatarPath() const noexcept { return avatarPath_; }
    bool requiresGroupInviteValidation() const noexcept { return requireGroupInviteValidation_; }
    const std::map<ServiceType, std::string>& serviceIds() const noexcept { return serviceIds_; }
    bool hasAccount(ServiceType service) const { return serviceIds_.count(service) != 0; }

    void setNickname(std::string value) { nickname_ = std::move(value); }
    void setBirthTimestamp(std::int64_t value) noexcept { birthTimestamp_ = value; }
    void setLocation(std::string value) { location_ = std::move(value); }
    void setPasswordMd5(std::string value) { passwordMd5_ = std::move(value); }
    void setAvatarPath(std::string value) { avatarPath_ = std::move(value); }
    void setRequireGroupInviteValidation(bool value) noexcept {
        requireGroupInviteValidation_ = value;
    }
    // QQ 与微博共享登录号；注册和开通新服务都从这里维护关联。
    void bindAccount(ServiceType service, const std::string& id) {
        if (service == ServiceType::QQ || service == ServiceType::Weibo) {
            serviceIds_[ServiceType::QQ] = serviceIds_[ServiceType::Weibo] = id;
        } else {
            serviceIds_[service] = id;
        }
    }

private:
    std::string id_;
    std::string nickname_;
    std::int64_t birthTimestamp_ = 0;
    std::int64_t registeredTimestamp_ = 0;
    std::string location_;
    std::string passwordMd5_;
    std::string avatarPath_ = "default:1";
    bool requireGroupInviteValidation_ = false;
    std::map<ServiceType, std::string> serviceIds_;
};
