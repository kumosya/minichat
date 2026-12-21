
#include "window_text.h"
// rtf处理与消息、动态的显示框处理

#include "core.h"
#include "chat.h"
#include "user.h"

#include <richedit.h>

#include <algorithm>
#include <filesystem>
#include <iomanip>
#include <regex>
#include <sstream>

namespace {
using app_internal::wide;

/* 将普通文字转换成可以嵌入 RTF 正文的内容。
 * 反斜杠和花括号本身就是 RTF 语法，作为正文时先加转义；换行转换为控制字。
 * ASCII 可显示字符直接输出，中文及其他字符使用 Unicode 控制字表示。
 * RTF 的 Unicode 数值按有符号 16 位解释，因此先转换为 short，再附带备用字符问号。
 */
std::string rtfText(const std::wstring& value) {
    std::ostringstream output;
    for (wchar_t character : value) {
        if (character == L'\\' || character == L'{' || character == L'}') {
            output << '\\' << static_cast<char>(character);
        } else if (character == L'\n') {
            output << "\\line ";
        } else if (character == L'\r') {
            continue;
        } else if (character >= 32 && character < 127) {
            output << static_cast<char>(character);
        } else {
            const auto signedValue = static_cast<short>(character);
            output << "\\u" << signedValue << '?';
        }
    }
    return output.str();
}

/* 在正文中查找 http、https 和程序内部 action 地址，并生成 RTF 超链接字段。
 * 先追加链接前的普通文字，再写链接目标和显示文字，循环结束后补上剩余正文。
 * 查看原动态的地址使用“查看原动态”作为文字，其余地址按原地址显示。
 * 点击后的业务处理由窗口的 EN_LINK 通知和 handleFeedLink 接续完成。
 */
std::string richTextWithLinks(const std::wstring& value) {
    static const std::wregex linkPattern(LR"(((?:https?|action)://[^\s\"<>]+))", std::regex::icase);
    std::string result;
    std::wsregex_iterator current(value.begin(), value.end(), linkPattern);
    const std::wsregex_iterator end;
    std::size_t position = 0;
    for (; current != end; ++current) {
        result += rtfText(value.substr(position, static_cast<std::size_t>(current->position()) - position));
        const std::wstring url = current->str();
        const std::wstring label = url.rfind(L"action://original/", 0) == 0
            ? L"查看原动态" : url;
        result += "{\\field{\\*\\fldinst HYPERLINK \"" + rtfText(url) +
                  "\"}{\\fldrslt{\\cf3\\ul " + rtfText(label) + "}}}";
        position = static_cast<std::size_t>(current->position() + current->length());
    }
    result += rtfText(value.substr(position));
    return result;
}

/* 将一个 HBITMAP 转成富文本可以读取的 DIB 图片片段。
 * 先查询宽高，再用 GetDIBits 读出 32 位像素，将位图头和像素逐字节写成十六进制。
 * picw/pich 表示像素尺寸，picwgoal/pichgoal 使用 twip；此处按每像素 15 twip 换算。
 * 函数接管传入位图的释放，调用方取得的是 RTF 字符串，后续继续交给统一消息渲染。
 */
std::string bitmapRtf(HBITMAP bitmap) {
    if (!bitmap) return {};
    BITMAP data{};
    if (!GetObjectW(bitmap, sizeof(data), &data) || data.bmWidth <= 0 || data.bmHeight <= 0) {
        DeleteObject(bitmap);
        return {};
    }
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = data.bmWidth;
    info.bmiHeader.biHeight = data.bmHeight;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    const std::size_t size = static_cast<std::size_t>(data.bmWidth) * data.bmHeight * 4;
    info.bmiHeader.biSizeImage = static_cast<DWORD>(size);
    std::vector<unsigned char> pixels(size);
    HDC dc = GetDC(nullptr);
    const int lines = GetDIBits(dc, bitmap, 0, data.bmHeight, pixels.data(), &info,
                                DIB_RGB_COLORS);
    ReleaseDC(nullptr, dc);
    DeleteObject(bitmap);
    if (!lines) return {};
    std::ostringstream output;
    output << "{\\pict\\dibitmap0\\picw" << data.bmWidth << "\\pich" << data.bmHeight
           << "\\picwgoal" << data.bmWidth * 15 << "\\pichgoal" << data.bmHeight * 15
           << "\n" << std::hex << std::setfill('0');
    const auto* header = reinterpret_cast<const unsigned char*>(&info.bmiHeader);
    for (std::size_t index = 0; index < sizeof(BITMAPINFOHEADER); ++index) {
        output << std::setw(2) << static_cast<unsigned int>(header[index]);
    }
    for (unsigned char byte : pixels) output << std::setw(2) << static_cast<unsigned int>(byte);
    output << '}';
    return output.str();
}

std::string avatarRtf(const std::string& avatarPath, const std::wstring& fallback) {
    return bitmapRtf(AvatarUtilsZjx::circularBitmap(avatarPath, fallback, 40));
}

std::string imageRtf(const std::string& pathValue) {
    const std::string rendered = bitmapRtf(
        AvatarUtilsZjx::imageBitmap(pathValue, 360, 240));
    return rendered.empty() ? "{\\cf2 " + rtfText(L"[图片无法预览]") + "}" : rendered;
}

/* EM_STREAMIN 读取数据时使用的回调，控件每次请求最多 count 个字节。
 * cookie 保存调用方传入的字符串流地址，buffer 是本次写入位置。
 * 从流里读出数据后，通过 written 告诉控件实际字节数，读到结尾时实际数量为 0。
 */
DWORD CALLBACK streamCallback(DWORD_PTR cookie, LPBYTE buffer, LONG count, LONG* written) {
    auto* stream = reinterpret_cast<std::istringstream*>(cookie);
    stream->read(reinterpret_cast<char*>(buffer), count);
    *written = static_cast<LONG>(stream->gcount());
    return 0;
}
}

