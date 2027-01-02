#include "panel_ui.hpp"
#include "panel_data.hpp"
#include "panel_ui_text.hpp"
#include "profiles.hpp"
#include <commctrl.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cwctype>
#include <memory>
#include <new>
#include <vector>
#include <limits>
#include <string>
#include <system_error>
#include <stdexcept>
#include <fstream>
#include <iostream>
#include <cstdint>

namespace client::panel {
namespace {
constexpr COLORREF Bg=RGB(13,19,24), Surface=RGB(21,30,38), Line=RGB(42,56,65),
 Ink=RGB(238,244,247), Muted=RGB(163,182,193), Mint=RGB(112,225,196),
 Selected=RGB(23,51,49), Control=RGB(26,39,48), Danger=RGB(255,169,150),
 WarningBg=RGB(66,47,19), WarningInk=RGB(255,209,120);
constexpr wchar_t MainClass[]=L"FPV.Panel.Main.r28", ScrollClass[]=L"FPV.Panel.Scroll.r28", SliderClass[]=L"FPV.Panel.Slider.r28";
enum : int { GeneralId=100,CameraId,PositionId,AltitudeId,CrouchingId,MotionId,WaterId,
 DiagnosticsId,AboutId,LanguageId=120,SaveId,ResetId,ReloadId,CloseId,ResetPageId,ProfileComboId=130,ProfileSaveId,ProfileLoadId,ProfileDeleteId,FirstRowId=200 };
enum class Pending{None,Refresh,ProfileSave,ProfileLoad,ProfileDelete};
// Own the slider HWND and every paint path. The native trackbar does a separate
// themed WM_ERASEBKGND (#F0F0F0) before NM_CUSTOMDRAW, which caused white flashes
// on fast scroll even though its final custom-drawn pixels were dark.
struct SliderState {
 int minimum=0,maximum=100,position=0,line=1,page=10,dragStartX=0,dragStartPos=0,lastMouseX=0;
 UINT dpi=96;bool dragging=false;
 int px(int v)const{return std::max(1,MulDiv(v,static_cast<int>(dpi),96));}
};
struct SliderGeometry{RECT client{},channel{},thumb{};int left{},right{};};
SliderGeometry sliderGeometry(HWND h,const SliderState& s){
 SliderGeometry g{};GetClientRect(h,&g.client);
 const int w=std::max(0,static_cast<int>(g.client.right)),height=std::max(0,static_cast<int>(g.client.bottom));
 const int tw=std::min(w,s.px(11)),th=std::min(height,s.px(22)),line=std::min(height,s.px(6));
 g.left=std::min(w/2,std::max(tw/2,s.px(8)));g.right=std::max(g.left,w-g.left-1);
 const int span=g.right-g.left,range=s.maximum-s.minimum;
 const int center=g.left+(range>0?MulDiv(s.position-s.minimum,span,range):0);
 const int tx=std::clamp(center-tw/2,0,std::max(0,w-tw));
 g.channel={g.left,(height-line)/2,g.right+1,(height-line)/2+line};
 g.thumb={tx,(height-th)/2,tx+tw,(height-th)/2+th};
 return g;
}
void sliderFill(HDC dc,const RECT& rc,COLORREF color){
 auto old=SetDCBrushColor(dc,color);FillRect(dc,&rc,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));SetDCBrushColor(dc,old);
}
void drawSlider(HWND h,const SliderState& s,HDC out){
 if(!out)return;
 const auto g=sliderGeometry(h,s);const int w=g.client.right,hgt=g.client.bottom;
 if(w<=0||hgt<=0)return;
 const auto draw=[&](HDC dc){
  sliderFill(dc,g.client,Surface);sliderFill(dc,g.channel,Line);
  sliderFill(dc,g.thumb,IsWindowEnabled(h)?Mint:Muted);
  if(GetFocus()==h&&IsWindowEnabled(h)){
   auto old=SetDCBrushColor(dc,Ink);FrameRect(dc,&g.thumb,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));SetDCBrushColor(dc,old);
  }
 };
 HDC mem=CreateCompatibleDC(out);HBITMAP bitmap=mem?CreateCompatibleBitmap(out,w,hgt):nullptr;
 if(!mem||!bitmap){if(bitmap)DeleteObject(bitmap);if(mem)DeleteDC(mem);draw(out);return;}
 HGDIOBJ old=SelectObject(mem,bitmap);
 if(!old||old==HGDI_ERROR){DeleteObject(bitmap);DeleteDC(mem);draw(out);return;}
 draw(mem);
 // One blit presents the complete dark control, never a separate bright erase.
 if(!BitBlt(out,0,0,w,hgt,mem,0,0,SRCCOPY))draw(out);
 SelectObject(mem,old);DeleteObject(bitmap);DeleteDC(mem);
}
bool sliderOwnsCapture(HWND h){
 if(GetCapture()==h)return true;
#ifdef FPV_PANEL_SMOKE
 // The hidden test sends synthetic input directly, without grabbing global mouse/focus.
 if(!IsWindowVisible(h))return true;
#endif
 return false;
}
void sliderEndDrag(HWND h,SliderState& s){
 s.dragging=false;s.dragStartX=0;s.dragStartPos=s.position;s.lastMouseX=0;if(GetCapture()==h)ReleaseCapture();
}
bool sliderSetPosition(HWND h,SliderState& s,int value,bool redraw,bool user=false,int reason=TB_THUMBTRACK){
 value=std::clamp(value,s.minimum,s.maximum);
 if(value==s.position)return false;
 s.position=value;
 if(redraw)InvalidateRect(h,nullptr,FALSE);
 if(user){
  SendMessageW(GetParent(h),WM_HSCROLL,MAKEWPARAM(reason,static_cast<WORD>(value)),reinterpret_cast<LPARAM>(h));
  if(IsWindow(h)&&IsWindowVisible(h))NotifyWinEvent(EVENT_OBJECT_VALUECHANGE,h,OBJID_CLIENT,0 /* CHILDID_SELF */);
 }
 return true;
}
int sliderAbsolute(HWND h,const SliderState& s,int x){
 const auto g=sliderGeometry(h,s);const int span=g.right-g.left,range=s.maximum-s.minimum;
 if(span<=0||range<=0)return s.position;
 return s.minimum+MulDiv(std::clamp(x,g.left,g.right)-g.left,range,span);
}
void sliderAtMouse(HWND h,SliderState& s,int x){
 const auto g=sliderGeometry(h,s);const int span=g.right-g.left,range=s.maximum-s.minimum;
 if(span<=0||range<=0)return;
 // Relative drag preserves the exact starting tick even if many ticks share
 // one pixel; returning to the mouse-down anchor restores that tick.
 sliderSetPosition(h,s,s.dragStartPos+MulDiv(std::clamp(x-s.dragStartX,-span,span),range,span),true,true);
}
LRESULT CALLBACK sliderProc(HWND h,UINT message,WPARAM w,LPARAM l)noexcept{
 auto* state=reinterpret_cast<SliderState*>(GetWindowLongPtrW(h,GWLP_USERDATA));
 if(message==WM_NCCREATE){
  state=new(std::nothrow) SliderState{};if(!state)return FALSE;
  const auto* cs=reinterpret_cast<const CREATESTRUCTW*>(l);
  if(cs&&cs->lpCreateParams)state->dpi=*static_cast<const UINT*>(cs->lpCreateParams);
  if(!state->dpi)state->dpi=96;
  SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(state));
  // USER32 initializes the control caption/accessibility name in the default NCCREATE handler.
  const LRESULT created=DefWindowProcW(h,message,w,l);
  if(!created){SetWindowLongPtrW(h,GWLP_USERDATA,0);delete state;}
  return created;
 }
 if(!state)return DefWindowProcW(h,message,w,l);
 auto& s=*state;
 switch(message){
 case WM_ERASEBKGND:return TRUE; // no native/themed background erase, ever
 case WM_PAINT:{PAINTSTRUCT ps{};HDC dc=BeginPaint(h,&ps);drawSlider(h,s,dc);EndPaint(h,&ps);return 0;}
 case WM_PRINTCLIENT:drawSlider(h,s,reinterpret_cast<HDC>(w));return 0;
 case WM_PRINT:
  if(l&(PRF_CLIENT|PRF_ERASEBKGND))drawSlider(h,s,reinterpret_cast<HDC>(w));
  return 0;
 case WM_SIZE:case WM_SETFONT:InvalidateRect(h,nullptr,FALSE);return 0;
 case WM_ENABLE:
  if(!w)sliderEndDrag(h,s);
  InvalidateRect(h,nullptr,FALSE);return 0;
 case WM_SETFOCUS:InvalidateRect(h,nullptr,FALSE);return 0;
 case WM_KILLFOCUS:case WM_CANCELMODE:
  sliderEndDrag(h,s);InvalidateRect(h,nullptr,FALSE);return 0;
 case WM_CAPTURECHANGED:s.dragging=false;s.dragStartX=0;s.dragStartPos=s.position;s.lastMouseX=0;return 0;
 case WM_NCDESTROY:
  sliderEndDrag(h,s);SetWindowLongPtrW(h,GWLP_USERDATA,0);delete state;break;
 case WM_GETDLGCODE:{
  // Tab, Escape and the panel hotkey remain handled by the existing dialog loop.
  auto* msg=reinterpret_cast<const MSG*>(l);
  const bool wants=msg&&msg->message==WM_KEYDOWN&&(msg->wParam==VK_HOME||msg->wParam==VK_END||msg->wParam==VK_PRIOR||msg->wParam==VK_NEXT);
  return DLGC_WANTARROWS|(wants?DLGC_WANTMESSAGE:0);
 }
 case WM_KEYDOWN:
  if(!IsWindowEnabled(h))return 0;
  switch(w){
  case VK_LEFT:case VK_DOWN:sliderSetPosition(h,s,s.position-s.line,true,true,TB_LINEUP);return 0;
  case VK_RIGHT:case VK_UP:sliderSetPosition(h,s,s.position+s.line,true,true,TB_LINEDOWN);return 0;
  case VK_PRIOR:sliderSetPosition(h,s,s.position+s.page,true,true,TB_PAGEDOWN);return 0;
  case VK_NEXT:sliderSetPosition(h,s,s.position-s.page,true,true,TB_PAGEUP);return 0;
  case VK_HOME:sliderSetPosition(h,s,s.minimum,true,true,TB_TOP);return 0;
  case VK_END:sliderSetPosition(h,s,s.maximum,true,true,TB_BOTTOM);return 0;
  default:break;
  }
  break;
 case WM_LBUTTONDOWN:case WM_LBUTTONDBLCLK:{
  if(!IsWindowEnabled(h))return 0;
  if(IsWindowVisible(h)){SetFocus(h);SetCapture(h);}
  if(!sliderOwnsCapture(h))return 0;
  const auto g=sliderGeometry(h,s);
  POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};
  s.dragging=true;s.lastMouseX=p.x;s.dragStartX=p.x;
  const bool onThumb=PtInRect(&g.thumb,p)!=FALSE;
  s.dragStartPos=onThumb?s.position:sliderAbsolute(h,s,p.x);
  // Clicking an already-positioned thumb without moving must not round a
  // high-precision config value to a display tick or pixel.
  if(!onThumb)sliderSetPosition(h,s,s.dragStartPos,true,true);return 0;
 }
 case WM_MOUSEWHEEL:return SendMessageW(GetParent(h),WM_MOUSEWHEEL,w,l);
 case WM_MOUSEMOVE:
  if(s.dragging){
   if(!sliderOwnsCapture(h)||!(w&MK_LBUTTON))sliderEndDrag(h,s);
   else if(int x=GET_X_LPARAM(l);x!=s.lastMouseX){s.lastMouseX=x;sliderAtMouse(h,s,x);}
  }
  return 0;
 case WM_LBUTTONUP:
  if(s.dragging&&sliderOwnsCapture(h)&&GET_X_LPARAM(l)!=s.lastMouseX)sliderAtMouse(h,s,GET_X_LPARAM(l));
  if(IsWindow(h)&&GetWindowLongPtrW(h,GWLP_USERDATA)==reinterpret_cast<LONG_PTR>(state))sliderEndDrag(h,s);return 0;
 // Implement the trackbar subset used by the existing panel. Programmatic
 // updates, layout and paint never send WM_HSCROLL or change the draft.
 case TBM_GETPOS:return s.position;
 case TBM_GETRANGEMIN:return s.minimum;
 case TBM_GETRANGEMAX:return s.maximum;
 case TBM_GETLINESIZE:return s.line;
 case TBM_GETPAGESIZE:return s.page;
 case TBM_SETLINESIZE:{int old=s.line;s.line=static_cast<int>(std::clamp<LPARAM>(l,1,1000000));return old;}
 case TBM_SETPAGESIZE:{int old=s.page;s.page=static_cast<int>(std::clamp<LPARAM>(l,1,1000000));return old;}
 case TBM_SETPOS:sliderSetPosition(h,s,static_cast<int>(std::clamp<LPARAM>(l,s.minimum,s.maximum)),w!=0);return 0;
 case TBM_SETRANGEMIN:
  s.minimum=static_cast<int>(std::clamp<LPARAM>(l,-1000000,1000000));s.maximum=std::max(s.minimum,s.maximum);
  s.position=std::clamp(s.position,s.minimum,s.maximum);if(w)InvalidateRect(h,nullptr,FALSE);return 0;
 case TBM_SETRANGEMAX:
  s.maximum=static_cast<int>(std::clamp<LPARAM>(l,-1000000,1000000));s.minimum=std::min(s.minimum,s.maximum);
  s.position=std::clamp(s.position,s.minimum,s.maximum);if(w)InvalidateRect(h,nullptr,FALSE);return 0;
 #ifdef FPV_PANEL_SMOKE
 // Pointer-writing diagnostics are test-only; the live custom HWND never
 // accepts pointer payloads from externally posted WM_USER messages.
 case TBM_GETCHANNELRECT:if(l)*reinterpret_cast<RECT*>(l)=sliderGeometry(h,s).channel;return 0;
 case TBM_GETTHUMBRECT:if(l)*reinterpret_cast<RECT*>(l)=sliderGeometry(h,s).thumb;return 0;
