#pragma once

#include "group_policy.h"

class WeChatGroupPolicyZjx final : public GroupPolicyZjx {
public:
    const char* name() const override;
    std::wstring description() const override;
    JoinRulesZjx joinRules(const std::string& mode) const override;
    InviteAction invitation(GroupRole actor, const std::string& mode,
                            bool needsConfirmation) const override;
    bool canKick(GroupRole actor, GroupRole target) const override;
    bool supportsAdmins() const override;
    bool supportsSubgroups() const override;
    bool configurable() const override;
};
