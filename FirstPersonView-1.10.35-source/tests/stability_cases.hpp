#pragma once
// Regression for short irregular grade bursts (derived from the aggregate
// rocky-incline measurements, not raw user trace rows or world data).
namespace stability_cases {
inline Vec rootStep(int hz,double speed,double grade){return {0,grade*speed/hz,speed/hz};}
inline double sample(SteepAscent& gate,int hz,double slope,double deficit=.20,double speed=5.){
 return gate.observe(true,rootStep(hz,speed,slope),{0,0,1},deficit,1./hz);
}
inline void gateChecks(int hz){
 SteepAscent gate{};
 // Strict entrance. Old continuation range and a marginal native gap are not
 // criteria for a fresh activation; neither may accumulate entry evidence.
 for(int i=0;i<2*hz;++i)CHECK(sample(gate,hz,.82)==0.&&!gate.engaged);
 for(int i=0;i<2*hz;++i)CHECK(sample(gate,hz,1.,.045)==0.&&!gate.engaged);
 for(int i=0;i<2*hz;++i)CHECK(sample(gate,hz,1.24)==0.&&!gate.engaged);
 gate={};
 // An accepted near-1 grade climb needs at least .10s, .22m rise and
 // three distinct physical steps. Do not equate render ticks and samples.
 int activation=0;
 for(int i=1;i<=hz;++i){
  auto w=sample(gate,hz,1.);
  if(gate.engaged){activation=i;CHECK(w>0);break;}
  CHECK(w==0);
 }
 CHECK(activation>=3&&activation/double(hz)>=.100-1e-10&&5.*activation/hz>=.22-1e-10&&activation/double(hz)<.17);
 for(int i=0;i<hz;++i)sample(gate,hz,1.);
 CHECK(gate.engaged&&gate.weight>.999&&gate.grade>.98&&gate.grade<1.02);
 // The wider continuation band is only available after entry. Marginal
 // native deficit and supported weak grade remain stable once confirmed.
 for(int i=0;i<hz/5;++i){
  double before=gate.weight;sample(gate,hz,.80,.045);
  CHECK(gate.engaged&&gate.weight+1e-10>=before);
 }
 for(int i=0;i<hz/4;++i)sample(gate,hz,1.);
 // One isolated weak but positive physical sample should not reset the
 // confirmed ascent. Grace is bounded and does not change grade/evidence.
 const double before=gate.weight,grade=gate.grade;
 sample(gate,hz,.65,.040);
 CHECK(gate.engaged&&gate.weight+1e-10>=before&&gate.grade==grade);
 for(int i=0;i<hz/5;++i){sample(gate,hz,1.);CHECK(gate.engaged&&gate.weight>.99);}
 // No unlimited grace: sustained weak support exits after the 80ms grace
 // and cannot rearm even while the residual weight is decaying.
 int release=0;
 for(int i=1;i<hz;++i){
  sample(gate,hz,.65,.040);
  if(!gate.engaged){release=i;break;}
 }
 CHECK(release>0&&release/double(hz)>.080-1e-10&&release/double(hz)<.080+2./hz);
 double residual=gate.weight;
 for(int i=0;i<2*hz;++i){
  sample(gate,hz,.65,.040);CHECK(!gate.engaged&&gate.weight<=residual+1e-10);residual=gate.weight;
 }
 CHECK(gate.weight==0.);
 // Fresh strong evidence is required again after a grace release.
 sample(gate,hz,1.);CHECK(!gate.engaged&&gate.weight==0.);
 for(int i=0;i<hz;++i)sample(gate,hz,1.);
 CHECK(gate.engaged&&gate.weight>.999);
 // Duplicate render poses maintain a physical climb briefly, not start one
 // out of nothing. An actual descent or side step cancels immediately.
 for(int i=0;i<std::max(1,hz/20);++i){
  double w=gate.observe(true,{}, {0,0,1},.20,1./hz);
  CHECK(gate.engaged&&w>.99);
 }
 CHECK(gate.observe(true,{0,-.02,5./hz},{0,0,1},.20,1./hz)==0.&&!gate.engaged);
 for(int i=0;i<hz;++i)CHECK(gate.observe(true,{}, {0,0,1},.20,1./hz)==0.&&!gate.engaged);
 for(int i=0;i<hz;++i)sample(gate,hz,1.);
 CHECK(gate.engaged);
 CHECK(gate.observe(true,{.10,.10,0},{0,0,1},.20,1./hz)==0.&&!gate.engaged);
 for(int i=0;i<hz;++i)sample(gate,hz,1.);
 CHECK(gate.engaged);
 CHECK(gate.observe(false,rootStep(hz,5.,1.),{0,0,1},.20,1./hz)==0.&&!gate.engaged);
 // Landing remains a smooth decay, not a held steep ascent on flat terrain.
 for(int i=0;i<hz;++i)sample(gate,hz,1.);
 CHECK(gate.engaged);double last=gate.weight;
 sample(gate,hz,0.,.20);
 CHECK(!gate.engaged&&gate.weight<last);
 for(int i=0;i<2*hz;++i){last=gate.weight;sample(gate,hz,0.,0.);CHECK(!gate.engaged&&gate.weight<=last+1e-10);}
 CHECK(gate.weight==0.);
}
inline void rockyCases(int hz,bool repeated,bool armed,Id id,Settings cfg=stair_cases::userSettings()){
 steep_cases::Pair pair(cfg);
 const int stride=steep_cases::strideFor(hz,repeated);
 const double physics=double(stride)/hz;
 // The actual rocky trace's strongest continuous near 0.85–1.25 grade
 // episode was 64ms. Even at another sampling rate, these short bursts
 // cannot pass the ≥100ms entrance. High spikes and shallow runs separate
 // the bursts. Real true-stair plateau tests follow in steep_cases.
 auto span=[&](double slope,double seconds,double speed){
  int physicalCount=std::max(1,int(std::floor(seconds/physics+1e-7)));
  const double gap=1.75-.0417*speed*slope;
  for(int n=0;n<physicalCount;++n){
   auto r=pair.frame(hz,id,{0,slope*speed*physics,speed*physics},gap,-.083,armed,true);
   CHECK(!r.engaged&&r.weight==0&&r.gain==0);
   for(int dup=1;dup<stride;++dup){
    r=pair.frame(hz,id,{},gap,-.083,armed,true);
    CHECK(!r.engaged&&r.weight==0&&r.gain==0);
   }
  }
 };
 span(.47,1.0,5.);
 for(int round=0;round<6;++round){
  const double speed=round%2?6.2:3.9;
  span(.58,.14,speed);span(1.02,.064,speed);span(.68,.08,speed);
  span(1.48,.05,speed);span(.49,.12,speed);span(.88,.057,speed);
  span(1.38,.05,speed);span(.63,.12,speed);
 }
 span(.82,.5,5.);span(.45,.5,5.);
 CHECK(pair.maxGain==0);
}
inline void sprintChecks(int hz){
 auto extra=[](const steep_cases::Pair& p,double alignment=1.){return steepSprintRelief(p.camera.steep.weight,p.camera.steepSprint,alignment);};
 // Standing/walking profile stays at the accepted base relief.
 steep_cases::Pair pair;auto w=steep_cases::ascend(pair,hz,4,5.,true,false);
 CHECK(w.engaged&&std::abs(w.gain-.382273)<.0002&&extra(pair)==0.);
 auto first=pair.frame(hz,7,{0,8./hz,8./hz},1.42,-.135,false,false);
 CHECK(first.engaged&&extra(pair)<.04);
 double previous=extra(pair);
 for(int i=0;i<2*hz;++i){
  auto r=pair.frame(hz,7,{0,8./hz,8./hz},1.42,-.135,false,false);
  const double e=extra(pair);CHECK(r.engaged&&e>=previous-1e-8&&e<=.12+1e-10);previous=e;
 }
 CHECK(previous>.119&&pair.camera.steepSprint>.99);
 // Switching back to walk while still ascending smoothly releases only
 // the sprint component; ordinary established walking is unchanged.
 auto back=pair.frame(hz,4,{0,5./hz,5./hz},1.54,-.083,true,false);
 CHECK(back.engaged&&extra(pair)>0&&extra(pair)<previous&&previous-extra(pair)<.04);
 previous=extra(pair);
 for(int i=0;i<2*hz;++i){
  auto r=pair.frame(hz,4,{0,5./hz,5./hz},1.54,-.083,true,false);
  CHECK(r.engaged&&extra(pair)<=previous+1e-9);previous=extra(pair);
 }
 auto settled=pair.frame(hz,4,{0,5./hz,5./hz},1.54,-.083,true,false);
 CHECK(extra(pair)==0&&std::abs(settled.gain-.382273)<.0002);
 // A run profile without actual sprint speed, or with lift disabled,
 // must not receive the new bonus even when the incline is confirmed.
 {
  steep_cases::Pair slow;auto r=steep_cases::ascend(slow,hz,7,4.,false,false);
  CHECK(r.engaged&&extra(slow)==0&&r.gain<=.41+1e-7);
 }
 {
  Settings cfg=stair_cases::userSettings();cfg.lift=false;steep_cases::Pair off(cfg);
  auto r=steep_cases::ascend(off,hz,7,8.,false,false);
  CHECK(r.engaged&&extra(off)==0&&r.gain<=.41+1e-7);
 }
 {
  steep_cases::Pair flat;steep_cases::prime(flat,hz,7,8.,false,false);CHECK(extra(flat)==0&&flat.maxGain==0);
 }
 // A weak positive grace sample can preserve the base ascent while the
 // optional sprint bonus releases. It must not be re-confirmed from grace.
 {
  steep_cases::Pair run;auto r=steep_cases::ascend(run,hz,7,8.,false,false);
  CHECK(r.engaged&&extra(run)>.119&&run.camera.steep.supported);
  const double prior=extra(run),baseWeight=run.camera.steep.weight;
  auto weak=run.frame(hz,7,{0,.65*8./hz,8./hz},1.42,-.135,false,false);
  CHECK(weak.engaged&&!run.camera.steep.supported&&run.camera.steep.weight>=baseWeight-1e-10&&extra(run)<prior);
  const double during=extra(run);auto recovered=run.frame(hz,7,{0,8./hz,8./hz},1.42,-.135,false,false);
  CHECK(recovered.engaged&&run.camera.steep.supported&&extra(run)>during);
 }
 // Actual trace had a rapid look turn while still moving uphill. Taper
 // just the sprint component before the base detector's existing angle reset.
 {
  steep_cases::Pair run;auto r=steep_cases::ascend(run,hz,7,8.,false,false);
  CHECK(r.engaged&&extra(run)>.119);
  double prev=extra(run);
  for(double alignment:{.901,.772,.596,.342}){
   const double yaw=std::acos(alignment)*180./std::numbers::pi;
   run.frame(hz,7,{0,8./hz,8./hz},1.42,-.135,false,false,0.,yaw);
   const double e=extra(run,alignment);
   CHECK(e<=prev+1e-8&&prev-e<.065);prev=e;
  }
  CHECK(extra(run,.342)==0.&&run.camera.steepSprint==0.);
 }
 // Descending, leaving the eligible profile or a reset must zero the extra
 // immediately, even when running relief was at full strength.
 {
  steep_cases::Pair run;auto r=steep_cases::ascend(run,hz,7,8.,false,false);
  CHECK(r.engaged&&extra(run)>.119);
  run.frame(hz,7,{0,-.08,8./hz},1.95,-.135,false,true);
  CHECK(extra(run)==0&&run.camera.steepSprint==0);
 }
 for(Id next:{Id(0x11),Id(0x17),Id(0x18),Id(0x0c),Id(6)}){
  steep_cases::Pair run;auto r=steep_cases::ascend(run,hz,7,8.,false,false);
  CHECK(r.engaged&&extra(run)>.119);
  run.frame(hz,next,{0,.2,8./hz},1.42,-.135,true,true);
  CHECK(extra(run)==0&&run.camera.steepSprint==0);
 }
}
inline void tests(){
 for(int hz:{30,60,144}){
  gateChecks(hz);sprintChecks(hz);
  for(bool repeated:{false,true})for(bool armed:{false,true})for(Id id:{Id(4),Id(7)})rockyCases(hz,repeated,armed,id);
  // Preserve the established r31 steady-state relief, including the actual
  // 5/8mps climb and a native gap lag. Existing steep_cases also covers all
  // 24 combinations and exact paired behavior outside the ascent.
  for(Id id:{Id(4),Id(7)}){
   steep_cases::Pair pair;const double speed=id==7?8.:5.;
   auto state=steep_cases::ascend(pair,hz,id,speed,true,false);
   const double expected=id==7?.530:.382273;
   CHECK(state.engaged&&state.weight>.999&&std::abs(state.gain-expected)<.0002);
   std::cout<<"Stable ascent "<<hz<<"Hz profile "<<int(id)<<" preserved steady relief "<<state.gain*1000<<"mm\n";
  }
 }
 std::cout<<"OK rocky slope regression: strict ≥100ms entry, short weak grace only after engagement, no rearm, exact mild/rock bursts/descent, accepted walking stair plateau, explicit +12cm full sprint, bounded transitions/exclusions preserved at 30/60/144Hz\n";
}
} // namespace stability_cases
