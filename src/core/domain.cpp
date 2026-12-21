// 验证消息相关

#include "models/model_types.h"

std::string VerificationTypeCatalogZjx::name(VerificationType type) {
    switch (type) {
        case VerificationType::Friend: return "friend";
        case VerificationType::GroupJoin: return "group_join";
        case VerificationType::GroupInvite: return "group_invite";
        case VerificationType::GroupInviteApproval: return "group_invite_approval";
    }
    return "friend";
}

bool VerificationTypeCatalogZjx::parse(const std::string& value, VerificationType& type) {
    if (value == "friend") type = VerificationType::Friend;
    else if (value == "group_join") type = VerificationType::GroupJoin;
    else if (value == "group_invite") type = VerificationType::GroupInvite;
    else if (value == "group_invite_approval") type = VerificationType::GroupInviteApproval;
    else return false;
    return true;
}
