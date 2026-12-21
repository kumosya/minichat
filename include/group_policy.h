#pragma once

#include "models/model_types.h"

// 申请入群时，问题、正确答案和管理员审批是三个独立条件。
// 搜索窗口按这份规则收集输入，群服务也按它检查，避免界面和后台各写一遍。
struct JoinRulesZjx {
    bool allowed = true;
    bool question = false;
    bool checkAnswer = false;
    bool approval = false;
};

enum class InviteAction { Deny, ApproveByManager, ConfirmByFriend, Join };

// 策略负责决定这次操作允许走哪条流程，成员和消息的读写由群服务处理。
class GroupPolicyZjx {
public:
    virtual ~GroupPolicyZjx() = default;
    virtual const char* name() const = 0;
    virtual std::wstring description() const = 0;
    virtual JoinRulesZjx joinRules(const std::string& mode) const = 0;
    virtual InviteAction invitation(GroupRole actor, const std::string& mode,
                                    bool needsConfirmation) const = 0;
    virtual bool canKick(GroupRole actor, GroupRole target) const = 0;
    virtual bool supportsAdmins() const = 0;
    virtual bool supportsSubgroups() const = 0;
    virtual bool configurable() const = 0;

    bool canManage(GroupRole role) const {
        return role == GroupRole::Owner || (role == GroupRole::Admin && supportsAdmins());
    }
};

const GroupPolicyZjx& groupPolicy(ServiceType service);
