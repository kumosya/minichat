#pragma once

#include "model_types.h"

class SocialCommentZjx {
public:
    SocialCommentZjx() = default;
    SocialCommentZjx(std::string id, std::string postId, std::string authorUserId,
                     std::int64_t timestamp, std::string content)
        : id_(std::move(id)), postId_(std::move(postId)),
          authorUserId_(std::move(authorUserId)), timestamp_(timestamp),
          content_(std::move(content)) {}

    const std::string& id() const noexcept { return id_; }
    const std::string& postId() const noexcept { return postId_; }
    const std::string& authorUserId() const noexcept { return authorUserId_; }
    std::int64_t timestamp() const noexcept { return timestamp_; }
    const std::string& content() const noexcept { return content_; }

private:
    std::string id_;
    std::string postId_;
    std::string authorUserId_;
    std::int64_t timestamp_ = 0;
    std::string content_;
};
