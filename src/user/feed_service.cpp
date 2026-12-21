#include "feed_service.h"
#include "chat.h"

#include <algorithm>

using RecordsZjx::currentTimestamp;
using RecordsZjx::uniqueRecordId;

namespace {
std::string socialReadKey(ServiceType service, const std::string& source) {
    return ServiceDirectoryZjx::name(service) + "|" + source;
}
}

// 列表和点赞、评论、转发使用同一判断。动态可见范围改变后，已打开的窗口也要重新检查。
bool FeedServiceZjx::canRead(const SocialPostZjx& post) const {
    const auto* user = state_.currentUser();
    if (!user || !user->hasAccount(post.service())) return false;
    const auto& author = post.authorUserId();
    if (author == user->id()) return true;
    if (!state_.findUser(author) || contacts_.isBlacklisted(author)) return false;
    const auto blocked = state_.storage.loadBlacklist(author);
    if (std::find(blocked.begin(), blocked.end(), user->id()) != blocked.end()) return false;
    return feedPolicy(post.service()).canRead(post.visibility(), contacts_.isFriend(post.service(), author));
}

void FeedServiceZjx::notifyReaders(ServiceType service) const {
    auto recipients = state_.usersWithService(service);
    recipients.erase(state_.currentUser()->id());
    state_.notifyUsers(recipients, ChatNotificationKind::All);
}

// 按服务、可见范围、好友和黑名单筛选动态，并补充点赞及评论信息。
std::vector<SocialPostViewZjx> FeedServiceZjx::socialFeed(ServiceType service) const {
    std::vector<SocialPostViewZjx> result;
    const auto* user = state_.currentUser();
    if (!user || !user->hasAccount(service)) return result;
    const auto posts = state_.storage.loadSocialPosts();
    const auto likes = state_.storage.loadSocialLikes();
    const auto comments = state_.storage.loadSocialComments();
    // 同一作者和可见范围共用一次权限查询。每次刷新列表时重新判断。
    std::map<std::pair<std::string, PostVisibility>, bool> readable;
    for (const auto& post : posts) {
        if (post.service() != service) continue;
        auto [entry, inserted] = readable.try_emplace({post.authorUserId(), post.visibility()}, false);
        if (inserted) entry->second = canRead(post);
        if (!entry->second) continue;
        const auto* author = state_.findUser(post.authorUserId());
        if (!author) continue;
        SocialPostViewZjx view;
        view.setPost(post);
        view.setAuthorNickname(author->nickname());
        for (const auto& like : likes) {
            if (like.first != post.id()) continue;
            view.recordLike();
            if (like.second == user->id()) view.setLikedByCurrentUser(true);
        }
        for (const auto& comment : comments) {
            if (comment.postId() == post.id()) view.addComment(comment);
        }
        result.push_back(std::move(view));
    }
    std::sort(result.begin(), result.end(), [](const auto& left, const auto& right) {
        if (left.post().timestamp() != right.post().timestamp()) {
            return left.post().timestamp() > right.post().timestamp();
        }
        return left.post().id() > right.post().id();
    });
    return result;
}

std::vector<UserZjx> FeedServiceZjx::followedUsers(ServiceType service) const {
    std::vector<UserZjx> result;
    const auto* user = state_.currentUser();
    if (!user || service != ServiceType::Weibo) return result;
    for (const auto& id : state_.storage.loadFollowing(user->id())) {
        const auto* followed = state_.findUser(id);
        if (followed && followed->hasAccount(ServiceType::Weibo) && !contacts_.isBlacklisted(id)) {
            result.push_back(*followed);
        }
    }
    return result;
}

std::vector<UserZjx> FeedServiceZjx::followers(ServiceType service) const {
    std::vector<UserZjx> result;
    const auto* user = state_.currentUser();
    if (!user || service != ServiceType::Weibo) return result;
    for (const auto& candidate : state_.users) {
        if (candidate.id() == user->id() || !candidate.hasAccount(ServiceType::Weibo)) continue;
        const auto following = state_.storage.loadFollowing(candidate.id());
        if (std::find(following.begin(), following.end(), user->id()) != following.end() &&
            !contacts_.isBlacklisted(candidate.id())) {
            result.push_back(candidate);
        }
    }
    return result;
}

bool FeedServiceZjx::isFollowing(const std::string& userId) const {
    const auto* user = state_.currentUser();
    if (!user) return false;
    const auto ids = state_.storage.loadFollowing(user->id());
    return std::find(ids.begin(), ids.end(), userId) != ids.end();
}

