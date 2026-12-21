#pragma once

#include "core.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <string>
#include <vector>

namespace AvatarUtilsZjx {  // 头像
    std::vector<std::string> defaultAvatars();
    HBITMAP circularBitmap(const std::string& avatarPath,
                                  const std::wstring& fallbackText,
                                  int diameter, unsigned int frameIndex = 0);
    HBITMAP imageBitmap(const std::string& imagePath, int maxWidth, int maxHeight,
                               unsigned int frameIndex = 0);
    unsigned int frameCount(const std::string& avatarPath);
    bool copyBitmap(HWND owner, HBITMAP bitmap);
    bool saveBitmap(HBITMAP bitmap, const std::wstring& path);
};

class UserCardDialogZjx {
public:
    UserCardDialogZjx(HINSTANCE instance, HWND parent, SocialPlatformZjx& platform);
    bool show(const UserSearchResultZjx& result);

private:
    HINSTANCE instance_;
    HWND parent_;
    SocialPlatformZjx& platform_;
};
