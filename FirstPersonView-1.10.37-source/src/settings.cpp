#include "settings.hpp"
#include "profiles.hpp"
#include "kiln_ready.hpp"
#include <windows.h>
#include <roapi.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <fstream>
#include <cwchar>
#include <cmath>
#include <algorithm>
#include <cctype>
#include <atomic>
#include <charconv>
#include <map>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>
using namespace winrt::Windows::Data::Json;
namespace {
template<class T>
void field(JsonObject const& obj,T& value,const char* key,const char* alias,double lo,double hi){
 auto name=winrt::to_hstring(key);
 if(!obj.HasKey(name) && *alias)name=winrt::to_hstring(alias);
 if(!obj.HasKey(name))return;
 auto v=obj.GetNamedValue(name); if(v.ValueType()!=(std::is_same_v<T,bool>?JsonValueType::Boolean:std::is_same_v<T,double>?JsonValueType::Number:JsonValueType::String))throw std::runtime_error(key);
 if constexpr(std::is_same_v<T,bool>)value=v.GetBoolean();
 else if constexpr(std::is_same_v<T,double>){
  value=v.GetNumber();
  if(!std::isfinite(value)||value<lo||value>hi)throw std::runtime_error(key);
 }else value=winrt::to_string(v.GetString());
}
struct Apartment {
 HRESULT hr=RoInitialize(RO_INIT_MULTITHREADED);
 ~Apartment(){winrt::clear_factory_cache();if(SUCCEEDED(hr))RoUninitialize();}
};
}
namespace {
Settings defaultsFor(bool kiln) {
 Settings cfg;
 if(kiln){cfg.key="DELETE";cfg.vk=VK_DELETE;}
 return cfg;
}
std::string trimUpper(std::string s){
 auto ws=[](unsigned char c){return c==' '||c=='\t'||c=='\r'||c=='\n';};
 while(!s.empty()&&ws(static_cast<unsigned char>(s.back())))s.pop_back();
 size_t i=0;while(i<s.size()&&ws(static_cast<unsigned char>(s[i])))++i;
 s.erase(0,i);
 std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return c>='a'&&c<='z'?char(c-'a'+'A'):char(c);});
 return s;
}
int keyCode(const std::string& key){
 struct Key {const char* name; int code;};
 static constexpr Key keys[]={
#include "keys.inc"
 };
 auto canonical=trimUpper(key);
 auto it=std::find_if(std::begin(keys),std::end(keys),[&](Key k){return k.name==canonical;});
 return it==std::end(keys)?0:it->code;
}
// A side-specific modifier also sets its generic GetAsyncKeyState virtual key.
// Preserve the camera key if a legacy/new panel preference overlaps physically.
bool keysOverlap(int a,int b) noexcept {
 if(a==b)return true;
 const auto overlap=[&](int generic,int left,int right){return (a==generic&&(b==left||b==right))||(b==generic&&(a==left||a==right));};
 return overlap(VK_SHIFT,VK_LSHIFT,VK_RSHIFT)||overlap(VK_CONTROL,VK_LCONTROL,VK_RCONTROL)||overlap(VK_MENU,VK_LMENU,VK_RMENU);
}
std::string normalizedLanguage(std::string code){
 code=trimUpper(std::move(code));
 return code=="EN"?"en":code=="RU"?"ru":code=="FR"?"fr":code=="DE"?"de":code=="JA"?"ja":code=="ZH"?"zh":"";
}
std::string_view withoutBom(std::string_view text){
 if(text.starts_with("\xef\xbb\xbf"))text.remove_prefix(3);
 return text;
}
Settings parseSettingsText(std::string_view text,bool kiln){
 Settings cfg=defaultsFor(kiln);
 JsonObject root{nullptr}; if(!JsonObject::TryParse(winrt::to_hstring(withoutBom(text)),root))throw std::runtime_error("invalid JSON");
 if(!root.HasKey(L"mods"))return cfg;
 auto mods=root.GetNamedObject(L"mods");
 if(!mods.HasKey(L"FirstPersonView"))return cfg;
 auto obj=mods.GetNamedObject(L"FirstPersonView");
 if(obj.HasKey(L"fpv_schema")&&obj.GetNamedNumber(L"fpv_schema")!=2)throw std::runtime_error("schema");
#define FIELD(id,key,alias,initial,low,high) field(obj,cfg.id,key,alias,low,high);
#include "fields.inc"
#undef FIELD
 cfg.head=true; // Legacy false values cannot disable local first-person masking.
 if(cfg.full<=cfg.start||cfg.fast<=cfg.slow)throw std::runtime_error("speed thresholds");
 cfg.key=trimUpper(std::move(cfg.key));
 if(!(cfg.vk=keyCode(cfg.key)))throw std::runtime_error("toggle_key");
 // New menu preferences cannot disable a valid legacy FPV configuration.
 // Keep the existing camera binding even if it is F8.
 try{
  if(obj.HasKey(L"menu_key")&&obj.GetNamedValue(L"menu_key").ValueType()==JsonValueType::String){
   auto key=trimUpper(winrt::to_string(obj.GetNamedString(L"menu_key")));
   int vk=keyCode(key);
   if(vk){cfg.menuKey=std::move(key);cfg.menuVk=vk;}
  }
  if(obj.HasKey(L"ui_language")&&obj.GetNamedValue(L"ui_language").ValueType()==JsonValueType::String){
   auto code=normalizedLanguage(winrt::to_string(obj.GetNamedString(L"ui_language")));
   if(!code.empty())cfg.language=std::move(code);
  }
 }catch(const winrt::hresult_error&){}
 if(keysOverlap(cfg.menuVk,cfg.vk)){cfg.menuKey=cfg.vk==119?"F7":"F8";cfg.menuVk=keyCode(cfg.menuKey);}
 return cfg;
}
}
Settings readSettings(const std::filesystem::path& file,bool kiln){
 if(!std::filesystem::exists(file))return defaultsFor(kiln);
 Apartment apartment; try {
  std::ifstream in(file,std::ios::binary);
  if(!in || std::filesystem::file_size(file)>16*1024*1024)throw std::runtime_error("config file");
  std::string text((std::istreambuf_iterator<char>(in)),{});
  if(text.size()>16*1024*1024)throw std::runtime_error("config file");
  return parseSettingsText(text,kiln);
 }catch(const winrt::hresult_error&){throw std::runtime_error("invalid JSON object");}
}
// One read handle binds timestamp, size and JSON content to the same snapshot.
// A writer with the previous generation open causes a short retry, not admission.
namespace fpv::kiln {
bool singleRadianceGeneration(const std::filesystem::path& file,const std::filesystem::path& expected) noexcept {
 try{
  std::error_code ec;const auto bytes=std::filesystem::file_size(file,ec);
  if(ec||!bytes||bytes>2*1024*1024)return false;
  std::ifstream in(file,std::ios::binary);std::string txt(size_t(bytes),char{});
  if(!in.read(txt.data(),std::streamsize(bytes))||in.peek()!=EOF)return false;
  Apartment apartment;JsonObject root{nullptr};if(!JsonObject::TryParse(winrt::to_hstring(txt),root))return false;
  if(root.GetNamedNumber(L"format")!=1||root.GetNamedNumber(L"pid")!=GetCurrentProcessId()||
     root.GetNamedString(L"plugin")!=L"kiln-greeneye"||root.GetNamedString(L"side")!=L"client"||
     root.GetNamedString(L"status")!=L"running"||root.GetNamedBoolean(L"hotReload")||
     root.GetNamedBoolean(L"steppedAside")||root.GetNamedNumber(L"greeneyeApi")!=2)return false;
  unsigned matches=0;for(auto const& item:root.GetNamedArray(L"mods")){
   auto m=item.GetObject();if(m.GetNamedString(L"id",L"")!=L"radiance")continue;
   if(++matches!=1||m.GetNamedString(L"version")!=L"1.3.2"||m.GetNamedString(L"status")!=L"started"||
      m.GetNamedString(L"origin")!=L"profile"||m.GetNamedString(L"side")!=L"client"||
      m.GetNamedNumber(L"generation")!=1||m.GetNamedNumber(L"generations")!=1||m.GetNamedNumber(L"api")!=2)return false;
   auto f=m.GetNamedString(L"dll");if(std::wstring_view(f.c_str(),f.size()).find(wchar_t(0))!=std::wstring_view::npos||
      std::filesystem::path(f.c_str()).lexically_normal()!=expected.lexically_normal())return false;
  }
  return matches==1;
 }catch(...){return false;}
}
MapResult inspectMap(const std::filesystem::path& file) noexcept {
 constexpr DWORD maxBytes=8*1024*1024;
 constexpr MapResult waiting{MapStatus::pending,false,"map not ready"};
 try {
  struct File { HANDLE h; ~File(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);} };
  File f{CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,
                     OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_SEQUENTIAL_SCAN,nullptr)};
  if(f.h==INVALID_HANDLE_VALUE)return waiting;
  BY_HANDLE_FILE_INFORMATION info{}; FILETIME start{},exitTime{},kernel{},user{};
  if(!GetFileInformationByHandle(f.h,&info)||
     !GetProcessTimes(GetCurrentProcess(),&start,&exitTime,&kernel,&user))return waiting;
  if(CompareFileTime(&info.ftLastWriteTime,&start)<0)return waiting;
  if(info.nFileSizeHigh||info.nFileSizeLow>maxBytes)
   return {MapStatus::rejected,false,"map exceeds size limit"};
  if(!info.nFileSizeLow)return waiting;
  std::string text(info.nFileSizeLow,'\0');DWORD read{};
  if(!ReadFile(f.h,text.data(),info.nFileSizeLow,&read,nullptr)||read!=info.nFileSizeLow)return waiting;
  if(text.starts_with("\xef\xbb\xbf"))text.erase(0,3);
  Apartment apartment;
  JsonObject root{nullptr};
  if(!JsonObject::TryParse(winrt::to_hstring(text),root))return waiting;
  if(root.GetNamedNumber(L"format")!=1)return {MapStatus::rejected,false,"unsupported map format"};
  if(root.HasKey(L"pid")&&root.GetNamedNumber(L"pid")!=GetCurrentProcessId())return waiting;
  if(root.HasKey(L"phase")){
   auto phase=root.GetNamedString(L"phase");
   if(phase!=L"boot"&&phase!=L"world"&&phase!=L"change")return waiting;
  }
  const auto version=root.GetNamedString(L"kiln",L"");
  const auto* runtime=runtimeFor({version.c_str(),version.size()});
  bool exact=false;
  if(runtime&&root.HasKey(L"pid")&&root.HasKey(L"phase")&&root.HasKey(L"generated")){
   auto generated=root.GetNamedString(L"generated");SYSTEMTIME stamp{};FILETIME created{},now{};
   unsigned y{},mo{},day{},h{},m{},sec{};
   if(generated.size()==20&&swscanf_s(generated.c_str(),L"%4u-%2u-%2uT%2u:%2u:%2uZ",&y,&mo,&day,&h,&m,&sec)==6){
    stamp.wYear=WORD(y);stamp.wMonth=WORD(mo);stamp.wDay=WORD(day);stamp.wHour=WORD(h);stamp.wMinute=WORD(m);stamp.wSecond=WORD(sec);
    if(SystemTimeToFileTime(&stamp,&created)){
     GetSystemTimeAsFileTime(&now);
     auto ticks=[](FILETIME t){return (std::uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
     // Report timestamps have seconds resolution. PID and handle mtime must also match.
     exact=ticks(created)+10000000ull>=ticks(start)&&ticks(created)<=ticks(now)+10000000ull;
    }
   }
   if(!exact)return waiting;
  }
  bool slot=false;
  if(exact&&root.HasKey(L"linkSlots")){
   auto slots=root.GetNamedObject(L"linkSlots");
   slot=slots.GetNamedNumber(L"used")>=0&&slots.GetNamedNumber(L"used")<slots.GetNamedNumber(L"cap")&&root.GetNamedArray(L"targets").Size()<480;
   // Conservative headroom below the 512 target-slot limit; snapshot, not an atomic reservation. Registry confirmation is still required.
  }
  // Admit the hosted Greeneye form only when the exact, current registry
  // report corroborates the complete known local map call. A missing/truncated
  // code-patch report is not proof of this additional route.
  const MapPackage* mapRelay=nullptr; unsigned lightRows=0,lightSeen=0,altarRows=0,altarSeen=0;
  if(exact&&root.HasKey(L"codePatches")){
   try{
    auto patches=root.GetNamedObject(L"codePatches");
    auto rows=patches.GetNamedArray(L"rows");
    if(patches.GetNamedBoolean(L"available")&&patches.GetNamedNumber(L"total")==rows.Size()){
     bool seenRelay=false;
     for(auto row:rows){
      auto patch=row.GetObject();
      if(!patch.HasKey(L"rva")||patch.GetNamedValue(L"rva").ValueType()!=JsonValueType::String)continue;
      auto rva=patch.GetNamedString(L"rva");
      if(runtime==&builds[1]&&(rva==L"0x2ba8e0"||rva==L"0xeb9ef0")){
       bool system=rva==L"0x2ba8e0";unsigned bit=system?1u:2u;
       if(altarSeen&bit)return {MapStatus::rejected,false,"duplicate AltarSurvey entry row"};
       altarSeen|=bit;auto by=patch.GetNamedString(L"by",L"");
       if(patch.GetNamedNumber(L"size",0)==double(system?altarSystemBytes:altarPivotBytes)&&
          std::wstring_view(by.c_str(),by.size())==(system?altarSystemReport:altarPivotReport))altarRows|=bit;
      }
      if(runtime==&builds[1])for(unsigned i=0;i<radianceCalls.size();++i){
       const auto& call=radianceCalls[i];
       if(std::wstring_view(rva.c_str(),rva.size())!=call.rva)continue;
       const unsigned bit=1u<<i;
       if(lightSeen&bit)return {MapStatus::rejected,false,"duplicate Radiance call row"};
       lightSeen|=bit;
       auto by=patch.GetNamedString(L"by",L"");
       auto called=patch.GetNamedString(L"called",L"");
       auto symbol=patch.GetNamedString(L"calledSymbol",L"");
       if(patch.GetNamedNumber(L"size",0)==5&&std::wstring_view(called.c_str(),called.size())==call.called&&
          std::wstring_view(symbol.c_str(),symbol.size())==call.symbol&&
          std::wstring_view(by.c_str(),by.size())==call.owner->report)lightRows|=bit;
      }
      if(rva!=L"0x2baa12")continue;
      if(seenRelay)return {MapStatus::rejected,false,"duplicate camera call patch row"};
      seenRelay=true;
      if(patch.GetNamedNumber(L"size",0)==5&&patch.GetNamedString(L"called",L"")==L"0xeb9ef0"&&
         patch.GetNamedString(L"calledSymbol",L"")==L"rules/client.CameraTransform"){
       const auto by=patch.GetNamedString(L"by",L"");const std::wstring_view owner{by.c_str(),by.size()};
       if(owner==worstMap.report)mapRelay=&worstMap;
       else if(runtime==&builds[1]&&owner==hdMap.report)mapRelay=&hdMap;
      }
     }
    }
   }catch(...){mapRelay=nullptr;lightRows=0;altarRows=0;}
  }
  unsigned systems=0,systemSeen=0;bool ownPivot=false,pivotSeen=false,ownIterator=false,iteratorSeen=false,ownAltarPivot=false;
  const wchar_t* systemRvas[]={L"0x2ba8e0",L"0x38dc60",L"0x3183e0",L"0x3189e0"};
  bool equipment=false,seen=false;
  for(auto item:root.GetNamedArray(L"targets")){
   auto t=item.GetObject();
   // Non-game-module rows may have a null RVA in modern Kiln maps.
   if(!t.HasKey(L"rva")||t.GetNamedValue(L"rva").ValueType()!=JsonValueType::String)continue;
   const auto rva=t.GetNamedString(L"rva");
   if(exact){
    for(unsigned i=0;i<4;i++)if(rva==systemRvas[i]){
     if(systemSeen&(1u<<i))return {MapStatus::rejected,false,"duplicate system row"};
     systemSeen|=1u<<i;
     if(t.GetNamedValue(L"foreignBefore").ValueType()!=JsonValueType::Null||
        t.GetNamedValue(L"foreignOver").ValueType()!=JsonValueType::Null)continue;
     auto links=t.GetNamedArray(L"links");if(links.Size()!=1)continue;
     auto l=links.GetObjectAt(0);
     if(l.GetNamedString(L"owner")==L"service:kiln-types.dll"&&l.GetNamedString(L"kind")==L"raw"&&
        l.GetNamedString(L"label")==L"types/system-update")systems|=1u<<i;
    }
    if(rva==L"0xeb9ef0"||rva==L"0x9c94b0"){
     bool pivot=rva==L"0xeb9ef0";
     bool& seenLink=pivot?pivotSeen:iteratorSeen;
     if(seenLink)return {MapStatus::rejected,false,"duplicate native camera or iterator row"};seenLink=true;
     if(t.GetNamedValue(L"foreignOver").ValueType()==JsonValueType::Null){
      auto links=t.GetNamedArray(L"links");if(links.Size()==1){auto l=links.GetObjectAt(0);
       bool ours=l.GetNamedString(L"owner")==L"shroudtopia:firstpersonview"&&l.GetNamedString(L"kind")==L"raw"&&l.GetNamedString(L"label")==L"shroudtopia/FirstPersonView";
       auto before=t.GetNamedValue(L"foreignBefore");
       if(before.ValueType()==JsonValueType::Null)(pivot?ownPivot:ownIterator)=ours;
       else if(ours&&pivot&&runtime==&builds[1]&&before.ValueType()==JsonValueType::Object){
        auto f=before.GetObject();
        auto module=f.GetNamedString(L"module",L""),path=f.GetNamedString(L"path",L""),offset=f.GetNamedString(L"offset",L"");
        ownAltarPivot=f.HasKey(L"own")&&!f.GetNamedBoolean(L"own")&&std::wstring_view(module.c_str(),module.size())==altarFile&&
          std::wstring_view(path.c_str(),path.size())==altarPath&&std::wstring_view(offset.c_str(),offset.size())==L"0xcea0";
        ownPivot=ownAltarPivot;
       }
      }
     }
    }
   }
   if(rva!=L"0x388dc0")continue;
   if(seen)return {MapStatus::rejected,false,"duplicate equipment row"};
   seen=true;
   if(t.GetNamedString(L"gameFunction")!=L"visuals.resolveEquipmentVisuals"||
      t.GetNamedValue(L"foreignBefore").ValueType()!=JsonValueType::Null||
      t.GetNamedValue(L"foreignOver").ValueType()!=JsonValueType::Null)continue;
   for(auto link:t.GetNamedArray(L"links")){
    auto l=link.GetObject();
    if(l.GetNamedString(L"owner")==L"kiln"&&l.GetNamedString(L"kind")==L"typed"&&
       l.GetNamedString(L"label")==L"visuals.resolveEquipmentVisuals")equipment=true;
   }
  }
  return {MapStatus::ready,equipment,"current map ready",systems,exact?runtime:nullptr,ownPivot,slot,mapRelay,lightRows==7u,ownIterator,bool((altarRows&1u)&&((altarRows&2u)||ownAltarPivot)),ownAltarPivot};
 }catch(...){return waiting;}
}
}
bool equipmentChain(const std::filesystem::path& file){
 return fpv::kiln::inspectMap(file).equipment;
}

