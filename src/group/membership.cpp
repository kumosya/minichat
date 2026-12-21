#include "models/model_types.h"

std::string GroupRoleCatalogZjx::name(GroupRole role) {
    switch (role) {
        case GroupRole::Owner: return "Owner";
        case GroupRole::Admin: return "Admin";
        default: return "Member";
    }
}

bool GroupRoleCatalogZjx::parse(const std::string& value, GroupRole& role) {
    if (value == "Owner") role = GroupRole::Owner;
    else if (value == "Admin") role = GroupRole::Admin;
    else if (value == "Member") role = GroupRole::Member;
    else return false;
    return true;
}
