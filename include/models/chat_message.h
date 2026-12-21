#pragma once

#include "model_types.h"

/* 一条消息的保存和显示数据，kind 用于选择正文的渲染方式。
 * id 标识具体消息，timestamp 和 senderUserId 描述发送时间与发送人。
 * senderDisplay、avatarPath 在读取时补充；attachmentPath 供动态图片展示复用。
 * delivered 记录本条消息是否按业务规则交给对方，读取流程据此筛选消息。
 */
class ChatMessageZjx {
public:
    ChatMessageZjx() = default;
    ChatMessageZjx(std::int64_t timestamp, std::string senderUserId,
                   std::string content, std::string kind = "text", bool delivered = true,
                   std::string id = {}, std::string senderDisplay = {},
                   std::string avatarPath = {}, std::string attachmentPath = {})
        : timestamp_(timestamp), senderUserId_(std::move(senderUserId)),
          content_(std::move(content)), kind_(std::move(kind)), delivered_(delivered),
          id_(std::move(id)), senderDisplay_(std::move(senderDisplay)),
          avatarPath_(std::move(avatarPath)), attachmentPath_(std::move(attachmentPath)) {}
    std::int64_t timestamp() const noexcept { return timestamp_; }
    const std::string& senderUserId() const noexcept { return senderUserId_; }
    const std::string& content() const noexcept { return content_; }
    const std::string& kind() const noexcept { return kind_; }
    bool delivered() const noexcept { return delivered_; }
    const std::string& id() const noexcept { return id_; }
    const std::string& senderDisplay() const noexcept { return senderDisplay_; }
    const std::string& avatarPath() const noexcept { return avatarPath_; }
    const std::string& attachmentPath() const noexcept { return attachmentPath_; }
    void setTimestamp(std::int64_t value) noexcept { timestamp_ = value; }
    void setContent(std::string value) { content_ = std::move(value); }
    void setKind(std::string value) { kind_ = std::move(value); }
    void setDelivered(bool value) noexcept { delivered_ = value; }
    void setId(std::string value) { id_ = std::move(value); }
    void setSenderDisplay(std::string value) { senderDisplay_ = std::move(value); }
    void setAvatarPath(std::string value) { avatarPath_ = std::move(value); }
    void setAttachmentPath(std::string value) { attachmentPath_ = std::move(value); }
    void setSenderUserId(std::string value) { senderUserId_ = std::move(value); }

private:
    std::int64_t timestamp_ = 0;
    std::string senderUserId_;
    std::string content_;
    std::string kind_ = "text";
    bool delivered_ = true;
    std::string id_;
    std::string senderDisplay_;
    std::string avatarPath_;
    std::string attachmentPath_;
};