#endif
 }
 return DefWindowProcW(h,message,w,l);
}
struct KeyEntry{const char* name; int code;};
constexpr KeyEntry keys[]={
#include "keys.inc"
};
std::wstring wide(std::string_view s){
 if(s.empty())return {};
 if(s.size()>static_cast<size_t>(std::numeric_limits<int>::max()))return L"";
 int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);
 if(!n)return L"";
 std::wstring out(static_cast<size_t>(n),L'\0');
 MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),out.data(),n);
 return out;
}
std::string utf8(std::wstring_view v){
 if(v.empty()||v.size()>32767)return {};
 int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,v.data(),static_cast<int>(v.size()),nullptr,0,nullptr,nullptr);
 if(n<=0)return {};
 std::string out(static_cast<size_t>(n),'\0');
 WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,v.data(),static_cast<int>(v.size()),out.data(),n,nullptr,nullptr);
 return out;
}
// Suppress visible intermediate child redraws during layout/rebuild, then repaint once.
// Never toggle WM_SETREDRAW for a hidden window: TRUE may make it visible.
struct PaintBatch{
 HWND h{};bool active=false;
 explicit PaintBatch(HWND x):h(x),active(x&&IsWindowVisible(x)){if(active)SendMessageW(h,WM_SETREDRAW,FALSE,0);}
 ~PaintBatch(){if(active&&IsWindow(h)){SendMessageW(h,WM_SETREDRAW,TRUE,0);RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);}}
};
std::wstring number(double v){
 char buf[64];auto result=std::to_chars(std::begin(buf),std::end(buf),v,std::chars_format::general,12);
 if(result.ec!=std::errc{})return L"0";
 return wide(std::string_view(buf,static_cast<size_t>(result.ptr-buf)));
}
std::wstring windowText(HWND h){
 int n=GetWindowTextLengthW(h); if(n<=0)return {};
 std::wstring s(static_cast<size_t>(n)+1,L'\0');
 int read=GetWindowTextW(h,s.data(),n+1);s.resize(static_cast<size_t>(std::max(0,read)));return s;
}
bool parseNumber(HWND h,double& out){
 auto s=windowText(h); auto first=s.find_first_not_of(L" \t\r\n"),last=s.find_last_not_of(L" \t\r\n");
 if(first==std::wstring::npos)return false;
 std::string value;value.reserve(last-first+1);
 for(size_t i=first;i<=last;++i){wchar_t c=s[i]; if(c==L',')c=L'.'; if(c>127)return false; value.push_back(static_cast<char>(c));}
 if(!value.empty()&&value[0]=='+')value.erase(0,1);
 double result{};auto p=std::from_chars(value.data(),value.data()+value.size(),result,std::chars_format::general);
 if(p.ec!=std::errc{}||p.ptr!=value.data()+value.size()||!std::isfinite(result))return false;
 out=result;return true;
}
double displayScale(const FieldDef& f){return f.page==Page::Water||std::wstring_view(f.id)==L"backWalk"||std::wstring_view(f.id)==L"backRun"||std::wstring_view(f.id)==L"backDrop"||std::wstring_view(f.id)==L"stairHeight"||std::wstring_view(f.id)==L"stairSprint"?100.0:1.0;}
bool cameraPage(Page p){return p==Page::Position||p==Page::Altitude||p==Page::Crouching||p==Page::Motion||p==Page::Water;}
const Words& pageName(Page p){
 switch(p){
 case Page::General:return text::general;case Page::Position:return text::position;
 case Page::Altitude:return text::altitude;case Page::Crouching:return text::crouching;
 case Page::Motion:return text::motion;case Page::Water:return text::water;
 case Page::Diagnostics:return text::diagnostics;default:return text::about;
 }
}
struct Row{
 const FieldDef* field{}; HWND title{},description{},range{},input{},slider{},reset{};
 std::vector<std::string> choices;
 int y{}, height{},titleHeight{},descriptionHeight{};
};
struct Ui {
 Request req;std::atomic<HWND>& published;std::atomic_bool& stop;
 HWND hwnd{},scroll{},brand{},sub{},heading{},intro{},language{},languageLabel{},status{},hint{},save{},reset{},reload{},close{},pageReset{};
 HWND nav[9]{};
 HWND profileTitle{},profileCombo{},profileSave{},profileLoad{},profileDelete{};
 ProfilesDocument profiles{};
 bool profilesLoaded=false;
#ifdef FPV_PANEL_SMOKE
 unsigned sliderNotifications=0;
#endif
 Pending pending=Pending::None;
 std::string pendingName;
 std::vector<HWND> children;
 std::vector<Row> rows;
 std::vector<HWND> info;
 std::vector<int> infoHeight,infoMeasured;
 PanelDocument doc{};
 Settings draft{};
 Page page=Page::General;
 bool loaded=false,dirty=false,updating=false,armed=false,closing=false;
 const Words* stateText=&text::clean;
 std::wstring detail;
 unsigned lang=1;
 UINT dpi=96;
 int offset=0,extent=0,viewH=0,viewW=0;
 HBRUSH bg{},surface{},control{},warningBrush{};
 HFONT normal{},smallFont{},strong{},large{},titleFont{};
 Ui(const Request& r,std::atomic<HWND>& p,std::atomic_bool& s):req(r),published(p),stop(s){}
 ~Ui(){
  if(hwnd&&IsWindow(hwnd))DestroyWindow(hwnd);
  for(auto f:{normal,smallFont,strong,large,titleFont})if(f)DeleteObject(f);
  for(auto b:{bg,surface,control,warningBrush})if(b)DeleteObject(b);
 }
 int px(int logical)const{return MulDiv(logical,static_cast<int>(dpi),96);}
 const wchar_t* t(const Words& w)const{return w[lang];}
 static LRESULT CALLBACK windowProc(HWND h,UINT m,WPARAM w,LPARAM l)noexcept;
 static LRESULT CALLBACK scrollProc(HWND h,UINT m,WPARAM w,LPARAM l)noexcept;
 void chooseLanguage(){
  auto i=std::find(languages.begin(),languages.end(),draft.language);
  lang=i==languages.end()?1u:static_cast<unsigned>(i-languages.begin());
 }
 HFONT font(int size,int weight){
  return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
    CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");
 }
 void makeFonts(){
  normal=font(15,FW_NORMAL);smallFont=font(13,FW_NORMAL);strong=font(15,FW_SEMIBOLD);
  large=font(23,FW_SEMIBOLD);titleFont=font(23,FW_SEMIBOLD);
 }
 HWND controlWindow(HWND parent,const wchar_t* cls,const wchar_t* caption,DWORD style,int id=0,DWORD ex=0,HFONT f=nullptr,void* param=nullptr){
  HWND c=CreateWindowExW(ex,cls,caption,WS_CHILD|WS_VISIBLE|style,0,0,0,0,parent,
   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),req.module,param);
  if(!c){
#ifdef FPV_PANEL_SMOKE
   std::cerr<<"control creation failed id="<<id<<" winerr="<<GetLastError()<<"\n";
#endif
   throw std::runtime_error("panel child");
  }
  SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(f?f:normal),TRUE);
  return c;
 }
 HWND label(HWND parent,const wchar_t* caption,HFONT f=nullptr){
  return controlWindow(parent,L"STATIC",caption,SS_LEFT|SS_NOPREFIX,0,0,f);
 }
 HWND button(HWND parent,const wchar_t* caption,int id){
  return controlWindow(parent,L"BUTTON",caption,BS_OWNERDRAW|WS_TABSTOP,id,0,strong);
 }
 void move(HWND h,int x,int y,int w,int he){if(h)MoveWindow(h,x,y,std::max(1,w),std::max(1,he),FALSE);}
 void setStatus(const Words& s,std::wstring d={}){
  stateText=&s; detail=std::move(d);
  if(status){std::wstring message=t(s);if(!detail.empty()){message+=L": ";message+=detail;}SetWindowTextW(status,message.c_str());}
 }
 void setError(const std::string& err){
  if(err=="invalid_key")setStatus(text::invalid_key);
  else if(err=="key_conflict")setStatus(text::key_conflict);
  else if(err=="invalid_language")setStatus(text::invalid_language);
  else if(err=="invalid_settings"||err=="speed_thresholds")setStatus(text::invalid_settings);
  else if(err=="load_failed")setStatus(text::load_failed);
  else if(err=="config_missing")setStatus(text::config_missing);
  else if(err=="config_changed")setStatus(text::config_changed);
  else if(err=="write_failed")setStatus(text::write_failed);
  else if(err=="verify_failed")setStatus(text::verify_failed);
  else if(err=="active_read_only")setStatus(text::active_read_only);
  else if(err=="profile_name")setStatus(text::profile_name);
  else if(err=="profile_missing")setStatus(text::profile_missing);
  else if(err=="profile_exists")setStatus(text::profile_overwrite_confirm);
  else if(err=="profile_limit")setStatus(text::profile_limit);
  else if(err=="profile_invalid")setStatus(text::profile_invalid);
  else setStatus(text::invalid_settings,wide(err));
 }
 std::string getProfileName(){
  auto name=windowText(profileCombo);
  // Match the backend's legacy JS whitespace normalization exactly, including NBSP.
  const auto space=[](wchar_t c){return (c>=9&&c<=13)||c==32||c==0xA0||c==0x1680||(c>=0x2000&&c<=0x200A)||
   c==0x2028||c==0x2029||c==0x202F||c==0x205F||c==0x3000||c==0xFEFF;};
  size_t first=0,last=name.size();while(first<last&&space(name[first]))++first;while(last>first&&space(name[last-1]))--last;
  return utf8(std::wstring_view(name).substr(first,last-first));
 }
 void refreshProfileList(std::string selection={}){
  if(!profileCombo)return;
  bool prev=updating;updating=true;
  SendMessageW(profileCombo,CB_RESETCONTENT,0,0);
  for(auto& profile:profiles.entries){
   auto w=wide(profile.name);
   SendMessageW(profileCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(w.c_str()));
  }
  SetWindowTextW(profileCombo,wide(selection).c_str());
  updating=prev;
 }
 void readProfileStore(){
  std::string error;profilesLoaded=loadProfiles(req.configFile,req.kiln,profiles,error);
  if(!profilesLoaded&&loaded)setStatus(text::profile_storage_error);
  refreshProfileList();
 }
 void resetConfirmLabels(){
  if(!reload)return;
  SetWindowTextW(reload,t(pending==Pending::Refresh?text::confirm:text::reload));
  SetWindowTextW(profileSave,t(pending==Pending::ProfileSave?text::confirm:text::profileSave));
  SetWindowTextW(profileLoad,t(pending==Pending::ProfileLoad?text::confirm:text::profileLoad));
  SetWindowTextW(profileDelete,t(pending==Pending::ProfileDelete?text::confirm:text::profileDelete));
  for(HWND h:{reload,profileSave,profileLoad,profileDelete})if(h)InvalidateRect(h,nullptr,TRUE);
 }
 void cancelConfirm(bool restoreStatus=true){
  if(pending==Pending::None)return;
  pending=Pending::None;pendingName.clear();resetConfirmLabels();
  if(restoreStatus)setStatus(dirty?text::dirty:text::clean);
 }
 bool confirmAction(Pending action,const Words& notice,std::string name={}){
  if(pending==action&&pendingName==name){cancelConfirm(false);return true;}
  cancelConfirm(false);pending=action;pendingName=std::move(name);resetConfirmLabels();setStatus(notice);return false;
 }
 void read(){
  std::string error;loaded=loadPanelSettings(req.configFile,req.kiln,doc,error);
  if(loaded){draft=doc.values;chooseLanguage();dirty=false;setStatus(text::clean);}
  else {
#ifdef FPV_PANEL_SMOKE
   std::cerr<<"load error "<<error<<"\n";
#endif
   draft=Settings{};if(req.kiln){draft.key="DELETE";draft.vk=VK_DELETE;}chooseLanguage();setError(error);}
 }
 void init(){
  brand=label(hwnd,L"FirstPersonView",titleFont);sub=label(hwnd,t(text::subtitle),smallFont);
  heading=label(hwnd,t(pageName(page)),large);intro=label(hwnd,t(text::helpGeneral),smallFont);
  profileTitle=label(hwnd,t(text::profileTitle),smallFont);
  profileCombo=controlWindow(hwnd,L"COMBOBOX",L"",CBS_DROPDOWN|WS_TABSTOP|WS_VSCROLL,ProfileComboId);
  SendMessageW(profileCombo,CB_LIMITTEXT,64,0);
  profileSave=button(hwnd,t(text::profileSave),ProfileSaveId);
  profileLoad=button(hwnd,t(text::profileLoad),ProfileLoadId);
  profileDelete=button(hwnd,t(text::profileDelete),ProfileDeleteId);
  languageLabel=label(hwnd,t(text::language),smallFont);
  language=controlWindow(hwnd,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,LanguageId);
  for(auto s:languageNames)SendMessageW(language,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s));
  const int navIds[]={GeneralId,CameraId,PositionId,AltitudeId,CrouchingId,MotionId,WaterId,DiagnosticsId,AboutId};
  const Words* navText[]={&text::general,&text::camera,&text::navPosition,&text::navAltitude,&text::crouching,&text::motion,&text::water,&text::diagnostics,&text::about};
  for(size_t i=0;i<9;++i)nav[i]=button(hwnd,t(*navText[i]),navIds[i]);
  scroll=CreateWindowExW(WS_EX_CONTROLPARENT,ScrollClass,L"",WS_CHILD|WS_VISIBLE|WS_VSCROLL|WS_CLIPCHILDREN,
                       0,0,1,1,hwnd,nullptr,req.module,this);
  if(!scroll)throw std::runtime_error("panel scroll");
  status=label(hwnd,t(*stateText),normal);hint=label(hwnd,t(text::restart),strong);
  save=button(hwnd,t(text::save),SaveId);reset=button(hwnd,t(text::reset),ResetId);
  reload=button(hwnd,t(text::reload),ReloadId);close=button(hwnd,t(text::close),CloseId);pageReset=button(hwnd,t(text::resetPage),ResetPageId);
  readProfileStore();
  refreshText();
  buildRows();
  SetTimer(hwnd,1,50,nullptr);
 }
 void refreshText(){
  if(!brand)return;
  updating=true;
  SetWindowTextW(sub,t(text::subtitle));SetWindowTextW(languageLabel,t(text::language));
  SetWindowTextW(heading,t(pageName(page)));
  SetWindowTextW(intro,t(page==Page::General?text::helpGeneral:page==Page::Diagnostics?text::helpDiag:
    page==Page::About?text::aboutDetail:text::helpCamera));
  const Words* ts[]={&text::general,&text::camera,&text::navPosition,&text::navAltitude,&text::crouching,&text::motion,&text::water,&text::diagnostics,&text::about};
  for(size_t i=0;i<9;++i)if(nav[i])SetWindowTextW(nav[i],t(*ts[i]));
  SendMessageW(language,CB_SETCURSEL,lang,0);
  SetWindowTextW(save,t(text::save));SetWindowTextW(reset,t(text::reset));SetWindowTextW(close,t(text::close));SetWindowTextW(pageReset,t(text::resetPage));
  SetWindowTextW(profileTitle,t(text::profileTitle));resetConfirmLabels();
  for(HWND ph:{profileCombo,profileSave,profileLoad,profileDelete})EnableWindow(ph,loaded&&profilesLoaded);
  SetWindowTextW(hint,t(text::restart));setStatus(*stateText,detail);
  EnableWindow(save,loaded);EnableWindow(reset,loaded);EnableWindow(pageReset,loaded&&(page==Page::General||cameraPage(page)));updating=false;
 }
 void changed(){
  if(!loaded)return;
  cancelConfirm(false);dirty=true;setStatus(text::dirty);
 }
 void clearRows(){
  for(auto child:children)if(IsWindow(child))DestroyWindow(child);
  children.clear();rows.clear();info.clear();infoHeight.clear();infoMeasured.clear();extent=offset=0;
 }
 HWND childLabel(const wchar_t* caption,HFONT f=nullptr){auto h=label(scroll,caption,f);children.push_back(h);return h;}
 void addInfo(std::wstring text,int height,HFONT f=nullptr){
  info.push_back(childLabel(text.c_str(),f));infoHeight.push_back(height);
 }
 int sliderPos(const FieldDef& f,double value)const{
  return static_cast<int>(std::llround((value-f.minimum)/f.step));
 }
 void buildRows(){
  if(!scroll)return;
  PaintBatch redraw(scroll);updating=true;clearRows();
  if(page==Page::Diagnostics){
   addInfo(t(text::mode),28,strong);
   addInfo(req.kiln?L"Kiln":t(text::manual),38);
   addInfo(t(text::configSource),28,strong);
   addInfo(req.configFile.wstring(),84);
   addInfo(t(text::helpDiag),78,smallFont);
   addInfo(loaded?t(text::clean):t(text::load_failed),45,strong);
  }else if(page==Page::About){
   addInfo(t(text::aboutTitle),40,large);addInfo(L"1.10.37",28,strong);addInfo(t(text::aboutDetail),100);
   addInfo(t(text::aboutLicense),85,normal);addInfo(t(text::aboutCredit),165);
  }else{
   for(const auto& f:fields){
    if(f.page!=page)continue;
    Row row;row.field=&f;
    row.title=childLabel(t(f.name),strong);
    row.description=childLabel(t(f.details),smallFont);
    int id=FirstRowId+static_cast<int>(rows.size())*3;
    if(auto p=std::get_if<bool Settings::*>(&f.member)){
     row.input=button(scroll,draft.**p?t(text::on):t(text::off),id);
     children.push_back(row.input);
     EnableWindow(row.input,loaded&&!f.readOnly);
     if(f.readOnly){row.range=childLabel(t(text::locked),smallFont);}
    }else if(auto p=std::get_if<double Settings::*>(&f.member)){
     auto value=draft.**p;
     auto defaultsValue=defaults().**p;
     auto scale=displayScale(f);
     auto limits=std::wstring(t(text::defaultValue))+L" "+number(defaultsValue*scale)+L" · "+t(text::range)+L" "+number(f.minimum*scale)+L" – "+number(f.maximum*scale);
     row.range=childLabel(limits.c_str(),smallFont);
     row.slider=controlWindow(scroll,SliderClass,t(f.name),WS_TABSTOP,id+1,0,normal,&dpi);
     children.push_back(row.slider);
     SendMessageW(row.slider,TBM_SETRANGEMIN,FALSE,0);
     SendMessageW(row.slider,TBM_SETRANGEMAX,TRUE,sliderPos(f,f.maximum));
     SendMessageW(row.slider,TBM_SETPAGESIZE,0,std::max(1,sliderPos(f,f.maximum)/10));
     SendMessageW(row.slider,TBM_SETLINESIZE,0,1);
     SendMessageW(row.slider,TBM_SETPOS,TRUE,sliderPos(f,value));
     row.input=controlWindow(scroll,L"EDIT",number(value*displayScale(f)).c_str(),ES_AUTOHSCROLL|ES_RIGHT|WS_TABSTOP,id,WS_EX_CLIENTEDGE);
     children.push_back(row.input);SendMessageW(row.input,EM_SETLIMITTEXT,24,0);
     EnableWindow(row.input,loaded);EnableWindow(row.slider,loaded);
    }else if(auto p=std::get_if<std::string Settings::*>(&f.member)){
     row.input=controlWindow(scroll,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,id);
     children.push_back(row.input);
     const auto chosen=draft.**p;
     std::vector<int> used;
     for(const auto& key:keys){
      if(std::find(used.begin(),used.end(),key.code)!=used.end()&&chosen!=key.name)continue;
      used.push_back(key.code);row.choices.emplace_back(key.name);
     }
     if(std::find(row.choices.begin(),row.choices.end(),chosen)==row.choices.end())row.choices.push_back(chosen);
     int idx=0;
     for(size_t j=0;j<row.choices.size();++j){auto w=wide(row.choices[j]);SendMessageW(row.input,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(w.c_str()));if(row.choices[j]==chosen)idx=static_cast<int>(j);}
     SendMessageW(row.input,CB_SETCURSEL,idx,0);EnableWindow(row.input,loaded);
    }
    if(!f.readOnly){row.reset=button(scroll,t(text::resetField),id+2);children.push_back(row.reset);EnableWindow(row.reset,loaded);}
    rows.push_back(std::move(row));
   }
  }
  updating=false;layoutContent();InvalidateRect(scroll,nullptr,TRUE);
 }

 int measure(HWND h,int width,int minimum,HFONT fontValue){
  auto content=windowText(h);RECT r{0,0,std::max(px(40),width),0};
  HDC dc=GetDC(h);if(!dc)return px(minimum);
  HGDIOBJ old=SelectObject(dc,fontValue);
  DrawTextW(dc,content.c_str(),-1,&r,DT_WORDBREAK|DT_CALCRECT|DT_NOPREFIX);
  SelectObject(dc,old);ReleaseDC(h,dc);
  return std::max(px(minimum),static_cast<int>(r.bottom-r.top)+px(3));
 }
 // Offset-only scrolling reuses cached text metrics and batches all child HWND
 // moves without immediate erasing or repaint. A single queued invalidation of
 // the viewport coalesces rapid wheel/scroll events and paints newly exposed rows.
 void positionRows(){
  const int margin=px(16), w=std::max(px(150),viewW-margin*2), resetW=px(82), numberW=px(94);
  struct Move{HWND h;int x,y,w,height;};
  std::vector<Move> moves;moves.reserve(rows.size()*6+info.size());
  auto place=[&](HWND h,int x,int y,int width,int height){if(h)moves.push_back({h,x,y,std::max(1,width),std::max(1,height)});};
  for(auto& row:rows){
   // Moving a child while it owns a drag would otherwise reinterpret the old
   // mouse coordinate at its new position. Cancel only our own active slider.
   if(row.slider){auto* ss=reinterpret_cast<SliderState*>(GetWindowLongPtrW(row.slider,GWLP_USERDATA));
    if(ss&&ss->dragging)SendMessageW(row.slider,WM_CANCELMODE,0,0);
   }
   int y=row.y-offset, titleWidth=w;
   if(row.reset)titleWidth-=resetW+px(10);
   int th=row.titleHeight,dh=row.descriptionHeight;
   place(row.title,margin,y,titleWidth,th);
   if(row.reset)place(row.reset,margin+w-resetW,y,resetW,px(25));
   int descY=y+th+px(5);
   place(row.description,margin,descY,w,dh);
   int cy=descY+dh+px(7);
   if(std::holds_alternative<bool Settings::*>(row.field->member)){
    place(row.input,margin,cy,px(112),px(30));
    if(row.range)place(row.range,margin+px(126),cy+px(6),w-px(126),px(23));
   }else if(std::holds_alternative<double Settings::*>(row.field->member)){
    place(row.slider,margin,cy,w-numberW-px(16),px(32));
    place(row.input,margin+w-numberW,cy,numberW,px(30));
    if(row.range)place(row.range,margin,cy+px(34),w,px(21));
   }else {place(row.input,margin,cy,std::min(w,px(340)),px(240));}
  }
  int y=px(12)-offset;
  for(size_t i=0;i<info.size();++i){
   const int h=infoMeasured[i];place(info[i],margin,y,w,h);y+=h+px(9);
  }
  constexpr UINT flags=SWP_NOREDRAW|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS;
  if(!moves.empty()){
   HDWP batch=BeginDeferWindowPos(static_cast<int>(moves.size()));
   if(batch){
    for(const auto& m:moves){batch=DeferWindowPos(batch,m.h,nullptr,m.x,m.y,m.w,m.height,flags);if(!batch)break;}
   }
   if(!batch||!EndDeferWindowPos(batch))
    for(const auto& m:moves)SetWindowPos(m.h,nullptr,m.x,m.y,m.w,m.height,flags);
  }
  RedrawWindow(scroll,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
 }
 void layoutContent(){
  if(!scroll)return;
  RECT r{};GetClientRect(scroll,&r); viewH=r.bottom;viewW=r.right;
  const int w=std::max(px(150),viewW-px(32));
  int y=px(12);
  for(auto& row:rows){
   int tw=w-(row.reset?px(92):0);int th=measure(row.title,tw,23,strong),dh=measure(row.description,w,33,smallFont);
   row.y=y;row.titleHeight=th;row.descriptionHeight=dh;row.height=th+dh+px(std::holds_alternative<double Settings::*>(row.field->member)?79:57);
   y+=row.height;
  }
  infoMeasured.clear();for(size_t i=0;i<info.size();++i){int mh=measure(info[i],w,infoHeight[i],normal);infoMeasured.push_back(mh);y+=mh+px(9);}
  extent=y+px(8);offset=std::clamp(offset,0,std::max(0,extent-viewH));
  SCROLLINFO si{sizeof(si),SIF_RANGE|SIF_PAGE|SIF_POS|SIF_DISABLENOSCROLL,0,std::max(0,extent-1),static_cast<UINT>(std::max(0,viewH)),offset,0};
  SetScrollInfo(scroll,SB_VERT,&si,TRUE);positionRows();
 }
 void scrollTo(int n){
  int value=std::clamp(n,0,std::max(0,extent-viewH));
  if(value==offset)return;
  offset=value;SetScrollPos(scroll,SB_VERT,offset,TRUE);positionRows();
 }
 void wheel(int delta){scrollTo(offset-((delta==0)?0:MulDiv(delta,px(66),WHEEL_DELTA)));}
 void scrollEvent(WPARAM w){
  SCROLLINFO i{sizeof(i),SIF_TRACKPOS};GetScrollInfo(scroll,SB_VERT,&i);
  switch(LOWORD(w)){
  case SB_LINEUP:scrollTo(offset-px(35));break;case SB_LINEDOWN:scrollTo(offset+px(35));break;
  case SB_PAGEUP:scrollTo(offset-viewH);break;case SB_PAGEDOWN:scrollTo(offset+viewH);break;
  case SB_TOP:scrollTo(0);break;case SB_BOTTOM:scrollTo(extent);break;
  case SB_THUMBTRACK:case SB_THUMBPOSITION:scrollTo(i.nTrackPos);break;default:break;
  }
 }
 void ensureFocused(){
  HWND f=GetFocus();if(!f||!scroll||!IsChild(scroll,f))return;
  RECT r{};if(!GetWindowRect(f,&r))return;
  MapWindowPoints(HWND_DESKTOP,scroll,reinterpret_cast<POINT*>(&r),2);
  // A dropped list is not the control's layout height.
  const int h=std::min(px(35),static_cast<int>(r.bottom-r.top));
  if(r.top<px(6))scrollTo(offset+r.top-px(6));
  else if(r.top+h>viewH-px(6))scrollTo(offset+r.top+h-viewH+px(6));
 }
 int footerHeight(int w)const{
  const int sidebar=px(w<px(850)?208:234);
  return px(w-sidebar-px(32)<px(585)?174:137);
 }
 void layout(){
  if(!hwnd||!scroll)return;
  PaintBatch redraw(hwnd);
  RECT r{};GetClientRect(hwnd,&r);int w=r.right,h=r.bottom;
  const int sidebar=px(w<px(850)?208:234),footer=footerHeight(w),top=px(166),gap=px(16),startX=sidebar+gap,right=w-gap;
  move(brand,gap,px(17),sidebar-gap*2,px(33));move(sub,gap,px(51),sidebar-gap*2,px(25));
  int ny=px(93);
  for(int i=0;i<9;++i){
   const bool indent=i>=2&&i<=6;
   int x=gap+(indent?px(17):0);move(nav[i],x,ny,sidebar-gap-x,px(indent?34:39));ny+=px(indent?37:43);
  }
  const int languageY=std::max(ny+px(8),h-px(112));
  move(languageLabel,gap,languageY,sidebar-gap*2,px(22));
  move(language,gap,languageY+px(23),sidebar-gap*2,px(250));
  const int resetWidth=px(146);bool editPage=page==Page::General||cameraPage(page);
  ShowWindow(pageReset,editPage?SW_SHOW:SW_HIDE);
  move(pageReset,right-resetWidth,px(19),resetWidth,px(32));
  move(heading,startX,px(18),right-startX-(editPage?resetWidth+gap:0),px(37));
  move(intro,startX,px(58),right-startX,px(32));
  const int bGap=px(8),contentWidth=right-startX;
  move(profileTitle,startX,px(91),contentWidth,px(25));
  int pw=std::min(px(130),std::max(px(118),(contentWidth-px(142)-3*bGap)/3));
  int combo=contentWidth-3*pw-3*bGap;
  move(profileCombo,startX,px(119),combo,px(220));
  int bx=startX+combo+bGap;
  move(profileSave,bx,px(118),pw,px(33));move(profileLoad,bx+pw+bGap,px(118),pw,px(33));
  move(profileDelete,bx+2*(pw+bGap),px(118),pw,px(33));
  move(scroll,startX,top,contentWidth,h-footer-top);
  const int fy=h-footer;bool compact=contentWidth<px(585);
  move(hint,startX+px(10),fy+px(11),contentWidth-px(20),px(42));
  move(status,startX,fy+px(60),contentWidth,px(38));
  const int bh=px(33);
  if(compact){
   int bw=(contentWidth-bGap)/2;
   move(reload,startX,fy+px(102),bw,bh);move(reset,startX+bw+bGap,fy+px(102),bw,bh);
   move(close,startX,fy+px(139),bw,bh);move(save,startX+bw+bGap,fy+px(139),bw,bh);
  }else{
   const int rw=px(190),dw=px(126),cw=px(104),sw=px(128),left=right-rw-dw-cw-sw-3*bGap;
   move(reload,left,fy+px(100),rw,bh);move(reset,left+rw+bGap,fy+px(100),dw,bh);
   move(close,left+rw+dw+2*bGap,fy+px(100),cw,bh);move(save,right-sw,fy+px(100),sw,bh);
  }
  layoutContent();InvalidateRect(hwnd,nullptr,TRUE);
 }
 bool commitRows(bool focus){
  for(auto& row:rows){
   auto p=std::get_if<double Settings::*>(&row.field->member);if(!p)continue;
   double v{};const auto& f=*row.field;
   // Display precision and centimetre conversion must not rewrite untouched saved values.
   if(windowText(row.input)==number((draft.**p)*displayScale(f)))continue;
   if(!parseNumber(row.input,v)||(v/=displayScale(f),v<f.minimum||v>f.maximum)){
    setStatus(text::value_range,t(f.name));if(focus){SetFocus(row.input);ensureFocused();}
    return false;
   }
   draft.**p=v;
  }
  return true;
 }
 void go(Page newPage){
  cancelConfirm();if(page==newPage||!commitRows(true))return;
  page=newPage;refreshText();buildRows();layout();for(auto n:nav)InvalidateRect(n,nullptr,TRUE);
 }
 Settings defaults()const{
  Settings d{};d.enabled=doc.values.enabled;d.head=true;
  if(req.kiln){d.key="DELETE";d.vk=VK_DELETE;}
  d.menuKey="F8";d.menuVk=VK_F8;d.language=draft.language;
  return d;
 }
 void resetOne(const FieldDef& f){
  if(!loaded||f.readOnly)return;
  cancelConfirm(false);Settings d=defaults();
  // Preserve other controls and not-yet-valid edits until the user fixes them.
  std::visit([&](auto member){draft.*member=d.*member;},f.member);
  for(auto& row:rows)if(row.field==&f){
   updating=true;
   if(auto p=std::get_if<bool Settings::*>(&f.member))SetWindowTextW(row.input,draft.**p?t(text::on):t(text::off));
   else if(auto p=std::get_if<double Settings::*>(&f.member)){
    SetWindowTextW(row.input,number(draft.**p*displayScale(f)).c_str());SendMessageW(row.slider,TBM_SETPOS,TRUE,sliderPos(f,draft.**p));
   }else if(auto p=std::get_if<std::string Settings::*>(&f.member)){
    auto it=std::find(row.choices.begin(),row.choices.end(),draft.**p);
    if(it!=row.choices.end())SendMessageW(row.input,CB_SETCURSEL,it-row.choices.begin(),0);
   }
   updating=false;InvalidateRect(row.input,nullptr,TRUE);break;
  }
  changed();
 }
 void resetAll(bool section){
  if(!loaded)return;
  cancelConfirm(false);
  // Reset acts on the draft only; invalid inputs in the target section are deliberately replaced.
  if(section){Settings d=defaults();for(const auto& f:fields)if(f.page==page&&!f.readOnly)std::visit([&](auto member){draft.*member=d.*member;},f.member);}
  else draft=defaults();
  dirty=true;setStatus(text::reset_done);buildRows();layout();
 }
 void saveNow(){
  cancelConfirm(false);if(!loaded||!commitRows(true))return;
  std::string err;
  if(!validatePanelSettings(draft,req.kiln,err)||!savePanelSettings(req.configFile,req.kiln,doc,draft,err)){
   setError(err);return;
  }
  draft=doc.values;dirty=false;setStatus(text::saved);chooseLanguage();refreshText();buildRows();layout();
 }
 void refreshPage(){
  if(dirty&&!confirmAction(Pending::Refresh,text::reload_confirm))return;
  cancelConfirm(false);read();readProfileStore();refreshText();buildRows();layout();
 }
 void saveNamed(){
  if(!loaded||!profilesLoaded)return;
  const auto name=getProfileName();
  if(name.empty()){cancelConfirm(false);setStatus(text::profile_name);return;}
  bool overwrite=pending==Pending::ProfileSave&&pendingName==name;
  if(overwrite)cancelConfirm(false);else cancelConfirm();
  if(!commitRows(true))return;
  std::string error;
  if(!validatePanelSettings(draft,req.kiln,error)){setError(error);return;}
  if(!saveProfile(profiles,name,draft,overwrite,error)){
   if(error=="profile_exists"&&!overwrite){confirmAction(Pending::ProfileSave,text::profile_overwrite_confirm,name);return;}
   setError(error);return;
  }
  refreshProfileList(name);setStatus(text::profile_saved);
 }
 void loadNamed(){
  if(!loaded||!profilesLoaded)return;
  const auto name=getProfileName();
  if(std::none_of(profiles.entries.begin(),profiles.entries.end(),[&](const NamedProfile& p){return p.name==name;})){
   cancelConfirm(false);setStatus(text::profile_missing);return;
  }
  if(dirty&&!confirmAction(Pending::ProfileLoad,text::profile_load_confirm,name))return;
  cancelConfirm(false);
  Settings next=draft;std::string error;
  if(!applyProfile(profiles,name,next,error)){setError(error);return;}
  draft=std::move(next);dirty=true;chooseLanguage();setStatus(text::profile_loaded);refreshText();buildRows();layout();
 }
 void deleteNamed(){
  if(!loaded||!profilesLoaded)return;
  const auto name=getProfileName();
  if(std::none_of(profiles.entries.begin(),profiles.entries.end(),[&](const NamedProfile& p){return p.name==name;})){
   cancelConfirm(false);setStatus(text::profile_missing);return;
  }
  if(!confirmAction(Pending::ProfileDelete,text::profile_delete_confirm,name))return;
  std::string error;
  if(!deleteProfile(profiles,name,error)){setError(error);return;}
  refreshProfileList();setStatus(text::profile_deleted);
 }
 void command(WPARAM wp,LPARAM lp){
  if(updating)return;
  const int id=LOWORD(wp),code=HIWORD(wp);
  switch(id){
  case GeneralId:go(Page::General);return;case CameraId:case PositionId:go(Page::Position);return;
  case AltitudeId:go(Page::Altitude);return;case CrouchingId:go(Page::Crouching);return;
  case MotionId:go(Page::Motion);return;case WaterId:go(Page::Water);return;case DiagnosticsId:go(Page::Diagnostics);return;case AboutId:go(Page::About);return;
  case SaveId:saveNow();return;case ResetId:resetAll(false);return;case ResetPageId:resetAll(true);return;
  case ReloadId:refreshPage();return;case CloseId:DestroyWindow(hwnd);return;
  case ProfileSaveId:saveNamed();return;case ProfileLoadId:loadNamed();return;case ProfileDeleteId:deleteNamed();return;
  case ProfileComboId:if(code==CBN_EDITCHANGE||code==CBN_SELCHANGE)cancelConfirm();return;
  case LanguageId:
   if(code==CBN_SELCHANGE){
    cancelConfirm();LRESULT n=SendMessageW(language,CB_GETCURSEL,0,0);
    if(n>=0&&n<static_cast<LRESULT>(languages.size())){
     if(!commitRows(true)){SendMessageW(language,CB_SETCURSEL,lang,0);return;}
     lang=static_cast<unsigned>(n);draft.language=std::string(languages[lang]);changed();refreshText();buildRows();layout();
    }
   }return;
  default:break;
  }
  if(id<FirstRowId||!loaded)return;
  auto index=static_cast<size_t>((id-FirstRowId)/3);if(index>=rows.size())return;
  auto& row=rows[index];const auto& field=*row.field;
  if(field.readOnly)return;
  if((id-FirstRowId)%3==2&&code==BN_CLICKED){resetOne(field);return;}
  if(reinterpret_cast<HWND>(lp)!=row.input)return;
  if(auto p=std::get_if<bool Settings::*>(&field.member)){
   if(code!=BN_CLICKED)return;draft.**p=!(draft.**p);
   SetWindowTextW(row.input,draft.**p?t(text::on):t(text::off));InvalidateRect(row.input,nullptr,TRUE);changed();
  }else if(auto p=std::get_if<double Settings::*>(&field.member)){
   if(code!=EN_CHANGE)return;
   double v{};if(parseNumber(row.input,v)&&(v/=displayScale(field),v>=field.minimum&&v<=field.maximum)){
    draft.**p=v;SendMessageW(row.slider,TBM_SETPOS,TRUE,sliderPos(field,v));changed();
   }else {cancelConfirm(false);dirty=true;setStatus(text::value_range,t(field.name));}
  }else if(auto p=std::get_if<std::string Settings::*>(&field.member)){
   if(code!=CBN_SELCHANGE)return;LRESULT i=SendMessageW(row.input,CB_GETCURSEL,0,0);
   if(i>=0&&static_cast<size_t>(i)<row.choices.size()){draft.**p=row.choices[static_cast<size_t>(i)];changed();}
  }
 }
 void horizontal(HWND h){
  if(updating||!loaded)return;
  for(auto& row:rows)if(row.slider&&row.slider==h){
#ifdef FPV_PANEL_SMOKE
   ++sliderNotifications;
#endif
   const auto& f=*row.field;auto p=std::get_if<double Settings::*>(&f.member);
   if(!p)return;
   int pos=static_cast<int>(SendMessageW(h,TBM_GETPOS,0,0));
   auto value=std::clamp(f.minimum+pos*f.step,f.minimum,f.maximum);
   draft.**p=value;updating=true;SetWindowTextW(row.input,number(value*displayScale(f)).c_str());updating=false;changed();return;
  }
 }
 bool selected(int id)const{
  switch(id){
  case GeneralId:return page==Page::General;case CameraId:return cameraPage(page);case PositionId:return page==Page::Position;case AltitudeId:return page==Page::Altitude;
  case CrouchingId:return page==Page::Crouching;case MotionId:return page==Page::Motion;case WaterId:return page==Page::Water;
  case DiagnosticsId:return page==Page::Diagnostics;case AboutId:return page==Page::About;case SaveId:return true;default:break;
  }
  if(id>=FirstRowId&&(id-FirstRowId)%3==0){
   auto index=static_cast<size_t>((id-FirstRowId)/3);
   if(index<rows.size())if(auto b=std::get_if<bool Settings::*>(&rows[index].field->member))return draft.**b;
  }
  return false;
 }

 void buttonDraw(const DRAWITEMSTRUCT& d){
  const int id=static_cast<int>(d.CtlID);
  const bool confirming=(pending==Pending::Refresh&&id==ReloadId)||(pending==Pending::ProfileSave&&id==ProfileSaveId)||(pending==Pending::ProfileLoad&&id==ProfileLoadId)||(pending==Pending::ProfileDelete&&id==ProfileDeleteId);
  const bool active=selected(id),disabled=(d.itemState&ODS_DISABLED)!=0,pressed=(d.itemState&ODS_SELECTED)!=0;
  COLORREF fill=active?Selected:Control;
  if(id==SaveId&&active&&!disabled)fill=Mint;
  if(confirming&&!disabled)fill=WarningBg;
  if(disabled)fill=Surface; else if(pressed)fill=RGB(38,63,66);
  RECT r=d.rcItem;HBRUSH b=CreateSolidBrush(fill);FillRect(d.hDC,&r,b);DeleteObject(b);
  auto border=CreateSolidBrush(confirming&&!disabled?WarningInk:active&&!disabled?Mint:Line);FrameRect(d.hDC,&r,border);DeleteObject(border);
  InflateRect(&r,-px(8),-px(2));
  HGDIOBJ old=SelectObject(d.hDC,strong);
  SetBkMode(d.hDC,TRANSPARENT);
  SetTextColor(d.hDC,disabled?Muted:confirming?WarningInk:id==SaveId&&!pressed?Bg:active?Mint:Ink);
  auto title=windowText(d.hwndItem);
  const bool isNav=id>=GeneralId&&id<=AboutId;
  DrawTextW(d.hDC,title.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS|(isNav?DT_LEFT:DT_CENTER));
  SelectObject(d.hDC,old);
  if(d.itemState&ODS_FOCUS){RECT focus=d.rcItem;InflateRect(&focus,-px(3),-px(3));DrawFocusRect(d.hDC,&focus);}
 }
 LRESULT colors(UINT message,HDC dc,bool inScroll,HWND child){
  if(child==hint){SetTextColor(dc,WarningInk);SetBkMode(dc,OPAQUE);SetBkColor(dc,WarningBg);return reinterpret_cast<LRESULT>(warningBrush);}
  SetTextColor(dc,Ink);SetBkMode(dc,OPAQUE);
  if(message==WM_CTLCOLOREDIT||message==WM_CTLCOLORLISTBOX){SetBkColor(dc,Control);return reinterpret_cast<LRESULT>(control);}
  SetBkColor(dc,inScroll?Surface:Bg);
  return reinterpret_cast<LRESULT>(inScroll?surface:bg);
 }
 void mainPaint(HDC dc){
  RECT r{};GetClientRect(hwnd,&r);FillRect(dc,&r,bg);
  int sidebar=px(r.right<px(850)?208:234);
  auto pen=CreatePen(PS_SOLID,1,Line);
  auto old=SelectObject(dc,pen);
  MoveToEx(dc,sidebar,0,nullptr);LineTo(dc,sidebar,r.bottom);
  const int fy=r.bottom-footerHeight(r.right);
  MoveToEx(dc,sidebar,fy,nullptr);LineTo(dc,r.right,fy);
  RECT warning{sidebar+px(16),fy+px(6),r.right-px(16),fy+px(54)};
  FillRect(dc,&warning,warningBrush);
  SelectObject(dc,old);DeleteObject(pen);
 }
 void scrollPaint(HDC dc){
  RECT r{};GetClientRect(scroll,&r);FillRect(dc,&r,surface);
  auto pen=CreatePen(PS_SOLID,1,Line);auto old=SelectObject(dc,pen);
  for(auto& row:rows){int y=row.y+row.height-offset-px(5);MoveToEx(dc,px(16),y,nullptr);LineTo(dc,r.right-px(16),y);}
  SelectObject(dc,old);DeleteObject(pen);
 }
};
LRESULT CALLBACK Ui::windowProc(HWND h,UINT m,WPARAM w,LPARAM l)noexcept{
 Ui* ui=reinterpret_cast<Ui*>(GetWindowLongPtrW(h,GWLP_USERDATA));
 if(m==WM_NCCREATE){
  ui=static_cast<Ui*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
  if(!ui)return FALSE;
  ui->hwnd=h;SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(ui));
 }
 if(!ui)return DefWindowProcW(h,m,w,l);
 try{
 switch(m){
 case WM_CREATE:ui->init();return 0;
 case WM_SIZE:if(w!=SIZE_MINIMIZED)ui->layout();return 0;
 case WM_GETMINMAXINFO:{
  auto mm=reinterpret_cast<MINMAXINFO*>(l);mm->ptMinTrackSize={ui->px(760),ui->px(585)};return 0;
 }
 case WM_COMMAND:ui->command(w,l);return 0;
 case WM_DRAWITEM:if(l){ui->buttonDraw(*reinterpret_cast<DRAWITEMSTRUCT*>(l));return TRUE;}break;
 case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:
  return ui->colors(m,reinterpret_cast<HDC>(w),false,reinterpret_cast<HWND>(l));
 case WM_PRINTCLIENT:ui->mainPaint(reinterpret_cast<HDC>(w));return 0;
 case WM_ERASEBKGND:return TRUE; // WM_PAINT fills the invalid client region exactly once
 case WM_PAINT:{PAINTSTRUCT ps{};HDC dc=BeginPaint(h,&ps);ui->mainPaint(dc);EndPaint(h,&ps);return 0;}
 case WM_TIMER:
  if(ui->stop.load(std::memory_order_acquire)||!IsWindow(ui->req.owner)||IsIconic(ui->req.owner)){DestroyWindow(h);return 0;}
  {HWND foreground=GetForegroundWindow();if(foreground==h||foreground==ui->req.owner){if(!(GetAsyncKeyState(ui->req.menuVk)&0x8000))ui->armed=true;}else ui->armed=false;}
  return 0;
 case StopMessage:case WM_CLOSE:DestroyWindow(h);return 0;
 case WM_DESTROY:KillTimer(h,1);ui->closing=true;ui->published.store(nullptr,std::memory_order_release);PostQuitMessage(0);return 0;
 case WM_NCDESTROY:ui->hwnd=nullptr;SetWindowLongPtrW(h,GWLP_USERDATA,0);break;
 }
 }catch(...){
  if(m==WM_CREATE){
#ifdef FPV_PANEL_SMOKE
   try{throw;}catch(const std::exception& e){std::cerr<<"WM_CREATE error "<<e.what()<<"\n";}catch(...){std::cerr<<"WM_CREATE unknown error\n";}
#endif
   return -1;
  }
  if(!ui->closing)DestroyWindow(h);
  return 0;
 }
 return DefWindowProcW(h,m,w,l);
}
LRESULT CALLBACK Ui::scrollProc(HWND h,UINT m,WPARAM w,LPARAM l)noexcept{
 Ui* ui=reinterpret_cast<Ui*>(GetWindowLongPtrW(h,GWLP_USERDATA));
 if(m==WM_NCCREATE){
  ui=static_cast<Ui*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
  if(!ui)return FALSE;SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(ui));
 }
 if(!ui)return DefWindowProcW(h,m,w,l);
 try{
 switch(m){
 case WM_COMMAND:ui->command(w,l);return 0;
 case WM_DRAWITEM:if(l){ui->buttonDraw(*reinterpret_cast<DRAWITEMSTRUCT*>(l));return TRUE;}break;
 case WM_NOTIFY:return 0;
 case WM_HSCROLL:ui->horizontal(reinterpret_cast<HWND>(l));return 0;
 case WM_VSCROLL:ui->scrollEvent(w);return 0;
 case WM_MOUSEWHEEL:ui->wheel(GET_WHEEL_DELTA_WPARAM(w));return 0;
 case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:
  return ui->colors(m,reinterpret_cast<HDC>(w),true,reinterpret_cast<HWND>(l));
 case WM_PRINTCLIENT:ui->scrollPaint(reinterpret_cast<HDC>(w));return 0;
 case WM_ERASEBKGND:return TRUE; // no intermediate blank viewport frame
 case WM_PAINT:{PAINTSTRUCT ps{};HDC dc=BeginPaint(h,&ps);ui->scrollPaint(dc);EndPaint(h,&ps);return 0;}
 case WM_NCDESTROY:SetWindowLongPtrW(h,GWLP_USERDATA,0);break;
 }
 }catch(...){if(ui->hwnd&&!ui->closing)DestroyWindow(ui->hwnd);return 0;}
 return DefWindowProcW(h,m,w,l);
}
bool isMenuKey(const MSG& msg,int configured){
 const int vk=static_cast<int>(msg.wParam);if(vk==configured)return true;
 if(vk==VK_SHIFT)return static_cast<int>(MapVirtualKeyW((static_cast<UINT>(msg.lParam)>>16)&0xffu,MAPVK_VSC_TO_VK_EX))==configured;
 const bool extended=(static_cast<ULONG_PTR>(msg.lParam)&(1u<<24))!=0;
 if(vk==VK_CONTROL)return configured==(extended?VK_RCONTROL:VK_LCONTROL);
 if(vk==VK_MENU)return configured==(extended?VK_RMENU:VK_LMENU);
 return false;
}
bool ownerForeground(HWND owner){
 if(!owner||!IsWindow(owner)||GetForegroundWindow()!=owner||IsIconic(owner))return false;
 DWORD pid=0;GetWindowThreadProcessId(owner,&pid);return pid==GetCurrentProcessId();
}
bool registerClasses(HINSTANCE instance){
 // Standard edit/button/combo classes are USER32. No native trackbar classes
 // or themed drawing are involved in the new slider.
 WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.hInstance=instance;
 wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));wc.lpfnWndProc=&Ui::windowProc;wc.lpszClassName=MainClass;
 if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
 wc.lpfnWndProc=&Ui::scrollProc;wc.lpszClassName=ScrollClass;
 if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
 wc.lpfnWndProc=&sliderProc;wc.lpszClassName=SliderClass;
 return RegisterClassExW(&wc)!=0||GetLastError()==ERROR_CLASS_ALREADY_EXISTS;
}
// Keep the panel's own logical layout inside a small/high-DPI work area.
// This does not change the process, monitor or game DPI awareness.
UINT fittingDpi(UINT reported,int width,int height){
 if(!reported)reported=96;
 const int limit=std::min(std::max(1,width)*96/784,std::max(1,height)*96/609);
 return std::min(reported,static_cast<UINT>(std::max(64,limit)));
}
bool makeWindow(Ui& ui,bool test){
 if(!registerClasses(ui.req.module)){
#ifdef FPV_PANEL_SMOKE
 std::cerr<<"registerClasses failed "<<GetLastError()<<"\n";
#endif
 return false;
 }
 HMONITOR mon=MonitorFromWindow(ui.req.owner,MONITOR_DEFAULTTOPRIMARY);
 MONITORINFO mi{sizeof(mi)};if(!GetMonitorInfoW(mon,&mi))mi.rcWork={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
 int maxW=std::max(1,static_cast<int>(mi.rcWork.right-mi.rcWork.left)),maxH=std::max(1,static_cast<int>(mi.rcWork.bottom-mi.rcWork.top));
 ui.dpi=test?96:fittingDpi(ui.req.owner?GetDpiForWindow(ui.req.owner):96,maxW,maxH);
 ui.bg=CreateSolidBrush(Bg);ui.surface=CreateSolidBrush(Surface);ui.control=CreateSolidBrush(Control);ui.warningBrush=CreateSolidBrush(WarningBg);
 ui.makeFonts();
 ui.read();
 int w=test?1040:std::min(ui.px(1060),maxW-ui.px(24)),h=test?680:std::min(ui.px(710),maxH-ui.px(24));
 w=std::max(1,w);h=std::max(1,h);
 int x=mi.rcWork.left+(maxW-w)/2,y=mi.rcWork.top+(maxH-h)/2;
 if(!test){
  RECT owner{};if(GetWindowRect(ui.req.owner,&owner)){x=(owner.left+owner.right-w)/2;y=(owner.top+owner.bottom-h)/2;}
  x=std::clamp(x,static_cast<int>(mi.rcWork.left),static_cast<int>(mi.rcWork.right)-w);y=std::clamp(y,static_cast<int>(mi.rcWork.top),static_cast<int>(mi.rcWork.bottom)-h);
 }
 HWND window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_CONTROLPARENT,MainClass,L"FirstPersonView",
  WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_THICKFRAME|WS_CLIPCHILDREN,x,y,w,h,test?nullptr:ui.req.owner,
  nullptr,ui.req.module,&ui);
 if(!window)return false;
 // Windows versions lacking native dark title support simply retain the system caption.
 BOOL dark=TRUE;DwmSetWindowAttribute(window,20,&dark,sizeof(dark));
 ui.layout();return true;
}
}
void runPanel(const Request& request,std::atomic<HWND>& window,std::atomic_bool& stopRequested) noexcept{
 if(stopRequested.load(std::memory_order_acquire)||!ownerForeground(request.owner)){window.store(nullptr,std::memory_order_release);return;}
 try{
  Ui ui(request,window,stopRequested);
  if(!makeWindow(ui,false)||stopRequested.load(std::memory_order_acquire)||!ownerForeground(request.owner))return;
  HWND h=ui.hwnd;ui.armed=!(GetAsyncKeyState(request.menuVk)&0x8000);
  window.store(h,std::memory_order_release);
  if(stopRequested.load(std::memory_order_acquire)||!ownerForeground(request.owner)){DestroyWindow(h);return;}
  ShowWindow(h,SW_SHOWNOACTIVATE);
  // Finish all child painting synchronously before focusing the finished panel.
  RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_FRAME|RDW_ALLCHILDREN|RDW_UPDATENOW);
  GdiFlush();
  // Only focus the owned window when the original game remains the active application.
  if(GetForegroundWindow()!=h&&!ownerForeground(request.owner)){DestroyWindow(h);return;}
  if(GetForegroundWindow()!=h&&!SetForegroundWindow(h)){DestroyWindow(h);return;}
  if(GetForegroundWindow()!=h){DestroyWindow(h);return;}SetFocus(ui.nav[0]);
  MSG msg{};
  while(GetMessageW(&msg,nullptr,0,0)>0){
   if(stopRequested.load(std::memory_order_acquire)){if(IsWindow(h))DestroyWindow(h);break;}
   if(msg.message==WM_KEYUP||msg.message==WM_SYSKEYUP){if(isMenuKey(msg,request.menuVk))ui.armed=true;}
   if(msg.message==WM_KEYDOWN||msg.message==WM_SYSKEYDOWN){
    auto vk=static_cast<int>(msg.wParam);
    if(vk==VK_ESCAPE||(isMenuKey(msg,request.menuVk)&&ui.armed)){DestroyWindow(h);break;}
   }
   if(msg.message==WM_MOUSEWHEEL&&(msg.hwnd==ui.scroll||IsChild(ui.scroll,msg.hwnd)))ui.wheel(GET_WHEEL_DELTA_WPARAM(msg.wParam));
   else if(!IsDialogMessageW(h,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
   if(ui.closing)break;
   if(msg.message==WM_KEYDOWN&&msg.wParam==VK_TAB)ui.ensureFocused();
  }
 }catch(...){}
 window.store(nullptr,std::memory_order_release);
}
#ifdef FPV_PANEL_SMOKE
// Actual hidden-window capture for the test executable only: no ShowWindow, screen grab or mock.
bool captureHidden(HWND h,const std::filesystem::path& file){
 if(!h||IsWindowVisible(h))return false;
 RECT r{};if(!GetWindowRect(h,&r))return false;
 const int width=r.right-r.left,height=r.bottom-r.top;
 if(width<=0||height<=0||width>2500||height>2000)return false;
 BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
 info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;
 info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
 HDC dc=CreateCompatibleDC(nullptr);void* raw=nullptr;
 if(!dc)return false;
 HBITMAP bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&raw,nullptr,0);
 if(!bmp||!raw){if(bmp)DeleteObject(bmp);DeleteDC(dc);return false;}
 HGDIOBJ old=SelectObject(dc,bmp);auto* pixels=static_cast<std::uint32_t*>(raw);
 const size_t count=static_cast<size_t>(width)*height;
 const std::uint32_t empty=0x00ff00ff;
 const auto valid=[&](){
  size_t dark=0,light=0,blank=0;
  for(size_t i=0;i<count;++i){auto rgb=pixels[i]&0x00ffffffu;
   if(rgb==0x000d1318u||rgb==0x00151e26u)++dark;
   if(rgb==0x00eef4f7u||rgb==0x0070e1c4u)++light;
   if(rgb==empty)++blank;
  }
  return dark>count/8&&light>200&&blank<count/10;
 };
 std::fill(pixels,pixels+count,empty);
 PrintWindow(h,dc,2);GdiFlush();
 if(!valid()){
  std::fill(pixels,pixels+count,empty);
  SendMessageW(h,WM_PRINT,reinterpret_cast<WPARAM>(dc),PRF_NONCLIENT|PRF_CLIENT|PRF_ERASEBKGND|PRF_CHILDREN|PRF_OWNED);
  GdiFlush();
 }
 bool ok=valid();
 if(ok){
  BITMAPFILEHEADER fh{};fh.bfType=0x4d42;
  fh.bfOffBits=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER);
  fh.bfSize=fh.bfOffBits+static_cast<DWORD>(count*4);
  std::ofstream out(file,std::ios::binary|std::ios::trunc);
  out.write(reinterpret_cast<const char*>(&fh),sizeof(fh));out.write(reinterpret_cast<const char*>(&info.bmiHeader),sizeof(info.bmiHeader));
  out.write(reinterpret_cast<const char*>(pixels),static_cast<std::streamsize>(count*4));ok=out.good();
 }
 SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
 return ok;
}

