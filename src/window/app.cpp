#include "core.h"
#include "chat.h"
#include "friend.h"
#include "group.h"
#include "user.h"
#include "window.h"
#include "modal.h"

#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <ctime>
#include <sstream>
#include <unordered_map>

using namespace app_internal;

namespace {
constexpr int IdEmojiBaseZjx = 3000;
constexpr const wchar_t* EmojiValuesZjx[] = {
    L"😀", L"😂", L"😊", L"😅", L"😭",
    L"😡", L"👍", L"👏", L"❤️", L"🎉"
};
constexpr std::size_t EmojiCountZjx =
    sizeof(EmojiValuesZjx) / sizeof(EmojiValuesZjx[0]);
}

/* 保存主窗口后续需要使用的两个对象。
 * instance 是 Windows 交给当前程序的实例句柄，用于注册窗口和创建控件。
 * platform 按引用保存，窗口中的登录、好友、群和消息操作都使用同一个平台对象。
 * 页面控件在 WM_CREATE 中统一创建，构造函数只建立这些成员之间的联系。
 */
AppWindowZjx::AppWindowZjx(HINSTANCE instance, SocialPlatformZjx& platform)
    : instance_(instance), platform_(platform) {}

/* 应用窗口的运行入口，showCommand 指定初次显示窗口的方式。
 * 先初始化控件和显示参数，再注册窗口类并创建主窗口。
 * 创建窗口期间，Windows 会同步调用 windowProc，完成对象关联和页面初始化。
 * 窗口显示后进入消息循环，持续处理点击、键盘输入和后台通知，退出时返回退出码。
 */
int AppWindowZjx::run(int showCommand) {    // 运行应用程序的主消息循环
    /* 初始化Windows控件 */

    if (!LoadLibraryW(L"Msftedit.dll")) return 1;  // 使用 RichEdit 5.0 控件
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES | ICC_DATE_CLASSES |
                                                       ICC_TAB_CLASSES | ICC_TREEVIEW_CLASSES};
    InitCommonControlsEx(&controls);    // 初始化常用控件库，以便使用各种 Windows 控件，如按钮、编辑框、列表框、树视图等。

    dpi_ = windowDpi(nullptr);

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.hInstance = instance_;
    // Windows 接收窗口事件后，通过这个函数指针回调程序中的 windowProc。
    windowClass.lpfnWndProc = windowProc;
    windowClass.lpszClassName = L"SocialPlatformWindow";    // 窗口类名，用于注册和创建窗口
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    windowClass.hbrBackground = CreateSolidBrush(RGB(246, 247, 249));
    if (!RegisterClassExW(&windowClass)) return 1;

    // 最后一个参数 this 会随 WM_NCCREATE 交给回调，用来关联窗口和当前对象。
    window_ = CreateWindowExW(0, windowClass.lpszClassName, L"腾x统一平台",
                              WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                              scaled(1120), scaled(760), nullptr, nullptr, instance_, this);
    if (!window_) return 2;
    ShowWindow(window_, showCommand);   // 显示窗口
    UpdateWindow(window_);

    /* 运行消息循环 */
    MSG message{};
    // 有消息时取出一条并处理；队列为空时等待，收到 WM_QUIT 时返回 0 并结束循环。
    BOOL status;
    while ((status = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        // 收集鼠标点击事件：
        // WM_LBUTTONDOWN：鼠标左键按下
        // WM_RBUTTONDOWN：鼠标右键按下
        // WM_MBUTTONDOWN：鼠标中键按下
        // WM_NCLBUTTONDOWN：鼠标左键按下（非客户区，即标题栏、边框等非窗口内容区域）
        // WM_NCRBUTTONDOWN：鼠标右键按下（非客户区）
        const bool mouseClick = message.message == WM_LBUTTONDOWN ||
                                message.message == WM_RBUTTONDOWN ||
                                message.message == WM_MBUTTONDOWN ||
                                message.message == WM_NCLBUTTONDOWN ||
                                message.message == WM_NCRBUTTONDOWN;

        // 如果表情弹出窗口可见，并且鼠标点击事件发生在窗口之外，则关闭表情弹出窗口。
        if (emojiPopupVisible_ && mouseClick && message.hwnd != chatEmojiButton_ &&
            message.hwnd != emojiPopup_ && !IsChild(emojiPopup_, message.hwnd)) {
            closeEmojiPopup();
        }
        // 转换键盘消息
        TranslateMessage(&message);
        // 分发消息到窗口过程函数进行处理
        DispatchMessageW(&message);
    }
    return status == -1 ? 3 : static_cast<int>(message.wParam);
}

/* Windows 窗口回调与 C++ 对象之间的连接入口。
 * window 标识消息所属窗口，message 表示事件种类，wParam 和 lParam 的含义随事件变化。
 * 创建窗口时，从 CREATESTRUCT 的 lpCreateParams 取回传入的 this，并保存到窗口用户数据。
 * 后续回调从 GWLP_USERDATA 取回对象，转交给成员函数 handleMessage 使用当前窗口的状态。
 */
LRESULT CALLBACK AppWindowZjx::windowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    AppWindowZjx* self = reinterpret_cast<AppWindowZjx*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        self = static_cast<AppWindowZjx*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    return self ? self->handleMessage(message, wParam, lParam)
                : DefWindowProcW(window, message, wParam, lParam);
}

/* 按消息类型组织主窗口的行为。
 * WM_COMMAND 主要接收按钮、输入框和列表通知；WM_NOTIFY 接收选项卡等控件的通知。
 * ChatNotificationMessage 由后台 TCP 接收线程投递，用于在主线程中更新界面。
 * 各分支处理完的消息直接返回；其余消息交给 DefWindowProcW 完成系统默认行为。
 */
