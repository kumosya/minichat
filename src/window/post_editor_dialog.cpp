#include "modal.h"
#include "window.h"

#include <commdlg.h>

namespace {
enum ControlIdZjx {
    IdContentZjx = 101,
    IdVisibilityZjx,
    IdChooseImageZjx,
    IdClearImageZjx,
    IdSaveZjx,
    IdCancelZjx
};

struct PostEditorStateZjx {
    HINSTANCE instance = nullptr;
    HWND parent = nullptr;
    HWND window = nullptr;
    HWND content = nullptr;
    HWND visibility = nullptr;
    HWND imageLabel = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    ServiceType service = ServiceType::QQ;
    const SocialPostZjx* existing = nullptr;
    bool allowImage = true;
    std::string contentValue;
    std::string imagePath;
    PostVisibility visibilityValue = PostVisibility::Friends;
    bool accepted = false;
};

int scale(const PostEditorStateZjx& state, int value) {
    return MulDiv(value, static_cast<int>(state.dpi), 96);
}

HWND add(PostEditorStateZjx& state, DWORD exStyle, const wchar_t* type,
         const wchar_t* caption, DWORD style, int x, int y, int width,
         int height, int id = 0) {
    HWND control = CreateWindowExW(
        exStyle, type, caption, WS_CHILD | WS_VISIBLE | style,
        scale(state, x), scale(state, y), scale(state, width), scale(state, height),
        state.window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        state.instance, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(state.font), TRUE);
    return control;
}

using app_internal::text;

void refreshImageLabel(PostEditorStateZjx& state) {
    std::wstring label = state.imagePath.empty()
        ? L"未选择图片"
        : L"已选择  " + app_internal::wide(
              std::filesystem::u8path(state.imagePath).filename().u8string());
    SetWindowTextW(state.imageLabel, label.c_str());
}

LRESULT CALLBACK dialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<PostEditorStateZjx*>(
        GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        state = static_cast<PostEditorStateZjx*>(
            reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        state->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (!state) return DefWindowProcW(window, message, wParam, lParam);
    switch (message) {
        case WM_CREATE: {
            state->font = CreateFontW(-MulDiv(12, static_cast<int>(state->dpi), 72),
                                      0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            add(*state, 0, L"STATIC", L"动态内容", SS_LEFT, 24, 20, 100, 28);
            state->content = add(*state, WS_EX_CLIENTEDGE, L"EDIT",
                state->existing ? app_internal::wide(state->existing->content()).c_str() : L"",
                ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL,
                24, 52, 500, 160, IdContentZjx);
            add(*state, 0, L"STATIC", L"可见范围", SS_LEFT, 24, 232, 90, 28);
            state->visibility = add(*state, 0, L"COMBOBOX", L"",
                CBS_DROPDOWNLIST | WS_VSCROLL, 120, 226, 150, 150, IdVisibilityZjx);
            // 把枚举值和选项绑定，保存时直接读取，避免不同服务的下拉框下标含义不同。
            const auto& policy = feedPolicy(state->service);
            const auto selected = state->existing ? state->existing->visibility() : policy.defaultVisibility();
            int visibilityIndex = 0;
            for (const auto choice : policy.choices()) {
                const auto* label = choice == PostVisibility::Public ? L"公开" :
                    (choice == PostVisibility::Friends ? L"好友可见" : L"仅自己");
                const auto index = SendMessageW(state->visibility, CB_ADDSTRING, 0,
                                                reinterpret_cast<LPARAM>(label));
                SendMessageW(state->visibility, CB_SETITEMDATA, index, static_cast<LPARAM>(choice));
                if (choice == selected) visibilityIndex = static_cast<int>(index);
            }
            if (state->existing) state->imagePath = state->existing->imagePath();
            SendMessageW(state->visibility, CB_SETCURSEL, visibilityIndex, 0);
            HWND chooseImage = add(*state, 0, L"BUTTON", L"选择图片", 0,
                                   290, 226, 100, 36, IdChooseImageZjx);
            HWND clearImage = add(*state, 0, L"BUTTON", L"清除图片", 0,
                                  400, 226, 100, 36, IdClearImageZjx);
            state->imageLabel = add(*state, 0, L"STATIC", L"", SS_LEFT | SS_NOPREFIX,
                                    24, 278, 500, 30);
            refreshImageLabel(*state);
            if (!state->allowImage) {
                ShowWindow(chooseImage, SW_HIDE);
                ShowWindow(clearImage, SW_HIDE);
                ShowWindow(state->imageLabel, SW_HIDE);
            }
            add(*state, 0, L"BUTTON", state->existing ? L"保存修改" : L"发布",
                BS_DEFPUSHBUTTON, 170, 325, 110, 40, IdSaveZjx);
            add(*state, 0, L"BUTTON", L"取消", 0,
                300, 325, 100, 40, IdCancelZjx);
            SetFocus(state->content);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wParam) == IdChooseImageZjx) {
                wchar_t fileName[MAX_PATH]{};
                OPENFILENAMEW dialog{};
                dialog.lStructSize = sizeof(dialog);
                dialog.hwndOwner = window;
                dialog.lpstrFile = fileName;
                dialog.nMaxFile = MAX_PATH;
                dialog.lpstrFilter = L"图片文件\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0所有文件\0*.*\0";
                dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
                if (GetOpenFileNameW(&dialog)) {
                    state->imagePath = app_internal::utf8(fileName);
                    refreshImageLabel(*state);
                }
                return 0;
            }
            if (LOWORD(wParam) == IdClearImageZjx) {
                state->imagePath.clear();
                refreshImageLabel(*state);
                return 0;
            }
            if (LOWORD(wParam) == IdSaveZjx) {
                state->contentValue = text(state->content);
                if (state->contentValue.empty() && state->imagePath.empty()) {
                    MessageBoxW(window, L"文字和图片不能同时为空。", L"输入错误",
                                MB_OK | MB_ICONWARNING);
                    return 0;
                }
                const int selected = static_cast<int>(
                    SendMessageW(state->visibility, CB_GETCURSEL, 0, 0));
                if (selected == CB_ERR) return 0;
                state->visibilityValue = static_cast<PostVisibility>(
                    SendMessageW(state->visibility, CB_GETITEMDATA, selected, 0));
                state->accepted = true;
                DestroyWindow(window);
                return 0;
            }
            if (LOWORD(wParam) == IdCancelZjx) {
                DestroyWindow(window);
                return 0;
            }
            break;
        case WM_CLOSE:
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            if (state->font) DeleteObject(state->font);
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}

bool PostEditorDialogZjx::show(HINSTANCE instance, HWND parent, ServiceType service,
                               const SocialPostZjx* existing, bool allowImage,
                               std::string& content,
                               std::string& imagePath, PostVisibility& visibility) {
    const wchar_t* className = L"SocialPlatformPostEditorDialogZjx";
    PostEditorStateZjx state;
    state.instance = instance;
    state.parent = parent;
    state.service = service;
    state.existing = existing;
    state.allowImage = allowImage;
    state.dpi = app_internal::windowDpi(parent);
    const int width = scale(state, 570);
    const int height = scale(state, 430);
    const wchar_t* title = existing ? L"编辑动态"
                                    : (allowImage ? L"发布动态" : L"转发动态");
    if (!app_internal::showModal(instance, parent, className, dialogProc,
                                 title, width, height, &state)) return false;
    if (!state.accepted) return false;
    content = state.contentValue;
    imagePath = state.imagePath;
    visibility = state.visibilityValue;
    return true;
}
