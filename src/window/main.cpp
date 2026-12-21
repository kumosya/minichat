#include "window.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <stdexcept>
#include <filesystem>
#include <cstring>

namespace {
/* 在创建窗口前设置进程的 DPI 感知方式，让界面使用当前屏幕的缩放比例。
 * 动态查找 SetProcessDpiAwarenessContext，支持时启用每显示器 V2 模式。
 * 句柄值 -4 对应该模式的 Windows 预定义常量，兼容路径使用 SetProcessDPIAware。
 * 控件的具体尺寸仍由主窗口读取 DPI 后通过 scaled 换算。
 */
void enableHighDpi() {
    using SetDpiContext = BOOL(WINAPI*)(HANDLE);
    const HMODULE user32 = GetModuleHandleW(L"user32.dll");
    const FARPROC procedure = GetProcAddress(user32, "SetProcessDpiAwarenessContext");
    SetDpiContext setContext = nullptr;
    static_assert(sizeof(setContext) == sizeof(procedure));
    std::memcpy(&setContext, &procedure, sizeof(setContext));
    if (!setContext || !setContext(reinterpret_cast<HANDLE>(-4))) {
        SetProcessDPIAware();
    }
}

// 运行数据始终和程序放在一起。项目中生成的程序位于 build，因此数据保存在 build/data。
std::filesystem::path dataRoot() {
    std::wstring executable(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, executable.data(),
                                             static_cast<DWORD>(executable.size()));
    if (!length || length >= executable.size()) throw std::runtime_error("Cannot locate executable");
    executable.resize(length);
    return std::filesystem::path(executable).parent_path() / "data";
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    enableHighDpi();    // 让窗口在 Windows 设置为 125%、150%、200% 等缩放比例时，文字和控件保持清晰，并按合适尺寸显示。
                        // 我的电脑是150%缩放，若不启用高DPI支持，窗口会变得很小，文字和控件也会模糊。
    try {
        SocialPlatformZjx platform(dataRoot());
        AppWindowZjx application(instance, platform);   // 传入 wWinMain 的 instance 参数，确保窗口类注册和窗口创建使用同一个实例句柄。
                                                        // 并传入 SocialPlatformZjx 对象，确保窗口可以访问平台的功能。
        return application.run(showCommand);
    } catch (const std::exception& error) { // 捕获异常，显示错误信息
        MessageBoxA(nullptr, error.what(), "Startup error", MB_OK | MB_ICONERROR);
        return 1;
    }
}
