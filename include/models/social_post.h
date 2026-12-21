#pragma once

#include "model_types.h"

class SocialPostZjx {
public:
    SocialPostZjx() = default;
    SocialPostZjx(std::string id, ServiceType service, std::string authorUserId,
                  std::int64_t timestamp, std::string content, std::string imagePath,
                  PostVisibility visibility, std::string originalPostId)
        : id_(std::move(id)), service_(service), authorUserId_(std::move(authorUserId)),
          timestamp_(timestamp), content_(std::move(content)),
          imagePath_(std::move(imagePath)), visibility_(visibility),
          originalPostId_(std::move(originalPostId)) {}

    const std::string& id() const noexcept { return id_; }
    ServiceType service() const noexcept { return service_; }
    const std::string& authorUserId() const noexcept { return authorUserId_; }
    std::int64_t timestamp() const noexcept { return timestamp_; }
    const std::string& content() const noexcept { return content_; }
    const std::string& imagePath() const noexcept { return imagePath_; }
    PostVisibility visibility() const noexcept { return visibility_; }
    const std::string& originalPostId() const noexcept { return originalPostId_; }

    void setContent(std::string value) { content_ = std::move(value); }
    void setImagePath(std::string value) { imagePath_ = std::move(value); }
    void setVisibility(PostVisibility value) noexcept { visibility_ = value; }

    bool isRepost() const noexcept { return !originalPostId_.empty(); }
    bool hasImage() const noexcept { return !imagePath_.empty(); }

private:
    std::string id_;
    ServiceType service_ = ServiceType::QQ;
    std::string authorUserId_;
    std::int64_t timestamp_ = 0;
    std::string content_;
    std::string imagePath_;
    PostVisibility visibility_ = PostVisibility::Public;
    std::string originalPostId_;
};
