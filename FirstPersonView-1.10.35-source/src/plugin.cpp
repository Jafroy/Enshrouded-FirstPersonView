#include "framework.hpp"
#include "kiln_ready.hpp"
#include "session.hpp"
#include "panel_runtime.hpp"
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
 bool kiln=false,initialized=false,alternate=false,ownedPivot=false; PivotEntry pivotEntry{}; bool reportedHit=false,reportedMiss=false;
 Host* host{};
 path folder;
 fpv::kiln::ReadyGate readiness;
 panel::Controller settingsPanel;
 bool timedOut=false;
 uintptr_t acceptedForeign=0;
 ULONGLONG lastCheck=0;
 bool knownRuntime()const{
  struct Known {const wchar_t* name;const wchar_t* relative;const char* hash;};
  const Known modules[]={
   {L"kiln-core.dll",L"kiln/kiln-core.dll","fdfe3a9f2174ced15ce1dd12ea033e2897920bd958fee6733025a5af3e4c0bd1"},
   {L"kiln-shroudtopia.dll",L"kiln/plugins/kiln-shroudtopia.dll","f239e8df8e654dcb21828552066dc2a443f0927e325a561eb2fddb7e6db25a42"},
   {L"kiln-types.dll",L"kiln/services/kiln-types.dll","8a86e1716cdd30879631a08e530e4ef700626de9435b5710d975e7ac03dc298c"}};
  for(const auto&m:modules){
   auto module=GetModuleHandleW(m.name);if(!module)return false;
   wchar_t name[32768];auto n=GetModuleFileNameW(module,name,DWORD(std::size(name)));
   if(!n||n>=std::size(name))return false;
   std::error_code ec;if(!std::filesystem::equivalent(path(name),folder/m.relative,ec)||ec||digest(path(name))!=m.hash)return false;
  }return true;
 }
 bool knownGreeneyeRuntime()const{
  auto module=GetModuleHandleW(L"kiln-greeneye.dll");if(!module)return false;
  wchar_t name[32768];auto n=GetModuleFileNameW(module,name,DWORD(std::size(name)));
  if(!n||n>=std::size(name))return false;
  std::error_code ec;
  return std::filesystem::equivalent(path(name),folder/L"kiln/plugins/kiln-greeneye.dll",ec)&&!ec&&
   digest(path(name))=="058ab20d1f496541e4b13835d77448e83755cd011a1034b7032512729896d541";
 }
 void note(const char* msg)noexcept{try{if(host&&host->Log)host->Log(msg);}catch(...){}}
 void fail(const char* why="unspecified")noexcept{ if(host&&host->Log){try{std::string note="FPV local diagnostic: ";note+=why;host->Log(note.c_str());}catch(...){}}
  if(owner==this)game.stop();
  settingsPanel.pause();active=false;phase=Phase::Failed;
 }
 void start(const fpv::kiln::MapResult& map){
  phase=Phase::Initializing;
  path exe=folder/L"enshrouded.exe";
  if(digest(exe)!=build::hash)return fail("disk hash");
  if(kiln&&(host->shroudtopia.version!="0.1.1"||
     host->game.version!=std::string("sha256:")+build::hash))
    return fail("Kiln host check");
  HMODULE module=GetModuleHandleW(nullptr);
  MODULEINFO info{};
  auto base=reinterpret_cast<Byte*>(module);
  const char* reason="module";
  const bool chain=kiln&&map.equipment; if(host->Log)host->Log(chain?"FPV local diagnostic: equipment chain recognized":"FPV local diagnostic: equipment chain absent");
  if(!GetModuleInformation(GetCurrentProcess(),module,&info,sizeof info))return fail("module info");
  // Compatibility is deliberately restricted to the independently verified exact
  // runtime and a current owner-confirmed map. All unknown combinations use the original checks.
  const bool verifiedRuntime=kiln&&map.exactRuntimeMap&&knownRuntime();
  const unsigned sys=verifiedRuntime?map.systems:0;
  const bool confirmedGreeneye=verifiedRuntime&&map.mapRelay&&knownGreeneyeRuntime();
  uintptr_t foreign=verifiedRuntime&&info.SizeOfImage==build::imageSize?knownPivotTarget(base,info.SizeOfImage,confirmedGreeneye):0;
  if(initialized&&(alternate!=bool(foreign)||acceptedForeign!=foreign))return fail("pivot route changed; restart required");
  if(ownedPivot&&(!verifiedRuntime||!map.ownPivot))return fail("native camera link not confirmed; restart required");
  if(foreign&&!ownedPivot&&!map.hookSlot)return fail("no confirmed Kiln registry capacity");
  if(host->Log)host->Log(foreign?"FPV local compatibility: known foreign camera call; leave it untouched":"FPV local compatibility: no recognized foreign camera call");
  if(info.SizeOfImage==build::imageSize&&host->Log){
   const char* digits="0123456789abcdef";
   auto hex=[&](unsigned value){std::string s;for(int n=7;n>=0;--n)s+=digits[(value>>(n*4))&15];return s;};
   for(const auto& item:build::evidence){
    const auto len=strlen(item.hex)/2;
    if(item.at>info.SizeOfImage||len>info.SizeOfImage-item.at)continue;
    std::string actual;
    for(size_t i=0;i<len;++i){auto b=base[item.at+i];actual+=digits[b>>4];actual+=digits[b&15];}
    if(actual!=item.hex){std::string line="FPV local diagnostic: evidence RVA 0x"+hex(item.at)+" expected="+item.hex+" live="+actual;host->Log(line.c_str());}
   }
  }
  if(
     !verify(base,info.SizeOfImage,uintptr_t(base),reason,chain,sys,foreign,ownedPivot?&pivotEntry:nullptr))
   return fail(reason);
  if(!initialized){
   const auto& file=host->shroudtopia.config_file;
   if(kiln&&file.empty())return fail("empty config path");
   path config=file.empty()?path("shroudtopia.json"):path(std::u8string(file.begin(),file.end()));
   if(config.is_relative())config=folder/config;
   if(kiln&&(!path(std::u8string(file.begin(),file.end())).is_absolute()||!exists(config)))return fail("config path invalid");
   game.config=readSettings(config,kiln);
   settingsPanel.configure(config,kiln,game.config.menuVk,game.panelOpen);
   if(!game.config.enabled){phase=Phase::Inactive;return;}
   if(kiln&&host->config.GetBool&&!host->config.GetBool("FirstPersonView","active",false))
    return fail("Kiln host check");
   HMODULE pinned{};
   if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(&game),&pinned))return fail("pin failed");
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
   alternate=bool(foreign);acceptedForeign=foreign;
   if(alternate){
    if(!host->memory.CreateDetour)return fail("no Kiln chain API");
    pivotCaller=uintptr_t(base)+build::sites[1].at+5;
    void* target=base+build::sites[1].fn;
    if(!host->memory.CreateDetour(target,reinterpret_cast<void*>(&foreignPivot),&pivotContinuation)||!pivotContinuation)
      return fail("native pivot detour rejected");
    memcpy(pivotEntry.data(),target,pivotEntry.size());
    ownedPivot=true;
    initialized=true;
    // Host registry publication is asynchronous. Do not become active until
    // the current process's map confirms our exact link. Callback stays pass-through.
    note("FPV: native camera link installed; waiting for registry confirmation");
    readiness.reset();phase=Phase::Inactive;return;
   }
   initialized=true;
  }
  if(foreign&&knownPivotTarget(base,info.SizeOfImage,confirmedGreeneye)!=foreign)return fail("foreign camera call changed during startup");
  if(!links.install(base,callbacks(),reason,game.config.turn,alternate)){
   if(!links.restore())return fail("owned call rollback conflict; restart required");return fail(reason);
  }
  if(!links.intact(game.config.turn,alternate)||(foreign&&knownPivotTarget(base,info.SizeOfImage,confirmedGreeneye)!=foreign)){
   if(!links.restore())return fail("owned call rollback conflict; restart required");return fail("camera or owned call changed during install");
  }
  readiness.reset();game.live=true;active=true;phase=Phase::Active;settingsPanel.tick(); if(host->Log)host->Log("FPV local diagnostic: ACTIVE");
 }
 void stop(){
  if(phase!=Phase::Active)return;
  phase=Phase::Deactivating;active=false;game.stop();
  if(!links.restore())return fail("owned call rollback conflict; restart required");
  phase=Phase::Inactive;
 }
