// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "link/aim.hpp"
#include "link/runtime.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
namespace {
using namespace linkworld;
void check(bool okay,const char* reason){if(!okay)throw std::runtime_error(reason);}
bool near(double a,double b,double epsilon=1e-8){return std::abs(a-b)<=epsilon;}
bool near(Vec3 a,Vec3 b,double epsilon=1e-8){for(int i=0;i<3;++i)if(!near(a[i],b[i],epsilon))return false;return true;}
Vec3 plus(Vec3 a,Vec3 b){for(int i=0;i<3;++i)a[i]+=b[i];return a;}
Vec3 scale(Vec3 a,double s){for(auto& n:a)n*=s;return a;}
Vec3 normalized(Vec3 a){return scale(a,1/std::hypot(a[0],a[1],a[2]));}
Value::Map snapshot(Vec3 eye={0,1.65,0},Value::Array monsters={}){
 return {{"self",Value::Map{{"active",true},{"hp",100},{"position",vecValue(eye)}}},{"monsters",std::move(monsters)}};
}
Value monster(const char* id,Vec3 p,const char* kind="slime",bool active=true,double hp=100){
 return Value::Map{{"id",id},{"kind",kind},{"position",vecValue(p)},{"active",active},{"hp",hp}};
}
void assertPath(const SpellAim& aim){
 check(aim.valid,"Expected a valid spell preview");
 check(near(std::hypot(aim.direction[0],aim.direction[1],aim.direction[2]),1),"Cast intent must be normalized");
 check(near(aim.point,plus(aim.origin,scale(aim.direction,aim.distance))),"Reticle must lie on the exact simulated cast ray");
 check(aim.distance>=0&&aim.distance<=aim.range,"Reticle must obey actual spell travel range");
 check(aim.origin[1]>=.05&&std::isfinite(aim.distance),"Server spawn ground clamp must be preserved");
}
}
int main(){
 try{
  using namespace linkworld;
  const VrRay forward{{0,1.4,0},{0,0,-1}};
  auto state=snapshot();
  auto fire=spellAim(&state,"fireball",forward);assertPath(fire);
  check(near(fire.origin,{0,1.4,-.4})&&near(fire.point,{0,1.4,-36.4})&&near(fire.range,36),"No-hit fireball must retain server spawn and full36m range");
  check(!fire.enemyHit&&fire.targetId.empty()&&fire.color=="#FF823A","Empty space has ordinary spell color and no claimed target");
  const auto frost=spellAim(&state,"frost",forward),lightning=spellAim(&state,"lightning",forward);assertPath(frost);assertPath(lightning);
  check(near(frost.range,32)&&frost.color=="#83E5FF"&&near(lightning.range,34)&&lightning.color=="#C8BEFF","Spell-specific range and tint must match server definitions");
  check(!spellAim(&state,"heal",forward).valid&&!spellAim(&state,"melee",forward).valid&&!spellAim(&state,"unknown",forward).valid,"Healing, sword and unsupported spells cannot show an offensive reticle");
  check(!spellAim(nullptr,"fireball",forward).valid&&!spellAim(&state,"fireball",forward,false).valid&&!spellAim(&state,"fireball",forward,true,true).valid,"Missing snapshot, unfocused/untracked input and open menu must hide aiming");
  state["self"].map()["hp"]=0;check(!spellAim(&state,"fireball",forward).valid,"Dead characters cannot aim");
  state["self"].map()["hp"]=100;state["self"].map()["active"]=false;check(!spellAim(&state,"fireball",forward).valid,"Inactive characters cannot aim");
  state=snapshot();auto invalid=forward;invalid.direction={0,0,0};check(!spellAim(&state,"fireball",invalid).valid,"Degenerate input direction must hide aiming");
  invalid=forward;invalid.direction[0]=std::numeric_limits<double>::quiet_NaN();check(!spellAim(&state,"fireball",invalid).valid,"NaN direction cannot propagate to renderers");
  invalid=forward;invalid.origin[1]=std::numeric_limits<double>::infinity();check(!spellAim(&state,"fireball",invalid).valid,"Infinite tracking origin cannot propagate to renderers");
  state["self"].map()["position"]=vecValue({0,std::numeric_limits<double>::quiet_NaN(),0});check(!spellAim(&state,"fireball",forward).valid,"Invalid accepted player pose cannot produce a preview");
  state=snapshot({0,.95,0},{monster("slime_near",{0,0,-5}),monster("slime_far",{0,0,-9})});
  const VrRay level{{0,.7,0},{0,0,-1}};
  fire=spellAim(&state,"fireball",level);assertPath(fire);
  check(fire.enemyHit&&fire.targetId=="slime_near"&&fire.color=="#FF6B55"&&near(fire.distance,3.46),"Nearest active monster uses server-expanded hit radius and targetfeedback tint");
  state=snapshot({0,.95,0},{monster("behind",{0,0,2}),monster("inactive",{0,0,-2},"slime",false),monster("dead",{0,0,-3},"slime",true,0),monster("live",{0,0,-8})});
  fire=spellAim(&state,"fireball",level);check(fire.enemyHit&&fire.targetId=="live","Behind, dead and inactive monsters must not steal the target");
  state=snapshot({0,.95,0},{monster("far",{0,0,-40})});fire=spellAim(&state,"fireball",level);
  check(!fire.enemyHit&&near(fire.distance,36),"A volume wholly beyond actual range cannot highlight as a hit");
  state=snapshot({0,.95,0},{monster("graze",{1.1,0,-5})});
  fire=spellAim(&state,"fireball",level);const auto narrow=spellAim(&state,"frost",level);
  check(fire.enemyHit&&!narrow.enemyHit,"Preview must account for the different fireball and frost collision radii");
  state=snapshot({0,1.65,0},{monster("parallax",{.4,0,-8})});
  const VrRay hand{{.4,1.1,0},{0,0,-1}};fire=spellAim(&state,"fireball",hand);assertPath(fire);
  const double chosen=8-std::sqrt(.9*.9-.4*.4);const auto expected=normalized({.4,-.3,-chosen});
  check(fire.enemyHit&&fire.targetId=="parallax"&&near(fire.direction,expected),"Offset hand aiming must converge from accepted server base onto the selected point");
  auto base=Vec3{0,1.4,0};auto expectedOrigin=plus(base,scale(fire.direction,.4));expectedOrigin[1]=std::max(.05,expectedOrigin[1]);
  check(near(fire.origin,expectedOrigin)&&near(fire.pointerOrigin,hand.origin),"Controller origin and authoritative cast origin must remain distinct");
  const auto rotated=vrControllerRay(VrRig{},{{0,.7,0},vrQuaternionFromYaw(-1.5707963267948966)});
  check(rotated.has_value(),"Controller yaw fixture must produce a valid ray");
  state=snapshot({0,.95,0},{monster("right",{8,0,0}),monster("head_forward",{0,0,-5})});
  fire=spellAim(&state,"fireball",*rotated);assertPath(fire);
  check(fire.targetId=="right"&&fire.direction[0]>.99,"Controller aim must follow actual hand yaw independently from camera forward");
  state=snapshot();fire=spellAim(&state,"fireball",{{0,1.4,0},{0,-1,-1}});assertPath(fire);
  check(!fire.enemyHit&&near(fire.point[1],0),"Ground-clipped trajectory must put its reticle on server floor Y0");
  state=snapshot({0,.1,0});fire=spellAim(&state,"fireball",{{0,.2,0},{0,-1,0}});assertPath(fire);
  check(near(fire.origin[1],.05)&&near(fire.point[1],0)&&near(fire.distance,.05),"Low downward casts must reproduce both server base and final spawn clamps");
  state=snapshot({0,.95,0},{monster("inside",{0,0,0})});fire=spellAim(&state,"fireball",level);assertPath(fire);
  check(fire.enemyHit&&near(fire.distance,0),"Starting inside an actual hit volume must remain finite at zero travel");
  state=snapshot({0,.95,0},{monster("height",{0,17,-5})});fire=spellAim(&state,"fireball",level);
  check(fire.targetId=="height","Server profile uses fixed kind height rather than render or monster pose Y");
  auto original=state;spellAim(&state,"fireball",level);check(state==original,"Aiming is presentation only and cannot mutate shared state");
  Value::Array tooMany;for(int i=0;i<25;++i)tooMany.push_back(monster("extra",{0,0,-5}));state=snapshot({0,1.65,0},std::move(tooMany));
  check(!spellAim(&state,"fireball",forward).valid,"Unbounded monster collections must not enter the per-frame preview");
  auto world=std::make_shared<World>();world->id="link-game";
  NodeDefinition magic;magic.id="magic_control";magic.kind=Kind::Component;magic.state={{"selected","fireball"}};
  NodeDefinition hud;hud.id="journey_hud";hud.kind=Kind::Component;hud.state={{"statusOpen",false}};
  world->nodes={magic,hud};Runtime runtime(world);runtime.setSharedState(snapshot());
  check(spellAim(runtime,forward).valid,"Runtime adapter must use the actual selected spell and shared snapshot");
  runtime.find("journey_hud").state["statusOpen"]=true;check(!spellAim(runtime,forward).valid,"Runtime menu state must hide the reticle");
  runtime.find("journey_hud").state["statusOpen"]=false;runtime.find("magic_control").state["selected"]="heal";
  check(!spellAim(runtime,forward).valid,"Runtime healing selection must hide the reticle");
  std::cout<<"PASS spell aim: controller yaw, accepted-pose parallax, actual spell spawn/ranges/hit volumes, ground, first target, menu/death/tracking guards; snapshot preview only\n";
  return 0;
 }catch(const std::exception& error){std::cerr<<"FAIL spell aim: "<<error.what()<<'\n';return 1;}
}
