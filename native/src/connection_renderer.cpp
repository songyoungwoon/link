// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <GL/gl.h>
#include "link/connection_renderer.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace linkworld {
namespace {
constexpr double pi=3.1415926535897932384626433832795;
constexpr GLenum currentProgram=0x8B8D,activeTexture=0x84E0,texture0=0x84C0;
constexpr GLenum maximumTextureUnits=0x84E2,texture3d=0x806F,textureCube=0x8513;
constexpr GLenum functionAdd=0x8006;
using Color=std::array<double,3>;
using Matrix=std::array<double,16>;
using UseProgram=void (APIENTRY*)(GLuint);
using ActiveTexture=void (APIENTRY*)(GLenum);
using BlendEquation=void (APIENTRY*)(GLenum);

template<class T> T optionalFunction(const char* name) noexcept {
  const auto address=wglGetProcAddress(name);
  if(!address||address==reinterpret_cast<PROC>(1)||address==reinterpret_cast<PROC>(2)||
     address==reinterpret_cast<PROC>(3)||address==reinterpret_cast<PROC>(-1))return nullptr;
  return reinterpret_cast<T>(address);
}

// Attribute stacks do not restore a GLSL program. Matrix stacks also need their
// own scopes. This deliberately never binds, clears or queries a framebuffer,
// mutates a viewport, or touches client arrays / VBO bindings.
class DrawState {
public:
  DrawState():use_(optionalFunction<UseProgram>("glUseProgram")),
              active_(optionalFunction<ActiveTexture>("glActiveTexture")),
              equation_(optionalFunction<BlendEquation>("glBlendEquation")) {
    glGetIntegerv(GL_MATRIX_MODE,&mode_);
    if(use_)glGetIntegerv(currentProgram,&program_);
    if(active_)glGetIntegerv(activeTexture,&unit_);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glMatrixMode(GL_PROJECTION);glPushMatrix();
    glMatrixMode(GL_MODELVIEW);glPushMatrix();
    if(use_)use_(0);
    GLint units=1;
    if(active_)glGetIntegerv(maximumTextureUnits,&units);
    units=std::clamp(units,1,32);
    for(GLint index=0;index<units;++index){
      if(active_)active_(texture0+static_cast<GLenum>(index));
      glDisable(GL_TEXTURE_1D);glDisable(GL_TEXTURE_2D);
      if(active_){glDisable(texture3d);glDisable(textureCube);}
    }
    if(active_)active_(texture0);
    if(equation_)equation_(functionAdd);
    glDisable(GL_LIGHTING);glDisable(GL_COLOR_MATERIAL);glDisable(GL_FOG);
    glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);
    glDisable(GL_STENCIL_TEST);glDisable(GL_ALPHA_TEST);glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);glDisable(GL_POLYGON_OFFSET_FILL);
    for(unsigned index=0;index<6;++index)glDisable(GL_CLIP_PLANE0+index);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    glShadeModel(GL_SMOOTH);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
  }
  ~DrawState(){
    glMatrixMode(GL_MODELVIEW);glPopMatrix();
    glMatrixMode(GL_PROJECTION);glPopMatrix();
    glPopAttrib();
    if(use_)use_(static_cast<GLuint>(program_));
    if(active_)active_(static_cast<GLenum>(unit_));
    glMatrixMode(static_cast<GLenum>(mode_));
  }
  DrawState(const DrawState&)=delete;
  DrawState& operator=(const DrawState&)=delete;
private:
  UseProgram use_=nullptr;ActiveTexture active_=nullptr;BlendEquation equation_=nullptr;
  GLint mode_=GL_MODELVIEW,program_=0,unit_=texture0;
};

