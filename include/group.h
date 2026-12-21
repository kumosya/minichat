#pragma once

#include "core.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "group_policy.h"

// 群资料卡显示
class GroupCardDialogZjx {
public:
    GroupCardDialogZjx(HINSTANCE instance, HWND parent, SocialPlatformZjx& platform);
    bool show(ServiceType service, const std::string& groupId);

private:
    HINSTANCE instance_;
    HWND parent_;
    SocialPlatformZjx& platform_;
};

// 群管理显示
class GroupManagementDialogZjx {
public:
    GroupManagementDialogZjx(HINSTANCE instance, HWND parent, SocialPlatformZjx& platform);
    bool show(ServiceType service, const std::string& groupId);

private:
    HINSTANCE instance_;
    HWND parent_;
    SocialPlatformZjx& platform_;
};