/* 将消息数组依次显示到 richEdit，并返回每条消息对应的字符范围。
 * 系统消息使用单独样式，普通消息先显示头像、时间与发送人，再按 kind 显示正文。
 * 动态复用这个入口，额外带图片以及点赞、评论、转发操作链接。
 * 批量写入期间暂停重绘，全部追加完成后统一恢复绘制并滚动到末尾。
 */
std::vector<RenderedMessageRangeZjx> RichMessageRendererZjx::render(
    HWND richEdit, const std::vector<ChatMessageZjx>& messages,
    const std::string& currentUserId) {
    std::vector<RenderedMessageRangeZjx> ranges;
    SendMessageW(richEdit, WM_SETREDRAW, FALSE, 0);
    SetWindowTextW(richEdit, L"");
    for (const auto& message : messages) {
        // 保存追加前的字符数量，追加后的长度就是这条消息范围的结束位置。
        const LONG start = GetWindowTextLengthW(richEdit);
        std::ostringstream rtf;
        rtf << "{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0 Microsoft YaHei UI;}}"
               "{\\colortbl;\\red32\\green36\\blue42;\\red120\\green126\\blue134;"
               "\\red0\\green102\\blue204;\\red210\\green30\\blue30;"
               "\\red0\\green51\\blue102;}"
               "\\viewkind4\\uc1\\f0\\fs22\\pard\\sa80 ";
        if (message.kind() == "system") {
            rtf << "{\\cf2 " << richTextWithLinks(wide(message.content())) << "}\\par ";
        } else {
            const std::wstring senderName = wide(message.senderDisplay().empty()
                                                     ? message.senderUserId()
                                                     : message.senderDisplay());
            rtf << avatarRtf(message.avatarPath(), senderName) << " ";
            rtf << "{\\cf2\\fs18 "
                << rtfText(L"[" + DateTimeZjx::formatDateTime(message.timestamp()) + L"] " +
                           senderName) << "}\\par ";
            if (message.kind() == "image") {
                rtf << imageRtf(message.content());
            } else if (message.kind() == "post") {
                if (!message.content().empty()) {
                    rtf << "{\\cf1 " << richTextWithLinks(wide(message.content())) << "}\\par ";
                }
                if (!message.attachmentPath().empty()) {
                    rtf << imageRtf(message.attachmentPath()) << "\\par ";
                }
                const std::string escapedId = rtfText(wide(message.id()));
                rtf << "{\\field{\\*\\fldinst HYPERLINK \"action://like/" << escapedId
                    << "\"}{\\fldrslt{\\cf3\\ul " << rtfText(L"点赞") << "}}}  "
                    << "{\\field{\\*\\fldinst HYPERLINK \"action://comment/" << escapedId
                    << "\"}{\\fldrslt{\\cf3\\ul " << rtfText(L"评论") << "}}}  "
                    << "{\\field{\\*\\fldinst HYPERLINK \"action://repost/" << escapedId
                    << "\"}{\\fldrslt{\\cf3\\ul " << rtfText(L"转发") << "}}}";
            } else if (message.kind() == "file") {
                const auto name = std::filesystem::u8path(message.content()).filename().u8string();
                rtf << "{\\cf3\\ul " << rtfText(L"[文件] " + wide(name)) << '}';
            } else {
                if (message.kind() == "temporary") {
                    rtf << "{\\cf2 " << rtfText(L"[临时会话] ") << '}';
                }
                const int contentColor = message.senderUserId() == currentUserId ? 5 : 1;
                rtf << "{\\cf" << contentColor << ' '
                    << richTextWithLinks(wide(message.content())) << '}';
            }
            if (!message.delivered() && message.senderUserId() == currentUserId) {
                rtf << "{\\cf4\\b  !}";
            }
            rtf << "\\par ";
        }
        rtf << '}';
        std::istringstream input(rtf.str());
        EDITSTREAM stream{};
        // 回调凭 cookie 找到本次消息的字符串流，控件在本次调用中同步读取。
        stream.dwCookie = reinterpret_cast<DWORD_PTR>(&input);
        stream.pfnCallback = streamCallback;
        SendMessageW(richEdit, EM_SETSEL, static_cast<WPARAM>(-1), static_cast<LPARAM>(-1));
        // SF_RTF 指定输入格式，SFF_SELECTION 表示在当前末尾选区追加内容。
        SendMessageW(richEdit, EM_STREAMIN, SF_RTF | SFF_SELECTION,
                     reinterpret_cast<LPARAM>(&stream));
        ranges.push_back({start, GetWindowTextLengthW(richEdit)});
    }
    SendMessageW(richEdit, EM_SETSEL, static_cast<WPARAM>(-1), static_cast<LPARAM>(-1));
    SendMessageW(richEdit, EM_SCROLLCARET, 0, 0);
    SendMessageW(richEdit, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(richEdit, nullptr, TRUE);
    return ranges;
}
