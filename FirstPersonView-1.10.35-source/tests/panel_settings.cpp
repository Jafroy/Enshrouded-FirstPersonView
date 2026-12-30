#include "settings.hpp"
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
namespace fs=std::filesystem;
#define REQUIRE(x) do{if(!(x))throw std::runtime_error(std::string(#x)+" @"+std::to_string(__LINE__));}while(false)

static std::string read(const fs::path& file){
 std::ifstream in(file,std::ios::binary);
 REQUIRE(in.good());return std::string((std::istreambuf_iterator<char>(in)),{});
}
static void put(const fs::path& file,const std::string& text){
 std::ofstream out(file,std::ios::binary|std::ios::trunc);
 out.write(text.data(),static_cast<std::streamsize>(text.size())); REQUIRE(out.good());
}
struct TempDirectory {
 fs::path path;
 TempDirectory(){
  wchar_t dir[MAX_PATH+1]{},name[MAX_PATH+1]{};
  REQUIRE(GetTempPathW(MAX_PATH,dir)>0&&GetTempFileNameW(dir,L"fpv",0,name));
  REQUIRE(DeleteFileW(name));REQUIRE(CreateDirectoryW(name,nullptr));path=name;
 }
 ~TempDirectory(){
  // Only test-created files in our uniquely created directory.
  std::error_code ec;
  for(fs::directory_iterator it(path,ec),end;!ec&&it!=end;it.increment(ec))
   if(it->is_regular_file(ec))DeleteFileW(it->path().c_str());
  RemoveDirectoryW(path.c_str());
 }
};
int wmain(){
 std::string error;
 try{
  TempDirectory tmp;const auto file=tmp.path/L"shroudtopia.json";
  PanelDocument doc;
  REQUIRE(!loadPanelSettings(file,true,doc,error)&&error=="config_missing");
  REQUIRE(loadPanelSettings(file,false,doc,error)&&!doc.exists&&doc.values.key=="INSERT"&&doc.values.menuKey=="F8");
  REQUIRE(doc.values.vk==45&&doc.values.menuVk==119);
  REQUIRE(doc.values.stairHeight==.41&&doc.values.stairSprint==.12);
  auto defaultDraft=doc.values;defaultDraft.language="fr";
  REQUIRE(savePanelSettings(file,false,doc,defaultDraft,error));
  REQUIRE(doc.exists&&readSettings(file).language=="fr"&&read(file).find("\"active\":true")!=std::string::npos);

  const std::string legacy=std::string("\xef\xbb\xbf")+R"({
 "active": true,
 "bootDelay": 3000,
 "other_uint": 18446744073709551615,
 "mods": {
  "OtherMod": {"large": 9007199254740993, "untouched": [1,{"label":"\u041f\u0440\u0438\u0432\u0435\u0442"}]},
  "FirstPersonView": {
   "active": true,
   "toggle_key": "F8",
   "eye_height_offset": 0.31,
   "hideHead": false,
   "hide_head": false,
   "custom": {"nested":[18446744073709551615,true,null]}
  }
 }
})";
  put(file,legacy);
  REQUIRE(loadPanelSettings(file,true,doc,error));
  REQUIRE(doc.values.key=="F8"&&doc.values.vk==119&&doc.values.menuKey=="F7"&&doc.values.menuVk==118);
  REQUIRE(doc.values.height==.31&&doc.values.head&&doc.values.enabled);
  REQUIRE(doc.values.stairHeight==.41&&doc.values.stairSprint==.12);
  // R25 camera semantics are unchanged and menu metadata never takes over F8.
  auto legacyRuntime=readSettings(file,true);
  REQUIRE(legacyRuntime.key=="F8"&&legacyRuntime.menuKey=="F7"&&legacyRuntime.head);
  REQUIRE(legacyRuntime.stairHeight==.41&&legacyRuntime.stairSprint==.12);
  auto draft=doc.values;draft.height=.375;draft.menuKey="F9";draft.language="zh";draft.stairHeight=.54;draft.stairSprint=.19;
  REQUIRE(validatePanelSettings(draft,true,error));
  REQUIRE(savePanelSettings(file,true,doc,draft,error));
  auto saved=read(file);
  REQUIRE(saved==doc.source&&saved.starts_with("\xef\xbb\xbf"));
  REQUIRE(saved.find(R"("other_uint": 18446744073709551615)")!=std::string::npos);
  REQUIRE(saved.find(R"("OtherMod": {"large": 9007199254740993, "untouched": [1,{"label":"\u041f\u0440\u0438\u0432\u0435\u0442"}]})")!=std::string::npos);
  REQUIRE(saved.find(R"("custom": {"nested":[18446744073709551615,true,null]})")!=std::string::npos);
  REQUIRE(saved.find(R"("eye_height_offset": 0.31)")!=std::string::npos);
  REQUIRE(saved.find(R"("hideHead": false)")!=std::string::npos&&saved.find(R"("hide_head": false)")!=std::string::npos);
  REQUIRE(saved.find(R"("active": true)")!=std::string::npos);
  auto runtime=readSettings(file,true);
  REQUIRE(runtime.height==.375&&runtime.key=="F8"&&runtime.menuKey=="F9"&&runtime.menuVk==120&&runtime.language=="zh"&&runtime.head);
  REQUIRE(runtime.stairHeight==.54&&runtime.stairSprint==.19);
  int exactBackups=0,staged=0;
  for(auto const& entry:fs::directory_iterator(tmp.path)){
   if(entry.path().extension()==L".bak"&&read(entry.path())==legacy)++exactBackups;
   if(entry.path().extension()==L".tmp")++staged;
  }
  REQUIRE(exactBackups==1&&staged==0);
  // Invalid values, alias collisions and loader switches never write.
  draft=doc.values;draft.enabled=false;
  REQUIRE(!savePanelSettings(file,true,doc,draft,error)&&error=="active_read_only"&&read(file)==saved);
  draft=doc.values;draft.head=false;
  REQUIRE(!savePanelSettings(file,true,doc,draft,error)&&error=="head_read_only"&&read(file)==saved);
  draft=doc.values;draft.height=5;
  REQUIRE(!savePanelSettings(file,true,doc,draft,error)&&error=="invalid_settings"&&read(file)==saved);
  for(auto [base,sprint]:{std::pair{-.01,.12},std::pair{.61,.12},std::pair{.41,-.01},std::pair{.41,.26}}){
   draft=doc.values;draft.stairHeight=base;draft.stairSprint=sprint;
   REQUIRE(!savePanelSettings(file,true,doc,draft,error)&&error=="invalid_settings"&&read(file)==saved);
  }
  draft=doc.values;draft.stairHeight=0;draft.stairSprint=0;
  REQUIRE(validatePanelSettings(draft,true,error));
  draft.stairHeight=.60;draft.stairSprint=.25;REQUIRE(validatePanelSettings(draft,true,error));
  draft=doc.values;draft.full=draft.start;
  REQUIRE(!savePanelSettings(file,true,doc,draft,error)&&error=="invalid_settings"&&read(file)==saved);
  draft=doc.values;draft.key="INSERT";draft.menuKey="INS";
  REQUIRE(!savePanelSettings(file,true,doc,draft,error)&&error=="key_conflict"&&read(file)==saved);
  for(auto [generic,side]:{std::pair{"CTRL","LCTRL"},std::pair{"RSHIFT","SHIFT"},std::pair{"ALT","RALT"}}){
   draft=doc.values;draft.key=generic;draft.menuKey=side;
   REQUIRE(!savePanelSettings(file,true,doc,draft,error)&&error=="key_conflict"&&read(file)==saved);
  }
  draft=doc.values;draft.key="LCTRL";draft.menuKey="RCTRL";
  REQUIRE(validatePanelSettings(draft,true,error));
  draft=doc.values;draft.menuKey="no such key";
  REQUIRE(!savePanelSettings(file,true,doc,draft,error)&&error=="invalid_key"&&read(file)==saved);
  draft=doc.values;draft.language="invalid";
  REQUIRE(!savePanelSettings(file,true,doc,draft,error)&&error=="invalid_language"&&read(file)==saved);
  draft=doc.values;draft.menuKey="F12";
  HANDLE writer=CreateFileW(file.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
  REQUIRE(writer!=INVALID_HANDLE_VALUE);
  bool wroteWhileLocked=savePanelSettings(file,true,doc,draft,error);
  CloseHandle(writer);
  REQUIRE(!wroteWhileLocked&&read(file)==saved);
  const auto competing=saved+"\n ";put(file,competing);
  REQUIRE(!savePanelSettings(file,true,doc,draft,error)&&error=="config_changed"&&read(file)==competing);
  REQUIRE(loadPanelSettings(file,true,doc,error)&&doc.source==competing);
  REQUIRE(savePanelSettings(file,true,doc,draft,error));
  const auto other=tmp.path/L"another-config.json";
  REQUIRE(!savePanelSettings(other,true,doc,draft,error)&&!fs::exists(other));

  // Invalid new metadata does not regress valid legacy camera activation.
  put(file,R"({"mods":{"FirstPersonView":{"toggle_key":"F8","menu_key":1,"ui_language":null}}})");
  REQUIRE(readSettings(file,true).menuKey=="F7"&&readSettings(file,true).language=="en");
  REQUIRE(loadPanelSettings(file,true,doc,error)&&doc.values.menuKey=="F7");
  put(file,R"({"mods":{"FirstPersonView":{"toggle_key":"LCTRL","menu_key":"CTRL"}}})");
  REQUIRE(readSettings(file,true).key=="LCTRL"&&readSettings(file,true).menuKey=="F8");
  REQUIRE(loadPanelSettings(file,true,doc,error)&&doc.values.menuKey=="F8");
  for(auto lang:{"en","ru","fr","de","ja","zh"}){
   draft=doc.values;draft.language=lang;
   REQUIRE(savePanelSettings(file,true,doc,draft,error)&&readSettings(file,true).language==lang);
  }
  put(file,R"({"mods":{"FirstPersonView":{}}})");
  REQUIRE(loadPanelSettings(file,true,doc,error)&&doc.values.key=="DELETE"&&doc.values.menuKey=="F8");
  REQUIRE(doc.values.stairHeight==.41&&doc.values.stairSprint==.12);
  draft=doc.values;draft.stairHeight=0;draft.stairSprint=0;
  REQUIRE(savePanelSettings(file,true,doc,draft,error)&&readSettings(file,true).stairHeight==0&&readSettings(file,true).stairSprint==0);
  draft=doc.values;draft.stairHeight=.60;draft.stairSprint=.25;
  REQUIRE(savePanelSettings(file,true,doc,draft,error)&&readSettings(file,true).stairHeight==.60&&readSettings(file,true).stairSprint==.25);
  for(const char* bad:{"{","[]",R"({"mods":[]})",R"({"mods":{"FirstPersonView":{"fpv_schema":3}}})",R"({"mods":{"FirstPersonView":{"toggle_key":"F8","toggle_key":"F9"}}})",R"({"unknown":[{"a":1,"\u0061":2}]})"}){
   put(file,bad);
   REQUIRE(!loadPanelSettings(file,false,doc,error)&&read(file)==bad);
  }
  // Existing missing mods is migrated without changing the loader's global flag.
  put(file,R"({"active":false,"unknown":1234567890123456789})");
  REQUIRE(loadPanelSettings(file,false,doc,error));
  REQUIRE(savePanelSettings(file,false,doc,doc.values,error));
  REQUIRE(read(file).find(R"("active":false)")!=std::string::npos);
  REQUIRE(read(file).find(R"("unknown":1234567890123456789)")!=std::string::npos);
  std::cout<<"OK panel settings: two legacy formats, hotkey collision/recovery, six locales, exact unknown bytes, ascent defaults/ranges/round-trip, active/head preservation, backup, guarded save and conflicts\n";
  return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<" ["<<error<<"]\n";return 1;}
}

