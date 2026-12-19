#pragma once
#include <windows.h>
#include <tlhelp32.h>
#include <shlobj.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <filesystem>
#include <fstream>
#include <vector>
#include <memory>
#include <algorithm>
namespace config {
namespace fs=std::filesystem;
using namespace winrt::Windows::Data::Json;
using std::wstring;
using std::string;
using fs::path;
using Obj=JsonObject;
inline void require(bool ok,const wchar_t* msg=L"kSwitch"){if(!ok)throw msg;}
inline auto str(const wstring& s){return JsonValue::CreateStringValue(s);}
inline auto flag(bool v){return JsonValue::CreateBooleanValue(v);}
inline string bytes(const path& file){
 require(fs::is_regular_file(file)&&fs::file_size(file)<=16*1024*1024,L"format");
 std::ifstream f(file,std::ios::binary);
 require(f.good(),L"permission");
 string s((std::istreambuf_iterator<char>(f)),{});
 require(s.size()==fs::file_size(file),L"changed");return s;
}
inline winrt::hstring wide(const string& s){
 auto w=winrt::to_hstring(s);
 require(winrt::to_string(w)==s,L"format");return w;
}
inline Obj parse(const string& raw){
 Obj o{nullptr};require(Obj::TryParse(wide(raw.starts_with("\xef\xbb\xbf")?raw.substr(3):raw),o),L"format");return o;
}
inline Obj json(const path& p){return parse(bytes(p));}
inline bool segment(const wstring& v){
 return !v.empty()&&v.find_first_of(L"/\\:*?\"<>|")==wstring::npos&&v.find(L'\0')==wstring::npos&&v.back()!=L'.'&&v.back()!=L' ';
}
inline path local(){
 PWSTR p=nullptr;winrt::check_hresult(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&p));
 path result=p;CoTaskMemFree(p);return result;
}
inline path kilnRoot(){
 wchar_t env[32768]{};auto n=GetEnvironmentVariableW(L"KILN_DATA_DIR",env,32768);
 if(n>0&&n<32768)return path(env);
 auto root=local()/L"Kiln";
 if(fs::is_regular_file(root/L"data-folder.json"))root=path(json(root/L"data-folder.json").GetNamedString(L"path").c_str());
 require(root.is_absolute(),L"kFolder");return root;
}
inline bool running(){
 auto h=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
 require(h!=INVALID_HANDLE_VALUE,L"kWriteFail");
 PROCESSENTRY32W e{sizeof(e)};bool found=false;
 if(Process32FirstW(h,&e))do{if(!_wcsicmp(e.szExeFile,L"enshrouded.exe")){found=true;break;}}while(Process32NextW(h,&e));
 CloseHandle(h);return found;
}
inline void plainFile(const path& p){
 auto attr=GetFileAttributesW(p.c_str());
 require(attr!=INVALID_FILE_ATTRIBUTES&&!(attr&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_READONLY|FILE_ATTRIBUTE_DIRECTORY)),L"permission");
}
struct Target{
 path file;
 wstring id,name,version;
 bool manual=false,listed=false,allowed=false,installed=false;
 std::vector<string> stamp;
 Obj record(const path& p){stamp.push_back(bytes(p));return parse(stamp.back());}
 void describe(Obj const& profile,const path& root){
  auto list=profile.GetNamedObject(L"mods").GetNamedArray(L"shroudtopia");
  for(auto item:list){
   auto row=item.GetObject();if(row.GetNamedString(L"id",L"")!=L"first_person_view")continue;
   listed=true;allowed=row.GetNamedBoolean(L"enabled",true);
   version=row.GetNamedString(L"version",L"");wstring hash(row.GetNamedString(L"hash",L""));
   if(!root.empty()&&segment(version)&&hash.starts_with(L"kdh1:")&&hash.size()==69&&hash.find_first_not_of(L"0123456789abcdef",5)==wstring::npos){
    auto pkg=root/L"library"/L"shroudtopia"/L"first_person_view"/(version+L"+"+hash.substr(5,8));
    try{
     auto manifest=json(pkg/L"mod.json");
     installed=manifest.GetNamedString(L"id")==L"first_person_view"&&manifest.GetNamedString(L"version")==version&&fs::is_regular_file(pkg/L"first_person_view.dll");
    }catch(...){}
   }
   break;
  }
 }
};
inline Target resolve(bool kiln,const path& selected){
 Target t;
 auto root=selected.empty()?kilnRoot():selected;
 require(root.is_absolute()&&fs::is_directory(root),kiln?L"kFolder":L"wrongFolder");
 path game;
 if(kiln&&fs::is_regular_file(root/L"meta.json")){
  auto meta=t.record(root/L"meta.json");
  t.id=meta.GetNamedString(L"id");require(segment(t.id)&&root.filename()==path(t.id)&&meta.GetNamedNumber(L"format")==1,L"kFolder");
  t.manual=true;t.name=meta.GetNamedString(L"name",L"");t.describe(meta,{});
  t.file=root/L"config"/L"shroudtopia"/L"shroudtopia.json";
 }else{
  if(!kiln&&!selected.empty())game=root;
  else{
   require(fs::is_directory(root/L"installs"),L"kFolder");
   Obj active{nullptr};
   for(auto const& entry:fs::directory_iterator(root/L"installs")){
    auto file=entry.path();
    if(!file.filename().wstring().ends_with(L".active.json"))continue;
    auto ref=t.record(file);wstring gid(ref.GetNamedString(L"gameId"));
    require(segment(gid)&&file.filename()==path(gid+L".active.json"),L"kFolder");
    auto install=t.record(root/L"installs"/(gid+L".json")).GetNamedObject(L"install");
    if(install.GetNamedString(L"kind")!=L"client")continue;
    require(install.GetNamedString(L"id")==gid&&install.GetNamedString(L"exe")==L"enshrouded.exe",L"kFolder");
    require(!active,L"kChoose");active=ref;game=path(install.GetNamedString(L"path").c_str());
   }
   require(active!=nullptr&&game.is_absolute(),L"kChoose");
   if(kiln){
    auto applied=game/L"kiln"/L"profile.json";
    require(fs::exists(applied)&&fs::equivalent(applied,path(active.GetNamedString(L"profileJson").c_str())));
    auto runtime=t.record(applied);
    t.id=active.GetNamedString(L"profileId");
    require(segment(t.id)&&runtime.GetNamedNumber(L"format")==1&&runtime.GetNamedString(L"id")==t.id&&
      runtime.GetNamedNumber(L"generation")==active.GetNamedNumber(L"generation")&&
      runtime.GetNamedString(L"pathMode")==active.GetNamedString(L"pathMode")&&
      runtime.GetNamedString(L"fingerprint")==active.GetNamedString(L"fingerprint"));
    t.name=runtime.GetNamedString(L"name",L"");
    const auto base=root/L"profiles"/t.id;
    auto meta=t.record(base/L"meta.json");require(meta.GetNamedString(L"id")==t.id);
    bool copy=runtime.GetNamedString(L"pathMode")==L"copy";
    auto folder=(copy?game/L"kiln"/L"profiles"/t.id:base)/L"config";
    auto declared=path(runtime.GetNamedString(L"configDir").c_str());
    if(copy)declared=game/L"kiln"/declared;
    require(fs::is_directory(folder)&&declared.is_absolute()&&fs::equivalent(folder,declared));
    t.describe(runtime,root);
    Target configured;configured.describe(meta,{});
    require(t.listed==configured.allowed&&(!t.listed||t.version==configured.version));
    t.listed=configured.listed;t.allowed=configured.allowed;t.version=configured.version;
    t.file=folder/L"shroudtopia"/L"shroudtopia.json";
   }
  }
  require(fs::is_regular_file(game/L"enshrouded.exe"),L"wrongFolder");
  if(!kiln)t.file=game/L"shroudtopia.json";
 }
 require(fs::is_regular_file(t.file),kiln?L"kFirst":L"missing");
 plainFile(t.file);
 // Refuse redirection of a profile's config subtree through a junction.
 if(kiln)for(auto p=t.file.parent_path();;p=p.parent_path()){
  require(!(GetFileAttributesW(p.c_str())&FILE_ATTRIBUTE_REPARSE_POINT),L"permission");
  if(p.filename()==path(t.id)||p==p.root_path())break;
 }
 return t;
}
struct Session{
 bool kiln;path selected;Target target;string source;
 Session(bool mode,const path& selection):kiln(mode),selected(selection),target(resolve(mode,selection)),source(bytes(target.file)){
  parse(source);
  auto h=CreateFileW(target.file.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
  require(h!=INVALID_HANDLE_VALUE,L"permission");CloseHandle(h);
 }
 Obj response()const{
  Obj r;r.SetNamedValue(L"source",JsonValue::CreateStringValue(wide(source)));
  r.SetNamedValue(L"path",str(target.file.wstring()));r.SetNamedValue(L"id",str(target.id));
  r.SetNamedValue(L"name",str(target.name));r.SetNamedValue(L"manual",flag(target.manual));
  r.SetNamedValue(L"listed",flag(target.listed));r.SetNamedValue(L"allowed",flag(target.allowed));
  r.SetNamedValue(L"installed",flag(target.installed));r.SetNamedValue(L"version",str(target.version));return r;
 }
 void validate()const{
  auto now=resolve(kiln,selected);
  require(now.file==target.file&&now.stamp==target.stamp);
  require(bytes(target.file)==source,L"changed");
 }
 void save(const string& data){
  require(!running(),L"kRunning");
  require(data.size()<=16*1024*1024,L"format");
  auto mods=parse(data).GetNamedObject(L"mods",nullptr);
  require(mods!=nullptr,L"format");
  auto settings=mods.GetNamedObject(L"FirstPersonView",nullptr);
  require(settings!=nullptr&&settings.GetNamedNumber(L"fpv_schema",0)==2,L"format");
  validate();if(data==source)return;
  GUID guid{};wchar_t id[40]{};winrt::check_hresult(CoCreateGuid(&guid));StringFromGUID2(guid,id,40);
  SYSTEMTIME time{};GetLocalTime(&time);wchar_t stamp[64]{};
  swprintf_s(stamp,L".fpv-%04u%02u%02u-%02u%02u%02u-",time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond);
  auto prefix=target.file.wstring()+stamp+wstring(id+1,8);
  path temp=prefix+L".tmp",backup=prefix+L".bak";
  auto h=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
  require(h!=INVALID_HANDLE_VALUE,L"kWriteFail");
  DWORD n=0;bool ok=WriteFile(h,data.data(),DWORD(data.size()),&n,nullptr)&&n==data.size()&&FlushFileBuffers(h);CloseHandle(h);
  try{
   require(ok&&bytes(temp)==data,L"kWriteFail");
   require(CopyFileW(target.file.c_str(),backup.c_str(),TRUE),L"kWriteFail");
   require(bytes(backup)==source,L"changed");
   validate();
   require(ReplaceFileW(target.file.c_str(),temp.c_str(),nullptr,0,nullptr,nullptr),L"kWriteFail");
   source=data;require(bytes(target.file)==source,L"changed");
  }catch(...){DeleteFileW(temp.c_str());throw;}
 }
};
}
