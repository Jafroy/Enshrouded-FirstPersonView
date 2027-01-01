#pragma once
#include "camera.hpp"

namespace fpv {
constexpr bool turnProfile(Id id){
 return id==4||id==7||id==0x10||id==0x11||water(id);
}
inline double yawGap(Vec from,Vec to){
 return std::atan2(from.z*to.x-from.x*to.z,from.dot(to))*180./std::numbers::pi;
}
inline Rotation worldYaw(Rotation q,double degrees){
 const double a=degrees*std::numbers::pi/360.,s=std::sin(a),c=std::cos(a);
 // World Y pre-multiplication keeps native pitch and roll.
 return {float(c*q.x+s*q.z),float(c*q.y+s*q.w),float(c*q.z-s*q.x),float(c*q.w-s*q.y)};
}
struct TurnView {
 uint32_t entity{},generation{};
 Id profile{};
 Transform root{};
 Vec look{};
 double time{};
 Vec visual{};
 bool valid(double now)const{
  return entity&&turnProfile(profile)&&root.q.valid()&&now>=time&&now-time<=.1&&
         std::abs(look.length()-1.)<.001&&look.y==0;
 }
 bool consistent(const Transform& current)const{
  return current.q.valid()&&(current.pos()-root.pos()).length()<=.6&&
         current.q.heading(profile).dot(root.q.heading(profile))>.766;
 }
};
struct TurnMotor {
 uint32_t entity{},generation{};
 Id profile{};
 double stamp{},speed{},travel{},holdUntil{};
 Vec expected{};
 bool active{};
 // Integrate exactly once per camera frame. The direction near the cut at
 // +/-180 belongs to the turn in progress, not the last simulation pass.
 void advance(double error,double dt,double rate,double cut){
  if(std::abs(error)>cut&&speed*error<0)error=std::copysign(360.-std::abs(error),speed);
  const double elapsed=std::min(dt,1./30.);
  const int slices=std::max(1,int(std::ceil(elapsed*240.)));
  const double h=elapsed/slices,brake=rate/.070;
  for(int i=0;i<slices;++i){
   const double left=error-travel;
   const double stoppingSpeed=std::sqrt(2.*brake*std::abs(left));
   const double target=std::copysign(std::min(rate,stoppingSpeed),left);
   const double ramp=(std::abs(target)<std::abs(speed)?brake:rate/.045)*h;
   const double previous=speed;
   speed+=std::clamp(target-speed,-ramp,ramp);
   const double part=(previous+speed)*.5*h;
   if(part*left<=0)continue;
   if(std::abs(part)>=std::abs(left)){travel=error;speed=0;break;}
   travel+=part;
  }
 }
 // Locomotion may reorient the swimmer several times per frame.
 double followWater(const Settings& cfg,const TurnView& view,const Transform& current,double dt){
  const Vec heading=current.q.heading(profile);
  const Vec rendered=view.root.q.heading(profile);
  const bool holding=active||holdUntil>stamp;
  if(!holding){
   expected=rendered;
   if(std::abs(yawGap(rendered,view.look))<=cfg.threshold+.00001)return 0;
  }
  const double residual=yawGap(heading,expected);
  // A larger discontinuity is outside the correction budget. Give it to the game.
  if(std::abs(residual)>26.||std::abs(yawGap(rendered,expected))>26.){
   expected=heading;active=false;speed=holdUntil=travel=0;return 0;
  }
  const bool restored=std::abs(residual)>.001;
  if(active||restored)holdUntil=stamp+.15;
  if(dt==0)return restored?residual:0.;
  travel=0;
  const double error=yawGap(expected,view.look);
  // Keep the normal free-look cone in water once aligned.
  if(!active&&std::abs(error)<=cfg.threshold+.00001)return restored?residual:0.;
  if(std::abs(error)<.25){active=false;speed=0;return restored?residual:0.;}
  active=true;
  advance(error,dt,cfg.rate,155.);
  const double correction=residual+travel;
  expected=worldYaw(current.q,correction).heading(profile);
  return std::abs(correction)>.001?correction:0.;
 }
 // Keep a single facing on land. Locomotion can change the provisional
 // pose without changing the direction used to measure free look.
 double step(const Settings& cfg,const TurnView& view,const Transform& current,double now){
  if(!cfg.turn||!view.valid(now)||!view.consistent(current)){*this={};return 0;}
  const double dt=view.time-stamp;
  const bool fresh=entity!=view.entity||generation!=view.generation||
                   water(profile)!=water(view.profile)||dt<0||dt>.1;
  entity=view.entity;generation=view.generation;profile=view.profile;stamp=view.time;
  const Vec heading=current.q.heading(profile);
  if(fresh){
   expected=!water(profile)&&heading.dot(view.look)<0?view.look:heading;
   active=false;speed=travel=holdUntil=0;
   return 0;
  }
  if(water(profile))return followWater(cfg,view,current,dt);
  if(dt!=0){
   travel=0;
   const double error=yawGap(expected,view.look);
   if(std::abs(error)>cfg.threshold+.00001)active=true;
   if(active){
    if(std::abs(error)<.25){active=false;speed=0;}
    else{
     advance(error,dt,cfg.rate,177.);
     const double a=travel*std::numbers::pi/180.;
     const double s=std::sin(a),c=std::cos(a);
     expected={expected.x*c+expected.z*s,0,expected.z*c-expected.x*s};
    }
   }
  }
  const double correction=yawGap(heading,expected);
  return std::abs(correction)>.001?correction:0.;
 }
};
}
