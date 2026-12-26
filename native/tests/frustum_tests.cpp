// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "link/frustum.hpp"
#include "link/vr.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
namespace {
using namespace linkworld;
using Matrix=std::array<double,16>;
void check(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
Matrix identity(){return {1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};}
Matrix multiply(const Matrix& a,const Matrix& b){Matrix result{};for(std::size_t col=0;col<4;++col)for(std::size_t row=0;row<4;++row)for(std::size_t k=0;k<4;++k)result[col*4+row]+=a[k*4+row]*b[col*4+k];return result;}
void planesAndBounds(){
  const auto matrix=identity();
  check(aabbIntersectsFrustum({-.5,-.5,-.5},{.5,.5,.5},matrix),"A centered box must remain visible");
  for(std::size_t axis=0;axis<3;++axis)for(const double sign:{-1.,1.}){
    Vec3 minimum{-.1,-.1,-.1},maximum{.1,.1,.1};minimum[axis]=sign>0?2:-3;maximum[axis]=sign>0?3:-2;
    check(!aabbIntersectsFrustum(minimum,maximum,matrix),"Every one of the six clip planes must reject a fully outside box");
    minimum[axis]=sign>0?.9:-1.1;maximum[axis]=sign>0?1.1:-.9;
    check(aabbIntersectsFrustum(minimum,maximum,matrix),"A box crossing a clip boundary must remain visible");
    minimum[axis]=maximum[axis]=sign;
    check(aabbIntersectsFrustum(minimum,maximum,matrix),"A boundary-touching flat box must remain visible");
  }
  check(aabbIntersectsFrustum({-10,-10,-10},{10,10,10},matrix),"Frustum-containing cells cannot be rejected by corner-only point tests");
  check(aabbIntersectsFrustum({0,0,0},{0,0,0},matrix),"Valid point/planar bounds are not inverted bounds");
  check(aabbIntersectsFrustum({1.000002,0,0},{1.000003,.1,.1},matrix),"Float shader precision needs a conservative edge margin");
  check(!aabbIntersectsFrustum({1.001,0,0},{1.002,.1,.1},matrix),"A clearly outside box must still be culled");
}
void perspectiveAndTransforms(){
  const auto projection=vrProjectionMatrix(VrFov{},.1,100).m;
  check(aabbIntersectsFrustum({-.5,-.5,-4},{.5,.5,-3},projection),"Perspective front geometry must remain visible");
  check(!aabbIntersectsFrustum({-.5,-.5,2},{.5,.5,3},projection),"Geometry wholly behind the eye must be rejected without dividing by w");
  check(!aabbIntersectsFrustum({-.1,-.1,-.05},{.1,.1,-.02},projection),"Geometry wholly before the near clip plane must be rejected");
  check(!aabbIntersectsFrustum({-1,-1,-120},{1,1,-110},projection),"Geometry beyond the far plane must be rejected");
  check(aabbIntersectsFrustum({-.05,-.05,-.2},{.05,.05,.1},projection),"An AABB crossing the eye/near plane must remain visible");
  check(aabbIntersectsFrustum({-100,-100,-100},{100,100,100},projection),"Cells surrounding the viewer must not disappear");
  auto model=identity();model[0]=-3;model[5]=.4;model[10]=2;model[12]=.5;model[14]=-5;
  check(aabbIntersectsFrustum({-.4,-.4,-.4},{.4,.4,.4},multiply(projection,model)),"Mirrored nonuniform model transforms must retain visible cells");
  model[12]=100;
  check(!aabbIntersectsFrustum({-.4,-.4,-.4},{.4,.4,.4},multiply(projection,model)),"Transformed off-screen cells must be rejected");
  model=identity();model[12]=-3;
  const auto view=vrViewMatrix({{0,0,0},vrQuaternionFromYaw(3.141592653589793/2)}).m;
  check(aabbIntersectsFrustum({-.1,-.1,-.1},{.1,.1,.1},multiply(projection,multiply(view,model))),"World/view rotation must follow the tracked eye");
  model[12]=3;
  check(!aabbIntersectsFrustum({-.1,-.1,-.1},{.1,.1,.1},multiply(projection,multiply(view,model))),"Tracked eye orientation must reject opposite-direction cells");
}
void stereoAndInvalid(){
  VrFov left{-.8,.35,.7,-.7},right{-.35,.8,.7,-.7};
  const Vec3 minimum{.85,-.05,-2.05},maximum{.95,.05,-1.95};
  check(!aabbIntersectsFrustum(minimum,maximum,vrProjectionMatrix(left).m),"Left off-axis eye must use its own projection");
  check(aabbIntersectsFrustum(minimum,maximum,vrProjectionMatrix(right).m),"Right-eye-only visible cells must not inherit left-eye rejection");
  auto matrix=identity();
  check(aabbIntersectsFrustum({2,0,0},{1,1,1},matrix),"Inverted bounds fail open");
  for(const double invalid:{std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()}){
    auto bounds=minimum;bounds[1]=invalid;
    check(aabbIntersectsFrustum(bounds,maximum,matrix),"Nonfinite bounds fail open");
    matrix=identity();matrix[7]=invalid;
    check(aabbIntersectsFrustum(minimum,maximum,matrix),"Nonfinite matrices fail open");
  }
  matrix={};check(aabbIntersectsFrustum(minimum,maximum,matrix),"A collapsed clip transform must fail open");
  matrix=identity();matrix[0]=std::numeric_limits<double>::max();
  check(aabbIntersectsFrustum({2,0,0},{3,1,1},matrix),"Transform overflow fails open");
}
}
int main(){try{planesAndBounds();perspectiveAndTransforms();stereoAndInvalid();std::cout<<"PASS conservative AABB/frustum planes, transformed cells, stereo eyes and invalid input\n";return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
