#include "profiles.hpp"
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
namespace fs=std::filesystem;
#define REQUIRE(x) do{if(!(x))throw std::runtime_error(std::string(#x)+" @"+std::to_string(__LINE__));}while(false)
static std::string read(const fs::path& file){std::ifstream in(file,std::ios::binary);REQUIRE(in.good());return {std::istreambuf_iterator<char>(in),{}};}
static void put(const fs::path& file,const std::string& data){std::ofstream out(file,std::ios::binary|std::ios::trunc);out.write(data.data(),static_cast<std::streamsize>(data.size()));REQUIRE(out.good());}
// Delete a single known non-final canonical member from a generated fixture,
// preserving the remaining exact preset data for pre-r33 migration tests.
static std::string withoutMember(std::string data,const char* key){
 const auto find="\n      \""+std::string(key)+"\": ";
 auto from=data.find(find);REQUIRE(from!=std::string::npos);auto to=data.find('\n',from+1);
 REQUIRE(to!=std::string::npos&&data[to-1]==',');data.erase(from,to-from);return data;
}
struct TempDirectory{
 fs::path path;
 TempDirectory(){wchar_t dir[MAX_PATH+1]{},name[MAX_PATH+1]{};REQUIRE(GetTempPathW(MAX_PATH,dir)>0&&GetTempFileNameW(dir,L"fpp",0,name));REQUIRE(DeleteFileW(name));REQUIRE(CreateDirectoryW(name,nullptr));path=name;}
 ~TempDirectory(){std::error_code ec;for(fs::directory_iterator it(path,ec),end;!ec&&it!=end;it.increment(ec))if(it->is_regular_file(ec))DeleteFileW(it->path().c_str());RemoveDirectoryW(path.c_str());}
};
int wmain(){
 std::string err;
 try{
  TempDirectory tmp;const auto active=tmp.path/L"shroudtopia.json",alternative=tmp.path/L"alternate.json";
  auto sidecar=active;sidecar+=L".fpv-presets.json";auto altSide=alternative;altSide+=L".fpv-presets.json";
  const std::string original=R"({"active":false,"mods":{"FirstPersonView":{"active":true,"hide_head":false,"other":18446744073709551615}}})";
  put(active,original);put(alternative,"{}");ProfilesDocument doc,other;
  REQUIRE(loadProfiles(active,true,doc,err)&&doc.loaded&&!doc.exists&&doc.entries.empty());
  REQUIRE(!fs::exists(sidecar)&&read(active)==original);
  REQUIRE(loadProfiles(alternative,false,other,err)&&other.entries.empty());
  Settings draft;draft.height=0.123456789012345;draft.stairHeight=.543219876;draft.stairSprint=.19;draft.enabled=false;draft.language="ru";draft.key="F10";draft.menuKey="F12";
  REQUIRE(saveProfile(doc,"   \xd0\x9c\xd0\xbe\xd0\xb9   ",draft,false,err));
  REQUIRE(doc.entries.size()==1&&doc.entries[0].name=="\xd0\x9c\xd0\xbe\xd0\xb9"&&read(active)==original&&read(alternative)=="{}"&&!fs::exists(altSide));
  const auto saved=read(sidecar);REQUIRE(saved==doc.source&&saved.find("\"active\"")==std::string::npos&&saved.find("\"hide_head\"")==std::string::npos&&saved.find("\"menu_key\"")==std::string::npos&&saved.find("\"ui_language\"")==std::string::npos);
  REQUIRE(!saveProfile(doc,"\xd0\x9c\xd0\xbe\xd0\xb9",draft,false,err)&&err=="profile_exists"&&read(sidecar)==saved);
  REQUIRE(!saveProfile(doc,"x\ny",draft,false,err)&&err=="profile_name"&&read(sidecar)==saved);
  REQUIRE(!saveProfile(doc,std::string(65,'A'),draft,false,err)&&err=="profile_name");
  REQUIRE(!saveProfile(doc,"\xff",draft,false,err)&&err=="profile_name");
  REQUIRE(loadProfiles(active,true,doc,err)&&doc.entries[0].values.height==draft.height&&doc.entries[0].values.stairHeight==draft.stairHeight&&doc.entries[0].values.stairSprint==draft.stairSprint);
  Settings loaded;loaded.enabled=true;loaded.language="ja";loaded.menuKey="F9";
  REQUIRE(applyProfile(doc,"\xd0\x9c\xd0\xbe\xd0\xb9",loaded,err)&&loaded.height==draft.height&&loaded.key=="F10"&&loaded.menuKey=="F9"&&loaded.menuVk==VK_F9&&loaded.enabled&&loaded.head&&loaded.language=="ja");
  REQUIRE(loaded.stairHeight==draft.stairHeight&&loaded.stairSprint==draft.stairSprint);
  REQUIRE(read(active)==original&&read(sidecar)==saved);
  Settings conflict=loaded;conflict.menuKey="F10";conflict.height=.42;
  REQUIRE(!applyProfile(doc,"\xd0\x9c\xd0\xbe\xd0\xb9",conflict,err)&&err=="key_conflict"&&conflict.height==.42);
  draft.height=.22;REQUIRE(saveProfile(doc,"\xd0\x9c\xd0\xbe\xd0\xb9",draft,true,err));
  const auto changed=read(sidecar);REQUIRE(changed!=saved&&doc.entries[0].values.height==.22&&read(active)==original);
  int backups=0;for(auto const& entry:fs::directory_iterator(tmp.path))if(entry.path().extension()==L".bak"&&read(entry.path())==saved)++backups;REQUIRE(backups==1);
  ProfilesDocument stale=doc;REQUIRE(saveProfile(doc,"second",draft,false,err));
  const auto withSecond=read(sidecar);REQUIRE(!deleteProfile(stale,"\xd0\x9c\xd0\xbe\xd0\xb9",err)&&err=="config_changed"&&read(sidecar)==withSecond);
  REQUIRE(deleteProfile(doc,"second",err)&&doc.entries.size()==1&&read(active)==original);
  REQUIRE(!deleteProfile(doc,"missing",err)&&err=="profile_missing");
  // A genuine pre-r33 native format-1 store omitted precisely the new fields.
  // Loading/importing must supply the accepted r32 values, without touching
  // the existing sidecar until a later explicit named-profile save.
  const auto legacyNativeConfig=tmp.path/L"legacy-native.json";put(legacyNativeConfig,"{}");
  auto legacyNativeSide=legacyNativeConfig;legacyNativeSide+=L".fpv-presets.json";
  const auto oldNative=withoutMember(withoutMember(saved,"steep_ascent_height_max_m"),"steep_ascent_sprint_extra_m");
  put(legacyNativeSide,oldNative);ProfilesDocument legacyNative;
  REQUIRE(loadProfiles(legacyNativeConfig,true,legacyNative,err)&&legacyNative.entries.size()==1);
  REQUIRE(legacyNative.entries[0].values.height==0.123456789012345);
  REQUIRE(legacyNative.entries[0].values.stairHeight==.41&&legacyNative.entries[0].values.stairSprint==.12);
  REQUIRE(read(legacyNativeSide)==oldNative&&read(legacyNativeConfig)=="{}");
  Settings migrated; migrated.menuKey="F9";migrated.language="de";
  REQUIRE(applyProfile(legacyNative,"\xd0\x9c\xd0\xbe\xd0\xb9",migrated,err)&&migrated.stairHeight==.41&&migrated.stairSprint==.12&&migrated.language=="de");
  Settings newer=migrated;newer.stairHeight=0;newer.stairSprint=.25;
  REQUIRE(saveProfile(legacyNative,"newer",newer,false,err));
  REQUIRE(loadProfiles(legacyNativeConfig,true,legacyNative,err)&&legacyNative.entries.size()==2);
  REQUIRE(legacyNative.entries[0].values.height==.123456789012345&&legacyNative.entries[0].values.stairHeight==.41&&legacyNative.entries[0].values.stairSprint==.12);
  REQUIRE(legacyNative.entries[1].values.stairHeight==0&&legacyNative.entries[1].values.stairSprint==.25&&read(legacyNativeConfig)=="{}");
  bool exactLegacyBackup=false;for(auto const& entry:fs::directory_iterator(tmp.path))if(entry.path().extension()==L".bak"&&read(entry.path())==oldNative)exactLegacyBackup=true;
  REQUIRE(exactLegacyBackup);
  const auto goodNative=read(legacyNativeSide);
  auto missingOld=withoutMember(oldNative,"camera_eye_height_offset");put(legacyNativeSide,missingOld);
  ProfilesDocument badNative;REQUIRE(!loadProfiles(legacyNativeConfig,true,badNative,err)&&err=="profile_invalid"&&read(legacyNativeSide)==missingOld);
  auto invalidNew=oldNative;auto at=invalidNew.find("\"camera_eye_height_offset\"");REQUIRE(at!=std::string::npos);
  invalidNew.insert(at,"\"steep_ascent_height_max_m\": 0.61, ");put(legacyNativeSide,invalidNew);
  REQUIRE(!loadProfiles(legacyNativeConfig,true,badNative,err)&&err=="profile_invalid"&&read(legacyNativeSide)==invalidNew);
  put(legacyNativeSide,goodNative);
  Settings invalid=draft;invalid.height=123;const auto beforeInvalid=read(sidecar);
  REQUIRE(!saveProfile(doc,"bad",invalid,false,err)&&err=="invalid_settings"&&read(sidecar)==beforeInvalid);
  // Legacy exact localStorage and exported schema2 representations. Camera
  // aliases work and legacy protected enable/head are never loaded onto draft.
  const auto import=tmp.path/L"legacy.json";
  const std::string old=R"([["old1",{"active":false,"hide_head":false,"eye_height_offset":0.31,"toggle_key":"F8"}],["old2",{"toggle_key":"DELETE","camera_eye_forward_offset":0.25}]])";
  put(import,old);REQUIRE(importProfiles(doc,import,"unused",false,err)&&doc.entries.size()==3&&read(import)==old&&read(active)==original);
  loaded.menuKey="F9";REQUIRE(applyProfile(doc,"old1",loaded,err)&&loaded.height==.31&&loaded.key=="F8"&&loaded.menuKey=="F9"&&loaded.enabled&&loaded.head&&loaded.language=="ja");
  REQUIRE(loaded.stairHeight==.41&&loaded.stairSprint==.12);
  const auto afterImport=read(sidecar);REQUIRE(!importProfiles(doc,import,"unused",false,err)&&err=="profile_exists"&&read(sidecar)==afterImport);
  put(import,R"({"schema":2,"settings":{"active":false,"hide_head":false,"camera_eye_height_offset":0.24,"toggle_key":"INSERT"}})");
  REQUIRE(importProfiles(doc,import,"exported",false,err)&&doc.entries.size()==4);
  loaded.menuKey="F9";REQUIRE(applyProfile(doc,"exported",loaded,err)&&loaded.height==.24&&loaded.key=="INSERT"&&loaded.menuKey=="F9");
  auto ok=read(sidecar);put(import,R"([["invalid",{"camera_eye_height_offset":0.2,"camera_eye_height_offset":0.3}]])");
  REQUIRE(!importProfiles(doc,import,"unused",false,err)&&err=="profile_invalid"&&read(sidecar)==ok);
  // A malformed/corrupt store is not silently discarded or overwritten.
  put(sidecar,"broken");ProfilesDocument invalidDoc;REQUIRE(!loadProfiles(active,true,invalidDoc,err)&&err=="profile_invalid");
  REQUIRE(!saveProfile(invalidDoc,"anything",draft,false,err)&&read(sidecar)=="broken"&&read(active)==original);
  put(sidecar,ok);REQUIRE(loadProfiles(active,true,doc,err)&&doc.entries.size()==4);
  REQUIRE(loadProfiles(alternative,false,other,err)&&other.entries.empty());
  REQUIRE(!fs::exists(altSide)&&read(alternative)=="{}");
  REQUIRE(importProfiles(other,sidecar,"unused",false,err)&&other.entries.size()==4&&read(sidecar)==ok&&read(alternative)=="{}");
  REQUIRE(saveProfile(other,"Case",draft,false,err)&&saveProfile(other,"case",draft,false,err)&&other.entries.size()==6);
  REQUIRE(deleteProfile(other,"Case",err)&&other.entries.back().name=="case"&&read(alternative)=="{}");
  // One bounded import exercises the name capacity without 128 separate backups.
  const auto capacity=tmp.path/L"capacity.json";put(capacity,"{}");ProfilesDocument full;
  REQUIRE(loadProfiles(capacity,false,full,err));std::string list="[";
  for(int n=0;n<128;++n){if(n)list+=",";list+="[\"P"+std::to_string(n)+"\",{\"toggle_key\":\"INSERT\"}]";}list+="]";
  put(import,list);REQUIRE(importProfiles(full,import,"unused",false,err)&&full.entries.size()==128);
  REQUIRE(!saveProfile(full,"overflow",draft,false,err)&&err=="profile_limit"&&read(capacity)=="{}");
  // Lock the sidecar only. No operation on it ever changes game config.
  HANDLE writer=CreateFileW(sidecar.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);REQUIRE(writer!=INVALID_HANDLE_VALUE);
  bool changedLock=saveProfile(doc,"locked",draft,false,err);CloseHandle(writer);REQUIRE(!changedLock&&read(sidecar)==ok&&read(active)==original);
  std::cout<<"OK profiles: named UTF-8/trim, case-sensitive, no live config writes, exact numeric round-trip, pre-r33 ascent defaults without data loss, active/head/UI protection, key conflict, overwrite/delete, per-config isolation, backups/stale/locked, legacy imports, corrupt store safe\n";
  return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<" ["<<err<<"]\n";return 1;}
}
