#pragma once

#include "chat.h"
#include "window_text.h"
#include "core.h"

#include <commctrl.h>
#include <windows.h>

#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace AvatarDialogZjx {
bool choose(HINSTANCE instance, HWND parent, const std::string& current,
            std::string& selected);
bool show(HINSTANCE instance, HWND parent, const std::string& avatarPath,
          bool allowModify, std::string& modifiedAvatar);
}

namespace TextInputDialogZjx {
bool show(HINSTANCE instance, HWND parent, const std::wstring& title,
          const std::wstring& label, std::string& value);
}

namespace ProfileDialogZjx {
bool show(HINSTANCE instance, HWND parent, const UserZjx& current,
          std::string& nickname, std::int64_t& birthTimestamp,
          std::string& location);
}

namespace PasswordDialogZjx {
bool show(HINSTANCE instance, HWND parent,
          std::string& currentPassword, std::string& newPassword);
}

namespace OpenServiceDialogZjx {
bool show(HINSTANCE instance, HWND parent, const UserZjx& current,
          ServiceType& service, std::string& accountId);
}

namespace ServiceSelectionDialogZjx {
bool show(HINSTANCE instance, HWND parent, const std::wstring& title,
          const std::vector<ServiceType>& services, ServiceType& selected);
}

namespace PostEditorDialogZjx {
bool show(HINSTANCE instance, HWND parent, ServiceType service,
          const SocialPostZjx* existing, bool allowImage, std::string& content,
          std::string& imagePath, PostVisibility& visibility);
}

namespace WeiboUserSearchDialogZjx {
bool show(HINSTANCE instance, HWND parent, SocialPlatformZjx& platform,
          std::string& selectedUserId);
}

enum class WeiboRelationActionZjx {
    None,
    ViewProfile,
    PrivateChat
};

namespace WeiboRelationsDialogZjx {
WeiboRelationActionZjx show(HINSTANCE instance, HWND parent,
                            SocialPlatformZjx& platform, bool followers,
                            std::string& selectedUserId);
}

namespace app_internal {

enum ControlId {
    IdLogin = 100,
    IdOpenRegistration,
    IdCompleteRegistration,
    IdRegisterAvatar,
    IdBackToLogin,
    IdCurrentService,
    IdOpenService,
    IdLogout,
    IdDashboardTabs,
    IdFriendRequests,
    IdJoinGroup,
    IdCreateGroup,
    IdContactSearch,
    IdContactsTree,
    IdContactPrimary,
    IdContactSecondary,
    IdContactTertiary,
    IdChatSearch,
    IdChatList,
    IdChatManage,
    IdChatEmoji,
    IdChatSend,
    IdFeedSearch,
    IdFeedSearchButton,
    IdFeedPublish,
    IdFeedFindUser,
    IdFeedList,
    IdProfileEdit,
    IdProfileAvatar,
    IdProfilePassword,
    IdProfileFollowing,
    IdProfileFollowers,
    IdProfileInvitePermission,
    IdProfileDelete
};

enum ContextId {
    IdContextProfile = 1000,
    IdContextClear,
    IdContextBlacklist,
    IdContextHide,
    IdContextCopyName,
    IdContextCopyId,
    IdContextGroupInfo,
    IdContextGroupManage,
    IdContextSwitchPolicy,
    IdContextCreateDiscussion,
    IdContextLeave,
    IdContextDissolve,
    IdContextDeleteMessage,
    IdContextCopyMessage,
    IdContextQuoteMessage,
    IdContextPrivateChat,
    IdContextCopyAvatar,
    IdContextViewAvatar,
    IdContextMention,
    IdContextFollow,
    IdContextAddFriend,
    IdContextEditPost,
    IdContextDeletePost,
    IdContextKickMember,
    IdContextPromoteMember,
    IdContextDemoteMember
};

inline void fillServices(HWND combo) {
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    for (const auto service : ServiceDirectoryZjx::availableServices()) {
        const std::wstring display = ServiceDirectoryZjx::displayName(service);
        const auto index = SendMessageW(combo, CB_ADDSTRING, 0,
                                        reinterpret_cast<LPARAM>(display.c_str()));
        SendMessageW(combo, CB_SETITEMDATA, index, static_cast<LPARAM>(service));
    }
    SendMessageW(combo, CB_SETCURSEL, 0, 0);
}

inline bool sameChat(const ChatSessionViewZjx& view, ServiceType service, bool group,
                     const std::string& targetId) {
    return view.session().matches(service, group, targetId);
}

inline void copyToClipboard(HWND owner, const std::wstring& value) {
    if (!OpenClipboard(owner)) return;
    EmptyClipboard();
    const SIZE_T bytes = (value.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (memory) {
        void* target = GlobalLock(memory);
        if (target) {
            std::memcpy(target, value.c_str(), bytes);
            GlobalUnlock(memory);
            if (!SetClipboardData(CF_UNICODETEXT, memory)) GlobalFree(memory);
        } else {
            GlobalFree(memory);
        }
    }
    CloseClipboard();
}

}  // namespace app_internal

class AppWindowZjx {
public:
    AppWindowZjx(HINSTANCE instance, SocialPlatformZjx& platform);
    int run(int showCommand);

private:
    enum class Page { Login, Register, Dashboard };
    enum class DashboardSection { Chat, Contacts, Feed, Profile };