bool FeedServiceZjx::isFollowedBy(const std::string& userId) const {
    const auto* user = state_.currentUser();
    if (!user || !state_.findUser(userId)) return false;
    const auto ids = state_.storage.loadFollowing(userId);
    return std::find(ids.begin(), ids.end(), user->id()) != ids.end();
}

OperationResultZjx FeedServiceZjx::setFollowing(const std::string& userId,
                                                bool following) {
    const auto* user = state_.currentUser();
    const auto* target = state_.findUser(userId);
    if (!user || !user->hasAccount(ServiceType::Weibo) || !target || !target->hasAccount(ServiceType::Weibo)) {
        return {false, "微博账号不存在"};
    }
    if (user->id() == userId) return {false, "不能关注自己"};
    const auto targetBlacklist = state_.storage.loadBlacklist(userId);
    if (contacts_.isBlacklisted(userId) ||
        std::find(targetBlacklist.begin(), targetBlacklist.end(), user->id()) !=
            targetBlacklist.end()) {
        return {false, "黑名单用户之间不能关注"};
    }
    auto ids = state_.storage.loadFollowing(user->id());
    const auto found = std::find(ids.begin(), ids.end(), userId);
    if (following && found == ids.end()) ids.push_back(userId);
    if (!following && found != ids.end()) ids.erase(found);
    state_.storage.saveFollowing(user->id(), ids);
    state_.notifyUser(userId, ChatNotificationKind::All);
    return {true, following ? "关注成功" : "已取消关注"};
}

std::map<std::string, std::size_t> FeedServiceZjx::socialUnreadCounts(
    ServiceType service) const {
    std::map<std::string, std::size_t> result;
    const auto* user = state_.currentUser();
    if (!user || service != ServiceType::Weibo) return result;
    const auto readState = state_.storage.loadSocialReadState(user->id());
    const auto followed = state_.storage.loadFollowing(user->id());
    const std::set<std::string> followedIds(followed.begin(), followed.end());
    const auto feed = socialFeed(service);
    std::size_t total = 0;
    for (const auto& view : feed) {
        if (followedIds.count(view.post().authorUserId())) {
            const auto key = socialReadKey(service, "post|" + view.post().id());
            if (!readState.count(key)) {
                ++result[view.post().authorUserId()];
                ++total;
            }
        }
        if (view.post().authorUserId() == user->id()) {
            for (const auto& comment : view.comments()) {
                const auto key = socialReadKey(service, "comment|" + comment.id());
                if (comment.authorUserId() != user->id() && !readState.count(key)) ++total;
            }
        }
    }
    result[""] = total;
    return result;
}

void FeedServiceZjx::markSocialFeedRead(ServiceType service,
                                        const std::string& authorUserId) {
    const auto* user = state_.currentUser();
    if (!user || service != ServiceType::Weibo) return;
    auto state = state_.storage.loadSocialReadState(user->id());
    const auto feed = socialFeed(service);
    const auto followed = state_.storage.loadFollowing(user->id());
    const std::set<std::string> followedIds(followed.begin(), followed.end());
    for (const auto& view : feed) {
        if (!authorUserId.empty()) {
            if (view.post().authorUserId() == authorUserId) {
                state[socialReadKey(service, "post|" + view.post().id())] = 1;
            }
            continue;
        }
        if (followedIds.count(view.post().authorUserId())) {
            state[socialReadKey(service, "post|" + view.post().id())] = 1;
        }
        if (view.post().authorUserId() == user->id()) {
            for (const auto& comment : view.comments()) {
                if (comment.authorUserId() != user->id()) {
                    state[socialReadKey(service, "comment|" + comment.id())] = 1;
                }
            }
        }
    }
    state_.storage.saveSocialReadState(user->id(), state);
}

OperationResultZjx FeedServiceZjx::createPost(
    ServiceType service, const std::string& content, const std::string& imagePath,
    PostVisibility visibility) {
    const auto* user = state_.currentUser();
    if (!user || !user->hasAccount(service)) return {false, "请先开通当前服务"};
    if (content.empty() && imagePath.empty()) return {false, "动态内容不能为空"};
    auto posts = state_.storage.loadSocialPosts();
    posts.emplace_back(uniqueRecordId("post", user->id()), service, user->id(),
                       currentTimestamp(), content, imagePath, visibility, std::string{});
    state_.storage.saveSocialPosts(posts);
    notifyReaders(service);
    return {true, "发布成功"};
}

