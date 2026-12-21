#pragma once

#include "core.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <string>
#include <vector>

// 好友申请功能
class FriendRequestDialogZjx {
public:
    FriendRequestDialogZjx(HINSTANCE instance, HWND parent, SocialPlatformZjx& platform);
    bool show();

private:
    HINSTANCE instance_;
    HWND parent_;
    SocialPlatformZjx& platform_;
};

namespace FriendSelectionDialogZjx {
bool show(HINSTANCE instance, HWND parent, SocialPlatformZjx& platform,
          ServiceType service, const std::string& groupId,
          std::vector<std::string>& selectedUserIds);
}
