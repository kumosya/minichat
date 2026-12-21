#pragma once

#include "group_service.h"

class ChatServiceZjx {
public:
    explicit ChatServiceZjx(const PlatformStateZjx& state,
                            const ContactServiceZjx& contacts,
                            const GroupServiceZjx& groups)
        : state_(state), contacts_(contacts), groups_(groups) {}

    std::vector<ChatMessageZjx> messages(ServiceType service, bool group,
                                         const std::string& targetId) const;
    OperationResultZjx sendPrivateMessage(
        ServiceType service, const std::string& friendUserId, const std::string& content,
        const std::string& kind = "text", bool temporary = false);
    OperationResultZjx clearMessages(ServiceType service, bool group, const std::string& targetId);
    OperationResultZjx deleteMessage(ServiceType service, bool group,
                                     const std::string& targetId,
                                     const std::string& messageId);
    std::vector<ChatSessionViewZjx> chatSessions() const;
    std::vector<ChatSessionViewZjx> searchChatTargets(const std::string& query) const;
    void activateChat(ServiceType service, bool group, const std::string& id) {
        updateSession(service, group, id, SessionAction::Open);
    }
    void hideChat(ServiceType service, bool group, const std::string& id) {
        updateSession(service, group, id, SessionAction::Hide);
    }
    void markChatRead(ServiceType service, bool group, const std::string& id) {
        updateSession(service, group, id, SessionAction::Read);
    }
    OperationResultZjx sendGroupMessage(
        ServiceType service, const std::string& groupId, const std::string& content,
        const std::string& kind = "text");

private:
    enum class SessionAction { Open, Hide, Read, Clear };
    void updateSession(ServiceType service, bool group, const std::string& id, SessionAction action);
    const PlatformStateZjx& state_;
    const ContactServiceZjx& contacts_;
    const GroupServiceZjx& groups_;
    std::int64_t latestActivity(const std::string& userId, ServiceType service,
                                bool group, const std::string& targetId) const;
    static std::string messageKey(ServiceType service, bool group,
                                  const std::string& targetId,
                                  const std::string& messageId);
};
