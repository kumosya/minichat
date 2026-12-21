#pragma once

#include "contact_service.h"
#include "feed_policy.h"

class FeedServiceZjx {
public:
    explicit FeedServiceZjx(const PlatformStateZjx& state,
                            const ContactServiceZjx& contacts)
        : state_(state), contacts_(contacts) {}

    std::vector<SocialPostViewZjx> socialFeed(ServiceType service) const;
    OperationResultZjx createPost(ServiceType service,
                                  const std::string& content,
                                  const std::string& imagePath,
                                  PostVisibility visibility);
    OperationResultZjx updatePost(const std::string& postId,
                                  const std::string& content,
                                  const std::string& imagePath,
                                  PostVisibility visibility);
    OperationResultZjx deletePost(const std::string& postId);
    OperationResultZjx togglePostLike(const std::string& postId);
    OperationResultZjx addPostComment(const std::string& postId,
                                      const std::string& content);
    OperationResultZjx repost(const std::string& postId,
                              const std::string& content,
                              PostVisibility visibility);
    std::vector<UserZjx> followedUsers(ServiceType service) const;
    std::vector<UserZjx> followers(ServiceType service) const;
    bool isFollowing(const std::string& userId) const;
    bool isFollowedBy(const std::string& userId) const;
    OperationResultZjx setFollowing(const std::string& userId, bool following);
    std::map<std::string, std::size_t> socialUnreadCounts(ServiceType service) const;
    void markSocialFeedRead(ServiceType service, const std::string& authorUserId = {});

private:
    bool canRead(const SocialPostZjx& post) const;
    void notifyReaders(ServiceType service) const;
    const PlatformStateZjx& state_;
    const ContactServiceZjx& contacts_;
};
