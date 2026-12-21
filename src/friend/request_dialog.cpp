#include "modal.h"
#include "core.h"
#include "window_text.h"
#include "friend.h"

#include <string>
#include <vector>

namespace {
enum ControlId { IdRequests = 101, IdAccept, IdReject, IdClose };

// 转换编码
using app_internal::wide;

struct DialogStateZjx {
    HINSTANCE instance = nullptr;
    HWND parent = nullptr;
    HWND window = nullptr;
    HWND list = nullptr;
    HWND emptyText = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    SocialPlatformZjx* platform = nullptr;
    std::vector<FriendRequestZjx> requests;
    bool changed = false;
};


// 建立控件
HWND addControl(DialogStateZjx& state, DWORD exStyle, const wchar_t* type, const wchar_t* caption,
                DWORD style, int x, int y, int width, int height, int id = 0) {
    const auto scale = [&](int value) { return MulDiv(value, static_cast<int>(state.dpi), 96); };
    HWND control = CreateWindowExW(exStyle, type, caption, WS_CHILD | WS_VISIBLE | style,
                                   scale(x), scale(y), scale(width), scale(height), state.window,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                   state.instance, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(state.font), TRUE);
    return control;
}

// 刷新状态
void refresh(DialogStateZjx& state) {
    state.requests = state.platform->contacts.friendRequests();
    SendMessageW(state.list, LB_RESETCONTENT, 0, 0);
    for (std::size_t index = 0; index < state.requests.size(); ++index) {
        const auto& request = state.requests[index];
        std::wstring type;
        switch (request.type()) {
            case VerificationType::Friend: type = L"好友邀请"; break;
            case VerificationType::GroupJoin: type = L"入群申请"; break;
            case VerificationType::GroupInvite: type = L"群聊邀请"; break;
            case VerificationType::GroupInviteApproval: type = L"拉人审批"; break;
        }
        std::wstring row = L"[" + type + L"] " + wide(request.fromUserId()) + L"（" +
                           ServiceDirectoryZjx::displayName(request.service()) + L"）";
        if (!request.groupId().empty()) row += L"  群 " + wide(request.groupId());
        if (!request.targetUserId().empty() && request.targetUserId() != request.fromUserId()) {
            row += L"  目标 " + wide(request.targetUserId());
        }
        if (!request.remark().empty()) row += L"  " + wide(request.remark());
        row += L"  " +
                           DateTimeZjx::formatDateTime(request.createdTimestamp());
        const auto item = SendMessageW(state.list, LB_ADDSTRING, 0,
                                       reinterpret_cast<LPARAM>(row.c_str()));
        SendMessageW(state.list, LB_SETITEMDATA, item, static_cast<LPARAM>(index));
    }
    ShowWindow(state.emptyText, state.requests.empty() ? SW_SHOW : SW_HIDE);
}

void handleRequest(DialogStateZjx& state, bool accept) {
    const auto selected = SendMessageW(state.list, LB_GETCURSEL, 0, 0);
    if (selected == LB_ERR) {
        MessageBoxW(state.window, L"请先选择一条验证消息。", L"验证消息",
                    MB_OK | MB_ICONWARNING);
        return;
    }
    const auto index = static_cast<std::size_t>(
        SendMessageW(state.list, LB_GETITEMDATA, selected, 0));
    if (index >= state.requests.size()) return;
    const auto& request = state.requests[index];
    const auto result = state.platform->handleVerificationRequest(request, accept);
    MessageBoxW(state.window, wide(result.second).c_str(), result.first ? L"操作成功" : L"操作失败",
                MB_OK | (result.first ? MB_ICONINFORMATION : MB_ICONWARNING));
    if (result.first) {
        state.changed = true;
        refresh(state);
    }
}

LRESULT CALLBACK dialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<DialogStateZjx*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        state = static_cast<DialogStateZjx*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        state->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (!state) return DefWindowProcW(window, message, wParam, lParam);
    switch (message) {
        case WM_CREATE:
            state->font = CreateFontW(-MulDiv(12, static_cast<int>(state->dpi), 72), 0, 0, 0,
                                      FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                      DEFAULT_PITCH, L"Microsoft YaHei UI");
            addControl(*state, 0, L"STATIC", L"收到的验证消息", SS_LEFT,
                       24, 20, 250, 28);
            state->list = addControl(*state, WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                                     WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                                     24, 54, 552, 240, IdRequests);
            state->emptyText = addControl(*state, 0, L"STATIC", L"当前没有待处理的验证消息。",
                                          SS_CENTER, 120, 146, 360, 28);
            addControl(*state, 0, L"BUTTON", L"同意", BS_DEFPUSHBUTTON,
                       124, 315, 105, 38, IdAccept);
            addControl(*state, 0, L"BUTTON", L"拒绝", 0, 247, 315, 105, 38, IdReject);
            addControl(*state, 0, L"BUTTON", L"关闭", 0, 370, 315, 105, 38, IdClose);
            refresh(*state);
            return 0;
        case WM_COMMAND:
            if (LOWORD(wParam) == IdAccept) handleRequest(*state, true);
            else if (LOWORD(wParam) == IdReject) handleRequest(*state, false);
            else if (LOWORD(wParam) == IdClose) DestroyWindow(window);
            return 0;
        case WM_CLOSE:
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            DeleteObject(state->font);
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}

FriendRequestDialogZjx::FriendRequestDialogZjx(HINSTANCE instance, HWND parent, SocialPlatformZjx& platform)
    : instance_(instance), parent_(parent), platform_(platform) {}

bool FriendRequestDialogZjx::show() {
    const wchar_t* className = L"SocialPlatformFriendRequestDialog";
    DialogStateZjx state;
    state.instance = instance_;
    state.parent = parent_;
    state.platform = &platform_;
    state.dpi = app_internal::windowDpi(parent_);
    const int width = MulDiv(620, static_cast<int>(state.dpi), 96);  // a*b/c
    const int height = MulDiv(420, static_cast<int>(state.dpi), 96);
    if (!app_internal::showModal(instance_, parent_, className, dialogProc,
                                 L"验证消息", width, height, &state)) return false;
    return state.changed;
}
