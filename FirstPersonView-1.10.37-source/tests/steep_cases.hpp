#pragma once
// Synthetic relative trajectories based on measured 1:1 collision-plane ascent
// (walk ~5m/s, raw gap ~1.54m; run ~8m/s, raw gap ~1.42m).
// No real trace rows, paths or game data stored in this source.
namespace steep_cases {
inline double unit(double v){return std::clamp(v,0.,1.);}
struct Result {double gain{},weight{},grade{},gap{},legacyGap{};bool engaged{};};
struct Pair {
 Settings cfg;
 Motion camera{},legacy{};
 Vec p{};
 double maxGain{};
 explicit Pair(Settings s=stair_cases::userSettings()):cfg(s){}
 Result frame(int hz,Id id,Vec step,double rawGap=1.75,double rawForward=-.083,bool combat=false,bool exact=false,double pitch=0.,double yaw=0.){
  p=p+step;
  const Rotation q{0,0,0,1};
  Transform root{int64_t(scale*p.x),int64_t(scale*p.y),int64_t(scale*p.z),q};
  Transform raw=root;raw.y+=int64_t(scale*rawGap);raw.z+=int64_t(scale*rawForward);raw.q=worldYaw(q,yaw).down(pitch);
  Transform a=raw,b=raw;legacy.stairs={};legacy.steep={};
  CHECK(camera.compose(cfg,route(id),id,1./hz,root,a,combat));
  CHECK(legacy.compose(cfg,route(id),id,1./hz,root,b,combat));
  // Neither detector can admit on a fresh history every frame.
  CHECK(legacy.stairs.weight==0&&legacy.steep.weight==0&&legacy.steepSprint==0);
  CHECK(a.x==b.x&&a.z==b.z&&!memcmp(&a.q,&b.q,sizeof(a.q)));
  CHECK(camera.verticalLag==legacy.verticalLag);
  CHECK((camera.dynamic-legacy.dynamic).length()==0);
  CHECK((camera.rate-legacy.rate).length()==0);
  CHECK(camera.filteredLeanDrop==legacy.filteredLeanDrop);
  CHECK(camera.stance==legacy.stance&&camera.crouch==legacy.crouch&&camera.wet==legacy.wet);
  CHECK(std::isfinite(camera.steep.weight)&&camera.steep.weight>=0&&camera.steep.weight<=1);
  CHECK(std::isfinite(camera.steep.grade));
  CHECK(std::isfinite(camera.steepSprint)&&camera.steepSprint>=0&&camera.steepSprint<=1);
  const double gain=double(a.y-b.y)/scale;
  CHECK(std::isfinite(gain)&&gain>=-1e-8&&gain<=cfg.stairHeight+cfg.stairSprint+1e-7);
  if(exact){CHECK(a.y==b.y&&camera.steep.weight==0&&camera.stairs.weight==0&&camera.steepSprint==0);}
  // Independently validate the existing native-gap clamp and retained stance,
  // pitch, dynamic and lag in the plain land reference.
  if((id==4||id==7)&&legacy.crouch==0&&legacy.wet==0&&legacy.reverseDown==0){
   const double rawEye=raw.pos().y-root.pos().y;
   const double lowering=legacy.stance*cfg.attackDrop;
   const double speed=legacy.rate.flat().length(),lagWeight=unit((speed-1.)/2.);
   double expected=rawEye+cfg.height+legacy.dynamic.y;
   if(cfg.vertical)expected+=lowering+std::clamp(cfg.gap-rawEye-lowering,-cfg.limit,cfg.limit)+legacy.verticalLag*lagWeight;
   CHECK(std::abs((b.pos().y-root.pos().y)-expected)<1e-7);
   // The final Y boost should be the maximum, not the sum, of both detectors.
   // Look +Z and the direction alignment are explicit in this fixture.
   const Vec look=raw.q.heading(cfg.turn?id:0);
   const double alignment=unit(legacy.rate.flat().dot(look)/std::max(.01,speed));
   const double facing=unit(legacy.rate.z/std::max(.01,speed));
   const double reach=std::max(0.,(b.pos()-root.pos()).dot(look))*alignment;
   const double lean=cfg.track?unit((speed-cfg.slow)/(cfg.fast-cfg.slow))*cfg.travel*facing*unit((alignment-.2)/.6):0.;
   const double oldRelief=camera.stairs.weight>0.&&camera.verticalLag<0.?
        camera.stairs.weight*(-std::min(0.,camera.verticalLag)*lagWeight+std::min({.06,lean*cfg.drop,std::max(0.,-camera.dynamic.y)})):0.;
   const double baseRelief=steepAscentRelief(camera.steep.weight,camera.steep.grade,reach,camera.filteredLeanDrop,camera.verticalLag,lagWeight);
   const double sprintRelief=steepSprintRelief(camera.steep.weight,camera.steepSprint,alignment,cfg.stairSprint);
   const double baseScale=cfg.stairHeight/.41;
   const double newRelief=std::min(cfg.stairHeight+cfg.stairSprint,baseRelief*baseScale+sprintRelief);
   CHECK(baseRelief>=0&&baseRelief<=.41+1e-8&&sprintRelief>=0&&sprintRelief<=cfg.stairSprint+1e-8&&newRelief<=cfg.stairHeight+cfg.stairSprint+1e-8);
   CHECK(std::abs(gain-std::max(oldRelief*baseScale,newRelief))<1e-7);
  }
  maxGain=std::max(maxGain,gain);
  return {gain,camera.steep.weight,camera.steep.grade,a.pos().y-root.pos().y,b.pos().y-root.pos().y,camera.steep.engaged};
 }
};
inline int strideFor(int hz,bool repeated){return repeated?(hz==144?4:hz==60?2:1):1;}
inline Result travel(Pair& pair,int hz,Id id,double speed,double grade,double gap,double rawForward,bool combat,int n,bool exact,bool repeated=true,double pitch=0.){
 Result r{};const int stride=strideFor(hz,repeated);
 for(int i=0;i<n;++i){
  const double dz=i%stride==0?speed*stride/hz:0.;
  r=pair.frame(hz,id,{0,grade*dz,dz},gap,rawForward,combat,exact,pitch);
 }
 return r;
}
inline void prime(Pair& pair,int hz,Id id,double speed,bool combat,bool repeated=true,double pitch=0.){
 travel(pair,hz,id,speed,0.,1.75,-.083,combat,hz,true,repeated,pitch);
}
inline Result ascend(Pair& pair,int hz,Id id,double speed,bool combat,bool repeated=true,double pitch=0.){
 const double gap=id==7?1.42:1.54,forward=id==7?-.135:-.083;
 prime(pair,hz,id,speed,combat,repeated,pitch);
 return travel(pair,hz,id,speed,1.,gap,forward,combat,2*hz,false,repeated,pitch);
}
inline void tests(){
 // Direct bounded helper behavior. Negative lag and the projection/lean
 // terms cannot combine past .41; positive descent lag is never canceled.
 CHECK(steepAscentRelief(0,1,.75,.43,-.13,1)==0.);
 CHECK(steepAscentRelief(1,0,0,0,0,1)==0.);
 CHECK(steepAscentRelief(1,1,.75,.43,-.13,1)<=.41+1e-10);
 CHECK(steepSprintRelief(0,1)==0.&&steepSprintRelief(1,0)==0.&&std::abs(steepSprintRelief(1,1)-.12)<1e-10);
 CHECK(steepSprintRelief(1,1,.5)==0.&&std::abs(steepSprintRelief(1,1,.75)-.06)<1e-10&&
       std::abs(steepSprintRelief(1,1,1.)-.12)<1e-10);
 for(int hz:{30,60,144})for(bool repeated:{false,true}){
  // Continuous near-1 grade collision planes, not discrete staircase jumps.
  for(Id id:{Id(4),Id(7)})for(bool armed:{false,true}){
   const double speed=id==7?8.:5.;
   Pair pair;auto result=ascend(pair,hz,id,speed,armed,repeated);
   CHECK(result.engaged&&result.weight>.9&&result.grade>.85&&result.grade<1.15);
   CHECK(result.gain>.25&&result.gain<=(id==7?.53:.41)+1e-7&&result.gap>result.legacyGap);
   if(id==4)CHECK(pair.camera.steepSprint==0.);
   if(id==7&&!repeated)CHECK(pair.camera.steepSprint>.99&&result.gain>.52);
   if(armed&&id==4)CHECK(pair.camera.stance>.98&&pair.camera.stance==pair.legacy.stance);
   std::cout<<"Steep "<<hz<<"Hz profile "<<int(id)<<" armed "<<armed<<" repeated "<<repeated
            <<"med-like steady relief "<<result.gain*1000<<"mm weight "<<result.weight<<"\n";
   // Landing release may retain bounded relief briefly, never permanently.
   double prior=result.weight,priorSprint=steepSprintRelief(pair.camera.steep.weight,pair.camera.steepSprint);
   for(int i=0;i<2*hz;++i){
    const int stride=strideFor(hz,repeated);double dz=i%stride==0?speed*stride/hz:0.;
    auto flat=pair.frame(hz,id,{0,0,dz},1.75,-.083,armed,false);
    CHECK(flat.weight<=prior+1e-10);prior=flat.weight;
    double extra=steepSprintRelief(pair.camera.steep.weight,pair.camera.steepSprint);
    CHECK(extra<=priorSprint+1e-10);priorSprint=extra;
   }
   pair.frame(hz,id,{0,0,speed/hz},1.75,-.083,armed,true);
  }
  // Verified mild slopes / flat / down: exact prior behavior even if
  // native camera has a lag proportional to positive vertical rate.
  for(double grade:{0.,.35,.50,.65,-1.}){
   Pair pair;prime(pair,hz,4,5.,true,repeated);
   double gap=1.75-5.*grade*.0417;
   travel(pair,hz,4,5.,grade,gap,-.083,true,2*hz,true,repeated);
  }
  // A 1:1 plane without the measured native gap deficit stays exact.
  {Pair pair;prime(pair,hz,4,5.,false,repeated);travel(pair,hz,4,5.,1.,1.75,-.083,false,2*hz,true,repeated);}
  // An actual lowering stance is retained even while looking down.
  {Pair pair;auto r=ascend(pair,hz,4,5.,true,repeated,35.);CHECK(r.engaged&&r.gain>0&&pair.camera.stance>.98);}
  // Direct and immediate transitions after a known engaged ascent.
  for(auto next:{Id(0x11),Id(0x17),Id(0x18),Id(0x0c),Id(6)}){
   Pair pair;CHECK(ascend(pair,hz,4,5.,true,repeated).engaged);
   pair.frame(hz,next,{0,.2,5./hz},1.54,-.083,true,true);
  }
  {
   Pair pair;CHECK(ascend(pair,hz,4,5.,false,repeated).engaged);
   pair.frame(hz,4,{0,-.08,5./hz},1.95,-.083,false,true);
   pair.frame(hz,4,{0,-.08,5./hz},1.95,-.083,false,true);
  }
  for(Vec opposite:{Vec{0,.10,-.08},Vec{.10,.10,0}}){
   Pair pair;CHECK(ascend(pair,hz,4,5.,false,repeated).engaged);
   pair.frame(hz,4,opposite,1.54,-.083,false,true);
  }
  {
   Pair pair;CHECK(ascend(pair,hz,4,5.,false,repeated).engaged);
   pair.frame(hz,4,{0,0,3.8},1.75,-.083,false,true); // teleport/reset
   pair.frame(hz,4,{},1.75,-.083,false,true);
  }
  {
   Pair pair;CHECK(ascend(pair,hz,4,5.,false,repeated).engaged);
   pair.cfg.vertical=false;pair.frame(hz,4,{0,.15,.15},1.54,-.083,false,true);
  }
  // Ongoing confirmed climb may continue from walk to sprint without
  // cancelling the established orientation/stance filtering.
  {
   Pair pair;auto r=ascend(pair,hz,4,5.,true,repeated);CHECK(r.engaged);
   auto run=travel(pair,hz,7,8.,1.,1.42,-.135,false,hz,false,repeated);
   CHECK(run.engaged&&run.gain>.25&&run.gain<=.53+1e-7);
  }
 }
 std::cout<<"OK continuous steep ascent: measured 5/8mps and native gaps, armed/passive stance, 3 rates, duplicate samples, exact mild/flat/descents/exclusions, bounded max/no stacking\n";
}
} // namespace steep_cases
