#include "feed_policy.h"

std::string PostVisibilityPolicyZjx::name(PostVisibility visibility) {
    switch (visibility) {
        case PostVisibility::Public: return "public";
        case PostVisibility::Friends: return "friends";
        case PostVisibility::Private: return "private";
    }
    return "public";
}

bool PostVisibilityPolicyZjx::parse(const std::string& value,
                                    PostVisibility& visibility) {
    if (value == "public") visibility = PostVisibility::Public;
    else if (value == "friends") visibility = PostVisibility::Friends;
    else if (value == "private") visibility = PostVisibility::Private;
    else return false;
    return true;
}

namespace {
class FriendsFeedZjx final : public FeedPolicyZjx {
public:
    const std::vector<PostVisibility>& choices() const override {
        static const std::vector<PostVisibility> options{PostVisibility::Friends, PostVisibility::Private};
        return options;
    }

    bool canRead(PostVisibility visibility, bool isFriend) const override {
        return isFriend && visibility != PostVisibility::Private;
    }
};

class WeiboFeedZjx final : public FeedPolicyZjx {
public:
    const std::vector<PostVisibility>& choices() const override {
        static const std::vector<PostVisibility> options{
            PostVisibility::Public, PostVisibility::Friends, PostVisibility::Private};
        return options;
    }

    bool canRead(PostVisibility visibility, bool isFriend) const override {
        return visibility == PostVisibility::Public ||
               (visibility == PostVisibility::Friends && isFriend);
    }
};
}

const FeedPolicyZjx& feedPolicy(ServiceType service) {
    static const FriendsFeedZjx friends;
    static const WeiboFeedZjx weibo;
    if (service == ServiceType::Weibo) return weibo;
    return friends;
}
