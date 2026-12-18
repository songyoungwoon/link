#include "link/vehicle.hpp"
#include "link/runtime.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace linkworld {
namespace {
constexpr double pi=3.14159265358979323846,step=1./120.,gravity=9.80665;
constexpr std::size_t maxParts=96,maxColliders=128;
double radians(double degrees){return degrees*pi/180.;}
double degrees(double value){return value*180./pi;}
bool finite(const Vec3& v){return std::all_of(v.begin(),v.end(),[](double n){return std::isfinite(n);});}
Vec3 add(Vec3 a,const Vec3& b){for(int i=0;i<3;++i)a[i]+=b[i];return a;}
Vec3 subtract(Vec3 a,const Vec3& b){for(int i=0;i<3;++i)a[i]-=b[i];return a;}
Vec3 times(Vec3 a,double n){for(auto& v:a)v*=n;return a;}
double dot(const Vec3& a,const Vec3& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
double length(const Vec3& a){return std::sqrt(dot(a,a));}
Vec3 rotate(const Vec3& v,double yaw){return {v[0]*std::cos(yaw)+v[2]*std::sin(yaw),v[1],-v[0]*std::sin(yaw)+v[2]*std::cos(yaw)};}
Vec3 rotateX(const Vec3& v,double angle){return {v[0],v[1]*std::cos(angle)-v[2]*std::sin(angle),v[1]*std::sin(angle)+v[2]*std::cos(angle)};}
Vec3 rotateZ(const Vec3& v,double angle){return {v[0]*std::cos(angle)-v[1]*std::sin(angle),v[0]*std::sin(angle)+v[1]*std::cos(angle),v[2]};}
Vec3 wheelRotation(const Vec3& rest,double steering,double roll){
  const auto transform=[&](Vec3 v){v=rotate(rotateX(v,roll),steering);return rotateX(rotate(rotateZ(v,radians(rest[2])),radians(rest[1])),radians(rest[0]));};
  const auto x=transform({1,0,0}),y=transform({0,1,0}),z=transform({0,0,1});
  const double pitch=std::asin(std::clamp(z[0],-1.,1.));
  if(std::abs(std::cos(pitch))>1e-8)return {degrees(std::atan2(-z[1],z[2])),degrees(pitch),degrees(std::atan2(-y[0],x[0]))};
  return {degrees(std::atan2(y[2],y[1])),degrees(pitch),0};
}
Vec3 front(double yaw){return rotate({0,0,-1},yaw);}
Vec3 right(double yaw){return rotate({1,0,0},yaw);}
double control(double value,double lo,double hi){return std::isfinite(value)?std::clamp(value,lo,hi):0;}
bool near(double value,double expected=0){return std::abs(value-expected)<1e-8;}
[[noreturn]] void invalid(const NodeDefinition& n,const std::string& message){throw Error(n.location,"vehicle-v1: "+n.id+": "+message);}
const Value::Map& mapAt(const NodeDefinition& n,const Value::Map& m,const std::string& key){
  const auto it=m.find(key);if(it==m.end())invalid(n,"missing "+key);
  if(!std::holds_alternative<Value::Map>(it->second.data))invalid(n,key+" must be a map");
  return it->second.map();
}
void keys(const NodeDefinition& n,const Value::Map& m,const std::set<std::string>& accepted){for(const auto& [key,value]:m){(void)value;if(!accepted.contains(key))invalid(n,"unknown field "+key);}}
double number(const NodeDefinition& n,const Value::Map& m,const std::string& key,double fallback,double lo,double hi){
  const auto it=m.find(key);if(it==m.end())return fallback;
  if(!std::holds_alternative<double>(it->second.data))invalid(n,key+" must be numeric");
  const double v=it->second.number();if(!std::isfinite(v)||v<lo||v>hi)invalid(n,key+" is outside its finite range ["+std::to_string(lo)+","+std::to_string(hi)+"]");return v;
}
bool boolean(const NodeDefinition& n,const Value::Map& m,const std::string& key,bool fallback){
  const auto it=m.find(key);if(it==m.end())return fallback;
  if(!std::holds_alternative<bool>(it->second.data))invalid(n,key+" must be boolean");return it->second.boolean();
}
std::string text(const NodeDefinition& n,const Value::Map& m,const std::string& key,std::string fallback){
  const auto it=m.find(key);if(it==m.end())return fallback;
  if(!std::holds_alternative<std::string>(it->second.data))invalid(n,key+" must be text");return it->second.string();
}
Vec3 vector(const NodeDefinition& n,const Value::Map& m,const std::string& key,Vec3 fallback,double limit){
  const auto it=m.find(key);if(it==m.end())return fallback;
  if(!std::holds_alternative<Value::Array>(it->second.data)||it->second.array().size()!=3)invalid(n,key+" must contain three numbers");
  Vec3 out{};for(std::size_t i=0;i<3;++i){const auto& v=it->second.array()[i];if(!std::holds_alternative<double>(v.data))invalid(n,key+" must contain numbers");out[i]=v.number();}
  if(!finite(out)||std::any_of(out.begin(),out.end(),[limit](double v){return std::abs(v)>limit;}))invalid(n,key+" exceeds finite coordinate limits");return out;
}
struct Obstacle {std::string id;Vec3 position{},size{};double yaw=0,restitution=.08,friction=.8;};
struct Contact {double time=2,depth=0;Vec3 normal{0,0,0};std::size_t obstacle=0;};
// Continuous separating-axis test of two oriented rectangles during a translation.
// Orientation is frozen for each 1/120s substep; the support bounds remain conservative.
std::optional<Contact> sweep(const Vec3& from,const Vec3& delta,double yaw,double halfWidth,double halfLength,const Obstacle& obstacle){
  const std::array<Vec3,4> axes{right(yaw),front(yaw),right(obstacle.yaw),front(obstacle.yaw)};
  const auto relative=subtract(from,obstacle.position);
  double enter=0,exit=1,minimumDepth=std::numeric_limits<double>::infinity();Vec3 normal{},overlapNormal{};
  bool overlapping=true;
  for(const auto& axis:axes){
    const double radius=std::abs(dot(right(yaw),axis))*halfWidth+std::abs(dot(front(yaw),axis))*halfLength+
      std::abs(dot(right(obstacle.yaw),axis))*obstacle.size[0]/2+std::abs(dot(front(obstacle.yaw),axis))*obstacle.size[2]/2;
    const double center=dot(relative,axis),travel=dot(delta,axis),depth=radius-std::abs(center);
    if(depth<=0)overlapping=false;
    if(depth<minimumDepth){minimumDepth=depth;overlapNormal=times(axis,center>=0?1.:-1.);}
    if(std::abs(travel)<1e-12){if(std::abs(center)>radius+1e-10)return std::nullopt;continue;}
    double first=(-radius-center)/travel,last=(radius-center)/travel;Vec3 candidate=times(axis,-1);
    if(first>last){std::swap(first,last);candidate=axis;}
    if(first>enter){enter=first;normal=candidate;}
    exit=std::min(exit,last);if(enter>exit)return std::nullopt;
  }
  if(overlapping)return Contact{0,minimumDepth,overlapNormal,0};
  if(enter<0||enter>1||exit<0||length(normal)<.5)return std::nullopt;
  if(dot(delta,normal)>=-1e-12)return std::nullopt;
  return Contact{enter,0,normal,0};
}
}

struct VehicleSimulation::Impl {
  struct Part {
    std::size_t node=0;Transform rest;double strength=20000,crumple=.3;bool detachable=true,frontAxle=false;
    int side=0;Vec3 explosion{},dent{},loosePosition{},looseVelocity{};double looseYaw=0,looseRoll=0;
  };
  bool active=false,inspection=false;std::size_t rootNode=0;
  Transform spawn;double mass=1200,engineForce=8500,brakeForce=14500,maxSpeed=65,reverseSpeed=12;
  double wheelbase=2.7,track=1.65,wheelRadius=.34,steerAngle=32,grip=1.1,drag=.38,rolling=.014;
  double width=1.9,bodyLength=4.5,yaw=0,steer=0,wheelSpin=0,accumulator=0,yawRate=0;
  double longitudinalAcceleration=0,lateralAcceleration=0,brakeStartDistance=0;
  Vec3 crashStart{},brakeStart{};double crashHeading=0,brakeHeading=0;
  bool measuringBrake=false;Vec3 boundsMin{-200,0,-280},boundsMax{200,15,80},velocity{};
  VehicleTelemetry info;std::vector<VehiclePartState> states;std::vector<Part> physicalParts;std::vector<Obstacle> obstacles;