LRESULT AppWindowZjx::handleMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        // 在窗口创建时，获取当前窗口的 DPI 设置，创建字体，初始化登录、注册和仪表板页面，并启动聊天通知服务器。
        case WM_CREATE:
            dpi_ = windowDpi(window_);
            createFonts();
            createLoginPage();
            createRegisterPage();
            createDashboardPage();
            try {
                notificationServer_ = std::make_unique<ChatNotificationServerZjx>(window_);
            } catch (const std::exception& error) {
                MessageBoxW(window_, wide(error.what()).c_str(), L"通知服务启动失败", MB_ICONERROR);
                return -1;
            }
            showLoginPage();
            return 0;
        // 处理命令消息，如按钮点击、组合框选择等，根据不同的控件 ID 执行相应的操作。
        case WM_COMMAND:
            // wParam 的低位保存控件编号，高位保存通知种类；lParam 通常是控件句柄。
            if (HIWORD(wParam) == EN_SETFOCUS || HIWORD(wParam) == EN_KILLFOCUS) {
                handleInputHint(reinterpret_cast<HWND>(lParam), HIWORD(wParam));
                return 0;
            }
            // 处理搜索框的实时搜索
            if (LOWORD(wParam) == IdChatSearch && HIWORD(wParam) == CBN_EDITCHANGE) {
                refreshChatSearch();
                return 0;
            }
            if (LOWORD(wParam) == IdChatSearch && HIWORD(wParam) == CBN_SELENDOK) {
                activateSearchResult();
                return 0;
            }
            if (LOWORD(wParam) == IdContactSearch && HIWORD(wParam) == CBN_EDITCHANGE) {
                refreshContactSearch();
                return 0;
            }
            if (LOWORD(wParam) == IdContactSearch && HIWORD(wParam) == CBN_SELENDOK) {
                activateContactSearchResult();
                return 0;
            }
            if (HIWORD(wParam) == BN_CLICKED || HIWORD(wParam) == CBN_SELCHANGE ||
                HIWORD(wParam) == LBN_SELCHANGE) {
                try {
                    onCommand(LOWORD(wParam));
                } catch (const std::exception& error) {
                    MessageBoxW(window_, wide(error.what()).c_str(), L"操作失败",
                                MB_OK | MB_ICONERROR);
                }
            }
            return 0;

        case WM_DRAWITEM: {
            const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (item && item->hwndItem == chatMemberList_) {
                drawChatMemberItem(*item);
                return TRUE;
            }
            break;
        }
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE && emojiPopupVisible_ &&
                reinterpret_cast<HWND>(lParam) != emojiPopup_) {
                closeEmojiPopup();
            }
            break;
        case WM_NOTIFY: {
            // NMHDR 是通用通知头，先查看来源控件，再按 code 判断具体事件。
            const auto* header = reinterpret_cast<NMHDR*>(lParam);
            if (header && header->idFrom == IdDashboardTabs && header->code == TCN_SELCHANGE) {
                showDashboardTab(static_cast<int>(SendMessageW(dashboardTabs_, TCM_GETCURSEL, 0, 0)));
            } else if (header && header->idFrom == IdContactsTree &&
                       header->code == TVN_SELCHANGEDW) {
                refreshContactDetails();
            } else if (header && (header->hwndFrom == chatLog_ || header->hwndFrom == feedDetails_) &&
                       header->code == EN_LINK) {
                const auto* link = reinterpret_cast<const ENLINK*>(lParam);
                if (link->msg == WM_LBUTTONUP) {
                    TEXTRANGEW range{};
                    wchar_t buffer[2048]{};
                    range.chrg = link->chrg;
                    range.lpstrText = buffer;
                    SendMessageW(header->hwndFrom, EM_GETTEXTRANGE, 0,
                                 reinterpret_cast<LPARAM>(&range));
                    if (header->hwndFrom == feedDetails_ &&
                        std::wstring(buffer).rfind(L"action://", 0) == 0) {
                        handleFeedLink(buffer);
                    } else {
                        ShellExecuteW(window_, L"open", buffer, nullptr, nullptr, SW_SHOWNORMAL);
                    }
                }
            }
            return 0;
        }
        case WM_CONTEXTMENU: {
            POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            const HWND source = reinterpret_cast<HWND>(wParam);
            if (source == contactsTree_) {
                if (point.x != -1 && point.y != -1) {
                    POINT client = point;
                    ScreenToClient(contactsTree_, &client);
                    TVHITTESTINFO hit{};
                    hit.pt = client;
                    if (TreeView_HitTest(contactsTree_, &hit)) TreeView_SelectItem(contactsTree_, hit.hItem);
                } else {
                    const auto item = TreeView_GetSelection(contactsTree_);
                    RECT rect{};
                    if (item && TreeView_GetItemRect(contactsTree_, item, &rect, TRUE)) {
                        point = {rect.left, rect.bottom};
                        ClientToScreen(contactsTree_, &point);
                    }
                }
                showContactContextMenu(point);
                return 0;
            }
            if (source == chatList_) {
                int selected = static_cast<int>(SendMessageW(chatList_, LB_GETCURSEL, 0, 0));
                if (point.x != -1 && point.y != -1) {
                    POINT client = point;
                    ScreenToClient(chatList_, &client);
                    const auto hit = SendMessageW(chatList_, LB_ITEMFROMPOINT, 0,
                                                  MAKELPARAM(client.x, client.y));
                    if (HIWORD(hit) == 0) {
                        selected = LOWORD(hit);
                        SendMessageW(chatList_, LB_SETCURSEL, selected, 0);
                        selectChatSession();
                    }
                } else if (selected >= 0) {
                    RECT rect{};
                    SendMessageW(chatList_, LB_GETITEMRECT, selected, reinterpret_cast<LPARAM>(&rect));
                    point = {rect.left, rect.bottom};
                    ClientToScreen(chatList_, &point);
                }
                if (selected >= 0) showChatContextMenu(point);
                return 0;
            }
            if (source == chatLog_) {
                showMessageContextMenu(point);
                return 0;
            }
            if (source == chatMemberList_) {
                if (point.x != -1 && point.y != -1) {
                    POINT client = point;
                    ScreenToClient(chatMemberList_, &client);
                    const auto hit = SendMessageW(chatMemberList_, LB_ITEMFROMPOINT, 0,
                                                  MAKELPARAM(client.x, client.y));
                    if (HIWORD(hit) == 0) SendMessageW(chatMemberList_, LB_SETCURSEL, LOWORD(hit), 0);
                }
                showChatMemberContextMenu(point);
                return 0;
            }
            if (source == profileAvatar_) {
                const auto* user = platform_.currentUser();
                if (user) showAvatarMenu(user->id(), point);
                return 0;
            }
            if (source == feedList_) {
                int selected = static_cast<int>(SendMessageW(feedList_, LB_GETCURSEL, 0, 0));
                if (point.x != -1 && point.y != -1) {
                    POINT client = point;
                    ScreenToClient(feedList_, &client);
                    const auto hit = SendMessageW(feedList_, LB_ITEMFROMPOINT, 0,
                                                  MAKELPARAM(client.x, client.y));
                    if (HIWORD(hit) == 0) {
                        selected = LOWORD(hit);
                        SendMessageW(feedList_, LB_SETCURSEL, selected, 0);
                        refreshPostDetails();
                    }
                }
                if (selected > 0) {
                    showFeedUserContextMenu(static_cast<std::size_t>(selected - 1), point);
                }
                return 0;
            }
            if (source == feedDetails_) {
                showPostAuthorMenu(point);
                return 0;
            }
            break;
        }
        case ChatNotificationMessage:
            // wParam 保存通知类型。只刷新受影响的数据，当前打开的聊天也同步更新。
            if (platform_.isLoggedIn()) {
                const auto kind = static_cast<ChatNotificationKind>(wParam);
                if (kind == ChatNotificationKind::FriendRequests ||
                    kind == ChatNotificationKind::All) {
                    refreshFriendRequests(true);
                }
                if (kind == ChatNotificationKind::Contacts ||
                    kind == ChatNotificationKind::All) {
                    refreshContacts();
                }
                if (kind == ChatNotificationKind::Messages ||
                    kind == ChatNotificationKind::Contacts ||
                    kind == ChatNotificationKind::All) {
                    refreshChatSessions(true);
                    refreshCurrentChat();
                }
                if (kind == ChatNotificationKind::All &&
                    dashboardSection_ == DashboardSection::Feed) {
                    refreshFeed();
                }
                if (kind == ChatNotificationKind::All &&
                    dashboardSection_ == DashboardSection::Profile) {
                    refreshProfile();
                }
            }
            return 0;
        case WM_DPICHANGED: {
            // 窗口移到缩放比例不同的屏幕时，重新创建字体并使用系统建议的窗口矩形。
            closeEmojiPopup();
            if (emojiPopup_) {
                DestroyWindow(emojiPopup_);
                emojiPopup_ = nullptr;
            }
            dpi_ = HIWORD(wParam);
            createFonts();
            applyLayout();
            const auto* suggested = reinterpret_cast<RECT*>(lParam);
            SetWindowPos(window_, nullptr, suggested->left, suggested->top,
                         suggested->right - suggested->left, suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            if (page_ == Page::Dashboard) refreshCurrentChat();
            return 0;
        }
        case WM_CTLCOLOREDIT: {
            const HWND control = reinterpret_cast<HWND>(lParam);
            const auto hint = inputHints_.find(control);
            SetTextColor(reinterpret_cast<HDC>(wParam),
                         hint != inputHints_.end() && text(control).empty()
                             ? RGB(110, 116, 124) : GetSysColor(COLOR_WINDOWTEXT));
            SetBkColor(reinterpret_cast<HDC>(wParam), GetSysColor(COLOR_WINDOW));
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        }
        case WM_GETMINMAXINFO:
            reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize = {scaled(1120), scaled(760)};
            return 0;
        case WM_DESTROY:
            closeEmojiPopup();
            if (emojiPopup_) DestroyWindow(emojiPopup_);
            platform_.logout();
            notificationServer_.reset();
            DeleteObject(titleFont_);
            DeleteObject(uiFont_);
            if (contactImageList_) ImageList_Destroy(contactImageList_);
            if (profileAvatarBitmap_) DeleteObject(profileAvatarBitmap_);
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(window_, message, wParam, lParam);
}

