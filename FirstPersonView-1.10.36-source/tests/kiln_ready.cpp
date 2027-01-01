#include "kiln_ready.hpp"
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <cstdio>
#include <cstring>
#include <utility>
using namespace fpv::kiln;
#define REQUIRE(x) do{if(!(x))throw std::runtime_error(#x);}while(false)

int wmain(int argc,wchar_t** argv){
 try{
  ReadyGate g; using Step=ReadyGate::Step;
  REQUIRE(g.step(1000)==Step::poll);REQUIRE(g.step(1499)==Step::skip);REQUIRE(g.step(1500)==Step::poll);
  REQUIRE(g.step(23000)==Step::poll);REQUIRE(g.step(60999)==Step::poll);REQUIRE(g.step(61000)==Step::timeout);
  g.reset();REQUIRE(!g.waiting()&&g.step(62000)==Step::poll);
  wchar_t dir[MAX_PATH+1]{},name[MAX_PATH+1]{};
  REQUIRE(GetTempPathW(MAX_PATH,dir)>0&&GetTempFileNameW(dir,L"fpv",0,name));
  struct Cleanup{const wchar_t* name;~Cleanup(){DeleteFileW(name);}} c{name};
  std::filesystem::path f(name);
  auto put=[&](const std::string& str){std::ofstream o(f,std::ios::binary|std::ios::trunc);o<<str;REQUIRE(o.good());};
  REQUIRE(inspectMap(f).status==MapStatus::pending);
  put("{");REQUIRE(inspectMap(f).status==MapStatus::pending);
  put(R"({"format":2,"targets":[]})");REQUIRE(inspectMap(f).status==MapStatus::rejected);
  put(R"({"format":1,"phase":"boot","pid":0,"targets":[]})");REQUIRE(inspectMap(f).status==MapStatus::pending);
  put(R"({"format":1,"phase":"writing","targets":[]})");REQUIRE(inspectMap(f).status==MapStatus::pending);
  put(R"({"format":1,"targets":[{"rva":null}]})");auto a=inspectMap(f);REQUIRE(a.status==MapStatus::ready&&!a.equipment);
  std::string row=R"({"rva":"0x388dc0","gameFunction":"visuals.resolveEquipmentVisuals","foreignBefore":null,"foreignOver":null,"links":[{"owner":"kiln","kind":"typed","label":"visuals.resolveEquipmentVisuals"}]})";
  auto prefix=std::string("{\"format\":1,\"phase\":\"change\",\"pid\":")+std::to_string(GetCurrentProcessId())+",\"targets\":[";
  put(prefix+row+"]}"); REQUIRE(inspectMap(f).status==MapStatus::ready&&inspectMap(f).equipment);
  put(prefix+row+","+row+"]}");REQUIRE(inspectMap(f).status==MapStatus::rejected);
  auto pos=row.find("\"foreignOver\":null");row.replace(pos,std::string("\"foreignOver\":null").size(),"\"foreignOver\":{}");put(prefix+row+"]}");
  REQUIRE(inspectMap(f).status==MapStatus::ready&&!inspectMap(f).equipment);
  SYSTEMTIME now{};GetSystemTime(&now);char stamp[32];std::snprintf(stamp,sizeof stamp,"%04u-%02u-%02uT%02u:%02u:%02uZ",unsigned(now.wYear),unsigned(now.wMonth),unsigned(now.wDay),unsigned(now.wHour),unsigned(now.wMinute),unsigned(now.wSecond));
  std::string exact=std::string(R"({"format":1,"phase":"change","kiln":"0.2.0-dev.33.44","generated":"@STAMP@","linkSlots":{"used":3,"cap":65536},"pid":)")+std::to_string(GetCurrentProcessId())+",\"targets\":[";
  exact.replace(exact.find("@STAMP@"),7,stamp);
  const std::string sys=R"({"rva":"0x2ba8e0","foreignBefore":null,"foreignOver":null,"links":[{"owner":"service:kiln-types.dll","kind":"raw","label":"types/system-update"}]})";
  const std::string pivot=R"({"rva":"0xeb9ef0","foreignBefore":null,"foreignOver":null,"links":[{"owner":"shroudtopia:firstpersonview","kind":"raw","label":"shroudtopia/FirstPersonView"}]})";
  put(exact+sys+","+pivot+"]}");auto proof=inspectMap(f);REQUIRE(proof.status==MapStatus::ready&&proof.runtime&&proof.systems==1&&proof.ownPivot&&proof.hookSlot);
  put(exact+sys+","+sys+"]}");REQUIRE(inspectMap(f).status==MapStatus::rejected);
  const std::string mapRow=R"({"rva":"0x2baa12","size":5,"by":"call redirected to unlock-map-markers.dll+0x77aa0 [greeneye/unlock-map-markers/unlock-map-markers.dll]","called":"0xeb9ef0","calledSymbol":"rules/client.CameraTransform"})";
  auto mapReport=[&](const std::string& row,unsigned total=1,bool available=true){return exact+sys+","+pivot+"],\"codePatches\":{\"available\":"+(available?"true":"false")+",\"total\":"+std::to_string(total)+",\"rows\":["+row+"]}}";};
  put(mapReport(mapRow));proof=inspectMap(f);REQUIRE(proof.status==MapStatus::ready&&proof.runtime&&proof.mapRelay);
  put(mapReport(mapRow,2));REQUIRE(!inspectMap(f).mapRelay);
  put(mapReport(mapRow,1,false));REQUIRE(!inspectMap(f).mapRelay);
  put(mapReport(mapRow+","+mapRow,2));REQUIRE(inspectMap(f).status==MapStatus::rejected);
  for(auto pair:{std::pair{"0x77aa0","0x77aa1"},std::pair{"0xeb9ef0","0xeb9ef1"},std::pair{"CameraTransform","OtherCamera"},std::pair{"\"size\":5","\"size\":6"}}){
   auto invalidMapRow=mapRow;invalidMapRow.replace(invalidMapRow.find(pair.first),std::strlen(pair.first),pair.second);
   put(mapReport(invalidMapRow));REQUIRE(!inspectMap(f).mapRelay);
  }
  put(exact+sys+","+pivot+"]}");REQUIRE(!inspectMap(f).mapRelay);
  auto wrongMapVersion=mapReport(mapRow);wrongMapVersion.replace(wrongMapVersion.find("33.44"),5,"33.43");
  put(wrongMapVersion);REQUIRE(!inspectMap(f).mapRelay);
  auto foreign=sys;foreign.replace(foreign.find("service:kiln-types.dll"),std::string("service:kiln-types.dll").size(),"unknown");
  put(exact+foreign+"]}");proof=inspectMap(f);REQUIRE(proof.status==MapStatus::ready&&proof.systems==0&&!proof.ownPivot);
  auto wrong=exact;wrong.replace(wrong.find("33.44"),5,"33.43");put(wrong+sys+","+pivot+"]}");proof=inspectMap(f);REQUIRE(proof.status==MapStatus::ready&&!proof.runtime&&!proof.systems&&!proof.ownPivot);
  auto full=exact;full.replace(full.find("\"used\":3"),8,"\"used\":65536");put(full+sys+"]}");proof=inspectMap(f);REQUIRE(proof.status==MapStatus::ready&&!proof.hookSlot);
  // Current Kiln snapshots are checked with the same live-PID/time gate as startup.
  const std::string holster=R"({"rva":"0x38dc60","foreignBefore":null,"foreignOver":null,"links":[{"owner":"service:kiln-types.dll","kind":"raw","priority":0,"label":"types/system-update"}]})";
  const std::string hd=R"({"rva":"0x2baa12","size":5,"by":"call redirected to hd-map.dll+0x595c0 [greeneye/hd-map/hd-map.dll]","called":"0xeb9ef0","calledSymbol":"rules/client.CameraTransform"})";
  const std::string hdOther=R"({"rva":"0x3b4075","size":5,"by":"call redirected to hd-map.dll+0x594d0 [greeneye/hd-map/hd-map.dll]","called":"0xeb9ef0","calledSymbol":"rules/client.CameraTransform"})";
  auto renamed=[](std::string value,const char* from,const char* to){auto pos=value.find(from);REQUIRE(pos!=std::string::npos);value.replace(pos,std::strlen(from),to);return value;};
  auto current=[&](const std::string& sysRow,const std::string& mapRows,unsigned count){
   const auto blob=renamed(exact,"33.44","33.47")+sysRow+R"(],"codePatches":{"available":true,"total":)"+std::to_string(count)+R"(,"rows":[)"+mapRows+"]}}";
   put(blob);return inspectMap(f);
  };
  auto r=current(holster,"",0);REQUIRE(r.status==MapStatus::ready&&r.runtime==&builds[1]&&r.systems==2&&!r.mapRelay);
  r=current("",mapRow,1);REQUIRE(r.status==MapStatus::ready&&!r.systems&&r.mapRelay==&worstMap);
  r=current("",hd+","+hdOther,2);REQUIRE(r.status==MapStatus::ready&&!r.systems&&r.mapRelay==&hdMap);
  r=current(holster,mapRow,1);REQUIRE(r.status==MapStatus::ready&&r.systems==2&&r.mapRelay==&worstMap);
  r=current(holster,hd+","+hdOther,2);REQUIRE(r.status==MapStatus::ready&&r.systems==2&&r.mapRelay==&hdMap);
  r=current("",hdOther,1);REQUIRE(!r.mapRelay);
  r=current(holster,hd+","+mapRow,2);REQUIRE(r.status==MapStatus::rejected);
  r=current(holster+","+holster,hd,1);REQUIRE(r.status==MapStatus::rejected);
  r=current(renamed(holster,"service:kiln-types.dll","unknown"),hd,1);REQUIRE(!r.systems&&r.mapRelay==&hdMap);
  r=current(renamed(holster,"foreignOver\":null","foreignOver\":{}"),mapRow,1);REQUIRE(!r.systems);
  r=current(holster,renamed(hd,"+0x595c0","+0x595c1"),1);REQUIRE(!r.mapRelay);
  r=current(holster,renamed(hd,"hd-map.dll]","other.dll]"),1);REQUIRE(!r.mapRelay);
  put(mapReport(hd));REQUIRE(inspectMap(f).runtime==&builds[0]&&!inspectMap(f).mapRelay);
  put(renamed(mapReport(mapRow),"33.44","33.47\\u0000fake"));REQUIRE(!inspectMap(f).runtime&&!inspectMap(f).mapRelay);
  REQUIRE(!runtimeFor(L"0.2.0-dev.33.48"));
  for(auto& pkg:{&hdMap,&worstMap}){
   auto& other=pkg==&hdMap?worstMap:hdMap;
   REQUIRE(matchesMapImage(*pkg,pkg->dll,pkg->offset,pkg->sha256));
   REQUIRE(!matchesMapImage(*pkg,other.dll,pkg->offset,pkg->sha256));
   REQUIRE(!matchesMapImage(*pkg,pkg->dll,other.offset,pkg->sha256));
   REQUIRE(!matchesMapImage(*pkg,pkg->dll,pkg->offset,other.sha256));
  }
  std::cout<<"OK Kiln .47: individual and combined Holster/map ownership, independent camera callers, mixed and stale identities rejected\n";
  if(argc==2){
   // Replay the real Kiln snapshot; substitute only process-local freshness fields in the temp copy.
   std::ifstream input(std::filesystem::path(argv[1]),std::ios::binary);REQUIRE(input.good());
   std::string capture((std::istreambuf_iterator<char>(input)),{});
   auto pid=capture.find("\"pid\": ");REQUIRE(pid!=std::string::npos);pid+=7;
   auto end=capture.find_first_not_of("0123456789",pid);REQUIRE(end!=std::string::npos&&end>pid);
   capture.replace(pid,end-pid,std::to_string(GetCurrentProcessId()));
   auto time=capture.find("\"generated\": \"");REQUIRE(time!=std::string::npos);time+=14;
   REQUIRE(capture.size()>time+20&&capture[time+20]=='"');capture.replace(time,20,stamp);
   put(capture);auto snapshot=inspectMap(f);
   REQUIRE(snapshot.status==MapStatus::ready&&snapshot.runtime==&builds[1]&&snapshot.mapRelay==&hdMap&&snapshot.equipment&&snapshot.hookSlot);
   std::cout<<"OK complete captured HD-only world registry; PID and timestamp rebound for offline replay\n";
  }
  HANDLE writer=CreateFileW(name,GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);REQUIRE(writer!=INVALID_HANDLE_VALUE);
  REQUIRE(inspectMap(f).status==MapStatus::pending);CloseHandle(writer);
  {std::ofstream o(f,std::ios::binary|std::ios::trunc);o.seekp(8*1024*1024);o.put('x');}
  REQUIRE(inspectMap(f).status==MapStatus::rejected);
  put(prefix+"]}");HANDLE attrs=CreateFileW(name,FILE_WRITE_ATTRIBUTES,0,nullptr,OPEN_EXISTING,0,nullptr);REQUIRE(attrs!=INVALID_HANDLE_VALUE);
  FILETIME past{12345,0}; BOOL set=SetFileTime(attrs,nullptr,nullptr,&past);CloseHandle(attrs);REQUIRE(set);
  REQUIRE(inspectMap(f).status==MapStatus::pending);REQUIRE(inspectMap(f.wstring()+L".missing").status==MapStatus::pending);
  std::cout<<"OK Kiln readiness: poll/timeout/reset, partial/stale/foreign PID, schema, shared writer, size, owner and duplicate rows\n";return 0;
 }catch(std::exception const& e){std::cerr<<e.what()<<'\n';return 1;}
}
