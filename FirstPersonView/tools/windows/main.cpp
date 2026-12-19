#include "session.hpp"
#include <shlwapi.h>
#include <wrl.h>
#include <WebView2.h>
using namespace config;
using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
static constexpr auto home=L"https://fpv.invalid/index.html";
static HWND window;
static ComPtr<ICoreWebView2Controller> controller;
static ComPtr<ICoreWebView2> browserView;
static std::unique_ptr<Session> session;
static bool ready=false,checking=false;
static path lastClassic;
static string resource(int id){
 auto res=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA);
 require(res!=nullptr,L"resource");
 return string(static_cast<const char*>(LockResource(LoadResource(nullptr,res))),SizeofResource(nullptr,res));
}
static void fail(){
 if(!checking)MessageBoxW(window,L"FirstPersonView Config Tool\nMicrosoft Edge WebView2 Runtime is required.",L"FirstPersonView",MB_ICONERROR);
 PostQuitMessage(1);
}
static void resize(){
 RECT r{};if(controller&&GetClientRect(window,&r))controller->put_Bounds(r);
}
static path browse(){
 ComPtr<IFileOpenDialog> picker;
 winrt::check_hresult(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&picker)));
 picker->SetOptions(FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_DONTADDTORECENT);
 HRESULT hr=picker->Show(window);if(hr==HRESULT_FROM_WIN32(ERROR_CANCELLED))return {};
 winrt::check_hresult(hr);ComPtr<IShellItem> item;winrt::check_hresult(picker->GetResult(&item));
 PWSTR name=nullptr;winrt::check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH,&name));path p=name;CoTaskMemFree(name);return p;
}
static Obj request(Obj const& input){
 Obj result;auto op=input.GetNamedString(L"op");
 if(op==L"exit"){DestroyWindow(window);return result;}
 bool kiln=input.GetNamedBoolean(L"kiln");
 if(op==L"open"||op==L"browse"){
  path root=kiln?path{}:lastClassic;
  if(op==L"browse"){
   require(!checking);root=browse();
   if(root.empty()){result.SetNamedValue(L"cancel",flag(true));return result;}
  }
  session.reset();
  auto next=std::make_unique<Session>(kiln,root);
  if(!kiln)lastClassic=next->target.file.parent_path();
  result=next->response();session=std::move(next);
 }else if(op==L"save"){
  require(!checking&&session&&session->kiln==kiln);
  session->save(winrt::to_string(input.GetNamedString(L"text")));
 }else require(false);
 return result;
}
static void configure(ICoreWebView2Environment* env){
 ComPtr<ICoreWebView2Settings> settings;winrt::check_hresult(browserView->get_Settings(&settings));
 settings->put_AreDevToolsEnabled(FALSE);settings->put_AreHostObjectsAllowed(FALSE);
 settings->put_AreDefaultContextMenusEnabled(FALSE);
 EventRegistrationToken token{};
 winrt::check_hresult(browserView->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
 [](ICoreWebView2*,ICoreWebView2NavigationStartingEventArgs* args)->HRESULT{
  PWSTR uri=nullptr;args->get_Uri(&uri);bool allow=uri&&!wcscmp(uri,home);CoTaskMemFree(uri);
  args->put_Cancel(!allow);return S_OK;
 }).Get(),&token));
 browserView->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
 [](ICoreWebView2*,ICoreWebView2NewWindowRequestedEventArgs* args)->HRESULT{args->put_Handled(TRUE);return S_OK;}).Get(),&token);
 ComPtr<ICoreWebView2Environment> environment=env;
 winrt::check_hresult(browserView->AddWebResourceRequestedFilter(L"*",COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL));
 winrt::check_hresult(browserView->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
 [environment](ICoreWebView2*,ICoreWebView2WebResourceRequestedEventArgs* args)->HRESULT{
  try{
   ComPtr<ICoreWebView2WebResourceRequest> req;winrt::check_hresult(args->get_Request(&req));
   PWSTR uri=nullptr;req->get_Uri(&uri);bool allow=uri&&!wcscmp(uri,home);CoTaskMemFree(uri);
   ComPtr<ICoreWebView2WebResourceResponse> res;ComPtr<IStream> stream;
   if(allow){
    auto html=resource(101);
    html.insert(html.find("</head>"),"<script>window.fpvDesktop=true</script>");
    auto licence=resource(102)+"\n"+resource(103);
    string terms="<details style='margin-top:20px'><summary>Microsoft WebView2 · License</summary><pre>";
    for(char c:licence){if(c=='<')terms+="&lt;";else if(c=='&')terms+="&amp;";else terms+=c;}
    html.insert(html.find("</main>"),terms+"</pre></details>");
    stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(html.data()),UINT(html.size())));
   }
   winrt::check_hresult(environment->CreateWebResourceResponse(stream.Get(),allow?200:404,allow?L"OK":L"Not Found",
     L"Content-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nContent-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; base-uri 'none'; form-action 'none'; frame-src 'none'", &res));
   return args->put_Response(res.Get());
  }catch(...){return E_FAIL;}
 }).Get(),&token));
 winrt::check_hresult(browserView->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
 [](ICoreWebView2* sender,ICoreWebView2WebMessageReceivedEventArgs* args)->HRESULT{
  PWSTR origin=nullptr;args->get_Source(&origin);bool ok=origin&&!wcscmp(origin,home);CoTaskMemFree(origin);
  if(!ok)return S_OK;
  PWSTR raw=nullptr;args->get_WebMessageAsJson(&raw);if(!raw)return S_OK;
  Obj reply;
  try{reply=request(Obj::Parse(raw));}
  catch(const wchar_t* key){reply.SetNamedValue(L"error",str(key));}
  catch(...){reply.SetNamedValue(L"error",str(L"kWriteFail"));}
  CoTaskMemFree(raw);
  if(!IsWindow(window))return S_OK;
  sender->PostWebMessageAsJson(reply.Stringify().c_str());ready=true;
  if(checking)SetTimer(window,2,900,nullptr);
  return S_OK;
 }).Get(),&token));
 winrt::check_hresult(browserView->Navigate(home));
}
static LRESULT CALLBACK wnd(HWND w,UINT msg,WPARAM a,LPARAM b){
 if(msg==WM_SIZE){resize();return 0;}
 if(msg==WM_CLOSE&&ready&&browserView){browserView->PostWebMessageAsJson(L"{\"quit\":true}");return 0;}
 if(msg==WM_DESTROY){PostQuitMessage(0);return 0;}
 if(checking&&msg==WM_TIMER){
  if(a==1){PostQuitMessage(2);return 0;}
  KillTimer(w,2);
  browserView->ExecuteScript(L"!!(kilnMode && profile?.id && directory && !binding && !changed && !badNotice && document.querySelectorAll('.row').length && document.querySelector('#path').textContent.includes(profile.path))",
    Callback<ICoreWebView2ExecuteScriptCompletedHandler>([](HRESULT hr,LPCWSTR result)->HRESULT{
     PostQuitMessage(SUCCEEDED(hr)&&result&&!wcscmp(result,L"true")?0:3);return S_OK;
    }).Get());return 0;
 }
 return DefWindowProcW(w,msg,a,b);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR args,int show){
 checking=!wcscmp(args,L"--check-profile");
 try{
  winrt::init_apartment(winrt::apartment_type::single_threaded);
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  WNDCLASSEXW cls{};cls.cbSize=sizeof(cls);cls.hInstance=instance;cls.lpszClassName=L"FirstPersonViewSettings";cls.lpfnWndProc=wnd;
  cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
  auto icon=[&](int size){
   return static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,size,size,LR_SHARED));
  };
  cls.hIcon=icon(GetSystemMetrics(SM_CXICON));
  cls.hIconSm=icon(GetSystemMetrics(SM_CXSMICON));
  if(!cls.hIcon||!cls.hIconSm||!RegisterClassExW(&cls))return 4;
  window=CreateWindowW(cls.lpszClassName,L"FirstPersonView " FPV_VERSION " · Config Tool",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,
    (std::min)(1320,GetSystemMetrics(SM_CXSCREEN)-50),(std::min)(920,GetSystemMetrics(SM_CYSCREEN)-80),nullptr,nullptr,instance,nullptr);
  if(!window)return 1;
  if(!checking)ShowWindow(window,show);else SetTimer(window,1,25000,nullptr);
  auto storage=local()/L"FirstPersonView"/(checking?L"Checks":L"ConfigTool");
  winrt::check_hresult(CreateCoreWebView2EnvironmentWithOptions(nullptr,storage.c_str(),nullptr,
   Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>([](HRESULT hr,ICoreWebView2Environment* env)->HRESULT{
    if(FAILED(hr)||!env){fail();return S_OK;}
    ComPtr<ICoreWebView2Environment> hold=env;
    if(FAILED(env->CreateCoreWebView2Controller(window,Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
     [hold](HRESULT result,ICoreWebView2Controller* c)->HRESULT{
      try{
       winrt::check_hresult(result);controller=c;winrt::check_hresult(c->get_CoreWebView2(&browserView));resize();configure(hold.Get());
      }catch(...){fail();}return S_OK;
     }).Get())))fail();return S_OK;
   }).Get()));
  MSG event{};while(GetMessageW(&event,nullptr,0,0)>0){TranslateMessage(&event);DispatchMessageW(&event);}
  if(controller)controller->Close();
  browserView.Reset();controller.Reset();return int(event.wParam);
 }catch(...){fail();return 1;}
}
