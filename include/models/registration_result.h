#pragma once

#include "model_types.h"

class RegistrationResultZjx {
public:
    RegistrationResultZjx() = default;
    RegistrationResultZjx(bool success, std::string message, std::string accountId)
        : success_(success), message_(std::move(message)), accountId_(std::move(accountId)) {}
    bool success() const noexcept { return success_; }
    const std::string& message() const noexcept { return message_; }
    const std::string& accountId() const noexcept { return accountId_; }

private:
    bool success_ = false;
    std::string message_;
    std::string accountId_;
};