/* 布局中保存的坐标都以 96 DPI 为基准，实际创建控件时统一在这里换算。
 * 例如基准宽度 100 在 144 DPI 下得到 150 像素，对应 Windows 的 150% 缩放。
 * MulDiv 使用整数计算乘除，返回四舍五入后的像素值。
 */
int AppWindowZjx::scaled(int value) const { return MulDiv(value, static_cast<int>(dpi_), 96); }

/* 根据当前 DPI 创建正文和标题字体。
 * 字号以磅为单位，因此用 dpi / 72 换算成像素；负高度表示按字符高度指定大小。
 * 重建前释放原字体，再向已创建控件发送 WM_SETFONT；标题控件使用单独的大号字体。
 */
void AppWindowZjx::createFonts() {
    if (titleFont_) DeleteObject(titleFont_);
    if (uiFont_) DeleteObject(uiFont_);
    uiFont_ = CreateFontW(-MulDiv(12, static_cast<int>(dpi_), 72), 0, 0, 0, FW_NORMAL, FALSE,
                          FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    titleFont_ = CreateFontW(-MulDiv(22, static_cast<int>(dpi_), 72), 0, 0, 0, FW_BOLD, FALSE,
                             FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                             L"Microsoft YaHei UI");
    for (const auto& item : layouts_) {
        SendMessageW(item.control, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), TRUE);
    }
    if (loginTitle_) SendMessageW(loginTitle_, WM_SETFONT, reinterpret_cast<WPARAM>(titleFont_), TRUE);
    if (registerTitle_) SendMessageW(registerTitle_, WM_SETFONT, reinterpret_cast<WPARAM>(titleFont_), TRUE);
}

/* 按 layouts_ 中保存的基准尺寸重新摆放所有控件。
 * 每次都从原始坐标计算，连续切换屏幕时仍使用同一套布局依据。
 * 动态区另外计算宽度，群成员列表还需要同步更新每一行的高度。
 */
void AppWindowZjx::applyLayout() {
    for (const auto& item : layouts_) {
        MoveWindow(item.control, scaled(item.x), scaled(item.y), scaled(item.width),
                   scaled(item.height), TRUE);
        SendMessageW(item.control, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), TRUE);
    }
    if (feedDetails_) layoutFeedPanel();
    if (chatMemberList_) {
        SendMessageW(chatMemberList_, LB_SETITEMHEIGHT, 0, scaled(48));
    }
}

/* 创建一个属于主窗口的子控件，并返回它的 HWND 句柄。
 * type、caption、style 指定控件类别、文字和样式，id 用于之后识别点击来源。
 * pageControls 保存该页的控件，切换页面时统一显示或隐藏；layouts_ 保存缩放前的尺寸。
 * 调用处只需提供页面和基准坐标，字体设置与 DPI 换算统一在这里完成。
 */
HWND AppWindowZjx::addControl(std::vector<HWND>& pageControls, DWORD exStyle, const wchar_t* type,
                           const wchar_t* caption, DWORD style, int x, int y, int width, int height,
                           int id) {
    HWND control = CreateWindowExW(exStyle, type, caption, WS_CHILD | style, scaled(x), scaled(y),
                                   scaled(width), scaled(height), window_,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), TRUE);
    pageControls.push_back(control);
    layouts_.push_back({control, x, y, width, height});
    return control;
}

// 登录界面
void AppWindowZjx::createLoginPage() {
    loginTitle_ = addControl(loginControls_, 0, L"STATIC", L"统一社交平台", SS_CENTER,
                             310, 95, 500, 55);
    SendMessageW(loginTitle_, WM_SETFONT, reinterpret_cast<WPARAM>(titleFont_), TRUE);
    addControl(loginControls_, 0, L"STATIC", L"服务", SS_LEFT, 360, 205, 100, 30);
    loginService_ = addControl(loginControls_, 0, L"COMBOBOX", L"",
                               CBS_DROPDOWNLIST | WS_VSCROLL, 470, 198, 290, 240);
    fillServices(loginService_);
    addControl(loginControls_, 0, L"STATIC", L"账号", SS_LEFT, 360, 255, 100, 30);
    loginId_ = addControl(loginControls_, WS_EX_CLIENTEDGE, L"EDIT", L"", ES_AUTOHSCROLL,
                          470, 248, 290, 34);
    addControl(loginControls_, 0, L"STATIC", L"密码", SS_LEFT, 360, 305, 100, 30);
    loginPassword_ = addControl(loginControls_, WS_EX_CLIENTEDGE, L"EDIT", L"", ES_PASSWORD,
                                470, 298, 290, 34);
    addControl(loginControls_, 0, L"BUTTON", L"登录", BS_DEFPUSHBUTTON,
               415, 385, 135, 42, IdLogin);
    addControl(loginControls_, 0, L"BUTTON", L"注册", 0,
               570, 385, 135, 42, IdOpenRegistration);
}

