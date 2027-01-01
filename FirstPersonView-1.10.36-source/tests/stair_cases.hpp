#pragma once
// Synthetic local camera sequences, no game executable/profile or terrain geometry.
// One paired solver has a fresh stair classifier every frame, so it cannot admit
// a discontinuous ascent without a preceding tread. Its legacy motion is unchanged.
namespace stair_cases {
inline Settings userSettings(){
 Settings cfg;cfg.vertical=true;cfg.gap=1.75;cfg.limit=.35;cfg.height=-.10;
 cfg.forward=-.30;cfg.track=true;cfg.travel=.45;cfg.drop=.95;
 return cfg;
}
struct Sample {double gain{},weight{},legacyLag{};};
struct Pair{
 Settings cfg;
 Motion camera{},legacy{};
 Vec p{};
 double maxGain{};
 explicit Pair(Settings s=userSettings()):cfg(s){}
 Sample frame(int hz,Id id,Vec step,double nativeGap=1.75,bool combat=false,bool exact=false){
  p=p+step;
  const Rotation q{0,0,0,1};
  Transform root{int64_t(scale*p.x),int64_t(scale*p.y),int64_t(scale*p.z),q};
  Transform raw=root;raw.y+=int64_t(scale*nativeGap);
  Transform a=raw,b=raw;
  // No preceding tread history, so old behavior remains the reference.
  // Isolate the original r29 discrete classifier from the new continuous steep-ascent detector.
  camera.steep={};legacy.steep={};legacy.stairs={};
  CHECK(camera.compose(cfg,route(id),id,1./hz,root,a,combat));
  CHECK(legacy.compose(cfg,route(id),id,1./hz,root,b,combat));
  CHECK(legacy.stairs.weight==0&&camera.steep.weight==0&&legacy.steep.weight==0);
  CHECK(a.x==b.x&&a.z==b.z&&!memcmp(&a.q,&b.q,sizeof(a.q)));
  CHECK(camera.verticalLag==legacy.verticalLag);
  CHECK((camera.dynamic-legacy.dynamic).length()==0);
  CHECK((camera.rate-legacy.rate).length()==0);
  CHECK(std::isfinite(camera.stairs.weight)&&camera.stairs.weight>=0&&camera.stairs.weight<=1);
  const double gain=double(a.y-b.y)/scale;
  const double speedWeight=std::clamp((legacy.rate.flat().length()-1.)/2.,0.,1.);
  // At most cancellation of existing negative filtered lag and 6 cm of
  // negative dynamic height; no absolute lift or cap bypass.
  const double bound=-std::min(0.,legacy.verticalLag)*speedWeight+std::min(.06,std::max(0.,-legacy.dynamic.y));
  CHECK(std::isfinite(gain)&&gain>=-1e-8&&gain<=.19*(cfg.stairHeight/.41)+1e-7&&gain<=bound*(cfg.stairHeight/.41)+1e-7);
  if(exact){CHECK(a.y==b.y&&camera.stairs.weight==0);}
  // Independently confirm the original capped relative height calculation
  // on forward ordinary land, with no crouch/stance/water/reverse transition.
  if((id==4||id==7)&&!combat&&legacy.crouch==0&&legacy.stance==0&&legacy.wet==0&&legacy.reverseDown==0){
   const double rawEye=raw.pos().y-root.pos().y;
   double expected=rawEye+cfg.height+legacy.dynamic.y;
   if(cfg.vertical)expected+=std::clamp(cfg.gap-rawEye,-cfg.limit,cfg.limit)+legacy.verticalLag*speedWeight;
   CHECK(std::abs((b.pos().y-root.pos().y)-expected)<1e-7);
  }
  maxGain=std::max(maxGain,gain);
  return {gain,camera.stairs.weight,legacy.verticalLag};
 }
};
inline int simStride(int hz){return hz==144?4:hz==60?2:1;}
inline void tread(Pair& pair,int hz,Id id,double speed,int frames,bool exact=false){
 const int stride=simStride(hz);
 for(int i=0;i<frames;++i)pair.frame(hz,id,i%stride==0?Vec{0,0,speed*stride/hz}:Vec{},1.75,false,exact);
}
inline Sample riser(Pair& pair,int hz,Id id,double speed,double height,double rawGap=1.75){
 return pair.frame(hz,id,{0,height,speed*simStride(hz)/hz},rawGap);
}
inline void prime(Pair& pair,int hz,Id id,double speed){
 tread(pair,hz,id,speed,hz,true);
}
inline void descendAndResetTests(int hz){
 constexpr double speed=3.5;
 auto activate=[&](Pair& pair){
  prime(pair,hz,4,speed);
  auto s=riser(pair,hz,4,speed,.25);
  CHECK(s.weight>0&&s.gain>0.05);
 };
 {
  Pair pair;activate(pair);
  // A real descent clears a live upward latch on its first qualifying sample.
  pair.frame(hz,4,{0,-.08,speed/hz},1.75,false,true);
  for(int i=0;i<hz/2;++i)pair.frame(hz,4,{0,-.15*(i%simStride(hz)==0),speed/hz},1.75,false,true);
 }
 {
  Pair pair;activate(pair);
  pair.frame(hz,4,{0,0,3.8},1.75,false,true); // reset teleport
  pair.frame(hz,4,{},1.75,false,true);
 }
 // Immediate changes in activity must clear a previously active climb state.
 for(Id next:{Id(0x11),Id(0x17),Id(0x18),Id(6),Id(0x0c)}){
  Pair pair;activate(pair);
  pair.frame(hz,next,{0,.2,speed/hz},1.75,false,true);
  pair.frame(hz,next,{},1.75,false,true);
 }
 {
  Pair pair;activate(pair);
  pair.frame(hz,4,{0,.2,speed/hz},1.75,true,true);
 }
 {
  Pair pair;activate(pair);pair.cfg.vertical=false;
  pair.frame(hz,4,{0,.2,speed/hz},1.75,false,true);
 }
}
inline void tests(){
 constexpr double speed=3.5;
 for(int hz:{30,60,144}){
  const int stride=simStride(hz);
  // The actual user-sensitive normal ramp incl. coalesced simulation samples,
  // varying native height and repeated render poses remains bit-exact.
  for(double grade:{.0,.35,.90,1.05,1.4}){
   Pair pair;
   // For the steepest smooth ramp, it begins on the slope, not a sharp corner
   // following flat tread. A single sharp terrain edge can be ambiguous.
   if(grade<=1.05)prime(pair,hz,4,speed);
   for(int i=0;i<3*hz;++i){
    const bool update=i%stride==0;
    const double dz=update?speed*stride/hz:0;
    pair.frame(hz,4,{0,grade*dz,dz},i%2?1.638:1.752,false,true);
   }
  }
  // Descending staircase impulses, even with repeated root samples, never raise
  // the camera through the new classifier.
  {
   Pair pair;prime(pair,hz,7,speed);
   for(int i=0;i<2*hz;++i){
    const bool update=i%stride==0;
    const bool drop=i%(stride*4)==0;
    pair.frame(hz,7,{0,drop?-.25:0,update?speed*stride/hz:0},1.75,false,true);
   }
  }
  // Sequential realistic-size abrupt risers at walk and run-profile speeds
  // where the sampled rise is distinguishable from a continuous ramp.
  for(Id id:{Id(4),Id(7)})for(double height:{.18,.25,.35}){
   Pair pair;prime(pair,hz,id,speed);
   for(int step=0;step<4;++step){
    auto s=riser(pair,hz,id,speed,height,step==2?.85:1.75);
    CHECK(s.weight>0&&s.legacyLag<0&&s.gain>.04);
    // Duplicate render roots, then near-flat walking treads; no accumulated lift.
    for(int k=1;k<stride;++k)pair.frame(hz,id,{});
    tread(pair,hz,id,speed,std::max(stride,hz/5));
   }
   CHECK(pair.maxGain>.05&&pair.maxGain<=.19+1e-7);
   // Flat recovery must become exactly legacy again, not a permanent taller camera.
   tread(pair,hz,id,speed,2*hz);
   pair.frame(hz,id,{0,0,speed/hz},1.75,false,true);
   std::cout<<"Stairs "<<hz<<"Hz profile "<<int(id)<<" rise "<<int(height*1000)
            <<"mm peak relief "<<pair.maxGain*1000<<"mm\n";
  }
  // Ineligible direction and stationary/no-horizontal rise (jump-like motion).
  for(Vec dir:{Vec{0,0,-1},Vec{1,0,0},Vec{0,0,0}}){
   Pair pair;
   for(int i=0;i<hz;++i)pair.frame(hz,4,dir*(speed/hz),1.75,false,true);
   pair.frame(hz,4,dir*(speed*stride/hz)+Vec{0,.25,0},1.75,false,true);
   for(int i=0;i<hz/2;++i)pair.frame(hz,4,dir*(speed/hz),1.75,false,true);
  }
  // Unobservable small/coalesced fast rise whose grade does not distinguish it
  // from a ramp is intentionally left alone; no guessing from render dt alone.
  {
   Pair pair;prime(pair,hz,7,8.);
   pair.frame(hz,7,{0,.10,8.*stride/hz},1.75,false,true);
  }
  // The vertical switch remains a hard gate. A zero lean-drop still gets only
  // the existing negative-lag cancellation, never fabricated raising.
  {
   auto cfg=userSettings();cfg.vertical=false;Pair pair(cfg);
   prime(pair,hz,4,speed);pair.frame(hz,4,{0,.3,speed*stride/hz},1.75,false,true);
  }
  {
   auto cfg=userSettings();cfg.drop=0;Pair pair(cfg);prime(pair,hz,4,speed);
   auto s=riser(pair,hz,4,speed,.25);
   CHECK(s.weight>0&&s.gain>0&&s.gain<=.13+1e-7);
  }
  descendAndResetTests(hz);
 }
 std::cout<<"OK stair-only ascent: paired legacy math, 3 rates, duplicate poses, 18/25/35cm risers, descent/ramp/reset/exclusions, native cap and bounds\n";
}
} // namespace stair_cases
