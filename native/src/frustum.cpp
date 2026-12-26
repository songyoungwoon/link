// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "link/frustum.hpp"
#include <algorithm>
#include <cmath>
namespace linkworld {
bool aabbIntersectsFrustum(Vec3 minimum,Vec3 maximum,const std::array<double,16>& matrix) noexcept {
  for(std::size_t axis=0;axis<3;++axis)if(!std::isfinite(minimum[axis])||!std::isfinite(maximum[axis])||minimum[axis]>maximum[axis])return true;
  for(const auto value:matrix)if(!std::isfinite(value))return true;
  std::array<std::array<double,4>,8> corners{};
  for(std::size_t index=0;index<corners.size();++index){
    const std::array<double,4> local{index&1?maximum[0]:minimum[0],index&2?maximum[1]:minimum[1],index&4?maximum[2]:minimum[2],1};
    auto& clip=corners[index];
    for(std::size_t row=0;row<4;++row){
      for(std::size_t col=0;col<4;++col)clip[row]+=matrix[col*4+row]*local[col];
      if(!std::isfinite(clip[row]))return true;
    }
  }
  // Do not divide by w: boxes crossing the eye/near plane need all eight
  // homogeneous corners, including corners whose w is zero or negative.
  for(std::size_t axis=0;axis<3;++axis)for(const double sign:{-1.,1.}){
    bool outside=true;
    for(const auto& clip:corners){
      const double tolerance=1e-5*std::max({1.,std::abs(clip[3]),std::abs(clip[axis])});
      if(clip[3]+sign*clip[axis]>=-tolerance){outside=false;break;}
    }
    if(outside)return false;
  }
  return true;
}
} // namespace linkworld