// 注册界面
void AppWindowZjx::createRegisterPage() {
    registerTitle_ = addControl(registerControls_, 0, L"STATIC", L"注册新用户", SS_CENTER,
                                360, 45, 400, 50);
    SendMessageW(registerTitle_, WM_SETFONT, reinterpret_cast<WPARAM>(titleFont_), TRUE);
    addControl(registerControls_, 0, L"STATIC", L"服务", SS_LEFT, 330, 130, 110, 30);
    registerService_ = addControl(registerControls_, 0, L"COMBOBOX", L"",
                                  CBS_DROPDOWNLIST | WS_VSCROLL, 460, 123, 330, 240);
    fillServices(registerService_);
    addControl(registerControls_, 0, L"STATIC", L"密码", SS_LEFT, 330, 180, 110, 30);
    registerPassword_ = addControl(registerControls_, WS_EX_CLIENTEDGE, L"EDIT", L"", ES_PASSWORD,
                                   460, 173, 330, 34);
    addControl(registerControls_, 0, L"STATIC", L"昵称", SS_LEFT, 330, 230, 110, 30);
    registerNickname_ = addControl(registerControls_, WS_EX_CLIENTEDGE, L"EDIT", L"",
                                   ES_AUTOHSCROLL, 460, 223, 330, 34);
    addControl(registerControls_, 0, L"STATIC", L"出生日期", SS_LEFT, 330, 280, 110, 30);
    registerBirth_ = addControl(registerControls_, 0, DATETIMEPICK_CLASSW, L"",
                                DTS_SHORTDATEFORMAT, 460, 273, 330, 34);
    SYSTEMTIME initialDate{2000, 1, 0, 1, 0, 0, 0, 0};
    SendMessageW(registerBirth_, DTM_SETSYSTEMTIME, GDT_VALID,
                 reinterpret_cast<LPARAM>(&initialDate));
    addControl(registerControls_, 0, L"STATIC", L"所在地", SS_LEFT, 330, 330, 110, 30);
    registerLocation_ = addControl(registerControls_, WS_EX_CLIENTEDGE, L"EDIT", L"",
                                   ES_AUTOHSCROLL, 460, 323, 330, 34);
    registerAvatarButton_ = addControl(registerControls_, 0, L"BUTTON", L"设置头像", 0,
                                       460, 365, 150, 36, IdRegisterAvatar);
    addControl(registerControls_, 0, L"BUTTON", L"完成注册", BS_DEFPUSHBUTTON,
               415, 435, 135, 42, IdCompleteRegistration);
    addControl(registerControls_, 0, L"BUTTON", L"返回登录", 0,
               570, 435, 135, 42, IdBackToLogin);
}

// 本体界面
void AppWindowZjx::createDashboardPage() {
    userSummary_ = addControl(dashboardControls_, 0, L"STATIC", L"", SS_LEFT, 24, 12, 850, 28);
    activeSummary_ = addControl(dashboardControls_, 0, L"STATIC", L"", SS_LEFT, 24, 42, 850, 28);
    addControl(dashboardControls_, 0, L"STATIC", L"当前服务", SS_LEFT, 24, 79, 90, 28);
    currentService_ = addControl(dashboardControls_, 0, L"COMBOBOX", L"",
                                 CBS_DROPDOWNLIST | WS_VSCROLL, 118, 72, 145, 230,
                                 IdCurrentService);
    fillServices(currentService_);
    addControl(dashboardControls_, 0, L"BUTTON", L"退出登录", 0,
               965, 17, 120, 36, IdLogout);
    dashboardTabs_ = addControl(dashboardControls_, 0, WC_TABCONTROLW, L"", WS_CLIPSIBLINGS,
                                20, 118, 1065, 570, IdDashboardTabs);
    TCITEMW item{};
    item.mask = TCIF_TEXT;
    const wchar_t* names[] = {L"聊天", L"通讯录", L"空间", L"我"};
    for (int index = 0; index < 4; ++index) {
        item.pszText = const_cast<wchar_t*>(names[index]);
        SendMessageW(dashboardTabs_, TCM_INSERTITEMW, index, reinterpret_cast<LPARAM>(&item));
    }

    requestButton_ = addControl(contactsControls_, 0, L"BUTTON", L"验证消息", 0,
                                40, 160, 140, 38, IdFriendRequests);
    createGroupButton_ = addControl(contactsControls_, 0, L"BUTTON", L"创建群聊", 0,
                                    190, 160, 140, 38, IdCreateGroup);
    addControl(contactsControls_, 0, L"STATIC", L"添加好友 / 加入群聊：", 0,
               40, 207, 290, 38, IdJoinGroup);
    contactSearch_ = addControl(contactsControls_, 0, L"COMBOBOX", L"",
                                CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL,
                                40, 235, 290, 260, IdContactSearch);
    SendMessageW(contactSearch_, CB_SETCUEBANNER, 0,
                 reinterpret_cast<LPARAM>(L"搜索当前服务的用户或群聊"));
    contactsTree_ = addControl(contactsControls_, WS_EX_CLIENTEDGE, WC_TREEVIEWW, L"",
                               WS_VSCROLL | TVS_HASBUTTONS | TVS_HASLINES | TVS_LINESATROOT |
                                   TVS_SHOWSELALWAYS,
                               40, 285, 290, 350, IdContactsTree);
    contactTitle_ = addControl(contactsControls_, 0, L"STATIC", L"从左侧选择好友或群聊",
                               SS_LEFT, 370, 175, 660, 36);
    contactLabels_ = addControl(contactsControls_, 0, L"STATIC", L"",
                                SS_LEFT | SS_NOPREFIX, 370, 225, 135, 315);
    contactDetails_ = addControl(contactsControls_, 0, L"STATIC", L"",
                                 SS_LEFT | SS_NOPREFIX, 520, 225, 525, 315);
    contactPrimaryButton_ = addControl(contactsControls_, 0, L"BUTTON", L"", 0,
                                       430, 560, 150, 40, IdContactPrimary);
    contactSecondaryButton_ = addControl(contactsControls_, 0, L"BUTTON", L"", 0,
                                         630, 560, 150, 40, IdContactSecondary);
    contactTertiaryButton_ = addControl(contactsControls_, 0, L"BUTTON", L"", 0,
                                        830, 560, 150, 40, IdContactTertiary);

    chatSearch_ = addControl(chatControls_, 0, L"COMBOBOX", L"",
                             CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL,
                             40, 160, 270, 260, IdChatSearch);
    SendMessageW(chatSearch_, CB_SETCUEBANNER, 0,
                 reinterpret_cast<LPARAM>(L"搜索好友或群聊"));
    chatList_ = addControl(chatControls_, WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                           WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                           40, 210, 270, 445, IdChatList);
    chatTitle_ = addControl(chatControls_, 0, L"STATIC", L"选择一个会话开始聊天",
                            SS_LEFT, 335, 165, 570, 32);
    chatManageButton_ = addControl(chatControls_, 0, L"BUTTON", L"群管理", 0,
                                   945, 158, 105, 38, IdChatManage);
    chatLog_ = addControl(chatControls_, WS_EX_CLIENTEDGE, L"RICHEDIT50W", L"",
                          ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL,
                          335, 205, 715, 330);
    SendMessageW(chatLog_, EM_AUTOURLDETECT, TRUE, 0);
    SendMessageW(chatLog_, EM_SETEVENTMASK, 0, ENM_LINK);
    chatMemberTitle_ = addControl(chatControls_, 0, L"STATIC", L"群成员", SS_LEFT,
                                  850, 165, 90, 32);
    chatMemberList_ = addControl(chatControls_, WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                                 WS_VSCROLL | LBS_NOINTEGRALHEIGHT | LBS_NOTIFY |
                                     LBS_OWNERDRAWFIXED | LBS_HASSTRINGS,
                                 850, 205, 200, 330);
    SendMessageW(chatMemberList_, LB_SETITEMHEIGHT, 0, scaled(48));
    chatEmojiButton_ = addControl(chatControls_, 0, L"BUTTON", L"表情",
                                  BS_AUTOCHECKBOX | BS_PUSHLIKE,
                                  335, 545, 80, 34, IdChatEmoji);
    chatMessage_ = addControl(chatControls_, WS_EX_CLIENTEDGE, L"EDIT", L"",
                              ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL,
                              335, 587, 595, 68);
    chatSendButton_ = addControl(chatControls_, 0, L"BUTTON", L"发送", BS_DEFPUSHBUTTON,
                                 945, 587, 105, 68, IdChatSend);
    SetWindowLongPtrW(chatMessage_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    chatMessageOriginalProc_ = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
        chatMessage_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&AppWindowZjx::chatMessageProc)));

    feedSearch_ = addControl(feedControls_, WS_EX_CLIENTEDGE, L"EDIT", L"",
                             ES_AUTOHSCROLL, 40, 160, 405, 36, IdFeedSearch);
    setInputHint(feedSearch_, L"输入动态内容或发布者");
    feedSearchButton_ = addControl(feedControls_, 0, L"BUTTON", L"搜索", 0,
                                   460, 159, 120, 38, IdFeedSearchButton);
    feedPublishButton_ = addControl(feedControls_, 0, L"BUTTON", L"发布动态",
                                    BS_DEFPUSHBUTTON, 600, 159, 120, 38, IdFeedPublish);
    feedFindUserButton_ = addControl(feedControls_, 0, L"BUTTON", L"查找用户", 0,
                                     735, 159, 120, 38, IdFeedFindUser);
    feedList_ = addControl(feedControls_, WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                           WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                           40, 215, 235, 440, IdFeedList);
    feedDetails_ = addControl(feedControls_, WS_EX_CLIENTEDGE, L"RICHEDIT50W", L"",
                              ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL,
                              295, 215, 755, 440);
    SendMessageW(feedDetails_, EM_AUTOURLDETECT, TRUE, 0);
    SendMessageW(feedDetails_, EM_SETEVENTMASK, 0, ENM_LINK);
    profileAvatar_ = addControl(profileControls_, 0, L"STATIC", L"",
                                SS_BITMAP | SS_CENTERIMAGE | SS_NOTIFY,
                                70, 175, 160, 160);
    addControl(profileControls_, 0, L"STATIC", L"个人信息", SS_LEFT,
               270, 165, 250, 34);
    profileLabels_ = addControl(profileControls_, 0, L"STATIC", L"",
                                SS_LEFT | SS_NOPREFIX, 270, 215, 145, 205);
    profileDetails_ = addControl(profileControls_, 0, L"STATIC", L"",
                                 SS_LEFT | SS_NOPREFIX, 430, 215, 590, 205);
    profileServices_ = addControl(profileControls_, 0, L"STATIC", L"",
                                  SS_LEFT | SS_NOTIFY | SS_NOPREFIX, 430, 407, 590, 32);
    profileServiceTooltip_ = CreateWindowExW(
        WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
        window_, nullptr, instance_, nullptr);
    TOOLINFOW serviceTip{};
    serviceTip.cbSize = sizeof(serviceTip);
    serviceTip.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    serviceTip.hwnd = window_;
    serviceTip.uId = reinterpret_cast<UINT_PTR>(profileServices_);
    serviceTip.lpszText = const_cast<wchar_t*>(L"");
    SendMessageW(profileServiceTooltip_, TTM_ADDTOOLW, 0,
                 reinterpret_cast<LPARAM>(&serviceTip));
    profileAvatarButton_ = addControl(profileControls_, 0, L"BUTTON", L"设置头像", 0,
                                      270, 495, 120, 38, IdProfileAvatar);
    profileEditButton_ = addControl(profileControls_, 0, L"BUTTON", L"修改个人信息", 0,
                                    405, 495, 140, 38, IdProfileEdit);
    profileOpenServiceButton_ = addControl(profileControls_, 0, L"BUTTON", L"开通服务", 0,
                                           560, 495, 120, 38, IdOpenService);
    profilePasswordButton_ = addControl(profileControls_, 0, L"BUTTON", L"修改密码", 0,
                                        695, 495, 120, 38, IdProfilePassword);
    profileFollowingButton_ = addControl(profileControls_, 0, L"BUTTON", L"关注 0", 0,
                                         270, 447, 120, 38, IdProfileFollowing);
    profileFollowersButton_ = addControl(profileControls_, 0, L"BUTTON", L"粉丝 0", 0,
                                         405, 447, 120, 38, IdProfileFollowers);
    profileInvitePermission_ = addControl(profileControls_, 0, L"BUTTON", L"拉群需要验证", 0,
                                           540, 447, 150, 38, IdProfileInvitePermission);
    profileDeleteButton_ = addControl(profileControls_, 0, L"BUTTON", L"注销账号", 0,
                                      830, 495, 120, 38, IdProfileDelete);
}

