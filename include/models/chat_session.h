#pragma once

#include "model_types.h"

/* 当前用户对某个会话的个人状态，和双方共享的消息正文分开保存。
 * group 区分私聊与群聊，targetId 在两种场景中分别代表好友主 ID 和群号。
 * 活动时间决定列表排序，已读时间决定新消息数量，本地清除时间决定历史显示边界。
 */
class ChatSessionZjx {
public:
    ChatSessionZjx() = default;
    ChatSessionZjx(ServiceType service, bool group, std::string targetId,
                   std::int64_t lastActivity = 0, std::int64_t lastSeen = 0,
                   std::int64_t clearedBefore = 0, bool hidden = false)
        : service_(service), group_(group), targetId_(std::move(targetId)),
          lastActivity_(lastActivity), lastSeen_(lastSeen), clearedBefore_(clearedBefore),
          hidden_(hidden) {}
    ServiceType service() const noexcept { return service_; }
    bool isGroup() const noexcept { return group_; }
    const std::string& targetId() const noexcept { return targetId_; }
    std::int64_t lastActivity() const noexcept { return lastActivity_; }
    std::int64_t lastSeen() const noexcept { return lastSeen_; }
    std::int64_t clearedBefore() const noexcept { return clearedBefore_; }
    bool isHidden() const noexcept { return hidden_; }
    void setService(ServiceType value) noexcept { service_ = value; }
    void setTargetId(std::string value) { targetId_ = std::move(value); }
    void setLastActivity(std::int64_t value) noexcept { lastActivity_ = value; }
    void setLastSeen(std::int64_t value) noexcept { lastSeen_ = value; }
    void setClearedBefore(std::int64_t value) noexcept { clearedBefore_ = value; }
    void setHidden(bool value) noexcept { hidden_ = value; }
    bool matches(ServiceType service, bool group, const std::string& targetId) const noexcept {
        return service_ == service && group_ == group && targetId_ == targetId;
    }

private:
    ServiceType service_ = ServiceType::QQ;
    bool group_ = false;
    std::string targetId_;
    std::int64_t lastActivity_ = 0;
    std::int64_t lastSeen_ = 0;
    std::int64_t clearedBefore_ = 0;
    bool hidden_ = false;
};
