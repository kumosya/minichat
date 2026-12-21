#include "modal.h"
#include "user.h"
#include "window.h"

#include <commdlg.h>

#include <array>
#include <vector>

namespace {
enum ControlId {
    IdDefaultBase = 100,
    IdCustom = 200,
    IdCopy,
    IdSave,
    IdModify,
    IdClose,
    IdCancel
};

struct DialogStateZjx {
    HINSTANCE instance = nullptr;
    HWND parent = nullptr;
    HWND window = nullptr;
    HWND preview = nullptr;
    HWND custom = nullptr;
    HWND copy = nullptr;
    HWND save = nullptr;
    HWND modify = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    std::vector<HBITMAP> bitmaps;
    std::string current;
    std::string selected;
    bool chooser = false;
    bool allowModify = false;
    bool changed = false;
    bool accepted = false;
    unsigned int frameIndex = 0;
    unsigned int frameCount = 1;
};

int scaled(const DialogStateZjx& state, int value) {
    return MulDiv(value, static_cast<int>(state.dpi), 96);
}

HWND add(DialogStateZjx& state, const wchar_t* type, const wchar_t* caption,
         DWORD style, int x, int y, int width, int height, int id) {
    HWND control = CreateWindowExW(0, type, caption, WS_CHILD | WS_VISIBLE | style,
                                   scaled(state, x), scaled(state, y), scaled(state, width),
                                   scaled(state, height), state.window,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                   state.instance, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(state.font), TRUE);
    return control;
}

void setPreview(DialogStateZjx& state, const std::string& path) {
    if (state.preview) {
        state.frameCount = AvatarUtilsZjx::frameCount(path);
        const auto bitmap = AvatarUtilsZjx::circularBitmap(
            path, L"我", scaled(state, 220), state.frameIndex);
        if (bitmap) {
            const auto old = reinterpret_cast<HBITMAP>(SendMessageW(
                state.preview, STM_SETIMAGE, IMAGE_BITMAP, reinterpret_cast<LPARAM>(bitmap)));
            if (old) DeleteObject(old);
        }
    }
}

void selectPreview(DialogStateZjx& state, const std::string& path) {
    state.current = path;
    state.frameIndex = 0;
    setPreview(state, path);
    if (state.frameCount > 1) SetTimer(state.window, 1, 100, nullptr);
    else KillTimer(state.window, 1);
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
            state->font = CreateFontW(-MulDiv(12, static_cast<int>(state->dpi), 72),
                                      0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            state->preview = add(*state, L"STATIC", L"", SS_BITMAP | SS_CENTERIMAGE,
                                 20, 18, 240, 240, 1);
            setPreview(*state, state->current);
            if (state->frameCount > 1) SetTimer(window, 1, 100, nullptr);
            if (state->chooser) {
                const auto defaults = AvatarUtilsZjx::defaultAvatars();
                for (std::size_t index = 0; index < defaults.size(); ++index) {
                    HWND button = add(*state, L"BUTTON", L"", BS_BITMAP,
                                      285 + static_cast<int>(index % 3) * 92,
                                      24 + static_cast<int>(index / 3) * 92,
                                      78, 78, IdDefaultBase + static_cast<int>(index));
                    const auto bitmap = AvatarUtilsZjx::circularBitmap(
                        defaults[index], L"我", scaled(*state, 64));
                    state->bitmaps.push_back(bitmap);
                    SendMessageW(button, BM_SETIMAGE, IMAGE_BITMAP,
                                 reinterpret_cast<LPARAM>(bitmap));
                }
                state->custom = add(*state, L"BUTTON", L"从本地选择图片", 0,
                                    285, 215, 262, 38, IdCustom);
                add(*state, L"BUTTON", L"确定", BS_DEFPUSHBUTTON, 285, 270, 90, 38, IdClose);
                add(*state, L"BUTTON", L"取消", 0, 385, 270, 90, 38, IdCancel);
            } else {
                state->copy = add(*state, L"BUTTON", L"复制", 0, 20, 275, 100, 38, IdCopy);
                state->save = add(*state, L"BUTTON", L"保存", 0, 135, 275, 100, 38, IdSave);
                if (state->allowModify) {
                    state->modify = add(*state, L"BUTTON", L"修改头像", 0, 250, 275, 100, 38, IdModify);
                }
                add(*state, L"BUTTON", L"关闭", 0, 365, 275, 100, 38, IdClose);
            }
            return 0;
        case WM_TIMER:
            if (wParam == 1 && state->frameCount > 1) {
                state->frameIndex = (state->frameIndex + 1) % state->frameCount;
                setPreview(*state, state->current);
            }
            return 0;
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            if (state->chooser && id >= IdDefaultBase && id < IdDefaultBase + 6) {
                state->selected = "default:" + std::to_string(id - IdDefaultBase + 1);
                selectPreview(*state, state->selected);
            } else if (state->chooser && id == IdCustom) {
                wchar_t path[MAX_PATH]{};
                OPENFILENAMEW dialog{};
                dialog.lStructSize = sizeof(dialog);
                dialog.hwndOwner = window;
                dialog.lpstrFile = path;
                dialog.nMaxFile = MAX_PATH;
                dialog.lpstrFilter = L"头像图片\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0所有文件\0*.*\0";
                dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
                if (GetOpenFileNameW(&dialog)) {
                    state->selected = app_internal::utf8(path);
                    selectPreview(*state, state->selected);
                    SetWindowTextW(state->custom, L"已选择自定义图片");
                }
            } else if (!state->chooser && id == IdCopy) {
                const auto bitmap = AvatarUtilsZjx::circularBitmap(state->current, L"我", 220);
                AvatarUtilsZjx::copyBitmap(window, bitmap);
                if (bitmap) DeleteObject(bitmap);
            } else if (!state->chooser && id == IdSave) {
                wchar_t path[MAX_PATH] = L"avatar.bmp";
                OPENFILENAMEW dialog{};
                dialog.lStructSize = sizeof(dialog);
                dialog.hwndOwner = window;
                dialog.lpstrFile = path;
                dialog.nMaxFile = MAX_PATH;
                dialog.lpstrFilter = L"BMP 图片\0*.bmp\0";
                dialog.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
                if (GetSaveFileNameW(&dialog)) {
                    const auto bitmap = AvatarUtilsZjx::circularBitmap(state->current, L"我", 220);
                    AvatarUtilsZjx::saveBitmap(bitmap, path);
                    if (bitmap) DeleteObject(bitmap);
                }
            } else if (!state->chooser && id == IdModify && state->allowModify) {
                AvatarDialogZjx::choose(state->instance, window, state->current, state->selected);
                if (!state->selected.empty()) {
                    state->changed = true;
                    selectPreview(*state, state->selected);
                }
            } else if (state->chooser && id == IdClose) {
                state->accepted = true;
                DestroyWindow(window);
            } else if (id == IdClose || (state->chooser && id == IdCancel)) {
                DestroyWindow(window);
            }
            return 0;
        }
        case WM_CLOSE:
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            KillTimer(window, 1);
            if (state->preview) {
                const auto previewBitmap = reinterpret_cast<HBITMAP>(
                    SendMessageW(state->preview, STM_GETIMAGE, IMAGE_BITMAP, 0));
                if (previewBitmap) DeleteObject(previewBitmap);
            }
            for (const auto bitmap : state->bitmaps) if (bitmap) DeleteObject(bitmap);
            if (state->font) DeleteObject(state->font);
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

bool runDialog(HINSTANCE instance, HWND parent, DialogStateZjx& state, const wchar_t* title,
               int width, int height) {
    const wchar_t* className = L"SocialPlatformAvatarDialogZjx";
    state.dpi = app_internal::windowDpi(parent);
    const int scaledWidth = scaled(state, width);
    const int scaledHeight = scaled(state, height);
    if (!app_internal::showModal(instance, parent, className, dialogProc,
                                 title, scaledWidth, scaledHeight, &state)) return false;
    return state.changed;
}
}

bool AvatarDialogZjx::choose(HINSTANCE instance, HWND parent, const std::string& current,
                             std::string& selected) {
    DialogStateZjx state;
    state.instance = instance;
    state.parent = parent;
    state.current = current.empty() ? "default:1" : current;
    state.selected = state.current;
    state.chooser = true;
    runDialog(instance, parent, state, L"选择头像", 580, 350);
    if (!state.accepted || state.selected.empty()) return false;
    selected = state.selected;
    return true;
}

bool AvatarDialogZjx::show(HINSTANCE instance, HWND parent, const std::string& avatarPath,
                           bool allowModify, std::string& modifiedAvatar) {
    DialogStateZjx state;
    state.instance = instance;
    state.parent = parent;
    state.current = avatarPath.empty() ? "default:1" : avatarPath;
    state.allowModify = allowModify;
    const bool changed = runDialog(instance, parent, state, L"查看头像", 500, 360);
    if (changed) modifiedAvatar = state.current;
    return changed;
}
