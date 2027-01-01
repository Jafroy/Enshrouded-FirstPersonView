#pragma once
#include "settings.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace fpv {
using Id=unsigned char;
constexpr bool water(Id id){return id==0x17||id==0x18;}
constexpr bool eyes(Id id){return id==0x22||id==0x23;}
constexpr bool standing(Id id){
 return id==4||id==5||id==8||id==0x0a||(id>=0x0c&&id<=0x10);
}
constexpr Id route(Id id){
 if(id==0x11)return 0x23;
 if((id>=4&&id<=16)||id==0x24||water(id))return 0x22;
 return id;
}
struct Switch {
 bool held=true,on=false;
 bool sample(bool down,bool allow){
  if(allow && down && !held)on=!on;
  held=down;
  return on;
 }
};
struct Rect {float x,y,w,h;};
inline Rect pin(Rect r,double x,double y,double width,double height){
 if(!(r.w>0 && r.h>0 && width>=r.w && height>=r.h))return r;
 return {float(std::clamp(x,0.,width-r.w)),float(std::clamp(y,0.,height-r.h)),r.w,r.h};
}
struct Vec {
 double x=0,y=0,z=0;
 Vec operator+(Vec b)const{return {x+b.x,y+b.y,z+b.z};}
 Vec operator-(Vec b)const{return {x-b.x,y-b.y,z-b.z};}
 Vec operator*(double k)const{return {x*k,y*k,z*k};}
 double length()const{return std::sqrt(x*x+y*y+z*z);}
 Vec flat()const{return {x,0,z};}
 Vec bound(double max)const{double n=length();return n>max?*this*(max/n):*this;}
 double dot(Vec b)const{return x*b.x+y*b.y+z*b.z;}
};
struct Rotation {
 float x,y,z,w;
 bool valid()const{return std::abs(x*x+y*y+z*z+w*w-1)<0.02;}
 double downward()const{
  // Negative vertical component of the rotated local +Z, before camera effects.
  const double n=double(x)*x+double(y)*y+double(z)*z+double(w)*w;
  return std::clamp(2.*(double(x)*w-double(y)*z)/std::max(n,1e-6),0.,1.);
 }
 // Horizontal projection of local +Z. Near vertical, derive yaw from +X.
 Vec heading(Id profile=0)const{
  const double a=x,b=y,c=z,d=w,norm=a*a+b*b+c*c+d*d;
  const Vec forward{2.*(a*c+b*d),0,norm-2.*(a*a+b*b)};
  const Vec fromRight{2.*(b*d-a*c),0,norm-2.*(b*b+c*c)};
  // A diver's forward vector can cross vertical. Use the horizontal
  // right axis consistently through the crossing to avoid a 180 deg flip.
  const bool right=profile==0x18?fromRight.length()>.10*norm:forward.length()<.05*norm;
  const Vec v=right?fromRight:forward;
  return v*(1./std::max(1e-6,v.length()));
 }
 Rotation down(double degrees)const{
  double a=degrees*std::numbers::pi/360.,s=std::sin(a),c=std::cos(a);
  return {float(c*x+s*w),float(c*y+s*z),float(c*z-s*y),float(c*w-s*x)};
 }
};
constexpr double scale=4294967296.;
struct Transform {
 int64_t x,y,z;
 Rotation q;
 Vec pos()const{return {double(x)/scale,double(y)/scale,double(z)/scale};}
};
static_assert(sizeof(Transform)==40);
// This is an observed positive root-displacement pattern, not a geometry or
// grounded detector. Require recent nearly-level horizontal tread, a distinct
// short steep rise in a known walking/running camera profile, and forward motion.
// Ambiguous smooth ramps, slow/no-motion jumps and unobserved stairs stay native.
struct StepAscent {
 double weight{},hold{},tread{},sinceTread{},sinceRoot{};
 double observe(bool eligible,Vec step,Vec oldRate,Vec look,double dt){
  const double flat=step.flat().length();
  if(!eligible||!(dt>0&&dt<=.15)||step.y<-.0015||step.y>.45||
     (flat>.005&&step.dot(look)<=.25*flat)){
   *this={};return 0.;
  }
  sinceRoot=std::min(.25,sinceRoot+dt);
  sinceTread=std::min(.25,sinceTread+dt);
  if(flat>1e-5||std::abs(step.y)>1e-5){
   const double elapsed=sinceRoot;sinceRoot=0.;
   const bool recentTread=tread>=.045&&sinceTread<=.18;
   const double priorGrade=std::clamp(oldRate.y/std::max(.3,oldRate.flat().length()),0.,2.);
   const bool discrete=elapsed<=.12&&recentTread&&step.y>=.10&&step.y>1.10*flat&&
                       step.y-priorGrade*flat>=.075;
   if(discrete){
    // React on the very first confirmed riser; do not stack boosts for repeats.
    weight=1.;hold=.075;tread=0.;sinceTread=0.;return weight;
   }
   if(flat>1e-5&&step.dot(look)>0&&std::abs(step.y)<=.005+.08*flat){
    tread=std::min(.25,tread+flat);sinceTread=0.;
   }else if(std::abs(step.y)>.005+.08*flat){
    // A continuous incline without an admitted riser must not keep rearming.
    tread=0.;sinceTread=.25;hold=0.;
   }
  }else if(sinceRoot>.12){
   // Repeated render positions are not new physical steps. Do not retain old
   // tread evidence across a pause or delayed simulation sample.
   tread=0.;hold=0.;
  }
  if(sinceTread>.18)tread=0.;
  const double decay=std::max(0.,dt-hold);
  hold=std::max(0.,hold-dt);
  weight*=std::exp(-decay/.12);
  if(weight<.005)weight=0.;
  return weight;
 }
};
// Actual staircase trace: the engine interpolates many ramps/stairs as a
// sustained near-45-degree root motion, not separate vertical impulses. Detect
// only an observed steep forward ascent with corresponding native eye-gap
// deficit. This is not a geometry/material/grounded or collision test; an
// indistinguishable steep smooth ramp receives the same bounded relief.
struct SteepAscent {
 double weight{},grade{},evidenceRise{},evidenceTime{},sinceRoot{},sinceSupport{};
 unsigned samples{};
 bool engaged=false,supported=false;
 double observe(bool eligible,Vec step,Vec look,double nativeDeficit,double dt){
  const double flat=step.flat().length();
  if(!eligible||!(dt>0&&dt<=.15)||step.y<-.003||step.y>.45||
     (flat>.005&&step.dot(look)<=.25*flat)){
   *this={};return 0.;
  }
  sinceRoot=std::min(.25,sinceRoot+dt);
  sinceSupport=std::min(.25,sinceSupport+dt);
  const auto clearEvidence=[&](){samples=0;evidenceRise=evidenceTime=0.;engaged=false;supported=false;sinceSupport=.25;};
  if(flat>1e-5||std::abs(step.y)>1e-5){
   const double elapsed=sinceRoot;sinceRoot=0.;
   const double slope=flat>=.004?step.y/flat:0.;
   const bool forwardSample=elapsed<=.12&&flat>=.008&&step.y>=.01&&step.dot(look)>.50*flat;
   // Actual rock ramp trace had intermittent 0.47..1.60 grade spikes; its
   // longest contiguous 0.85..1.20 run was 64ms. The nine stair climbs
   // had coherent near-1 grade runs of 715..1457ms. Require stable entry,
   // not two coincidental steep frames; do not broaden an unproven ascent.
   const bool entry=forwardSample&&slope>=.85&&slope<=1.20&&nativeDeficit>=.06;
   if(engaged){
    const bool support=forwardSample&&slope>=.75&&slope<=1.35&&nativeDeficit>=.04;
    if(support){
     grade+=(slope-grade)*(-std::expm1(-elapsed/.08));sinceSupport=0.;supported=true;
    }else{
     // Brief grace is continuation-only, for a confirmed climb's isolated
     // weak positive motion, never a new entry or a true flat/down sample.
     const bool weakPositive=elapsed<=.12&&flat>=.004&&step.y>=.003&&slope>=.55&&slope<=1.55&&
                             step.dot(look)>.50*flat&&nativeDeficit>=.035;
     supported=false; // sprint-only extra begins releasing immediately on weak grace
     if(!weakPositive||sinceSupport>.08)clearEvidence();
    }
   }else if(entry){
    // If a former climb is still releasing, do not jump the projection grade
    // to the very first candidate sample; retain its smooth filter instead.
    grade=samples==0&&weight==0.?slope:grade+(slope-grade)*(-std::expm1(-elapsed/.08));
    samples=std::min(samples+1u,1000000u);
    evidenceRise=std::min(1.,evidenceRise+step.y);
    evidenceTime=std::min(.3,evidenceTime+elapsed);
    if(samples>=3&&evidenceRise>=.22&&evidenceTime+1e-9>=.10){engaged=true;supported=true;sinceSupport=0.;}
   }else clearEvidence();
  }else if(sinceRoot>.12||nativeDeficit<.04){
   // Repeated render positions maintain a confirmed physical ascent briefly,
   // but cannot add evidence or create a new event while motion has stopped.
   clearEvidence();
  }
  weight+=((engaged?1.:0.)-weight)*(-std::expm1(-dt/(engaged?.055:.10)));
  weight=std::clamp(weight,0.,1.);
  if(!engaged&&weight<.003){weight=0.;if(!samples)grade=0.;}
  return weight;
 }
};
// Recover existing negative vertical lag and only the larger of bounded
// actual lean-drop relief or partial terrain projection at the eye's positive
// forward lead. Never stack them; maximum .13+.28=.41m. No X/Z, pitch or native
// gap-cap changes, no subtraction of crouch/combat/look-down lowering.
inline double steepAscentRelief(double weight,double grade,double forwardReach,double filteredLeanDrop,double verticalLag,double lagWeight){
 const double lag=std::clamp(-verticalLag,0.,.13)*std::clamp(lagWeight,0.,1.);
 const double lean=std::clamp(filteredLeanDrop,0.,.28);
 const double projected=std::clamp(.50*std::clamp(grade,0.,1.35)*std::max(0.,forwardReach),0.,.28);
 return std::clamp(weight,0.,1.)*std::min(.41,lag+std::max(lean,projected));
}
// A separate bounded sprint-on-confirmed-ascent component. Preserve the
// accepted walking plateau and existing global sprint-lift setting.
// Smooth 4<->7 transitions while the same climb is confirmed.
inline double updateSteepSprintFactor(double current,bool eligible,bool engaged,Id requested,bool enabled,double run,double weight,double dt){
 if(!eligible||!enabled||!(weight>0.)||!(dt>0&&dt<=.15))return 0.;
 const double target=engaged&&requested==7?std::clamp(run,0.,1.):0.;
 current+=(target-current)*(-std::expm1(-dt/(target>current?.075:.10)));
 current=std::clamp(current,0.,1.);
 return current<.003&&target==0.?0.:current;
}
inline double steepSprintRelief(double weight,double sprintFactor,double alignment=1.,double maxExtra=.12){
 // A rapid look turn may cross the existing forward-angle eligibility edge
 // while the player is still moving up a stair (seen in trace001). Fade ONLY
 // the new sprint addition to zero as alignment approaches the old .5 cutoff,
 // without changing accepted r31 base behavior or straight sprint height.
 const double t=std::clamp((alignment-.50)/.50,0.,1.);
 const double angularFade=t*t*(3.-2.*t);
 return std::clamp(maxExtra,0.,.25)*std::clamp(weight,0.,1.)*std::clamp(sprintFactor,0.,1.)*angularFade;
}
// Scale only the existing confirmed-ascent relief. Default .41/.12
// reproduces the accepted r32 arithmetic exactly; zero base does not
// disable independent sprint relief. No threshold or filter is changed.
inline double adjustedAscentRelief(double discrete,double sustained,double sprint,double maxBase,double maxSprint){
 const double base=std::clamp(maxBase,0.,.60),extra=std::clamp(maxSprint,0.,.25);
 const double ratio=base/.41;
 return std::max(discrete*ratio,std::min(base+extra,sustained*ratio+sprint));
}
struct Motion {
 Vec previous{},dynamic{},rate{},waterEye{},waterHeading{};
 double crouch=0,tilt=0,stance=0,verticalLag=0,wet=0;
 double reverseSpeed{},reverseForward{},reverseDown{};
 StepAscent stairs;
 SteepAscent steep;
 double filteredLeanDrop{},steepSprint{};
 bool ready=false;
 bool compose(const Settings& cfg,Id id,Id requested,double dt,const Transform& root,Transform& camera,bool combat=false,bool waterTurn=false,Vec visual={}){
  Vec p=root.pos(),delta=p-camera.pos(),step=p-previous;
  if(!eyes(id)||!camera.q.valid()||!root.q.valid()||delta.length()>10||p.length()>1e8){
   *this={};return false;
  }
  bool reset=!ready||!(dt>0 && dt<=.15)||step.length()>3;
  if(reset){
   *this={};ready=true;dt=1./60;step={};
  }
  previous=p;
  const auto unit=[](double t){return std::clamp(t,0.,1.);};
  auto blend=[dt](double t){return -std::expm1(-dt/t);};
  // Filter displacement before calculating speed and alignment. Duplicate
  // simulation positions between render frames must not turn leaning off.
  const Vec priorRate=rate;
  rate=rate+((step*(1./dt)).bound(30.)-rate)*blend(.105);
  const Id basis=cfg.turn?requested:0;
  Vec body=root.q.heading(basis),look=camera.q.heading(basis),v=rate.flat();
  const bool visualBody=cfg.turn&&!water(requested)&&visual.dot(visual)>.99;
  if(visualBody)body=visual;
  double speed=v.length();
  double facing=unit(v.dot(body)/std::max(.01,speed));
  double along=unit((v.dot(look)/std::max(.01,speed)-.2)/.6);
  double walking=unit((speed-.3)/.7)*facing*along;
  crouch+=((id==0x23?1.:0.)-crouch)*blend(cfg.ease);
  double run=water(requested)?0:unit((speed-cfg.start)/(cfg.full-cfg.start))*(1-crouch)*facing;
  double lean=cfg.track&&!water(requested)?unit((speed-cfg.slow)/(cfg.fast-cfg.slow))*cfg.travel*(1-crouch)*facing*along:0;
  // The legacy distance is negative towards the eyes. Apply it in the current
  // camera basis, outside the world-space filter, including on the very first frame.
  Vec anchor=look*(-cfg.forward);
  anchor.y=cfg.height;
  Vec target=body*(crouch*(cfg.lean+cfg.walk*walking)+lean);
  if(cfg.follow)target=target+delta.flat().bound(cfg.radius);
  // A hard threshold on vertical speed used to toggle the full lean drop
  // on consecutive frames on slopes. Keep it continuous with forward lean.
  target.y=(cfg.lift?cfg.rise*run:0)-lean*cfg.drop;
  // Change the target gap once, even if the native camera already moved down.
  if(id==0x22&&standing(requested)){
   stance+=((combat?1.:0.)-stance)*blend(combat?.065:.14);
  }else stance=0;
  double lowering=crouch*cfg.lower+(1-crouch)*stance*cfg.attackDrop;
  // Bend at the torso in the body's horizontal direction. Keep mouse rotation
  // untouched. The extra eye displacement vanishes at level pitch and above.
  double down=camera.q.downward();
  const double lookWeight=(1-crouch)*stance*down*down*(3.-2.*down);
  target=target+body*(cfg.lookReach*lookWeight);
  target.y-=lowering+cfg.lookDrop*lookWeight;
  // Attribute only the existing lean-drop component through the EXACT same
  // temporal alpha and vector speed bound as the original dynamic filter.
  // Passive stance and look-down/crouch lowering stay separate and unchanged.
  if(reset){dynamic=target;filteredLeanDrop=lean*cfg.drop;}
  else{
   const double alpha=blend(.036);
   const Vec change=(target-dynamic)*alpha;
   const double n=change.length(),maxChange=6.*dt;
   const double fraction=n>maxChange?maxChange/n:1.;
   dynamic=dynamic+change.bound(maxChange);
   filteredLeanDrop+=(lean*cfg.drop-filteredLeanDrop)*alpha*fraction;
  }
  Vec correction=anchor+dynamic;
  // Use only known land locomotion, and stay out of crouch/combat/water and
  // their filtered transitions. Preserve original lag state even during relief.
  const bool stairEligible=cfg.vertical&&!reset&&id==0x22&&(requested==4||requested==7)&&
                           !combat&&crouch<.03&&stance<.03&&wet<.01&&
                           v.dot(look)>.35&&v.dot(look)>.50*speed;
  const double stairWeight=stairs.observe(stairEligible,step,priorRate,look,dt);
  // Armed/passive combat stance can coexist with ordinary walking (as recorded
  // on the user's actual stairs). Do not veto locomotion because of stance;
  // preserve its original lowering, and still exclude attack-specific profiles.
  const bool steepEligible=cfg.vertical&&!reset&&id==0x22&&(requested==4||requested==7)&&
                           crouch<.03&&wet<.01&&v.dot(look)>.35&&v.dot(look)>.50*speed;
  const double steepWeight=steep.observe(steepEligible,step,look,delta.y+cfg.gap,dt);
  steepSprint=updateSteepSprintFactor(steepSprint,steepEligible,steep.engaged&&steep.supported,requested,cfg.lift,run,steepWeight,dt);
  if(cfg.vertical){
   // Cancel native relative-height noise in this frame, independently of
   // the slower posture filter. Smooth small height steps in world space.
   verticalLag=std::clamp((verticalLag-step.y)*(1-blend(.055)),-.13,.13);
   const double lagWeight=unit((speed-1.)/2.);
   correction.y+=lowering+std::clamp(delta.y+cfg.gap-lowering,-cfg.limit,cfg.limit)
                +verticalLag*lagWeight;
   // Suppress only the negative ascent lag, and cancel at most 6 cm of
   // actual negative lean/drop. This cannot create a positive dynamic lean or
   // exceed the configured native gap clamp. Positive descent lag is unchanged.
   const double discreteRelief=stairWeight>0.&&verticalLag<0.?stairWeight*(-std::min(0.,verticalLag)*lagWeight+
                           std::min({.06,lean*cfg.drop,std::max(0.,-dynamic.y)})):0.;
   double steepBase=0.,steepExtra=0.;
   if(steepWeight>0.){
    // Approximate the eye's forward terrain lead, using its current relative
    // horizontal offset and movement alignment (not a collision/raycast).
    const double alignment=unit(v.dot(look)/std::max(.01,speed));
    const double lead=std::max(0.,(correction-delta).dot(look))*alignment;
    steepBase=steepAscentRelief(steepWeight,steep.grade,lead,filteredLeanDrop,verticalLag,lagWeight);
    steepExtra=steepSprintRelief(steepWeight,steepSprint,alignment,cfg.stairSprint);
   }
   // A discrete riser and a sustained steep ascent must never add together.
   correction.y+=adjustedAscentRelief(discreteRelief,steepBase,steepExtra,cfg.stairHeight,cfg.stairSprint);
  }
  // Calibrate the settled eye height even when the native gap correction is saturated.
  correction.y+=crouch*cfg.crouchTrim;
  // Backward travel is relative to the horizontal view. The actor can
  // face the opposite way and pitched views must not change eye height.
  const bool eligible=visualBody&&id==0x22&&(requested==4||requested==7);
  const double pace=eligible?std::clamp(-step.dot(look)/dt,-30.,30.):0.;
  reverseSpeed+=(pace-reverseSpeed)*blend(.045);
  const double backAngle=unit((-v.dot(look)/std::max(.01,speed)-.20)/.50);
  const double weight=eligible?unit((reverseSpeed-.20)/.80)*backAngle:0.;
  // Ease distances in camera space, so turning the view adds no sideways lag.
  const double backReach=requested==7?cfg.backRun:cfg.backWalk;
  const double drop=requested==7?cfg.backDrop:0.;
  reverseForward+=(backReach*weight-reverseForward)*blend(.08);
  reverseDown+=(drop*weight-reverseDown)*blend(.08);
  correction=correction+look*reverseForward;
  correction.y-=reverseDown;
  // The building camera stays upright even for a horizontal swimmer.
  // Move the eye target along the body, keeping mouse rotation independent.
  bool swimming=water(requested);
  if(swimming){
   bool diving=requested==0x18;
   double stroke=unit((speed-.25)/1.20);
   double reach=diving?cfg.diveReach:cfg.swimReach*(.2+.8*stroke);
   double slope=diving?std::clamp(std::atan2(rate.y,std::max(1.5,speed)),-.65,.65):0.;
   Vec side{body.z,0,-body.x};
   Vec goal=body*(reach*std::cos(slope))+side*(diving?cfg.diveSide:cfg.swimSide);
   goal.y=cfg.gap-(diving?cfg.diveDrop:cfg.swimDrop)+reach*std::sin(slope);
   // Follow measured body yaw during a confirmed turn. Filtering a long
   // world-space lever arm would leave the eyes behind the swimmer.
   if(waterTurn&&waterHeading.dot(body)>.96){
    Vec oldSide{waterHeading.z,0,-waterHeading.x};
    waterEye=body*waterEye.dot(waterHeading)+side*waterEye.dot(oldSide)+Vec{0,waterEye.y,0};
   }
   waterHeading=body;
   if(wet==0)waterEye=goal;
   else waterEye=waterEye+((goal-waterEye)*blend(.10)).bound(4.*dt);
  }
  else waterHeading={};
  if(reset)wet=swimming?1.:0.;
  else wet+=std::clamp(((swimming?1.:0.)-wet)*blend(.135),-4.*dt,4.*dt);
  if(wet<.00001)wet=0;
  if(wet>.99999)wet=1;
  correction=correction+(delta+anchor+waterEye-correction)*wet;
  tilt+=(cfg.pitch*crouch+cfg.run*run-tilt)*blend(.075);
  camera.x+=std::llround(correction.x*scale);
  camera.y+=std::llround(correction.y*scale);
  camera.z+=std::llround(correction.z*scale);
  camera.q=camera.q.down(tilt);
  return true;
 }
};
}
