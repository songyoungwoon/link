#include "link/loader.hpp"
#include "link/model.hpp"
#include "link/runtime.hpp"
#include "link/walk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

namespace {
using namespace linkworld;
void require(bool okay,const char* message){if(!okay)throw std::runtime_error(message);}
bool near(double a,double b,double tolerance=1e-7){return std::abs(a-b)<=tolerance;}
void finiteTransform(const Transform& t){
  for(const auto& values:{t.position,t.rotation,t.scale})
    require(std::all_of(values.begin(),values.end(),[](double value){return std::isfinite(value);}),"Nexus animation produced a nonfinite transform");
}
void checkFresh(const Runtime& runtime){
  const auto& intro=runtime.find("nexus_intro").state;
  require(!intro.at("ready").boolean()&&near(intro.at("phase").number(),0),"Nexus entry reveal must restart from a fresh phase");
  const auto& gate=runtime.find("nexus_gate").state;
  require(!gate.at("charged").boolean()&&near(gate.at("interactions").number(),0),"Nexus gate must start uncharged with no prior interactions");
}
void run(){
  const auto root=std::filesystem::path(u8"" LINK_SOURCE_DIR)/"worlds";
  const auto world=loadWorld("link://local/nexus",root);
  require(world->id=="nexus","Nexus must load through its own LINK address");
  require(world->walk.has_value()&&near(world->eye[1],world->walk->eyeHeight),"Nexus entry and walking eye height must match");
  require(!world->grid,"Nexus must hide the authoring grid");
  require(!world->nodes.empty()&&world->nodes.size()<=Limits::nodes,"Nexus must fit the world node budget");
  require(!world->models.empty(),"Nexus must load its real model geometry");
  require(std::find(world->extensions.begin(),world->extensions.end(),"models-v1")!=world->extensions.end(),"Nexus model geometry requires its declared extension");
  std::size_t expectedBindings=0;
  for(const auto& node:world->nodes){
    expectedBindings+=!node.script.empty();
    if(node.kind!=Kind::Element)continue;
    if(node.geometry.type==Geometry::Type::Model){
      const auto asset=world->models.at(node.geometry.model);
      require(asset->vertices>0&&asset->triangles>0,"Nexus model geometry must contain real triangles");
    }
  }
  require(expectedBindings>0,"Nexus must have authored entry and gate behavior");
  const auto portal=std::find_if(world->portals.begin(),world->portals.end(),[](const Portal& value){return value.id=="nexus_portal";});
  require(portal!=world->portals.end()&&portal->address=="link://local/hello-world","Nexus walking portal must preserve the existing Hello World destination");
  require(enteredPortal(*world,world->eye,world->eye)==nullptr,"Standing at the entry must not force a world transition");
  Vec3 before{portal->position[0],world->walk->eyeHeight,portal->position[2]+portal->size[2]};
  Vec3 after=before;after[2]=portal->position[2]-portal->size[2];
  require(enteredPortal(*world,before,after)==&*portal,"Walking through the visible gate must enter its actual portal volume");
  require(enteredPortal(*world,before,before)==nullptr,"Gate interaction alone must not be treated as walking into the portal");

  const auto initialCounters=counters();std::vector<std::string> errors;
  const auto log=[&](bool error,const std::string& message){if(error)errors.push_back(message);};
  {
    Runtime runtime(world,log);runtime.start();checkFresh(runtime);
    require(runtime.activeBindings()==expectedBindings&&errors.empty(),"Nexus scripts must all survive initial entry");
    const auto outer=runtime.find("portal_outer").transform.rotation;
    const auto inner=runtime.find("portal_inner").transform.rotation;
    const auto planet=runtime.find("planet_orbit").transform.rotation;
    bool intermediateReveal=false,materialized=false;
    auto materialOf=[&](const char* id){const auto& nodes=runtime.nodes();auto found=std::find_if(nodes.begin(),nodes.end(),[&](const auto& node){return node.definition.id==id;});require(found!=nodes.end(),"Nexus reveal model is missing");return runtime.material(static_cast<std::size_t>(found-nodes.begin()));};
    require(materialOf("portal_outer_model").opacity<.1&&materialOf("nexus_deck").opacity==1,"Arrival must reveal the gate while keeping the walkable floor visible");
    for(int frame=0;frame<180;++frame){
      runtime.update(.05);
      const auto& intro=runtime.find("nexus_intro").state;
      const double phase=intro.at("phase").number();
      require(std::isfinite(phase)&&phase>=0&&phase<=1,"Nexus reveal phase must stay normalized");
      intermediateReveal=intermediateReveal||(phase>0&&phase<1);
      const auto opacity=materialOf("portal_outer_model").opacity;
      materialized=materialized||(opacity>.1&&opacity<.9);
      for(const auto& node:runtime.nodes())finiteTransform(node.transform);
    }
    require(intermediateReveal&&materialized&&materialOf("portal_outer_model").opacity==1&&runtime.find("nexus_intro").state.at("ready").boolean(),"Entry reveal must pass through intermediate values and finish");
    require(near(runtime.find("nexus_intro").state.at("phase").number(),1),"Completed reveal must settle at its final phase");
    require(runtime.find("portal_outer").transform.rotation!=outer&&runtime.find("portal_inner").transform.rotation!=inner,"Both portal rings must animate");
    require(runtime.find("planet_orbit").transform.rotation!=planet,"The distant orbital structure must animate");
    require(runtime.interact("gate_touch_core")=="nexus_gate","Selecting the gate core must reach its authored interaction binding");
    require(runtime.find("nexus_gate").state.at("charged").boolean()&&near(runtime.find("nexus_gate").state.at("interactions").number(),1),"Gate selection must visibly charge its persistent local state");
    runtime.update(.05);
    require(runtime.interact("gate_touch_core")=="nexus_gate"&&near(runtime.find("nexus_gate").state.at("interactions").number(),2),"Repeated gate selections must remain functional");
    require(runtime.activeBindings()==expectedBindings&&errors.empty(),"Entry reveal and gate interaction must preserve every Script binding");
    require(enteredPortal(runtime.world(),world->eye,world->eye)==nullptr,"Gate selection must leave the walking portal unentered at the arrival point");
  }
  require(counters().activeWorlds==initialCounters.activeWorlds&&counters().activeBindings==initialCounters.activeBindings,"Leaving Nexus must release Runtime and Script ownership");
  {
    Runtime reloaded(world,log);reloaded.start();checkFresh(reloaded);
    require(errors.empty(),"Reloaded Nexus must start without stale Script errors");
  }
  require(counters().activeWorlds==initialCounters.activeWorlds&&counters().activeBindings==initialCounters.activeBindings,"Reloaded Nexus must release all Runtime ownership");
  const auto greeting=loadWorld(portal->address,root);
  require(greeting->id=="hello-world","The existing Hello World must remain loadable after the new entry world");
}
}
int main(){try{run();std::cout<<"Nexus authored entry, animation, gate, walking portal and lifecycle PASS\n";return 0;}catch(const std::exception& error){std::cerr<<"Nexus test failed: "<<error.what()<<'\n';return 1;}}
