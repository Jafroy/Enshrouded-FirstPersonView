#include "compat.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <fstream>
#include <memory>
#include <intrin.h>
#include <cstdio>

namespace client {
std::string digest(const std::filesystem::path& path){
 std::ifstream stream(path,std::ios::binary);
 if(!stream)return {};
 BCRYPT_HASH_HANDLE handle{};
 if(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&handle,nullptr,0,nullptr,0,0)<0)return {};
 auto cleanup=std::unique_ptr<void,decltype(&BCryptDestroyHash)>(handle,BCryptDestroyHash);
 Byte buffer[32768],result[32];
 while(stream.read(reinterpret_cast<char*>(buffer),sizeof buffer)||stream.gcount())
  if(BCryptHashData(handle,buffer,ULONG(stream.gcount()),0)<0)return {};
 if(!stream.eof()||BCryptFinishHash(handle,result,sizeof result,0)<0)return {};
 std::string hex;
 for(auto b:result){hex+="0123456789abcdef"[b>>4];hex+="0123456789abcdef"[b&15];}
 return hex;
}
template<class T>T get(const Byte* data){T v;memcpy(&v,data,sizeof v);return v;}
bool exactAltarEntry(const Byte* data,size_t length,uintptr_t target,bool chained) noexcept{
 if(!data||!target||(length!=fpv::kiln::altarSystemBytes&&length!=fpv::kiln::altarPivotBytes))return false;
 if(chained){if(length!=fpv::kiln::altarPivotBytes||data[0]!=0xe9||data[5]!=0x90)return false;}
 else{const Byte expected[]={0xff,0x25,0,0,0,0};if(memcmp(data,expected,sizeof expected))return false;}
 if(get<uintptr_t>(data+6)!=target)return false;
 for(size_t i=14;i<length;++i)if(data[i]!=0x90)return false;
 return true;
}
bool verify(const Byte* base,size_t available,uintptr_t address,const char*& reason,bool kilnEquipment,unsigned kilnSystems,uintptr_t pivotTarget,const PivotEntry* ownPivotEntry,const RadianceTargets& light,const PoseEntry* ownPoseEntry,uintptr_t altarImage){
 reason="PE";
 if(available!=build::imageSize||get<WORD>(base)!=IMAGE_DOS_SIGNATURE)return false;
 DWORD pe=get<DWORD>(base+60);
 if(pe>4096)return false;
 auto headers=get<IMAGE_NT_HEADERS64>(base+pe);
 if(headers.Signature!=IMAGE_NT_SIGNATURE||headers.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64||
    headers.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC||headers.FileHeader.TimeDateStamp!=build::stamp||
    headers.OptionalHeader.SizeOfImage!=available||(headers.OptionalHeader.ImageBase!=0x140000000ull && headers.OptionalHeader.ImageBase!=address))return false;
 static_assert(fpv::kiln::radianceCalls[0].at==build::sites[2].at&&fpv::kiln::radianceCalls[0].fn==build::sites[2].fn);
 const bool poseTarget=light[0]!=0;
 // An admitted Radiance route is all-or-nothing. The separate IsLocalPlayer
 // callback still serves Radiance; only its observed displacement may differ.
 for(size_t i=0;i<light.size();++i){
  if(bool(light[i])!=poseTarget){reason="incomplete Radiance route";return false;}
  if(poseTarget){
   const auto at=fpv::kiln::radianceCalls[i].at;
   if(base[at]!=0xe8||address+at+5+get<int>(base+at+1)!=light[i]){
    reason="Radiance call identity";return false;
   }
  }
 }
 for(auto& c:build::sites){
  reason=c.name;
    if(base[c.at]!=0xe8)return false;
  const auto dst=address+c.at+5+get<int>(base+c.at+1);
  if(c.at==build::sites[1].at&&pivotTarget&&dst==pivotTarget)continue;
  if(c.at==build::sites[2].at&&poseTarget&&dst==light[0])continue;
  if(dst!=address+c.fn)return false;
 }
 for(auto& x:build::symbols){
  reason=x.name;
  if(get<uintptr_t>(base+x.at)!=address+x.str||get<uint64_t>(base+x.at+8)!=x.id||
    (x.fn && get<uintptr_t>(base+x.at+16)!=address+x.fn)||strcmp(reinterpret_cast<const char*>(base+x.str),x.name))return false;
 }
 reason="code context";
 for(auto& s:build::evidence){
  auto digit=[](char c){return c<='9'?c-'0':c-'a'+10;};
  reason=s.at==build::sites[6].fn?"resolveEquipmentVisuals entry":"code context";
  auto p=base+s.at;
  auto expected=s.hex;
  // Match a previously installed, owned native pivot detour on reactivation only.
  if(ownPivotEntry&&s.at==build::sites[1].fn){
   reason="owned pivot entry";
   const auto length=strlen(expected)/2;
   if(length!=ownPivotEntry->size()||memcmp(p,ownPivotEntry->data(),length))return false;
   // The installed Kiln entry for this exact build changes only the first
   // two complete instructions. The suffix must still match disk evidence.
   if(altarImage){
    // The existing Altar entry was validated before the host installed its own
    // link. Only this known host-over-Altar shape is supported; stock suffix stays.
    if(!exactAltarEntry(p,fpv::kiln::altarPivotBytes,altarImage+fpv::kiln::altarPivotOffset,true))return false;
    expected+=fpv::kiln::altarPivotBytes*2;p+=fpv::kiln::altarPivotBytes;
   }else{
    if(p[0]!=0xe9||p[5]!=0x90||p[6]!=0x90)return false;
    expected+=pivotEntryPatchedBytes*2;p+=pivotEntryPatchedBytes;
   }
  }else if(altarImage&&(s.at==fpv::kiln::altarSystem||s.at==fpv::kiln::altarPivot)){
   reason="AltarSurvey entry";
   bool system=s.at==fpv::kiln::altarSystem;
   size_t n=system?fpv::kiln::altarSystemBytes:fpv::kiln::altarPivotBytes;
   if(strlen(expected)<n*2||!exactAltarEntry(p,n,altarImage+(system?fpv::kiln::altarSystemOffset:fpv::kiln::altarPivotOffset)))return false;
   expected+=n*2;p+=n;
  }
  if(ownPoseEntry&&s.at==build::sites[2].fn){
   // Kiln has now confirmed the registered world.iterNext handler. Only its entry changed;
   // every evidenced suffix, including shorter duplicate evidence rows, remains stock.
   const size_t n=strlen(expected)/2;
   if(!poseTarget||n<6||n>ownPoseEntry->size()||memcmp(p,ownPoseEntry->data(),n)||
      p[0]!=0xe9||p[5]!=0x90){reason="owned iterator entry";return false;}
   expected+=12;p+=6;
  }
  unsigned admitted=0;
  const unsigned systemAt[]={0x2ba8e0,0x38dc60,0x3183e0,0x3189e0};
  const unsigned systemLen[]={11,5,5,11};
  for(unsigned i=0;i<4;i++)if(!(altarImage&&s.at==fpv::kiln::altarSystem)&&(kilnSystems&(1u<<i))&&s.at==systemAt[i])admitted=systemLen[i];
  if(admitted&&*p==0xe9){
   reason="Kiln system entry";
   const auto dst=uintptr_t(p+5)+get<int>(p+1);
   MEMORY_BASIC_INFORMATION region{};
   if(dst-uintptr_t(base)<available||!VirtualQuery(reinterpret_cast<void*>(dst),&region,sizeof region)||
      region.State!=MEM_COMMIT||(region.Protect&PAGE_GUARD)||
      !(region.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)))return false;
   if(strlen(expected)<admitted*2)return false;
   for(unsigned i=5;i<admitted;i++)if(p[i]!=0x90)return false;
   expected+=admitted*2;p+=admitted;
  }
  // Only the entry of this one function can be owned by Kiln. Its CALL
  // instruction and the rest of the function still require exact matches.
  if(kilnEquipment&&s.at==build::sites[6].fn&&*p==0xe9){
   reason="Kiln equipment entry";
   const auto dst=uintptr_t(p+5)+get<int>(p+1);
   MEMORY_BASIC_INFORMATION region{};
   if(dst-uintptr_t(base)<available||!VirtualQuery(reinterpret_cast<void*>(dst),&region,sizeof region)||
      region.State!=MEM_COMMIT||(region.Protect&PAGE_GUARD)||
      !(region.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)))return false;
   // First two complete instructions occupy seven bytes.
   if(p[5]!=0x90||p[6]!=0x90)return false;
   expected+=14;p+=7;
  }
  for(auto h=expected;*h;h+=2){auto offset=size_t(p-base);if((pivotTarget&&offset>build::sites[1].at&&offset<=build::sites[1].at+4)||(poseTarget&&std::any_of(fpv::kiln::radianceCalls.begin(),fpv::kiln::radianceCalls.end(),
   [offset](const auto& c){return offset>c.at&&offset<=c.at+4;}))){++p;continue;}auto actual=*p;auto want=16*digit(h[0])+digit(h[1]);if(actual!=want){static thread_local char info[128];std::snprintf(info,sizeof(info),"code context RVA 0x%zx (entry 0x%x): actual %02x expected %02x",size_t(p-base),s.at,unsigned(actual),unsigned(want));reason=info;return false;}++p;}
 }
 reason="ok";return true;
}

