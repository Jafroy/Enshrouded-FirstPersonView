#include "panel_runtime.hpp"
#include <iostream>
#include <filesystem>
#include <atomic>
namespace client::panel {
std::atomic_uint panelInvocations{};
void runPanel(const Request&,std::atomic<HWND>& window,std::atomic_bool&) noexcept {
 ++panelInvocations;window.store(nullptr); // never opens a window / steals focus in this test
}
}
using client::panel::HotkeyGate;
using Action=HotkeyGate::Action;
#define CHECK(x) do{if(!(x)){std::cerr<<#x<<"\n";return 1;}}while(false)
int main(){
 HotkeyGate key;
 CHECK(key.poll(true,false,false)==Action::none); // another process
 CHECK(key.poll(true,true,false)==Action::none); // no edge from focus change
 CHECK(key.poll(false,true,false)==Action::none);
 CHECK(key.poll(true,true,false)==Action::open);
 CHECK(key.poll(true,true,true)==Action::none); // held key, no repeat
 CHECK(key.poll(false,false,true)==Action::none);
 CHECK(key.poll(true,false,true)==Action::none); // panel handles own key
 CHECK(key.poll(false,true,true)==Action::none);
 CHECK(key.poll(true,true,true)==Action::close);
 key.resync(true);
 CHECK(key.poll(true,true,false)==Action::none); // no reopen on the closing press
 CHECK(key.poll(false,true,false)==Action::none);
 CHECK(key.poll(true,true,false)==Action::open);
 // Simulate ordinary short taps between half-second loader Update callbacks.
 HotkeyGate fast;CHECK(fast.poll(false,true,false)==Action::none);
 CHECK(fast.poll(true,true,false)==Action::open);
 CHECK(fast.poll(false,true,true)==Action::none);
 CHECK(fast.poll(true,true,true)==Action::close);
 CHECK(fast.poll(false,false,false)==Action::none);
 CHECK(fast.poll(true,true,false)==Action::none);
 CHECK(fast.poll(false,true,false)==Action::none);
 // Real polling lifecycle tested with no visible UI, fake config pathname,
 // and a stub window function. The controller does not open/read that path.
 std::atomic_bool opened{};client::panel::Controller controller;
 auto dummy=std::filesystem::temp_directory_path()/L"fpv-hotkey-lifecycle-unused.json";
 controller.configure(dummy,false,VK_F8,opened);
 Sleep(75);CHECK(!opened&&client::panel::panelInvocations.load()==0); // inactive
 controller.tick();Sleep(75);controller.pause();CHECK(!opened);
 controller.tick();Sleep(75);controller.pause();CHECK(!opened);
 controller.shutdown();CHECK(!opened);
 std::cout<<"OK panel hotkey: focus, edge, short taps, close latch, inactive and resume/shutdown lifecycle (no window)\n";
}
