#include "modal.h"
#include "window.h"

#include <algorithm>

namespace {
constexpr int IdServiceZjx = 101;
constexpr int IdAccountZjx = 102;
constexpr int IdNextZjx = 103;
constexpr int IdBackZjx = 104;
constexpr int IdConfirmZjx = 105;
constexpr int IdCancelZjx = 106;

struct ServiceDialogStateZjx {
    HINSTANCE instance = nullptr;
    HWND parent = nullptr;
    HWND window = nullptr;
    HWND title = nullptr;
    HWND service = nullptr;
    HWND accountLabel = nullptr;
    HWND account = nullptr;
    HWND next = nullptr;
    HWND back = nullptr;
    HWND confirm = nullptr;
    HFONT font = nullptr;
    UINT dpi = 96;
    std::vector<ServiceType> services;
    UserZjx current;
    ServiceType selected = ServiceType::QQ;
    std::string accountId;
    bool wizard = false;
    bool accepted = false;
};

int scale(const ServiceDialogStateZjx& state, int value) {
    return MulDiv(value, static_cast<int>(state.dpi), 96);
}

HWND add(ServiceDialogStateZjx& state, DWORD exStyle, const wchar_t* type,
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

ServiceType selectedService(const ServiceDialogStateZjx& state) {
    const auto selected = SendMessageW(state.service, CB_GETCURSEL, 0, 0);
    if (selected == CB_ERR || static_cast<std::size_t>(selected) >= state.services.size()) {
        return state.services.front();
    }
    return state.services[static_cast<std::size_t>(selected)];
}

void showWizardPage(ServiceDialogStateZjx& state, bool confirmation) {
    ShowWindow(state.service, confirmation ? SW_HIDE : SW_SHOW);
    ShowWindow(state.next, confirmation ? SW_HIDE : SW_SHOW);
    ShowWindow(state.accountLabel, confirmation ? SW_SHOW : SW_HIDE);
    ShowWindow(state.account, confirmation ? SW_SHOW : SW_HIDE);
    ShowWindow(state.back, confirmation ? SW_SHOW : SW_HIDE);
    ShowWindow(state.confirm, confirmation ? SW_SHOW : SW_HIDE);
    if (!confirmation) {
        SetWindowTextW(state.title, L"请选择要开通的服务");
        SetFocus(state.service);
        return;
    }
    state.selected = selectedService(state);
    const bool shared = state.selected == ServiceType::QQ ||
                        state.selected == ServiceType::Weibo;
    const std::wstring description = L"即将开通 " + ServiceDirectoryZjx::displayName(state.selected) +
        (shared ? L"，该服务与 QQ 共享平台账号" : L"，请填写该服务账号");
    SetWindowTextW(state.title, description.c_str());
    SetWindowTextW(state.accountLabel, shared ? L"共享账号" : L"服务账号");
    SetWindowTextW(state.account, shared ? app_internal::wide(state.current.id()).c_str() : L"");
    SendMessageW(state.account, EM_SETREADONLY, shared ? TRUE : FALSE, 0);
    EnableWindow(state.account, !shared);
    SetFocus(shared ? state.confirm : state.account);
}

LRESULT CALLBACK dialogProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<ServiceDialogStateZjx*>(
        GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        state = static_cast<ServiceDialogStateZjx*>(
            reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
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
            state->title = add(*state, 0, L"STATIC",
                state->wizard ? L"请选择要开通的服务" : L"请选择目标群模式",
                SS_LEFT, 28, 26, 390, 54);
            state->service = add(*state, 0, L"COMBOBOX", L"",
                CBS_DROPDOWNLIST | WS_VSCROLL, 28, 86, 390, 220, IdServiceZjx);
            for (const auto service : state->services) {
                const std::wstring label = ServiceDirectoryZjx::displayName(service);
                SendMessageW(state->service, CB_ADDSTRING, 0,
                             reinterpret_cast<LPARAM>(label.c_str()));
            }
            SendMessageW(state->service, CB_SETCURSEL, 0, 0);
            state->accountLabel = add(*state, 0, L"STATIC", L"服务账号",
                                      SS_LEFT, 28, 90, 90, 30);
            state->account = add(*state, WS_EX_CLIENTEDGE, L"EDIT", L"",
                                 ES_AUTOHSCROLL, 128, 84, 290, 34, IdAccountZjx);
            state->next = add(*state, 0, L"BUTTON", state->wizard ? L"下一步" : L"确定",
                              BS_DEFPUSHBUTTON, 120, 150, 100, 38, IdNextZjx);
            state->back = add(*state, 0, L"BUTTON", L"上一步", 0,
                              45, 150, 100, 38, IdBackZjx);
            state->confirm = add(*state, 0, L"BUTTON", L"确认开通", BS_DEFPUSHBUTTON,
                                 170, 150, 110, 38, IdConfirmZjx);
            add(*state, 0, L"BUTTON", L"取消", 0,
                state->wizard ? 300 : 230, 150, 100, 38, IdCancelZjx);
            ShowWindow(state->accountLabel, SW_HIDE);
            ShowWindow(state->account, SW_HIDE);
            ShowWindow(state->back, SW_HIDE);
            ShowWindow(state->confirm, SW_HIDE);
            return 0;
        case WM_COMMAND:
            if (LOWORD(wParam) == IdNextZjx) {
                if (!state->wizard) {
                    state->selected = selectedService(*state);
                    state->accepted = true;
                    DestroyWindow(window);
                } else {
                    showWizardPage(*state, true);
                }
                return 0;
            }
            if (LOWORD(wParam) == IdBackZjx) {
                showWizardPage(*state, false);
                return 0;
            }
            if (LOWORD(wParam) == IdConfirmZjx) {
                state->accountId = text(state->account);
                if (state->accountId.empty()) {
                    MessageBoxW(window, L"服务账号不能为空。", L"输入错误",
                                MB_OK | MB_ICONWARNING);
                    return 0;
                }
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

bool runDialog(ServiceDialogStateZjx& state, const std::wstring& title) {
    const wchar_t* className = L"SocialPlatformServiceDialogZjx";
    state.dpi = app_internal::windowDpi(state.parent);
    const int width = scale(state, 470);
    const int height = scale(state, 250);
    if (!app_internal::showModal(state.instance, state.parent, className, dialogProc,
                                 title.c_str(), width, height, &state)) return false;
    return state.accepted;
}
}

bool OpenServiceDialogZjx::show(HINSTANCE instance, HWND parent,
                                const UserZjx& current, ServiceType& service,
                                std::string& accountId) {
    ServiceDialogStateZjx state;
    state.instance = instance;
    state.parent = parent;
    state.current = current;
    state.wizard = true;
    for (const auto candidate : ServiceDirectoryZjx::availableServices()) {
        if (!current.hasAccount(candidate)) state.services.push_back(candidate);
    }
    if (state.services.empty()) {
        MessageBoxW(parent, L"所有服务都已开通。", L"开通服务",
                    MB_OK | MB_ICONINFORMATION);
        return false;
    }
    if (!runDialog(state, L"开通服务")) return false;
    service = state.selected;
    accountId = state.accountId;
    return true;
}

bool ServiceSelectionDialogZjx::show(HINSTANCE instance, HWND parent,
                                     const std::wstring& title,
                                     const std::vector<ServiceType>& services,
                                     ServiceType& selected) {
    if (services.empty()) {
        MessageBoxW(parent, L"没有可选择的服务。", title.c_str(),
                    MB_OK | MB_ICONINFORMATION);
        return false;
    }
    ServiceDialogStateZjx state;
    state.instance = instance;
    state.parent = parent;
    state.services = services;
    if (!runDialog(state, title)) return false;
    selected = state.selected;
    return true;
}