// The opcode is unchanged. Each individual rel32 operand stays inside one cache line.
// All call sites have an original callable entry, including during rollback.
 
// A changed CALL is accepted only when the jump ends at a local, exact known
// map/FG binary. The CALL is left entirely untouched by the compatible path.
uintptr_t decodeGreeneyeRelay(const Byte* data,size_t length) noexcept{
 // Exact Greeneye NewThunk in Kiln 0.2.0-dev.33.44: FF25 disp32=10,
 // zero-filled bytes +6..+15, the absolute destination at +16..+23.
 if(!data||length<24||data[0]!=0xff||data[1]!=0x25||get<int>(data+2)!=10)return 0;
 for(unsigned i=6;i<16;++i)if(data[i]!=0)return 0;
 return get<uintptr_t>(data+16);
}
static uintptr_t knownHostedTarget(const Byte* base,size_t available,const fpv::kiln::MapPackage* confirmedGreeneye,bool hostedOnly,unsigned at,unsigned stock){
 auto site=base+at;
 if(*site!=0xe8)return 0;
 auto first=uintptr_t(site+5)+get<int>(site+1);
 if(first==uintptr_t(base)+stock)return 0;
 // On the newer host only its corroborated package route has been qualified.
 if(hostedOnly&&!confirmedGreeneye)return 0;
 auto a=first;bool hostedMap=false;
 for(unsigned hop=0;hop<4;++hop){
  MEMORY_BASIC_INFORMATION r{};
  if(!VirtualQuery(reinterpret_cast<void*>(a),&r,sizeof r)||r.State!=MEM_COMMIT||
     (r.Protect&PAGE_GUARD)||!(r.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)))return 0;
  if(a-uintptr_t(base)<available)return 0;
  HMODULE module{};
  if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(a),&module)){
   wchar_t file[32768];auto n=GetModuleFileNameW(module,file,DWORD(std::size(file)));
   if(!n||n>=std::size(file))return 0;
   std::filesystem::path path(file);
   auto h=digest(path);
   if(hostedMap){
    // No additional relay or other endpoint is admitted for this form.
    if(confirmedGreeneye&&r.Type==MEM_IMAGE&&a>=uintptr_t(module)&&
       fpv::kiln::matchesMapImage(*confirmedGreeneye,path.filename().c_str(),a-uintptr_t(module),h))return first;
    return 0;
   }
   if(hostedOnly)return 0;
   if((_wcsicmp(path.filename().c_str(),L"vulkan-1.dll")==0&&h=="666342b4682555b7b6f39966f5d5a9373eb29cfcf85f725969b7edd6931d33bc")||
      (_wcsicmp(path.filename().c_str(),L"unlock-map-markers.dll")==0&&h=="543a7dac3c616a7ca65191b57100a60829ea065670067f2201f9671fa751f220"))return first;
   return 0;
  }
  if(hostedMap)return 0; // the new exact layout must terminate in the authenticated DLL
  const auto regionStart=uintptr_t(r.BaseAddress);
  const auto fits=[&](size_t size){return a>=regionStart&&a-regionStart<=r.RegionSize&&size<=r.RegionSize-(a-regionStart);};
  if(!fits(16))return 0;
  Byte b[16];SIZE_T got{};
  if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(a),b,sizeof b,&got)||got!=sizeof b)return 0;
  uintptr_t next=0;
  if(b[0]==0xff&&b[1]==0x25&&get<int>(b+2)==10){
   // The hosted Greeneye RedirectCall owns precisely the first hop; no arbitrary
   // RIP displacement or uncorroborated snapshot may enter this route.
   if(!confirmedGreeneye||hop!=0||r.Type!=MEM_PRIVATE||!fits(24))return 0;
   Byte relay[24];
   if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(a),relay,sizeof relay,&got)||got!=sizeof relay)return 0;
   next=decodeGreeneyeRelay(relay,sizeof relay);hostedMap=true;
  }
  else if(hostedOnly)return 0;
  else if(b[0]==0xff&&b[1]==0x25&&get<int>(b+2)==0)next=get<uintptr_t>(b+6);
  else if(b[0]==0x48&&b[1]==0xb8&&b[10]==0xff&&b[11]==0xe0)next=get<uintptr_t>(b+2);
  else if(b[0]==0x49&&b[1]==0xbb&&b[10]==0x41&&b[11]==0xff&&b[12]==0xe3)next=get<uintptr_t>(b+2);
  else if(b[0]==0xe9)next=a+5+get<int>(b+1);
  if(!next||next==a||next==first)return 0;
  a=next;
 }
 return 0;
}
uintptr_t knownPivotTarget(const Byte* base,size_t available,const fpv::kiln::MapPackage* confirmed,bool hostedOnly){
 return knownHostedTarget(base,available,confirmed,hostedOnly,build::sites[1].at,build::sites[1].fn);
}
RadianceTargets knownRadianceTargets(const Byte* base,size_t available){
 RadianceTargets targets{};
 for(size_t i=0;i<targets.size();++i){
  const auto& call=fpv::kiln::radianceCalls[i];
  targets[i]=knownHostedTarget(base,available,call.owner,true,call.at,call.fn);
  if(!targets[i])return {};
 }
 return targets;
}
bool Links::exchange(size_t i,bool attach){
 const auto& call=build::sites[i];
 auto operand=image+call.at+1;
 auto relative=reinterpret_cast<intptr_t>(page+i*16)-reinterpret_cast<intptr_t>(operand+4);
 if(operand[-1]!=0xe8||(uintptr_t(operand)&63)>60||relative<INT32_MIN||relative>INT32_MAX)return false;
 long from=long(call.fn)-long(call.at)-5,to=long(relative);
 if(!attach)std::swap(from,to);
 DWORD old=0,tmp=0;
 if(!VirtualProtect(operand,4,PAGE_EXECUTE_READWRITE,&old))return false;
 bool ok=_InterlockedCompareExchange(reinterpret_cast<volatile long*>(operand),to,from)==from;
 if(ok)changed[i]=attach;
 bool reset=VirtualProtect(operand,4,old,&tmp)!=FALSE;
 return FlushInstructionCache(GetCurrentProcess(),operand,4)&&reset&&ok&&get<long>(operand)==to;
}

