#pragma once
#include "body_turn.hpp"
#include "head_shadow.hpp"
#include <atomic>
#include <chrono>
namespace client {
// The camera and animation jobs may see different component buffers.
struct Stance {
 using IdFn=uint32_t*(*)(void*,uint32_t*);
 IdFn entityId{};
 std::atomic<uint32_t> player{};
 void bind(uint32_t id){
  if(id&&player==id)return;
  AcquireSRWLockExclusive(&lock);
  player=id;validUntil=0;actionUntil=0;
  ReleaseSRWLockExclusive(&lock);
 }
 void observe(uint32_t id,bool active,ULONGLONG now){
  AcquireSRWLockExclusive(&lock);
  if(id&&player==id){
   validUntil=active?now+250:0;
  }
  ReleaseSRWLockExclusive(&lock);
 }
 bool current(ULONGLONG now)const{return now<validUntil.load();}
 bool sample(fpv::Id request,ULONGLONG now){
  if(!fpv::standing(request)){actionUntil=0;return false;}
  if(request>=0x0c&&request<=0x0f)actionUntil=now+220;
  return current(now)||now<actionUntil.load();
 }
private:
 SRWLOCK lock=SRWLOCK_INIT;
 std::atomic<ULONGLONG> validUntil{},actionUntil{};
};
struct BodyTurn {
 using Access=fpv::Transform*(*)(void**);
 Access access{};
 // One pending water correction is sufficient for the next camera frame.
 std::atomic<bool> turned{},faulted{};
 std::atomic_flag busy{};
 fpv::TurnMotor motor;
 void publish(fpv::TurnView sample){
  AcquireSRWLockExclusive(&lock);
  view=sample;
  ReleaseSRWLockExclusive(&lock);
 }
 fpv::TurnView snapshot()const{
  AcquireSRWLockShared(&lock);
  auto copy=view;
  ReleaseSRWLockShared(&lock);
  return copy;
 }
private:
 mutable SRWLOCK lock=SRWLOCK_INIT;
 fpv::TurnView view{};
};
struct Session {
 Settings config;
 Stance stance;
 BodyTurn body;
 HeadShadow shadow;
 Handlers native{};
 std::atomic<bool> live{},on{},reset{},panelOpen{},altarMode{};
 std::atomic<unsigned> altarHits{};
 std::atomic<Byte*> owner{},hide{};
 std::atomic<unsigned> generation{},requested{255},observed{255};
 std::atomic<int> width{},height{};
 std::atomic<ULONGLONG> recent{};
 std::atomic_flag sampling{};
 fpv::Switch key;
 ULONGLONG lastInput=0;
 void stop(){
  live=false;on=false;reset=true;owner=nullptr;hide=nullptr;++generation;
  stance.bind(0);body.turned=false;
  body.publish({});shadow.publish({});
 }
 bool current()const{return live&&on&&owner&&recent.load()&&GetTickCount64()-recent.load()<300;}
};
inline Session game;
Handlers callbacks();
using PoseNext=bool(*)(void*,void**,unsigned);
extern void* poseContinuation;
extern uintptr_t poseCaller;
extern std::atomic<unsigned> poseHits;
bool hostedPose(void*,void**,unsigned);
extern void* pivotContinuation; extern uintptr_t pivotCaller; extern std::atomic<unsigned> pivotHits,pivotMisses; void foreignPivot(fpv::Transform*,Byte*);
}