double finite(double value,double fallback=0.) noexcept {return std::isfinite(value)?value:fallback;}
double saturated(double value) noexcept {return std::clamp(finite(value),0.,1.);}
double smooth(double value) noexcept {value=saturated(value);return value*value*(3.-2.*value);}
void screenMatrices(){glMatrixMode(GL_PROJECTION);glLoadIdentity();glMatrixMode(GL_MODELVIEW);glLoadIdentity();}
void sceneMatrices(const Matrix& view,const Matrix& projection){glMatrixMode(GL_PROJECTION);glLoadMatrixd(projection.data());glMatrixMode(GL_MODELVIEW);glLoadMatrixd(view.data());}
void tint(const Color& color,double alpha=1.) {glColor4d(color[0],color[1],color[2],saturated(alpha));}
void screenQuad(const Color& color,double alpha){
  if(alpha<=0)return;
  screenMatrices();glEnable(GL_BLEND);tint(color,alpha);
  glBegin(GL_QUADS);glVertex3d(-1,-1,0);glVertex3d(1,-1,0);glVertex3d(1,1,0);glVertex3d(-1,1,0);glEnd();
}
void background(bool comfort){
  screenMatrices();glDisable(GL_BLEND);
  const Color edge=comfort?Color{.77,.80,.84}:Color{.902,.918,.940};
  const Color center=comfort?Color{.88,.90,.93}:Color{.998,.998,1.};
  glBegin(GL_TRIANGLE_FAN);tint(center);glVertex3d(0,0,0);
  tint(edge);
  for(unsigned index=0;index<=64;++index){const auto angle=2*pi*index/64;glVertex3d(std::cos(angle)*2.,std::sin(angle)*2.,0);}
  glEnd();
}
std::uint32_t hash(std::uint32_t value) noexcept {
  value^=value>>16;value*=0x7feb352du;value^=value>>15;value*=0x846ca68bu;return value^(value>>16);
}
double random(unsigned index,unsigned channel) noexcept {return double(hash(index*0x9e3779b9u+channel*0x85ebca6bu+0x4c494e4bu)&0x00ffffffu)/16777216.;}
struct Trail {double x=0,y=0,distance=0,length=0,radius=0,brightness=1;Color color{};};
constexpr std::array<Color,10> palette{{
  Color{.015,.86,.91},Color{.94,.015,.77},Color{.26,.98,.015},Color{.90,.94,.015},
  Color{.93,.035,.13},Color{.035,.025,.040},Color{.018,.024,.032},Color{.35,.37,.40},
  Color{.015,.67,.89},Color{.78,.025,.89}
}};
std::array<Trail,128> trails(const ConnectionFrame& frame,std::size_t count){
  std::array<Trail,128> result{};
  const double distance=std::max(0.,finite(frame.flowDistance));
  const double progress=saturated(frame.tunnelProgress);
  for(std::size_t index=0;index<count;++index){
    const auto i=static_cast<unsigned>(index);
    const double angle=random(i,1)*2*pi;
    const double radial=1.45+std::pow(random(i,2),.58)*17.;
    const double span=150.+random(i,8)*35.;
    double position=std::fmod(random(i,3)*span-std::fmod(distance,span),span);
    if(position<0)position+=span;
    auto& trail=result[index];trail.x=std::cos(angle)*radial;trail.y=std::sin(angle)*radial;
    trail.distance=.85+position;trail.radius=.12+random(i,4)*.37;
    trail.length=(5.5+random(i,5)*16.)*(.65+progress*.80);
    trail.color=palette[hash(i+913u)%palette.size()];
    trail.brightness=.86+random(i,7)*.14;
    if(frame.comfort){
      for(auto& channel:trail.color)channel=channel*.62+.27;
      trail.length*=.72;trail.radius*=.86;
    }
  }
  std::sort(result.begin(),result.begin()+count,[](const Trail& a,const Trail& b){return a.distance>b.distance;});
  return result;
}