// 显示登录页，隐藏其他页面，并把输入焦点放到账号框。
void AppWindowZjx::showLoginPage() {
    closeEmojiPopup();
    page_ = Page::Login;
    for (HWND control : registerControls_) ShowWindow(control, SW_HIDE);
    for (HWND control : dashboardControls_) ShowWindow(control, SW_HIDE);
    for (HWND control : contactsControls_) ShowWindow(control, SW_HIDE);
    for (HWND control : chatControls_) ShowWindow(control, SW_HIDE);
    for (HWND control : feedControls_) ShowWindow(control, SW_HIDE);
    for (HWND control : profileControls_) ShowWindow(control, SW_HIDE);
    for (HWND control : loginControls_) ShowWindow(control, SW_SHOW);
    SetFocus(loginId_);
}

// 打开注册页，沿用登录页选择的服务和密码，初始化头像选择。
void AppWindowZjx::showRegisterPage() {
    closeEmojiPopup();
    page_ = Page::Register;
    for (HWND control : loginControls_) ShowWindow(control, SW_HIDE);
    for (HWND control : registerControls_) ShowWindow(control, SW_SHOW);
    const LRESULT selected = SendMessageW(loginService_, CB_GETCURSEL, 0, 0);
    SendMessageW(registerService_, CB_SETCURSEL, selected, 0);
    setText(registerPassword_, wide(text(loginPassword_)));
    registrationAvatar_ = "default:1";
    SetWindowTextW(registerAvatarButton_, L"设置头像（默认 1）");
    SetFocus(registerNickname_);
}

// 登录成功后进入主界面，加载已开通服务并刷新各业务页面。
void AppWindowZjx::showDashboardPage() {
    page_ = Page::Dashboard;
    for (HWND control : loginControls_) ShowWindow(control, SW_HIDE);
    for (HWND control : registerControls_) ShowWindow(control, SW_HIDE);
    for (HWND control : dashboardControls_) ShowWindow(control, SW_SHOW);
    const ServiceType loginService = selectedService(loginService_);
    refreshCurrentServices(loginService);
    configureDashboardTabs(selectedService(currentService_), true);
    lastRequestCount_ = 0;
    currentChat_.reset();
    refreshDashboard();
}

/* 根据平台返回的已开通服务重建下拉框，preferred 表示希望保留或新选中的服务。
 * 每一项既保存显示名称，也通过 CB_SETITEMDATA 保存真正的 ServiceType 枚举值。
 * 后续 selectedService 直接读枚举完成业务选择，名称只用于界面展示。
 */
void AppWindowZjx::refreshCurrentServices(ServiceType preferred) {
    SendMessageW(currentService_, CB_RESETCONTENT, 0, 0);
    int selectedIndex = 0;
    int index = 0;
    for (const auto service : platform_.activeServices()) {
        const std::wstring name = ServiceDirectoryZjx::displayName(service);
        const auto item = SendMessageW(currentService_, CB_ADDSTRING, 0,
                                       reinterpret_cast<LPARAM>(name.c_str()));
        SendMessageW(currentService_, CB_SETITEMDATA, item, static_cast<LPARAM>(service));
        if (service == preferred) selectedIndex = index;
        ++index;
    }
    SendMessageW(currentService_, CB_SETCURSEL, selectedIndex, 0);
}

