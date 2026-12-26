// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "core.hpp"
namespace linkworld {
// Conservative OpenGL clip-space test (-w <= x,y,z <= w), column-major matrix.
// Pass projection * view * world for a model-local AABB. Near-plane crossings,
// boundary tolerance, non-finite input and inverted bounds remain visible.
bool aabbIntersectsFrustum(Vec3 minimum,Vec3 maximum,const std::array<double,16>& clipFromLocal) noexcept;
} // namespace linkworld
