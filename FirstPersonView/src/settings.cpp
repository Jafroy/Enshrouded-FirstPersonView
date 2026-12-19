#include "settings.hpp"
#include <windows.h>
#include <roapi.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <fstream>
#include <cmath>
#include <algorithm>
#include <cctype>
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
Settings readSettings(const std::filesystem::path& file,bool kiln){
 Settings cfg;
 if(kiln){cfg.key="DELETE";cfg.vk=VK_DELETE;}
 if(!std::filesystem::exists(file))return cfg;
 Apartment apartment; try {
 std::ifstream in(file,std::ios::binary);
 if(!in || std::filesystem::file_size(file)>16*1024*1024)throw std::runtime_error("config file");
 std::string text((std::istreambuf_iterator<char>(in)),{});
 if(text.starts_with("\xef\xbb\xbf"))text.erase(0,3);
 JsonObject root{nullptr}; if(!JsonObject::TryParse(winrt::to_hstring(text),root))throw std::runtime_error("invalid JSON");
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
 struct Key {const char* name; int code;};
 static constexpr Key keys[]={
#include "keys.inc"
 };
 std::transform(cfg.key.begin(),cfg.key.end(),cfg.key.begin(),[](unsigned char c){return char(std::toupper(c));});
 auto it=std::find_if(std::begin(keys),std::end(keys),[&](Key k){return k.name==cfg.key;});
 if(it==std::end(keys))throw std::runtime_error("toggle_key");
 cfg.vk=it->code;
 return cfg; }catch(const winrt::hresult_error&){throw std::runtime_error("invalid JSON object");} }

// Only accept the current process's own Kiln map, with no foreign takeover.
bool equipmentChain(const std::filesystem::path& file){
 Apartment apartment;
 try{
  WIN32_FILE_ATTRIBUTE_DATA attr{};
  FILETIME start{},exitTime{},kernel{},user{};
  if(!GetFileAttributesExW(file.c_str(),GetFileExInfoStandard,&attr)||
     !GetProcessTimes(GetCurrentProcess(),&start,&exitTime,&kernel,&user)||
     CompareFileTime(&attr.ftLastWriteTime,&start)<0||std::filesystem::file_size(file)>8*1024*1024)return false;
  std::ifstream in(file,std::ios::binary);
  std::string text((std::istreambuf_iterator<char>(in)),{});
  auto root=JsonObject::Parse(winrt::to_hstring(text));
  if(root.GetNamedNumber(L"format")!=1)return false;
  for(auto item:root.GetNamedArray(L"targets")){
   auto t=item.GetObject();
   if(t.GetNamedString(L"rva")!=L"0x388dc0")continue;
   if(t.GetNamedString(L"gameFunction")!=L"visuals.resolveEquipmentVisuals"||
      t.GetNamedValue(L"foreignBefore").ValueType()!=JsonValueType::Null||
      t.GetNamedValue(L"foreignOver").ValueType()!=JsonValueType::Null)return false;
   for(auto link:t.GetNamedArray(L"links")){
    auto l=link.GetObject();
    if(l.GetNamedString(L"owner")==L"kiln"&&l.GetNamedString(L"kind")==L"typed"&&
       l.GetNamedString(L"label")==L"visuals.resolveEquipmentVisuals")return true;
   }
  }
 }catch(...){}
 return false;
}