/* 将选项卡索引转换为业务页面，再切换各组控件的可见状态。
 * dashboardTabOrder_ 保存当前服务的实际顺序，所以微博的第一个页面对应动态主页。
 * 显示完成后刷新当前页面：聊天读消息，通讯录读资料，动态和个人页读取各自数据。
 */
void AppWindowZjx::showDashboardTab(int index) {
    if (page_ != Page::Dashboard) return;
    if (index < 0 || static_cast<std::size_t>(index) >= dashboardTabOrder_.size()) return;
    dashboardTabIndex_ = index;
    dashboardSection_ = dashboardTabOrder_[static_cast<std::size_t>(index)];
    if (dashboardSection_ != DashboardSection::Chat) closeEmojiPopup();
    for (HWND control : contactsControls_) {
        ShowWindow(control, dashboardSection_ == DashboardSection::Contacts ? SW_SHOW : SW_HIDE);
    }
    for (HWND control : chatControls_) {
        ShowWindow(control, dashboardSection_ == DashboardSection::Chat ? SW_SHOW : SW_HIDE);
    }
    for (HWND control : feedControls_) {
        ShowWindow(control, dashboardSection_ == DashboardSection::Feed ? SW_SHOW : SW_HIDE);
    }
    layoutFeedPanel();
    for (HWND control : profileControls_) {
        ShowWindow(control, dashboardSection_ == DashboardSection::Profile ? SW_SHOW : SW_HIDE);
    }
    if (dashboardSection_ == DashboardSection::Contacts) {
        refreshContactDetails();
    } else if (dashboardSection_ == DashboardSection::Chat) {
        refreshChatSessions(true);
        refreshCurrentChat();
    } else if (dashboardSection_ == DashboardSection::Feed) {
        refreshFeed();
    } else if (dashboardSection_ == DashboardSection::Profile) {
        refreshProfile();
    }
}

// 根据页面类型查找选项卡索引，供程序主动跳转到聊天或动态页。
int AppWindowZjx::dashboardIndex(DashboardSection section) const {
    const auto found = std::find(dashboardTabOrder_.begin(), dashboardTabOrder_.end(), section);
    return found == dashboardTabOrder_.end()
               ? -1 : static_cast<int>(std::distance(dashboardTabOrder_.begin(), found));
}

/* 切换服务时重建选项卡顺序和名称。
 * QQ、微信以聊天作为默认页，微博以动态主页作为默认页；动态标签分别显示空间、朋友圈、主页。
 * selectDefault 为 true 时选择服务默认页，否则尝试保留原业务页面。
 * 最后同步建群按钮的可用状态，并调用 showDashboardTab 完成真正的页面切换。
 */
void AppWindowZjx::configureDashboardTabs(ServiceType service, bool selectDefault) {
    dashboardTabOrder_ = service == ServiceType::Weibo
        ? std::vector<DashboardSection>{DashboardSection::Feed, DashboardSection::Chat,
                                        DashboardSection::Contacts, DashboardSection::Profile}
        : std::vector<DashboardSection>{DashboardSection::Chat, DashboardSection::Contacts,
                                        DashboardSection::Feed, DashboardSection::Profile};
    SendMessageW(dashboardTabs_, TCM_DELETEALLITEMS, 0, 0);
    const std::wstring feedName = service == ServiceType::Weibo
        ? L"主页" : (service == ServiceType::WeChat ? L"朋友圈" : L"空间");
    TCITEMW item{};
    item.mask = TCIF_TEXT;
    for (std::size_t index = 0; index < dashboardTabOrder_.size(); ++index) {
        std::wstring name;
        switch (dashboardTabOrder_[index]) {
            case DashboardSection::Chat: name = L"聊天"; break;
            case DashboardSection::Contacts: name = L"通讯录"; break;
            case DashboardSection::Feed: name = feedName; break;
            case DashboardSection::Profile: name = L"我"; break;
        }
        item.pszText = name.data();
        SendMessageW(dashboardTabs_, TCM_INSERTITEMW, index, reinterpret_cast<LPARAM>(&item));
    }
    int index = selectDefault
        ? dashboardIndex(service == ServiceType::Weibo ? DashboardSection::Feed
                                                       : DashboardSection::Chat)
        : dashboardIndex(dashboardSection_);
    if (index < 0) index = 0;
    EnableWindow(createGroupButton_, service == ServiceType::QQ ||
                                     service == ServiceType::WeChat ||
                                     service == ServiceType::Weibo);
    if (service != ServiceType::Weibo) {
        feedFilterUserId_.clear();
    }
    layoutFeedPanel();
    SendMessageW(dashboardTabs_, TCM_SETCURSEL, index, 0);
    showDashboardTab(index);
}

/* 从控件读取用户输入，返回业务层使用的 UTF-8 字符串。
 * Windows 控件使用宽字符，先按文字长度分配缓冲区，再调用 GetWindowTextW 读取。
 * 输入框里恰好显示已登记提示时，返回空字符串，提交业务时只使用用户输入的内容。
 */
std::string AppWindowZjx::text(HWND control) const {
    const auto value = windowText(control);
    const auto hint = inputHints_.find(control);
    if (hint != inputHints_.end() && value == hint->second) return {};
    return utf8(value);
}

// 设置控件文字；设置为空时，带提示的控件显示原来的提示。
void AppWindowZjx::setText(HWND control, const std::wstring& value) const {
    const auto hint = inputHints_.find(control);
    SetWindowTextW(control, value.empty() && hint != inputHints_.end() ? hint->second.c_str()
                                                                         : value.c_str());
}

// 保存并显示输入提示，后续在获得和失去焦点时切换。
void AppWindowZjx::setInputHint(HWND control, const std::wstring& hint) {
    inputHints_[control] = hint;
    SetWindowTextW(control, hint.c_str());
}

// 获得焦点时清除提示，离开空输入框时恢复提示并重绘文字颜色。
void AppWindowZjx::handleInputHint(HWND control, int notification) {
    const auto hint = inputHints_.find(control);
    if (hint == inputHints_.end()) return;
    const auto current = windowText(control);
    if (notification == EN_SETFOCUS && current == hint->second) SetWindowTextW(control, L"");
    else if (notification == EN_KILLFOCUS && current.empty()) SetWindowTextW(control, hint->second.c_str());
    InvalidateRect(control, nullptr, TRUE);
}

// 从下拉项附带的数据中取得服务类型，显示名称只负责给用户阅读。
ServiceType AppWindowZjx::selectedService(HWND combo) {
    int selected = static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0));
    if (selected >= 0) {
        const auto value = SendMessageW(combo, CB_GETITEMDATA, selected, 0);
        if (value != CB_ERR) return static_cast<ServiceType>(value);
    }
    return ServiceType::QQ;
}

/* 收集注册页资料，先把日期控件中的年月日转换为有效时间戳，再提交给平台生成账号。
 * 头像选择保存在 registrationAvatar_，与密码、昵称、所在地及初始服务一起传入。
 * 注册成功后将新账号、所选服务和密码填回登录页，用户可以继续执行登录。
 */
