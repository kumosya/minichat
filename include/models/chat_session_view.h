#pragma once

#include "model_types.h"
#include "chat_session.h"

class ChatSessionViewZjx {
public:
    ChatSessionViewZjx() = default;
    ChatSessionViewZjx(ChatSessionZjx session, std::string displayName,
                       std::string parentGroupId, std::size_t unreadCount)
        : session_(std::move(session)), displayName_(std::move(displayName)),
          parentGroupId_(std::move(parentGroupId)), unreadCount_(unreadCount) {}
    const ChatSessionZjx& session() const noexcept { return session_; }
    const std::string& displayName() const noexcept { return displayName_; }
    const std::string& parentGroupId() const noexcept { return parentGroupId_; }
    std::size_t unreadCount() const noexcept { return unreadCount_; }
    void setSession(ChatSessionZjx value) { session_ = std::move(value); }
    void setDisplayName(std::string value) { displayName_ = std::move(value); }
    void setParentGroupId(std::string value) { parentGroupId_ = std::move(value); }
    void addUnreadCount(std::size_t value = 1) noexcept { unreadCount_ += value; }
    void setSessionLastActivity(std::int64_t value) noexcept {
        session_.setLastActivity(value);
    }

private:
    ChatSessionZjx session_;
    std::string displayName_;
    std::string parentGroupId_;
    std::size_t unreadCount_ = 0;
};
