#include "panel_ui.hpp"
#include <fstream>
#include <iostream>
#include <filesystem>
#include <stdexcept>
#include <iterator>
#include <string>
namespace client::panel { int smokePanel(const std::filesystem::path&,bool kiln,const std::filesystem::path& preview); }
namespace {
struct File {
 std::filesystem::path path,folder;
 File(){
  wchar_t dir[MAX_PATH+1]{},name[MAX_PATH+1]{};
  if(!GetTempPathW(MAX_PATH,dir)||!GetTempFileNameW(dir,L"fpu",0,name))throw std::runtime_error("temp");
  if(!DeleteFileW(name)||!CreateDirectoryW(name,nullptr))throw std::runtime_error("test directory");
  folder=name;path=folder/L"shroudtopia.json";
 }
 ~File(){
  // Only the freshly created private test directory, including generated sidecar backups.
  if(folder.empty())return;
  std::error_code ec;
  for(std::filesystem::directory_iterator it(folder,ec),end;!ec&&it!=end;it.increment(ec))
   if(it->is_regular_file(ec)||it->is_symlink(ec))DeleteFileW(it->path().c_str());
  RemoveDirectoryW(folder.c_str());
 }
};
std::string bytes(const std::filesystem::path& p){
 std::ifstream in(p,std::ios::binary);
 if(!in)throw std::runtime_error("read fixture");
 return {std::istreambuf_iterator<char>(in),{}};
}
}
int wmain(int argc,wchar_t** argv){
 try{
  const std::filesystem::path preview=argc==2?std::filesystem::path(argv[1]):std::filesystem::path{};
  if(!preview.empty())std::filesystem::create_directories(preview);
  File file;
  const std::string source=R"({"mods":{"OtherMod":{"example":true},"FirstPersonView":{"active":true,"toggle_key":"INSERT","fpv_schema":2,"hide_head":true,"vertical_target_gap_m":1.75,"camera_eye_height_offset":0.123456789012345,"swim_camera_forward_m":0.85,"backward_walk_forward_m":0.05}}})";
  {std::ofstream f(file.path,std::ios::binary|std::ios::trunc);f.write(source.data(),static_cast<std::streamsize>(source.size()));if(!f)throw std::runtime_error("write fixture");}
  std::atomic<HWND> window{};std::atomic_bool stop{true};client::panel::Request req{};
  client::panel::runPanel(req,window,stop);if(window.load())return 21;
  for(bool kiln:{false,true}){
   int r=client::panel::smokePanel(file.path,kiln,kiln?std::filesystem::path{}:preview);
   if(r){std::cerr<<"UI smoke stage "<<r<<" kiln="<<kiln<<"\n";return r;}
   if(bytes(file.path)!=source)return 22;
  }
  std::cout<<"panel UI smoke: both modes, 50 fields, 6 languages, rapid scroll, 3 sizes, custom slider erase/print pixels, keyboard/mouse/precision, ascent sliders cm endpoints/defaults and named profiles CRUD/confirmation, real Win32 controls, validation/reset, unchanged config; never shown\n";
  return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 23;}
}