    struct LayoutItemZjx {
        HWND control;
        int x;
        int y;
        int width;
        int height;
    };

    struct ContactEntryZjx {
        ServiceType service = ServiceType::QQ;
        bool group = false;
        std::string targetId;
    };

    struct SearchEntryZjx {
        bool user = false;
        UserSearchResultZjx userResult;
        ChatSessionViewZjx chatResult;
    };

    HINSTANCE instance_;
    SocialPlatformZjx& platform_;
    HWND window_ = nullptr;
    UINT dpi_ = 96;
    HFONT titleFont_ = nullptr;
    HFONT uiFont_ = nullptr;
    HWND loginTitle_ = nullptr;
    HWND registerTitle_ = nullptr;
    Page page_ = Page::Login;
    std::vector<LayoutItemZjx> layouts_;
    std::vector<HWND> loginControls_;
    std::vector<HWND> registerControls_;
    std::vector<HWND> dashboardControls_;
    std::vector<HWND> contactsControls_;
    std::vector<HWND> chatControls_;
    std::vector<HWND> feedControls_;
    std::vector<HWND> profileControls_;
    std::vector<ContactEntryZjx> visibleContacts_;
    std::vector<ChatSessionViewZjx> visibleChatSessions_;
    std::vector<SearchEntryZjx> visibleSearchResults_;
    std::vector<SearchEntryZjx> visibleContactSearchResults_;
    std::vector<FriendRequestZjx> visibleRequests_;
    std::vector<std::pair<UserZjx, GroupRole>> visibleChatMembers_;
    std::vector<ChatMessageZjx> visibleChatMessages_;
    std::vector<RenderedMessageRangeZjx> visibleMessageRanges_;
    std::vector<SocialPostViewZjx> visiblePosts_;
    std::vector<RenderedMessageRangeZjx> visiblePostRanges_;
    std::vector<UserZjx> visibleFollowedUsers_;
    std::optional<ChatSessionViewZjx> currentChat_;
    std::unique_ptr<ChatNotificationServerZjx> notificationServer_;
    std::unordered_map<HWND, std::wstring> inputHints_;
    std::size_t lastRequestCount_ = 0;
    int dashboardTabIndex_ = 0;
    DashboardSection dashboardSection_ = DashboardSection::Chat;
    std::vector<DashboardSection> dashboardTabOrder_;
    bool updatingSearch_ = false;
    std::string feedSearchQuery_;
    std::string feedFilterUserId_;
    std::string registrationAvatar_ = "default:1";
    std::wstring profileServiceTipText_;
    HIMAGELIST contactImageList_ = nullptr;
    HBITMAP profileAvatarBitmap_ = nullptr;
    HWND emojiPopup_ = nullptr;
    bool emojiPopupVisible_ = false;

    HWND loginService_ = nullptr;
    HWND loginId_ = nullptr;
    HWND loginPassword_ = nullptr;
    HWND registerService_ = nullptr;
    HWND registerPassword_ = nullptr;
    HWND registerNickname_ = nullptr;
    HWND registerBirth_ = nullptr;
    HWND registerLocation_ = nullptr;
    HWND registerAvatarButton_ = nullptr;
    HWND userSummary_ = nullptr;
    HWND activeSummary_ = nullptr;
    HWND currentService_ = nullptr;
    HWND dashboardTabs_ = nullptr;
    HWND requestButton_ = nullptr;
    HWND contactSearch_ = nullptr;
    HWND contactsTree_ = nullptr;
    HWND createGroupButton_ = nullptr;
    HWND contactTitle_ = nullptr;
    HWND contactLabels_ = nullptr;
    HWND contactDetails_ = nullptr;
    HWND contactPrimaryButton_ = nullptr;
    HWND contactSecondaryButton_ = nullptr;
    HWND contactTertiaryButton_ = nullptr;
    HWND chatSearch_ = nullptr;
    HWND chatList_ = nullptr;
    HWND chatTitle_ = nullptr;
    HWND chatManageButton_ = nullptr;
    HWND chatMemberTitle_ = nullptr;
    HWND chatMemberList_ = nullptr;
    HWND chatLog_ = nullptr;
    HWND chatMessage_ = nullptr;
    HWND chatEmojiButton_ = nullptr;
    HWND chatSendButton_ = nullptr;
    HWND feedSearch_ = nullptr;
    HWND feedSearchButton_ = nullptr;
    HWND feedPublishButton_ = nullptr;
    HWND feedFindUserButton_ = nullptr;
    HWND feedList_ = nullptr;
    HWND feedDetails_ = nullptr;
    HWND profileLabels_ = nullptr;
    HWND profileDetails_ = nullptr;
    HWND profileServices_ = nullptr;
    HWND profileServiceTooltip_ = nullptr;
    HWND profileAvatar_ = nullptr;
    HWND profileEditButton_ = nullptr;
    HWND profileAvatarButton_ = nullptr;
    HWND profilePasswordButton_ = nullptr;
    HWND profileOpenServiceButton_ = nullptr;
    HWND profileFollowingButton_ = nullptr;
    HWND profileFollowersButton_ = nullptr;
    HWND profileInvitePermission_ = nullptr;
    HWND profileDeleteButton_ = nullptr;
    WNDPROC chatMessageOriginalProc_ = nullptr;

