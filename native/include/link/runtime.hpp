#pragma once
#include "core.hpp"
#include "script.hpp"
#include "particles.hpp"
#include "vehicle.hpp"
namespace linkworld {
struct ModelPlayback { std::string clip;double time=0,speed=1;bool loop=true,playing=false; };
struct RuntimeNode { NodeDefinition definition; Transform transform; Value::Map state; StylePatch overrideStyle; ModelPlayback animation; };
struct RuntimeCounters { std::size_t activeWorlds=0,activeBindings=0,createdWorlds=0,destroyedWorlds=0,updates=0; };
RuntimeCounters counters();
class Runtime {
public:
  explicit Runtime(std::shared_ptr<const World>,LogFn log={});
  ~Runtime();
  Runtime(const Runtime&)=delete; Runtime& operator=(const Runtime&)=delete;
  void start(); void update(double seconds);
  std::string interact(const std::string& elementId);
  bool hasInteraction(const std::string& elementId) const;
  // Browser-originated semantic press; requires input-v1 and an active onInput handler.
  bool input(const std::string& action,const std::string& source="keyboard");
  const World& world() const;
  const std::vector<RuntimeNode>& nodes() const;
  RuntimeNode& find(const std::string& id);
  const RuntimeNode& find(const std::string& id) const;
  Material material(std::size_t index) const;
  Value::Map storage(const std::string& bindingId) const;
  std::size_t activeBindings() const;
  VehicleSimulation* vehicle() noexcept;
  const VehicleSimulation* vehicle() const noexcept;
  void setVehicleInput(VehicleInput);
  Value vehicleState() const;
  bool vehicleAction(const std::string& action);
  const ParticleEngine* particleEngine() const noexcept;
  std::size_t particleCount() const;
  using ActionSink=std::function<bool(const std::string&,Value::Map)>;
  void setSharedState(Value::Map snapshot);
  const Value::Map* sharedState() const noexcept;
  void setViewerState(Value::Map viewer);
  void setActionSink(ActionSink sink);
  std::map<std::string,std::string> takeTextChanges();

private:
  struct Binding; std::shared_ptr<const World> world_; std::vector<RuntimeNode> nodes_;
  std::map<std::string,std::size_t> index_; std::vector<std::unique_ptr<Binding>> bindings_; LogFn log_;
  std::optional<Value::Map> sharedState_;
  Value::Map viewer_;ActionSink actionSink_;
  std::map<std::string,std::string> textChanges_;
  bool started_=false,simulationFailed_=false;
  std::unique_ptr<ParticleEngine> particles_;
  std::unique_ptr<VehicleSimulation> vehicle_;
  VehicleInput vehicleInput_;
  std::size_t phaseSteps_=262144;
  std::uint32_t randomState_=0x4C494E4B;
  void beginPhase(); void endPhase(double);
  Value api(std::size_t binding,const std::string&,const std::vector<Value>&);
  void invoke(Binding&,const std::string&,const std::vector<Value>&,bool sharedBudget=false);
};
} // namespace linkworld
