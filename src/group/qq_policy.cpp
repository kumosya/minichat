#include "qq_policy.h"

const char* QqGroupPolicyZjx::name() const { return "QQ"; }
std::wstring QqGroupPolicyZjx::description() const {
    return L"QQ模式：可申请、可设管理员、支持讨论组";
}

JoinRulesZjx QqGroupPolicyZjx::joinRules(const std::string& mode) const {
    // question_verify 由管理者查看回答，question_and_verify 还要先比对标准答案。
    const bool check = mode == "question" || mode == "question_and_verify";
    const bool review = mode == "apply" || mode == "question_verify" || mode == "question_and_verify";
    return {mode != "forbidden", check || mode == "question_verify", check, review};
}

InviteAction QqGroupPolicyZjx::invitation(GroupRole actor, const std::string& mode,
                                         bool needsConfirmation) const {
    if (!canManage(actor)) {
        if (mode == "forbidden") return InviteAction::Deny;
        if (mode == "verify") return InviteAction::ApproveByManager;
    }
    return needsConfirmation ? InviteAction::ConfirmByFriend : InviteAction::Join;
}

bool QqGroupPolicyZjx::configurable() const { return true; }

/* actor 是发起操作的角色，target 是准备移出的成员角色。
 * 群主可以管理管理员和普通成员，管理员只能管理普通成员，普通成员没有移出权限。
 * 两种可执行情况通过逻辑或组合，统一供群管理窗口和平台业务调用。
 */
bool QqGroupPolicyZjx::canKick(GroupRole actor, GroupRole target) const {
    return (actor == GroupRole::Owner && target != GroupRole::Owner) ||
           (actor == GroupRole::Admin && target == GroupRole::Member);
}
bool QqGroupPolicyZjx::supportsAdmins() const { return true; }
bool QqGroupPolicyZjx::supportsSubgroups() const { return true; }
