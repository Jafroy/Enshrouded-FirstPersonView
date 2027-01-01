#pragma once
#include "panel_ui.hpp"
#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>

namespace client::panel {
// No global hotkey or input hook: only sampled while the verified game window
// owns foreground. Resync after focus loss avoids replaying a held key.
class HotkeyGate {
public:
 enum class Action { none, open, close };
 Action poll(bool down,bool gameForeground,bool busy) noexcept {
  if(!gameForeground){suspended=true;return Action::none;}
  if(suspended){resync(down);return Action::none;}
  const bool rising=down&&!held;held=down;
  if(!rising)return Action::none;
  return busy?Action::close:Action::open;
 }
 void resync(bool down) noexcept {held=down;suspended=false;}
private:
 bool held=false,suspended=true;
};
class Controller {
public:
 Controller()=default;
 ~Controller(){shutdown();}
 Controller(const Controller&)=delete;
 Controller& operator=(const Controller&)=delete;
 // Configuration is fixed until game restart. The input thread updates only
 // the panel-open atomic, not any live camera setting.
 void configure(const std::filesystem::path&,bool kiln,int menuVk,std::atomic_bool& openFlag) noexcept;
 void tick() noexcept;  // resume if the host re-enables; input poll is independent of host cadence
 void pause() noexcept; // hide panel and stop observing input while deactivated
 void shutdown() noexcept;
private:
 struct Shared;
 static unsigned __stdcall inputWorker(void*) noexcept;
 std::mutex lock;
 std::shared_ptr<Shared> shared;
};
}
