#include "wechat_policy.h"

const char* WeChatGroupPolicyZjx::name() const { return "WeChat"; }
std::wstring WeChatGroupPolicyZjx::description() const {
    return L"微信模式：仅推荐加入、仅群主管理、无讨论组";
}

// 切换到微信后，原 QQ 群保存的答题和审批设置暂时停用，邀请交给本人确认。
JoinRulesZjx WeChatGroupPolicyZjx::joinRules(const std::string&) const {
    return {false, false, false, false};
}

InviteAction WeChatGroupPolicyZjx::invitation(GroupRole, const std::string&, bool) const {
    return InviteAction::ConfirmByFriend;
}

bool WeChatGroupPolicyZjx::configurable() const { return false; }

/* 微信模式中由群主执行移出成员操作，目标需要是其他成员。
 * 模式切换时保留的管理员角色仍可留在数据里，但当前管理资格由这里的策略判断。
 * supportsAdmins 和 supportsSubgroups 分别返回当前策略是否提供管理员和讨论组能力。
 */
bool WeChatGroupPolicyZjx::canKick(GroupRole actor, GroupRole target) const {
    return actor == GroupRole::Owner && target != GroupRole::Owner;
}
bool WeChatGroupPolicyZjx::supportsAdmins() const { return false; }
bool WeChatGroupPolicyZjx::supportsSubgroups() const { return false; }
