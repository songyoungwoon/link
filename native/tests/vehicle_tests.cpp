#include "link/vehicle.hpp"
#include "link/runtime.hpp"
#if defined(LINK_SOURCE_DIR)
#include "link/loader.hpp"
#include <chrono>
#include <fstream>
#endif
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace linkworld;
void check(bool v,const std::string& message){if(!v)throw std::runtime_error("vehicle test: "+message);}
bool close(double a,double b,double tolerance=1e-8){return std::abs(a-b)<tolerance;}
World carWorld(bool wall=false){
  World world;world.address="link://local/vehicle-fixture";world.extensions={"vehicle-v1"};
  NodeDefinition car;car.id="car";car.kind=Kind::Component;
  car.config={{"vehicle",Value::Map{{"mass",1200},{"boundsMin",vecValue({-1000,0,-1000})},{"boundsMax",vecValue({1000,15,1000})},
    {"crashStart",vecValue({0,0,-30})},{"brakeStart",vecValue({20,0,0})}}}};
  world.nodes.push_back(car);
  const auto part=[&](std::string id,std::string kind,Vec3 position,double mass,double strength,bool detach=true,const std::string& axle="rear",int side=0){
    NodeDefinition node;node.id=std::move(id);node.kind=Kind::Component;node.parent=0;node.transform.position=position;
    node.config={{"vehiclePart",Value::Map{{"kind",std::move(kind)},{"mass",mass},{"strength",strength},{"detach",detach},{"axle",axle},{"side",side}}}};
    world.nodes.push_back(std::move(node));
  };
  part("frame","frame",{0,.3,0},300,60000,false);
  part("engine","engine",{0,.6,-1.25},180,32000);
  part("hood","body",{0,.9,-1.5},20,6500);
  part("front_bumper","body",{0,.45,-2.15},18,3000);
  part("rear_bumper","body",{0,.45,2.15},18,3000);
  part("wheel_fl","wheel",{-.85,.34,-1.35},20,22000,true,"front",-1);
  part("wheel_fr","wheel",{.85,.34,-1.35},20,22000,true,"front",1);
  part("wheel_rl","wheel",{-.85,.34,1.35},20,22000,true,"rear",-1);
  part("wheel_rr","wheel",{.85,.34,1.35},20,22000,true,"rear",1);
  part("steering","steering",{-.3,1,-.4},4,20000,false);
  if(wall){NodeDefinition barrier;barrier.id="barrier";barrier.kind=Kind::Component;barrier.transform.position={0,1,-110};barrier.config={{"vehicleCollider",Value::Map{{"size",vecValue({30,2,.15})},{"restitution",.08},{"friction",.8}}}};world.nodes.push_back(barrier);}
  return world;
}
void advance(VehicleSimulation& car,double seconds,VehicleInput input={}){for(int i=0;i<static_cast<int>(std::round(seconds*120));++i)car.update(1./120.,input);}
std::vector<RuntimeNode> nodes(const World& world){std::vector<RuntimeNode> result;for(const auto& node:world.nodes)result.push_back({node,node.transform,node.state,{},{}});return result;}
template<class F> void rejected(F operation,const std::string& message){bool error=false;try{operation();}catch(const std::exception&){error=true;}check(error,message);}

