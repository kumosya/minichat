#pragma once

#include "model_types.h"

/* 群对象
 * service + id 共同确定群身份，群规则根据 service 选择，切换服务时随之切换。
 * parentGroupId 为空表示父群，填写群号表示该记录是对应父群下的讨论组。
 */
class GroupInfoZjx {
public:
    GroupInfoZjx() = default;
    GroupInfoZjx(std::string id, ServiceType service, std::string name,
                 std::string ownerUserId,
                 std::string parentGroupId = {}, std::string joinMode = "direct",
                 std::string inviteMode = "free", std::string joinQuestion = {},
                 std::string joinAnswer = {})
        : id_(std::move(id)), service_(service), name_(std::move(name)),
          ownerUserId_(std::move(ownerUserId)),
          parentGroupId_(std::move(parentGroupId)), joinMode_(std::move(joinMode)),
          inviteMode_(std::move(inviteMode)), joinQuestion_(std::move(joinQuestion)),
          joinAnswer_(std::move(joinAnswer)) {}
    const std::string& id() const noexcept { return id_; }
    ServiceType service() const noexcept { return service_; }
    const std::string& name() const noexcept { return name_; }
    const std::string& ownerUserId() const noexcept { return ownerUserId_; }
    const std::string& parentGroupId() const noexcept { return parentGroupId_; }
    const std::string& joinMode() const noexcept { return joinMode_; }
    const std::string& inviteMode() const noexcept { return inviteMode_; }
    const std::string& joinQuestion() const noexcept { return joinQuestion_; }
    const std::string& joinAnswer() const noexcept { return joinAnswer_; }

    void setId(std::string value) { id_ = std::move(value); }
    void setService(ServiceType value) noexcept { service_ = value; }
    void setName(std::string value) { name_ = std::move(value); }
    void setOwnerUserId(std::string value) { ownerUserId_ = std::move(value); }
    void setParentGroupId(std::string value) { parentGroupId_ = std::move(value); }
    void setJoinMode(std::string value) { joinMode_ = std::move(value); }
    void setInviteMode(std::string value) { inviteMode_ = std::move(value); }
    void setJoinQuestion(std::string value) { joinQuestion_ = std::move(value); }
    void setJoinAnswer(std::string value) { joinAnswer_ = std::move(value); }
    void setAccessRules(std::string joinMode, std::string inviteMode,
                        std::string question, std::string answer) {
        joinMode_ = std::move(joinMode);
        inviteMode_ = std::move(inviteMode);
        joinQuestion_ = std::move(question);
        joinAnswer_ = std::move(answer);
    }
    bool matches(ServiceType service, const std::string& id) const noexcept {
        return service_ == service && id_ == id;
    }
    bool isSubgroup() const noexcept { return !parentGroupId_.empty(); }

private:
    std::string id_;
    ServiceType service_ = ServiceType::QQ;
    std::string name_;
    std::string ownerUserId_;
    std::string parentGroupId_;
    std::string joinMode_ = "direct";
    std::string inviteMode_ = "free";
    std::string joinQuestion_;
    std::string joinAnswer_;
};
