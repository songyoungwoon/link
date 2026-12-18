#include "link/runtime.hpp"
#include "link/model.hpp"
#include <algorithm>
#include <cmath>
#include <set>

namespace linkworld {
namespace {
RuntimeCounters count;
void countArgs(const std::vector<Value>& args,std::size_t minimum,std::size_t maximum) {
  if(args.size()<minimum||args.size()>maximum)throw std::runtime_error("Invalid API argument count");
}
void validateState(const Value::Map& state) {if(Value(state).bytes()>Limits::stateBytes)throw std::runtime_error("State byte budget exceeded");}
Transform applyTransform(Transform transform,const Value::Map& patch) {
  for(const auto& [key,value]:patch) {
    if(key=="position")transform.position=valueVec3(value);
    else if(key=="rotation")transform.rotation=valueVec3(value);
    else if(key=="scale") {transform.scale=valueVec3(value);for(double n:transform.scale)if(n<=0||n>1000)throw std::runtime_error("Scale must be > 0 and <= 1000");}
    else if(key=="visible")transform.visible=value.boolean();
    else throw std::runtime_error("Unknown transform field: "+key);
  }
  return transform;
}
}
RuntimeCounters counters(){return count;}
struct Runtime::Binding {
  std::size_t node=0; std::string source; std::unique_ptr<ScriptInstance> instance;
  Value context; bool active=true,destroyed=false;
};
Runtime::Runtime(std::shared_ptr<const World> world,LogFn log):world_(std::move(world)),log_(std::move(log)) {
  viewer_=Value::Map{{"position",vecValue({0,1.65,0})},{"rotation",vecValue({0,0,0})},{"forward",vecValue({0,0,-1})},
    {"weaponForward",vecValue({0,0,-1})},{"weaponPosition",vecValue({.28,1.35,-.55})},{"weaponRotation",vecValue({0,0,0})}};

  if(std::find(world_->extensions.begin(),world_->extensions.end(),"particles-v1")!=world_->extensions.end()) particles_=std::make_unique<ParticleEngine>(*world_);
  for(const auto& definition:world_->nodes) {
    if(index_.contains(definition.id))throw Error(definition.location,"Duplicate runtime ID: "+definition.id);
    index_.emplace(definition.id,nodes_.size());
    nodes_.push_back({definition,definition.transform,definition.state,{},{}});
  }
  if(std::find(world_->extensions.begin(),world_->extensions.end(),"vehicle-v1")!=world_->extensions.end()) {
    vehicle_=std::make_unique<VehicleSimulation>(*world_);vehicle_->apply(nodes_);
  }
  for(std::size_t i=0;i<nodes_.size();++i) {
    const auto& definition=nodes_[i].definition;
    if(definition.script.empty())continue;
    const auto program=world_->programs.find(definition.script);
    if(program==world_->programs.end())throw Error(definition.location,"Missing script binding: "+definition.script);
    const auto bindingIndex=bindings_.size();
    auto binding=std::make_unique<Binding>();binding->node=i;binding->source=definition.script;
    binding->context=Value::Map{{"id",definition.id},{"config",definition.config}};
    binding->instance=std::make_unique<ScriptInstance>(program->second,[this,bindingIndex](const std::string& method,const std::vector<Value>& args){return api(bindingIndex,method,args);});
    bindings_.push_back(std::move(binding));
  }
  ++count.activeWorlds;++count.createdWorlds;count.activeBindings+=bindings_.size();
}
Runtime::~Runtime() {
  beginPhase();
  for(auto it=bindings_.rbegin();it!=bindings_.rend();++it){auto& binding=**it;
    if(!binding.destroyed){binding.destroyed=true;invoke(binding,"onDestroy",{binding.context});}
  }
  endPhase(0);
  count.activeBindings-=bindings_.size();--count.activeWorlds;++count.destroyedWorlds;
}
void Runtime::invoke(Binding& binding,const std::string& hook,const std::vector<Value>& args,bool sharedBudget) {
  try{if(particles_||sharedBudget)binding.instance->invoke(hook,args,&phaseSteps_,65536);else binding.instance->invoke(hook,args);}
  catch(const std::exception& error){binding.active=false;
    if(log_)log_(true,"[node="+nodes_[binding.node].definition.id+" binding="+binding.source+" hook="+hook+"] "+error.what());
  }
}
void Runtime::start() {
  if(started_)return;started_=true;
  beginPhase();
  for(auto& binding:bindings_)if(binding->active)invoke(*binding,"onStart",{binding->context});
  endPhase(0);
}
void Runtime::update(double seconds) {
  if(!started_)return;
  const double delta=std::isfinite(seconds)?std::clamp(seconds,0.0,.05):0.0;
  ++count.updates;
  for(auto& node:nodes_)if(node.animation.playing){
    const auto asset=world_->models.find(node.definition.geometry.model);
    if(asset==world_->models.end())continue;
    const auto clip=std::find_if(asset->second->animations.begin(),asset->second->animations.end(),[&](const auto& item){return item.name==node.animation.clip;});
    if(clip==asset->second->animations.end())continue;
    node.animation.time+=delta*node.animation.speed;
    if(clip->duration>0){
      if(node.animation.loop)node.animation.time=std::fmod(node.animation.time,clip->duration);
      else if(node.animation.time>=clip->duration){node.animation.time=clip->duration;node.animation.playing=false;}
    }else node.animation.playing=false;
  }
  beginPhase();
  for(auto& binding:bindings_)if(binding->active)invoke(*binding,"onUpdate",{binding->context,delta});
  endPhase(delta);
  if(vehicle_){vehicle_->update(delta,vehicleInput_);vehicle_->apply(nodes_);}
}
std::string Runtime::interact(const std::string& elementId) {
  auto found=index_.find(elementId);if(found==index_.end())throw std::runtime_error("No clicked node: "+elementId);
  auto i=found->second;
  while(i!=noParent) {
    auto binding=std::find_if(bindings_.begin(),bindings_.end(),[i](const auto& b){return b->node==i;});
    if(binding!=bindings_.end()) {
      auto& b=**binding;
      beginPhase();
      if(b.active)invoke(b,"onInteract",{b.context,Value::Map{{"type","click"},{"targetId",elementId},{"bindingId",nodes_[i].definition.id}}});
      endPhase(0);
      return nodes_[i].definition.id;
    }
    i=nodes_[i].definition.parent;
  }
  return elementId;
}
bool Runtime::hasInteraction(const std::string& elementId) const {
  const auto found=index_.find(elementId);if(found==index_.end())return false;
  auto node=found->second;while(node!=noParent){
    const auto binding=std::find_if(bindings_.begin(),bindings_.end(),[node](const auto& b){return b->node==node;});
    if(binding!=bindings_.end())return (*binding)->active&&(*binding)->instance->hasHook("onInteract");
    node=nodes_[node].definition.parent;
  }
  return false;
}
bool Runtime::input(const std::string& action,const std::string& source) {
  static const std::set<std::string> actions{"menu","primary","spell_1","spell_2","spell_3","spell_4","spell_melee","spell_next"};
  if(!started_||!actions.contains(action)||(source!="keyboard"&&source!="controller")||
     std::find(world_->extensions.begin(),world_->extensions.end(),"input-v1")==world_->extensions.end())return false;
  const Value event=Value::Map{{"action",action},{"phase","pressed"},{"source",source}};
  bool delivered=false;
  beginPhase();
  for(auto& binding:bindings_)if(binding->active&&binding->instance->hasHook("onInput")) {
    delivered=true;invoke(*binding,"onInput",{binding->context,event},true);
  }
  endPhase(0);
  return delivered;
}
VehicleSimulation* Runtime::vehicle() noexcept{return vehicle_.get();}
const VehicleSimulation* Runtime::vehicle() const noexcept{return vehicle_.get();}
void Runtime::setVehicleInput(VehicleInput input){vehicleInput_=input;}
Value Runtime::vehicleState() const {
  if(!vehicle_)return Value::Map{{"available",false}};
  const auto& t=vehicle_->telemetry();Value::Array parts;
  for(const auto& part:vehicle_->parts())parts.emplace_back(Value::Map{{"id",part.id},{"kind",part.kind},{"mass",part.mass},{"damage",part.damage},{"detached",part.detached}});
  return Value::Map{{"available",true},{"position",vecValue(t.position)},{"heading",t.heading},{"speed",t.speed},{"speedKph",t.speedKph},
    {"rpm",t.engineRpm},{"engineRpm",t.engineRpm},{"gear",t.gear},{"steeringDegrees",t.steeringDegrees},{"throttle",t.throttle},{"brake",t.brake},
    {"mass",t.mass},{"damage",t.damage},{"elapsed",t.elapsed},{"distance",t.distance},{"impacts",static_cast<double>(t.impacts)},
    {"detachedParts",static_cast<double>(t.detachedParts)},{"lastImpactSpeedKph",t.lastImpactSpeedKph},{"lastImpulse",t.lastImpulse},
    {"peakDecelerationG",t.peakDecelerationG},{"brakingDistance",t.brakingDistance},{"parts",std::move(parts)}};
}
bool Runtime::vehicleAction(const std::string& action){
  if(!vehicle_)return false;
  if(action=="reset"){vehicle_->reset();vehicleInput_={};vehicle_->apply(nodes_);return true;}
  if(action=="inspect"){
    if(vehicle_->telemetry().speedKph>.72)return false;
    vehicleInput_={};vehicle_->setExploded(!vehicle_->exploded());vehicle_->apply(nodes_);return true;
  }
  return false;
}
const World& Runtime::world()const{return *world_;}
const std::vector<RuntimeNode>& Runtime::nodes()const{return nodes_;}
RuntimeNode& Runtime::find(const std::string& id) {auto found=index_.find(id);if(found==index_.end())throw std::runtime_error("Node not found in current world: "+id);return nodes_[found->second];}
const RuntimeNode& Runtime::find(const std::string& id)const {auto found=index_.find(id);if(found==index_.end())throw std::runtime_error("Node not found in current world: "+id);return nodes_[found->second];}
Material Runtime::material(std::size_t i)const {const auto& node=nodes_.at(i);return resolveStyle(node.definition,*world_,node.overrideStyle);}
Value::Map Runtime::storage(const std::string& id)const {for(const auto& binding:bindings_)if(nodes_[binding->node].definition.id==id)return binding->instance->storage();return {};}
std::size_t Runtime::activeBindings()const {return std::count_if(bindings_.begin(),bindings_.end(),[](const auto& b){return b->active;});}
const ParticleEngine* Runtime::particleEngine() const noexcept {return particles_.get();}
std::size_t Runtime::particleCount() const {
  if(!particles_)return 0;
  std::size_t total=0;
  for(std::size_t i=0;i<nodes_.size();++i)total+=particles_->live(i).size();
  return total;
}
void Runtime::setSharedState(Value::Map snapshot){validateState(snapshot);sharedState_=std::move(snapshot);}
const Value::Map* Runtime::sharedState() const noexcept {return sharedState_?&*sharedState_:nullptr;}
void Runtime::setViewerState(Value::Map viewer){validateState(viewer);viewer_=std::move(viewer);}
void Runtime::setActionSink(ActionSink sink){actionSink_=std::move(sink);}
std::map<std::string,std::string> Runtime::takeTextChanges(){auto result=std::move(textChanges_);textChanges_.clear();return result;}
void Runtime::beginPhase() {
  phaseSteps_=262144;
  if(particles_&&!simulationFailed_) {
    try{particles_->beginStep();}
    catch(const std::exception& error) {
      simulationFailed_=true;
      if(log_)log_(true,std::string("Particle phase failed; reload to restart: ")+error.what());
    }
  }
}
void Runtime::endPhase(double seconds) {
  if(particles_&&!simulationFailed_) {
    try{particles_->endStep(seconds);}
    catch(const std::exception& error) {
      particles_->abortStep();simulationFailed_=true;
      if(log_)log_(true,std::string("Particle phase failed; reload to restart: ")+error.what());
    }
  }
}
Value Runtime::api(std::size_t bindingIndex,const std::string& method,const std::vector<Value>& args) {
  auto& binding=*bindings_.at(bindingIndex);const auto& self=nodes_[binding.node].definition.id;
  const auto target=[&](std::size_t argument){return args.size()>argument?args[argument].string():self;};
  static const std::set<std::string> particleMethods={"spawnParticle","removeParticle","setParticle","getParticle","particleIds","neighbors","particleCount","random"};
  if(particleMethods.contains(method)) {
    if(!particles_)throw std::runtime_error("Particle API requires extensions: [\"particles-v1\"]");
    if(simulationFailed_)throw std::runtime_error("Particle simulation is stopped; reload to restart");
    const auto particleId=[&](std::size_t index) {
      const auto numeric=args.at(index).number();
      if(numeric<1||numeric>1000000||std::floor(numeric)!=numeric)
        throw std::runtime_error("Particle id must be an integer between 1 and 1000000");
      return static_cast<std::uint32_t>(numeric);
    };
    const auto numericIds=[](const auto& ids) {
      Value::Array result;result.reserve(ids.size());
      for(const auto id:ids)result.emplace_back(static_cast<double>(id));
      return Value(std::move(result));
    };
    if(method=="random") {
      countArgs(args,0,0);
      randomState_^=randomState_<<13;randomState_^=randomState_>>17;randomState_^=randomState_<<5;
      return static_cast<double>(randomState_)/4294967296.;
    }
    if(method=="spawnParticle") {
      countArgs(args,2,2);
      auto specification=args[1].map();
      if(!specification.contains("color")) {
        const auto& system=args[0].string();
        const auto found=index_.find(system);
        if(found==index_.end()||nodes_[found->second].definition.geometry.type!=Geometry::Type::Particles)
          throw std::runtime_error("Unknown particle system: "+system);
        specification.emplace("color",material(found->second).color);
      }
      const auto id=particles_->spawn(args[0].string(),specification);
      return id?Value(static_cast<double>(*id)):Value();
    }
    if(method=="particleIds"){countArgs(args,1,1);return numericIds(particles_->ids(args[0].string()));}
    if(method=="particleCount"){countArgs(args,1,1);return static_cast<double>(particles_->count(args[0].string()));}
    if(method=="getParticle") {
      countArgs(args,2,2);const auto value=particles_->get(args[0].string(),particleId(1));
      return value?particleValue(*value):Value();
    }
    if(method=="setParticle"){countArgs(args,3,3);particles_->set(args[0].string(),particleId(1),args[2].map());return {};}
    if(method=="removeParticle"){countArgs(args,2,2);particles_->remove(args[0].string(),particleId(1));return {};}
    if(method=="neighbors") {
      countArgs(args,4,4);const auto limit=args[3].number();
      if(limit<1||limit>64||std::floor(limit)!=limit)throw std::runtime_error("Neighbor limit must be an integer between 1 and 64");
      return numericIds(particles_->neighbors(args[0].string(),particleId(1),args[2].number(),static_cast<std::size_t>(limit)));
    }
  }
  if(method=="playAnimation"||method=="stopAnimation"){
    if(std::find(world_->extensions.begin(),world_->extensions.end(),"models-v1")==world_->extensions.end())throw std::runtime_error("Animation API requires models-v1");
    countArgs(args,method=="playAnimation"?2:1,method=="playAnimation"?4:1);
    auto& node=find(args[0].string());
    if(node.definition.kind!=Kind::Element||node.definition.geometry.type!=Geometry::Type::Model)throw std::runtime_error("Animation target must be a model Element");
    if(method=="stopAnimation"){node.animation={};return true;}
    const auto asset=world_->models.find(node.definition.geometry.model);
    if(asset==world_->models.end())throw std::runtime_error("Model asset is unavailable");
    const auto& name=args[1].string();
    if(std::none_of(asset->second->animations.begin(),asset->second->animations.end(),[&](const auto& clip){return clip.name==name;}))throw std::runtime_error("Unknown model animation: "+name);
    const bool loop=args.size()>2?args[2].boolean():true;
    const double speed=args.size()>3?args[3].number():1.;
    if(speed<=0||speed>4)throw std::runtime_error("Animation speed must be greater than zero and at most 4");
    if(node.animation.clip==name&&node.animation.playing&&node.animation.loop==loop&&node.animation.speed==speed)return true;
    node.animation={name,0,speed,loop,true};return true;
  }
  if(method=="getVehicle"||method=="vehicleAction"){
    if(!vehicle_)throw std::runtime_error("Vehicle API requires the vehicle-v1 extension");
    if(method=="getVehicle"){countArgs(args,0,0);return vehicleState();}
    countArgs(args,1,1);const auto& action=args[0].string();
    if(action!="reset"&&action!="inspect")throw std::runtime_error("Unknown vehicle action: "+action);
    return vehicleAction(action);
  }
  if(method=="getSharedState"){
    countArgs(args,0,0);return sharedState_?Value(*sharedState_):Value();
  }
  if(method=="getViewer"){countArgs(args,0,0);return viewer_;}
  if(method=="sendAction"){
    countArgs(args,2,2);
    if(std::find(world_->extensions.begin(),world_->extensions.end(),"shared-state-v1")==world_->extensions.end())throw std::runtime_error("sendAction requires shared-state-v1");
    const auto& kind=args[0].string();const auto& payload=args[1].map();
    if(kind.empty()||kind.size()>64||Value(payload).bytes()>4096)throw std::runtime_error("Shared action exceeds its budget");
    return actionSink_?actionSink_(kind,payload):false;
  }
  if(method=="setText"){
    countArgs(args,2,2);auto& node=find(args[0].string());const auto& text=args[1].string();
    if(node.definition.kind!=Kind::Element||node.definition.geometry.type!=Geometry::Type::Plane||node.definition.text.empty()||!node.definition.image.empty())throw std::runtime_error("setText requires an existing text plane");
    if(text.size()>Limits::textBytes||text.find('\0')!=std::string::npos)throw std::runtime_error("Text byte budget exceeded or embedded NUL");
    const std::string content=text.empty()?" ":text;
    if(node.definition.text!=content){node.definition.text=content;textChanges_.insert_or_assign(node.definition.id,content);}return {};
  }
  if(method=="find"){countArgs(args,1,1);return find(args[0].string()).definition.id;}
  if(method=="getState"){countArgs(args,0,1);return find(target(0)).state;}
  if(method=="setState") {
    countArgs(args,1,2);auto& node=find(args.size()==2?args[0].string():self);
    if(node.definition.kind==Kind::Element)throw std::runtime_error("Element has no state");
    auto next=node.state;for(const auto& [key,value]:args.back().map())next.insert_or_assign(key,value);validateState(next);node.state=std::move(next);return {};
  }
  if(method=="getTransform") {
    countArgs(args,0,1);const auto& t=find(target(0)).transform;
    return Value::Map{{"position",vecValue(t.position)},{"rotation",vecValue(t.rotation)},{"scale",vecValue(t.scale)},{"visible",t.visible}};
  }
  if(method=="setTransform") {
    countArgs(args,1,2);auto& node=find(args.size()==2?args[0].string():self);node.transform=applyTransform(node.transform,args.back().map());return {};
  }
  if(method=="setStyle") {
    countArgs(args,2,2);auto& node=find(args[0].string());if(node.definition.kind!=Kind::Element)throw std::runtime_error("Style overrides require an Element");
    const auto& patch=args[1].map();validateStyle(patch);auto next=node.overrideStyle;for(const auto& [key,value]:patch)next.insert_or_assign(key,value);node.overrideStyle=std::move(next);return {};
  }
  if(method=="clearStyle"){countArgs(args,1,1);auto& node=find(args[0].string());if(node.definition.kind!=Kind::Element)throw std::runtime_error("Style overrides require an Element");node.overrideStyle.clear();return {};}
  if(method=="log"){countArgs(args,1,1);if(log_)log_(false,"["+self+"] "+args[0].display());return {};}
  throw std::runtime_error("Unsupported Script API: ctx."+method);
}
} // namespace linkworld
