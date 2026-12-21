#include "core.h"
#include "chat.h"
#include "friend.h"
#include "group.h"
#include "user.h"
#include "window.h"

#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cctype>
#include <ctime>
#include <sstream>
#include <unordered_map>

using namespace app_internal;

// 微博显示左侧关注列表；空间和朋友圈把主要区域留给动态正文。
void AppWindowZjx::layoutFeedPanel() {
    const bool visible = page_ == Page::Dashboard &&
                         dashboardSection_ == DashboardSection::Feed;
    const bool weibo = selectedService(currentService_) == ServiceType::Weibo;
    MoveWindow(feedDetails_, scaled(weibo ? 295 : 40), scaled(215),
               scaled(weibo ? 755 : 1010), scaled(440), TRUE);
    ShowWindow(feedList_, visible && weibo ? SW_SHOW : SW_HIDE);
    ShowWindow(feedFindUserButton_, visible && weibo ? SW_SHOW : SW_HIDE);
}

// 加载当前服务的动态；微博同时刷新关注用户和已读状态。
void AppWindowZjx::refreshFeed() {
    if (!platform_.isLoggedIn()) return;
    const ServiceType service = selectedService(currentService_);
    if (service == ServiceType::Weibo) {
        visibleFollowedUsers_ = platform_.feed.followedUsers(service);
        platform_.feed.markSocialFeedRead(service);
        refreshFeedList();
    } else {
        feedFilterUserId_.clear();
    }
    refreshPostDetails();
}

