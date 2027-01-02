#include "session.hpp"
#include <intrin.h>
namespace client {
using namespace fpv;
using Clock=std::chrono::steady_clock;
using Select=void(*)(Byte*,unsigned,unsigned,Byte*);
using Pivot=void(*)(Transform*,Byte*);
using Advance=bool(*)(void*,void**,unsigned);
using Mesh=bool(*)(void*);
using Gear=bool(*)(Byte*,Id);
using Entity=void(*)(Byte*);
using Slots=void(*)(void*,unsigned*,unsigned*,void*);
using Layout=Rect*(*)(Rect*,void*);
template<size_t I,class F>F original(){return reinterpret_cast<F>(game.native[I]);}
struct Frame {
 Transform* output{};
 Byte* state{};
 unsigned generation{};
};
static thread_local Frame frame;
// Only pairing of transform and iterator is thread-local. Filtering belongs
// to the camera and must survive worker migration and buffer swaps.
struct History {
 SRWLOCK lock=SRWLOCK_INIT;
 Motion motion;
 TurnMotor visual;
 Clock::time_point stamp;
 unsigned generation{};
};
static History history;
// player_camera_control first selects a transition, then consumes the same
// request again to publish the pose. Bind the decision to both argument identities.
struct Selection {
 Byte *state{},*request{};
 Id source{},dest{};
 bool matches(Byte* s,Byte* r)const{
  return s&&r&&state==s&&request==r&&source==r[32];
 }
};
static thread_local Selection pending;
struct LocalModel {bool active;unsigned added;};
static thread_local LocalModel localModel;
static bool copyChecked(void* to,const void* from,size_t length){
 if(!to||!from)return false;
 __try{memcpy(to,from,length);return true;}
 __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
static bool playing(){
 if(game.panelOpen)return false;
 HWND window=GetForegroundWindow();
 DWORD pid=0;
 GetWindowThreadProcessId(window,&pid);
 CURSORINFO cursor{sizeof(CURSORINFO)};
 return pid==GetCurrentProcessId()&&GetCursorInfo(&cursor)&&!(cursor.flags&CURSOR_SHOWING);
}
static void choose(Byte* state,unsigned a,unsigned b,Byte* request){
 pending={};
 auto next=original<0,Select>();
 if(!game.live||!state||!request||game.sampling.test_and_set())return next(state,a,b,request);
 const auto now=GetTickCount64();
 Id id=request[32];
 bool routable=route(id)!=id||eyes(id);
 bool down=(GetAsyncKeyState(game.config.vk)&0x8000)!=0;
 if(game.reset.exchange(false)||now-game.lastInput>500||!game.live){
  game.key={};game.key.held=down;game.on=false;++game.generation;
 }
 game.lastInput=now;
 bool previous=game.key.on;
 bool enabled=game.key.sample(down,routable&&down&&playing());
 if(previous!=enabled)++game.generation;
 game.requested=id;
 game.on=enabled;
 auto selected=enabled&&routable?state:nullptr;
 if(game.owner.exchange(selected)!=selected){
  game.hide=nullptr;game.recent=0;game.observed=255;++game.generation;
  game.stance.bind(0);game.body.turned=false;
 }
 if(selected&&(game.config.attackDrop>0||game.config.turn)){
  uint32_t entity{};
  if(!copyChecked(&entity,request+0x28,sizeof entity))entity=0;
  if(entity!=game.stance.player)game.stance.bind(entity);
 }
 game.sampling.clear();
 if(!selected||!game.live||route(id)==id)return next(state,a,b,request);
 // The selector reads the requested ID and timing field, both in this prefix.
 alignas(16) Byte local[40];
 memcpy(local,request,sizeof local);
 local[32]=route(id);
 next(state,a,b,local);
 pending={state,request,id,local[32]};
}

static void publish(Byte* state,Byte* request){
 auto next=original<8,void(*)(Byte*,Byte*)>();
 auto decision=pending;
 pending={};
 if(!decision.matches(state,request)){
  next(state,request);
 }else{
  // The second consumer reads through +0x117 and passes the input to
  // other routines. Preserve its identity, including any nested references.
  struct Restore {
   Byte& field; Id value;
   ~Restore(){field=value;}
  } restore{request[32],decision.source};
  request[32]=decision.dest;
  next(state,request);
 }
}

static void transformVia(Pivot next,Transform* out,Byte* state){

 frame={};
 if(!game.live||!game.on||!state||game.owner!=state)return next(out,state);
 const auto generation=game.generation.load();
 Id observed=state[0x1460];
 game.observed=observed;
 if(!eyes(observed))return next(out,state);
 if(game.altarMode){
  // The documented Altar preview also consumes this transform. Its callback is
  // opaque: use the real, fully initialized camera state. Leave native pivot
  // distance alone, and apply the existing pose compositor to the confirmed
  // first-person row only. Delete must yield FPV before using pinned preview.
  next(out,state);
 }else{
  // EB9EF0 only loads fields from the range 1468..14df.
  alignas(16) Byte scratch[0x14e0];
  memcpy(scratch+0x1460,state+0x1460,0x80);
  float distance=float(game.config.pivot);
  memcpy(scratch+0x14a4,&distance,sizeof distance);
  next(out,scratch);
 }
 if(game.live&&game.on&&game.owner==state&&game.generation==generation)frame={out,state,generation};
}

static void transform(Transform* out,Byte* state){transformVia(original<1,Pivot>(),out,state);}
void* pivotContinuation=nullptr;
uintptr_t pivotCaller=0;
std::atomic<unsigned> pivotHits{},pivotMisses{};
// Foreign hooks receive the real state and real output, exactly as before.
// Only the native callee receives FPV's bounded scratch state, and only from
// the exact audited game call site through the foreign stack.
void foreignPivot(Transform* out,Byte* state){
 frame={};
 auto next=reinterpret_cast<Pivot>(pivotContinuation);
 if(!next)return;
 static thread_local bool inside=false;
 if(inside||!game.live||!game.on||!state||game.owner!=state)return next(out,state);
 struct Guard {bool& flag;Guard(bool& b):flag(b){flag=true;}~Guard(){flag=false;}} guard{inside};
 void* stack[48]{};
 auto n=CaptureStackBackTrace(0,DWORD(std::size(stack)),stack,nullptr);
 unsigned matches=0;for(USHORT i=0;i<n;++i)if(uintptr_t(stack[i])==pivotCaller)++matches;
 if(matches==1){++pivotHits;return transformVia(next,out,state);}
 ++pivotMisses;next(out,state);
}
static bool stanceAdvance(void* query,void** row,unsigned bytes){
 auto& s=game.stance;
 // Same native entity ID accessor used by the game to fill request +28h.
 if(game.live&&game.on&&game.owner&&game.config.attackDrop>0&&query&&row&&bytes==0x180&&s.entityId){
  uint32_t id{};
  if(s.entityId(query,&id)==&id&&id&&id==s.player){
   Byte active{};
   if(row[29]&&copyChecked(&active,static_cast<Byte*>(row[29])+0x6c,1)&&active<=1)
    s.observe(id,active==1,GetTickCount64());
  }
 }
 return original<9,Advance>()(query,row,bytes);
}

static double seconds(){
 return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
}

static TurnView prepareBody(void* query,void** row,Id id,unsigned generation,const Transform& root,Rotation camera){
 // Repeat the local-player comparison at 2BA9CF..2BA9DE. Require agreement
 // with the independent player_camera_control request (+28h).
 uint32_t entity{},local{};
 auto readId=game.stance.entityId;
 if(turnProfile(id)&&query&&readId&&row[3]&&readId(query,&entity)==&entity&&entity&&
    entity==game.stance.player&&copyChecked(&local,static_cast<Byte*>(row[3])+4,sizeof local)&&
    entity==local&&playing()){
  const double now=seconds();
  const Vec look=camera.heading(id);
  TurnView view{entity,generation,id,root,look,now};
  if(!water(id)){
   history.visual.step(game.config,view,root,now);
   view.visual=history.visual.expected;
  }else history.visual={};
  return view;
 }
 history.visual={};
 return {};
}

static bool uniqueEntity(void* query,uint32_t entity){
 // Same index and 16-byte entries as 9C6710, bounded by 9C94B0's row count.
 // Never keep an ECS pointer past the call that owns the current row.
 __try{
  auto state=static_cast<Byte*>(query);
  auto table=*reinterpret_cast<Byte**>(state);
  auto index=*reinterpret_cast<uint32_t*>(state+8);
  if(!table||!index)return false;
  auto entries=*reinterpret_cast<const Byte**>(table+0x838);
  auto size=*reinterpret_cast<uint64_t*>(table+0x840);
  if(!entries||index>size||size>65536)return false;
  unsigned matches=0;
  for(unsigned i=0;i<size;++i){
   if(*reinterpret_cast<const uint32_t*>(entries+16*i)!=entity)continue;
   if(i+1!=index||++matches>1)return false;
  }
  return matches==1;
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}

static void updateWater(void* query,void** row,uint32_t entity){
 auto& body=game.body;
 if(body.busy.test_and_set())return;
 struct Release {~Release(){game.body.busy.clear();}} release;
 auto view=body.snapshot();
 const double now=seconds();
 auto valid=[&]{
  return game.current()&&game.stance.player==entity&&view.entity==entity&&view.generation==game.generation&&
         game.requested==view.profile&&game.observed==route(view.profile);
 };
 if(!water(view.profile)||!valid()||!view.valid(now)){body.motor={};return;}
 if(!uniqueEntity(query,entity)){body.motor={};return;}
 auto root=static_cast<Transform*>(row[24]);
 Transform before{};
 if(!root||!copyChecked(&before,root,sizeof before)||!view.consistent(before)){
  body.motor={};return;
 }
 const double step=body.motor.step(game.config,view,before,now);
 if(step==0)return;
 const auto result=worldYaw(before.q,step);
 if(!result.valid()||!valid()||!view.valid(seconds())){body.motor={};return;}
 // Use the game's own writable-transform accessor for this exact row.
 // Disallow a stale result if the game replaced or edited the transform.
 Transform current{};
 auto dest=body.access(row+24);
 if(dest!=root||!copyChecked(&current,dest,sizeof current)||
    memcmp(&current,&before,sizeof current)!=0||!valid()){
  body.motor={};return;
 }
 Rotation check{};
 if(!copyChecked(&dest->q,&result,sizeof result)||!copyChecked(&check,&dest->q,sizeof check)||
    memcmp(&check,&result,sizeof check)!=0){
  body.faulted=true;body.motor={};return;
 }
 // A failed write check disables further rotations for this session.
 const auto change=yawGap(before.q.heading(view.profile),check.heading(view.profile));
 if(std::abs(std::remainder(change-step,360.))<.001)body.turned=true;
 else body.faulted=true;
}

static bool rotationAdvance(void* query,void** row,unsigned bytes){
 if(game.config.turn&&game.live&&game.on&&game.owner&&query&&row&&bytes==0x140&&
    game.body.access&&game.stance.entityId&&!game.body.faulted&&water(Id(game.requested.load()))){
  uint32_t entity{};
  if(game.stance.entityId(query,&entity)==&entity&&entity&&entity==game.stance.player)
   updateWater(query,row,entity);
 }
 return original<10,Advance>()(query,row,bytes);
}

// Only the render systems consume this temporary input. Both native paths
// read 0x38 bytes, including the 16 bytes following the root quaternion.
struct RenderPose {Transform root; Byte extension[16];};
static_assert(sizeof(RenderPose)==0x38);
using Draw=void(*)(void*,void*,void*,const RenderPose*);
template<size_t I> static void renderPose(void* out,void* previous,void* query,const RenderPose* source){
 auto next=original<I,Draw>();
 auto& b=game.body;
 const Id id=Id(game.requested.load());
 uint32_t entity{};
 if(!game.live||!game.config.turn||!game.on||!turnProfile(id)||water(id)||
    !query||!game.stance.entityId||game.stance.entityId(query,&entity)!=&entity||
    !entity||entity!=game.stance.player||!game.current()||game.observed!=route(id)||b.faulted)
  return next(out,previous,query,source);
 const auto view=b.snapshot();
 alignas(16) RenderPose pose;
 // Large differences in yaw are expected when walking backwards. Check
 // ownership, freshness and position independently of facing.
 if(!out||out==source||view.entity!=entity||view.generation!=game.generation||
    view.profile!=id||!view.valid(seconds())||!(std::abs(view.visual.length()-1.)<.001)||
    !uniqueEntity(query,entity)||!copyChecked(&pose,source,sizeof pose)||!pose.root.q.valid()||
    (pose.root.pos()-view.root.pos()).length()>1.25){
  return next(out,previous,query,source);
 }
 const double gap=yawGap(pose.root.q.heading(),view.visual);
 if(std::abs(gap)<.001)return next(out,previous,query,source);
 pose.root.q=worldYaw(pose.root.q,gap);
 if(!pose.root.q.valid()||game.generation!=view.generation||game.stance.player!=entity||
    game.requested!=id||!game.current()){
  return next(out,previous,query,source);
 }
 next(out,previous,query,&pose);
}

static bool advanceVia(Advance next,void* query,void** row,unsigned bytes){
 const auto pair=frame;frame={};
 auto out=pair.output;
 if(out && pair.generation==game.generation && game.live && game.on && bytes==0x50 && row && row[6]==out &&
    row[5]==pair.state && game.owner==pair.state && eyes(pair.state[0x1460])){
  auto root=static_cast<Transform*>(row[2]);
  AcquireSRWLockExclusive(&history.lock);
  auto t=Clock::now();
  double dt=std::chrono::duration<double>(t-history.stamp).count();
  auto generation=pair.generation;
  if(generation!=history.generation)history.motion={};
  history.stamp=t;history.generation=generation;
  Transform actor{},view{};
  Id id=Id(game.requested.load());
  bool readable=copyChecked(&actor,root,sizeof actor)&&copyChecked(&view,out,sizeof view);
  const Rotation orientation=view.q;
  auto& stance=game.stance;
  bool combat=game.config.attackDrop>0&&stance.sample(id,GetTickCount64())&&pair.state[0x1460]==0x22;
  const bool turning=game.config.turn&&game.body.turned.load()&&game.body.turned.exchange(false);
  TurnView body{};
  if(history.motion.ready&&(actor.pos()-history.motion.previous).length()>3.)history.visual={};
  if(readable&&game.config.turn&&actor.q.valid()&&orientation.valid())
   body=prepareBody(query,row,id,generation,actor,orientation);
  if(readable&&history.motion.compose(game.config,pair.state[0x1460],id,dt,actor,view,combat,turning,body.visual)&&
    game.live&&game.on&&game.owner==pair.state&&generation==game.generation&&copyChecked(out,&view,sizeof view)){
   if(game.config.turn)game.body.publish(body);
   game.recent=GetTickCount64();if(game.altarMode)++game.altarHits;
  }else{
   history.visual={};history.motion={};
   if(game.config.turn)game.body.publish({});
  }
  ReleaseSRWLockExclusive(&history.lock);
 }
 return next(query,row,bytes);
}

static bool advance(void* query,void** row,unsigned bytes){
 return advanceVia(original<2,Advance>(),query,row,bytes);
}
void* poseContinuation=nullptr;
uintptr_t poseCaller=0;
std::atomic<unsigned> poseHits{};
bool hostedPose(void* query,void** row,unsigned bytes){
 // The Kiln registry can call this on ANY ECS worker. Nearly every call exits
 // here; never take a stack trace or consume TLS for an unrelated iterator.
 const auto next=reinterpret_cast<PoseNext>(poseContinuation);
 if(!next)return false;
 if(bytes!=0x50||!frame.output||!game.live||!game.on||!query||!row||
    game.owner!=frame.state||game.generation!=frame.generation)return next(query,row,bytes);
 void* pair[2]{};
 if(!copyChecked(pair,row+5,sizeof pair)||pair[0]!=frame.state||pair[1]!=frame.output)
  return next(query,row,bytes);
 void* stack[48];const auto n=CaptureStackBackTrace(0,DWORD(std::size(stack)),stack,nullptr);
 unsigned hits=0;for(USHORT i=0;i<n;++i)hits+=uintptr_t(stack[i])==poseCaller;
 if(hits!=1)return next(query,row,bytes);
 ++poseHits;
 return advanceVia(next,query,row,bytes);
}

__declspec(noinline) static bool visible(void* check){
 bool native=original<3,Mesh>()(check);
 if(!game.current())return native;
 // This one call follows the local-player filter. Caller RSP = address of return + 8.
 auto stack=static_cast<Byte*>(_AddressOfReturnAddress())+8;
 Byte *state=nullptr,*component=nullptr;
 if(!copyChecked(&state,stack+0x70,8)||!state||game.owner!=state||
    !copyChecked(&component,stack+0x40,8)||!component)return native;
 game.hide=component;
 return native||game.config.mesh;
}
static bool equipment(Byte* state,Id id){
 bool native=original<4,Gear>()(state,id);
 return game.current()&&state==game.owner&&eyes(id)&&game.config.gear?false:native;
}
template<class T>static bool readField(const Byte* base,size_t offset,T& value){
 return base&&copyChecked(&value,base+offset,sizeof value);
}
static void trackHead(Byte* args,Byte* component,unsigned epoch,unsigned added){
 HeadSet next{};
 Byte *models{},*context{},*manager{};
 uint16_t hide{};
 unsigned effective{},selected{};
 std::array<unsigned,24> ids{};
 if(added&&readField(component,0,hide)&&!hide&&
    readField(args,0x58,models)&&readField(args,0x60,context)&&readField(context,0xa0,manager)&&manager&&
    readField(models,0x300,effective)&&readField(models,0x304,selected)&&
    effective==selected&&(selected&added)==added&&readField(models,0,ids)){
  unsigned n=0;
  for(unsigned i=0;i<ids.size();++i){
   const unsigned bit=1u<<i;
   if(!ids[i]||!(added&bit))continue;
   // A handle shared with any other slot cannot safely be treated as a head.
   if(std::count(ids.begin(),ids.end(),ids[i])!=1)continue;
   next.ids[n++]=ids[i];
  }
  next.manager=uintptr_t(manager);next.component=uintptr_t(component);
  next.epoch=epoch;next.time=GetTickCount64();
 }
 game.shadow.publish(next);
}
static void entity(Byte* arguments){
 const auto outer=localModel;
 const auto epoch=game.generation.load();
 Byte* component=nullptr;
 localModel={game.current()&&readField(arguments,0x50,component)&&component&&component==game.hide,0};
 original<5,Entity>()(arguments);
 if(localModel.active&&game.current()&&epoch==game.generation&&game.hide==component)
  trackHead(arguments,component,epoch,localModel.added);
 localModel=outer;
}
static void slots(void* list,unsigned* mask,unsigned* flags,void* context){
 original<6,Slots>()(list,mask,flags,context);
 if(localModel.active&&game.current()&&mask){
  localModel.added=~*mask&HeadShadow::mask;
  *mask|=HeadShadow::mask;
 }
}
// 117B85..117BFC resolves the skin binding. 117CEE..117CFB permits a
// skinned model when this live binding exists and its suppression bit is clear.
static bool skinVisible(const Byte* manager,const Byte* instance){
 unsigned handle{},serial{};
 uint64_t shift{},mask{},pages{},length{};
 Byte *table{},*entries{},state{};
 if(!readField(instance,0x130,handle)||!handle||
    !readField(manager,0x3e8,shift)||shift>16||!readField(manager,0x3f8,mask)||
    !readField(manager,0x3c8,pages)||!readField(manager,0x3c0,table)||!table)return false;
 const auto key=handle&65535u;
 const auto page=key>>shift;
 const auto index=key&mask;
 if(page>=pages||!readField(table,page*64+16,length)||index>=length||
    !readField(table,page*64+8,entries)||!entries)return false;
 const auto offset=index*0x98;
 return readField(entries,offset,serial)&&(serial&0x7fffffffu)==(handle>>16)&&
        readField(entries,offset+8+0x88,state)&&!(state&2);
}
// 1175C0 saves RCX at entry RSP+8, then pushes 8 registers and reserves 178h.
// Read the manager only from this live call. Saved identities are never dereferenced.
bool submitHead(Byte* stack,void* queue,unsigned index,Byte dirty,const RenderData* data){
 const auto send=original<14,Upload>();
 auto native=[&]{return send(queue,index,dirty,data);};
 auto& s=game.shadow;
 if(!s.candidate(index)||!game.current())return native();
 HeadSet set;
 Byte serial{};
 if(!s.lookup(index,set,serial))return native();
 Byte *manager{},*versions{},*instances{},*model{},version{};
 void* actualQueue{};
 if(!stack||!data||reinterpret_cast<const Byte*>(data)!=stack+0x50||
    set.epoch!=game.generation||set.component!=uintptr_t(game.hide.load())||GetTickCount64()-set.time>=300||
    !readField(stack,0x1c0,manager)||uintptr_t(manager)!=set.manager||
    !readField(manager,0x948,actualQueue)||!queue||actualQueue!=queue||
    !readField(manager,0x1c8,versions)||!readField(versions,index,version)||version!=serial||
    !readField(manager,0x1b0,instances)||!instances||!readField(stack,0x110,model)||!model){
  return native();
 }
 // Do not undo the independent engine suppression at 117CCB..117CFD.
 Byte* instance=instances+size_t(index)*0x1b0;
 Byte *bound{},force{},mode{},special{};
 unsigned groups{};
 if(!readField(instance,0x108,bound)||bound!=model||!readField(instance,0x114,groups)||
    !readField(instance,0x13c,force)||!readField(stack,0x1d0,mode)||
    !readField(model,0x15,special)){
  return native();
 }
 if(groups||(!force&&!mode&&special&&!skinVisible(manager,instance)))return native();
 RenderData copy;
 memcpy(&copy,data,sizeof copy);
 const auto& d=copy.dissolve;
 const bool fading=(copy.clip&255)!=255&&d[3]!=0&&(d[0]!=0||d[1]!=0||d[2]!=0);
 if(copy.groups||!copy.model||!copy.skin||copy.skin==UINT32_MAX||(copy.flags&1)||fading)return native();
 // Only the camera's skinned vertex/mesh variants select XYZ scale with bit 0.
 // Depth-only shadow variants still use the untouched transform and skin palette.
 copy.flags|=1;
 copy.dissolve[0]=copy.dissolve[1]=copy.dissolve[2]=0;
 copy.groups=UINT32_MAX;
 if(!game.current()||game.generation!=set.epoch||uintptr_t(game.hide.load())!=set.component)return native();
 return send(queue,index,dirty,&copy);
}
__declspec(noinline) static bool upload(void* queue,unsigned index,Byte dirty,const RenderData* data){
 return submitHead(static_cast<Byte*>(_AddressOfReturnAddress())+8,queue,index,dirty,data);
}
static Rect* layout(Rect* output,void* context){
 auto result=original<7,Layout>()(output,context);
 if(result&&result==output&&game.current()&&game.config.hud){
  auto adjusted=pin(*result,game.config.x,game.config.y,game.width,game.height);
  result->x=adjusted.x;result->y=adjusted.y;
 }
 return result;
}
Handlers callbacks(){
 return {Target(choose),Target(transform),Target(advance),Target(visible),Target(equipment),Target(entity),Target(slots),Target(layout),Target(publish),Target(stanceAdvance),Target(rotationAdvance),Target(renderPose<11>),Target(renderPose<12>),Target(renderPose<13>),Target(upload)};
}
}

