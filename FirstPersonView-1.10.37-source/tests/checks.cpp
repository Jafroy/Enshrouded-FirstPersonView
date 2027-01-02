#include "session.hpp"
#include "framework.hpp"
#include <iostream>
#include <fstream>
#include <intrin.h>
#include <vector>
#include <algorithm>
#include <stdexcept>
using namespace fpv;
using namespace client;
#define CHECK(v) do{if(!(v))throw std::runtime_error(#v);}while(0)
#include "stair_cases.hpp"
#include "steep_cases.hpp"
#include "stability_cases.hpp"
#include "adjustable_ascent_cases.hpp"
static void cameraTests(){
 Settings s;
 for(int i=0;i<256;i++){
  int want=i==17?35:((i>=4&&i<=16)||i==23||i==24||i==36)?34:i;
  CHECK(route(Id(i))==want);
 }
 Switch k;
 CHECK(!k.sample(true,true));CHECK(!k.sample(false,true));CHECK(k.sample(true,true));
 CHECK(k.sample(true,true));CHECK(k.sample(false,true));CHECK(k.sample(true,false));
 CHECK(k.sample(false,true));CHECK(!k.sample(true,true));
 Rect r=pin({10,10,50,50},900,1000,800,600);
 CHECK(r.x==750 && r.y==550 && r.w==50 && r.h==50);
 Transform root{0,0,0,{0,0,0,1}},raw{0,int64_t(scale*1.6),0,{0,0,0,1}},cam{};
 for(int fps:{30,60,144}){
  Motion m;
  for(int i=0;i<fps*600;i++){
   cam=raw;CHECK(m.compose(s,34,4,1./fps,root,cam));
  }
  CHECK(std::abs(cam.pos().y-1.65)<1e-6&&std::abs(cam.pos().z-.2)<1e-6);
  for(auto id:{17,4,23,24,23,4}){
   auto before=cam.pos();
   for(int i=0;i<fps*3;i++){
    cam=raw;CHECK(m.compose(s,route(Id(id)),Id(id),1./fps,root,cam));
    CHECK((cam.pos()-before).length()<=6./fps+1e-6);before=cam.pos();
   }
   CHECK(std::abs(cam.pos().y-(id==17?1.25:id==23?1.57:id==24?.87:1.65))<1e-5);
  }
  for(int i=1;i<=fps;i++){
   root.z=raw.z=int64_t(scale*8*i/fps);cam=raw;CHECK(m.compose(s,34,7,1./fps,root,cam));
  }
  CHECK(cam.q.x>.01 && cam.pos().z>8.1);root.z=raw.z=0;
  cam=raw;cam.q.w=0;CHECK(!m.compose(s,34,4,.02,root,cam));
  cam=raw;CHECK(!m.compose(s,22,22,.02,root,cam));
 }
 std::cout<<"OK camera: 256 IDs, input, 10 min x 3 rates, crouch/run/water, HUD, rotation gates\n";
}
static void reverseCameraTests(){
 for(int hz:{30,60,75,144})for(bool stabilize:{false,true}){
  Settings cfg;cfg.turn=true;cfg.vertical=stabilize;
  Motion motion,baseline;
  const Rotation idle{0,0,0,1};
  const Rotation aim=worldYaw(idle,63).down(65);
  const Vec look=aim.heading(),side{look.z,0,-look.x};
  Vec p{},prior{};
  double peak=0;
  auto frame=[&](Id id,Vec velocity,bool local=true){
   p=p+velocity*(1./hz);
   Transform actor{int64_t(p.x*scale),int64_t(p.y*scale),int64_t(p.z*scale),worldYaw(idle,243)};
   Transform cam=actor;cam.q=aim;cam.y+=int64_t(1.75*scale);
   auto zero=cfg;zero.backWalk=zero.backRun=zero.backDrop=0;
   auto ref=cam;
   const Vec visual=local?look:Vec{};
   CHECK(motion.compose(cfg,route(id),id,1./hz,actor,cam,false,false,visual));
   CHECK(baseline.compose(zero,route(id),id,1./hz,actor,ref,false,false,visual));
   CHECK(!memcmp(&cam.q,&ref.q,sizeof cam.q));
   const Vec delta=cam.pos()-ref.pos();
   CHECK(std::abs(delta.dot(side))<1e-6);
   peak=std::max(peak,(delta-prior).length());prior=delta;
   return delta;
  };
  auto settle=[&](Id id,Vec v,double forward,double down,bool local=true){
   Vec d{};
   for(int i=0;i<2*hz;++i)d=frame(id,v,local);
   CHECK(std::abs(d.dot(look)-forward)<1e-6&&std::abs(d.y+down)<1e-6);
  };
  settle(4,{},0,0);
  settle(4,look*(-3.),.05,0);
  settle(7,look*(-8.)+Vec{0,2.7,0},.10,.03);
  // Simulation steps can repeat between camera frames on a slope.
  for(int i=0;i<hz;++i){
   const Vec d=frame(7,i%3==0?look*(-24.)+Vec{0,7.,0}:Vec{});
   CHECK(std::abs(d.dot(look)-.10)<1e-5&&std::abs(d.y+.03)<1e-5);
  }
  settle(7,(look*(-1.)+side)*5.,.10,.03);
  settle(4,look*(-3.),.05,0);
  settle(4,{},0,0);
  settle(7,look*8.,0,0);
  settle(4,side*3.,0,0);
  settle(4,look*(-3.),0,0,false);
  for(Id id:std::array<Id,6>{0x11,0x17,0x18,0x0c,0x10,6})settle(id,look*(-3.),0,0);
  cfg.turn=false;settle(7,look*(-8.),0,0);
  cfg.turn=true;cfg.backRun=.07;cfg.backDrop=.02;
  settle(7,look*(-8.),.07,.02);
  CHECK(peak<1.4/hz);
  CHECK(std::lround(1000*motion.reverseForward)==70&&std::lround(1000*motion.reverseDown)==20);
  p.z+=10;
  CHECK(frame(7,{}).length()<1e-6);
 }
 std::cout<<"OK reverse walk/run: +50/0, +100/-30 mm, diagonal, slope, pitch, transitions, reset and exclusions\n";
}
static void terrainTests(){
 Settings s;s.height=-.05;
 for(int hz:{30,60,144}){
  Motion m;
  double y=0,z=0;
  Vec prev{};
  auto sample=[&](Id id,double dy,double dz,double nativeY){
   y+=dy;z+=dz;
   Transform root{0,int64_t(scale*y),int64_t(scale*z),{0,0,0,1}};
   Transform cam=root;cam.y+=int64_t(scale*nativeY);cam.z-=int64_t(.12*scale);
   CHECK(m.compose(s,route(id),id,1./hz,root,cam));
   return cam.pos()-root.pos();
  };
  double peak=0;
  for(int i=0;i<5*hz;i++){
   // Alternate around the previous 2.5 m/s threshold with noisy engine heights.
   Vec p=sample(7,(i%2?2.2:2.8)/hz,8./hz,i%2?1.638:1.752);
   if(i>2*hz)peak=std::max(peak,std::abs(p.y-prev.y));
   prev=p;
  }
  std::cout<<"Slope "<<hz<<" Hz peak relative step (mm): "<<peak*1000<<"\n";
  CHECK(peak<.012);
  for(int i=0;i<3*hz;i++)prev=sample(4,0,0,1.75);
  for(int id:{23,24,23,4}){
   for(int i=0;i<3*hz;i++){
    Vec p=sample(Id(id),0,id==4?0:3./hz,i%2?1.71:1.75);
    CHECK((p-prev).length()<6./hz+.001);
    prev=p;
   }
   CHECK(std::abs(prev.y-(id==23?1.62:id==24?.92:1.70))<.001);
   if(id!=4)CHECK(std::abs(prev.z-(id==23?1.05:1.15))<.001);
  }
  for(int i=0;i<hz*2;i++)prev=sample(24,-1./hz,3./hz,1.75);
  CHECK(prev.y<.7&&prev.z>1.);
  for(int i=0;i<hz*2;i++)prev=sample(24,1./hz,3./hz,1.75);
  CHECK(prev.y>1.1&&prev.z>1.);
  // Looking backwards must not move the swimmer's torso anchor behind the feet.
  Transform base{0,0,0,{0,0,0,1}},reverse{0,int64_t(scale*1.75),0,{0,1,0,0}};
  Motion turned;
  CHECK(turned.compose(s,34,24,1./hz,base,reverse));
  CHECK(std::abs(reverse.pos().z-.75)<1e-5&&std::abs(reverse.pos().y-.92)<1e-5);
  CHECK(reverse.q.y==1&&reverse.q.w==0);
 }
 std::cout<<"OK slopes, surface, dive, depth changes, return to land\n";
}
static void eyeTests(){
 Settings s;
 Motion m;
 const Transform root{0,0,0,{0,0,0,1}};
 constexpr float h=.70710678118f;
 auto sample=[&](Rotation q,double height=1.75,Id profile=34){
  Transform cam{0,int64_t(scale*height),0,q};
  CHECK(m.compose(s,profile,profile==35?17:4,1./60,root,cam));
  return cam.pos();
 };
 // On a turn the eye offset must rotate with the camera immediately.
 auto check=[&](Rotation q,Vec expected){
  CHECK((sample(q)-expected).length()<1e-5);
 };
 check({0,0,0,1},{0,1.65,.20});
 check({0,1,0,0},{0,1.65,-.20});
 check({0,h,0,h},{.20,1.65,0});
 check({0,-h,0,h},{-.20,1.65,0});
 check({h,0,0,h},{0,1.65,.20});
 check({-h,0,0,h},{0,1.65,.20});
 check({.5f,.5f,-.5f,.5f},{.20,1.65,0});
 s.forward=.20;s.height=-.05;
 check({0,0,0,1},{0,1.70,-.20});
 s.forward=0;s.height=0;
 check({0,0,0,1},{0,1.75,0});
 s.lower=.45;
 Vec p{};
 for(int i=0;i<240;i++)p=sample({0,0,0,1},1.30,35);
 CHECK(std::abs(p.y-1.25)<1e-5);
 for(int i=0;i<240;i++)p=sample({0,0,0,1});
 CHECK(std::abs(p.y-1.75)<1e-5);
 std::cout<<"OK eye position: first frame, 180 turn, yaw, vertical pitch, height calibration, crouch recovery\n";
}
static void crouchTests(){
 Settings cfg;
 cfg.height=-.05;cfg.lower=.45;cfg.ease=.1;cfg.lean=.2;cfg.walk=.15;cfg.limit=.35;
 for(int hz:{30,60,144})for(bool stabilize:{false,true})for(double raw:{1.,1.3,1.75}){
  cfg.vertical=stabilize;
  auto old=cfg;old.crouchTrim=0;
  Motion a,b;
  Transform root{0,0,0,{0,0,0,1}};
  for(int mode:{4,17,17,4,17,23,24,4}){
   const Id id=Id(mode);
   Transform before{},after{};
   for(int i=0;i<3*hz;++i){
    root.z+=int64_t(scale/hz);
    before=after=root;
    before.y+=int64_t(scale*(id==17?raw:1.75));after.y=before.y;
    CHECK(a.compose(old,route(id),id,1./hz,root,before));
    CHECK(b.compose(cfg,route(id),id,1./hz,root,after));
    CHECK(before.x==after.x&&before.z==after.z&&before.q.x==after.q.x);
    CHECK(std::abs(after.pos().y-before.pos().y+.05*b.crouch*(1-b.wet))<1e-8);
   }
   CHECK(std::abs(after.pos().y-before.pos().y+(id==17?.05:0.))<1e-6);
   if(id==17&&stabilize&&raw==1.)CHECK(std::abs(after.pos().y-1.20)<1e-6);
  }
 }
 std::cout<<"OK crouch: 1.25 -> 1.20 m, exact -50 mm with and without stabilization, recovery and water\n";
}
static void stanceTests(){
 Settings s;
 s.height=-.05;
 const Transform root{0,0,0,{0,0,0,1}};
 for(int hz:{30,60,144}){
  Motion motion;
  auto frame=[&](bool active,Id request=4,double raw=1.75){
   Transform view{0,int64_t(scale*raw),0,{0,0,0,1}};
   CHECK(motion.compose(s,route(request),request,1./hz,root,view,active));
   return view.pos().y;
  };
  double y=frame(false);
  CHECK(std::abs(y-1.70)<1e-6);
  for(int i=0;i<hz*4;i++){
   double next=frame(true);
   CHECK(next<=y+1e-8&&next>=1.60-1e-8&&y-next<.04);
   y=next;
  }
  CHECK(std::abs(y-1.60)<1e-6);
  for(int i=0;i<hz*3;i++){
   double next=frame(false);
   CHECK(next>=y-1e-8&&next<=1.70+1e-8&&next-y<.04);
   y=next;
  }
  CHECK(std::abs(y-1.70)<1e-6);
  for(auto id:{4,5,6,7,8,9,10,11,12,13,14,15,16,17,23,24,34,36}){
   motion={};
   for(int i=0;i<hz*3;i++)y=frame(true,Id(id),id==17?1.40:1.65);
   const bool combatProfile=id>=4&&id<=16&&id!=6&&id!=7&&id!=9&&id!=11;
   CHECK(std::abs(y-(id==17?1.30:id==23?1.62:id==24?.92:combatProfile?1.60:1.70))<1e-6);
  }
  s.attackDrop=0;
  for(int i=0;i<hz;i++)y=frame(true);
  CHECK(std::abs(y-1.70)<1e-6);
  s.attackDrop=.10;
 }
 Stance stance;
 stance.bind(101);
 stance.observe(202,true,400);
 CHECK(!stance.current(400));
 stance.observe(101,true,420);
 CHECK(stance.current(421)&&!stance.current(670));
 stance.observe(101,true,700);
 stance.bind(202);
 CHECK(!stance.current(711));
 CHECK(stance.sample(12,800)&&stance.sample(4,1019)&&!stance.sample(4,1020));
 CHECK(stance.sample(12,1100)&&!stance.sample(23,1101)&&!stance.sample(4,1102));
 std::cout<<"OK combat: drop, recovery, native lowering, crouch, water, sprint, building, disabled, stale and foreign actor\n";
}
static void angleTests(){
 Settings s;s.height=-.05;
 for(int hz:{30,60,144}){
  Motion m;
  constexpr float h=.70710678118f;
  Transform root{0,0,0,{0,0,0,1}};
  auto aim=[&](double angle,Id request=12,bool combat=true){
   auto q=root.q.down(angle);
   Transform camera{0,int64_t(scale*1.75),0,q};
   CHECK(m.compose(s,route(request),request,1./hz,root,camera,combat));
   CHECK(std::abs(camera.q.x-q.x)<1e-5&&std::abs(camera.q.y-q.y)<1e-5);
   return camera.pos();
  };
  auto settle=[&](double angle,Id request=12,bool combat=true){
   Vec eye{};
   for(int i=0;i<hz*3;i++)eye=aim(angle,request,combat);
   return eye;
  };
  CHECK((settle(0)-Vec{0,1.60,.20}).length()<1e-5);
  CHECK((settle(-45)-Vec{0,1.60,.20}).length()<1e-5);
  CHECK((settle(30)-Vec{0,1.49,.275}).length()<1e-5);
  CHECK((settle(90)-Vec{0,1.38,.35}).length()<1e-5);
  CHECK((settle(90,4,false)-Vec{0,1.70,.20}).length()<1e-5);
  root.q={0,h,0,h};
  CHECK((settle(90)-Vec{.35,1.38,0}).length()<1e-5);
  s.lookDrop=0;s.lookReach=0;
  CHECK((settle(90)-Vec{.20,1.60,0}).length()<1e-5);
  s.lookDrop=.22;s.lookReach=.15;
  s.swimSide=.12;s.diveSide=-.07;
  CHECK((settle(70,23,false)-Vec{.37,1.62,-.12}).length()<1e-5);
  CHECK((settle(70,24,false)-Vec{1.15,.92,.07}).length()<1e-5);
  CHECK((settle(0,4,false)-Vec{.20,1.70,0}).length()<1e-5);
 }
 std::cout<<"OK combat pitch, yaw, independent water side offsets and recovery at 30/60/144 Hz\n";
}
static void configTests(){
 const auto f=std::filesystem::path("test-settings.json");
 std::ofstream(f)<<R"({"mods":{"FirstPersonView":{"toggle_key":"F10","eye_height_offset":0.4,"attack_camera_lowering_m":0.12,"hide_head":false,"swim_camera_forward_m":0.55,"dive_camera_lowering_m":0.63}}})";
 auto c=readSettings(f);
 CHECK(c.vk==121&&c.head&&c.height==.4&&c.turn&&c.hud&&c.attackDrop==.12);
 CHECK(c.swimReach==.55&&c.diveDrop==.63);
 std::ofstream(f)<<R"({"mods":{"FirstPersonView":{"stamina_hud_pin_left_enabled":false,"body_turn_to_camera_enabled":false}}})";
 auto disabled=readSettings(f);
 CHECK(!disabled.turn&&!disabled.hud);
 CHECK(c.backWalk==.05&&c.backRun==.1&&c.backDrop==.03);
 std::ofstream(f)<<R"({"mods":{"FirstPersonView":{"backward_walk_forward_m":0.07,"backward_run_forward_m":0.15,"backward_run_lowering_m":0}}})";
 auto offsets=readSettings(f);
 std::ofstream(f)<<R"({"mods":{"FirstPersonView":{"diagnostics_enabled":true,"diagnostics_camera":true,"log_level":"TRACE","toggle_key":"F10"}}})";
 CHECK(readSettings(f).vk==121);
 CHECK(offsets.backWalk==.07&&offsets.backRun==.15&&offsets.backDrop==0);
 for(auto bad:{" ","[]","{",R"({"mods":{"FirstPersonView":{"hide_head":2}}})",R"({"mods":{"FirstPersonView":{"sprint_speed_start_mps":9}}})",R"({"mods":{"FirstPersonView":{"eye_height_offset":50}}})"}){
  std::ofstream(f)<<bad;bool caught=false;
  try{readSettings(f);}catch(...){caught=true;}CHECK(caught);
 }
 std::filesystem::remove(f);
 CHECK(readSettings(f).key=="INSERT");
 std::cout<<"OK settings: missing, aliases, JSON, types, ranges and thresholds\n";
}
static Id seen=0;
static void selectStub(Byte*,unsigned,unsigned,Byte* request){seen=request[32];}
static void publishStub(Byte* state,Byte* request){state[0x1460]=request[32];}
static void pivotStub(Transform* out,Byte* state){
 float distance;memcpy(&distance,state+0x14a4,4);
 CHECK(distance==0);
 *out={0,int64_t(scale*1.75),0,{0,0,0,1}};
}
static bool advanceStub(void*,void**,unsigned){return false;}
static unsigned advances=0;
static bool stanceStub(void*,void** row,unsigned bytes){
 ++advances;
 if(bytes==0x180)row[29]=nullptr;
 return true;
}
static unsigned maskObserved,initialMask;
static void slotsStub(void*,unsigned* mask,unsigned*,void*){*mask=initialMask;}
static void entityStub(Byte*){
 auto render=reinterpret_cast<decltype(&slotsStub)>(callbacks()[6]);
 render(nullptr,&maskObserved,nullptr,nullptr);
}
static RenderData received;
static unsigned sends;
static bool sendStub(void*,unsigned,Byte dirty,const RenderData* data){
 ++sends;received=*data;return dirty==1;
}
static void headTests(){
 Byte args[104]{},owner{},local[2]{},foreign[2]{};
 Byte context[0xa8]{},manager[0x950]{},models[0x308]{},versions[16]{},instances[16*0x1b0]{},model[128]{},queue{};
 alignas(16) Byte stack[0x200]{};
 auto write=[](Byte* to,auto value){memcpy(to,&value,sizeof value);};
 write(args+0x58,models);write(args+0x60,context);write(context+0xa0,manager);
 write(manager+0x1c8,versions);write(manager+0x1b0,instances);write(manager+0x948,&queue);
 write(stack+0x1c0,manager);write(stack+0x110,model);
 write(models,0x31000003u);write(models+4,0x31000004u);write(models+60,0x31000005u);
 write(models+0x300,0x1803fu);write(models+0x304,0x1803fu);
 for(int i:{3,4,5}){versions[i]=0x31;write(instances+0x1b0*i+0x108,model);}
 auto data=new(stack+0x50) RenderData{};
 data->model=123;data->skin=42;data->flags=0xf00;data->clip=255;data->dissolve[1]=1;
 initialMask=0x10002;
 game.native[5]=Target(entityStub);game.native[6]=Target(slotsStub);game.native[14]=Target(sendStub);
 auto render=reinterpret_cast<decltype(&entityStub)>(callbacks()[5]);
 game.config.head=false;game.live=true;game.on=true;game.owner=&owner;game.hide=local;
 game.recent=GetTickCount64();
 auto sample=[&](Byte* p){write(args+0x50,p);render(args);return maskObserved;};
 CHECK(sample(local)==0x1803f&&sample(foreign)==initialMask);
 auto send=[&](unsigned index,bool apply,Byte dirty=1){
  auto before=*data,expected=before;
  if(apply){expected.flags|=1;expected.groups=UINT32_MAX;expected.dissolve[1]=0;}
  auto n=sends;
  CHECK(submitHead(stack,&queue,index,dirty,data)==bool(dirty));
  CHECK(sends==n+1&&!memcmp(&before,data,sizeof before)&&!memcmp(&received,&expected,sizeof expected));
 };
 send(3,true);send(4,false);send(5,true);send(67,false);send(3,true,0);
 versions[3]++;send(3,false);versions[3]--;
 write(stack+0x1c0,context);send(3,false);write(stack+0x1c0,manager);
 game.hide=foreign;send(3,false);game.hide=local;
 model[0x15]=1;send(3,false);
 Byte pages[128]{},bindings[2*0x98]{};
 write(manager+0x3c0,pages);write(manager+0x3c8,uint64_t(2));
 write(manager+0x3e8,uint64_t(8));write(manager+0x3f8,uint64_t(255));
 write(pages+64+8,bindings);write(pages+64+16,uint64_t(2));
 write(instances+0x1b0*3+0x130,0x12340101u);
 send(3,false); // stale generation
 write(bindings+0x98,0x80001234u);send(3,true);
 bindings[0x98+0x90]=2;send(3,false);
 bindings[0x98+0x90]=1;send(3,true);
 write(pages+64+16,uint64_t(1));send(3,false);
 model[0x15]=0;
 data->skin=0;send(3,false);data->skin=42;
 data->groups=1;send(3,false);data->groups=0;
 data->flags|=1;send(3,false);data->flags&=~1u;
 data->clip=7;data->dissolve[3]=1;send(3,false);data->clip=255;
 ++game.generation;send(3,false);sample(local);send(3,true);
 local[1]=1;sample(local);send(3,false);local[1]=0;
 write(models+40,0x31000003u);sample(local);send(3,false);send(5,true);
 game.on=false;CHECK(sample(local)==initialMask);send(5,false);
 game.config.head=true;game.stop();CHECK(!game.shadow.candidate(5));
 std::cout<<"OK local shadow upload, native masks, shared slots, handle reuse, transitions and original data intact\n";
}
static void pipeline(){
 Byte buffer[0x1500]{},request[0x118]{},unrelated[0x118]{};
 game.live=true;game.config.vk=0;
 game.native[0]=Target(selectStub);game.native[8]=Target(publishStub);
 game.native[1]=Target(pivotStub);game.native[2]=Target(advanceStub);
 auto cb=callbacks();
 auto select=reinterpret_cast<decltype(&selectStub)>(cb[0]);
 auto commit=reinterpret_cast<decltype(&publishStub)>(cb[8]);
 auto pivot=reinterpret_cast<decltype(&pivotStub)>(cb[1]);
 auto advance=reinterpret_cast<decltype(&advanceStub)>(cb[2]);
 Transform root{0,0,0,{0,0,0,1}},out{};
 void* row[10]={nullptr,nullptr,&root,nullptr,nullptr,buffer,&out};
 for(bool enable:{false,true,false}){
  game.key.on=enable;game.lastInput=GetTickCount64();
  for(Id id:std::array<Id,9>{4,17,23,24,22,25,26,36,4}){
   request[32]=id;
   select(buffer,1,1,request);
   CHECK(request[32]==id && seen==(enable?route(id):id));
   commit(buffer,request);
   CHECK(buffer[0x1460]==seen && request[32]==id);
   if(enable&&eyes(seen)){
    pivot(&out,buffer);advance(nullptr,row,80);
    const auto once=out;
    advance(nullptr,row,80);
    CHECK(game.observed==seen&&game.current()&&out.z>0&&!memcmp(&out,&once,sizeof out));
    if(id==4)CHECK(std::lround(1000*out.pos().z)==200);
   }
  }
 }
 // A proven local pivot must never leave a reusable pairing after a
 // generation transition or an unproven foreign call with the same pointers.
 game.key.on=true;request[32]=4;select(buffer,1,1,request);commit(buffer,request);
 CHECK(game.on&&eyes(buffer[0x1460]));
 pivot(&out,buffer);auto raw=out;++game.generation;advance(nullptr,row,80);CHECK(!memcmp(&out,&raw,sizeof out));
 pivot(&out,buffer);pivotContinuation=reinterpret_cast<void*>(&pivotStub);pivotCaller=1;
 auto misses=pivotMisses.load();foreignPivot(&out,buffer);CHECK(pivotMisses==misses+1);
 raw=out;advance(nullptr,row,80);CHECK(!memcmp(&out,&raw,sizeof out));pivotContinuation=nullptr;pivotCaller=0;
 std::cout<<"OK foreign unproven call and generation transition discard frame pairing\n";
 game.key.on=true;request[32]=unrelated[32]=4;
 select(buffer,1,1,request);commit(buffer,unrelated);CHECK(buffer[0x1460]==4);
 game.native[9]=Target(stanceStub);
 auto stance=reinterpret_cast<decltype(&stanceStub)>(cb[9]);
 Byte locomotion[0x70]{};
 uint32_t local=101;
 game.stance.entityId=[](void* q,uint32_t* id){*id=*static_cast<uint32_t*>(q);return id;};
 memcpy(request+0x28,&local,sizeof local);
 select(buffer,1,1,request);commit(buffer,request);
 void* actors[48]{};
 auto animate=[&](uint32_t who,Byte value,unsigned bytes=0x180){
  actors[29]=locomotion;
  locomotion[0x6c]=value;
  unsigned before=advances;
  CHECK(stance(&who,actors,bytes)&&advances==before+1);
  CHECK(locomotion[0x6c]==value);
 };
 animate(202,1);
 animate(local,1,0x50);
 CHECK(!game.stance.current(GetTickCount64()));
 animate(local,2);
 CHECK(!game.stance.current(GetTickCount64()));
 animate(local,1);
 CHECK(game.stance.current(GetTickCount64()));
 pivot(&out,buffer);advance(nullptr,row,80);
 animate(202,0);
 CHECK(game.stance.current(GetTickCount64()));
 animate(local,0);
 pivot(&out,buffer);advance(nullptr,row,80);
 CHECK(!game.stance.current(GetTickCount64()));
 animate(local,1);
 pivot(&out,buffer);advance(nullptr,row,80);
 CHECK(game.stance.current(GetTickCount64()));
 game.config.height=-.05;
 for(int mode:{0,1,0,2,0}){
  auto deadline=GetTickCount64()+3500;
  const int expected=mode?1600:1700;
  request[32]=mode==2?12:4;
  do{
   Sleep(12);
   game.lastInput=GetTickCount64();
   select(buffer,1,1,request);commit(buffer,request);
   // Profile 12 must work even when no animation row matches.
   animate(mode==2?202:local,Byte(mode==1));
   pivot(&out,buffer);advance(nullptr,row,80);
   CHECK(GetTickCount64()<deadline);
  }while(std::lround(out.pos().y*1000)!=expected);
  CHECK(std::abs(out.pos().y-expected/1000.)<.00051);
 }
 std::cout<<"OK entity ID and separate profile 12 without matching rows: 1700 -> 1600 -> 1700 mm each\n";
 game.stop();
 CHECK(!game.stance.current(GetTickCount64()));
 std::cout<<"OK selector -> commit -> transform -> pose, single correction, request restoration, mismatched request\n";
}
static void motorTests(){
 Settings cfg;
 CHECK(cfg.turn&&cfg.hud);
 cfg.threshold=90;cfg.rate=400;
 const Transform idle{0,0,0,{0,0,0,1}};
 for(int hz:{30,60,144})for(int sign:{-1,1}){
  Transform pose=idle;
  TurnMotor motor;
  cfg.turn=true;
  TurnView view{17,1,4,pose,worldYaw(idle.q,89.*sign).heading(),0};
  auto tick=[&]{
   view.time+=1./hz;view.root=pose;
   const Vec previous=motor.expected;
   const bool same=motor.entity==view.entity&&turnProfile(view.profile)&&cfg.turn;
   double step=motor.step(cfg,view,pose,view.time);
   // Speed limits apply to visual motion, even if the input pose is reversed.
   if(same)CHECK(std::abs(yawGap(previous,motor.expected))<=cfg.rate/hz+1e-6);
   pose.q=worldYaw(pose.q,step);
   CHECK(pose.q.valid());
   return step;
  };
  CHECK(tick()==0&&tick()==0);
  view.look=worldYaw(idle.q,179.*sign).heading();
  CHECK(tick()*sign>0);
  for(int i=0;i<2*hz;++i)CHECK(tick()*sign>=0);
  CHECK(std::abs(yawGap(pose.q.heading(),view.look))<.36);
  CHECK(!motor.active);
  view.look=idle.q.heading();CHECK(tick()*sign<0);
  view.profile=0x16;CHECK(tick()==0&&!motor.active);
  view.profile=0x11;CHECK(tick()==0&&std::abs(yawGap(motor.expected,view.look))<.001);
  pose.q=worldYaw(pose.q,10);view.root=pose;view.time+=1./hz;
  pose.q=worldYaw(pose.q,motor.step(cfg,view,pose,view.time));CHECK(std::abs(yawGap(pose.q.heading(),view.look))<.001);
  view.entity=23;CHECK(tick()==0);
  cfg.turn=false;CHECK(tick()==0);
  cfg.turn=true;CHECK(motor.step(cfg,view,pose,view.time+.3)==0);
  for(Id profile:std::array<Id,8>{5,6,8,12,22,25,26,36}){
   view.profile=profile;CHECK(tick()==0&&tick()==0);
  }
 }
 double gap=yawGap(worldYaw(idle.q,179).heading(),worldYaw(idle.q,-179).heading());
 CHECK(std::abs(gap-2)<.0001);
 std::cout<<"OK Body Turn: both signs, shortest arc, full follow, rate, native steering, glider pause/resume, disabled\n";
}
static void waterTurnTests(){
 Settings cfg;cfg.turn=true;cfg.threshold=45;cfg.rate=400;
 for(int hz:{30,60,144})for(int sign:{-1,1})for(int mode:{23,24}){
  cfg.swimSide=.07;cfg.diveSide=-.12;
  const Id id=Id(mode);
  const Rotation start=Rotation{0,0,0,1}.down(id==24?40.:5.);
  Transform root{0,0,0,start};
  TurnMotor motor;
  TurnView view{17,1,4,root,worldYaw(start,45.*sign).heading(),0};
  Motion motion;
  auto tick=[&]{
   view.root=root;view.time+=1./hz;
   const double step=motor.step(cfg,view,root,view.time);
   CHECK(std::abs(step)<=cfg.rate/hz+1e-6);
   root.q=worldYaw(root.q,step);
   CHECK(std::abs(root.q.downward()-start.downward())<1e-5);
   return step;
  };
  CHECK(tick()==0);
  view.profile=id;
  CHECK(tick()==0&&tick()==0);
  view.look=worldYaw(start,120.*sign).heading();
  const Rotation camera=worldYaw(start,120.*sign);
  const double reach=id==23?cfg.swimReach:cfg.diveReach;
  for(int i=-3*hz;i<hz;++i){
   const double step=i<0?0:tick();
   if(i==0)CHECK(step*sign>0);
   CHECK(step*sign>=0);
   root.z+=int64_t(2.*scale/hz);
   Transform cam=root;cam.q=camera;cam.y+=int64_t(scale*1.75);
   CHECK(motion.compose(cfg,34,id,1./hz,root,cam,false,step!=0));
   if(i>=0){
    Vec arm=(cam.pos()-root.pos()).flat()+camera.heading()*cfg.forward;
    const Vec forward=root.q.heading(),side{forward.z,0,-forward.x};
    CHECK((arm-forward*reach-side*(id==23?cfg.swimSide:cfg.diveSide)).length()<1e-5);
    CHECK(std::abs(cam.pos().y-(cfg.gap+cfg.height-(id==23?cfg.swimDrop:cfg.diveDrop)))<1e-6);
   }
  }
  CHECK(!motor.active&&std::abs(yawGap(root.q.heading(),view.look))<.25);
  view.look=start.heading();CHECK(tick()*sign<0);
  view.profile=id==23?24:23;CHECK(tick()*sign<0);
  root.q=worldYaw(root.q,30);
  CHECK(tick()==0&&!motor.active&&motor.speed==0);
  view.profile=4;CHECK(tick()==0&&!motor.active);
 }
 std::cout<<"OK water turns: threshold, horizontal follow, eye reach, pitch, transitions and native steering\n";
}
static void diveConflictTests(){
 Settings cfg;cfg.turn=true;cfg.threshold=45;cfg.rate=400;
 for(int hz:{30,60,75,144})for(int sign:{-1,1})for(double angle:{71.,135.,179.}){
  TurnMotor motor;
  Transform pose{0,0,0,Rotation{0,0,0,1}.down(84)};
  TurnView view{17,1,24,pose,pose.q.heading(24),0};
  CHECK(motor.step(cfg,view,pose,0)==0);
  unsigned starts=0;
  for(int i=0;i<2*hz;++i){
   const auto before=pose.q.heading(24);
   const double target=angle==179.&&i<5&&i%2?184.:angle;
   view.look=worldYaw(Rotation{0,0,0,1}.down(i%2?87.:93.),sign*target).heading(24);
   view.time+=1./hz;view.root=pose;
   // Locomotion repeatedly pulls the swimmer off course while pitch crosses vertical.
   for(int pass=0;pass<3;++pass){
    Transform native=pose;
    native.q=worldYaw(native.q.down(pass==1?-8.:4.),pass==1?7.:-10.);
    const bool active=motor.active;
    const auto speed=motor.speed;
    const double correction=motor.step(cfg,view,native,view.time+pass*.0001);
    CHECK(motor.stamp==view.time);
    if(!active&&motor.active)++starts;
    const Rotation result=worldYaw(native.q,correction);
    CHECK(std::abs(result.downward()-native.q.downward())<1e-5);
    if(pass)CHECK(motor.speed==speed&&std::abs(yawGap(pose.q.heading(24),result.heading(24)))<.001);
    pose.q=result;
   }
   const double turn=sign*yawGap(before,pose.q.heading(24));
   CHECK(turn>=-.001&&turn<=cfg.rate/hz+.001);
  }
  CHECK(starts==1&&!motor.active&&std::abs(yawGap(pose.q.heading(24),view.look))<.26);
  view.time+=1./hz;view.root=pose;
  view.look=worldYaw(pose.q,-90*sign).heading(24);
  CHECK(motor.step(cfg,view,pose,view.time)*sign<0);
 }
 std::cout<<"OK dive: opposing updates x3, 71/135/179 deg, one turn, no reversal, pitch across vertical, retarget\n";
}
static void repeatedTurnTests(){
 Settings cfg;cfg.turn=true;cfg.threshold=45;cfg.rate=400;
 const Transform idle{0,0,0,{0,0,0,1}};
 for(int hz:{30,60,75,144})for(int sign:{-1,1}){
  Transform pose=idle,last=idle;
  TurnMotor motor;
  TurnView view{17,1,4,pose,worldYaw(idle.q,45.*sign).heading(),0};
  CHECK(motor.step(cfg,view,pose,0)==0);
  view.time=1./hz;
  CHECK(motor.step(cfg,view,pose,view.time)==0);
  view.look=worldYaw(idle.q,90.*sign).heading();
  unsigned replays=0;
  double aligned=0,previousRate=0,peakRate=0;
  for(int i=1;i<=hz;++i){
   view.time+=1./hz;view.root=pose;
   view.profile=i%3?4:0x10;
   // Re-enter with a stale simulated pose on some new frames as well.
   auto source=(i%4==0&&motor.active)?last:pose;
   const auto before=pose;
   double amount=motor.step(cfg,view,source,view.time+.0001);
   pose.q=worldYaw(source.q,amount);
   CHECK(motor.stamp==view.time);
   double delta=yawGap(before.q.heading(),pose.q.heading())*sign;
   CHECK(delta>=-.0001&&delta<=cfg.rate/hz+.0001);
   const double rate=delta*hz;
   CHECK(rate-previousRate<=cfg.rate/.045/hz+.1);
   if(previousRate>cfg.rate*.75)CHECK(rate>=previousRate-cfg.rate/.070/hz-1.);
   if(rate<.01)CHECK(previousRate<cfg.rate*.5);
   peakRate=std::max(peakRate,rate);
   previousRate=rate;
   double gap=yawGap(pose.q.heading(),view.look)*sign;
   CHECK(gap>=-.001);
   const double speed=motor.speed;
   // A repeated update may see either the result or the pre-turn pose.
   CHECK(motor.step(cfg,view,pose,view.time+.0002)==0);
   double restore=motor.step(cfg,view,before,view.time+.0004);
   CHECK(motor.speed==speed);
   if(delta>.001){
    CHECK(std::abs(restore)>.001);
    CHECK(std::abs(yawGap(worldYaw(before.q,restore).heading(),pose.q.heading()))<.0001);
    ++replays;
   }
   if(!aligned&&gap<.25)aligned=i/double(hz);
   last=before;
  }
  CHECK(replays>=5&&aligned>0&&aligned<.34&&!motor.active&&peakRate>399.);
  if(sign==1)std::cout<<"90 deg with repeated poses at "<<hz<<" Hz: "<<aligned<<" s\n";
 }
 TurnMotor motor;
 Transform pose=idle;
 TurnView v{17,1,4,idle,worldYaw(idle.q,46).heading(),0};
 CHECK(motor.step(cfg,v,pose,0)==0);
 v.time=.016;
 CHECK(motor.step(cfg,v,pose,v.time)>0);
 pose.q=worldYaw(pose.q,-25);
 const auto speed=motor.speed;
 const double fix=motor.step(cfg,v,pose,.017);
 CHECK(fix>25&&motor.active);
 CHECK(motor.step(cfg,v,pose,.018)==fix&&motor.speed==speed);
 std::cout<<"OK 45 deg threshold, 46 deg start, replay, stale poses, stable visual heading\n";
}
static unsigned accesses=0,passed=0;
static Transform* writableStub(void** field){++accesses;return static_cast<Transform*>(*field);}
static bool rotationStub(void*,void**,unsigned){++passed;return true;}
struct TestPose {Transform root; Byte extension[16];};
static void drawStub(void* out,void*,void*,const TestPose* src){
 *static_cast<TestPose*>(out)=*src;
}
static void bodyPipeline(){
 struct Entry{uint32_t id,pad[3];};
 Entry list[3]={{9,{}},{17,{}},{33,{}}};
 struct Table{Byte pad[0x838];Entry* entries;uint64_t size;} table{{},list,3};
 struct Query{Table* table;uint32_t index;} query{&table,2};
 game.stance.entityId=[](void* q,uint32_t* out){
  auto& iter=*static_cast<Query*>(q);
  *out=iter.table->entries[iter.index-1].id;return out;
 };
 game.config.turn=true;game.config.threshold=45;game.config.rate=400;
 game.on=true;game.live=true;game.stance.bind(17);game.requested=4;game.observed=34;
 Byte owner{};game.owner=&owner;
 game.body.access=writableStub;
 game.native[10]=Target(rotationStub);
 auto cb=callbacks();
 auto advance=reinterpret_cast<decltype(&rotationStub)>(cb[10]);
 Transform root{0,0,0,{0,0,0,1}},original=root;
 void* row[40]{};row[24]=&root;
 auto sample=[&](unsigned size=0x140){
  game.recent=GetTickCount64();
  auto before=passed;
  CHECK(advance(&query,row,size)&&passed==before+1);
 };
 auto publish=[&](double age=0.){
  double now=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
  TurnView v{17,game.generation.load(),Id(game.requested.load()),root,worldYaw(original.q,135).heading(),now-age};
  if(!water(v.profile))v.visual=v.look=original.q.heading();
  game.body.publish(v);
 };
 for(int i:{11,12,13}){
  game.native[i]=Target(drawStub);
  auto draw=reinterpret_cast<decltype(&drawStub)>(cb[i]);
  TestPose src{original,{42,19}},out{};
  for(int hz:{30,60,75,144}){
   TurnMotor motor;
   for(int frame=0;frame<4*hz;++frame){
    Id id=frame<hz?4:frame<2*hz?7:frame<3*hz?0x11:0x10;
    game.requested=id;game.observed=route(id);
    root.z=-int64_t(scale*std::min(frame,3*hz)*3./hz);
    root.q=worldYaw(original.q.down(14),std::min(frame*20,180));
    publish();sample();
    auto v=game.body.snapshot();
    v.time=frame/double(hz);
    motor.step(game.config,v,root,v.time);
    v.time=game.body.snapshot().time;v.visual=motor.expected;game.body.publish(v);
    src.root=root;
    const auto saved=src;
    draw(&out,nullptr,&query,&src);
    CHECK(!memcmp(&saved,&src,sizeof src)&&!memcmp(&root,&src.root,sizeof root));
    CHECK(!memcmp(&out.root,&root,24)&&!memcmp(out.extension,src.extension,16));
    CHECK(std::abs(yawGap(out.root.q.heading(),v.look))<.001);
    CHECK(std::abs(out.root.q.downward()-root.q.downward())<1e-5);
   }
  }
  auto pass=[&]{draw(&out,nullptr,&query,&src);CHECK(!memcmp(&out,&src,sizeof src));};
  query.index=1;pass();query.index=2;
  list[2].id=17;pass();list[2].id=33;
  src.root.x=int64_t(scale*2);pass();src.root.x=0;
  publish(.2);pass();publish();++game.generation;pass();publish();
  game.config.turn=false;pass();game.config.turn=true;
  game.on=false;pass();game.on=true;
  game.observed=4;pass();game.observed=34;
  game.requested=0x16;pass();game.requested=4;publish();
  const auto saved=src;
  draw(&src,nullptr,&query,&src);CHECK(!memcmp(&saved,&src,sizeof src));
  game.requested=23;publish();pass();
 }
 CHECK(!accesses&&!game.body.turned&&!game.body.faulted);
 game.requested=23;game.observed=34;root=original;publish();
 sample(0x50);query.index=1;sample();query.index=2;
 list[2].id=17;sample();list[2].id=33;
 CHECK(!accesses&&!game.body.turned);
 root.x=int64_t(scale);sample();root=original;
 CHECK(!accesses&&!game.body.turned);
 root.q.w=0;sample();root=original;
 CHECK(!accesses&&!game.body.turned);
 publish();sample();CHECK(!accesses);
 Sleep(12);publish();sample();
 CHECK(accesses==1&&game.body.turned.exchange(false)&&!game.body.faulted);
 game.requested=24;Sleep(10);publish();sample();
 CHECK(accesses==2&&game.body.turned.exchange(false)&&!game.body.faulted);
 auto saved=root;
 game.requested=0x16;sample();game.requested=4;
 game.config.turn=false;sample();game.config.turn=true;
 game.stop();sample();CHECK(accesses==2&&!memcmp(&root,&saved,sizeof root));
 std::cout<<"OK land render copies, reverse travel, foreign/stale passthrough, water-only actor writes\n";
}
static void plugin(const wchar_t* dll){
 const auto logState=[]{
  const auto file=std::filesystem::path("FirstPersonView.log");
  return std::filesystem::exists(file)?std::filesystem::last_write_time(file):std::filesystem::file_time_type::min();
 };
 const auto initial=logState();
 auto module=LoadLibraryW(dll);CHECK(module);
 auto factory=reinterpret_cast<framework::Plugin*(*)()>(GetProcAddress(module,"CreateModInstance"));CHECK(factory);
 auto mod=factory();CHECK(mod&&mod->GetMetaData().name=="FirstPersonView"&&mod->GetMetaData().version=="1.10.37");
 framework::Host h{};h.game.isClient=true;
 mod->Load(&h);mod->Activate(&h);mod->Activate(&h);CHECK(!mod->active);mod->Update(&h);mod->Deactivate(&h);mod->Unload(&h);
 delete mod;FreeLibrary(module);
 CHECK(initial==logState());
 std::ifstream binary(std::filesystem::path(dll),std::ios::binary);
 const std::string bytes((std::istreambuf_iterator<char>(binary)),{});
 CHECK(bytes.find("First-person view for Enshrouded (settings profiles)")!=std::string::npos);
 for(const auto token:{"FirstPersonView-startup.log","[FPV]","First person pose confirmed","Update received",
                       "Activate successful","Configuration source ","Configuration loaded, key=",
                       "FirstPersonView.log","Head shadow FP=","Body Turn request=","Combat stance source=",
                       "diagnostics_enabled","diagnostics_camera","log_level","peakStepMm="})
  CHECK(bytes.find(token)==std::string::npos);
 std::cout<<"OK DLL: factory, lifecycle, invalid host remains inactive on retry\n";
}
namespace radtest {
static int calls{};static bool decision{};static int lightAfterReturn{};static bool lightLast{};
static bool stock(void*,void**,unsigned){++calls;return decision;}
static void pivot(Transform* out,Byte*){*out=Transform{0,int64_t(scale*1.5),0,{0,0,0,1}};}
__declspec(noinline) static bool radianceFixture(bool capture,void* q,void** row,unsigned bytes){
 if(capture){poseCaller=uintptr_t(_ReturnAddress());return false;}
 bool ret=hostedPose(q,row,bytes);lightLast=ret;++lightAfterReturn;return ret;
}
// The return-site only exists in this unit test, never in the game. Keep one
// real frame above the registered callback so Release can exercise stack proof.
__declspec(noinline) static bool gameCall(bool capture,void* q,void** row,unsigned bytes){
 volatile bool result=radianceFixture(capture,q,row,bytes);return result;
}
static Byte* actualState{};static bool pinView{};static unsigned pivotCount{};
static void altarPivotFixture(Transform* out,Byte* state){
 ++pivotCount;actualState=state;
 *out=Transform{0,int64_t(scale*(pinView?40.:1.5)),0,{0,0,0,1}};
}
void altarRun(){
 auto handlers=callbacks();
 using PivotFn=void(*)(Transform*,Byte*);auto transform=reinterpret_cast<PivotFn>(handlers[1]);
 std::array<Byte,0x14e0> state{};state[0x1460]=34;
 Transform root{0,0,0,{0,0,0,1}},out{};void* rows[10]{};
 rows[2]=&root;rows[5]=state.data();rows[6]=&out;int query{};
 auto saved=game.config;game.config=Settings{};game.config.turn=false;
 float nativeDistance=.83f;memcpy(state.data()+0x14a4,&nativeDistance,4);
 game.native[1]=reinterpret_cast<Target>(&altarPivotFixture);
 game.native[2]=reinterpret_cast<Target>(&stock);
 game.live=true;game.on=true;game.owner=state.data();game.requested=4;game.recent=0;
 poseContinuation=reinterpret_cast<void*>(&stock);auto initial=game.altarHits.load();
 game.altarMode=true;pinView=false;transform(&out,state.data());
 CHECK(actualState==state.data()&&pivotCount==1&&!memcmp(state.data()+0x14a4,&nativeDistance,4));
 CHECK(!gameCall(true,&query,rows,0x50));decision=true;
 CHECK(gameCall(false,&query,rows,0x50)&&game.altarHits==initial+1&&game.recent!=0&&out.pos().y!=1.5);
 game.on=false;game.owner=nullptr;game.recent=0;pinView=true;
 transform(&out,state.data());CHECK(actualState==state.data()&&pivotCount==2&&out.pos().y==40.);
 CHECK(gameCall(false,&query,rows,0x50)&&game.altarHits==initial+1&&out.pos().y==40.);
 game.on=true;game.owner=state.data();state[0x1460]=32; // stock altar camera excluded
 CHECK(route(32)==32&&!eyes(32));transform(&out,state.data());
 CHECK(gameCall(false,&query,rows,0x50)&&game.altarHits==initial+1&&out.pos().y==40.);
 // Unpin, resume ordinary FPV and later demonstrate prior scratch behavior is unchanged.
 state[0x1460]=34;pinView=false;transform(&out,state.data());
 CHECK(actualState==state.data()&&gameCall(false,&query,rows,0x50)&&game.altarHits==initial+2);
 game.altarMode=false;transform(&out,state.data());CHECK(actualState!=state.data());
 game.stop();game.native[1]=nullptr;game.native[2]=nullptr;game.config=saved;poseContinuation=nullptr;poseCaller=0;
 calls=0;lightAfterReturn=0;
 std::cout<<"OK Altar real state, native pivot preserved, stock altar mode and manual preview yield, ordinary FPV resumes\n";
}
void run(){
 auto handlers=callbacks();
 using PivotFn=void(*)(Transform*,Byte*);auto transform=reinterpret_cast<PivotFn>(handlers[1]);
 std::array<Byte,0x14e0> state{};state[0x1460]=34;
 Transform root{0,0,0,{0,0,0,1}},out{};void* rows[10]{};
 rows[2]=&root;rows[5]=state.data();rows[6]=&out;int query{};
 auto save=game.config;game.config=Settings{};game.config.turn=false;
 game.native[1]=reinterpret_cast<Target>(&pivot);game.live=true;game.on=true;game.owner=state.data();game.requested=4;game.recent=0;
 poseContinuation=reinterpret_cast<void*>(&stock);auto initial=poseHits.load();
 // Unrelated iterators and incorrect owner/caller must NOT consume the pending frame.
 transform(&out,state.data());decision=false;
 CHECK(!gameCall(true,&query,rows,0x50));const auto expectedCaller=poseCaller;poseCaller=0;
 CHECK(!gameCall(false,&query,rows,0x50)&&calls==1&&!lightLast&&poseHits==initial&&game.recent==0);
 poseCaller=expectedCaller;decision=true;CHECK(gameCall(false,&query,rows,0x180)&&calls==2);
 auto old=rows[5];rows[5]=nullptr;CHECK(gameCall(false,&query,rows,0x50)&&calls==3&&poseHits==initial);rows[5]=old;
 CHECK(gameCall(false,&query,rows,0x50)&&calls==4&&lightLast&&poseHits==initial+1&&game.recent!=0);
 CHECK(gameCall(false,&query,rows,0x50)&&calls==5&&poseHits==initial+1); // frame consumed once
 transform(&out,state.data());decision=false;CHECK(!gameCall(false,&query,rows,0x50)&&calls==6&&!lightLast&&poseHits==initial+2);
 transform(&out,state.data());++game.generation;CHECK(!gameCall(false,&query,rows,0x50)&&calls==7&&poseHits==initial+2);
 game.stop();decision=true;CHECK(gameCall(false,&query,rows,0x50)&&calls==8&&lightAfterReturn==8);
 game.native[1]=nullptr;game.config=save;poseContinuation=nullptr;poseCaller=0;
 std::cout<<"OK cooperative Radiance: both boolean results, one native call, unchanged light observer, exact stack+row, real composed pose, unrelated/disabled pass-through\n";
}
}
static void greeneyeRelayTests(){
 // Decoder sees only synthetic bytes, not any live process or actual DLL.
 std::array<Byte,24> relay{};
 relay[0]=0xff;relay[1]=0x25;relay[2]=10;
 const uintptr_t target=0x123456789ab;
 memcpy(relay.data()+16,&target,sizeof target);
 CHECK(decodeGreeneyeRelay(relay.data(),relay.size())==target);
 for(size_t n=0;n<relay.size();++n)CHECK(!decodeGreeneyeRelay(relay.data(),n));
 for(size_t i=0;i<16;++i){relay[i]^=1;CHECK(!decodeGreeneyeRelay(relay.data(),relay.size()));relay[i]^=1;}
 for(size_t i=2;i<6;++i)relay[i]=0;CHECK(!decodeGreeneyeRelay(relay.data(),relay.size()));relay[2]=11;CHECK(!decodeGreeneyeRelay(relay.data(),relay.size()));relay[2]=10;
 CHECK(decodeGreeneyeRelay(relay.data(),relay.size())==target);
 std::fill(relay.begin()+16,relay.end(),0);CHECK(!decodeGreeneyeRelay(relay.data(),relay.size()));
 CHECK(!decodeGreeneyeRelay(nullptr,24));
 std::cout<<"OK exact hosted Greeneye relay: full layout, bounds, all prefix bytes, nonzero address\n";
}
static void imageTest(const wchar_t* path){
 CHECK(digest(path)==build::hash);
 std::ifstream file(std::filesystem::path(path),std::ios::binary);
 std::vector<Byte> disk((std::istreambuf_iterator<char>(file)),{});
 auto nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(disk.data()+reinterpret_cast<IMAGE_DOS_HEADER*>(disk.data())->e_lfanew);
 auto data=static_cast<Byte*>(VirtualAlloc(nullptr,build::imageSize,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));CHECK(data);
 memcpy(data,disk.data(),nt->OptionalHeader.SizeOfHeaders);
 auto section=IMAGE_FIRST_SECTION(nt);
 for(int i=0;i<nt->FileHeader.NumberOfSections;i++,section++)
  memcpy(data+section->VirtualAddress,disk.data()+section->PointerToRawData,section->SizeOfRawData);
 const char* reason=nullptr;
 auto valid=[&]{return verify(data,build::imageSize,nt->OptionalHeader.ImageBase,reason);};
 CHECK(valid());
 for(auto s:build::sites){data[s.at+1]^=1;CHECK(!valid());data[s.at+1]^=1;}
 for(auto s:build::symbols){data[s.at+8]^=1;CHECK(!valid());data[s.at+8]^=1;}
 for(auto s:build::evidence){data[s.at]^=1;CHECK(!valid());data[s.at]^=1;}
 Links links;
 if(!links.install(data,callbacks(),reason))throw std::runtime_error(reason);
 CHECK(!valid());CHECK(!links.install(data,callbacks(),reason));CHECK(links.restore());CHECK(valid());
 auto firstPage=links.page;
 CHECK(links.install(data,callbacks(),reason)&&links.intact(true)&&links.page==firstPage);
 CHECK(links.restore()&&valid());
 auto entry=data+build::sites[6].fn;
 Byte backup[20];memcpy(backup,entry,20);
 auto rel=int(intptr_t(firstPage)-intptr_t(entry+5));
 entry[0]=0xe9;memcpy(entry+1,&rel,4);entry[5]=entry[6]=0x90;
 auto chained=[&]{return verify(data,build::imageSize,nt->OptionalHeader.ImageBase,reason,true);};
 CHECK(!valid()&&chained());
 entry[7]^=1;CHECK(!chained());entry[7]^=1;
 CHECK(links.install(data,callbacks(),reason)&&links.restore()&&chained());
 memcpy(entry,backup,20);CHECK(valid());
 // Local compatibility: four explicitly admitted Kiln system detours only.
 const unsigned sysAt[]={0x2ba8e0,0x38dc60,0x3183e0,0x3189e0};
 const unsigned sysLen[]={11,5,5,11};
 for(unsigned i=0;i<4;i++){
  auto e=data+sysAt[i];Byte prior[18];memcpy(prior,e,sizeof prior);
  auto r=int(intptr_t(firstPage)-intptr_t(e+5));
  e[0]=0xe9;memcpy(e+1,&r,4);for(unsigned n=5;n<sysLen[i];n++)e[n]=0x90;
  auto accepted=[&](unsigned mask){return verify(data,build::imageSize,nt->OptionalHeader.ImageBase,reason,false,mask);};
  CHECK(!valid()&&accepted(1u<<i)&&!accepted(0));
  e[sysLen[i]]^=1;CHECK(!accepted(1u<<i));e[sysLen[i]]^=1;
  if(sysLen[i]>5){e[5]^=1;CHECK(!accepted(1u<<i));e[5]^=1;}
  memcpy(e,prior,sizeof prior);CHECK(valid());
 }
 auto pivot=data+build::sites[1].at;int savedRel{};memcpy(&savedRel,pivot+1,4);
 auto foreignRel=int(intptr_t(firstPage)-intptr_t(pivot+5));
 memcpy(pivot+1,&foreignRel,4);
 auto admitted=nt->OptionalHeader.ImageBase+build::sites[1].at+5+foreignRel;
 CHECK(!valid()&&verify(data,build::imageSize,nt->OptionalHeader.ImageBase,reason,false,0,admitted));
 CHECK(!verify(data,build::imageSize,nt->OptionalHeader.ImageBase,reason,false,0,admitted+1));
 // The owned native entry is tested in the copied PE, never in the game.
 static_assert(pivotEntrySize==20);
 auto own=data+build::sites[1].fn;
 PivotEntry original{},owned{};
 memcpy(original.data(),own,original.size());
 auto ownRel=int(intptr_t(firstPage)-intptr_t(own+5));
 own[0]=0xe9;memcpy(own+1,&ownRel,4);own[5]=own[6]=0x90;
 memcpy(owned.data(),own,owned.size());
 auto ownValid=[&](const PivotEntry& saved){return verify(data,build::imageSize,nt->OptionalHeader.ImageBase,reason,false,0,admitted,&saved);};
 CHECK(ownValid(owned));
 CHECK(!verify(data,build::imageSize,nt->OptionalHeader.ImageBase,reason,false,0,admitted));
 auto wrong=owned;wrong.back()^=1;CHECK(!ownValid(wrong));
 own[owned.size()-1]^=1;CHECK(!ownValid(owned));
 wrong=owned;wrong.back()^=1;CHECK(!ownValid(wrong)); // even equal saved/live suffix tampering fails
 own[owned.size()-1]^=1;CHECK(ownValid(owned));
 own[6]^=1;wrong=owned;wrong[6]^=1;CHECK(!ownValid(wrong)); // shape must be exact
 own[6]^=1;CHECK(ownValid(owned));
 memcpy(own,original.data(),original.size());
 CHECK(verify(data,build::imageSize,nt->OptionalHeader.ImageBase,reason,false,0,admitted));
 std::cout<<"OK owned pivot: complete build evidence, exact snapshot, native shape and untouched suffix\n";
 CHECK(links.install(data,callbacks(),reason,true,true)&&links.intact(true,true));
 int still{};memcpy(&still,pivot+1,4);CHECK(still==foreignRel&&!links.changed[1]);
 CHECK(links.restore());memcpy(&still,pivot+1,4);CHECK(still==foreignRel);
 memcpy(pivot+1,&savedRel,4);CHECK(valid());
 std::cout<<"OK local compatibility: four exact guarded system entries, foreign CALL left intact, rollback preserves it\n";
 // Test only private copied PE memory. The original, confirmed IsLocalPlayer callback
 // and both iterator calls remain byte-for-byte unchanged through owned-link operations.
 memcpy(pivot+1,&foreignRel,4);
 RadianceTargets rad{};std::array<int,3> stockDisplacements{},changedDisplacements{};
 unsigned ri=0;
 for(const auto& site:fpv::kiln::radianceCalls){
  auto p=data+site.at;CHECK(*p==0xe8);
  memcpy(&stockDisplacements[ri],p+1,4);
  CHECK(nt->OptionalHeader.ImageBase+site.at+5+stockDisplacements[ri]==nt->OptionalHeader.ImageBase+site.fn);
  int rel=int(intptr_t(firstPage+ri*32)-intptr_t(p+5));memcpy(p+1,&rel,4);
  changedDisplacements[ri]=rel;rad[ri++]=nt->OptionalHeader.ImageBase+site.at+5+rel;
 }
 auto route=[&](const RadianceTargets& id,const PoseEntry* owned=nullptr){return verify(data,build::imageSize,nt->OptionalHeader.ImageBase,reason,false,0,admitted,nullptr,id,owned);};
 CHECK(!valid()&&route(rad));
 for(size_t k=0;k<rad.size();++k){
  auto p=data+fpv::kiln::radianceCalls[k].at;
  auto bad=rad;++bad[k];CHECK(!route(bad));
  bad=rad;bad[k]=0;CHECK(!route(bad));
  *p^=1;CHECK(!route(rad));*p^=1;
  p[1]^=1;CHECK(!route(rad));p[1]^=1;
 }
 auto ps=data+fpv::kiln::radianceCalls[0].at;
 ps[5]^=1;CHECK(!route(rad));ps[5]^=1;
 auto local=data+fpv::kiln::radianceCalls[2].at;
 local[-1]^=1;CHECK(!route(rad));local[-1]^=1;
 local[5]^=1;CHECK(!route(rad));local[5]^=1;
 auto localFn=data+fpv::kiln::radianceCalls[2].fn;
 localFn[0]^=1;CHECK(!route(rad));localFn[0]^=1;
 CHECK(route(rad));
 auto testPoseEntry=data+build::sites[2].fn;PoseEntry originalPose{},managed{};memcpy(originalPose.data(),testPoseEntry,originalPose.size());
 std::copy(originalPose.begin(),originalPose.end(),managed.begin());managed[0]=0xe9;managed[5]=0x90;std::memcpy(testPoseEntry,managed.data(),managed.size());
 CHECK(!route(rad)&&route(rad,&managed));
 managed[6]^=1;testPoseEntry[6]^=1;CHECK(!route(rad,&managed));managed[6]^=1;testPoseEntry[6]^=1;
 testPoseEntry[5]^=1;managed[5]^=1;CHECK(!route(rad,&managed));memcpy(testPoseEntry,originalPose.data(),originalPose.size());
 CHECK(links.install(data,callbacks(),reason,true,true,true)&&links.intact(true,true,true));
 CHECK(!links.changed[1]&&!links.changed[2]&&links.changed[9]&&links.changed[10]);
 for(size_t k=0;k<rad.size();++k)CHECK(!memcmp(data+fpv::kiln::radianceCalls[k].at+1,&changedDisplacements[k],4));
 CHECK(!memcmp(pivot+1,&foreignRel,4));CHECK(links.restore());
 for(size_t k=0;k<rad.size();++k){
  auto p=data+fpv::kiln::radianceCalls[k].at;CHECK(!memcmp(p+1,&changedDisplacements[k],4));memcpy(p+1,&stockDisplacements[k],4);
 }
 CHECK(!memcmp(pivot+1,&foreignRel,4));memcpy(pivot+1,&savedRel,4);CHECK(valid());
 std::cout<<"OK three Radiance + map calls retained across ownership/restore, adjacent bytes and original local guard fail closed\n";
 // Exact AltarSurvey v1.2.3 entries are independently checked in a private PE copy only.
 constexpr uintptr_t module=0x100000000ull;
 auto sysAlt=data+fpv::kiln::altarSystem,camAlt=data+fpv::kiln::altarPivot;
 std::array<Byte,fpv::kiln::altarSystemBytes> sysStock{};PivotEntry camStock{};
 memcpy(sysStock.data(),sysAlt,sysStock.size());memcpy(camStock.data(),camAlt,camStock.size());
 auto emulate=[&](Byte* p,size_t n,uintptr_t to){
  const Byte prefix[]={0xff,0x25,0,0,0,0};memcpy(p,prefix,6);memcpy(p+6,&to,8);memset(p+14,0x90,n-14);
 };
 emulate(sysAlt,sysStock.size(),module+fpv::kiln::altarSystemOffset);
 emulate(camAlt,fpv::kiln::altarPivotBytes,module+fpv::kiln::altarPivotOffset);
 auto altVerify=[&](uintptr_t address,const PivotEntry* own=nullptr){return verify(data,build::imageSize,nt->OptionalHeader.ImageBase,reason,false,0,0,own,{},nullptr,address);};
 CHECK(!valid()&&altVerify(module)&&!altVerify(module+1));
 for(auto p:{sysAlt,camAlt})for(int off:{0,1,2,6,13,14,15}){p[off]^=1;CHECK(!altVerify(module));p[off]^=1;}
 camAlt[16]^=1;CHECK(!altVerify(module));camAlt[16]^=1;CHECK(altVerify(module));
 memcpy(pivot+1,&foreignRel,4);for(size_t k=0;k<rad.size();++k)memcpy(data+fpv::kiln::radianceCalls[k].at+1,&changedDisplacements[k],4);
 // The expected native host chain over the confirmed foreign prefix preserves its target and suffix.
 camAlt[0]=0xe9;camAlt[5]=0x90;PivotEntry chainedAlt{};memcpy(chainedAlt.data(),camAlt,chainedAlt.size());
 auto fullAlt=[&](const PivotEntry* own){return verify(data,build::imageSize,nt->OptionalHeader.ImageBase,reason,false,0,admitted,own,rad,nullptr,module);};
 CHECK(!fullAlt(nullptr)&&fullAlt(&chainedAlt));
 chainedAlt[14]^=1;camAlt[14]^=1;CHECK(!fullAlt(&chainedAlt));chainedAlt[14]^=1;camAlt[14]^=1;
 chainedAlt[16]^=1;camAlt[16]^=1;CHECK(!fullAlt(&chainedAlt));chainedAlt[16]^=1;camAlt[16]^=1;
 CHECK(fullAlt(&chainedAlt)&&links.install(data,callbacks(),reason,true,true,true));
 CHECK(!memcmp(camAlt,chainedAlt.data(),chainedAlt.size()));CHECK(links.restore()&&!memcmp(camAlt,chainedAlt.data(),chainedAlt.size()));
 memcpy(sysAlt,sysStock.data(),sysStock.size());memcpy(camAlt,camStock.data(),camStock.size());memcpy(pivot+1,&savedRel,4);
 for(size_t k=0;k<rad.size();++k)memcpy(data+fpv::kiln::radianceCalls[k].at+1,&stockDisplacements[k],4);CHECK(valid());
 std::cout<<"OK exact AltarSurvey prefix guard, original suffix, host-after-foreign, maps + Radiance and untouched ownership\n";
 Links disabled;
 CHECK(disabled.install(data,callbacks(),reason,false));
 for(size_t i=10;i<14;++i)CHECK(!disabled.changed[i]);
 CHECK(disabled.changed[14]);
 CHECK(disabled.restore()&&valid());
 Links conflict;
 auto fail=build::sites[5].at;
 data[fail]=0;
 CHECK(!conflict.install(data,callbacks(),reason));
 data[fail]=0xe8;CHECK(valid());
 VirtualFree(data,0,MEM_RELEASE);
 std::cout<<"OK isolated PE: identity, all calls, symbols, contexts, link, restore, rollback after conflict\n";
}
int wmain(int argc,wchar_t** argv){
 try{
  std::cout<<std::unitbuf<<"start\n";cameraTests();reverseCameraTests();terrainTests();stair_cases::tests();steep_cases::tests();stability_cases::tests();adjustable_ascent_cases::tests();eyeTests();crouchTests();stanceTests();angleTests();configTests();headTests();pipeline();motorTests();waterTurnTests();diveConflictTests();repeatedTurnTests();bodyPipeline();
  radtest::run();radtest::altarRun();greeneyeRelayTests();if(argc>1)plugin(argv[1]);
  if(argc>2)imageTest(argv[2]);
  return 0;
 }catch(std::exception& e){std::cerr<<e.what()<<"\n";return 1;}catch(...){std::cerr<<"unexpected exception\n";return 2;}
}




