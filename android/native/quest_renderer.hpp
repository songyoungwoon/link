// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "link/runtime.hpp"
#include "link/vr.hpp"
#include "link/aim.hpp"
#include <GLES3/gl3.h>
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace linkworld::quest {
struct Matrix {
  std::array<double,16> m{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
  Vec3 point(Vec3) const;
  Vec3 direction(Vec3) const;
};
// Uses the same T * Rx * Ry * Rz * S transform as the desktop renderer.
std::vector<Matrix> sceneMatrices(const Runtime&);
// Returns the nearest visible, raycast-enabled Element, or an empty string.
// Distance is in world metres. Disabled ancestors exclude the whole subtree.
std::string raycast(const Runtime&,const VrRay&,double* hitDistance=nullptr);

// This GLES 3 backend owns programs/meshes, but not textures provided through
// setNodeTexture. Create/destroy it while its EGL context is current.
struct ModelDrawStats {std::size_t colorDrawCalls=0,frustumCulledModels=0;};
class Renderer {
public:
  Renderer();~Renderer();
  Renderer(const Renderer&)=delete;Renderer& operator=(const Renderer&)=delete;
  void initialize();
  void shutdown() noexcept;
  void clearWorld();
  void begin(const VrPose& eye,const std::array<float,16>& projection,int width,int height,const std::string& background);
  void world(Runtime&);
  ModelDrawStats modelStats() const noexcept;
  void panel(GLuint texture,const VrPose& pose,double width=2.4,double height=1.6);
  void ray(const VrRay&,double length,bool active);
  // Stereo-correct world-space spell ray and endpoint, depth-tested against the world.
  void aim(const SpellAim&);
  // Pixel rows are top-to-bottom, with premultiplied alpha, matching Android
  // Bitmap/Canvas. The shader converts to straight alpha for blending. Caller may
  // release CPU pixels immediately after this call. RGBA8 textures are owned by
  // the caller and must be released explicitly before EGL teardown.
  GLuint uploadRgba(int width,int height,const void* pixels);
  void releaseTexture(GLuint);
  void setNodeTexture(const std::string& id,GLuint texture);
private:
  struct Impl;std::unique_ptr<Impl> impl_;
};
} // namespace linkworld::quest
