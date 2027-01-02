#pragma once
namespace adjustable_ascent_cases {
inline void tests(){
 const Settings defaults{};
 CHECK(defaults.stairHeight==.41&&defaults.stairSprint==.12);
 // The accepted arithmetic at default must remain exactly the same for
 // every old discrete/sustained/extra combination, including zero and cap.
 for(double discrete:{0.,.003,.06,.19})for(double base:{0.,.001,.13,.382273,.41})
  for(double factor:{0.,.001,.25,.5,1.})for(double alignment:{.4,.5,.75,1.}){
   const double t=std::clamp((alignment-.50)/.50,0.,1.);
   const double oldExtra=.12*std::clamp(1.,0.,1.)*std::clamp(factor,0.,1.)*(t*t*(3.-2.*t));
   const double extra=steepSprintRelief(1.,factor,alignment,defaults.stairSprint);
   CHECK(extra==oldExtra);
   const double r32=std::max(discrete,std::min(.53,base+oldExtra));
   const double r33=adjustedAscentRelief(discrete,base,extra,defaults.stairHeight,defaults.stairSprint);
   CHECK(!std::memcmp(&r32,&r33,sizeof(double)));
  }
 CHECK(adjustedAscentRelief(.19,.41,0,0,0)==0.);
 CHECK(adjustedAscentRelief(.19,.41,.25,0,.25)==.25);
 CHECK(adjustedAscentRelief(.19,0,0,.60,.25)==.19*(.60/.41));
 CHECK(adjustedAscentRelief(.19,.41,.25,.60,.25)<=.85+1e-12);
 CHECK(steepSprintRelief(1,1,1,.25)==.25&&steepSprintRelief(1,1,1,0)==0.);
 for(int hz:{30,60,144}){
  for(bool repeated:{false,true}){
   Settings cfg=stair_cases::userSettings();
   steep_cases::Pair old(cfg);
   const double oldWalk=steep_cases::ascend(old,hz,4,5.,true,repeated).gain;
   steep_cases::Pair oldSprint(cfg);
   const double oldRun=steep_cases::ascend(oldSprint,hz,7,8.,false,repeated).gain;
   for(double base:{0.,.205,.41,.60}){
    for(double bonus:{0.,.12,.25}){
     cfg.stairHeight=base;cfg.stairSprint=bonus;
     steep_cases::Pair walk(cfg);auto w=steep_cases::ascend(walk,hz,4,5.,true,repeated);
     CHECK(w.engaged&&w.weight>0.);
     CHECK(std::abs(w.gain-oldWalk*(base/.41))<1e-7);
     steep_cases::Pair run(cfg);auto r=steep_cases::ascend(run,hz,7,8.,false,repeated);
     CHECK(r.engaged&&r.weight>0.);
     const double oldExtra=steepSprintRelief(oldSprint.camera.steep.weight,oldSprint.camera.steepSprint);
     const double newExtra=steepSprintRelief(run.camera.steep.weight,run.camera.steepSprint,1.,bonus);
     CHECK(run.camera.steep.weight==oldSprint.camera.steep.weight&&run.camera.steepSprint==oldSprint.camera.steepSprint);
     CHECK(std::abs(r.gain-((oldRun-oldExtra)*(base/.41)+newExtra))<1e-7);
     if(base==0&&bonus==0)CHECK(w.gain==0.&&r.gain==0.);
     run.frame(hz,7,{0,-.08,8./hz},1.95,-.135,false,true);
     walk.frame(hz,4,{0,-.08,5./hz},1.95,-.083,true,true);
    }
    // Scale the older discrete riser path too, so both zero truly disable
    // this local ascent relief without touching the old lag filter.
    Settings baseCfg=stair_cases::userSettings();baseCfg.stairHeight=base;baseCfg.stairSprint=.25;
    stair_cases::Pair ordinary,scaled(baseCfg);
    stair_cases::prime(ordinary,hz,4,3.5);stair_cases::prime(scaled,hz,4,3.5);
    const auto a=stair_cases::riser(ordinary,hz,4,3.5,.25),b=stair_cases::riser(scaled,hz,4,3.5,.25);
    CHECK(a.weight>0&&a.weight==b.weight&&a.gain>0.);
    CHECK(std::abs(b.gain-a.gain*(base/.41))<1e-7);
   }
   Settings maxCfg=stair_cases::userSettings();maxCfg.stairHeight=.60;maxCfg.stairSprint=.25;
   for(Id id:{Id(4),Id(7)}){
    stability_cases::rockyCases(hz,repeated,false,id,maxCfg);
    steep_cases::Pair mild(maxCfg);
    steep_cases::prime(mild,hz,id,id==7?8.:5.,false,repeated);
    steep_cases::travel(mild,hz,id,id==7?8.:5.,.65,1.52,-.083,false,2*hz,true,repeated);
   }
   maxCfg.lift=false;
   steep_cases::Pair noGlobalSprint(maxCfg);
   auto run=steep_cases::ascend(noGlobalSprint,hz,7,8.,false,repeated);
   CHECK(run.engaged&&noGlobalSprint.camera.steepSprint==0.&&run.gain<=.60+1e-7);
  }
 }
 std::cout<<"OK adjustable ascent: exact r32 default arithmetic; independent base/sprint settings, 0/half/default/max, both disabled, old discrete scaling, 30/60/144Hz, duplicates, rock/mild/down exact and global sprint gate retained\n";
}
}
