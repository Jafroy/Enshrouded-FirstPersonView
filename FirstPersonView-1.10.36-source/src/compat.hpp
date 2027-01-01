#pragma once
#include "build.hpp"
#include "kiln_runtime.hpp"
#include <windows.h>
#include <filesystem>
#include <string>
#include <array>
namespace client {
using Byte=unsigned char;
// The owned-entry record must cover the entire unique, exact build evidence.
consteval size_t pivotEvidenceSize(){
 size_t bytes=0;
 for(const auto& item:build::evidence)if(item.at==build::sites[1].fn){
  const auto chars=std::char_traits<char>::length(item.hex);
  if(bytes||!chars||(chars%2))return 0;
  bytes=chars/2;
 }
 return bytes;
}
constexpr size_t pivotEntrySize=pivotEvidenceSize();
constexpr size_t pivotEntryPatchedBytes=7;
static_assert(pivotEntrySize>pivotEntryPatchedBytes);
using PivotEntry=std::array<Byte,pivotEntrySize>;
using Target=void(*)();
constexpr size_t count=15;
using Handlers=std::array<Target,count>;
std::string digest(const std::filesystem::path&);
bool verify(const Byte* base,size_t available,uintptr_t address,const char*& reason,bool kilnEquipment=false,unsigned kilnSystems=0,uintptr_t pivotTarget=0,const PivotEntry* ownPivotEntry=nullptr);
uintptr_t decodeGreeneyeRelay(const Byte* data,size_t length) noexcept;
uintptr_t knownPivotTarget(const Byte* base,size_t available,const fpv::kiln::MapPackage* confirmedGreeneye,bool hostedOnly);
struct Links {
 Byte *image=nullptr,*page=nullptr;
 std::array<bool,count> changed{};
 bool install(Byte* base,const Handlers&,const char*& reason,bool turn=true,bool skipPivot=false);
 bool restore();
 bool intact(bool turn,bool skipPivot=false)const;
 private:
 bool exchange(size_t index,bool attach);
};
}

