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
 bool hostedPoseRoute=false,ownedIterator=false,reportedPose=false; PoseEntry poseEntry{};
 uintptr_t acceptedAltar{};
 std::array<Byte,fpv::kiln::altarSystemBytes> altarSystemEntry{};
 PivotEntry altarOriginalPivot{};
 bool reportedAltarPose=false;
 bool sameAltarEntries(const Byte* base)const noexcept{
  return !acceptedAltar||(!memcmp(base+fpv::kiln::altarSystem,altarSystemEntry.data(),altarSystemEntry.size())&&
    !memcmp(base+fpv::kiln::altarPivot,ownedPivot?pivotEntry.data():altarOriginalPivot.data(),altarOriginalPivot.size()));
 }
 RadianceTargets acceptedLight{};
 std::array<std::array<Byte,24>,fpv::kiln::radianceCalls.size()> lightRelays{};
 bool sameLightRoutes(const Byte* base)const noexcept{
  for(size_t i=0;i<acceptedLight.size();++i){
   const auto call=base+fpv::kiln::radianceCalls[i].at;int rel{};memcpy(&rel,call+1,4);
   if(*call!=0xe8||uintptr_t(call+5)+rel!=acceptedLight[i])return false;
   std::array<Byte,24> now{};SIZE_T read{};
   if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(acceptedLight[i]),now.data(),now.size(),&read)||
      read!=now.size()||now!=lightRelays[i])return false;
  }
  return true;
 }
 Host* host{};
 path folder;
 fpv::kiln::ReadyGate readiness;
 panel::Controller settingsPanel;
 bool timedOut=false;
 uintptr_t acceptedForeign=0;
 ULONGLONG lastCheck=0;
 bool expectedModule(const wchar_t* name,const wchar_t* relative,std::string_view hash)const{
  auto module=GetModuleHandleW(name);if(!module)return false;
  wchar_t file[32768];auto n=GetModuleFileNameW(module,file,DWORD(std::size(file)));
  if(!n||n>=std::size(file))return false;
  std::error_code ec;
  return std::filesystem::equivalent(path(file),folder/relative,ec)&&!ec&&digest(path(file))==hash;
 }
 bool knownRuntime(const fpv::kiln::Runtime& row)const{
  return expectedModule(L"kiln-core.dll",L"kiln/kiln-core.dll",row.hashes[0])&&
   expectedModule(L"kiln-shroudtopia.dll",L"kiln/plugins/kiln-shroudtopia.dll",row.hashes[1])&&
   expectedModule(L"kiln-types.dll",L"kiln/services/kiln-types.dll",row.hashes[2]);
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
  const bool verifiedRuntime=kiln&&map.runtime&&knownRuntime(*map.runtime);
  const unsigned sys=verifiedRuntime?map.systems:0;
  const auto* confirmedGreeneye=verifiedRuntime&&map.mapRelay&&expectedModule(L"kiln-greeneye.dll",L"kiln/plugins/kiln-greeneye.dll",map.runtime->hashes[3])?map.mapRelay:nullptr;
  const bool hostedOnly=map.runtime==&fpv::kiln::builds[1];
  uintptr_t foreign=verifiedRuntime&&info.SizeOfImage==build::imageSize?knownPivotTarget(base,info.SizeOfImage,confirmedGreeneye,hostedOnly):0;
  const bool greeneyePose=verifiedRuntime&&hostedOnly&&map.radiancePose&&
    fpv::kiln::singleRadianceGeneration(folder/L"kiln/state/greeneye.json",folder/L"greeneye/radiance/radiance.dll")&&
    expectedModule(L"kiln-greeneye.dll",L"kiln/plugins/kiln-greeneye.dll",map.runtime->hashes[3])&&
    expectedModule(L"radiance.dll",L"greeneye/radiance/radiance.dll",fpv::kiln::radiance.sha256);
  const uintptr_t altar=verifiedRuntime&&hostedOnly&&map.altar&&
    expectedModule(fpv::kiln::altarFile,fpv::kiln::altarPath,fpv::kiln::altarHash)?uintptr_t(GetModuleHandleW(fpv::kiln::altarFile)):0;
  if((initialized||ownedIterator||ownedPivot)&&acceptedAltar!=altar)return fail("AltarSurvey route changed; restart required");
  if(ownedPivot&&map.ownAltarPivot!=bool(altar))return fail("AltarSurvey camera chain not confirmed");
  const auto light=greeneyePose&&info.SizeOfImage==build::imageSize?knownRadianceTargets(base,info.SizeOfImage):RadianceTargets{};
  const bool pose=light[0]!=0;
  if(greeneyePose&&!pose)return fail("Radiance call route not confirmed");
  if((initialized||ownedIterator||ownedPivot)&&(hostedPoseRoute!=pose||acceptedLight!=light))return fail("Radiance call route changed; restart required");
  if(ownedIterator&&(!verifiedRuntime||!map.ownIterator))return fail("native iterator link not confirmed; restart required");
  if(pose&&!ownedIterator&&!map.hookSlot)return fail("no confirmed Kiln iterator capacity");
  if(initialized&&(alternate!=bool(foreign)||acceptedForeign!=foreign))return fail("pivot route changed; restart required");
  if(ownedPivot&&(!verifiedRuntime||!map.ownPivot))return fail("native camera link not confirmed; restart required");
  if(foreign&&!ownedPivot&&!map.hookSlot)return fail("no confirmed Kiln registry capacity");
  if(host->Log)host->Log(foreign?"FPV local compatibility: known foreign camera call; leave it untouched":"FPV local compatibility: no recognized foreign camera call");
  if(
     !verify(base,info.SizeOfImage,uintptr_t(base),reason,chain,sys,foreign,ownedPivot?&pivotEntry:nullptr,light,ownedIterator?&poseEntry:nullptr,altar))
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
   alternate=bool(foreign);acceptedForeign=foreign;hostedPoseRoute=pose;acceptedLight=light;
   acceptedAltar=altar;game.altarMode=bool(altar);
   if(altar){
    memcpy(altarSystemEntry.data(),base+fpv::kiln::altarSystem,altarSystemEntry.size());
    memcpy(altarOriginalPivot.data(),base+fpv::kiln::altarPivot,altarOriginalPivot.size());
    note("FPV local compatibility: verified AltarSurvey; true camera arguments and native pivot distance; toggle FPV off before pinned preview");
   }
   if(hostedPoseRoute){
    if(!host->memory.CreateDetour)return fail("no Kiln iterator API");
    const auto radianceModule=GetModuleHandleW(L"radiance.dll");
    if(!radianceModule)return fail("Radiance not loaded");
    for(size_t i=0;i<light.size();++i){
     auto& relay=lightRelays[i];SIZE_T got{};
     if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(light[i]),relay.data(),relay.size(),&got)||
        got!=relay.size()||decodeGreeneyeRelay(relay.data(),relay.size())!=uintptr_t(radianceModule)+fpv::kiln::radianceCalls[i].owner->offset)
      return fail("Radiance report and live relays do not agree");
    }
    poseCaller=uintptr_t(base)+build::sites[2].at+5;
    void* target=base+build::sites[2].fn;
    // Register the original, documented ECS iterator with Kiln; do not write
    // any Radiance call or retain a pointer into its hot-reloadable module.
    if(!host->memory.CreateDetour(target,reinterpret_cast<void*>(&hostedPose),&poseContinuation)||!poseContinuation)
      return fail("Kiln iterator callback rejected");
    memcpy(poseEntry.data(),target,poseEntry.size());
    ownedIterator=true;
   }
   if(alternate){
    if(!host->memory.CreateDetour)return fail("no Kiln chain API");
    pivotCaller=uintptr_t(base)+build::sites[1].at+5;
    void* target=base+build::sites[1].fn;
    if(!host->memory.CreateDetour(target,reinterpret_cast<void*>(&foreignPivot),&pivotContinuation)||!pivotContinuation)
      return fail("native pivot detour rejected");
    memcpy(pivotEntry.data(),target,pivotEntry.size());
    ownedPivot=true;
   }
   if(ownedPivot||ownedIterator){
    initialized=true;
    // Host registry publication is asynchronous. Do not become active until
    // the current process's map confirms our exact link. Callback stays pass-through.
    note("FPV: waiting for Kiln to confirm installed camera/iterator callbacks");
    readiness.reset();phase=Phase::Inactive;return;
   }
   initialized=true;
  }
  if(!sameAltarEntries(base))return fail("AltarSurvey camera entry changed during startup");
  if(pose&&!sameLightRoutes(base))return fail("Radiance pose changed during startup");
  if(foreign&&knownPivotTarget(base,info.SizeOfImage,confirmedGreeneye,hostedOnly)!=foreign)return fail("foreign camera call changed during startup");
  if(!links.install(base,callbacks(),reason,game.config.turn,alternate,hostedPoseRoute)){
   if(!links.restore())return fail("owned call rollback conflict; restart required");return fail(reason);
  }
  if(!links.intact(game.config.turn,alternate,hostedPoseRoute)||!sameAltarEntries(base)||(pose&&!sameLightRoutes(base))||(foreign&&knownPivotTarget(base,info.SizeOfImage,confirmedGreeneye,hostedOnly)!=foreign)){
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
 Info GetMetaData()override{return {"FirstPersonView","First-person view for Enshrouded (settings profiles)","1.10.37","FPV Project","0.1.1",true,false};}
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
    if(map.status==fpv::kiln::MapStatus::pending||(map.status==fpv::kiln::MapStatus::ready&&((ownedPivot&&!map.ownPivot)||(ownedIterator&&!map.ownIterator)))){
     if(first)note("FPV: waiting for current Kiln hook map");return;
    }
    if(map.status==fpv::kiln::MapStatus::rejected)return fail(map.reason);
   }
   start(map);
  }catch(const std::exception& e){if(initialized)links.restore();fail(e.what());}catch(...){if(initialized)links.restore();fail("exception");}
 }
 void Deactivate(Host* h)override{
  std::lock_guard lock(lifecycle);
  if(h&&h==host){settingsPanel.pause();game.panelOpen=false;stop();readiness.reset();if(timedOut&&!ownedPivot&&!ownedIterator){timedOut=false;phase=Phase::Inactive;}}
 }
 void Unload(Host* h)override{
  std::lock_guard lock(lifecycle);
  if(!h||host!=h)return;
  settingsPanel.shutdown();game.panelOpen=false;stop();readiness.reset();timedOut=false;loaded=false;owner=nullptr;host=nullptr;
 }
 void Update(Host* h)override{
  if(!h||h!=host||!active||!game.live)return;
  settingsPanel.tick();
  if((alternate||hostedPoseRoute||acceptedAltar)&&GetTickCount64()-lastCheck>=500){
   lastCheck=GetTickCount64();auto const site=links.image+build::sites[1].at;int rel{};memcpy(&rel,site+1,4);
   // Only observe the unchanged foreign CALL and the registered native entry;
   // never attempt to repair or overwrite another mod's bytes.
   if(!links.intact(game.config.turn,alternate,hostedPoseRoute)||!sameAltarEntries(links.image)||
      (alternate&&(*site!=0xe8||uintptr_t(site+5)+rel!=acceptedForeign||memcmp(links.image+build::sites[1].fn,pivotEntry.data(),pivotEntry.size())))||
      (hostedPoseRoute&&(!sameLightRoutes(links.image)||memcmp(links.image+build::sites[2].fn,poseEntry.data(),poseEntry.size())))){
    std::lock_guard lock(lifecycle);stop();if(phase!=Phase::Failed)fail("camera chain changed after activation; restart required");return;
   }
  }
  if(acceptedAltar&&!reportedAltarPose&&game.altarHits.load()){reportedAltarPose=true;note("FPV: real-argument AltarSurvey route composed local first-person pose");}
  if(hostedPoseRoute&&!reportedPose&&poseHits.load()){reportedPose=true;note("FPV: exact Radiance camera pose caller observed in world");}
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