    static LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT handleMessage(UINT message, WPARAM wParam, LPARAM lParam);
    void createLoginPage();
    void createRegisterPage();
    void createDashboardPage();
    void showLoginPage();
    void showRegisterPage();
    void showDashboardPage();
    void showDashboardTab(int index);
    void configureDashboardTabs(ServiceType service, bool selectDefault);
    void refreshCurrentServices(ServiceType preferred);
    int dashboardIndex(DashboardSection section) const;
    void onCommand(int id);
    void completeRegistration();
    void login();
    void refreshDashboard();
    void refreshContacts();
    void refreshContactSearch();
    void activateContactSearchResult();
    void refreshContactDetails();
    void refreshChatSearch();
    void activateSearchResult();
    void showFriendCard(const std::string& userId, ServiceType service);
    void refreshFriendRequests(bool notify);
    void showFriendRequests();
    void refreshChatSessions(bool preserveSelection = true);
    void selectChatSession();
    void refreshCurrentChat();
    void refreshChatMembers();
    void activateChat(ServiceType service, bool group, const std::string& targetId);
    void sendChatMessage(const std::string& content);
    void showMessageContextMenu(POINT screenPoint);
    void showChatMemberContextMenu(POINT screenPoint);
    void toggleEmojiPopup();
    void closeEmojiPopup();
    void insertEmoji(std::size_t index);
    void showAvatarMenu(const std::string& userId, POINT screenPoint);
    void showAvatar(const std::string& userId);
    void showContactContextMenu(POINT screenPoint);
    void showChatContextMenu(POINT screenPoint);
    void showGroupContextMenu(ServiceType service, const std::string& groupId,
                              POINT screenPoint, bool fromChatList);
    void showFriendContextMenu(ServiceType service, const std::string& userId,
                               POINT screenPoint, bool fromChatList);
    void showGroupManagement(ServiceType service, const std::string& groupId);
    void refreshFeed();
    void refreshFeedList();
    void layoutFeedPanel();
    void refreshPostDetails();
    void handleFeedLink(const std::wstring& link);
    void findWeiboUser();
    void editOrPublishPost(const SocialPostZjx* existing = nullptr);
    void showPostAuthorMenu(POINT screenPoint);
    void showFeedUserContextMenu(std::size_t userIndex, POINT screenPoint);
    void showWeiboRelations(bool followers);
    void drawChatMemberItem(const DRAWITEMSTRUCT& item);
    void refreshProfile();
    void chooseRegistrationAvatar();
    void chooseProfileAvatar();
    void editProfile();
    void changePassword();
    void deleteAccount();
    std::optional<ContactEntryZjx> selectedContact() const;
    std::optional<ChatSessionViewZjx> selectedChatSession() const;
    static ServiceType selectedService(HWND combo);
    std::string text(HWND control) const;
    void setText(HWND control, const std::wstring& value) const;
    void setInputHint(HWND control, const std::wstring& hint);
    void handleInputHint(HWND control, int notification);
    HWND addControl(std::vector<HWND>& pageControls, DWORD exStyle, const wchar_t* type,
                    const wchar_t* caption, DWORD style, int x, int y, int width, int height,
                    int id = 0);
    void createFonts();
    void applyLayout();
    int scaled(int value) const;
    void showResult(const OperationResultZjx& result, bool refresh = true);
    static LRESULT CALLBACK chatMessageProc(HWND window, UINT message,
                                            WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK emojiPopupProc(HWND window, UINT message,
                                           WPARAM wParam, LPARAM lParam);
};