OperationResultZjx FeedServiceZjx::updatePost(
    const std::string& postId, const std::string& content,
    const std::string& imagePath, PostVisibility visibility) {
    const auto* user = state_.currentUser();
    if (!user) return {false, "请先登录"};
    if (content.empty() && imagePath.empty()) return {false, "动态内容不能为空"};
    auto posts = state_.storage.loadSocialPosts();
    const auto found = std::find_if(posts.begin(), posts.end(), [&](const auto& post) {
        return post.id() == postId;
    });
    if (found == posts.end()) return {false, "动态不存在"};
    if (found->authorUserId() != user->id()) return {false, "只能编辑自己的动态"};
    found->setContent(content);
    found->setImagePath(imagePath);
    found->setVisibility(visibility);
    state_.storage.saveSocialPosts(posts);
    notifyReaders(found->service());
    return {true, "动态已更新"};
}

OperationResultZjx FeedServiceZjx::deletePost(const std::string& postId) {
    const auto* user = state_.currentUser();
    if (!user) return {false, "请先登录"};
    auto posts = state_.storage.loadSocialPosts();
    const auto found = std::find_if(posts.begin(), posts.end(), [&](const auto& post) {
        return post.id() == postId;
    });
    if (found == posts.end()) return {false, "动态不存在"};
    if (found->authorUserId() != user->id()) return {false, "只能删除自己的动态"};
    const ServiceType service = found->service();
    posts.erase(found);
    state_.storage.saveSocialPosts(posts);
    auto likes = state_.storage.loadSocialLikes();
    likes.erase(std::remove_if(likes.begin(), likes.end(), [&](const auto& like) {
        return like.first == postId;
    }), likes.end());
    state_.storage.saveSocialLikes(likes);
    auto comments = state_.storage.loadSocialComments();
    comments.erase(std::remove_if(comments.begin(), comments.end(), [&](const auto& comment) {
        return comment.postId() == postId;
    }), comments.end());
    state_.storage.saveSocialComments(comments);
    notifyReaders(service);
    return {true, "动态已删除"};
}

OperationResultZjx FeedServiceZjx::togglePostLike(const std::string& postId) {
    const auto* user = state_.currentUser();
    if (!user) return {false, "请先登录"};
    const auto posts = state_.storage.loadSocialPosts();
    const auto post = std::find_if(posts.begin(), posts.end(), [&](const auto& post) {
            return post.id() == postId;
        });
    if (post == posts.end() || !canRead(*post)) return {false, "动态不存在或不可见"};
    auto likes = state_.storage.loadSocialLikes();
    const auto found = std::find(likes.begin(), likes.end(),
                                 std::make_pair(postId, user->id()));
    const bool removing = found != likes.end();
    if (removing) likes.erase(found);
    else likes.push_back({postId, user->id()});
    state_.storage.saveSocialLikes(likes);
    notifyReaders(post->service());
    return {true, removing ? "已取消点赞" : "已点赞"};
}

OperationResultZjx FeedServiceZjx::addPostComment(
    const std::string& postId, const std::string& content) {
    const auto* user = state_.currentUser();
    if (!user) return {false, "请先登录"};
    if (content.empty()) return {false, "评论不能为空"};
    const auto posts = state_.storage.loadSocialPosts();
    const auto post = std::find_if(posts.begin(), posts.end(), [&](const auto& post) {
            return post.id() == postId;
        });
    if (post == posts.end() || !canRead(*post)) return {false, "动态不存在或不可见"};
    auto comments = state_.storage.loadSocialComments();
    comments.emplace_back(uniqueRecordId("comment", user->id()), postId, user->id(),
                          currentTimestamp(), content);
    state_.storage.saveSocialComments(comments);
    notifyReaders(post->service());
    return {true, "评论成功"};
}

OperationResultZjx FeedServiceZjx::repost(
    const std::string& postId, const std::string& content, PostVisibility visibility) {
    const auto* user = state_.currentUser();
    if (!user) return {false, "请先登录"};
    auto posts = state_.storage.loadSocialPosts();
    const auto original = std::find_if(posts.begin(), posts.end(), [&](const auto& post) {
        return post.id() == postId;
    });
    if (original == posts.end() || !canRead(*original)) return {false, "原动态不存在或不可见"};
    // 追加动态可能引发 vector 扩容，扩容后原来的迭代器失效。
    const auto service = original->service();
    posts.emplace_back(uniqueRecordId("post", user->id()), service, user->id(),
                       currentTimestamp(), content, original->imagePath(), visibility,
                       original->id());
    state_.storage.saveSocialPosts(posts);
    notifyReaders(service);
    return {true, "转发成功"};
}
