#include "chat.h"

#include <ws2tcpip.h>

#include <stdexcept>

/* 为一个应用窗口建立本机 TCP 通知接收端，eventWindow 指定通知交给哪个窗口。
 * 先通过 WSAStartup 初始化 Winsock 2.2，再创建 IPv4 的 TCP 套接字。
 * 监听地址使用 127.0.0.1，端口交给系统分配，再用 getsockname 查询实际端口。
 * 准备完成后启动工作线程执行 listenLoop，窗口主线程继续响应用户操作。
 */
ChatNotificationServerZjx::ChatNotificationServerZjx(HWND eventWindow) : eventWindow_(eventWindow) {
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        throw std::runtime_error("Winsock initialization failed");
    }
    // 构造过程中抛出异常时，C++ 不会调用本对象的析构函数，因此此处收回已取得的资源。
    try {
        startListening();
    } catch (...) {
        if (listener_ != INVALID_SOCKET) closesocket(listener_);
        WSACleanup();
        throw;
    }
}

void ChatNotificationServerZjx::startListening() {
    // AF_INET 选择 IPv4；SOCK_STREAM 和 IPPROTO_TCP 组合表示 TCP 字节流连接。
    listener_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener_ == INVALID_SOCKET) throw std::runtime_error("Cannot create chat notification socket");

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;  // 由系统分配可用端口，供同机多个实例分别监听。
    // bind 确定本机监听地址，listen 开始排队接收连接，8 是等待连接的队列长度参数。
    if (bind(listener_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR ||
        listen(listener_, 8) == SOCKET_ERROR) {
        throw std::runtime_error("Cannot start chat notification server");
    }
    int size = sizeof(address);
    if (getsockname(listener_, reinterpret_cast<sockaddr*>(&address), &size) == SOCKET_ERROR) {
        throw std::runtime_error("Cannot read chat notification port");
    }
    // 网络端口使用网络字节序，转换成本机整数后保存，供平台登记在线信息。
    port_ = ntohs(address.sin_port);
    worker_ = std::thread([this] { listenLoop(); });  // 后台等待连接，主线程继续处理界面。
}

// 等待接收线程结束后再关闭套接字，避免另一个线程仍在使用它。
ChatNotificationServerZjx::~ChatNotificationServerZjx() {
    stopping_ = true;
    if (worker_.joinable()) worker_.join();
    closesocket(listener_);
    WSACleanup();
}

unsigned short ChatNotificationServerZjx::port() const { return port_; }

/* 工作线程的接收循环，每次处理一个连接。
 * accept 返回本次连接专用的 client，listener_ 继续用于接收后续连接。
 * recv 读取一个字节的事件类型，处理完便关闭 client，再向主窗口投递消息。
 * TCP 传递的是“有新消息或资料变化”的通知，聊天正文由主窗口从共享文件读取。
 */
void ChatNotificationServerZjx::listenLoop() {
    while (!stopping_) {
        // 每次最多等 100 毫秒，用户关闭窗口时即使没人连接也能退出循环。
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(listener_, &readable);
        timeval timeout{0, 100000};
        const int ready = select(0, &readable, nullptr, nullptr, &timeout);
        if (ready == SOCKET_ERROR) break;
        if (!ready || stopping_) continue;
        SOCKET client = accept(listener_, nullptr, nullptr);
        if (client == INVALID_SOCKET) break;

        // 对方连上后也可能没有写入，给单字节通知设置接收超时。
        const DWORD waitMs = 250;
        unsigned char marker = 0;
        const bool received = setsockopt(client, SOL_SOCKET, SO_RCVTIMEO,
            reinterpret_cast<const char*>(&waitMs), sizeof(waitMs)) == 0 &&
            recv(client, reinterpret_cast<char*>(&marker), 1, 0) == 1;
        closesocket(client);
        if (received && !stopping_ && marker >= static_cast<unsigned char>(ChatNotificationKind::Messages) &&
            marker <= static_cast<unsigned char>(ChatNotificationKind::All)) {
            PostMessageW(eventWindow_, ChatNotificationMessage, marker, 0);
        }
    }
}

/* 给指定实例发送一次通知，port 来自对方用户的在线记录。
 * kind 区分消息、验证申请、通讯录和综合更新，发送内容只有一个字节。
 * 本次调用单独初始化 Winsock、建立连接、发送并释放资源，适合一次事件一次通知。
 * 端口为 0 或连接失败时结束本次通知；已经保存的业务记录留在文件中供后续读取。
 */
void ChatNotificationServerZjx::notify(unsigned short port, ChatNotificationKind kind) {
    if (port == 0) return;
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return;
    SOCKET socketValue = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (socketValue != INVALID_SOCKET) {
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = htons(port);
        if (connect(socketValue, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0) {
            const unsigned char marker = static_cast<unsigned char>(kind);
            send(socketValue, reinterpret_cast<const char*>(&marker), 1, 0);
        }
        closesocket(socketValue);
    }
    WSACleanup();
}
