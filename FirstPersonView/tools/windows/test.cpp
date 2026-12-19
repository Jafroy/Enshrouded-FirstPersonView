#include "session.hpp"
#include <iostream>
using namespace config;
int main(){
 winrt::init_apartment();
 try{
  auto base=fs::absolute(L"build/config-win")/(L"test-"+std::to_wstring(GetTickCount64()));
  auto game=base/L"Игра",root=base/L"Kiln",profile=root/L"profiles"/L"test",folder=profile/L"config";
  auto configFile=folder/L"shroudtopia/shroudtopia.json",runtime=game/L"kiln/profile.json";
  auto put=[](path file,const string& data){fs::create_directories(file.parent_path());std::ofstream(file,std::ios::binary)<<data;};
  auto pathText=[](path file){return winrt::to_string(str(file.wstring()).Stringify());};
  const string data=R"({"mods":{"FirstPersonView":{"active":true},"other":123456789012345678901}})";
  const string next=R"({"mods":{"FirstPersonView":{"active":true,"fpv_schema":2},"other":123456789012345678901}})";
  const string details=R"("format":1,"id":"test","name":"Тест","mods":{"shroudtopia":[{"id":"first_person_view","enabled":true,"version":"test"}]})";
  const string ver=R"("pathMode":"native","generation":2,"fingerprint":"x")";
  put(game/L"enshrouded.exe","");put(game/L"shroudtopia.json",data);
  put(profile/L"meta.json","{"+details+"}");put(configFile,data);
  put(runtime,"{"+details+","+ver+",\"configDir\":"+pathText(folder)+"}");
  put(root/L"installs/client.json","{\"install\":{\"id\":\"client\",\"kind\":\"client\",\"exe\":\"enshrouded.exe\",\"path\":"+pathText(game)+"}}");
  put(root/L"installs/client.active.json","{\"gameId\":\"client\",\"profileId\":\"test\",\"profileJson\":"+pathText(runtime)+","+ver+"}");
  Session app(true,root);require(app.target.file==configFile&&app.target.allowed);
  require(Session(false,game).source==data&&Session(true,profile).target.manual);
  app.save(next);require(bytes(configFile)==next&&bytes(game/L"shroudtopia.json")==data);
  int copies=0;for(auto const& f:fs::directory_iterator(configFile.parent_path()))if(f.path().extension()==L".bak"){require(bytes(f.path())==data);copies++;}
  require(copies==1);
  auto rejects=[&](wstring key){try{app.save(data);}catch(const wchar_t* e){return key==e;}return false;};
  put(configFile,data);bool changed=false;try{app.save(next);}catch(const wchar_t* e){changed=wstring(e)==L"changed";}require(changed);
  put(configFile,next);put(runtime,"{"+details+","+ver+",\"configDir\":"+pathText(folder)+"}\n");
  bool switched=false;try{app.save(next);}catch(const wchar_t* e){switched=wstring(e)==L"kSwitch";}require(switched&&bytes(configFile)==next);
  require(rejects(L"format"));
  std::cout<<"OK profile detection, UTF-8, atomic replace, exact backup, classic isolation, profile switch and edit conflicts\n";
 }catch(const wchar_t* e){std::wcerr<<e;return 1;}catch(const winrt::hresult_error& e){std::wcerr<<e.message().c_str();return 2;}catch(const std::exception& e){std::cerr<<e.what();return 3;}
}