  explicit Impl(const World& world){
    active=std::find(world.extensions.begin(),world.extensions.end(),"vehicle-v1")!=world.extensions.end();
    if(!active)return;
    std::optional<std::size_t> found;
    for(std::size_t i=0;i<world.nodes.size();++i)if(world.nodes[i].config.contains("vehicle")){
      if(found)invalid(world.nodes[i],"only one vehicle is supported per world");found=i;
    }
    if(!found)throw Error({world.address,1,1},"vehicle-v1 requires one vehicle component");
    rootNode=*found;const auto& root=world.nodes[rootNode];
    if(root.kind!=Kind::Component)invalid(root,"vehicle configuration requires a Component");
    auto parent=root.parent;
    while(parent!=noParent){const auto& t=world.nodes.at(parent).transform;if(!near(length(t.position))||!near(length(t.rotation))||t.scale!=Vec3{1,1,1})invalid(root,"vehicle ancestors must have identity transforms");parent=world.nodes.at(parent).parent;}
    if(!near(root.transform.rotation[0])||!near(root.transform.rotation[2])||root.transform.scale!=Vec3{1,1,1})invalid(root,"vehicle supports only position and yaw with unit scale");
    spawn=root.transform;
    const auto& cfg=mapAt(root,root.config,"vehicle");
    keys(root,cfg,{"mass","engineForce","brakeForce","maxSpeed","reverseSpeed","wheelbase","track","wheelRadius","steerAngle","grip","drag","rollingResistance","boundsMin","boundsMax","width","length","crashStart","brakeStart","crashHeading","brakeHeading"});
    mass=number(root,cfg,"mass",mass,100,20000);engineForce=number(root,cfg,"engineForce",engineForce,0,100000);
    brakeForce=number(root,cfg,"brakeForce",brakeForce,100,200000);maxSpeed=number(root,cfg,"maxSpeed",maxSpeed,1,100);
    reverseSpeed=number(root,cfg,"reverseSpeed",reverseSpeed,1,30);wheelbase=number(root,cfg,"wheelbase",wheelbase,.5,10);
    track=number(root,cfg,"track",track,.5,5);wheelRadius=number(root,cfg,"wheelRadius",wheelRadius,.1,1.5);
    steerAngle=number(root,cfg,"steerAngle",steerAngle,1,55);grip=number(root,cfg,"grip",grip,.1,2);
    drag=number(root,cfg,"drag",drag,0,3);rolling=number(root,cfg,"rollingResistance",rolling,0,.2);
    width=number(root,cfg,"width",width,.5,5);bodyLength=number(root,cfg,"length",bodyLength,1,12);
    boundsMin=vector(root,cfg,"boundsMin",boundsMin,100000);boundsMax=vector(root,cfg,"boundsMax",boundsMax,100000);
    for(std::size_t axis=0;axis<3;++axis)if(boundsMax[axis]<=boundsMin[axis])invalid(root,"boundsMax must exceed boundsMin");
    if(boundsMax[0]-boundsMin[0]<bodyLength*2||boundsMax[2]-boundsMin[2]<bodyLength*2)invalid(root,"driving bounds are smaller than the vehicle");
    crashStart=vector(root,cfg,"crashStart",spawn.position,100000);brakeStart=vector(root,cfg,"brakeStart",spawn.position,100000);
    crashHeading=number(root,cfg,"crashHeading",spawn.rotation[1],-360000,360000);brakeHeading=number(root,cfg,"brakeHeading",spawn.rotation[1],-360000,360000);
    double partMass=0;
    for(std::size_t i=0;i<world.nodes.size();++i){
      const auto& node=world.nodes[i];
      if(node.config.contains("vehiclePart")){
        if(node.parent!=rootNode)invalid(node,"physical parts must be direct children of the vehicle component");
        if(physicalParts.size()>=maxParts)invalid(node,"physical part budget exceeded (96)");
        const auto& cfgPart=mapAt(node,node.config,"vehiclePart");
        keys(node,cfgPart,{"kind","mass","strength","crumple","detach","axle","side","explode"});
        VehiclePartState state;state.id=node.id;state.kind=text(node,cfgPart,"kind","body");
        if(!std::set<std::string>{"body","wheel","engine","suspension","frame","steering"}.contains(state.kind))invalid(node,"unrecognized physical part kind");
        state.mass=number(node,cfgPart,"mass",40,.01,5000);partMass+=state.mass;
        Part part;part.node=i;part.rest=node.transform;part.strength=number(node,cfgPart,"strength",20000,100,1000000);
        part.crumple=number(node,cfgPart,"crumple",.3,0,2);part.detachable=boolean(node,cfgPart,"detach",true);
        const auto axle=text(node,cfgPart,"axle","rear");if(axle!="front"&&axle!="rear")invalid(node,"axle must be front or rear");part.frontAxle=axle=="front";
        const auto side=number(node,cfgPart,"side",0,-1,1);if(std::floor(side)!=side)invalid(node,"side must be -1, 0 or 1");part.side=static_cast<int>(side);
        const auto p=node.transform.position;const double horizontal=std::hypot(p[0],p[2]);
        Vec3 exploded{horizontal>.01?p[0]/horizontal*.9:0,.5,horizontal>.01?p[2]/horizontal*.9:0};
        part.explosion=vector(node,cfgPart,"explode",exploded,20);
        if(!finite(p)||length(p)>25)invalid(node,"part is outside the bounded local assembly");
        physicalParts.push_back(part);states.push_back(state);
      }
      if(node.config.contains("vehicleCollider")){
        if(obstacles.size()>=maxColliders)invalid(node,"collider budget exceeded (128)");
        const auto& cfgCollider=mapAt(node,node.config,"vehicleCollider");keys(node,cfgCollider,{"size","restitution","friction"});
        Obstacle obstacle;obstacle.id=node.id;obstacle.size=vector(node,cfgCollider,"size",node.geometry.size,10000);
        for(double size:obstacle.size)if(size<=0)invalid(node,"collider dimensions must be positive");
        obstacle.restitution=number(node,cfgCollider,"restitution",.08,0,.7);obstacle.friction=number(node,cfgCollider,"friction",.8,0,2);
        std::vector<std::size_t> chain;auto at=i;
        while(at!=noParent){if(at==rootNode)invalid(node,"static colliders cannot be attached to the car");chain.push_back(at);if(chain.size()>Limits::nodeDepth)invalid(node,"collider hierarchy too deep");at=world.nodes.at(at).parent;}
        for(auto it=chain.rbegin();it!=chain.rend();++it){const auto& t=world.nodes[*it].transform;
          if(!finite(t.position)||!finite(t.rotation)||!near(t.rotation[0])||!near(t.rotation[2])||t.scale!=Vec3{1,1,1})invalid(node,"static collider transforms require finite yaw and unit scale");
          obstacle.position=add(obstacle.position,rotate(t.position,obstacle.yaw));obstacle.yaw+=radians(t.rotation[1]);
        }
        // The current vehicle has no jumping/ramps; only obstacles intersecting its body count.
        if(obstacle.position[1]+obstacle.size[1]/2>=spawn.position[1]+.2&&obstacle.position[1]-obstacle.size[1]/2<=spawn.position[1]+1.6)obstacles.push_back(obstacle);
      }
    }
    if(physicalParts.empty())invalid(root,"vehicle needs at least one physical part");
    if(partMass>mass+.001)invalid(root,"physical part mass exceeds total vehicle mass");
    if(!validStart(spawn.position,spawn.rotation[1]))invalid(root,"initial vehicle pose overlaps an obstacle or bounds");
    if(!validStart(crashStart,crashHeading)||!validStart(brakeStart,brakeHeading))invalid(root,"test start overlaps an obstacle or bounds");
    resetAt(spawn.position,spawn.rotation[1]);
  }

