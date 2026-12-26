// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "vr.hpp"
#include <string>
namespace linkworld {
class Runtime;
// A bounded, snapshot-only presentation preview for the shared LINK Game profile.
// It supplies a direction intent, never a damage/hit decision or a client origin.
struct SpellAim {
  bool valid=false,enemyHit=false;
  Vec3 pointerOrigin{0,0,0},origin{0,0,0},point{0,0,0},direction{0,0,-1};
  double range=0,distance=0;
  std::string targetId,color;
};
// The host supplies the right-controller aim ray in VR, the camera ray on PC.
// Unfocused/untracked input and menus suppress this preview without changing
// physical head/controller tracking. Cooldown and MP do not prevent aiming.
SpellAim spellAim(const Runtime&,const VrRay&,bool inputReady=true) noexcept;
SpellAim spellAim(const Value::Map* snapshot,const std::string& spell,const VrRay&,
  bool inputReady=true,bool menuOpen=false) noexcept;
} // namespace linkworld