void AppWindowZjx::completeRegistration() {
    SYSTEMTIME date{};
    if (SendMessageW(registerBirth_, DTM_GETSYSTEMTIME, 0,
                     reinterpret_cast<LPARAM>(&date)) != GDT_VALID) {
        MessageBoxW(window_, L"请选择有效出生日期。", L"输入错误", MB_OK | MB_ICONWARNING);
        return;
    }
    std::int64_t birthTimestamp = 0;
    if (!DateTimeZjx::dateToTimestamp(date.wYear, date.wMonth, date.wDay, birthTimestamp) ||
        birthTimestamp > static_cast<std::int64_t>(std::time(nullptr))) {
        MessageBoxW(window_, L"出生日期无效或晚于今天。", L"输入错误", MB_OK | MB_ICONWARNING);
        return;
    }
    const auto result = platform_.registerGeneratedUser(text(registerPassword_),
                                                         text(registerNickname_), birthTimestamp,
                                                         text(registerLocation_),
                                                         selectedService(registerService_),
                                                         registrationAvatar_);
    MessageBoxW(window_,
                wide(result.success() ? "注册成功，系统生成账号：" + result.accountId()
                                    : result.message()).c_str(),
                result.success() ? L"注册成功" : L"注册失败",
                MB_OK | (result.success() ? MB_ICONINFORMATION : MB_ICONWARNING));
    if (result.success()) {
        SendMessageW(loginService_, CB_SETCURSEL,
                     SendMessageW(registerService_, CB_GETCURSEL, 0, 0), 0);
        setText(loginId_, wide(result.accountId()));
        setText(loginPassword_, wide(text(registerPassword_)));
        showLoginPage();
    }
}

/* 登录按钮调用的界面层入口。
 * 从控件取得服务、账号和密码，实际账号校验由 platform_.login 完成。
 * 校验通过后登记本实例的 TCP 接收端口，其他实例据此找到窗口并发送更新通知。
 * 最后进入主界面；校验失败时显示平台返回的具体原因，保留输入供用户修改。
 */
void AppWindowZjx::login() {
    const auto result = platform_.login(selectedService(loginService_), text(loginId_),
                                        text(loginPassword_));
    if (!result.first) {
        showResult(result, false);
        return;
    }
    platform_.setNotificationPort(notificationServer_->port());
    showDashboardPage();
}

/* 把当前平台状态重新展示到主界面，常用于登录成功或关系发生变化之后。
 * 顶部摘要读取当前服务账号，服务列表读取同一用户已开通的全部服务。
 * 随后分别刷新验证、通讯录、会话和个人资料，动态页在当前打开时再加载动态。
 * 各页面的具体读取和显示仍由对应 refresh 函数完成。
 */
void AppWindowZjx::refreshDashboard() {
    const auto* user = platform_.currentUser();
    if (!user) return;
    const ServiceType service = selectedService(currentService_);
    const auto serviceAccount = user->serviceIds().find(service);
    std::wostringstream summary;
    summary << L"欢迎，" << wide(user->nickname()) << L"  |  "
            << ServiceDirectoryZjx::displayName(service) << L"号："
            << wide(serviceAccount == user->serviceIds().end() ? user->id()
                                                              : serviceAccount->second);
    setText(userSummary_, summary.str());
    std::wstring active = L"已开通并登录：";
    bool first = true;
    for (const auto service : platform_.activeServices()) {
        if (!first) active += L"、";
        first = false;
        active += ServiceDirectoryZjx::displayName(service);
    }
    setText(activeSummary_, active);
    refreshFriendRequests(false);
    refreshContacts();
    refreshChatSessions(true);
    if (dashboardSection_ == DashboardSection::Feed) refreshFeed();
    refreshProfile();
}

// 更新验证消息数量；需要通知且数量增加时，弹出新消息提示。
void AppWindowZjx::refreshFriendRequests(bool notify) {
    visibleRequests_ = platform_.contacts.friendRequests();
    std::wstring caption = L"验证消息";
    if (!visibleRequests_.empty()) caption += L"(" + std::to_wstring(visibleRequests_.size()) + L")";
    SetWindowTextW(requestButton_, caption.c_str());
    if (notify && visibleRequests_.size() > lastRequestCount_) {
        MessageBoxW(window_, L"收到新的验证消息。", L"验证消息", MB_OK | MB_ICONINFORMATION);
    }
    lastRequestCount_ = visibleRequests_.size();
}

// 打开验证消息窗口，处理完成后更新相关页面。
void AppWindowZjx::showFriendRequests() {
    FriendRequestDialogZjx dialog(instance_, window_, platform_);
    if (dialog.show()) refreshDashboard();
    else refreshFriendRequests(false);
}

// 统一显示业务操作结果，并按调用者要求刷新主界面。
void AppWindowZjx::showResult(const OperationResultZjx& result, bool refresh) {
    MessageBoxW(window_, wide(result.second).c_str(), result.first ? L"操作成功" : L"操作失败",
                MB_OK | (result.first ? MB_ICONINFORMATION : MB_ICONWARNING));
    if (refresh && platform_.isLoggedIn()) refreshDashboard();
}