  bool validStart(const Vec3& position,double heading) const{
    if(!finite(position)||!std::isfinite(heading)||std::abs(heading)>360000||position[1]<boundsMin[1]||position[1]>boundsMax[1])return false;
    const double a=radians(heading),extentX=std::abs(std::cos(a))*width/2+std::abs(std::sin(a))*bodyLength/2;
    const double extentZ=std::abs(std::sin(a))*width/2+std::abs(std::cos(a))*bodyLength/2;
    if(position[0]-extentX<boundsMin[0]||position[0]+extentX>boundsMax[0]||position[2]-extentZ<boundsMin[2]||position[2]+extentZ>boundsMax[2]||!near(position[1],spawn.position[1]))return false;
    for(const auto& obstacle:obstacles)if(const auto hit=sweep(position,{0,0,0},a,width/2,bodyLength/2,obstacle);hit&&hit->depth>1e-6)return false;
    return true;
  }
  bool resetAt(const Vec3& position,double heading){
    if(!active||!validStart(position,heading))return false;
    info={};info.position=position;info.heading=std::remainder(heading,360.);info.mass=mass;info.engineRpm=850;
    yaw=radians(info.heading);velocity={};yawRate=steer=wheelSpin=accumulator=longitudinalAcceleration=lateralAcceleration=0;
    measuringBrake=false;brakeStartDistance=0;inspection=false;
    for(std::size_t i=0;i<states.size();++i){states[i].damage=0;states[i].detached=false;physicalParts[i].dent={};physicalParts[i].looseVelocity={};physicalParts[i].looseRoll=0;}
    return true;
  }
  void refresh(){
    double lost=0,weighted=0,total=0;info.detachedParts=0;
    for(const auto& state:states){if(state.detached){lost+=state.mass;++info.detachedParts;}weighted+=state.damage*state.mass;total+=state.mass;}
    info.mass=std::max(mass*.3,mass-lost);info.damage=total>0?weighted/total:0;
    const double signedSpeed=dot(velocity,front(yaw));info.speed=signedSpeed;info.speedKph=length(velocity)*3.6;
    info.heading=degrees(std::remainder(yaw,2*pi));info.steeringDegrees=degrees(steer);
    info.gear=std::abs(signedSpeed)<.2?0:(signedSpeed<0?-1:std::clamp(static_cast<int>(signedSpeed/11)+1,1,6));
    const double ratio=info.gear>0?std::array<double,6>{3.3,2.15,1.55,1.17,.92,.75}[static_cast<std::size_t>(info.gear-1)]:3.1;
    info.engineRpm=std::clamp(850+std::abs(signedSpeed)/wheelRadius*60/(2*pi)*ratio*3.5+std::abs(info.throttle)*220,850.,7200.);
  }
  void impact(const Contact& hit,const Obstacle& obstacle){
    const double closing=std::max(0.,-dot(velocity,hit.normal));if(closing<.4)return;
    const double impulse=info.mass*closing*(1+obstacle.restitution);
    info.lastImpactSpeedKph=closing*3.6;info.lastImpulse=impulse;info.lastCollider=obstacle.id;++info.impacts;
    // Delta-v averaged over a nominal 0.12s crush event; this is a game telemetry estimate.
    info.peakDecelerationG=std::max(info.peakDecelerationG,closing*(1+obstacle.restitution)/(.12*gravity));
    const Vec3 localNormal=rotate(hit.normal,-yaw);
    Vec3 point=times(localNormal,-1);const double radius=std::min(std::abs(point[0])>.001?width/2/std::abs(point[0]):1e6,std::abs(point[2])>.001?bodyLength/2/std::abs(point[2]):1e6);point=times(point,radius);point[1]=.65;
    for(std::size_t i=0;i<physicalParts.size();++i){auto& p=physicalParts[i];auto& state=states[i];if(state.detached)continue;
      Vec3 difference=subtract(p.rest.position,point);difference[1]*=.45;const double proximity=std::exp(-dot(difference,difference)/3.2);
      const double severity=std::max(0.,closing-1.5)*info.mass*(1+obstacle.restitution)*proximity/p.strength;
      state.damage=std::clamp(state.damage+severity*.7,0.,1.);
      p.dent=times(localNormal,p.crumple*state.damage*proximity);
      if(p.detachable&&severity>=1.15&&state.damage>=.72){
        state.detached=true;p.loosePosition=add(info.position,rotate(add(p.rest.position,p.dent),yaw));
        p.looseVelocity=add(times(velocity,.3),times(hit.normal,std::min(5.,closing*.13)));p.looseVelocity[1]=std::min(3.,closing*.12);
        p.looseYaw=yaw+radians(p.rest.rotation[1]);
      }
    }
    // An asymmetric impact introduces bounded yaw motion; no unbounded angular explosion.
    const double offset=localNormal[0]*bodyLength*.18;
    yawRate=std::clamp(yawRate+closing*offset*.04,-1.2,1.2);
  }
  void move(Vec3 delta){
    double remaining=1;
    for(int attempt=0;attempt<4&&remaining>1e-6;++attempt){
      Contact earliest;bool found=false;
      for(std::size_t i=0;i<obstacles.size();++i){auto hit=sweep(info.position,delta,yaw,width/2,bodyLength/2,obstacles[i]);if(hit&&hit->time<earliest.time){earliest=*hit;earliest.obstacle=i;found=true;}}
      if(!found){info.position=add(info.position,delta);break;}
      const auto& obstacle=obstacles[earliest.obstacle];
      info.position=add(info.position,times(delta,std::max(0.,earliest.time-1e-5)));
      info.position=add(info.position,times(earliest.normal,earliest.depth+.0001));
      impact(earliest,obstacle);
      const double vn=dot(velocity,earliest.normal);
      if(vn<0)velocity=subtract(velocity,times(earliest.normal,vn*(1+obstacle.restitution)));
      const Vec3 tangent{-earliest.normal[2],0,earliest.normal[0]};
      const double vt=dot(velocity,tangent),friction=std::min(std::abs(vt),std::abs(vn)*obstacle.friction);
      velocity=subtract(velocity,times(tangent,std::copysign(friction,vt)));
      remaining*=1-earliest.time;delta=times(velocity,step*remaining);
    }
    // Bounds behave as solid barriers and also generate physically located damage.
    const double xExtent=std::abs(std::cos(yaw))*width/2+std::abs(std::sin(yaw))*bodyLength/2;
    const double zExtent=std::abs(std::sin(yaw))*width/2+std::abs(std::cos(yaw))*bodyLength/2;
    for(int axis:{0,2}){const double extent=axis==0?xExtent:zExtent;
      if(info.position[axis]-extent<boundsMin[axis]||info.position[axis]+extent>boundsMax[axis]){
        Contact hit;hit.normal[axis]=info.position[axis]<boundsMin[axis]+extent?1.:-1.;Obstacle boundary;boundary.id="world_boundary";
        impact(hit,boundary);info.position[axis]=std::clamp(info.position[axis],boundsMin[axis]+extent,boundsMax[axis]-extent);
        if(velocity[axis]*hit.normal[axis]<0)velocity[axis]*=-.08;
      }
    }
  }
  void advanceLoose(){
    for(std::size_t i=0;i<physicalParts.size();++i)if(states[i].detached){auto& part=physicalParts[i];part.looseVelocity[1]-=gravity*step;
      part.loosePosition=add(part.loosePosition,times(part.looseVelocity,step));part.looseRoll+=length(part.looseVelocity)*step*50;
      const double floor=spawn.position[1]+(states[i].kind=="wheel"?wheelRadius:.12);
      if(part.loosePosition[1]<floor){part.loosePosition[1]=floor;part.looseVelocity[1]=std::abs(part.looseVelocity[1])>.6?-part.looseVelocity[1]*.22:0;
        part.looseVelocity[0]*=.98;part.looseVelocity[2]*=.98;}
      for(int axis:{0,2}){part.loosePosition[axis]=std::clamp(part.loosePosition[axis],boundsMin[axis],boundsMax[axis]);}
    }
  }
  void tick(const VehicleInput& controls){
    refresh();const auto initial=info.position;const double oldLong=dot(velocity,front(yaw));
    double wheelCount=0,gripping=0,engineHealth=1;
    for(const auto& state:states){if(state.kind=="wheel"){++wheelCount;if(!state.detached)gripping+=std::max(.15,1-state.damage*.8);}if(state.kind=="engine")engineHealth=std::min(engineHealth,state.detached?0.:1-state.damage*.9);}
    const double tireGrip=grip*(wheelCount?std::max(.08,gripping/wheelCount):1.);
    const double desiredSteer=radians(steerAngle)*controls.steering;steer+=std::clamp(desiredSteer-steer,-2.4*step,2.4*step);
    double throttle=controls.throttle,brake=controls.brake;
    if(throttle*oldLong<-.35){brake=std::max(brake,std::abs(throttle));throttle=0;}
    const double speedLimit=throttle<0?reverseSpeed:maxSpeed;
    double force=throttle*engineForce*engineHealth*std::clamp(1-.65*std::abs(oldLong)/speedLimit,.15,1.);
    force=std::clamp(force,-info.mass*gravity*tireGrip,info.mass*gravity*tireGrip);
    const double braking=brake*brakeForce+(controls.handbrake?brakeForce*.65:0);
    const double traction=info.mass*gravity*tireGrip;
    const double rollingForce=std::min(info.mass*gravity*rolling,traction);
    const double aeroDrag=.5*1.225*drag*2.2*oldLong*oldLong;
    if(std::abs(oldLong)>.01)force-=std::copysign(braking+rollingForce,oldLong);
    else if(braking>0)force=0;
    const double roadForce=std::clamp(force,-traction,traction);
    force=roadForce-(std::abs(oldLong)>.01?std::copysign(aeroDrag,oldLong):0.);
    double nextLong=oldLong+force/info.mass*step;
    if(oldLong*nextLong<0&&(std::abs(throttle)<.01||brake>0||controls.handbrake))nextLong=0;
    nextLong=std::clamp(nextLong,-reverseSpeed,maxSpeed);
    const auto f=front(yaw),r=right(yaw);double lateral=dot(velocity,r);
    const double availableLateral=std::sqrt(std::max(0.,traction*traction-roadForce*roadForce))/info.mass;
    const double lateralStep=availableLateral*(controls.handbrake?.35:1.)*step;
    const double nextLateral=lateral-std::clamp(lateral,-lateralStep,lateralStep);
    velocity=add(times(f,nextLong),times(r,nextLateral));
    longitudinalAcceleration=(nextLong-oldLong)/step;lateralAcceleration=(nextLateral-lateral)/step;
    info.peakDecelerationG=std::max(info.peakDecelerationG,std::max(0.,(std::abs(oldLong)-std::abs(nextLong))/step)/gravity);
    const double requestedRate=-nextLong/wheelbase*std::tan(steer);
    const double maxRate=tireGrip*gravity/std::max(3.,std::abs(nextLong));
    const double desiredRate=std::clamp(requestedRate,-maxRate,maxRate);
    yawRate+=(desiredRate-yawRate)*std::min(1.,step*7);
    yaw=std::remainder(yaw+yawRate*step,2*pi);
    move(times(velocity,step));advanceLoose();
    const double travelled=std::hypot(info.position[0]-initial[0],info.position[2]-initial[2]);info.distance+=travelled;info.elapsed+=step;
    wheelSpin=std::remainder(wheelSpin+nextLong/wheelRadius*step,2*pi);
    const bool brakingNow=(brake>.05||controls.handbrake)&&std::abs(oldLong)>.15;
    if(brakingNow&&!measuringBrake){measuringBrake=true;brakeStartDistance=info.distance-travelled;}
    if(measuringBrake){info.brakingDistance=info.distance-brakeStartDistance;if(std::abs(nextLong)<.15||(!brakingNow&&std::abs(nextLong)>.3))measuringBrake=false;}
    info.throttle=controls.throttle;info.brake=brake;refresh();
  }
};

VehicleSimulation::VehicleSimulation(const World& world):impl_(std::make_unique<Impl>(world)){}
VehicleSimulation::~VehicleSimulation()=default;
bool VehicleSimulation::enabled() const noexcept{return impl_->active;}
void VehicleSimulation::update(double seconds,const VehicleInput& raw){
  auto& s=*impl_;if(!s.active||!std::isfinite(seconds)||seconds<=0)return;
  if(s.inspection){s.velocity={};s.yawRate=0;s.info.speed=s.info.speedKph=s.info.throttle=s.info.brake=0;s.accumulator=0;return;}
  VehicleInput input{control(raw.throttle,-1,1),control(raw.steering,-1,1),control(raw.brake,0,1),raw.handbrake};
  s.accumulator=std::min(s.accumulator+std::min(seconds,.1),.1);
  int count=0;while(s.accumulator+1e-12>=step&&count<12){s.tick(input);s.accumulator=std::max(0.,s.accumulator-step);++count;}
}
void VehicleSimulation::reset(){auto& s=*impl_;if(s.active)s.resetAt(s.spawn.position,s.spawn.rotation[1]);}
bool VehicleSimulation::resetAt(Vec3 position,double headingDegrees){return impl_->resetAt(position,headingDegrees);}
bool VehicleSimulation::startTest(const std::string& kind){auto& s=*impl_;if(kind=="crash")return s.resetAt(s.crashStart,s.crashHeading);if(kind=="brake")return s.resetAt(s.brakeStart,s.brakeHeading);return false;}
void VehicleSimulation::setExploded(bool enabled){auto& s=*impl_;s.inspection=s.active&&enabled;if(s.inspection){s.velocity={};s.yawRate=0;s.info.speed=s.info.speedKph=0;}}
bool VehicleSimulation::exploded() const noexcept{return impl_->inspection;}
const VehicleTelemetry& VehicleSimulation::telemetry() const noexcept{return impl_->info;}
const std::vector<VehiclePartState>& VehicleSimulation::parts() const noexcept{return impl_->states;}
Vec3 VehicleSimulation::position() const noexcept{return impl_->info.position;}
Vec3 VehicleSimulation::forward() const noexcept{return front(impl_->yaw);}
VehicleCamera VehicleSimulation::camera(bool cockpit) const noexcept{
  const auto& s=*impl_;const Vec3 localEye=cockpit?Vec3{-.34,1.16,-.18}:Vec3{0,3.4,7.7};
  return {add(s.info.position,rotate(localEye,s.yaw)),add(s.info.position,rotate(cockpit?Vec3{-.34,1.16,-15}:Vec3{0,.9,-4},s.yaw))};
}
void VehicleSimulation::apply(std::vector<RuntimeNode>& nodes) const{
  const auto& s=*impl_;if(!s.active)return;
  if(s.rootNode>=nodes.size())throw std::runtime_error("vehicle-v1 runtime node layout changed");
  auto& root=nodes[s.rootNode];root.transform=s.spawn;root.transform.position=s.info.position;root.transform.rotation[1]=s.info.heading;
  for(std::size_t i=0;i<s.physicalParts.size();++i){const auto& p=s.physicalParts[i];const auto& state=s.states[i];
    if(p.node>=nodes.size())throw std::runtime_error("vehicle-v1 part node layout changed");
    auto& node=nodes[p.node];node.transform=p.rest;
    if(state.detached){node.transform.position=rotate(subtract(p.loosePosition,s.info.position),-s.yaw);node.transform.rotation[1]=degrees(p.looseYaw-s.yaw);node.transform.rotation[2]+=p.looseRoll;}
    else{
      node.transform.position=add(p.rest.position,p.dent);
      if(s.inspection)node.transform.position=add(node.transform.position,p.explosion);
      else if(state.kind=="wheel"){
        // Compose steering around the suspension Y axis, then rolling around the steered X axle.
        // The renderer stores Rx*Ry*Rz Euler rotations, so direct X/Y addition would wobble.
        node.transform.rotation=wheelRotation(p.rest.rotation,p.frontAxle?-s.steer:0.,-s.wheelSpin);
        node.transform.position[1]+=std::clamp(s.longitudinalAcceleration*(p.frontAxle?.002:-.002)+s.lateralAcceleration*p.side*.002,-.06,.06);
      }else if(state.kind=="steering")node.transform.rotation[2]-=s.info.steeringDegrees*11;
      else if(state.kind=="suspension")node.transform.scale[1]*=1+std::clamp(s.longitudinalAcceleration*.008,-.08,.08);
      if(state.kind=="body")node.transform.scale[2]*=1-state.damage*.14;
    }
    node.state["vehicleDamage"]=state.damage;node.state["vehicleDetached"]=state.detached;
  }
}
} // namespace linkworld
