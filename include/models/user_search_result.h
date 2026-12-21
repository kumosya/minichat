#pragma once

#include "model_types.h"
#include "user.h"

class UserSearchResultZjx {
public:
    UserSearchResultZjx() = default;
    UserSearchResultZjx(UserZjx user, ServiceType service, std::string serviceAccountId)
        : user_(std::move(user)), service_(service),
          serviceAccountId_(std::move(serviceAccountId)) {}
    const UserZjx& user() const noexcept { return user_; }
    ServiceType service() const noexcept { return service_; }
    const std::string& serviceAccountId() const noexcept { return serviceAccountId_; }

private:
    UserZjx user_;
    ServiceType service_ = ServiceType::QQ;
    std::string serviceAccountId_;
};