// 响应按钮点击事件
void AppWindowZjx::onCommand(int id) {
    const ServiceType service = selectedService(currentService_);
    switch (id) {
        case IdLogin:
            login();
            break;
        case IdOpenRegistration:
            showRegisterPage();
            break;
        case IdCompleteRegistration:
            completeRegistration();
            break;
        case IdRegisterAvatar:
            chooseRegistrationAvatar();
            break;
        case IdBackToLogin:
            showLoginPage();
            break;
        case IdLogout:
            platform_.logout();
            currentChat_.reset();
            showLoginPage();
            break;
        case IdCurrentService:
            closeEmojiPopup();
            visibleContactSearchResults_.clear();
            SetWindowTextW(contactSearch_, L"");
            TreeView_SelectItem(contactsTree_, nullptr);
            configureDashboardTabs(service, true);
            refreshDashboard();
            refreshCurrentChat();
            RedrawWindow(window_, nullptr, nullptr,
                         RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
            break;
        case IdOpenService: {
            const auto* user = platform_.currentUser();
            if (!user) break;
            ServiceType selected = ServiceType::QQ;
            std::string accountId;
            if (!OpenServiceDialogZjx::show(instance_, window_, *user,
                                            selected, accountId)) break;
            const auto result = platform_.openService(selected, accountId);
            showResult(result, false);
            if (result.first) {
                refreshCurrentServices(selected);
                configureDashboardTabs(selected, true);
                refreshDashboard();
            }
            break;
        }
        case IdFriendRequests:
            showFriendRequests();
            break;
        case IdJoinGroup: {
            SetFocus(contactSearch_);
            break;
        }
        case IdCreateGroup: {
            std::string name;
            const std::wstring title = service == ServiceType::WeChat
                ? L"创建微信群" : (service == ServiceType::Weibo
                                      ? L"创建微博群" : L"创建 QQ 群");
            if (TextInputDialogZjx::show(instance_, window_,
                                      title,
                                      L"请输入群聊名称", name)) {
                showResult(platform_.groups.createGroup(service, name));
            }
            break;
        }
        case IdContactPrimary: {
            const auto entry = selectedContact();
            if (!entry) break;
            if (entry->group) activateChat(entry->service, true, entry->targetId);
            else if (MessageBoxW(window_, L"确定删除当前服务中的好友关系吗？",
                                 L"删除好友", MB_YESNO | MB_ICONWARNING) == IDYES) {
                showResult(platform_.contacts.removeFriend(entry->service, entry->targetId));
            }
            break;
        }
        case IdContactSecondary: {
            const auto entry = selectedContact();
            if (!entry) break;
            if (!entry->group) {
                showFriendCard(entry->targetId, entry->service);
            } else {
                const bool owner = platform_.groups.isGroupOwner(entry->service, entry->targetId);
                if (MessageBoxW(window_, owner ? L"确定解散这个群聊吗？" : L"确定退出这个群聊吗？",
                                owner ? L"解散群聊" : L"退出群聊",
                                MB_YESNO | MB_ICONWARNING) == IDYES) {
                    showResult(owner ? platform_.groups.dissolveGroup(entry->service, entry->targetId)
                                     : platform_.groups.leaveGroup(entry->service, entry->targetId));
                }
            }
            break;
        }
        case IdContactTertiary: {
            const auto entry = selectedContact();
            if (entry && !entry->group) activateChat(entry->service, false, entry->targetId);
            break;
        }
        case IdChatList:
            selectChatSession();
            break;
        case IdChatManage:
            if (currentChat_ && currentChat_->session().isGroup()) {
                showGroupManagement(currentChat_->session().service(), currentChat_->session().targetId());
            }
            break;
        case IdChatEmoji:
            toggleEmojiPopup();
            break;
        case IdChatSend:
            sendChatMessage(text(chatMessage_));
            break;
        case IdFeedPublish:
            editOrPublishPost();
            break;
        case IdFeedSearchButton:
            feedSearchQuery_ = text(feedSearch_);
            refreshPostDetails();
            break;
        case IdFeedFindUser:
            findWeiboUser();
            break;
        case IdFeedList:
            refreshPostDetails();
            break;
        case IdProfileEdit:
            editProfile();
            break;
        case IdProfileAvatar:
            chooseProfileAvatar();
            break;
        case IdProfilePassword:
            changePassword();
            break;
        case IdProfileFollowing:
            showWeiboRelations(false);
            break;
        case IdProfileFollowers:
            showWeiboRelations(true);
            break;
        case IdProfileInvitePermission: {
            const auto* user = platform_.currentUser();
            if (!user) break;
            showResult(platform_.setGroupInviteValidation(
                !user->requiresGroupInviteValidation()), false);
            refreshProfile();
            break;
        }
        case IdProfileDelete:
            deleteAccount();
            break;
    }
}

// 显示表情弹出窗口
void AppWindowZjx::toggleEmojiPopup() {
    if (emojiPopupVisible_) {
        closeEmojiPopup();
        return;
    }
    if (!currentChat_) return;
    if (!emojiPopup_) {
        const wchar_t* className = L"SocialPlatformEmojiPopupZjx";
        WNDCLASSEXW windowClass{};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.hInstance = instance_;
        windowClass.lpfnWndProc = emojiPopupProc;
        windowClass.lpszClassName = className;
        windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        windowClass.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
        RegisterClassExW(&windowClass);
        emojiPopup_ = CreateWindowExW(
            WS_EX_TOOLWINDOW, className, L"", WS_POPUP | WS_BORDER,
            0, 0, scaled(252), scaled(94), window_, nullptr, instance_, this);
        if (!emojiPopup_) return;
    }

    RECT buttonRect{};
    GetWindowRect(chatEmojiButton_, &buttonRect);
    const int width = scaled(252);
    const int height = scaled(94);
    int x = buttonRect.left;
    int y = buttonRect.top - height - scaled(6);
    MONITORINFO monitorInfo{};
    monitorInfo.cbSize = sizeof(monitorInfo);
    if (GetMonitorInfoW(MonitorFromRect(&buttonRect, MONITOR_DEFAULTTONEAREST), &monitorInfo)) {
        const int workLeft = static_cast<int>(monitorInfo.rcWork.left);
        const int workRight = static_cast<int>(monitorInfo.rcWork.right);
        const int workTop = static_cast<int>(monitorInfo.rcWork.top);
        x = std::max(workLeft, std::min(x, workRight - width));
        if (y < workTop) y = buttonRect.bottom + scaled(6);
    }
    SendMessageW(chatEmojiButton_, BM_SETCHECK, BST_CHECKED, 0);
    emojiPopupVisible_ = true;
    SetWindowPos(emojiPopup_, HWND_TOP, x, y, width, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

// 关闭表情窗口
void AppWindowZjx::closeEmojiPopup() {
    if (emojiPopup_) ShowWindow(emojiPopup_, SW_HIDE);
    emojiPopupVisible_ = false;
    if (chatEmojiButton_) SendMessageW(chatEmojiButton_, BM_SETCHECK, BST_UNCHECKED, 0);
}

// 插入表情到聊天输入框
void AppWindowZjx::insertEmoji(std::size_t index) {
    if (index >= EmojiCountZjx || !chatMessage_) return;
    SendMessageW(chatMessage_, EM_REPLACESEL, TRUE,
                 reinterpret_cast<LPARAM>(EmojiValuesZjx[index]));
    SetFocus(chatMessage_);
}

// 表情窗口的消息处理函数
LRESULT CALLBACK AppWindowZjx::emojiPopupProc(HWND window, UINT message,
                                               WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<AppWindowZjx*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        self = static_cast<AppWindowZjx*>(
            reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self) return DefWindowProcW(window, message, wParam, lParam);
    switch (message) {
        case WM_CREATE:
            for (std::size_t index = 0; index < EmojiCountZjx; ++index) {
                const int column = static_cast<int>(index % 5);
                const int row = static_cast<int>(index / 5);
                HWND button = CreateWindowExW(
                    0, L"BUTTON", EmojiValuesZjx[index], WS_CHILD | WS_VISIBLE,
                    self->scaled(5 + column * 49), self->scaled(5 + row * 42),
                    self->scaled(46), self->scaled(38), window,
                    reinterpret_cast<HMENU>(static_cast<INT_PTR>(IdEmojiBaseZjx + index)),
                    self->instance_, nullptr);
                SendMessageW(button, WM_SETFONT,
                             reinterpret_cast<WPARAM>(self->uiFont_), TRUE);
            }
            return 0;
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            if (HIWORD(wParam) == BN_CLICKED && id >= IdEmojiBaseZjx &&
                id < IdEmojiBaseZjx + static_cast<int>(EmojiCountZjx)) {
                self->insertEmoji(static_cast<std::size_t>(id - IdEmojiBaseZjx));
                return 0;
            }
            break;
        }
        case WM_CLOSE:
            self->closeEmojiPopup();
            return 0;
        case WM_NCDESTROY:
            self->emojiPopup_ = nullptr;
            self->emojiPopupVisible_ = false;
            return DefWindowProcW(window, message, wParam, lParam);
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

// 聊天输入框的消息处理函数
LRESULT CALLBACK AppWindowZjx::chatMessageProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* self = reinterpret_cast<AppWindowZjx*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_KEYDOWN && wParam == VK_RETURN && (GetKeyState(VK_CONTROL) & 0x8000)) {
        if (self) self->sendChatMessage(self->text(window));
        return 0;
    }
    return self && self->chatMessageOriginalProc_
               ? CallWindowProcW(self->chatMessageOriginalProc_, window, message, wParam, lParam)
               : DefWindowProcW(window, message, wParam, lParam);
}
