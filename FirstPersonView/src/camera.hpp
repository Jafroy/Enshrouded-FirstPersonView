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
struct Motion {
 Vec previous{},dynamic{},rate{},waterEye{},waterHeading{};
 double crouch=0,tilt=0,stance=0,verticalLag=0,wet=0;
 double reverseSpeed{},reverseForward{},reverseDown{};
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
  if(reset)dynamic=target;
  else dynamic=dynamic+((target-dynamic)*blend(.036)).bound(6.*dt);
  Vec correction=anchor+dynamic;
  if(cfg.vertical){
   // Cancel native relative-height noise in this frame, independently of
   // the slower posture filter. Smooth small height steps in world space.
   verticalLag=std::clamp((verticalLag-step.y)*(1-blend(.055)),-.13,.13);
   correction.y+=lowering+std::clamp(delta.y+cfg.gap-lowering,-cfg.limit,cfg.limit)
                +verticalLag*unit((speed-1.)/2.);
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