struct Ring {double z=0,radius=0,fade=1;};
void capsule(const Trail& trail,double enlargement,double alpha){
  const auto r=trail.radius*enlargement;
  const double length=trail.length;
  const std::array<Ring,8> rings{{
    {.98*r,0,1},{.86*r,.50*r,1},{.50*r,.86*r,1},{0,r,1},
    {-.30*length,r,1},{-.77*length,.88*r,.98},{-length,.32*r,.32},{-length-.14*r,0,0}
  }};
  constexpr unsigned sides=16;
  constexpr std::array<double,sides> cosine{1.,.9238795325112867,.7071067811865476,.3826834323650898,0.,-.3826834323650898,-.7071067811865476,-.9238795325112867,-1.,-.9238795325112867,-.7071067811865476,-.3826834323650898,0.,.3826834323650898,.7071067811865476,.9238795325112867};
  constexpr std::array<double,sides> sine{0.,.3826834323650898,.7071067811865476,.9238795325112867,1.,.9238795325112867,.7071067811865476,.3826834323650898,0.,-.3826834323650898,-.7071067811865476,-.9238795325112867,-1.,-.9238795325112867,-.7071067811865476,-.3826834323650898};
  const double radial=std::hypot(trail.x,trail.y);
  const double lightX=-trail.x/radial,lightY=-trail.y/radial;
  auto vertex=[&](const Ring& ring,unsigned side){
    side%=sides;
    const double shade=.78+.22*(.5+.5*(cosine[side]*lightX+sine[side]*lightY));
    Color color=trail.color;
    for(auto& channel:color)channel*=shade*trail.brightness;
    tint(color,alpha*ring.fade);
    glVertex3d(trail.x+cosine[side]*ring.radius,trail.y+sine[side]*ring.radius,-trail.distance+ring.z);
  };
  for(std::size_t row=0;row+1<rings.size();++row)
    for(unsigned side=0;side<sides;++side){
      vertex(rings[row],side);vertex(rings[row+1],side);
      vertex(rings[row+1],side+1);vertex(rings[row],side+1);
    }
}
void lightDisc(double z,double radius,double opacity){
  glBegin(GL_TRIANGLE_FAN);glColor4d(1,1,1,saturated(opacity));glVertex3d(0,0,z);
  glColor4d(1,1,1,0);
  for(unsigned index=0;index<=64;++index){const double angle=index*2*pi/64;glVertex3d(std::cos(angle)*radius,std::sin(angle)*radius,z);}
  glEnd();
}
} // namespace

void drawConnectionFlow(const ConnectionFrame& frame,const Matrix& view,const Matrix& projection){
  if(!frame.active())return;
  if(std::any_of(view.begin(),view.end(),[](double value){return !std::isfinite(value);})||
     std::any_of(projection.begin(),projection.end(),[](double value){return !std::isfinite(value);}))return;
  if(!wglGetCurrentContext())throw std::runtime_error("Connection rendering requires a current OpenGL context.");
  DrawState state;
  const Color white=frame.comfort?Color{.94,.955,.975}:Color{1.,1.,1.};
  if(frame.phase==ConnectionPhase::Reveal){screenQuad(white,saturated(frame.coverAlpha));return;}
  if(frame.phase==ConnectionPhase::Hold){screenQuad(white,1.);return;}
  background(frame.comfort);
  if(!frame.tunnelVisible())return;
  sceneMatrices(view,projection);glEnable(GL_BLEND);
  const double light=smooth(frame.lightAlpha);
  const double visibility=smooth(finite(frame.elapsed)/.32)*(1.-smooth((light-.06)/.88));
  const std::size_t count=frame.comfort?88:128;
  const auto geometry=trails(frame,count);
  // Rounded, tapered world-space tubes retain real binocular depth. Soft shells
  // provide a slight colored edge bloom without textures or a fullscreen shader.
  glEnable(GL_CULL_FACE);glCullFace(GL_BACK);glFrontFace(GL_CCW);
  glBegin(GL_QUADS);
  for(std::size_t index=0;index<count;++index){
    const auto& trail=geometry[index];
    capsule(trail,1.55,visibility*(frame.comfort?.040:.055));
    capsule(trail,1.20,visibility*(frame.comfort?.085:.14));
    capsule(trail,1.00,visibility*(frame.comfort?.70:.985));
  }
  glEnd();
  // A fixed point down the tunnel grows into the connection light. In VR the
  // supplied eye view keeps this point anchored while the head turns normally.
  lightDisc(-110.,8.+light*155.,.55+.45*light);
  if(light>0)screenQuad(white,std::pow(light,2.3));
}
} // namespace linkworld