namespace {
constexpr size_t panelMaxBytes=16*1024*1024;
void errorCode(std::string& error,const char* code) noexcept {
 try{error=code;}catch(...){}
}
bool validField(bool,double,double){return true;}
bool validField(double value,double low,double high){return std::isfinite(value)&&value>=low&&value<=high;}
bool validField(const std::string&,double,double){return true;}

bool normalizedDraft(const Settings& draft,Settings& out,std::string& error){
 out=draft;
#define FIELD(id,key,alias,initial,low,high) if(!validField(out.id,low,high)){error="invalid_settings";return false;}
#include "fields.inc"
#undef FIELD
 if(out.full<=out.start||out.fast<=out.slow){error="invalid_settings";return false;}
 out.key=trimUpper(std::move(out.key));
 out.menuKey=trimUpper(std::move(out.menuKey));
 out.vk=keyCode(out.key);
 out.menuVk=keyCode(out.menuKey);
 if(!out.vk||!out.menuVk){error="invalid_key";return false;}
 if(keysOverlap(out.vk,out.menuVk)){error="key_conflict";return false;}
 out.language=normalizedLanguage(std::move(out.language));
 if(out.language.empty()){error="invalid_language";return false;}
 if(!out.head){error="head_read_only";return false;}
 error.clear();return true;
}
bool settingsEqual(const Settings& a,const Settings& b){
#define FIELD(id,key,alias,initial,low,high) if(a.id!=b.id)return false;
#include "fields.inc"
#undef FIELD
 return a.vk==b.vk&&a.menuKey==b.menuKey&&a.menuVk==b.menuVk&&a.language==b.language;
}

// Preserve every unedited byte, including unknown 64-bit JSON numbers, the
// UTF-8 BOM, other mods, unknown nested data and legacy aliases. WinRT parses
// the typed values but is deliberately not used to serialize the whole file.
struct JsonNode {
 size_t begin{},end{};
 char kind{};
 std::map<std::string,JsonNode,std::less<>> members;
};
class JsonRanges {
 std::string_view text;
 size_t pos=0,nodes=0;
 void space(){while(pos<text.size()&&(text[pos]==' '||text[pos]=='\t'||text[pos]=='\r'||text[pos]=='\n'))++pos;}
 char peek(){space();return pos<text.size()?text[pos]:'\0';}
 void expect(char c){if(peek()!=c)throw std::runtime_error("invalid JSON ranges");++pos;}
 std::pair<size_t,size_t> quoted(){
  space();size_t begin=pos;
  if(pos>=text.size()||text[pos++]!='"')throw std::runtime_error("invalid JSON string");
  while(pos<text.size()){
   char c=text[pos++];
   if(c=='"')return {begin,pos};
   if(c=='\\'){
    if(pos==text.size())break;
    ++pos; // full JSON / escape validation was already done by WinRT.
   }
  }
  throw std::runtime_error("unterminated JSON string");
 }
 JsonNode value(unsigned depth,bool keep){
  if(depth>128||++nodes>200000)throw std::runtime_error("JSON complexity");
  char kind=peek();JsonNode node{pos,0,kind,{}};
  if(kind=='{'){
   ++pos;
   std::map<std::string,JsonNode,std::less<>> seen;
   if(peek()!='}'){
    for(;;){
     auto [a,b]=quoted();
     auto name=winrt::to_string(JsonValue::Parse(winrt::to_hstring(text.substr(a,b-a))).GetString());
     expect(':');auto member=value(depth+1,keep);
     if(!seen.emplace(std::move(name),std::move(member)).second)throw std::runtime_error("duplicate JSON key");
     if(peek()=='}')break;
     expect(',');
    }
   }
   expect('}');
   if(keep)node.members=std::move(seen);
  }else if(kind=='['){
   ++pos;
   if(peek()!=']'){
    for(;;){value(depth+1,false);if(peek()==']')break;expect(',');}
   }
   expect(']');
  }else if(kind=='"'){
   quoted();
  }else{
   // WinRT has already validated literal syntax. Find exactly its byte span.
   size_t start=pos;
   while(pos<text.size()&&text[pos]!=','&&text[pos]!=']'&&text[pos]!='}'&&
         text[pos]!=' '&&text[pos]!='\r'&&text[pos]!='\n'&&text[pos]!='\t')++pos;
   if(pos==start)throw std::runtime_error("invalid JSON value");
  }
  node.end=pos;return node;
 }
public:
 explicit JsonRanges(std::string_view data):text(data){if(text.starts_with("\xef\xbb\xbf"))pos=3;}
 JsonNode root(bool requireObject=true){auto node=value(0,true);space();if(pos!=text.size()||(requireObject&&node.kind!='{'))throw std::runtime_error("invalid root");return node;}
};
const JsonNode* child(const JsonNode& node,std::string_view key){
 auto it=node.members.find(key);return it==node.members.end()?nullptr:&it->second;
}
std::string jsonString(const std::string& val){
 return winrt::to_string(JsonValue::CreateStringValue(winrt::to_hstring(val)).Stringify());
}
std::string jsonValue(bool val){return val?"true":"false";}
std::string jsonValue(double val){
 char data[64]{};
 auto [end,ec]=std::to_chars(data,data+sizeof(data),val);
 if(ec!=std::errc{})throw std::runtime_error("number encoding");
 return std::string(data,end);
}
std::string jsonValue(const std::string& val){return jsonString(val);}
using JsonFields=std::vector<std::pair<std::string,std::string>>;
std::string createObject(const JsonFields& fields){
 std::string out="{";
 for(const auto& [key,value]:fields){
  if(out.size()!=1)out+=",";
  out+="\n      "+jsonString(key)+": "+value;
 }
 out+="\n    }";return out;
}
struct Edit{size_t start,end;std::string text;};
std::string editObject(std::string source,const JsonNode& object,const JsonFields& fields){
 if(object.kind!='{')throw std::runtime_error("invalid object");
 std::vector<Edit> edits;JsonFields extra;
 for(const auto& [key,value]:fields){
  if(auto old=child(object,key)){
   if(source.compare(old->begin,old->end-old->begin,value)!=0)edits.push_back({old->begin,old->end,value});
  }else extra.emplace_back(key,value);
 }
 if(!extra.empty()){
  std::string add=object.members.empty()?"":",";
  bool first=true;
  for(const auto& [key,value]:extra){if(!first)add+=",";first=false;add+="\n      "+jsonString(key)+": "+value;}
  add+="\n    ";edits.push_back({object.end-1,object.end-1,std::move(add)});
 }
 std::sort(edits.begin(),edits.end(),[](auto const& a,auto const& b){return a.start>b.start;});
 for(const auto& e:edits)source.replace(e.start,e.end-e.start,e.text);
 return source;
}
std::string renderPanelSettings(std::string source,const Settings& cfg){
 auto root=JsonRanges(source).root();
 auto mods=child(root,"mods");
 if(mods&&mods->kind!='{')throw std::runtime_error("invalid mods");
 auto section=mods?child(*mods,"FirstPersonView"):nullptr;
 if(section&&section->kind!='{')throw std::runtime_error("invalid FPV section");
 JsonFields fields{{"fpv_schema","2"}};
 // Never alter the loader's live active switch or raw legacy head state.
 // For a new section only, create its non-surprising enabled default.
 if(!section){fields.emplace_back("active",jsonValue(cfg.enabled));fields.emplace_back("hide_head","true");}
#define FIELD(id,key,alias,initial,low,high) if(std::string_view(key)!="active"&&std::string_view(key)!="hide_head")fields.emplace_back(key,jsonValue(cfg.id));
#include "fields.inc"
#undef FIELD
 fields.emplace_back("menu_key",jsonValue(cfg.menuKey));
 fields.emplace_back("ui_language",jsonValue(cfg.language));
 if(section)return editObject(std::move(source),*section,fields);
 if(mods)return editObject(std::move(source),*mods,{{"FirstPersonView",createObject(fields)}});
 return editObject(std::move(source),root,{{"mods",createObject({{"FirstPersonView",createObject(fields)}})}});
}

struct FileHandle {
 HANDLE value=INVALID_HANDLE_VALUE;
 FileHandle()=default;
 FileHandle(const FileHandle&)=delete;
 FileHandle& operator=(const FileHandle&)=delete;
 ~FileHandle(){close();}
 void close()noexcept{if(value!=INVALID_HANDLE_VALUE){CloseHandle(value);value=INVALID_HANDLE_VALUE;}}
};
struct Snapshot {
 FileHandle handle;
 bool exists=false;
 std::string bytes;
 BY_HANDLE_FILE_INFORMATION info{};
};
bool sameFile(const BY_HANDLE_FILE_INFORMATION& a,const BY_HANDLE_FILE_INFORMATION& b) {
 return a.dwVolumeSerialNumber==b.dwVolumeSerialNumber&&a.nFileIndexHigh==b.nFileIndexHigh&&a.nFileIndexLow==b.nFileIndexLow&&
        a.nFileSizeHigh==b.nFileSizeHigh&&a.nFileSizeLow==b.nFileSizeLow&&CompareFileTime(&a.ftLastWriteTime,&b.ftLastWriteTime)==0;
}
bool snapshot(const std::filesystem::path& file,Snapshot& s){
 // Hold one read handle: in-place writers cannot modify the captured file while
 // this transaction is active; a competing atomic replacement is detected by
 // reopening the pathname and comparing both identity and contents.
 s.handle.value=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,
     OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
 if(s.handle.value==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND;
 s.exists=true;
 if(GetFileType(s.handle.value)!=FILE_TYPE_DISK||!GetFileInformationByHandle(s.handle.value,&s.info)||
    (s.info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||
    s.info.nFileSizeHigh||s.info.nFileSizeLow>panelMaxBytes)return false;
 s.bytes.resize(s.info.nFileSizeLow);
 DWORD got=0;
 if(!s.bytes.empty()&&(!ReadFile(s.handle.value,s.bytes.data(),s.info.nFileSizeLow,&got,nullptr)||got!=s.info.nFileSizeLow))return false;
 BY_HANDLE_FILE_INFORMATION after{};
 return GetFileInformationByHandle(s.handle.value,&after)&&sameFile(s.info,after);
}
bool exactFile(const std::filesystem::path& file,const std::string& bytes){
 Snapshot s;return snapshot(file,s)&&s.exists&&s.bytes==bytes;
}
bool writeNewFile(const std::filesystem::path& file,const std::string& bytes){
 if(bytes.size()>panelMaxBytes)return false;
 FileHandle h;
 h.value=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(h.value==INVALID_HANDLE_VALUE)return false;
 DWORD written=0;
 bool ok=WriteFile(h.value,bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr)&&
         written==bytes.size()&&FlushFileBuffers(h.value);
 h.close();
 if(ok)ok=exactFile(file,bytes);
 if(!ok)DeleteFileW(file.c_str());
 return ok;
}
std::filesystem::path uniquePrefix(const std::filesystem::path& file){
 static std::atomic_uint counter{};
 auto result=file;
 result+=L".fpv-panel-"+std::to_wstring(GetCurrentProcessId())+L"-"+
         std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(++counter);
 return result;
}
struct TempFile {
 std::filesystem::path file;
 bool armed=false;
 ~TempFile(){if(armed)DeleteFileW(file.c_str());}
};
// Shared atomic replacement, independent of JSON schema. The caller has already
// validated the source snapshot and the proposed bytes before calling this.
bool commitSnapshot(const std::filesystem::path& file,Snapshot& before,const std::string& updated,std::string& error){
  auto prefix=uniquePrefix(file);
  auto temp=prefix;temp+=L".tmp";
  auto backup=prefix;backup+=L".bak";
  TempFile scratch{temp,false};
  if(!writeNewFile(temp,updated)){error="write_failed";return false;}
  scratch.armed=true;
  // Byte-exact recovery copy before any replacement. Retain the verified
  // backup on failure as well as success.
  if(before.exists&&!writeNewFile(backup,before.bytes)){error="write_failed";return false;}
  Snapshot current;
  if(!snapshot(file,current)){error="write_failed";return false;}
  if(current.exists!=before.exists||current.bytes!=before.bytes||
     (before.exists&&!sameFile(before.info,current.info))){error="config_changed";return false;}
  // Win32 replacement of an existing destination can fail while read handles
  // are open, even with FILE_SHARE_DELETE. Close only after verifying identity
  // and bytes, and ask ReplaceFileW for the actual displaced file. This
  // preserves ACLs and detects a competing rename between check and commit.
  before.handle.close();current.handle.close();
  if(before.exists){
   auto displaced=prefix;displaced+=L".displaced";
   if(!ReplaceFileW(file.c_str(),temp.c_str(),displaced.c_str(),0,nullptr,nullptr)){
    // Some replacement errors can have moved the previous file but not yet
    // installed the replacement. Recover only a missing path and never
    // overwrite a competing writer; the exact preflight .bak is retained.
    Snapshot live;
    if(snapshot(file,live)&&!live.exists){
     Snapshot previous;
     if(snapshot(displaced,previous)&&previous.exists){
      previous.handle.close();
      MoveFileExW(displaced.c_str(),file.c_str(),MOVEFILE_WRITE_THROUGH);
     }else{
      auto rescue=prefix;rescue+=L".rescue";
      if(writeNewFile(rescue,before.bytes)){
       if(!MoveFileExW(rescue.c_str(),file.c_str(),MOVEFILE_WRITE_THROUGH))
        DeleteFileW(rescue.c_str());
      }
     }
    }
    error="write_failed";return false;
   }
   scratch.armed=false;
   Snapshot previous;
   if(!snapshot(displaced,previous)||!previous.exists){error="verify_failed";return false;}
   if(previous.bytes!=before.bytes){
    // A competing atomic replacement won the narrow window between our
    // final comparison and commit. Preserve exactly what was displaced.
    // Restore it only if our just-written document is still current.
    auto otherBytes=previous.bytes;previous.handle.close();
    if(exactFile(file,updated)){
     auto reverted=prefix;reverted+=L".reverted";
     if(ReplaceFileW(file.c_str(),displaced.c_str(),reverted.c_str(),0,nullptr,nullptr)&&exactFile(file,otherBytes)){
      if(exactFile(reverted,updated))DeleteFileW(reverted.c_str());
      error="config_changed";return false;
     }
    }
    error="verify_failed";return false;
   }
   previous.handle.close();
   if(!exactFile(file,updated)){error="verify_failed";return false;}
   // Redundant displaced original is byte-identical to the verified .bak.
   DeleteFileW(displaced.c_str());
  }else{
   // Same-directory atomic create, never replace a newly created file.
   if(!MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_WRITE_THROUGH)){error="write_failed";return false;}
   scratch.armed=false;
   if(!exactFile(file,updated)){error="verify_failed";return false;}
  }
  error.clear();return true;
}
}
bool validatePanelSettings(const Settings& draft,bool kiln,std::string& error) noexcept {
 try{(void)kiln;Settings norm;return normalizedDraft(draft,norm,error);}catch(...){errorCode(error,"invalid_settings");return false;}
}
bool loadPanelSettings(const std::filesystem::path& file,bool kiln,PanelDocument& document,std::string& error) noexcept {
 try{
  if(!file.is_absolute()){error="load_failed";return false;}
  Snapshot s;
  if(!snapshot(file,s)){error="load_failed";return false;}
  if(kiln&&!s.exists){error="config_missing";return false;}
  PanelDocument d;d.file=file.lexically_normal();d.kiln=kiln;d.exists=s.exists;d.source=std::move(s.bytes);
  if(s.exists){
   Apartment apartment;
   d.values=parseSettingsText(d.source,kiln);
   JsonRanges(d.source).root(); // Refuse ambiguous duplicate keys / malformed trees.
  }else d.values=defaultsFor(kiln);
  d.loaded=true;document=std::move(d);error.clear();return true;
 }catch(...){errorCode(error,"load_failed");return false;}
}
bool savePanelSettings(const std::filesystem::path& file,bool kiln,PanelDocument& document,const Settings& draft,std::string& error) noexcept {
 try{
  if(!document.loaded||!file.is_absolute()||file.lexically_normal()!=document.file||kiln!=document.kiln){
   error="load_failed";return false;
  }
  if(draft.enabled!=document.values.enabled){error="active_read_only";return false;}
  Settings norm;if(!normalizedDraft(draft,norm,error))return false;
  Snapshot before;
  if(!snapshot(file,before)){error="write_failed";return false;}
  if(before.exists!=document.exists||before.bytes!=document.source){error="config_changed";return false;}
  if(kiln&&!before.exists){error="config_missing";return false;}
  Apartment apartment;
  // A new manual configuration must not switch off the host by omitting its
  // global enable key. Existing root/section enable fields are never touched.
  const std::string base=before.exists?before.bytes:"{\"active\":true}";
  auto updated=renderPanelSettings(base,norm);
  if(updated.size()>panelMaxBytes||!settingsEqual(parseSettingsText(updated,kiln),norm)){
   error="invalid_settings";return false;
  }
  JsonRanges(updated).root();
  if(before.exists&&updated==before.bytes){document.values=std::move(norm);error.clear();return true;}
  if(!commitSnapshot(file,before,updated,error))return false;
  document.values=std::move(norm);document.source=std::move(updated);document.exists=true;error.clear();return true;
 }catch(...){errorCode(error,"write_failed");return false;}
}


namespace {
constexpr size_t maxProfiles=128;
constexpr size_t profileMaxBytes=2*1024*1024;
constexpr int maxProfileNameUnits=64;
std::filesystem::path profilePath(const std::filesystem::path& config){
 auto path=config;path+=L".fpv-presets.json";return path;
}
bool whitespace(wchar_t c) noexcept {
 return (c>=9&&c<=13)||c==32||c==0xA0||c==0x1680||(c>=0x2000&&c<=0x200A)||
  c==0x2028||c==0x2029||c==0x202F||c==0x205F||c==0x3000||c==0xFEFF;
}
std::string normalizedName(std::string_view name){
 if(name.empty()||name.size()>1024)return {};
 const int size=static_cast<int>(name.size());
 int units=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),size,nullptr,0);
 if(units<=0)return {};
 std::wstring wide(static_cast<size_t>(units),L'\0');
 if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),size,wide.data(),units)!=units)return {};
 size_t first=0,last=wide.size();while(first<last&&whitespace(wide[first]))++first;while(last>first&&whitespace(wide[last-1]))--last;
 if(first==last||last-first>maxProfileNameUnits)return {};
 for(size_t i=first;i<last;++i){auto c=wide[i];
  if(c<32||(c>=0x7f&&c<=0x9f)||c==0x2028||c==0x2029||(c>=0x202a&&c<=0x202e)||(c>=0x2066&&c<=0x2069))return {};
 }
 auto n=static_cast<int>(last-first);
 int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide.data()+first,n,nullptr,0,nullptr,nullptr);
 if(bytes<=0)return {};
 std::string result(static_cast<size_t>(bytes),'\0');
 if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide.data()+first,n,result.data(),bytes,nullptr,nullptr)!=bytes)return {};
 return result;
}
// Presets include all editable camera fields and the legacy camera toggle, but
// never active/head or panel language/menu binding. Those belong to the loader
// and UI. Canonicalize internal-only defaults for exact comparison/round-trip.
bool profileSettings(const Settings& draft,Settings& result,std::string& error){
 if(!normalizedDraft(draft,result,error))return false;
 result.enabled=true;result.head=true;result.language="en";
 result.menuKey=result.vk==VK_F8?"F7":"F8";result.menuVk=keyCode(result.menuKey);return true;
}
// Format-1 native presets written before r33 contain every older field but
// legitimately omit the two newly exposed ascent settings. Treat only these
// exact absent keys as the accepted r32 defaults; malformed values and any
// missing/unknown older field still make a canonical preset invalid.
constexpr bool optionalAscentProfileField(std::string_view key) noexcept {
 return key=="steep_ascent_height_max_m"||key=="steep_ascent_sprint_extra_m";
}
Settings parseProfileObject(JsonObject const& obj,bool kiln,bool strict){
 Settings cfg=defaultsFor(kiln);size_t recognized=0,expected=0;
#define FIELD(id,key,alias,initial,low,high) if(std::string_view(key)!="active"&&std::string_view(key)!="hide_head"){ \
  const bool canonical=obj.HasKey(winrt::to_hstring(key)); \
  if(strict&&!canonical&&!optionalAscentProfileField(key))throw std::runtime_error("missing preset field"); \
  if(canonical||!optionalAscentProfileField(key))++expected; \
  if(canonical||(*alias&&obj.HasKey(winrt::to_hstring(alias))))++recognized; \
  field(obj,cfg.id,key,alias,low,high);}
