#pragma once
#include <windows.h>
#include <atomic>
#include <filesystem>
namespace client::panel {
struct Request {
 HWND owner{};
 std::filesystem::path configFile;
 bool kiln{};
 HINSTANCE module{};
 int menuVk{};
};
inline constexpr UINT StopMessage=WM_APP+0x46;
void runPanel(const Request&,std::atomic<HWND>& window,std::atomic_bool& stopRequested) noexcept;
}

