// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "link/aim.hpp"
#include "link/runtime.hpp"
#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>
namespace linkworld {
namespace {
struct Profile {double range,radius;const char* color;};
std::optional<Profile> profile(std::string_view spell){
  // shared-state-v1 server/magic.py: straight flight and explicit hit radii.
  if(spell=="fireball")return Profile{36,.24,"#FF823A"};
  if(spell=="frost")return Profile{32,.17,"#83E5FF"};
  if(spell=="lightning")return Profile{34,.12,"#C8BEFF"};
  return std::nullopt;
}
struct Volume {double height,radius;};
std::optional<Volume> volume(std::string_view kind){
  if(kind=="slime")return Volume{.7,.9};
  if(kind=="wolf")return Volume{1,1.05};
  if(kind=="golem")return Volume{1.4,1.3};
  if(kind=="warden")return Volume{1.9,1.75};
  return std::nullopt;
}
bool bounded(Vec3 value){return std::all_of(value.begin(),value.end(),[](double n){return std::isfinite(n)&&std::abs(n)<=1000000;});}
Vec3 add(Vec3 a,Vec3 b){for(int i=0;i<3;++i)a[i]+=b[i];return a;}
Vec3 sub(Vec3 a,Vec3 b){for(int i=0;i<3;++i)a[i]-=b[i];return a;}
Vec3 scale(Vec3 a,double s){for(auto& n:a)n*=s;return a;}
double dot(Vec3 a,Vec3 b){double n=0;for(int i=0;i<3;++i)n+=a[i]*b[i];return n;}
std::optional<Vec3> unit(Vec3 value){
  if(!bounded(value))return std::nullopt;
  const double length=std::hypot(value[0],value[1],value[2]);
  if(!std::isfinite(length)||length<1e-9)return std::nullopt;
  return scale(value,1/length);
}
std::optional<double> sphere(const VrRay& ray,Vec3 center,double radius,double maximum){
  const auto offset=sub(ray.origin,center);
  const auto c=dot(offset,offset)-radius*radius;
  if(c<=0)return 0.;
  const auto b=dot(offset,ray.direction),discriminant=b*b-c;
  if(discriminant<0)return std::nullopt;
  const double distance=-b-std::sqrt(discriminant);
  if(distance<0||distance>maximum)return std::nullopt;
  return distance;
}
struct Pick {double distance;std::string id;};
Pick pick(const Value::Array& monsters,const VrRay& ray,double maximum,double expansion){
  Pick nearest{maximum,{}};
  // Server ground clipping is the plane Y=0. Render-only scenery cannot claim
  // a collision when the server has no corresponding hit volume.
  if(ray.direction[1]<-1e-9&&ray.origin[1]>=0){
    const double ground=-ray.origin[1]/ray.direction[1];
    if(ground>=0&&ground<=nearest.distance)nearest.distance=ground;
  }
  for(const auto& entry:monsters){
    const auto& monster=entry.map();
    if(!monster.at("active").boolean()||monster.at("hp").number()<=0)continue;
    const auto shape=volume(monster.at("kind").string());
    if(!shape)continue;
    const auto position=valueVec3(monster.at("position"));
    if(!bounded(position))continue;
    const Vec3 center{position[0],shape->height,position[2]};
    if(const auto hit=sphere(ray,center,shape->radius+expansion,nearest.distance)){
      nearest.distance=*hit;nearest.id=monster.at("id").string();
    }
  }
  return nearest;
}
}
SpellAim spellAim(const Value::Map* snapshot,const std::string& spell,const VrRay& input,bool inputReady,bool menuOpen) noexcept {
  SpellAim result;
  if(!snapshot||!inputReady||menuOpen||!bounded(input.origin))return result;
  const auto definition=profile(spell);
  const auto forward=unit(input.direction);
  if(!definition||!forward)return result;
  try{
    const auto& self=snapshot->at("self").map();
    const auto hp=self.at("hp").number();
    if(!self.at("active").boolean()||!std::isfinite(hp)||hp<=0)return result;
    const auto accepted=valueVec3(self.at("position"));
    if(!bounded(accepted))return result;
    const auto& monsters=snapshot->at("monsters").array();
    if(monsters.size()>24)return result;
    const VrRay pointer{input.origin,*forward};
    const auto desired=pick(monsters,pointer,definition->range+.4,0);
    const auto target=add(pointer.origin,scale(pointer.direction,desired.distance));
    // The server constructs the spell from accepted player pose, not hand pose.
    // Converge on the chosen controller point before reproducing its spawn offset.
    const Vec3 base{accepted[0],std::max(.2,accepted[1]-.25),accepted[2]};
    const auto converged=unit(sub(target,base));
    const auto direction=converged.value_or(*forward);
    auto origin=add(base,scale(direction,.4));origin[1]=std::max(.05,origin[1]);
    const auto predicted=pick(monsters,{origin,direction},definition->range,definition->radius);
    result.valid=true;result.enemyHit=!predicted.id.empty();
    result.pointerOrigin=pointer.origin;result.origin=origin;result.direction=direction;
    result.point=add(origin,scale(direction,predicted.distance));
    result.range=definition->range;result.distance=predicted.distance;
    result.targetId=predicted.id;result.color=result.enemyHit?"#FF6B55":definition->color;
    return result;
  }catch(...){return {};}
}
SpellAim spellAim(const Runtime& runtime,const VrRay& ray,bool inputReady) noexcept {
  try{
    if(runtime.world().id!="link-game")return {};
    const auto& selected=runtime.find("magic_control").state.at("selected").string();
    const bool menu=runtime.find("journey_hud").state.at("statusOpen").boolean();
    return spellAim(runtime.sharedState(),selected,ray,inputReady,menu);
  }catch(...){return {};}
}
} // namespace linkworld