#if defined(LINK_SOURCE_DIR)
void runtimeAndLoader(){
  const auto baseline=counters();
  auto world=std::make_shared<World>(carWorld());world->nodes[0].script="inspect.script";
  world->programs["inspect.script"]=parseScript(R"(on onStart(ctx) {
    let car = ctx.getVehicle(); store available = car.available; store parts = len(car.parts);
    store inspected = ctx.vehicleAction("inspect");
  })","inspect.script");
  {
    std::vector<std::string> errors;Runtime runtime(world,[&](bool error,const std::string& message){if(error)errors.push_back(message);});runtime.start();
    check(errors.empty()&&runtime.storage("car").at("available").boolean()&&runtime.storage("car").at("parts").number()==10&&runtime.storage("car").at("inspected").boolean()&&runtime.vehicle()->exploded(),"scripts access per-world telemetry and native inspection through the sandbox");
    check(runtime.vehicleAction("reset"),"native reset command is available");runtime.setVehicleInput({1,0,0,false});for(int i=0;i<20;++i)runtime.update(.05);
    check(runtime.vehicleState().map().at("speed").number()>0&&!runtime.vehicleAction("inspect"),"runtime applies trusted input and refuses moving inspection");
    check(runtime.find("car").transform.position==runtime.vehicle()->position(),"runtime and native vehicle transforms stay synchronized");
  }
  {
    auto noExtension=std::make_shared<World>(*world);noExtension->extensions.clear();std::vector<std::string> errors;
    Runtime runtime(noExtension,[&](bool error,const std::string& message){if(error)errors.push_back(message);});runtime.start();
    check(!runtime.vehicle()&&!runtime.vehicleState().map().at("available").boolean()&&!runtime.vehicleAction("reset")&&errors.size()==1&&errors[0].find("vehicle-v1")!=std::string::npos,"vehicle Script API cannot escape extension opt-in");
  }
  const auto after=counters();check(after.activeWorlds==baseline.activeWorlds&&after.activeBindings==baseline.activeBindings,"vehicle activation and teardown do not leak runtime worlds/bindings");
  const auto temporary=std::filesystem::temp_directory_path();
  const auto folder=temporary/("link-vehicle-contract-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  check(std::filesystem::create_directory(folder),"unique parser fixture directory created");
  struct Cleanup{std::filesystem::path folder,parent;~Cleanup(){std::error_code ignored;const auto actual=std::filesystem::weakly_canonical(folder,ignored);if(!ignored&&actual.parent_path()==std::filesystem::weakly_canonical(parent)&&actual.filename().wstring().starts_with(L"link-vehicle-contract-"))std::filesystem::remove_all(actual,ignored);}} cleanup{folder,temporary};
  const std::string scene=R"(scene {object lab { component car {config:{vehicle:{mass:1200}};component part {config:{vehiclePart:{kind:"frame",mass:100,detach:false}};element body {geometry:{type:"box",size:[1,1,2]};}}}}})";
  const auto fixture=[&](const std::string& name,bool extension,const std::string& elements){
    const auto directory=folder/name;std::filesystem::create_directory(directory);
    std::ofstream(directory/"world.link")<<"world {version:\"0.1\";id:\""<<name<<"\";name:\"Vehicle parser fixture\";elements:\"scene.element\";style:\"appearance.style\";scripts:[];entry:{position:[5,2,5],target:[0,1,0]};"<<(extension?"extensions:[\"vehicle-v1\"];":"")<<"}";
    std::ofstream(directory/"scene.element")<<elements;std::ofstream(directory/"appearance.style")<<"defaults {color:\"#abcdef\";}";
  };
  fixture("enabled",true,scene);auto parsed=loadWorld("link://local/enabled",folder);VehicleSimulation parsedCar(*parsed);check(parsedCar.enabled()&&parsedCar.parts().size()==1,"loader accepts opt-in native component configs without dummy scripts");
  fixture("disabled",false,scene);rejected([&]{(void)loadWorld("link://local/disabled",folder);},"loader rejects native configs without explicit vehicle-v1");
  fixture("generic",true,"scene {object lab {component item {config:{arbitrary:7};}}}");rejected([&]{(void)loadWorld("link://local/generic",folder);},"vehicle extension does not authorize unrelated config without a script");
  auto motor=loadWorld("link://local/motor-lab",std::filesystem::path(u8"" LINK_SOURCE_DIR)/"worlds");
  std::vector<std::string> errors;Runtime actual(motor,[&](bool error,const std::string& message){if(error)errors.push_back(message);});actual.start();
  check(actual.vehicle()&&actual.vehicle()->parts().size()>=20,"generated MOTOR LAB activates its component-built car");
  actual.setVehicleInput({1,0,0,false});for(int i=0;i<10;++i)actual.update(.05);
  check(errors.empty()&&actual.find("car_dashboard").definition.text.find("km/h")!=std::string::npos,"actual world telemetry scripts run without errors and update cockpit text");
  check(actual.vehicle()->startTest("crash")&&actual.vehicle()->startTest("brake"),"actual world test starts are valid and obstacle-free");
}
#endif
}
int main(){
  try{
    auto world=carWorld();VehicleSimulation car(world);
    check(car.enabled()&&car.parts().size()==10,"component assembly is loaded");
    auto ordinary=world;ordinary.extensions.clear();VehicleSimulation disabled(ordinary);disabled.update(1,{1,0,0,false});check(!disabled.enabled()&&disabled.telemetry().distance==0,"worlds without extension remain unaffected");
    advance(car,2);check(car.position()==Vec3{0,0,0}&&car.telemetry().speed==0,"idle car remains at rest");
    car.update(std::numeric_limits<double>::infinity(),{1,0,0,false});car.update(-1,{1,0,0,false});check(car.telemetry().distance==0,"nonfinite and negative frame times rejected");
    car.update(.1,{std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN(),false});check(car.telemetry().distance==0,"nonfinite controls are neutralized");
    car.reset();car.update(9,{1,0,0,false});check(close(car.telemetry().elapsed,.1),"long frames advance at most twelve fixed steps");
    VehicleSimulation coarse(world),fine(world);for(int i=0;i<360;++i)coarse.update(1./60.,{1,.13,0,false});for(int i=0;i<720;++i)fine.update(1./120.,{1,.13,0,false});
    check(close(coarse.position()[0],fine.position()[0])&&close(coarse.position()[2],fine.position()[2])&&close(coarse.telemetry().speed,fine.telemetry().speed),"physics is invariant to 60/120 Hz frame partitioning");
    car.reset();advance(car,6,{1,0,0,false});const auto initialSpeed=car.telemetry().speed;check(initialSpeed>25&&initialSpeed<40&&car.position()[2]<-75,"engine forces accelerate a finite car in meters/seconds");
    advance(car,4,{0,0,1,false});check(std::abs(car.telemetry().speed)<.05&&car.telemetry().brakingDistance>20&&car.telemetry().brakingDistance<65,"service brake stops the car and measures stopping distance");
    car.reset();advance(car,3,{-1,0,0,false});check(car.telemetry().speed<0&&car.position()[2]>0&&car.telemetry().gear==-1,"negative throttle selects reverse with rearward motion");
    advance(car,6,{1,0,0,false});check(car.telemetry().speed>0,"opposite-direction throttle brakes before moving forward");
    car.reset();advance(car,4,{1,.6,0,false});check(car.position()[0]>2&&car.telemetry().heading<0,"positive steering turns right in the renderer coordinate system");
    check(!car.resetAt({0,5,0})&&!car.resetAt({1e9,0,0})&&!car.resetAt({0,0,0},std::numeric_limits<double>::quiet_NaN()),"invalid or elevated reset poses cannot teleport the vehicle");
    check(car.startTest("brake")&&car.position()==Vec3{20,0,0}&&car.startTest("crash")&&car.position()==Vec3{0,0,-30}&&!car.startTest("unknown"),"named tests use authored safe starts only");
    auto visual=nodes(world);car.reset();advance(car,1,{1,.5,0,false});car.apply(visual);check(visual[0].transform.position==car.position()&&std::abs(visual[6].transform.rotation[0])>1,"body and tire rotation animate from mechanics");
    for(int i=0;i<90;++i){car.update(1./120.,{1,.5,0,false});car.apply(visual);const auto e=visual[6].transform.rotation;const double a=e[0]*3.141592653589793/180,b=e[1]*3.141592653589793/180,c=e[2]*3.141592653589793/180;
      const double axleY=std::cos(a)*std::sin(c)+std::sin(a)*std::sin(b)*std::cos(c);
      const double axleZ=std::sin(a)*std::sin(c)-std::cos(a)*std::sin(b)*std::cos(c);
      check(std::abs(axleY)<1e-9&&axleZ>0,"steered wheel rolls around its horizontal axle without Euler wobble");}
    const auto before=car.position();car.setExploded(true);advance(car,2,{1,1,0,false});car.apply(visual);check(car.position()==before&&car.telemetry().speed==0&&visual[1].transform.position!=world.nodes[1].transform.position,"exploded inspection separates parts and pauses driving");car.setExploded(false);
    const auto cockpit=car.camera(true),chase=car.camera(false);check(cockpit.eye[1]>1&&chase.eye[1]>3&&std::isfinite(chase.target[2]),"cockpit and chase cameras use finite vehicle poses");
    auto wallWorld=carWorld(true);VehicleSimulation crash(wallWorld);for(int i=0;i<1320&&crash.telemetry().impacts==0;++i)crash.update(1./120.,{1,0,0,false});
    std::cout<<"Crash z="<<crash.position()[2]<<" impacts="<<crash.telemetry().impacts<<" impulse="<<crash.telemetry().lastImpulse<<" damage="<<crash.telemetry().damage<<" detached="<<crash.telemetry().detachedParts<<" speed="<<crash.telemetry().speedKph<<"\n";
    check(crash.telemetry().impacts>0&&crash.telemetry().lastImpulse>10000&&crash.position()[2]>-107.8,"continuous sweep prevents thin-wall tunneling at driving speed");
    check(crash.telemetry().damage>0&&crash.telemetry().lastCollider=="barrier"&&crash.telemetry().detachedParts>0,"impact creates telemetry and detached physical parts");
    double frontDamage=0,rearDamage=0;for(const auto& part:crash.parts()){if(part.id=="front_bumper")frontDamage=part.damage;if(part.id=="rear_bumper")rearDamage=part.damage;}
    check(frontDamage>rearDamage+.2,"damage is localized to impacted components");
    auto crashVisual=nodes(wallWorld);crash.apply(crashVisual);check(crashVisual[3].transform.scale[2]<1||crash.parts()[2].detached,"body part geometry deforms or detaches after a physical impact");
    advance(crash,3,{1,0,0,false});check(crash.position()[2]>-107.8,"sustained throttle and repeated contact cannot tunnel through the thin barrier");
    check(!crash.resetAt({0,0,-110}),"a reset inside the collision wall is rejected");
    crash.reset();crash.apply(crashVisual);check(crash.telemetry().damage==0&&crash.telemetry().impacts==0&&crash.telemetry().detachedParts==0&&close(crash.telemetry().mass,1200)&&crashVisual[4].transform.position==wallWorld.nodes[4].transform.position,"repair reset reassembles all parts and restores design mass");
    auto diagonal=wallWorld;diagonal.nodes.back().transform.rotation[1]=24;VehicleSimulation glancing(diagonal);advance(glancing,11,{1,.025,0,false});check(std::isfinite(glancing.telemetry().speedKph)&&std::isfinite(glancing.telemetry().heading),"rotated/glancing barrier contacts stay finite");
    auto slippery=world;slippery.nodes[0].config.at("vehicle").map()["grip"]=.15;VehicleSimulation ice(slippery),dry(world);
    for(int i=0;i<3600&&ice.telemetry().speed<15;++i)ice.update(1./120.,{1,0,0,false});
    for(int i=0;i<3600&&dry.telemetry().speed<15;++i)dry.update(1./120.,{1,0,0,false});
    advance(ice,15,{0,0,1,false});advance(dry,3,{0,0,1,false});
    check(ice.telemetry().brakingDistance>dry.telemetry().brakingDistance*4,"low-grip tires limit brake forces and increase stopping distance");
    auto bad=world;bad.nodes[0].config.at("vehicle").map()["mass"]=-1;rejected([&]{VehicleSimulation v(bad);},"negative mass rejected");
    bad=world;bad.nodes[0].config.at("vehicle").map()["unknown"]=2;rejected([&]{VehicleSimulation v(bad);},"unknown native physics fields rejected");
    bad=world;bad.nodes[0].config.at("vehicle").map()["mass"]=std::numeric_limits<double>::quiet_NaN();rejected([&]{VehicleSimulation v(bad);},"nonfinite authored physics rejected");
    bad=world;bad.nodes[1].parent=noParent;rejected([&]{VehicleSimulation v(bad);},"parts outside the assembly rejected");
    bad=wallWorld;bad.nodes.back().transform.position={0,1,0};rejected([&]{VehicleSimulation v(bad);},"overlapping starting pose rejected");
    bad=world;bad.nodes[1].config.at("vehiclePart").map()["mass"]=2000;rejected([&]{VehicleSimulation v(bad);},"part masses cannot exceed design mass");
#if defined(LINK_SOURCE_DIR)
    runtimeAndLoader();
#endif
    std::cout<<"vehicle mechanics, sweep, localized damage, assembly, reset and input validation passed\n";return 0;
  }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
