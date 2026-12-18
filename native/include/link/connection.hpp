#pragma once
// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0

namespace linkworld {
// Browser-owned connection presentation, independent of world Script and I/O.
enum class ConnectionPhase { Idle,Tunnel,Light,Hold,Reveal,Complete };

struct ConnectionFrame {
  ConnectionPhase phase=ConnectionPhase::Idle;
  // Logical presentation time, bounded to [0,6.9]. It pauses in Hold/focus loss.
  double elapsed=0,tunnelProgress=0,flowDistance=0,flowSpeed=0;
  double lightAlpha=0,coverAlpha=0,revealProgress=0;
  bool comfort=false;
  bool active() const noexcept;
  bool destinationVisible() const noexcept;
  bool tunnelVisible() const noexcept;
};

class ConnectionSequence {
public:
  static constexpr double tunnelSeconds=4.8,lightSeconds=1.1,revealSeconds=1.0;
  static constexpr double lightEnd=tunnelSeconds+lightSeconds;
  static constexpr double duration=lightEnd+revealSeconds;
  // A new start discards every prior phase and motion accumulator.
  void start(bool comfort=false) noexcept;
  // Nonfinite/negative dt contributes no time; a single call advances <=100ms.
  // Readiness means the destination's CPU AND GPU resources are usable.
  // Unfocused calls preserve the complete sample, including readiness changes.
  const ConnectionFrame& advance(double seconds,bool destinationReady,bool focused=true) noexcept;
  // Switching desktop/VR changes surrounding flow without restarting the timeline.
  void setComfort(bool comfort) noexcept;
  const ConnectionFrame& frame() const noexcept {return frame_;}
  bool active() const noexcept {return frame_.active();}
  // Cancelling hides this presentation immediately; navigation remains caller-owned.
  void cancel() noexcept;
  void reset() noexcept;
private:
  ConnectionFrame frame_;
  void sample() noexcept;
};
// coverAlpha is full presentation coverage before Reveal (not a white overlay).
// The renderer draws a tunnel in Tunnel/Light and uses lightAlpha to whiten it.
// Hold is solid white. Reveal uses coverAlpha as a white overlay on the world.
} // namespace linkworld