// 更新微博左侧的关注用户，并在昵称前显示新动态数量。
void AppWindowZjx::refreshFeedList() {
    if (selectedService(currentService_) != ServiceType::Weibo) return;
    const auto unread = platform_.feed.socialUnreadCounts(ServiceType::Weibo);
    SendMessageW(feedList_, LB_RESETCONTENT, 0, 0);
    const auto unreadPrefix = [&](const std::string& userId) {
        const auto found = unread.find(userId);
        return found != unread.end() && found->second > 0
            ? L"（" + std::to_wstring(found->second) + L"）"
            : std::wstring{};
    };
    std::wstring allLabel = unreadPrefix("") + L"全部动态";
    SendMessageW(feedList_, LB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(allLabel.c_str()));
    int restore = feedFilterUserId_.empty() ? 0 : -1;
    for (std::size_t index = 0; index < visibleFollowedUsers_.size(); ++index) {
        const auto& user = visibleFollowedUsers_[index];
        const std::wstring label = unreadPrefix(user.id()) + wide(user.nickname());
        SendMessageW(feedList_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        if (user.id() == feedFilterUserId_) restore = static_cast<int>(index + 1);
    }
    if (restore < 0) {
        feedFilterUserId_.clear();
        restore = 0;
    }
    SendMessageW(feedList_, LB_SETCURSEL, restore, 0);
}

/* 读取当前服务动态，再按关注用户选择和搜索关键词筛选需要显示的内容。
 * allPosts 保留完整可见集合，既用于构造作者索引，也用于查找转发引用的原动态。
 * 每条动态转换为 ChatMessageZjx，补充作者、图片、可见范围、点赞数量和评论。
 * 渲染结果保存字符范围，后续右键和“查看原动态”可以准确定位对应内容。
 */
void AppWindowZjx::refreshPostDetails() {
    const ServiceType service = selectedService(currentService_);
    if (service == ServiceType::Weibo) {
        const auto selection = SendMessageW(feedList_, LB_GETCURSEL, 0, 0);
        if (selection <= 0) feedFilterUserId_.clear();
        else if (static_cast<std::size_t>(selection - 1) < visibleFollowedUsers_.size()) {
            feedFilterUserId_ = visibleFollowedUsers_[static_cast<std::size_t>(selection - 1)].id();
        }
    }
    const auto allPosts = platform_.feed.socialFeed(service);
    visiblePosts_ = allPosts;
    if (!feedFilterUserId_.empty()) {
        visiblePosts_.erase(std::remove_if(visiblePosts_.begin(), visiblePosts_.end(),
            [&](const auto& view) { return view.post().authorUserId() != feedFilterUserId_; }),
            visiblePosts_.end());
    }
    if (!feedSearchQuery_.empty()) {
        std::string needle = feedSearchQuery_;
        std::transform(needle.begin(), needle.end(), needle.begin(), [](unsigned char ch) {
            return static_cast<char>(std::tolower(ch));
        });
        visiblePosts_.erase(std::remove_if(visiblePosts_.begin(), visiblePosts_.end(),
            [&](const auto& view) {
                std::string candidate = view.authorNickname() + "\n" + view.post().content();
                std::transform(candidate.begin(), candidate.end(), candidate.begin(),
                    [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                return candidate.find(needle) == std::string::npos;
            }), visiblePosts_.end());
    }
    // 将动态整理成渲染器使用的消息结构，复用文字、头像和图片的显示逻辑。
    std::vector<ChatMessageZjx> display;
    std::unordered_map<std::string, const SocialPostViewZjx*> postsById;
    for (const auto& post : allPosts) postsById[post.post().id()] = &post;
    for (const auto& view : visiblePosts_) {
        const auto author = platform_.userProfile(view.post().authorUserId());
        ChatMessageZjx message;
        message.setTimestamp(view.post().timestamp());
        message.setSenderUserId(view.post().authorUserId());
        message.setSenderDisplay(view.authorNickname());
        message.setAvatarPath(author ? author->avatarPath() : "default:1");
        message.setId(view.post().id());
        message.setKind("post");
        message.setAttachmentPath(view.post().imagePath());
        std::string content = view.post().content();
        if (view.post().isRepost()) {
            content = "[转发]" +
                (content.empty() ? std::string{} : " " + content);
            const auto original = postsById.find(view.post().originalPostId());
            if (original == postsById.end()) {
                content += "\n\n原动态：动态已删除";
                message.setAttachmentPath({});
            } else {
                const auto& originalView = *original->second;
                content += "\n\n原动态（" + originalView.authorNickname() + "）：";
                if (!originalView.post().content().empty()) {
                    content += originalView.post().content();
                } else if (originalView.post().hasImage()) {
                    content += "[图片]";
                }
            }
            content += "\naction://original/" + view.post().originalPostId();
        }
        const std::string visibility = view.post().visibility() == PostVisibility::Private
            ? "仅自己" : (service == ServiceType::Weibo &&
                           view.post().visibility() == PostVisibility::Public ? "公开" : "好友可见");
        content += "\n\n可见范围：" + visibility + "  点赞：" +
                           std::to_string(view.likeCount());
        for (const auto& comment : view.comments()) {
            std::string nickname = comment.authorUserId();
            if (const auto commentAuthor = platform_.userProfile(comment.authorUserId())) {
                nickname = commentAuthor->nickname();
            }
            content += "\n" + nickname + "：" + comment.content();
        }
        message.setContent(std::move(content));
        display.push_back(std::move(message));
    }
    const auto* user = platform_.currentUser();
    visiblePostRanges_ = RichMessageRendererZjx::render(
        feedDetails_, display, user ? user->id() : std::string{});
    if (service == ServiceType::Weibo) {
        platform_.feed.markSocialFeedRead(service, feedFilterUserId_);
        refreshFeedList();
    }
}

/* 发布与编辑共用一个入口，existing 指向已有动态时使用编辑模式。
 * 编辑窗口负责采集正文、图片和可见范围，平台接口负责保存及权限检查。
 * QQ、微信的默认范围是好友可见，微博默认公开；保存成功后重新读取动态列表。
 */
void AppWindowZjx::editOrPublishPost(const SocialPostZjx* existing) {
    const ServiceType service = selectedService(currentService_);
    std::string content;
    std::string imagePath;
    auto visibility = feedPolicy(service).defaultVisibility();
    if (!PostEditorDialogZjx::show(instance_, window_, service, existing, true,
                                   content, imagePath, visibility)) return;
    const auto result = existing
        ? platform_.feed.updatePost(existing->id(), content, imagePath, visibility)
        : platform_.feed.createPost(service, content, imagePath, visibility);
    showResult(result, false);
    if (!result.first) return;
    refreshFeed();
}

/* 处理渲染器生成的 action://操作/动态ID 链接。
 * 先拆出操作名和动态 ID，original 定位原动态，like 切换点赞，comment 收集评论。
 * repost 打开转发编辑窗口并保存原动态引用，完成后刷新当前动态页。
 * 定位原文时清理搜索和作者筛选，再用渲染阶段记录的字符范围滚动到目标。
 */
void AppWindowZjx::handleFeedLink(const std::wstring& link) {
    const std::wstring prefix = L"action://";
    if (link.rfind(prefix, 0) != 0) return;
    const auto separator = link.find(L'/', prefix.size());
    if (separator == std::wstring::npos) return;
    const std::string action = utf8(link.substr(prefix.size(), separator - prefix.size()));
    const std::string postId = utf8(link.substr(separator + 1));
    if (action == "original") {
        const ServiceType service = selectedService(currentService_);
        const auto allPosts = platform_.feed.socialFeed(service);
        if (std::none_of(allPosts.begin(), allPosts.end(), [&](const auto& view) {
                return view.post().id() == postId;
            })) {
            MessageBoxW(window_, L"动态已删除。", L"查看原动态",
                        MB_OK | MB_ICONINFORMATION);
            return;
        }
        feedFilterUserId_.clear();
        feedSearchQuery_.clear();
        SetWindowTextW(feedSearch_, L"");
        if (service == ServiceType::Weibo) {
            SendMessageW(feedList_, LB_SETCURSEL, 0, 0);
        }
        refreshPostDetails();
        const auto original = std::find_if(visiblePosts_.begin(), visiblePosts_.end(),
            [&](const auto& view) { return view.post().id() == postId; });
        if (original != visiblePosts_.end()) {
            const auto index = static_cast<std::size_t>(original - visiblePosts_.begin());
            if (index < visiblePostRanges_.size()) {
                SendMessageW(feedDetails_, EM_SETSEL, visiblePostRanges_[index].start,
                             visiblePostRanges_[index].end);
                SendMessageW(feedDetails_, EM_SCROLLCARET, 0, 0);
                SetFocus(feedDetails_);
            }
        }
        return;
    }
    const auto post = std::find_if(visiblePosts_.begin(), visiblePosts_.end(),
        [&](const auto& view) { return view.post().id() == postId; });
    if (post == visiblePosts_.end()) return;
    if (action == "like") {
        const auto result = platform_.feed.togglePostLike(postId);
        if (!result.first) showResult(result, false);
    } else if (action == "comment") {
        std::string content;
        if (!TextInputDialogZjx::show(instance_, window_, L"发表评论", L"请输入评论内容", content)) return;
        const auto result = platform_.feed.addPostComment(postId, content);
        if (!result.first) showResult(result, false);
    } else if (action == "repost") {
        std::string content;
        const ServiceType service = selectedService(currentService_);
        std::string ignoredImage;
        auto visibility = feedPolicy(service).defaultVisibility();
        if (!PostEditorDialogZjx::show(instance_, window_, service, nullptr, false,
                                       content, ignoredImage, visibility)) return;
        const auto result = platform_.feed.repost(postId, content, visibility);
        if (!result.first) showResult(result, false);
    }
    refreshFeed();
}

// 查找微博用户，打开资料卡，并提供关注入口。
void AppWindowZjx::findWeiboUser() {
    std::string userId;
    if (!WeiboUserSearchDialogZjx::show(instance_, window_, platform_, userId)) return;
    showFriendCard(userId, ServiceType::Weibo);
    if (!platform_.feed.isFollowing(userId) && !platform_.contacts.isBlacklisted(userId) &&
        MessageBoxW(window_, L"是否关注该微博用户？", L"查找用户",
                    MB_YESNO | MB_ICONQUESTION) == IDYES) {
        showResult(platform_.feed.setFollowing(userId, true), false);
    }
    refreshFeed();
}

// 处理关注列表的右键操作，包括私聊、取消关注、加好友和拉黑。
void AppWindowZjx::showFeedUserContextMenu(std::size_t userIndex, POINT screenPoint) {
    if (userIndex >= visibleFollowedUsers_.size()) return;
    const auto user = visibleFollowedUsers_[userIndex];
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IdContextProfile, L"查看资料");
    AppendMenuW(menu, MF_STRING, IdContextPrivateChat, L"私聊");
    AppendMenuW(menu, MF_STRING, IdContextFollow, L"取消关注");
    if (!platform_.contacts.isFriend(ServiceType::Weibo, user.id())) {
        AppendMenuW(menu, MF_STRING, IdContextAddFriend, L"添加好友");
    }
    AppendMenuW(menu, MF_STRING, IdContextBlacklist,
                platform_.contacts.isBlacklisted(user.id()) ? L"移出黑名单" : L"加入黑名单");
    const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY,
                                       screenPoint.x, screenPoint.y, 0, window_, nullptr);
    DestroyMenu(menu);
    if (command == IdContextProfile) showFriendCard(user.id(), ServiceType::Weibo);
    else if (command == IdContextPrivateChat) activateChat(ServiceType::Weibo, false, user.id());
    else if (command == IdContextFollow) {
        showResult(platform_.feed.setFollowing(user.id(), false), false);
        refreshFeed();
    } else if (command == IdContextAddFriend) {
        showResult(platform_.contacts.sendFriendRequest(ServiceType::Weibo, user.id(), ""), false);
    } else if (command == IdContextBlacklist) {
        const bool blocked = platform_.contacts.isBlacklisted(user.id());
        if (blocked || MessageBoxW(window_, L"拉黑后双方会自动取消关注，确定继续吗？",
                                    L"加入黑名单", MB_YESNO | MB_ICONWARNING) == IDYES) {
            showResult(platform_.contacts.setBlacklist(user.id(), !blocked), false);
            refreshFeed();
        }
    }
}

/* 动态正文的右键操作入口，先把屏幕坐标转换为富文本控件中的字符位置。
 * 用 visiblePostRanges_ 找到该字符所属动态，再读取作者与当前用户的关系。
 * 本人动态提供编辑和删除，其他作者提供私聊及微博关注入口；头像和资料入口共用。
 * 菜单执行后按操作结果刷新对应页面，保持列表和正文的数据一致。
 */
void AppWindowZjx::showPostAuthorMenu(POINT screenPoint) {
    POINT client = screenPoint;
    ScreenToClient(feedDetails_, &client);
    POINTL richPoint{client.x, client.y};
    const LONG character = static_cast<LONG>(SendMessageW(
        feedDetails_, EM_CHARFROMPOS, 0, reinterpret_cast<LPARAM>(&richPoint)));
    std::size_t index = visiblePostRanges_.size();
    for (std::size_t candidate = 0; candidate < visiblePostRanges_.size(); ++candidate) {
        if (character >= visiblePostRanges_[candidate].start &&
            character < visiblePostRanges_[candidate].end) {
            index = candidate;
            break;
        }
    }
    if (index >= visiblePosts_.size()) return;
    const auto& post = visiblePosts_[index];
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IdContextProfile, L"查看资料");
    AppendMenuW(menu, MF_STRING, IdContextViewAvatar, L"查看头像");
    AppendMenuW(menu, MF_STRING, IdContextCopyAvatar, L"复制头像");
    const auto* current = platform_.currentUser();
    if (current && current->id() == post.post().authorUserId()) {
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, IdContextEditPost, L"编辑动态");
        AppendMenuW(menu, MF_STRING, IdContextDeletePost, L"删除动态");
    } else {
        AppendMenuW(menu, MF_STRING, IdContextPrivateChat, L"私聊");
        if (post.post().service() == ServiceType::Weibo) {
            AppendMenuW(menu, MF_STRING, IdContextFollow,
                        platform_.feed.isFollowing(post.post().authorUserId()) ? L"取消关注" : L"关注");
        }
    }
    const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY,
                                       screenPoint.x, screenPoint.y, 0, window_, nullptr);
    DestroyMenu(menu);
    if (command == IdContextProfile) {
        showFriendCard(post.post().authorUserId(), post.post().service());
    } else if (command == IdContextPrivateChat) {
        activateChat(post.post().service(), false, post.post().authorUserId());
    } else if (command == IdContextViewAvatar) {
        showAvatar(post.post().authorUserId());
    } else if (command == IdContextCopyAvatar) {
        const auto author = platform_.userProfile(post.post().authorUserId());
        if (author) {
            HBITMAP bitmap = AvatarUtilsZjx::circularBitmap(author->avatarPath(),
                                                            wide(author->nickname()), scaled(220));
            AvatarUtilsZjx::copyBitmap(window_, bitmap);
            if (bitmap) DeleteObject(bitmap);
        }
    } else if (command == IdContextFollow) {
        showResult(platform_.feed.setFollowing(post.post().authorUserId(),
                                          !platform_.feed.isFollowing(post.post().authorUserId())), false);
        refreshFeed();
    } else if (command == IdContextEditPost) {
        editOrPublishPost(&post.post());
    } else if (command == IdContextDeletePost) {
        if (MessageBoxW(window_, L"确定删除这条动态吗？", L"删除动态",
                        MB_YESNO | MB_ICONWARNING) == IDYES) {
            showResult(platform_.feed.deletePost(post.post().id()), false);
            refreshFeed();
        }
    }
}