bool Links::intact(bool turn,bool skipPivot,bool skipPose)const{
 if(!image||!page)return false;
 for(size_t i=0;i<count;++i){
  if((skipPivot&&i==1)||(skipPose&&i==2)||(!turn&&i>=10&&i<14))continue;
  const auto p=image+build::sites[i].at;
  if(!changed[i]||*p!=0xe8||uintptr_t(p+5)+get<int>(p+1)!=uintptr_t(page+i*16))return false;
 }
 return true;
}
bool Links::restore(){
 bool ok=true;
 for(size_t i=count;i-->0;)if(changed[i]&&!exchange(i,false))ok=false;
 return ok;
}
bool Links::install(Byte* base,const Handlers& handlers,const char*& reason,bool turn,bool skipPivot,bool skipPose){
 if(image){
  if(base!=image||!page||std::any_of(changed.begin(),changed.end(),[](bool x){return x;}))return false;
  for(size_t i=0;i<count;++i)if(get<Target>(page+i*16+8)!=handlers[i])return false;
 }else{
 image=base;
 reason="near call allocation";
 MEM_ADDRESS_REQUIREMENTS bounds{};
 auto start=uintptr_t(base);
 bounds.LowestStartingAddress=PVOID(start>0x70000000?start-0x70000000:0x10000);
 bounds.HighestEndingAddress=PVOID(std::min<uintptr_t>(0x7ffffffeffff,start+0x70000000-1));
 MEM_EXTENDED_PARAMETER param{};
 param.Type=MemExtendedParameterAddressRequirements;
 param.Pointer=&bounds;
 page=static_cast<Byte*>(VirtualAlloc2(GetCurrentProcess(),nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE,&param,1));
 if(!page)return false;
 for(size_t i=0;i<count;i++){
  Byte* slot=page+16*i;
  // RIP-relative indirect jump to a typed C++ callback. No displaced game code.
  const Byte dispatch[]={0xff,0x25,2,0,0,0,0xcc,0xcc};
  memcpy(slot,dispatch,8);memcpy(slot+8,&handlers[i],8);
  if(!handlers[i]||memcmp(slot,dispatch,8)||get<Target>(slot+8)!=handlers[i])return false;
 }
 DWORD old;
 if(!VirtualProtect(page,4096,PAGE_EXECUTE_READ,&old)||!FlushInstructionCache(GetCurrentProcess(),page,4096))return false;
 }
 for(size_t i=0;i<count;i++){
  if((skipPivot&&i==1)||(skipPose&&i==2)||(!turn&&i>=10&&i<14))continue;
  reason=build::sites[i].name;
  if(!exchange(i,true)){
   if(!restore())reason="rollback conflict";
   return false;
  }
 }
 reason="ok";return true;
}
}