// Render the actual custom HWND into a 32-bit DIB, proving the erasure path
// does not write anything and both print paths fill the complete dark surface.
bool sliderPaintClean(HWND h){
 if(!h||IsWindowVisible(h))return false;
 RECT r{};GetClientRect(h,&r);const int w=r.right,he=r.bottom;
 if(w<=0||he<=0)return false;
 BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
 info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-he;info.bmiHeader.biPlanes=1;
 info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
 HDC dc=CreateCompatibleDC(nullptr);void* raw=nullptr;
 if(!dc)return false;
 HBITMAP bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&raw,nullptr,0);
 if(!bmp||!raw){if(bmp)DeleteObject(bmp);DeleteDC(dc);return false;}
 HGDIOBJ old=SelectObject(dc,bmp);
 if(!old||old==HGDI_ERROR){DeleteObject(bmp);DeleteDC(dc);return false;}
 auto* pixels=static_cast<std::uint32_t*>(raw);size_t count=static_cast<size_t>(w)*he;
 constexpr std::uint32_t sentinel=0x00ff00ff;
 const auto rgb=[](COLORREF c){return (static_cast<std::uint32_t>(GetRValue(c))<<16)|(static_cast<std::uint32_t>(GetGValue(c))<<8)|GetBValue(c);};
 const auto clean=[&](){
  size_t dark=0,knob=0;auto bg=rgb(Surface),track=rgb(Line),thumb=rgb(IsWindowEnabled(h)?Mint:Muted),focus=rgb(Ink);
  for(size_t i=0;i<count;++i){auto c=pixels[i]&0x00ffffffu;
   if(c==bg)++dark;else if(c==thumb)++knob;else if(c!=track&&c!=focus)return false;
  }
  return dark>count/4&&knob>0;
 };
 std::fill(pixels,pixels+count,sentinel);
 bool ok=SendMessageW(h,WM_ERASEBKGND,reinterpret_cast<WPARAM>(dc),0)!=0;
 GdiFlush();ok=ok&&std::all_of(pixels,pixels+count,[&](std::uint32_t p){return (p&0x00ffffffu)==sentinel;});
 SendMessageW(h,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT);GdiFlush();ok=ok&&clean();
 std::fill(pixels,pixels+count,sentinel);
 SendMessageW(h,WM_PRINT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT|PRF_ERASEBKGND);GdiFlush();ok=ok&&clean();
 SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);return ok;
}
bool sliderInteraction(Ui& ui){
 auto fail=[](int line){std::cerr<<"sliderInteraction line "<<line<<"\n";return false;};
 // High-density HUD slider (thousands of ticks across a few hundred pixels):
 // stationary thumb interaction must not quantize to a neighbouring tick.
 ui.page=Page::General;ui.buildRows();ui.layout();
 auto dense=std::find_if(ui.rows.begin(),ui.rows.end(),[](const Row& row){return row.slider&&SendMessageW(row.slider,TBM_GETRANGEMAX,0,0)>=4096;});
 if(dense==ui.rows.end())return fail(__LINE__);
 auto dn=std::get<double Settings::*>(dense->field->member);
 auto denseBefore=ui.draft.*dn;auto denseCount=ui.sliderNotifications;
 SendMessageW(dense->slider,TBM_SETPOS,TRUE,1235);
 RECT denseThumb{};SendMessageW(dense->slider,TBM_GETTHUMBRECT,0,reinterpret_cast<LPARAM>(&denseThumb));
 const int dx=(denseThumb.left+denseThumb.right)/2,dy=(denseThumb.top+denseThumb.bottom)/2;
 SendMessageW(dense->slider,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(dx,dy));
 SendMessageW(dense->slider,WM_LBUTTONUP,0,MAKELPARAM(dx,dy));
 if(SendMessageW(dense->slider,TBM_GETPOS,0,0)!=1235||ui.draft.*dn!=denseBefore||ui.sliderNotifications!=denseCount)return fail(__LINE__);
 ui.page=Page::Altitude;ui.buildRows();ui.layout();
 auto it=std::find_if(ui.rows.begin(),ui.rows.end(),[](const Row& row){return row.slider!=nullptr;});
 if(it==ui.rows.end())return fail(__LINE__);
 Row& row=*it;HWND slider=row.slider;const auto& f=*row.field;
 const auto* member=std::get_if<double Settings::*>(&f.member);if(!member)return fail(__LINE__);
 auto val=[&](){return ui.draft.**member;};
 auto pos=[&](){return static_cast<int>(SendMessageW(slider,TBM_GETPOS,0,0));};
 auto check=[&](int expected){
  double numeric{};return pos()==expected&&std::abs(val()-std::clamp(f.minimum+expected*f.step,f.minimum,f.maximum))<1e-10
    &&parseNumber(row.input,numeric)&&std::abs(numeric/displayScale(f)-val())<1e-10&&sliderPaintClean(slider);
 };
 wchar_t cls[128]{};GetClassNameW(slider,cls,128);
 if(std::wstring_view(cls)!=SliderClass||windowText(slider)!=windowText(row.title)||!(GetWindowLongPtrW(slider,GWL_STYLE)&WS_TABSTOP))return fail(__LINE__);
 auto dlg=SendMessageW(slider,WM_GETDLGCODE,0,0);
 if(!(dlg&DLGC_WANTARROWS)||(dlg&DLGC_WANTTAB))return fail(__LINE__);
 const Settings original=ui.draft;const bool originalDirty=ui.dirty;
 const auto originalCount=ui.sliderNotifications;const double exact=val();
 const int initial=pos(),minimum=static_cast<int>(SendMessageW(slider,TBM_GETRANGEMIN,0,0)),maximum=static_cast<int>(SendMessageW(slider,TBM_GETRANGEMAX,0,0));
 const int page=static_cast<int>(SendMessageW(slider,TBM_GETPAGESIZE,0,0));
 HWND captured=GetCapture();
 if(minimum!=0||maximum<=3||page<1||SendMessageW(slider,TBM_GETLINESIZE,0,0)!=1)return fail(__LINE__);
 // Programmatic position changes and painting must not fire a value callback or round the draft.
 SendMessageW(slider,TBM_SETPOS,TRUE,maximum+10);if(pos()!=maximum||val()!=exact||ui.sliderNotifications!=originalCount)return fail(__LINE__);
 SendMessageW(slider,TBM_SETPOS,TRUE,minimum-10);if(pos()!=minimum||val()!=exact||ui.sliderNotifications!=originalCount)return fail(__LINE__);
 SendMessageW(slider,TBM_SETPOS,TRUE,initial);if(!sliderPaintClean(slider))return fail(__LINE__);
 RECT thumb{};SendMessageW(slider,TBM_GETTHUMBRECT,0,reinterpret_cast<LPARAM>(&thumb));
 const int tx=(thumb.left+thumb.right)/2,ty=(thumb.top+thumb.bottom)/2;
 SendMessageW(slider,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(tx,ty));
 SendMessageW(slider,WM_LBUTTONUP,0,MAKELPARAM(tx,ty));
 if(pos()!=initial||val()!=exact||ui.sliderNotifications!=originalCount||GetCapture()!=captured)return fail(__LINE__);
 auto key=[&](int vk){SendMessageW(slider,WM_KEYDOWN,vk,0);};
 key(VK_HOME);if(!check(minimum))return fail(__LINE__);
 key(VK_RIGHT);if(!check(minimum+1))return fail(__LINE__);
 key(VK_PRIOR);if(!check(std::min(maximum,minimum+1+page)))return fail(__LINE__);
 key(VK_END);if(!check(maximum))return fail(__LINE__);
 key(VK_DOWN);if(!check(maximum-1))return fail(__LINE__);
 key(VK_NEXT);if(!check(std::max(minimum,maximum-1-page)))return fail(__LINE__);
 RECT channel{};SendMessageW(slider,TBM_GETCHANNELRECT,0,reinterpret_cast<LPARAM>(&channel));
 const int y=(channel.top+channel.bottom)/2;
 SendMessageW(slider,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(channel.right-1,y));
 if(!check(maximum))return fail(__LINE__);
 SendMessageW(slider,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(-20,y));if(!check(minimum))return fail(__LINE__);
 SendMessageW(slider,WM_LBUTTONUP,0,MAKELPARAM(-20,y));
 if(GetCapture()!=captured)return fail(__LINE__);
 SendMessageW(slider,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(channel.left,y));
 SendMessageW(slider,WM_CANCELMODE,0,0);
 SendMessageW(slider,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(channel.right,y));
 if(pos()!=minimum||GetCapture()!=captured)return fail(__LINE__);
 SendMessageW(slider,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(channel.left,y));
 SendMessageW(slider,WM_CAPTURECHANGED,0,0);
 SendMessageW(slider,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(channel.right,y));
 if(pos()!=minimum||GetCapture()!=captured)return fail(__LINE__);
 SendMessageW(slider,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(channel.left,y));
 SendMessageW(slider,WM_KILLFOCUS,0,0);
 SendMessageW(slider,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(channel.right,y));
 if(pos()!=minimum||GetCapture()!=captured)return fail(__LINE__);
 // The actual wheel messages posted over a slider scroll its viewport instead
 // of altering the value; moving the row cancels the drag.
 ui.scrollTo(0);const int offsetBefore=ui.offset;const auto beforeWheel=ui.sliderNotifications;
 SendMessageW(slider,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(channel.left,y));
 SendMessageW(slider,WM_MOUSEWHEEL,MAKEWPARAM(0,static_cast<WORD>(-WHEEL_DELTA)),0);
 if(ui.extent>ui.viewH&&ui.offset==offsetBefore)return fail(__LINE__);
 SendMessageW(slider,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(channel.right,y));
 if(pos()!=minimum||ui.sliderNotifications!=beforeWheel||GetCapture()!=captured)return fail(__LINE__);
 ui.scrollTo(0);
 SendMessageW(slider,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(channel.left,y));
 EnableWindow(slider,FALSE);key(VK_END);
 SendMessageW(slider,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(channel.right,y));
 if(pos()!=minimum||!sliderPaintClean(slider)||GetCapture()!=captured)return fail(__LINE__);
 EnableWindow(slider,TRUE);if(!sliderPaintClean(slider))return fail(__LINE__);
 if(ui.sliderNotifications<=originalCount)return fail(__LINE__);
 ui.draft=original;ui.dirty=originalDirty;ui.setStatus(originalDirty?text::dirty:text::clean);ui.buildRows();ui.layout();
 return ui.draft.**member==exact&&GetCapture()==captured;
}

