#pragma once
// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "vr_browser.hpp"
#include <cstddef>
#include <memory>

namespace linkworld {
struct VrBrowserGraphicsStats {std::size_t textures=0,bytes=0,uploads=0;};
// Browser-owned UI rendered from its model, never captured from a desktop window.
// The WGL/render thread owns every call. clear() must run while its GL context is
// current and before that context is destroyed; the destructor is a final guard.
class VrBrowserRenderer {
public:
  VrBrowserRenderer();~VrBrowserRenderer();
  VrBrowserRenderer(const VrBrowserRenderer&)=delete;
  VrBrowserRenderer& operator=(const VrBrowserRenderer&)=delete;
  void update(const VrBrowser&);
  // Local panel +Z faces the viewer; UV coordinates start at the upper left.
  // Never changes the target framebuffer or viewport. Caller renders each eye.
  void draw(const VrPose&,const VrMatrix& view,const VrMatrix& projection,
            double width=2.4,double height=1.6) const;
  void clear() noexcept;
  VrBrowserGraphicsStats stats() const noexcept;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
} // namespace linkworld