public:
 Info GetMetaData()override{return {"FirstPersonView","First-person view for Enshrouded (settings profiles, TEST)","1.10.35","FPV Project","0.1.1",true,false};}
 void Load(Host* h)override{
  std::lock_guard lock(lifecycle);
  if(!h||host||owner||!h->game.isClient||h->game.isServer)return;
  owner=this;host=h;loaded=true;
  try{
   wchar_t name[32768];
   DWORD n=GetModuleFileNameW(nullptr,name,DWORD(std::size(name)));
   if(!n||n>=std::size(name)||_wcsicmp(path(name).filename().c_str(),L"enshrouded.exe")!=0)
    return fail("Kiln host check");
   folder=path(name).parent_path();
   kiln=GetModuleHandleW(L"kiln-shroudtopia.dll")&&h->game.version.starts_with("sha256:");
   phase=Phase::Inactive;
  }catch(...){fail();}
 }
 void Activate(Host* h)override{
  std::lock_guard lock(lifecycle);
  if(!h||host!=h||phase!=Phase::Inactive)return;
  try{
   fpv::kiln::MapResult map{fpv::kiln::MapStatus::ready,false,"standalone"};
   if(kiln){
    if(host->shroudtopia.version!="0.1.1"||host->game.version!=std::string("sha256:")+build::hash)return fail("unsupported host or game build");
    const bool first=!readiness.waiting();const auto step=readiness.step(GetTickCount64());
    if(step==fpv::kiln::ReadyGate::Step::skip)return;
    if(step==fpv::kiln::ReadyGate::Step::timeout){note("FPV: current Kiln map or native camera confirmation not ready after 60s");timedOut=true;return fail("Kiln readiness timeout");}
    map=fpv::kiln::inspectMap(folder/"kiln/state/hooks.json");
    if(map.status==fpv::kiln::MapStatus::pending||(ownedPivot&&map.status==fpv::kiln::MapStatus::ready&&!map.ownPivot)){
     if(first)note("FPV: waiting for current Kiln hook map");return;
    }
    if(map.status==fpv::kiln::MapStatus::rejected)return fail(map.reason);
   }
   start(map);
  }catch(const std::exception& e){if(initialized)links.restore();fail(e.what());}catch(...){if(initialized)links.restore();fail("exception");}
 }
 void Deactivate(Host* h)override{
  std::lock_guard lock(lifecycle);
  if(h&&h==host){settingsPanel.pause();game.panelOpen=false;stop();readiness.reset();if(timedOut&&!ownedPivot){timedOut=false;phase=Phase::Inactive;}}
 }
 void Unload(Host* h)override{
  std::lock_guard lock(lifecycle);
  if(!h||host!=h)return;
  settingsPanel.shutdown();game.panelOpen=false;stop();readiness.reset();timedOut=false;loaded=false;owner=nullptr;host=nullptr;
 }
 void Update(Host* h)override{
  if(!h||h!=host||!active||!game.live)return;
  settingsPanel.tick();
  if(alternate&&GetTickCount64()-lastCheck>=500){
   lastCheck=GetTickCount64();auto const site=links.image+build::sites[1].at;int rel{};memcpy(&rel,site+1,4);
   // Only observe the unchanged foreign CALL and the registered native entry;
   // never attempt to repair or overwrite another mod's bytes.
   if(!links.intact(game.config.turn,true)||*site!=0xe8||uintptr_t(site+5)+rel!=acceptedForeign||
      memcmp(links.image+build::sites[1].fn,pivotEntry.data(),pivotEntry.size())){
    std::lock_guard lock(lifecycle);stop();if(phase!=Phase::Failed)fail("camera chain changed after activation; restart required");return;
   }
  }
  if(alternate&&h->Log){
   if(!reportedHit&&pivotHits){reportedHit=true;h->Log("FPV local compatibility: exact camera caller observed");}
   if(!reportedMiss&&pivotMisses){reportedMiss=true;h->Log("FPV local compatibility: other or unproven camera caller left unchanged");}
  }
  if(!game.config.hud||!game.on||game.panelOpen)return;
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
