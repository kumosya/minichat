#pragma once

#include "models.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>

#include <atomic>
#include <string>
#include <thread>
#include <vector>

// 一条消息在 RichEdit 中占用的字符范围，右键点击时用来反查消息数组下标。
struct RenderedMessageRangeZjx {
    LONG start = 0;
    LONG end = 0;
};

namespace RichMessageRendererZjx {
std::vector<RenderedMessageRangeZjx> render(
        HWND richEdit, const std::vector<ChatMessageZjx>& messages,
        const std::string& currentUserId);
};

// 本程序自定义的窗口消息编号，后台线程通过它通知窗口刷新，wParam 携带通知类型。
constexpr UINT ChatNotificationMessage = WM_APP + 42;

enum class ChatNotificationKind : unsigned char {
    Messages = 1,
    FriendRequests = 2,
    Contacts = 3,
    All = 4
};

/* 每个应用窗口持有一个通知接收对象，监听端口由系统自动分配。
 * listener_ 接收连接，worker_ 执行等待与读取，eventWindow_ 指定事件交给哪个窗口。
 * stopping_ 使用原子变量，析构线程和接收线程可以共同访问停止状态。
 */
class ChatNotificationServerZjx {
public:
    explicit ChatNotificationServerZjx(HWND eventWindow);
    ~ChatNotificationServerZjx();

    unsigned short port() const;
    static void notify(unsigned short port,
                       ChatNotificationKind kind = ChatNotificationKind::All);

private:
    HWND eventWindow_;
    SOCKET listener_ = INVALID_SOCKET;
    unsigned short port_ = 0;
    std::atomic<bool> stopping_{false};
    std::thread worker_;

    void startListening();
    void listenLoop();
};
