#pragma once

#include "models/model_types.h"

// 第一项也是发布时的默认可见范围。作者本人始终可读，其他读者由具体服务判断。
class FeedPolicyZjx {
public:
    virtual ~FeedPolicyZjx() = default;
    virtual const std::vector<PostVisibility>& choices() const = 0;
    virtual bool canRead(PostVisibility visibility, bool isFriend) const = 0;
    PostVisibility defaultVisibility() const { return choices().front(); }
};

const FeedPolicyZjx& feedPolicy(ServiceType service);
