#include "framework.hpp"
#include "session.hpp"
#include <mutex>
#include <psapi.h>

namespace client {
using namespace framework;
using namespace std::filesystem;
static Links links;
static std::mutex lifecycle;
enum class Phase { NotInitialized, Initializing, Active, Deactivating, Inactive, Failed };
static Plugin* owner{};
class FirstPerson final:public Plugin {
 Phase phase=Phase::NotInitialized;
 bool kiln=false,initialized=false;
 Host* host{};
 path folder;
 void fail()noexcept{
  if(owner==this)game.stop();
  active=false;phase=Phase::Failed;
 }
 void start(){
  phase=Phase::Initializing;
  path exe=folder/L"enshrouded.exe";
  if(digest(exe)!=build::hash)return fail();
  if(kiln&&(host->shroudtopia.version!="0.1.1"||
     host->game.version!=std::string("sha256:")+build::hash))
    return fail();
  HMODULE module=GetModuleHandleW(nullptr);
  MODULEINFO info{};
  auto base=reinterpret_cast<Byte*>(module);
  const char* reason="module";
  const bool chain=kiln&&equipmentChain(folder/"kiln/state/hooks.json");
  if(!GetModuleInformation(GetCurrentProcess(),module,&info,sizeof info)||
     !verify(base,info.SizeOfImage,uintptr_t(base),reason,chain))
   return fail();
  if(!initialized){
   const auto& file=host->shroudtopia.config_file;
   if(kiln&&file.empty())return fail();
   path config=file.empty()?path("shroudtopia.json"):path(std::u8string(file.begin(),file.end()));
   if(config.is_relative())config=folder/config;
   if(kiln&&(!path(std::u8string(file.begin(),file.end())).is_absolute()||!exists(config)))return fail();
   game.config=readSettings(config,kiln);
   if(!game.config.enabled){phase=Phase::Inactive;return;}
   if(kiln&&host->config.GetBool&&!host->config.GetBool("FirstPersonView","active",false))
    return fail();
   HMODULE pinned{};
   if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&game),&pinned))return fail();
  for(size_t i=0;i<count;i++)game.native[i]=reinterpret_cast<Target>(base+build::sites[i].fn);
  static_assert(build::sites[9].at==0x442560&&build::sites[9].fn==build::sites[2].fn);
  static_assert(build::sites[10].at==0x276569&&build::sites[10].fn==build::sites[2].fn);
  static_assert(build::sites[11].at==0x3184df&&build::sites[11].fn==0x2ffff0);
  static_assert(build::sites[12].at==0x31852c&&build::sites[12].fn==0x2f8df0);
  static_assert(build::sites[13].at==0x318fe3&&build::sites[13].fn==build::sites[12].fn);
  static_assert(build::sites[14].at==0x117d18&&build::sites[14].fn==0xada30);
  static_assert(build::sites[count].fn==0x9c6710&&build::sites[count+1].fn==build::sites[count].fn&&
                build::sites[count+2].fn==0x9c6710&&build::sites[count+3].fn==0x25e500);
  game.stance.entityId=reinterpret_cast<Stance::IdFn>(base+build::sites[count].fn);
  game.body.access=reinterpret_cast<BodyTurn::Access>(base+build::sites[count+3].fn);
   initialized=true;
  }
  if(!links.install(base,callbacks(),reason,game.config.turn)||!links.intact(game.config.turn)){
   links.restore();
   return fail();
  }
  game.live=true;active=true;phase=Phase::Active;
 }
 void stop(){
  if(phase!=Phase::Active)return;
  phase=Phase::Deactivating;active=false;game.stop();
  if(!links.restore())return fail();
  phase=Phase::Inactive;
 }
public:
 Info GetMetaData()override{return {"FirstPersonView","First-person camera for Enshrouded",FPV_VERSION,"FPV Project","0.1.1",true,false};}
 void Load(Host* h)override{
  std::lock_guard lock(lifecycle);
  if(!h||host||owner||!h->game.isClient||h->game.isServer)return;
  owner=this;host=h;loaded=true;
  try{
   wchar_t name[32768];
   DWORD n=GetModuleFileNameW(nullptr,name,DWORD(std::size(name)));
   if(!n||n>=std::size(name)||_wcsicmp(path(name).filename().c_str(),L"enshrouded.exe")!=0)
    return fail();
   folder=path(name).parent_path();
   kiln=GetModuleHandleW(L"kiln-shroudtopia.dll")&&h->game.version.starts_with("sha256:");
   phase=Phase::Inactive;
  }catch(...){fail();}
 }
 void Activate(Host* h)override{
  std::lock_guard lock(lifecycle);
  if(!h||host!=h||phase!=Phase::Inactive)return;
  try{start();}
  catch(...){if(initialized)links.restore();fail();}
 }
 void Deactivate(Host* h)override{
  std::lock_guard lock(lifecycle);
  if(h&&h==host)stop();
 }
 void Unload(Host* h)override{
  std::lock_guard lock(lifecycle);
  if(!h||host!=h)return;
  stop();loaded=false;owner=nullptr;host=nullptr;
 }
 void Update(Host* h)override{
  if(h!=host||!active||!game.live)return;
  if(!game.config.hud||!game.on)return;
  HWND w=GetForegroundWindow();RECT r{};DWORD pid=0;
  GetWindowThreadProcessId(w,&pid);
  if(pid==GetCurrentProcessId()&&GetClientRect(w,&r)){
   game.width=r.right;game.height=r.bottom;
  }
 }
};
}
extern "C" __declspec(dllexport) framework::Plugin* CreateModInstance(){
 return new client::FirstPerson;
}
