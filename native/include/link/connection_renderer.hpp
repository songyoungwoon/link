#pragma once
// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "connection.hpp"
#include <array>

namespace linkworld {
// Browser-owned 3D connection presentation. The caller keeps its current target
// framebuffer/viewport and supplies transition-local, head-tracked eye matrices.
// Tunnel/Light/Hold cover the destination; Reveal draws only a fading light veil.
// No GL resources, context, camera, world, texture or scene ownership is retained.
void drawConnectionFlow(const ConnectionFrame&,
                        const std::array<double,16>& view,
                        const std::array<double,16>& projection);
} // namespace linkworld
