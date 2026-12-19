#pragma once
#include "compat.hpp"
#include <atomic>
namespace client {
// Only fields verified in the RenderInstanceData descriptor are interpreted.
struct alignas(16) RenderData {
 Byte packed[44];
 uint32_t flags;
 float dissolve[4];
 uint32_t edge,clip;
 Byte blend[36];
 uint32_t skin,decals,wetness,model,groups;
};
static_assert(sizeof(RenderData)==128&&offsetof(RenderData,flags)==44&&offsetof(RenderData,dissolve)==48&&
 offsetof(RenderData,clip)==68&&offsetof(RenderData,skin)==108&&offsetof(RenderData,model)==120&&offsetof(RenderData,groups)==124);
using Upload=bool(*)(void*,unsigned,Byte,const RenderData*);
struct HeadSet {
 uintptr_t manager{},component{};
 unsigned epoch{};
 ULONGLONG time{};
 std::array<unsigned,7> ids{};
};
struct HeadShadow {
 static constexpr unsigned mask=0x803fu;
 void publish(const HeadSet& next){
  uint64_t bits=0;
  for(unsigned id:next.ids)if(id)bits|=1ull<<(id&63);
  AcquireSRWLockExclusive(&lock);
  set=next;
  filter.store(bits,std::memory_order_release);
  ReleaseSRWLockExclusive(&lock);
 }
 bool candidate(unsigned index)const{
  return (filter.load(std::memory_order_acquire)&(1ull<<(index&63)))!=0;
 }
 bool lookup(unsigned index,HeadSet& out,Byte& serial){
  AcquireSRWLockShared(&lock);
  out=set;
  ReleaseSRWLockShared(&lock);
  for(unsigned id:out.ids)if(id&&(id&0xffffffu)==index){
   serial=Byte(id>>24);
   return true;
  }
  return false;
 }
private:
 SRWLOCK lock=SRWLOCK_INIT;
 HeadSet set{};
 std::atomic<uint64_t> filter{};
};
bool submitHead(Byte* stack,void* queue,unsigned index,Byte dirty,const RenderData* data);
}
