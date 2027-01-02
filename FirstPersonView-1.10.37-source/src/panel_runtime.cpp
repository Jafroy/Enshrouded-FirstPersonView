#include "panel_runtime.hpp"
#include <process.h>
#include <utility>
namespace client::panel {
namespace {
int anchor;
bool gameOwner(HWND window) noexcept {
 if(!window||!IsWindow(window)||!IsWindowVisible(window)||GetAncestor(window,GA_ROOT)!=window||
    GetWindow(window,GW_OWNER)||(GetWindowLongPtrW(window,GWL_STYLE)&WS_CHILD)||
    (GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TOOLWINDOW))return false;
 DWORD pid{};RECT rect{};
 GetWindowThreadProcessId(window,&pid);
 return pid==GetCurrentProcessId()&&GetClientRect(window,&rect)&&rect.right>=320&&rect.bottom>=200;
}
bool down(int key) noexcept {return key>0&&key<=255&&(GetAsyncKeyState(key)&0x8000)!=0;}
struct WindowState {
 std::atomic<HWND> window{};
 std::atomic<DWORD> threadId{};
 std::atomic_bool stopRequested{},done{};
};
struct WindowJob {Request request;std::shared_ptr<WindowState> state;};
unsigned __stdcall uiWorker(void* ptr) noexcept {
 std::unique_ptr<WindowJob> job(static_cast<WindowJob*>(ptr));
 runPanel(job->request,job->state->window,job->state->stopRequested);
 job->state->window.store(nullptr);job->state->done.store(true);
 return 0;
}
void requestStop(const std::shared_ptr<WindowState>& state) noexcept {
 if(!state)return;
 state->stopRequested.store(true);
 if(HWND window=state->window.load();window&&IsWindow(window)){
  DWORD pid{};const DWORD tid=GetWindowThreadProcessId(window,&pid);
  if(pid==GetCurrentProcessId()&&tid==state->threadId.load())PostMessageW(window,StopMessage,0,0);
 }
}
}
struct Controller::Shared {
 Shared(std::filesystem::path file,bool isKiln,int key,HMODULE module,std::atomic_bool& open)
   :configFile(std::move(file)),kiln(isKiln),menuVk(key),self(module),flag(&open){}
 ~Shared(){if(thread)CloseHandle(thread);}
 std::filesystem::path configFile;
 const bool kiln;
 const int menuVk;
 const HMODULE self;
 std::atomic_bool* flag; // module-pinned game atomic; accessed only under stateLock
 std::mutex stateLock;
 std::shared_ptr<WindowState> state;
 std::atomic_bool allowed{false},stop{};
 HANDLE thread{};
 HotkeyGate gate;
 void publish(bool opened) noexcept {if(flag)flag->store(opened);}
 bool startPanel(HWND owner) noexcept {
  try{
   if(stop||!allowed||GetForegroundWindow()!=owner||!gameOwner(owner))return false;
   auto next=std::make_shared<WindowState>();
   auto job=std::make_unique<WindowJob>(WindowJob{Request{owner,configFile,kiln,self,menuVk},next});
   unsigned tid{};
   const auto handle=_beginthreadex(nullptr,0,&uiWorker,job.get(),0,&tid);
   if(!handle)return false;
   next->threadId.store(DWORD(tid));job.release();CloseHandle(reinterpret_cast<HANDLE>(handle));
   state=std::move(next);return true;
  }catch(...){return false;}
 }
 void poll() noexcept {
  try{
   std::lock_guard guard(stateLock);
   if(stop||!allowed){
    requestStop(state);publish(false);gate.poll(false,false,false);
    if(state&&state->done.load())state.reset();
    return;
   }
   HWND owner=GetForegroundWindow();
   const bool foreground=gameOwner(owner);
   // No keyboard polling in other apps or while the panel itself has focus.
   const bool pressed=foreground&&down(menuVk);
   if(state&&state->done.load()){
    state.reset();
    if(foreground)gate.resync(pressed);else gate.poll(false,false,false);
    publish(false);return;
   }
   bool busy=bool(state);
   auto action=gate.poll(pressed,foreground,busy);
   if(action==HotkeyGate::Action::close)requestStop(state);
   if(action==HotkeyGate::Action::open)busy=startPanel(owner);
   publish(busy);
  }catch(...){}
 }
 void pause() noexcept {
  try{
   std::lock_guard guard(stateLock);
   allowed=false;gate.poll(false,false,false);requestStop(state);publish(false);
  }catch(...){}
 }
 void close() noexcept {
  try{
   std::lock_guard guard(stateLock);
   stop=true;allowed=false;requestStop(state);publish(false);flag=nullptr;
  }catch(...){stop=true;allowed=false;}
 }
};
unsigned __stdcall Controller::inputWorker(void* ptr) noexcept {
 std::unique_ptr<std::shared_ptr<Shared>> job(static_cast<std::shared_ptr<Shared>*>(ptr));
 auto value=std::move(*job);job.reset();
 // Standalone Shroudtopia's Update may run only every 500ms. A bounded,
 // lightweight sample every 25ms allows a normal key tap without input hooks.
 while(!value->stop.load()){
  value->poll();
  Sleep(value->allowed.load()?25:100);
 }
 value->close();
 return 0;
}
void Controller::configure(const std::filesystem::path& path,bool isKiln,int key,std::atomic_bool& openFlag) noexcept {
 try{
  std::lock_guard guard(lock);
  if(shared||path.empty()||key<1||key>255)return;
  HMODULE self{};
  // Pin before threads; no worker keeps a pointer to a Mod or loader context.
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
       reinterpret_cast<LPCWSTR>(&anchor),&self))return;
  auto next=std::make_shared<Shared>(path,isKiln,key,self,openFlag);
  auto job=std::make_unique<std::shared_ptr<Shared>>(next);
  const auto handle=_beginthreadex(nullptr,0,&Controller::inputWorker,job.get(),0,nullptr);
  if(!handle)return;
  next->thread=reinterpret_cast<HANDLE>(handle);job.release();shared=std::move(next);
 }catch(...){}
}
void Controller::tick() noexcept {
 try{std::lock_guard guard(lock);if(shared&&!shared->stop.load())shared->allowed.store(true);}catch(...){}
}
void Controller::pause() noexcept {
 try{std::lock_guard guard(lock);if(shared)shared->pause();}catch(...){}
}
void Controller::shutdown() noexcept {
 try{
  std::shared_ptr<Shared> prior;
  {std::lock_guard guard(lock);prior=std::move(shared);}
  if(prior){
   prior->close();
   // Only the input poller is waited on, not the independent UI worker.
   // Its shared state and the pinned module remain valid even if it is delayed.
   if(prior->thread)WaitForSingleObject(prior->thread,250);
  }
 }catch(...){}
}
}