// A test-only path that creates the actual controls but never displays or focuses a window.
int smokePanel(const std::filesystem::path& fixture,bool kiln,const std::filesystem::path& preview){
 std::atomic<HWND> h{};std::atomic_bool stop{};
 Request r{nullptr,fixture,kiln,GetModuleHandleW(nullptr),VK_F8};
 try{
  Ui ui(r,h,stop);if(!makeWindow(ui,true)){std::cerr<<"makeWindow failed GetLastError="<<GetLastError()<<"\n";return 1;}
  if(!ui.loaded||!ui.profilesLoaded){std::cerr<<"settings or profile store not loaded\n";return 15;}
  const double exactHeight=ui.draft.height;
  // Old config/profile fixture omits the two new fields. Accepted r32 default heights
  // must be carried over losslessly, and the UI presents them in centimetres.
  if(ui.draft.stairHeight!=.41||ui.draft.stairSprint!=.12)return 41;
  for(UINT reported:{96u,120u,144u,192u}){
   auto capped=fittingDpi(reported,1280,760);
   if(capped>reported||MulDiv(784,static_cast<int>(capped),96)>1280||MulDiv(609,static_cast<int>(capped),96)>760)return 33;
  }
  const Page pages[]={Page::General,Page::Position,Page::Altitude,Page::Crouching,Page::Motion,Page::Water,Page::Diagnostics,Page::About};
  for(unsigned lang=0;lang<languages.size();++lang){
   ui.lang=lang;ui.draft.language=std::string(languages[lang]);ui.refreshText();
   size_t covered=0;
   for(auto p:pages){
    ui.page=p;ui.refreshText();ui.buildRows();ui.layout();
    for(auto& row:ui.rows){
     if(!row.input||!row.title||!row.description||windowText(row.title).empty()||windowText(row.description).empty())return 2;
     for(HWND c:{row.input,row.title,row.description,row.range,row.slider,row.reset})if(c){RECT cr{};GetWindowRect(c,&cr);MapWindowPoints(HWND_DESKTOP,ui.scroll,reinterpret_cast<POINT*>(&cr),2);if(cr.left<0||cr.right>ui.viewW+1||cr.right<=cr.left)return 13;}
     if(!row.field->readOnly&&IsWindowEnabled(row.reset)==FALSE)return 3;
     if(row.field->readOnly&&IsWindowEnabled(row.input)!=FALSE)return 4;
     if(auto n=std::get_if<double Settings::*>(&row.field->member)){
      double v{};if(!parseNumber(row.input,v)||std::abs(v/displayScale(*row.field)-ui.draft.**n)>1e-10||!row.slider)return 5;
      if(!sliderPaintClean(row.slider)){std::cerr<<"slider dark paint failed\n";return 37;}
     }
     ++covered;
    }
    if(!ui.commitRows(false)||ui.draft.height!=exactHeight)return 14;
    if(ui.extent>ui.viewH){ui.scrollTo(ui.extent);if(ui.offset<=0)return 6;}
   }
   if(covered!=std::size(fields))return 7;
  }
  // Exercise actual HWND placement under rapid scroll changes and window resize.
  // The host window stays hidden throughout; this checks layout, not live DWM performance.
  auto bounds=[&](HWND c,HWND parent){RECT cr{};GetWindowRect(c,&cr);MapWindowPoints(HWND_DESKTOP,parent,reinterpret_cast<POINT*>(&cr),2);return cr;};
  auto rowGeometry=[&](){
   int previous=-1000000;
   for(auto& row:ui.rows){
    auto r=bounds(row.title,ui.scroll);if(r.top!=row.y-ui.offset||r.top<previous||r.bottom-r.top!=row.titleHeight)return false;
    previous=row.y+row.height-ui.offset;
    auto d=bounds(row.description,ui.scroll);if(d.top<r.bottom||d.bottom>previous)return false;
   }
   return true;
  };
  auto textFits=[&](HWND control,HFONT fontValue,bool wraps){
   RECT cr{};GetClientRect(control,&cr);RECT measured{0,0,std::max(1,static_cast<int>(cr.right)-(wraps?0:ui.px(16))),0};
   HDC dc=GetDC(control);if(!dc)return false;
   auto old=SelectObject(dc,fontValue);std::wstring txt=windowText(control);
   DrawTextW(dc,txt.c_str(),-1,&measured,DT_CALCRECT|DT_NOPREFIX|(wraps?DT_WORDBREAK:DT_SINGLELINE));
   SelectObject(dc,old);ReleaseDC(control,dc);
   return measured.right<=cr.right-(wraps?0:ui.px(16))&&measured.bottom<=cr.bottom;
  };
  for(int width:{760,1040,1280}){
   SetWindowPos(ui.hwnd,nullptr,0,0,width,width==760?585:width==1040?680:800,SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOMOVE);
   for(unsigned lang=0;lang<languages.size();++lang){
    ui.lang=lang;ui.draft.language=std::string(languages[lang]);ui.refreshText();ui.page=Page::General;ui.buildRows();ui.layout();
    for(HWND c:{ui.profileTitle,ui.profileCombo,ui.profileSave,ui.profileLoad,ui.profileDelete,ui.hint,ui.reload,ui.reset,ui.close,ui.save}){
     auto r=bounds(c,ui.hwnd);RECT client{};GetClientRect(ui.hwnd,&client);
     if(r.left<0||r.right>client.right||r.top<0||r.bottom>client.bottom||r.right<=r.left||r.bottom<=r.top){std::cerr<<"control geometry width "<<width<<" lang "<<lang<<" id "<<GetDlgCtrlID(c)<<"\n";return 16;}
    }
    for(HWND c:{ui.profileSave,ui.profileLoad,ui.profileDelete,ui.reload,ui.reset,ui.close,ui.save})
     if(!textFits(c,ui.strong,false)){std::cerr<<"button overflow width "<<width<<" lang "<<lang<<" id "<<GetDlgCtrlID(c)<<"\n";return 17;}
    if(!textFits(ui.hint,ui.strong,true)||!textFits(ui.profileTitle,ui.smallFont,true)){std::cerr<<"warning/title overflow "<<width<<" lang "<<lang<<"\n";return 18;}
    const auto oldNotifications=ui.sliderNotifications;
    for(int repeat=0;repeat<8;++repeat){ui.wheel(-120*5);if(!rowGeometry())return 19;ui.wheel(120*5);if(!rowGeometry())return 19;}
    ui.scrollTo(ui.extent);if(!rowGeometry())return 19;ui.scrollTo(0);if(!rowGeometry())return 19;
    for(auto& row:ui.rows)if(row.slider&&!sliderPaintClean(row.slider))return 38;
    if(ui.sliderNotifications!=oldNotifications||ui.draft.height!=exactHeight)return 39;
   }
  }
  SetWindowPos(ui.hwnd,nullptr,0,0,1040,680,SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOMOVE);
  if(!sliderInteraction(ui)){std::cerr<<"slider keyboard/mouse/precision/paint failed\n";return 40;}
  // Actions are driven by their actual controls and the non-modal confirmation state.
  ui.lang=1;ui.draft.language="en";ui.page=Page::Altitude;ui.refreshText();ui.buildRows();ui.layout();
  auto base=std::find_if(ui.rows.begin(),ui.rows.end(),[](const Row& row){return std::wstring_view(row.field->id)==L"stairHeight";});
  auto sprint=std::find_if(ui.rows.begin(),ui.rows.end(),[](const Row& row){return std::wstring_view(row.field->id)==L"stairSprint";});
  if(base==ui.rows.end()||sprint==ui.rows.end()||!base->slider||!sprint->slider||displayScale(*base->field)!=100.||displayScale(*sprint->field)!=100.)return 42;
  if(windowText(base->input)!=L"41"||windowText(sprint->input)!=L"12")return 42;
  // Exercise the real two slider HWNDs, endpoints and per-field defaults.
  SendMessageW(base->slider,WM_KEYDOWN,VK_HOME,0);SendMessageW(sprint->slider,WM_KEYDOWN,VK_HOME,0);
  if(ui.draft.stairHeight!=0.||ui.draft.stairSprint!=0.||windowText(base->input)!=L"0"||windowText(sprint->input)!=L"0")return 43;
  SendMessageW(base->slider,WM_KEYDOWN,VK_END,0);SendMessageW(sprint->slider,WM_KEYDOWN,VK_END,0);
  if(ui.draft.stairHeight!=.60||ui.draft.stairSprint!=.25||windowText(base->input)!=L"60"||windowText(sprint->input)!=L"25")return 43;
  ui.resetOne(*base->field);ui.resetOne(*sprint->field);
  if(ui.draft.stairHeight!=.41||ui.draft.stairSprint!=.12||windowText(base->input)!=L"41"||windowText(sprint->input)!=L"12")return 44;
  // Named profiles should capture values in metres, not displayed centimetres.
  SetWindowTextW(base->input,L"55");SetWindowTextW(sprint->input,L"18");
  if(ui.draft.stairHeight!=.55||ui.draft.stairSprint!=.18||!ui.dirty)return 45;
  const auto click=[&](HWND b){SendMessageW(ui.hwnd,WM_COMMAND,MAKEWPARAM(GetDlgCtrlID(b),BN_CLICKED),reinterpret_cast<LPARAM>(b));};
  const std::wstring name=L"\u0422\u0435\u0441\u0442 \u65e5\u672c";
  SetWindowTextW(ui.profileCombo,(L"\u00A0"+name+L"\u3000").c_str());click(ui.profileSave);
  if(windowText(ui.profileCombo)!=name||ui.profiles.entries.size()!=1||ui.profiles.entries[0].name!=utf8(name)||ui.profiles.entries[0].values.height!=exactHeight||ui.profiles.entries[0].values.stairHeight!=.55||ui.profiles.entries[0].values.stairSprint!=.18)return 24;
  ui.draft.height=0.25;ui.draft.stairHeight=.05;ui.draft.stairSprint=.03;ui.draft.menuKey="F9";ui.draft.menuVk=VK_F9;ui.draft.language="de";ui.chooseLanguage();ui.changed();ui.buildRows();
  click(ui.profileLoad);if(ui.pending!=Pending::ProfileLoad||ui.draft.height!=0.25||ui.draft.stairHeight!=.05||ui.draft.stairSprint!=.03)return 25;
  click(ui.profileLoad);if(ui.pending!=Pending::None||ui.draft.height!=exactHeight||ui.draft.stairHeight!=.55||ui.draft.stairSprint!=.18||ui.draft.menuKey!="F9"||ui.draft.language!="de"||!ui.dirty)return 26;
  ui.draft.height=0.2;ui.draft.stairHeight=.45;ui.draft.stairSprint=.20;ui.changed();ui.buildRows();click(ui.profileSave);
  if(ui.pending!=Pending::ProfileSave||ui.profiles.entries[0].values.height!=exactHeight||ui.profiles.entries[0].values.stairHeight!=.55||ui.profiles.entries[0].values.stairSprint!=.18)return 27;
  click(ui.profileSave);if(ui.pending!=Pending::None||ui.profiles.entries[0].values.height!=0.2||ui.profiles.entries[0].values.stairHeight!=.45||ui.profiles.entries[0].values.stairSprint!=.20)return 28;
  // Refresh must not silently discard the draft, and profile store reload is separate.
  click(ui.reload);if(ui.pending!=Pending::Refresh||ui.draft.height!=0.2)return 29;
  click(ui.reload);if(ui.pending!=Pending::None||ui.draft.height!=exactHeight||ui.draft.stairHeight!=.41||ui.draft.stairSprint!=.12||ui.dirty)return 30;
  // Even an invalid edit that never entered the draft must require a refresh confirmation.
  HWND invalidEdit=nullptr;for(auto& row:ui.rows)if(row.slider){invalidEdit=row.input;break;}
  if(!invalidEdit)return 34;
  SetWindowTextW(invalidEdit,L"bad");
  if(!ui.dirty||ui.draft.height!=exactHeight)return 34;
  click(ui.reload);if(ui.pending!=Pending::Refresh||windowText(invalidEdit)!=L"bad")return 35;
  click(ui.reload);if(ui.pending!=Pending::None||ui.draft.height!=exactHeight||ui.dirty)return 36;
  SetWindowTextW(ui.profileCombo,name.c_str());click(ui.profileDelete);
  if(ui.pending!=Pending::ProfileDelete||ui.profiles.entries.size()!=1)return 31;
  click(ui.profileDelete);if(ui.pending!=Pending::None||!ui.profiles.entries.empty())return 32;

  if(!preview.empty()){
   for(unsigned language:{1u,0u}){ui.lang=language;ui.draft.language=std::string(languages[language]);ui.page=Page::Altitude;ui.refreshText();ui.buildRows();ui.layout();
    if(!captureHidden(ui.hwnd,preview/(language==1u?L"panel_en.bmp":L"panel_ru.bmp")))std::cerr<<"Offscreen capture unavailable for locale "<<language<<"\n";
    // Real hidden controls, scrolled to show the two new altitude fields.
    auto row=std::find_if(ui.rows.begin(),ui.rows.end(),[](const Row& x){return std::wstring_view(x.field->id)==L"stairHeight";});
    if(row!=ui.rows.end()){ui.scrollTo(std::max(0,row->y-ui.px(12)));
     if(!captureHidden(ui.hwnd,preview/(language==1u?L"panel_ascent_en.bmp":L"panel_ascent_ru.bmp")))std::cerr<<"Ascent offscreen capture unavailable "<<language<<"\n";
    }
   }
  }
  ui.page=Page::Altitude;ui.buildRows();ui.layout();
  for(auto& row:ui.rows)if(row.slider){SetWindowTextW(row.input,L"bad");if(ui.commitRows(false))return 8;ui.resetOne(*row.field);if(!ui.commitRows(false))return 9;break;}
  ui.resetAll(false);if(ui.draft.head!=true||ui.draft.enabled!=ui.doc.values.enabled||!ui.dirty)return 10;
  DestroyWindow(ui.hwnd);if(h.load())return 11;
  // No real save, no showing/focusing a window, and the caller compares fixture bytes.
  return 0;
 }catch(...){return 12;}
}
#endif
}

