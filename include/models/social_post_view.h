#pragma once

#include "model_types.h"
#include "social_post.h"
#include "social_comment.h"

class SocialPostViewZjx {
public:
    const SocialPostZjx& post() const noexcept { return post_; }
    const std::string& authorNickname() const noexcept { return authorNickname_; }
    bool likedByCurrentUser() const noexcept { return likedByCurrentUser_; }
    std::size_t likeCount() const noexcept { return likeCount_; }
    const std::vector<SocialCommentZjx>& comments() const noexcept { return comments_; }

    void setPost(SocialPostZjx value) { post_ = std::move(value); }
    void setAuthorNickname(std::string value) { authorNickname_ = std::move(value); }
    void setLikedByCurrentUser(bool value) noexcept { likedByCurrentUser_ = value; }
    void recordLike() noexcept { ++likeCount_; }
    void addComment(SocialCommentZjx value) { comments_.push_back(std::move(value)); }

private:
    SocialPostZjx post_;
    std::string authorNickname_;
    bool likedByCurrentUser_ = false;
    std::size_t likeCount_ = 0;
    std::vector<SocialCommentZjx> comments_;
};