#include "fields.inc"
#undef FIELD
 // These are profile values, never a request to change UI preferences.
 // The canonical internal menu key only serves the ordinary Settings validator.
 if(keyCode(cfg.key)==VK_F8)cfg.menuKey="F7";
 if(!recognized||(strict&&obj.Size()!=expected))throw std::runtime_error("preset fields");
 Settings norm;std::string error;
 if(!profileSettings(cfg,norm,error))throw std::runtime_error("invalid preset values");
 return norm;
}
JsonFields profileFields(const Settings& cfg){
 JsonFields fields;
#define FIELD(id,key,alias,initial,low,high) if(std::string_view(key)!="active"&&std::string_view(key)!="hide_head")fields.emplace_back(key,jsonValue(cfg.id));
#include "fields.inc"
#undef FIELD
 return fields;
}
void addUnique(std::vector<NamedProfile>& rows,std::string_view name,Settings values,bool strictName){
 auto normalized=normalizedName(name);
 if(normalized.empty()||(strictName&&normalized!=name)||rows.size()>=maxProfiles||
    std::any_of(rows.begin(),rows.end(),[&](const NamedProfile& p){return p.name==normalized;}))throw std::runtime_error("preset name");
 rows.push_back({std::move(normalized),std::move(values)});
}
std::vector<NamedProfile> parseNativeProfiles(std::string_view data,bool kiln){
 if(data.size()>profileMaxBytes)throw std::runtime_error("preset size");
 JsonObject root=JsonObject::Parse(winrt::to_hstring(withoutBom(data)));
 JsonRanges(data).root();
 if(root.Size()!=2||root.GetNamedNumber(L"format")!=1)throw std::runtime_error("preset format");
 auto array=root.GetNamedArray(L"profiles");if(array.Size()>maxProfiles)throw std::runtime_error("preset count");
 std::vector<NamedProfile> rows;rows.reserve(array.Size());
 for(auto value:array){auto item=value.GetObject();if(item.Size()!=2)throw std::runtime_error("preset entry");
  addUnique(rows,winrt::to_string(item.GetNamedString(L"name")),parseProfileObject(item.GetNamedObject(L"settings"),kiln,true),true);
 }
 return rows;
}
std::vector<NamedProfile> parseImport(std::string_view data,bool kiln,std::string_view singleName){
 if(data.size()>profileMaxBytes)throw std::runtime_error("preset size");
 auto value=JsonValue::Parse(winrt::to_hstring(withoutBom(data)));JsonRanges(data).root(false);
 std::vector<NamedProfile> rows;
 if(value.ValueType()==JsonValueType::Array){
  auto arr=value.GetArray();if(!arr.Size()||arr.Size()>maxProfiles)throw std::runtime_error("legacy preset count");
  for(auto entry:arr){auto pair=entry.GetArray();if(pair.Size()!=2)throw std::runtime_error("legacy preset pair");
   addUnique(rows,winrt::to_string(pair.GetStringAt(0)),parseProfileObject(pair.GetObjectAt(1),kiln,false),false);
  }
 }else if(value.ValueType()==JsonValueType::Object){
  auto root=value.GetObject();
  if(root.HasKey(L"format"))return parseNativeProfiles(data,kiln);
  if(root.GetNamedNumber(L"schema")!=2)throw std::runtime_error("legacy preset schema");
  addUnique(rows,singleName,parseProfileObject(root.GetNamedObject(L"settings"),kiln,false),false);
 }else throw std::runtime_error("legacy preset type");
 return rows;
}
std::string renderProfiles(const std::vector<NamedProfile>& rows){
 std::string out="{\n  \"format\": 1,\n  \"profiles\": [";
 bool first=true;
 for(const auto& row:rows){if(!first)out+=",";first=false;
  out+="\n    "+createObject({{"name",jsonString(row.name)},{"settings",createObject(profileFields(row.values))}});
 }
 out+="\n  ]\n}\n";return out;
}
bool sameProfiles(const std::vector<NamedProfile>& a,const std::vector<NamedProfile>& b){
 if(a.size()!=b.size())return false;
 for(size_t i=0;i<a.size();++i)if(a[i].name!=b[i].name||!settingsEqual(a[i].values,b[i].values))return false;
 return true;
}
bool validProfileDocument(const ProfilesDocument& doc) noexcept{return doc.loaded&&doc.configFile.is_absolute()&&doc.configFile.has_filename();}
bool profileSnapshot(const std::filesystem::path& path,Snapshot& s){
 return snapshot(path,s)&&(!s.exists||(s.info.nNumberOfLinks==1&&s.bytes.size()<=profileMaxBytes));
}
bool persistProfiles(ProfilesDocument& doc,std::vector<NamedProfile> rows,std::string& error){
 if(!validProfileDocument(doc)){error="load_failed";return false;}
 if(rows.size()>maxProfiles){error="profile_limit";return false;}
 const auto path=profilePath(doc.configFile);Snapshot before;
 if(!profileSnapshot(path,before)){error="write_failed";return false;}
 if(before.exists!=doc.exists||before.bytes!=doc.source){error="config_changed";return false;}
 Apartment apartment;
 auto updated=renderProfiles(rows);
 if(updated.size()>profileMaxBytes||!sameProfiles(rows,parseNativeProfiles(updated,doc.kiln))){error="profile_invalid";return false;}
 if(!(before.exists&&updated==before.bytes)&&!commitSnapshot(path,before,updated,error))return false;
 doc.entries=std::move(rows);doc.source=std::move(updated);doc.exists=true;error.clear();return true;
}
}
bool loadProfiles(const std::filesystem::path& activeConfig,bool kiln,ProfilesDocument& document,std::string& error) noexcept {
 try{
  if(!activeConfig.is_absolute()||!activeConfig.has_filename()){error="load_failed";return false;}
  ProfilesDocument next;next.configFile=activeConfig.lexically_normal();next.kiln=kiln;
  Snapshot s;if(!profileSnapshot(profilePath(next.configFile),s)){error="load_failed";return false;}
  next.exists=s.exists;next.source=std::move(s.bytes);
  if(next.exists){Apartment apartment;next.entries=parseNativeProfiles(next.source,kiln);}
  next.loaded=true;document=std::move(next);error.clear();return true;
 }catch(...){errorCode(error,"profile_invalid");return false;}
}
bool saveProfile(ProfilesDocument& doc,std::string_view name,const Settings& draft,bool overwrite,std::string& error) noexcept {
 try{
  if(!validProfileDocument(doc)){error="load_failed";return false;}
  auto normalized=normalizedName(name);if(normalized.empty()){error="profile_name";return false;}
  Settings values;if(!profileSettings(draft,values,error))return false;
  auto rows=doc.entries;auto it=std::find_if(rows.begin(),rows.end(),[&](const NamedProfile& row){return row.name==normalized;});
  if(it!=rows.end()){
   if(!overwrite){error="profile_exists";return false;}
   it->values=std::move(values);
  }else{
   if(rows.size()>=maxProfiles){error="profile_limit";return false;}
   rows.push_back({std::move(normalized),std::move(values)});
  }
  return persistProfiles(doc,std::move(rows),error);
 }catch(...){errorCode(error,"write_failed");return false;}
}
bool applyProfile(const ProfilesDocument& doc,std::string_view name,Settings& draft,std::string& error) noexcept {
 try{
  if(!validProfileDocument(doc)){error="load_failed";return false;}
  auto normalized=normalizedName(name);if(normalized.empty()){error="profile_name";return false;}
  auto it=std::find_if(doc.entries.begin(),doc.entries.end(),[&](const NamedProfile& row){return row.name==normalized;});
  if(it==doc.entries.end()){error="profile_missing";return false;}
  auto values=it->values;values.enabled=draft.enabled;values.head=draft.head;values.language=draft.language;
  values.menuKey=draft.menuKey;values.menuVk=draft.menuVk;
  Settings norm;if(!normalizedDraft(values,norm,error))return false;
  draft=std::move(norm);error.clear();return true;
 }catch(...){errorCode(error,"profile_invalid");return false;}
}
bool deleteProfile(ProfilesDocument& doc,std::string_view name,std::string& error) noexcept {
 try{
  if(!validProfileDocument(doc)){error="load_failed";return false;}
  auto normalized=normalizedName(name);if(normalized.empty()){error="profile_name";return false;}
  auto rows=doc.entries;auto it=std::find_if(rows.begin(),rows.end(),[&](const NamedProfile& row){return row.name==normalized;});
  if(it==rows.end()){error="profile_missing";return false;}
  rows.erase(it);return persistProfiles(doc,std::move(rows),error);
 }catch(...){errorCode(error,"write_failed");return false;}
}
bool importProfiles(ProfilesDocument& doc,const std::filesystem::path& input,std::string_view singleName,bool overwrite,std::string& error) noexcept {
 try{
  if(!validProfileDocument(doc)||!input.is_absolute()){error="load_failed";return false;}
  Snapshot source;if(!snapshot(input,source)||!source.exists||source.bytes.size()>profileMaxBytes){error="profile_invalid";return false;}
  Apartment apartment;auto imports=parseImport(source.bytes,doc.kiln,singleName);source.handle.close();
  auto rows=doc.entries;
  for(auto& row:imports){auto it=std::find_if(rows.begin(),rows.end(),[&](const NamedProfile& existing){return existing.name==row.name;});
   if(it!=rows.end()){
    if(!overwrite){error="profile_exists";return false;}it->values=std::move(row.values);
   }else{
    if(rows.size()>=maxProfiles){error="profile_limit";return false;}rows.push_back(std::move(row));
   }
  }
  if(imports.empty()){error="profile_invalid";return false;}
  return persistProfiles(doc,std::move(rows),error);
 }catch(...){errorCode(error,"profile_invalid");return false;}
}
