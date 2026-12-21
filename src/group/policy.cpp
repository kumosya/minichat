#include "qq_policy.h"
#include "wechat_policy.h"

// 两套规则都没有每个群独享的数据。静态对象只构造一次，返回基类引用保留虚函数分派。
const GroupPolicyZjx& groupPolicy(ServiceType service) {
    static const QqGroupPolicyZjx qq;
    static const WeChatGroupPolicyZjx wechat;
    if (service == ServiceType::WeChat) return wechat;
    return qq;
}
