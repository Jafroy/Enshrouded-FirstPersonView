#include "compat.hpp"
#include <bcrypt.h>
#include <algorithm>
#include <fstream>
#include <memory>
#include <intrin.h>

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
bool verify(const Byte* base,size_t available,uintptr_t address,const char*& reason,bool kilnEquipment){
 reason="PE";
 if(available!=build::imageSize||get<WORD>(base)!=IMAGE_DOS_SIGNATURE)return false;
 DWORD pe=get<DWORD>(base+60);
 if(pe>4096)return false;
 auto headers=get<IMAGE_NT_HEADERS64>(base+pe);
 if(headers.Signature!=IMAGE_NT_SIGNATURE||headers.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64||
    headers.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC||headers.FileHeader.TimeDateStamp!=build::stamp||
    headers.OptionalHeader.SizeOfImage!=available||(headers.OptionalHeader.ImageBase!=0x140000000ull && headers.OptionalHeader.ImageBase!=address))return false;
 for(auto& c:build::sites){
  reason=c.name;
  if(base[c.at]!=0xe8||int64_t(c.at)+5+get<int>(base+c.at+1)!=c.fn)return false;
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
  for(auto h=expected;*h;h+=2)if(*p++!=16*digit(h[0])+digit(h[1]))return false;
 }
 reason="ok";return true;
}

// The opcode is unchanged. Each individual rel32 operand stays inside one cache line.
// All call sites have an original callable entry, including during rollback.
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

bool Links::intact(bool turn)const{
 if(!image||!page)return false;
 for(size_t i=0;i<count;++i){
  if(!turn&&i>=10&&i<14)continue;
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
bool Links::install(Byte* base,const Handlers& handlers,const char*& reason,bool turn){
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
  if(!turn&&i>=10&&i<14)continue;
  reason=build::sites[i].name;
  if(!exchange(i,true)){
   if(!restore())reason="rollback conflict";
   return false;
  }
 }
 reason="ok";return true;
}
}

