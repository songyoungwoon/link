#pragma once
#include "core.hpp"

namespace linkworld {
struct RuntimeNode;
// Browser-originated controls. Positive steering turns right; negative throttle requests reverse.
struct VehicleInput { double throttle=0,steering=0,brake=0;bool handbrake=false; };
struct VehicleTelemetry {
  Vec3 position{0,0,0};
  double heading=0,speed=0,speedKph=0,engineRpm=850,steeringDegrees=0,throttle=0,brake=0;
  double mass=0,damage=0,distance=0,elapsed=0,lastImpactSpeedKph=0,lastImpulse=0,peakDecelerationG=0,brakingDistance=0;
  int gear=0;
  std::size_t impacts=0,detachedParts=0;
  std::string lastCollider;
};
struct VehiclePartState { std::string id,kind;double mass=0,damage=0;bool detached=false; };
struct VehicleCamera { Vec3 eye,target; };
// A bounded, deterministic planar mechanical approximation. It is not a structural/FEM solver.
// The vehicle-v1 extension opts into native simulation; an ordinary World remains unaffected.
class VehicleSimulation {
public:
  explicit VehicleSimulation(const World&);
  ~VehicleSimulation();
  VehicleSimulation(const VehicleSimulation&)=delete;
  VehicleSimulation& operator=(const VehicleSimulation&)=delete;
  bool enabled() const noexcept;
  void update(double seconds,const VehicleInput&);
  void reset();
  // Rejects nonfinite, out-of-bounds and obstacle-overlapping starts without modifying the car.
  bool resetAt(Vec3 position,double headingDegrees=0);
  // Reset to the authored crashStart/brakeStart pose; does not automate the pedals.
  bool startTest(const std::string& kind);
  void setExploded(bool);
  bool exploded() const noexcept;
  void apply(std::vector<RuntimeNode>&) const;
  const VehicleTelemetry& telemetry() const noexcept;
  const std::vector<VehiclePartState>& parts() const noexcept;
  Vec3 position() const noexcept;
  Vec3 forward() const noexcept;
  VehicleCamera camera(bool cockpit) const noexcept;
private:
  struct Impl;std::unique_ptr<Impl> impl_;
};
} // namespace linkworld
