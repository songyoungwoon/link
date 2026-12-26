#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <GL/gl.h>
#include "link/desktop.hpp"
#include "link/aim.hpp"
#include "link/interaction.hpp"
#include "link/connection.hpp"
#include "link/connection_renderer.hpp"
#include "link/xr.hpp"
#include "link/shared.hpp"
#include "link/voice.hpp"
#include "link/remote.hpp"
#include "link/text.hpp"
#include <charconv>
#include "link/navigation.hpp"
#include "link/walk.hpp"
#include "link/vr_browser.hpp"
#include "link/vr_browser_renderer.hpp"
#include "link/textures.hpp"
#include "link/model_renderer.hpp"
#include "link/model.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>

namespace linkworld {
namespace {
constexpr double pi=3.14159265358979323846;
using Clock=std::chrono::steady_clock;
std::wstring wide(const std::string& value) {
  if(value.empty()) return {};
  int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0);
  if(!n) return L"[invalid UTF-8]";
  std::wstring result(n,L'\0'); MultiByteToWideChar(CP_UTF8,0,value.data(),static_cast<int>(value.size()),result.data(),n); return result;
}
std::string utf8(const std::wstring& value) {
  if(value.empty()) return {};
  int n=WideCharToMultiByte(CP_UTF8,0,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);
  std::string result(n,'\0'); WideCharToMultiByte(CP_UTF8,0,value.data(),static_cast<int>(value.size()),result.data(),n,nullptr,nullptr); return result;
}
std::wstring windowText(HWND window) { std::wstring result(GetWindowTextLengthW(window)+1,L'\0'); result.resize(GetWindowTextW(window,result.data(),static_cast<int>(result.size()))); return result; }
void setText(HWND window,const std::wstring& value) { if(windowText(window)!=value) SetWindowTextW(window,value.c_str()); }
Vec3 add(Vec3 a,Vec3 b) { return {a[0]+b[0],a[1]+b[1],a[2]+b[2]}; }
Vec3 sub(Vec3 a,Vec3 b) { return {a[0]-b[0],a[1]-b[1],a[2]-b[2]}; }
Vec3 mul(Vec3 a,double b) { return {a[0]*b,a[1]*b,a[2]*b}; }
double dot(Vec3 a,Vec3 b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
Vec3 cross(Vec3 a,Vec3 b) { return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]}; }
Vec3 unit(Vec3 a) { double n=std::sqrt(dot(a,a)); return n>1e-12?mul(a,1/n):Vec3{0,0,0}; }
struct Matrix {
  std::array<double,16> m{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
  Vec3 point(Vec3 v) const { return {m[0]*v[0]+m[4]*v[1]+m[8]*v[2]+m[12],m[1]*v[0]+m[5]*v[1]+m[9]*v[2]+m[13],m[2]*v[0]+m[6]*v[1]+m[10]*v[2]+m[14]}; }
  Vec3 direction(Vec3 v) const { return sub(point(v),point({0,0,0})); }
};
Matrix product(const Matrix& a,const Matrix& b) {
  Matrix r; r.m.fill(0);
  for(int c=0;c<4;++c) for(int row=0;row<4;++row) for(int k=0;k<4;++k) r.m[c*4+row]+=a.m[k*4+row]*b.m[c*4+k];
  return r;
}
Matrix localMatrix(const Transform& t) {
  Matrix r; r.m[12]=t.position[0];r.m[13]=t.position[1];r.m[14]=t.position[2];
  for(int axis=0;axis<3;++axis) {
    Matrix a;double c=std::cos(t.rotation[axis]*pi/180),s=std::sin(t.rotation[axis]*pi/180);
    if(axis==0) {a.m[5]=c;a.m[6]=s;a.m[9]=-s;a.m[10]=c;}
    if(axis==1) {a.m[0]=c;a.m[2]=-s;a.m[8]=s;a.m[10]=c;}
    if(axis==2) {a.m[0]=c;a.m[1]=s;a.m[4]=-s;a.m[5]=c;}
    r=product(r,a);
  }
  Matrix scale;scale.m[0]=t.scale[0];scale.m[5]=t.scale[1];scale.m[10]=t.scale[2];return product(r,scale);
}
bool inverse(const Matrix& a,Matrix& out) {
  const auto& m=a.m;
  double det=m[0]*(m[5]*m[10]-m[9]*m[6])-m[4]*(m[1]*m[10]-m[9]*m[2])+m[8]*(m[1]*m[6]-m[5]*m[2]);
  if(std::abs(det)<1e-12) return false;
  out.m[0]=(m[5]*m[10]-m[9]*m[6])/det;out.m[4]=(m[8]*m[6]-m[4]*m[10])/det;out.m[8]=(m[4]*m[9]-m[8]*m[5])/det;
  out.m[1]=(m[9]*m[2]-m[1]*m[10])/det;out.m[5]=(m[0]*m[10]-m[8]*m[2])/det;out.m[9]=(m[8]*m[1]-m[0]*m[9])/det;
  out.m[2]=(m[1]*m[6]-m[5]*m[2])/det;out.m[6]=(m[4]*m[2]-m[0]*m[6])/det;out.m[10]=(m[0]*m[5]-m[4]*m[1])/det;
  auto p=mul(out.direction({m[12],m[13],m[14]}),-1);out.m[12]=p[0];out.m[13]=p[1];out.m[14]=p[2];return true;
}
struct SceneMatrices { std::vector<Matrix> world;std::vector<bool> visible; };
SceneMatrices sceneMatrices(const Runtime& runtime) {
  SceneMatrices result;const auto& nodes=runtime.nodes();result.world.resize(nodes.size());result.visible.resize(nodes.size());
  // Semantic validation produces a parent-before-child flat tree.
  for(std::size_t i=0;i<nodes.size();++i) {
    auto p=nodes[i].definition.parent;auto local=localMatrix(nodes[i].transform);
    result.world[i]=p==noParent?local:product(result.world.at(p),local);
    result.visible[i]=nodes[i].transform.visible&&(p==noParent||result.visible.at(p));
  }
  return result;
}
struct Camera {
  Vec3 target{0,1,0};double yaw=.65,pitch=.48,distance=10;std::optional<VrPose> tracked;
  Vec3 eye() const { if(tracked)return tracked->position;return add(target,{distance*std::cos(pitch)*std::sin(yaw),distance*std::sin(pitch),distance*std::cos(pitch)*std::cos(yaw)}); }
  void jump(Vec3 position,Vec3 aim) { tracked.reset();target=aim;auto d=sub(position,target);distance=std::clamp(std::sqrt(dot(d,d)),.3,220.);yaw=std::atan2(d[0],d[2]);pitch=std::clamp(std::asin(std::clamp(d[1]/distance,-1.,1.)),-1.48,1.48); }
  void reset(const World& world) {jump(world.eye,world.target);}
  Vec3 forward() const { return tracked?vrRotate(tracked->orientation,{0,0,-1}):unit(sub(target,eye())); }
  Vec3 right() const { return tracked?vrRotate(tracked->orientation,{1,0,0}):unit(cross(forward(),{0,1,0})); }
  Vec3 up() const { return tracked?vrRotate(tracked->orientation,{0,1,0}):cross(right(),forward()); }
  Matrix view() const { if(tracked){Matrix result;result.m=vrViewMatrix(*tracked).m;return result;}auto s=right(),u=up(),f=forward(),e=eye();Matrix m;m.m={s[0],u[0],-f[0],0,s[1],u[1],-f[1],0,s[2],u[2],-f[2],0,-dot(s,e),-dot(u,e),dot(f,e),1};return m; }
};
double intersect(const Geometry& g,Vec3 o,Vec3 d) {
  constexpr double inf=std::numeric_limits<double>::infinity();
  if(g.type==Geometry::Type::Model){
    Geometry box;box.type=Geometry::Type::Box;Vec3 center{};
    for(std::size_t axis=0;axis<3;++axis){box.size[axis]=std::max(.001,g.modelMax[axis]-g.modelMin[axis]);center[axis]=(g.modelMax[axis]+g.modelMin[axis])/2;}
    return intersect(box,sub(o,center),d);
  }
  if(g.type==Geometry::Type::Frame){
    double best=inf;Geometry box;box.type=Geometry::Type::Box;
    box.size={g.size[0],g.border,g.depth};for(double sign:{-1.,1.})best=std::min(best,intersect(box,sub(o,{0,sign*(g.size[1]-g.border)/2,0}),d));
    box.size={g.border,g.size[1]-2*g.border,g.depth};for(double sign:{-1.,1.})best=std::min(best,intersect(box,sub(o,{sign*(g.size[0]-g.border)/2,0,0}),d));return best;
  }
  if(g.type==Geometry::Type::Cylinder){
    double best=inf,half=g.height/2,k=(g.radiusTop-g.radius)/g.height,c=(g.radius+g.radiusTop)/2;
    double a=d[0]*d[0]+d[2]*d[2]-k*k*d[1]*d[1],b=2*(o[0]*d[0]+o[2]*d[2]-(k*o[1]+c)*k*d[1]),cc=o[0]*o[0]+o[2]*o[2]-(k*o[1]+c)*(k*o[1]+c);
    auto side=[&](double t){double y=o[1]+t*d[1];if(t>1e-6&&y>=-half&&y<=half)best=std::min(best,t);};
    if(std::abs(a)<1e-12){if(std::abs(b)>1e-12)side(-cc/b);}else{double disc=b*b-4*a*cc;if(disc>=0){side((-b-std::sqrt(disc))/(2*a));side((-b+std::sqrt(disc))/(2*a));}}
    if(std::abs(d[1])>1e-12)for(int end=0;end<2;++end){double y=end?half:-half,r=end?g.radiusTop:g.radius,t=(y-o[1])/d[1];auto p=add(o,mul(d,t));if(t>1e-6&&p[0]*p[0]+p[2]*p[2]<=r*r)best=std::min(best,t);}return best;
  }
  if(g.type==Geometry::Type::Sphere) {
    double a=dot(d,d),b=2*dot(o,d),c=dot(o,o)-g.radius*g.radius,disc=b*b-4*a*c;
    if(a<1e-20||disc<0)return inf;double n=(-b-std::sqrt(disc))/(2*a),f=(-b+std::sqrt(disc))/(2*a);return n>1e-6?n:f>1e-6?f:inf;
  }
  if(g.type==Geometry::Type::Plane) {
    if(std::abs(d[2])<1e-12)return inf;double t=-o[2]/d[2];auto p=add(o,mul(d,t));
    return t>1e-6&&std::abs(p[0])<=g.size[0]/2&&std::abs(p[1])<=g.size[1]/2?t:inf;
  }
  double nearT=0,farT=inf;
  for(int a=0;a<3;++a) {
    double h=g.size[a]/2;
    if(std::abs(d[a])<1e-12){if(o[a]<-h||o[a]>h)return inf;continue;}
    double aT=(-h-o[a])/d[a],bT=(h-o[a])/d[a];if(aT>bT)std::swap(aT,bT);nearT=std::max(nearT,aT);farT=std::min(farT,bT);if(nearT>farT)return inf;
  }
  return nearT>1e-6?nearT:farT>1e-6?farT:inf;
}
std::size_t raycastRay(const Runtime& runtime,Vec3 origin,Vec3 direction,double* hitDistance=nullptr) {
  auto matrices=sceneMatrices(runtime);double closest=std::numeric_limits<double>::infinity();std::size_t hit=noParent;
  for(std::size_t i=0;i<runtime.nodes().size();++i) {
    const auto& n=runtime.nodes()[i];if(n.definition.kind!=Kind::Element||!matrices.visible[i]||runtime.material(i).opacity<=0)continue;
    bool excluded=false;auto ancestor=i;
    while(ancestor!=noParent){if(!runtime.nodes()[ancestor].definition.raycast){excluded=true;break;}ancestor=runtime.nodes()[ancestor].definition.parent;}
    if(excluded)continue;
    Matrix inv;if(!inverse(matrices.world[i],inv))continue;
    double t=std::numeric_limits<double>::infinity();
    if(n.definition.geometry.type==Geometry::Type::Particles) {
      if(const auto* particles=runtime.particleEngine())for(const auto& [id,particle]:particles->live(i)) {
        (void)id;Geometry sphere;sphere.type=Geometry::Type::Sphere;sphere.radius=particle.radius;
        t=std::min(t,intersect(sphere,sub(inv.point(origin),particle.position),inv.direction(direction)));
      }
    }else t=intersect(n.definition.geometry,inv.point(origin),inv.direction(direction));
    if(t<closest){closest=t;hit=i;}
  }
  if(hitDistance)*hitDistance=closest;return hit;
}
std::size_t raycast(const Runtime& runtime,const Camera& camera,int x,int y,int width,int height) {
  if(width<=0||height<=0)return noParent;
  const double tangent=std::tan(45*pi/360),aspect=double(width)/height;
  const Vec3 direction=unit(add(camera.forward(),add(mul(camera.right(),((2.*x/width)-1)*aspect*tangent),mul(camera.up(),(1-2.*y/height)*tangent))));
  return raycastRay(runtime,camera.eye(),direction);
}
void geometry(const Geometry& g) {
  if(g.type==Geometry::Type::Particles||g.type==Geometry::Type::Model)return;
  if(g.type==Geometry::Type::Frame){Geometry box;box.type=Geometry::Type::Box;box.size={g.size[0],g.border,g.depth};for(double sign:{-1.,1.}){glPushMatrix();glTranslated(0,sign*(g.size[1]-g.border)/2,0);geometry(box);glPopMatrix();}box.size={g.border,g.size[1]-2*g.border,g.depth};for(double sign:{-1.,1.}){glPushMatrix();glTranslated(sign*(g.size[0]-g.border)/2,0,0);geometry(box);glPopMatrix();}return;}
  if(g.type==Geometry::Type::Cylinder){constexpr int slices=40;double half=g.height/2;glBegin(GL_QUAD_STRIP);for(int i=0;i<=slices;++i){double angle=2*pi*i/slices,c=std::cos(angle),s=std::sin(angle);auto n=unit({c,(g.radius-g.radiusTop)/g.height,s});glNormal3dv(n.data());glVertex3d(g.radius*c,-half,g.radius*s);glVertex3d(g.radiusTop*c,half,g.radiusTop*s);}glEnd();for(int end=0;end<2;++end){double r=end?g.radiusTop:g.radius,y=end?half:-half;if(r<=0)continue;glBegin(GL_TRIANGLE_FAN);glNormal3d(0,end?1:-1,0);glVertex3d(0,y,0);for(int i=0;i<=slices;++i){double angle=(end?-1:1)*2*pi*i/slices;glVertex3d(r*std::cos(angle),y,r*std::sin(angle));}glEnd();}return;}
  if(g.type==Geometry::Type::Sphere) {
    constexpr int slices=28,stacks=18;
    for(int j=0;j<stacks;++j){double a=-pi/2+pi*j/stacks,b=-pi/2+pi*(j+1)/stacks;glBegin(GL_QUAD_STRIP);
      for(int i=0;i<=slices;++i){double u=2*pi*i/slices;for(double v:{b,a}){Vec3 n{std::cos(v)*std::cos(u),std::sin(v),std::cos(v)*std::sin(u)};glNormal3dv(n.data());auto p=mul(n,g.radius);glVertex3dv(p.data());}}glEnd();}return;
  }
  double x=g.size[0]/2,y=g.size[1]/2,z=g.size[2]/2;
  if(g.type==Geometry::Type::Plane){glBegin(GL_QUADS);glNormal3d(0,0,1);glVertex3d(-x,-y,0);glVertex3d(x,-y,0);glVertex3d(x,y,0);glVertex3d(-x,y,0);glEnd();return;}
  glBegin(GL_QUADS);
  glNormal3d(0,0,1);glVertex3d(-x,-y,z);glVertex3d(x,-y,z);glVertex3d(x,y,z);glVertex3d(-x,y,z);
  glNormal3d(0,0,-1);glVertex3d(x,-y,-z);glVertex3d(-x,-y,-z);glVertex3d(-x,y,-z);glVertex3d(x,y,-z);
  glNormal3d(1,0,0);glVertex3d(x,-y,z);glVertex3d(x,-y,-z);glVertex3d(x,y,-z);glVertex3d(x,y,z);
  glNormal3d(-1,0,0);glVertex3d(-x,-y,-z);glVertex3d(-x,-y,z);glVertex3d(-x,y,z);glVertex3d(-x,y,-z);
  glNormal3d(0,1,0);glVertex3d(-x,y,z);glVertex3d(x,y,z);glVertex3d(x,y,-z);glVertex3d(-x,y,-z);
  glNormal3d(0,-1,0);glVertex3d(-x,-y,-z);glVertex3d(x,-y,-z);glVertex3d(x,-y,z);glVertex3d(-x,-y,z);glEnd();
}
// Batched camera-facing disks, with one optional additive halo batch per cloud,
// rather than a sphere mesh and scene-node dispatch for every particle.
// Simulation positions/radii are local to the cloud and inherit its transform.
void particleCloud(const ParticleEngine& engine,std::size_t node,const Matrix& world,
                   const Camera& camera,const Material& material) {
  const auto& particles=engine.live(node);if(particles.empty())return;
  Matrix inv;if(!inverse(world,inv))return;
  const auto right=unit(inv.direction(camera.right())),up=unit(inv.direction(camera.up()));
  constexpr int sides=12;
  std::array<Vec3,sides+1> ring{};
  for(int side=0;side<=sides;++side) {
    const auto angle=side*2*pi/sides;ring[side]=add(mul(right,std::cos(angle)),mul(up,std::sin(angle)));
  }
  glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_POLYGON_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
  glDisable(GL_LIGHTING);glDisable(GL_TEXTURE_2D);glPolygonMode(GL_FRONT_AND_BACK,material.wireframe?GL_LINE:GL_FILL);
  glBegin(GL_TRIANGLES);
  for(const auto& [id,particle]:particles) {
    (void)id;
    const auto rgb=static_cast<unsigned>(std::stoul(particle.color.substr(1),nullptr,16));
    const Vec3 color{double((rgb>>16)&255)/255,double((rgb>>8)&255)/255,double(rgb&255)/255};
    for(int side=0;side<sides;++side) {
      const auto center=particle.position;
      const auto a=add(center,mul(ring[side],particle.radius));
      const auto b=add(center,mul(ring[side+1],particle.radius));
      glColor4d(std::min(1.,color[0]*1.15+.06),std::min(1.,color[1]*1.15+.06),std::min(1.,color[2]*1.15+.06),material.opacity);
      glVertex3dv(center.data());
      glColor4d(color[0]*.64,color[1]*.64,color[2]*.64,material.opacity);
      glVertex3dv(a.data());glVertex3dv(b.data());
    }
  }
  glEnd();
  if(material.emission>0&&!material.wireframe) {
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE);glDepthMask(GL_FALSE);
    const auto strength=material.emission/(1+material.emission);
    glBegin(GL_TRIANGLES);
    for(const auto& [id,particle]:particles) {
      (void)id;
      const auto rgb=static_cast<unsigned>(std::stoul(particle.color.substr(1),nullptr,16));
      const Vec3 color{double((rgb>>16)&255)/255,double((rgb>>8)&255)/255,double(rgb&255)/255};
      for(int side=0;side<sides;++side) {
        const auto center=particle.position;
        const auto a=add(center,mul(ring[side],particle.radius*2.1));
        const auto b=add(center,mul(ring[side+1],particle.radius*2.1));
        glColor4d(color[0],color[1],color[2],.2*strength*material.opacity);glVertex3dv(center.data());
        glColor4d(color[0],color[1],color[2],0);glVertex3dv(a.data());glVertex3dv(b.data());
      }
    }
    glEnd();
  }
  glPopAttrib();
}
// The surface class marks a texture used as an architectural material, rather
// than an exhibition photograph. Keep these out of the standalone photo viewer.
bool photoImage(const NodeDefinition& node){
  return !node.image.empty()&&std::find(node.classes.begin(),node.classes.end(),"surface")==node.classes.end();
}
void texturedQuad(const Texture& texture,double width,double height,double opacity=1){
  glDisable(GL_LIGHTING);glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture.id);glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);glColor4d(1,1,1,opacity);glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);glBegin(GL_QUADS);glTexCoord2d(texture.u0,texture.v1);glVertex3d(-width/2,-height/2,0);glTexCoord2d(texture.u1,texture.v1);glVertex3d(width/2,-height/2,0);glTexCoord2d(texture.u1,texture.v0);glVertex3d(width/2,height/2,0);glTexCoord2d(texture.u0,texture.v0);glVertex3d(-width/2,height/2,0);glEnd();glBindTexture(GL_TEXTURE_2D,0);glDisable(GL_TEXTURE_2D);glEnable(GL_LIGHTING);
}
void applyMaterial(const Material& m) {
  unsigned rgb=0xc4d9d0;try {rgb=static_cast<unsigned>(std::stoul(m.color.substr(1),nullptr,16));}catch(...){}
  GLfloat color[]={float((rgb>>16)&255)/255,float((rgb>>8)&255)/255,float(rgb&255)/255,float(m.opacity)};
  glMaterialfv(GL_FRONT_AND_BACK,GL_AMBIENT_AND_DIFFUSE,color);
  const double intensity=m.emission/(1+m.emission);GLfloat emission[]={float(color[0]*intensity),float(color[1]*intensity),float(color[2]*intensity),1};glMaterialfv(GL_FRONT_AND_BACK,GL_EMISSION,emission);
  GLfloat spec[]={float(.08+m.metalness*.7),float(.08+m.metalness*.7),float(.08+m.metalness*.7),1};
  glMaterialfv(GL_FRONT_AND_BACK,GL_SPECULAR,spec);glMaterialf(GL_FRONT_AND_BACK,GL_SHININESS,float(4+(1-m.roughness)*100));
  glPolygonMode(GL_FRONT_AND_BACK,m.wireframe?GL_LINE:GL_FILL);
}
enum ControlId {Address=100,Open,Reload,Home,Stop,Cancel,Gallery,RoomA,RoomB,NodeList,Inspector,Logs,Status,PreviousPhoto,NextPhoto,ClosePhoto,PhotoTitle,Menu,DeveloperTools,DeveloperClose,ErrorDetails,FocusAddress,VrToggle,VrRecenter,VrSnap,VrSmooth,EnterLink,MotorLab,BrowserPanel,BookmarkToggle,BookmarkList,VoiceToggle,VoiceMute,BookmarkFirst=300,BookmarkSecond,BookmarkRemoveFirst=400};
class Desktop {
public:
  explicit Desktop(std::filesystem::path root):navigator_(std::move(root),[this](bool error,const std::string& message){log(error,message);}){}
  ~Desktop(){endMouseLook();stopShared();stopVr();navigator_.stop();destroyGl();if(font_)DeleteObject(font_);if(mono_)DeleteObject(mono_);if(addressFont_)DeleteObject(addressFont_);if(background_)DeleteObject(background_);if(paper_)DeleteObject(paper_);if(photoBrush_)DeleteObject(photoBrush_);}
  int run(int show);
  std::string initialAddress;std::filesystem::path capturePath,smokePath,gallerySmokePath,shellSmokePath,afterlightSmokePath,particleSmokePath,modelSmokePath,lightingSmokePath,npcSmokePath,nexusSmokePath,vehicleSmokePath,magicSmokePath;
  std::filesystem::path mouseLookSmokePath;
  bool initialVr=false,expectConnectionFailure=false,vrStartupPending_=false;VrLocomotionOptions vrOptions;
  std::string playerName="Explorer",profile="default";std::filesystem::path profileDirectory;
  std::filesystem::path vrCheckPath,vrSmokePath,vrInputLogPath,vrBrowserSmokePath;
private:
  std::unique_ptr<OpenXrSession> xr_;
  VrBrowser vrBrowser_;VrBrowserRenderer vrBrowserGraphics_;VrPose vrBrowserPanel_{{0,1.57,-2.1},{}};
  bool vrBrowserOpen_=false,vrBrowserPanelReady_=false,vrBrowserNavigationPending_=false,vrWorldControlsArmed_=true;
  wchar_t vrBrowserHighSurrogate_=0;
  std::size_t browserHomeFrames_=0,browserPanelFrames_=0,browserUiClicks_=0,browserVirtualKeyPresses_=0,browserMenuOpens_=0;
  bool browserRoomAVisited_=false,browserRoomBVisited_=false,browserReturnedHome_=false,browserStartedHome_=false;
  bool vrBrowserVisible() const;void showVrBrowser();void applyVrBrowserCommand(const VrBrowserCommand&);
  void frameVrBrowser(const OpenXrSession::Frame&,double,bool,bool);void drawVrBrowser(const Camera&,const VrMatrix&,int,int);
  void vrBrowserCharacter(wchar_t);void vrBrowserSmoke();

  std::unique_ptr<SharedSession> shared_;
  std::size_t sharedGeneration_=0;std::string sharedKey_,sharedSavedToken_,sharedError_,sharedStatus_;
  std::optional<Vec3> sharedTeleport_;std::optional<double> sharedRespawn_;bool sharedFirst_=true,sharedObserver_=false;
  void startShared(Runtime&);void stopShared();void pollShared();
  VoiceChat voice_;
  void toggleVoice();void toggleVoiceMute();void pollVoice();void showBookmarks();
  void updateViewer(Runtime&,const Camera&,const std::optional<VrPose>& weapon={});
  void syncDynamicText(Runtime&);
  std::filesystem::path sessionFile() const;
  std::string readSessionToken(const std::string&) const;
  void saveSessionToken(const std::string&,const std::string&);

  bool frameInProgress_=false;unsigned modalLoops_=0;
  VrRig vrRig_;bool vrWanted_=false,vrRigReset_=true,vrRecenter_=false,vrRendering_=false,vrReferenceChangePending_=false;
  std::optional<VrPose> vrLastHead_;
  std::array<std::optional<VrRay>,2> vrRays_;
  std::array<double,2> vrDistances_{4,4};
  std::string vrError_,vrRuntime_;
  std::string vrInputState_,vrSessionState_;std::wstring vrInputText_;
  bool vrInputFocused_=false,vrHeadTracked_=false,vrLeftStickActive_=false,vrRightStickActive_=false;
  std::size_t vrFocusedFrames_=0,vrMovementFrames_=0,vrTurnFrames_=0;
  double vrMovedDistance_=0,vrTurnRadians_=0;
  std::string vrLeftProfile_,vrRightProfile_,vrBindingStatus_,vrLoggedInputState_;
  Clock::time_point vrNextInputLog_{};
  void recordVrInput(const OpenXrSession::Frame&);
  void setVrInputStatus(const std::string&,const std::wstring&);
  std::size_t vrFrames_=0,vrHeadSamples_=0,vrLeftSamples_=0,vrRightSamples_=0,vrClicks_=0,vrMenuInteractions_=0;
  int vrOldSwapInterval_=1;bool vrSwapChanged_=false;
  void startVr();void stopVr();void frameVr(double desktopDelta);void drawVrRays();void reportVr(const std::filesystem::path&,bool,const std::string&,bool);
  SpellAim spellAim_;
  void drawSpellAim(const Camera&);
  void drawScene(const Camera&,const VrMatrix&,int,int);
  ConnectionSequence connection_;std::string connectionTarget_;
  Matrix connectionAnchor_;bool connectionAnchorReady_=false,connectionStarted_=false,connectionFinished_=false;
  std::size_t connectionFrames_=0,connectionHeadFrames_=0,connectionCoveredMovement_=0;
  void advanceConnection(double,bool);void drawPresentedScene(const Camera&,const VrMatrix&,int,int);
  Navigator navigator_;NativeTextures textures_;NativeModels models_;HWND window_=nullptr,viewport_=nullptr,address_=nullptr,status_=nullptr,nodes_=nullptr,inspector_=nullptr,logs_=nullptr;
  std::map<int,HWND> controls_;HDC glDc_=nullptr;HGLRC glContext_=nullptr;HFONT font_=nullptr,mono_=nullptr;HBRUSH background_=nullptr,paper_=nullptr;
  HFONT addressFont_=nullptr;HBRUSH photoBrush_=nullptr;HWND tooltip_=nullptr;RECT addressPill_{},viewRect_{};bool toolsOpen_=false,shellActive_=false,shellLoading_=false,shellError_=false,shellVr_=false,addressComposing_=false,shellConnection_=false;int hovered_=0;int homeAnchor_=0,contentWidth_=0;
  int shellStage_=0;std::size_t shellCreated_=0;bool shellHome_=false,shellFocus_=false,shellTools_=false,shellResize_=false,shellDpi_=false,shellReload_=false,shellCancel_=false,shellFailure_=false;std::string shellFailureMessage_;
  UINT dpi_=96;int width_=1280,height_=820,viewWidth_=0,viewHeight_=0;Camera camera_;bool minimized_=false,dragged_=false;int dragButton_=0;POINT lastMouse_{},downMouse_{};
  std::array<bool,256> walkKeys_{};
  bool mouseLookLocked_=false,mouseLookRawRegistered_=false;unsigned mouseLookButtons_=0;std::string uiPointerDown_;
  bool mouseLookEligible()const;bool mouseLookTestMode()const;bool beginMouseLook();void endMouseLook();
  void mouseLookDelta(int,int);void mouseLookInput(HRAWINPUT);bool clipMouseLook();
  std::string uiTargetAt(int,int)const;bool clickUi(int,int,const std::string& expected={});
  int mouseLookStage_=0;
  Clock::time_point mouseLookSmokeStarted_=Clock::now();
  void mouseLookSmoke();void finishMouseLookSmoke(bool,const std::string& = {});
  bool vehicleDriving_=false,vehicleCockpit_=false,vehicleVrAnchored_=false,vehiclePedalsArmed_=false;
  std::size_t vehicleDrivingFrames_=0,vehiclePedalSuppressedFrames_=0,vehiclePedalArms_=0;double vehicleMaxSpeedKph_=0,vehicleSeatError_=0;
  VrPose vehicleStageHead_,vehicleSeatHead_;double vehicleSeatYaw_=0;
  int vehicleTest_=0;double vehicleTestTime_=0,vehicleBrakeStart_=0,vehicleBrakeMeters_=0,vehicleBrakeSpeed_=0;
  std::string vehicleResult_;
  bool vehicleCommand(WPARAM);bool vehicleInteract(const std::string&);void vehicleNeutral();
  void vehicleControls(double,bool,const OpenXrSession::Frame* = nullptr);
  void vehicleCamera();void vehicleVrCamera(const VrPose&,bool);void drawVehicleHud(int,int);
  void magicSmoke();void finishMagicSmoke(bool,const std::string& = {});
  int magicStage_=0;Clock::time_point magicTime_=Clock::now();double magicInitialMana_=0,magicInitialHp_=0;
  bool magicFireball_=false,magicFrost_=false,magicLightning_=false,magicHeal_=false;
  void vehicleSmoke();void finishVehicleSmoke(bool,const std::string& = {});
  int vehicleStage_=0;Clock::time_point vehicleSmokeTime_=Clock::now();Vec3 vehicleSmokeStart_{};
  double vehicleSmokeSpeed_=0,vehicleSmokeHeading_=0,vehicleSmokeDamage_=0,vehicleSmokeImpulse_=0;std::size_t vehicleSmokeParts_=0;
  bool vehicleSmokeDriven_=false,vehicleSmokeTurned_=false,vehicleSmokeBraked_=false,vehicleSmokeFocus_=false,vehicleSmokeCrash_=false,vehicleSmokeReset_=false;

  std::vector<std::string> nodeIds_;std::vector<std::wstring> logLines_;std::string selected_,lastStructure_,lastError_,displayAddress_,lastState_;std::wstring mode_=L"시작 화면";
  Clock::time_point previous_=Clock::now(),lastInspect_=Clock::now(),started_=Clock::now();std::size_t createdSeen_=0;std::size_t frames_=0,clicks_=0;std::string glDescription_;
  int smokeStage_=0,switches_=0,exitCode_=0,smokeDoorCycles_=0;bool smokeClicked_=false,smokeDrag_=false,smokePreserved_=false,smokeStones_=false,smokeHome_=false,smokeStopped_=false;std::size_t smokeNodeCount_=0;Clock::time_point smokeTime_=Clock::now();std::string smokeFailure_;
  std::vector<std::size_t> photoNodes_;std::size_t photoIndex_=0;int viewIndex_=0;bool photoOpen_=false;const Texture* viewerTexture_=nullptr;std::string renderError_;double maxTextureStepMs_=0;Clock::time_point texturesStarted_=Clock::now();
  int afterlightStage_=0;std::size_t afterlightBytes_=0;std::string afterlightFailure_;Clock::time_point afterlightTime_=Clock::now();Vec3 afterlightWalkStart_{};
  int galleryStage_=0;std::size_t galleryImages_=0,galleryTexts_=0,galleryBytes_=0;bool galleryPhotoClicked_=false,galleryViewer_=false,galleryPortal_=false,galleryText3d_=false,galleryHologram_=false,galleryWalk_=false,galleryBounds_=false,galleryLook_=false,galleryPortalCaptured_=false,galleryReload_=false,galleryReleased_=false;std::string galleryFailure_;Clock::time_point galleryTime_=Clock::now();Vec3 galleryWalkStart_{};std::string galleryPortalAddress_;std::size_t galleryWalkSteps_=0;double galleryWalkDistance_=0,galleryExpectedDistance_=0;
  static LRESULT CALLBACK windowProc(HWND,UINT,WPARAM,LPARAM);static LRESULT CALLBACK viewProc(HWND,UINT,WPARAM,LPARAM);
  static LRESULT CALLBACK buttonProc(HWND,UINT,WPARAM,LPARAM,UINT_PTR,DWORD_PTR);
  static LRESULT CALLBACK editProc(HWND,UINT,WPARAM,LPARAM,UINT_PTR,DWORD_PTR);
  LRESULT message(UINT,WPARAM,LPARAM);LRESULT viewMessage(UINT,WPARAM,LPARAM);
  int px(int n)const{return MulDiv(n,dpi_,96);}HWND control(const wchar_t*,const wchar_t*,DWORD,int,DWORD=0);
  void layout();void paint();void drawText(HDC,const std::wstring&,RECT,COLORREF,int=13,bool=false,UINT=DT_LEFT|DT_TOP|DT_NOPREFIX);
  void createControls();void initGl();void destroyGl();void render(bool present=true);void frame();void command(int);void request(const std::string&);
  void log(bool,const std::string&);void refreshInspector();void click(int,int);bool clickBinding(std::size_t);void smoke();void finishSmoke(bool);bool capture(const std::filesystem::path&);
  void afterlightSmoke();void finishAfterlightSmoke(bool);
  void lightingSmoke();void finishLightingSmoke(bool);
  int lightingStage_=0;std::size_t lightingViews_=0,lightingAssets_=0,lightingTriangles_=0;ModelGraphicsStats lightingStats_;std::string lightingFailure_;
  void modelSmoke();void finishModelSmoke(bool);
  void nexusSmoke();void finishNexusSmoke(bool,const std::string& failure={});
  int nexusStage_=0;std::size_t nexusModelCount_=0,nexusTriangles_=0;
  bool nexusHome_=false,nexusCameraStable_=false,nexusCancelled_=false,nexusTunnel_=false,nexusStream_=false,nexusLight_=false,nexusReveal_=false,nexusInputLocked_=false;Vec3 nexusEntryEye_{},nexusEntryForward_{};
  bool nexusIntro_=false,nexusInteraction_=false,nexusPortal_=false,nexusReload_=false;
  void npcSmoke();void finishNpcSmoke(bool,const std::string& failure={});
  int npcStage_=0;bool npcCameraStable_=true;std::size_t npcObservations_=0;std::string npcIdentity_,npcSource_,npcDestination_;
  double npcEpoch_=0,npcJourney_=0,npcReturnedEpoch_=0;
  std::optional<Value::Map> npcLatest_;bool npcDeparture_=false,npcArrival_=false,npcReturn_=false;

  int modelStage_=0;std::size_t modelAssets_=0,modelTriangles_=0;std::string modelFailure_;Clock::time_point modelTime_=Clock::now();
  void particleSmoke();void finishParticleSmoke(bool);
  int particleStage_=0;std::size_t particleInitial_=0;Vec3 particleStart_{};Clock::time_point particleTime_=Clock::now();std::string particleFailure_;
  void jumpView(int);void openPhoto(std::size_t);void closePhoto();void movePhoto(int);void setPhotoControls();void clearWorldGraphics();void renderPhoto();bool clickImage(bool);void gallerySmoke();void finishGallerySmoke(bool);
  bool walking()const;bool movementKey(WPARAM)const;void updateWalk(double);void lookWalk(int,int);
  void drawButton(const DRAWITEMSTRUCT&);void drawIcon(HDC,int,int,int,int,COLORREF);void toggleTools();void showMenu();void refreshShell();void createFonts();bool shortcut(WPARAM,bool,bool=false);void shellSmoke();void finishShellSmoke(bool);bool homeLayoutFits()const;
};

HWND Desktop::control(const wchar_t* kind,const wchar_t* text,DWORD style,int id,DWORD ex) {
  HWND child=CreateWindowExW(ex,kind,text,WS_CHILD|WS_VISIBLE|style,0,0,1,1,window_,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
  if(!child)throw std::runtime_error("Could not create native UI control");SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font_),TRUE);controls_[id]=child;
  if(std::wstring(kind)==L"BUTTON")SetWindowSubclass(child,buttonProc,1,reinterpret_cast<DWORD_PTR>(this));return child;
}
void Desktop::createFonts(){
  if(font_)DeleteObject(font_);if(mono_)DeleteObject(mono_);if(addressFont_)DeleteObject(addressFont_);
  font_=CreateFontW(-px(13),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
  addressFont_=CreateFontW(-px(16),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
  mono_=CreateFontW(-px(12),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,FIXED_PITCH,L"Consolas");
  for(auto [id,child]:controls_)SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(id==Inspector||id==Logs?mono_:font_),TRUE);
}
void Desktop::createControls() {
  dpi_=GetDpiForWindow(window_);background_=CreateSolidBrush(RGB(255,255,255));paper_=CreateSolidBrush(RGB(248,250,252));photoBrush_=CreateSolidBrush(RGB(14,17,18));createFonts();
  address_=control(L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,Address);
  SendMessageW(address_,EM_SETLIMITTEXT,4096,0);SendMessageW(address_,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,0);
  SetWindowSubclass(address_,editProc,2,reinterpret_cast<DWORD_PTR>(this));
  for(auto [id,title]:std::initializer_list<std::pair<int,const wchar_t*>>{{Open,L"열기"},{EnterLink,L"Enter LINK"},{Reload,L"새로 고침 · F5"},{Home,L"홈"},{Stop,L"실행 중지"},{Cancel,L"로딩 취소 · Esc"},{Gallery,L"흑룡이 전시회"},{RoomA,L"Room A"},{RoomB,L"Room B"},{MotorLab,L"Motor Lab"},{Menu,L"메뉴"},{DeveloperClose,L"개발자 도구 닫기"},{ErrorDetails,L"자세히"},{BookmarkToggle,L"즐겨찾기 등록/해제"},{BookmarkList,L"즐겨찾기"},{BookmarkFirst,L""},{BookmarkSecond,L""}})control(L"BUTTON",title,BS_OWNERDRAW|WS_TABSTOP,id);
  status_=control(L"STATIC",L"",SS_LEFT|SS_ENDELLIPSIS,Status);
  nodes_=control(L"LISTBOX",L"",LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_VSCROLL|WS_TABSTOP,NodeList);
  inspector_=control(L"EDIT",L"공간 또는 목록에서 노드를 선택하세요.",ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL|WS_TABSTOP,Inspector);
  logs_=control(L"EDIT",L"",ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL|WS_TABSTOP,Logs);
  SendMessageW(inspector_,WM_SETFONT,reinterpret_cast<WPARAM>(mono_),TRUE);SendMessageW(logs_,WM_SETFONT,reinterpret_cast<WPARAM>(mono_),TRUE);
  viewport_=CreateWindowExW(0,L"LINK.WorldViewport",L"",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS,0,0,1,1,window_,nullptr,GetModuleHandleW(nullptr),this);
  if(!viewport_)throw std::runtime_error("Could not create native 3D viewport");initGl();
  for(auto [id,title]:std::initializer_list<std::pair<int,const wchar_t*>>{{PreviousPhoto,L"이전 사진"},{NextPhoto,L"다음 사진"},{ClosePhoto,L"닫기 · Esc"}})control(L"BUTTON",title,BS_OWNERDRAW|WS_TABSTOP,id);
  control(L"STATIC",L"",SS_LEFT,PhotoTitle);
  for(auto id:{PreviousPhoto,NextPhoto,ClosePhoto,PhotoTitle})ShowWindow(controls_[id],SW_HIDE);
  for(auto id:{Cancel,Stop,Reload,Home,NodeList,Inspector,Logs,Status,DeveloperClose,ErrorDetails})ShowWindow(controls_[id],SW_HIDE);
  EnableWindow(controls_[Reload],FALSE);EnableWindow(controls_[Stop],FALSE);
  tooltip_=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,window_,nullptr,GetModuleHandleW(nullptr),nullptr);
  for(auto id:{Home,Reload,Menu,Cancel,Open,DeveloperClose}){TOOLINFOW tool{};tool.cbSize=sizeof(tool);tool.uFlags=TTF_IDISHWND|TTF_SUBCLASS;tool.hwnd=window_;tool.uId=reinterpret_cast<UINT_PTR>(controls_[id]);tool.lpszText=const_cast<wchar_t*>(id==Home?L"시작 화면":id==Reload?L"새로 고침 (F5)":id==Menu?L"메뉴":id==Cancel?L"로딩 취소 (Esc)":id==DeveloperClose?L"개발자 도구 닫기 (F12)":L"공간 열기 (Enter)");SendMessageW(tooltip_,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&tool));}
}
void Desktop::initGl(){
  glDc_=GetDC(viewport_);PIXELFORMATDESCRIPTOR pfd{};pfd.nSize=sizeof(pfd);pfd.nVersion=1;pfd.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;pfd.iPixelType=PFD_TYPE_RGBA;pfd.cColorBits=32;pfd.cDepthBits=24;pfd.cStencilBits=8;pfd.iLayerType=PFD_MAIN_PLANE;
  int format=ChoosePixelFormat(glDc_,&pfd);if(!format||!SetPixelFormat(glDc_,format,&pfd))throw std::runtime_error("OpenGL pixel format initialization failed");
  glContext_=wglCreateContext(glDc_);if(!glContext_||!wglMakeCurrent(glDc_,glContext_))throw std::runtime_error("WGL context initialization failed");
  auto text=[](GLenum key){const auto* p=glGetString(key);return p?std::string(reinterpret_cast<const char*>(p)):std::string("unknown");};glDescription_=text(GL_VENDOR)+" / "+text(GL_RENDERER)+" / "+text(GL_VERSION);
  glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glEnable(GL_NORMALIZE);glEnable(GL_LIGHTING);glEnable(GL_LIGHT0);glEnable(GL_LIGHT1);glLightModeli(GL_LIGHT_MODEL_TWO_SIDE,GL_TRUE);glDisable(GL_CULL_FACE);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glClearColor(.066f,.11f,.13f,1);log(false,"WGL ready: "+glDescription_);
}
void Desktop::destroyGl(){stopVr();if(glContext_){wglMakeCurrent(glDc_,glContext_);vrBrowserGraphics_.clear();textures_.clear();models_.clear();wglMakeCurrent(nullptr,nullptr);wglDeleteContext(glContext_);glContext_=nullptr;}if(glDc_&&viewport_){ReleaseDC(viewport_,glDc_);glDc_=nullptr;}}
void Desktop::layout(){
  if(!viewport_)return;
  RECT client{};GetClientRect(window_,&client);width_=client.right;height_=client.bottom;
  const bool active=navigator_.current()!=nullptr||bool(xr_),loading=navigator_.loading()||textures_.loading();
  if(connection_.active()){
    contentWidth_=width_;viewRect_={0,0,width_,std::max(1,height_-px(26))};viewWidth_=width_;viewHeight_=viewRect_.bottom;
    MoveWindow(viewport_,0,0,viewWidth_,viewHeight_,TRUE);ShowWindow(viewport_,SW_SHOW);
    for(const auto& [id,child]:controls_)ShowWindow(child,id==Status?SW_SHOW:SW_HIDE);
    SetWindowLongPtrW(status_,GWL_STYLE,(GetWindowLongPtrW(status_,GWL_STYLE)&~SS_TYPEMASK)|SS_CENTER);
    MoveWindow(status_,px(12),height_-px(22),std::max(1,width_-px(24)),px(20),TRUE);
    InvalidateRect(window_,nullptr,FALSE);return;
  }
  ShowWindow(address_,SW_SHOW);ShowWindow(controls_[Open],SW_SHOW);ShowWindow(controls_[Menu],SW_SHOW);
  ShowWindow(controls_[BookmarkToggle],SW_SHOW);ShowWindow(controls_[BookmarkList],SW_SHOW);
  const int side=toolsOpen_?std::min(px(336),std::max(px(280),width_/3)):0;
  contentWidth_=std::max(1,width_-side);
  viewRect_={0,px(64),contentWidth_,std::max(px(64),height_-px(30))};
  viewWidth_=viewRect_.right-viewRect_.left;viewHeight_=std::max<int>(0,viewRect_.bottom-viewRect_.top);
  MoveWindow(viewport_,viewRect_.left,viewRect_.top,viewWidth_,viewHeight_,TRUE);
  ShowWindow(viewport_,active?SW_SHOW:SW_HIDE);
  for(auto id:{EnterLink,Gallery,RoomA,RoomB,MotorLab})ShowWindow(controls_[id],active?SW_HIDE:SW_SHOW);
  for(auto id:{Home,Reload})ShowWindow(controls_[id],active?SW_SHOW:SW_HIDE);
  ShowWindow(controls_[Stop],SW_HIDE);ShowWindow(controls_[Cancel],loading?SW_SHOW:SW_HIDE);
  EnableWindow(controls_[Reload],!displayAddress_.empty());EnableWindow(controls_[Stop],active);
  if(active){
    MoveWindow(controls_[Home],px(12),px(12),px(40),px(40),TRUE);MoveWindow(controls_[Reload],px(57),px(12),px(40),px(40),TRUE);
    addressPill_={px(110),px(11),contentWidth_-px(66)-(loading?px(43):0),px(53)};
    MoveWindow(address_,addressPill_.left+px(39),px(23),std::max<int>(px(60),addressPill_.right-addressPill_.left-px(121)),px(22),TRUE);
    MoveWindow(controls_[Open],addressPill_.right-px(36),px(16),px(30),px(32),TRUE);
    MoveWindow(controls_[Cancel],contentWidth_-px(104),px(14),px(36),px(36),TRUE);
    SendMessageW(address_,WM_SETFONT,reinterpret_cast<WPARAM>(font_),TRUE);
  }else{
    homeAnchor_=std::clamp(int(height_*.33),px(155),std::max(px(155),height_-px(375)));
    const int fieldWidth=std::max(px(280),std::min(px(620),contentWidth_-px(64)));
    const int x=(contentWidth_-fieldWidth)/2,y=homeAnchor_+px(28);
    addressPill_={x,y,x+fieldWidth,y+px(58)};
    MoveWindow(address_,x+px(54),y+px(18),std::max(px(80),fieldWidth-px(191)-(loading?px(40):0)),px(26),TRUE);
    MoveWindow(controls_[Open],x+fieldWidth-px(83),y+px(8),px(75),px(42),TRUE);
    MoveWindow(controls_[Cancel],x+fieldWidth-px(161),y+px(11),px(36),px(36),TRUE);
    const int gap=std::clamp((contentWidth_-px(400))/8,px(6),px(18));
    const int tileWidth=std::min(px(116),std::max(1,(contentWidth_-px(24)-gap*4)/5)),rowWidth=tileWidth*5+gap*4;int tileX=(contentWidth_-rowWidth)/2;
    for(auto id:{Gallery,RoomA,RoomB,MotorLab,EnterLink}){MoveWindow(controls_[id],tileX,homeAnchor_+px(108),tileWidth,px(109),TRUE);tileX+=tileWidth+gap;}
    SendMessageW(address_,WM_SETFONT,reinterpret_cast<WPARAM>(addressFont_),TRUE);
  }
  MoveWindow(controls_[BookmarkToggle],addressPill_.right-px(active?70:121),addressPill_.top+px(active?5:13),px(30),px(32),TRUE);
  MoveWindow(controls_[BookmarkList],contentWidth_-px(95),px(13),px(38),px(38),TRUE);
  const auto& saved=vrBrowser_.bookmarks();
  for(int index=0;index<2;++index){const auto child=controls_[BookmarkFirst+index];const bool shown=!active&&static_cast<std::size_t>(index)<saved.size();ShowWindow(child,shown?SW_SHOW:SW_HIDE);
    if(shown){SetWindowTextW(child,wide(saved[index]).c_str());const int span=std::max(px(280),std::min(px(620),contentWidth_-px(64))),half=(span-px(12))/2;MoveWindow(child,(contentWidth_-span)/2+index*(half+px(12)),homeAnchor_+px(226),half,px(38),TRUE);}
  }
  MoveWindow(controls_[Menu],contentWidth_-px(51),px(13),px(38),px(38),TRUE);
  const bool hasStatus=active||loading||shellError_;
  ShowWindow(status_,hasStatus?SW_SHOW:SW_HIDE);ShowWindow(controls_[ErrorDetails],shellError_?SW_SHOW:SW_HIDE);
  LONG_PTR statusStyle=GetWindowLongPtrW(status_,GWL_STYLE);statusStyle&=~SS_TYPEMASK;statusStyle|=active?SS_LEFT:SS_CENTER;SetWindowLongPtrW(status_,GWL_STYLE,statusStyle);
  if(active){MoveWindow(status_,px(18),height_-px(24),std::max(px(160),contentWidth_-(shellError_?px(112):xr_?px(36):px(330))),px(20),TRUE);MoveWindow(controls_[ErrorDetails],contentWidth_-px(87),height_-px(28),px(72),px(25),TRUE);}
  else{MoveWindow(status_,px(28),homeAnchor_+px(226+(saved.empty()?0:46)),std::max(px(100),contentWidth_-px(56)),px(22),TRUE);MoveWindow(controls_[ErrorDetails],(contentWidth_-px(76))/2,homeAnchor_+px(252+(saved.empty()?0:46)),px(76),px(27),TRUE);}
  for(auto id:{NodeList,Inspector,Logs,DeveloperClose})ShowWindow(controls_[id],toolsOpen_?SW_SHOW:SW_HIDE);
  if(toolsOpen_){
    const int sx=contentWidth_+px(18),sw=side-px(36);MoveWindow(controls_[DeveloperClose],width_-px(49),px(13),px(34),px(34),TRUE);
    const int listY=px(91),listH=std::max(px(88),std::min(px(195),height_/4));MoveWindow(nodes_,sx,listY,sw,listH,TRUE);
    const int inspectY=listY+listH+px(43),inspectH=std::max(px(112),std::min(px(210),height_/3-px(24)));MoveWindow(inspector_,sx,inspectY,sw,inspectH,TRUE);
    const int logY=inspectY+inspectH+px(43);MoveWindow(logs_,sx,logY,sw,std::max(px(40),height_-logY-px(44)),TRUE);
  }
  const int photoActions=px(350);int photoX=(contentWidth_-photoActions)/2;
  for(auto id:{PreviousPhoto,NextPhoto,ClosePhoto}){MoveWindow(controls_[id],photoX,viewRect_.bottom-px(53),px(110),px(35),TRUE);photoX+=px(120);}
  MoveWindow(controls_[PhotoTitle],px(23),viewRect_.top+px(17),std::max(1,contentWidth_-px(46)),px(42),TRUE);
  setPhotoControls();InvalidateRect(window_,nullptr,TRUE);
}
void Desktop::drawText(HDC dc,const std::wstring& text,RECT rect,COLORREF color,int size,bool bold,UINT format){
  HFONT f=CreateFontW(-px(size),0,0,0,bold?FW_SEMIBOLD:FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");auto old=SelectObject(dc,f);SetTextColor(dc,color);SetBkMode(dc,TRANSPARENT);DrawTextW(dc,text.c_str(),static_cast<int>(text.size()),&rect,format);SelectObject(dc,old);DeleteObject(f);
}
void Desktop::drawIcon(HDC dc,int id,int cx,int cy,int size,COLORREF color){
  int x=cx-size/2,y=cy-size/2;auto v=[&](int n){return MulDiv(n,size,20);};auto point=[&](int a,int b){return POINT{x+v(a),y+v(b)};};
  HPEN pen=CreatePen(PS_SOLID,std::max(1,size/13),color);auto oldPen=SelectObject(dc,pen);auto oldBrush=SelectObject(dc,GetStockObject(NULL_BRUSH));
  auto line=[&](std::initializer_list<POINT> points){std::vector<POINT> p(points);Polyline(dc,p.data(),static_cast<int>(p.size()));};
  if(id==Home){line({point(2,9),point(10,2),point(18,9)});line({point(4,8),point(4,18),point(8,18),point(8,12),point(12,12),point(12,18),point(16,18),point(16,8)});}
  else if(id==Reload){Arc(dc,x+v(3),y+v(3),x+v(17),y+v(17),x+v(17),y+v(7),x+v(17),y+v(13));line({point(17,2),point(17,7),point(12,7)});}
  else if(id==Cancel||id==ClosePhoto||id==DeveloperClose){line({point(5,5),point(15,15)});line({point(5,15),point(15,5)});}
  else if(id==Menu){HBRUSH dot=CreateSolidBrush(color);SelectObject(dc,dot);for(int n:{4,10,16})Ellipse(dc,x+v(n-1),y+v(9),x+v(n+1)+1,y+v(11)+1);SelectObject(dc,GetStockObject(NULL_BRUSH));DeleteObject(dot);}
  else if(id==Gallery){Ellipse(dc,x+v(4),y+v(6),x+v(16),y+v(18));line({point(4,10),point(3,3),point(8,7)});line({point(12,7),point(17,3),point(16,10)});line({point(7,11),point(7,12)});line({point(13,11),point(13,12)});line({point(9,14),point(10,15),point(11,14)});}
  else if(id==RoomA){RoundRect(dc,x+v(5),y+v(2),x+v(16),y+v(18),v(2),v(2));line({point(5,2),point(12,5),point(12,18)});line({point(9,11),point(10,11)});}
  else if(id==MotorLab){line({point(2,14),point(3,8),point(6,7),point(8,3),point(14,3),point(17,8),point(19,9),point(19,14),point(2,14)});Ellipse(dc,x+v(4),y+v(12),x+v(8),y+v(17));Ellipse(dc,x+v(14),y+v(12),x+v(18),y+v(17));}
  else if(id==RoomB){line({point(6,3),point(14,4),point(18,11),point(13,17),point(5,17),point(2,10),point(6,3)});line({point(6,3),point(8,10),point(18,11)});line({point(8,10),point(5,17)});}
  else if(id==EnterLink){Ellipse(dc,x+v(8),y+v(2),x+v(18),y+v(18));line({point(1,10),point(13,10)});line({point(9,6),point(13,10),point(9,14)});}
  else if(id==FocusAddress){RoundRect(dc,x+v(2),y+v(7),x+v(13),y+v(17),v(5),v(5));RoundRect(dc,x+v(8),y+v(2),x+v(19),y+v(12),v(5),v(5));}
  else{const bool previous=id==PreviousPhoto;line({point(previous?16:3,10),point(previous?4:17,10)});line({point(previous?9:12,5),point(previous?4:17,10),point(previous?9:12,15)});}
  SelectObject(dc,oldBrush);SelectObject(dc,oldPen);DeleteObject(pen);
}
void Desktop::drawButton(const DRAWITEMSTRUCT& item){
  const int id=static_cast<int>(item.CtlID),w=item.rcItem.right-item.rcItem.left,h=item.rcItem.bottom-item.rcItem.top;if(w<=0||h<=0)return;
  HDC dc=CreateCompatibleDC(item.hDC);HBITMAP bitmap=CreateCompatibleBitmap(item.hDC,w*2,h*2);auto oldBitmap=SelectObject(dc,bitmap);SetMapMode(dc,MM_ANISOTROPIC);SetWindowExtEx(dc,w,h,nullptr);SetViewportExtEx(dc,w*2,h*2,nullptr);
  const bool disabled=(item.itemState&ODS_DISABLED)!=0,pressed=(item.itemState&ODS_SELECTED)!=0,hover=hovered_==id;
  const bool tile=id==Gallery||id==RoomA||id==RoomB||id==MotorLab||id==EnterLink,photo=id==PreviousPhoto||id==NextPhoto||id==ClosePhoto,active=navigator_.current()!=nullptr||bool(xr_);
  COLORREF canvas=photo?RGB(14,17,18):((active&&id!=ErrorDetails)||id==DeveloperClose)?RGB(248,250,252):RGB(255,255,255);if(id==Open)canvas=RGB(255,255,255);
  HBRUSH base=CreateSolidBrush(canvas);RECT area{0,0,w,h};FillRect(dc,&area,base);DeleteObject(base);
  auto round=[&](RECT r,COLORREF fill,int radius){HBRUSH brush=CreateSolidBrush(fill);auto old=SelectObject(dc,brush);auto p=SelectObject(dc,GetStockObject(NULL_PEN));RoundRect(dc,r.left,r.top,r.right,r.bottom,radius,radius);SelectObject(dc,p);SelectObject(dc,old);DeleteObject(brush);};
  const COLORREF ink=disabled?RGB(190,199,209):RGB(83,99,117),accent=disabled?RGB(176,197,192):RGB(18,137,119);
  if(tile){
    if(hover||pressed)round({1,1,w-1,h-1},pressed?RGB(232,239,242):RGB(245,248,250),px(17));
    RECT circle{(w-px(49))/2,px(11),(w+px(49))/2,px(60)};round(circle,id==Gallery||id==EnterLink?RGB(231,244,240):id==RoomA?RGB(237,242,248):RGB(241,239,247),px(49));
    drawIcon(dc,id,w/2,px(36),px(24),id==Gallery||id==EnterLink?RGB(18,137,119):id==RoomA?RGB(93,119,148):RGB(126,112,149));
    drawText(dc,windowText(item.hwndItem),{px(2),px(76),w-px(2),h-px(7)},RGB(79,95,113),w<px(84)?11:12,false,DT_CENTER|DT_TOP|DT_SINGLELINE|DT_NOPREFIX);
  }else if(id==Open){
    round({1,1,w-1,h-1},active?(hover?RGB(214,238,231):RGB(232,245,240)):(pressed?RGB(14,111,96):hover?RGB(24,153,133):RGB(18,137,119)),px(active?17:26));
    if(active)drawIcon(dc,Open,w/2,h/2,px(18),accent);else drawText(dc,L"열기",{0,0,w,h},RGB(255,255,255),13,true,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
  }else if(id==BookmarkToggle||id==BookmarkList){
    if(hover||pressed)round({1,1,w-1,h-1},RGB(233,245,240),px(30));
    const bool selected=vrBrowser_.isBookmarked(utf8(windowText(address_)));
    drawText(dc,id==BookmarkList?L"★":selected?L"★":L"☆",{0,0,w,h},selected||id==BookmarkList?accent:ink,21,false,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
  }else if(id==BookmarkFirst||id==BookmarkSecond){
    round({1,1,w-1,h-1},hover?RGB(231,245,240):RGB(246,249,250),px(24));
    drawText(dc,L"★  "+windowText(item.hwndItem),{px(12),0,w-px(12),h},accent,12,false,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
  }else if(photo||id==ErrorDetails){
    round({1,1,w-1,h-1},pressed?RGB(220,230,235):hover?RGB(235,243,245):RGB(249,251,252),px(28));
    drawText(dc,windowText(item.hwndItem),{0,0,w,h},id==ErrorDetails?accent:RGB(58,79,96),12,false,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
  }else{
    if(hover||pressed)round({1,1,w-1,h-1},pressed?RGB(226,233,239):RGB(237,242,246),px(36));drawIcon(dc,id,w/2,h/2,px(19),ink);
  }
  if((item.itemState&ODS_FOCUS)&&!(item.itemState&ODS_NOFOCUSRECT)){HPEN pen=CreatePen(PS_DOT,1,RGB(55,151,135));auto oldPen=SelectObject(dc,pen);auto oldBrush=SelectObject(dc,GetStockObject(NULL_BRUSH));RoundRect(dc,px(3),px(3),w-px(3),h-px(3),px(tile?15:22),px(tile?15:22));SelectObject(dc,oldBrush);SelectObject(dc,oldPen);DeleteObject(pen);}
  SetMapMode(dc,MM_TEXT);SetStretchBltMode(item.hDC,HALFTONE);SetBrushOrgEx(item.hDC,0,0,nullptr);StretchBlt(item.hDC,item.rcItem.left,item.rcItem.top,w,h,dc,0,0,w*2,h*2,SRCCOPY);SelectObject(dc,oldBitmap);DeleteObject(bitmap);DeleteDC(dc);
}
LRESULT CALLBACK Desktop::buttonProc(HWND window,UINT message,WPARAM wParam,LPARAM lParam,UINT_PTR,DWORD_PTR data){
  auto* app=reinterpret_cast<Desktop*>(data);int id=GetDlgCtrlID(window);
  if(message==WM_MOUSEMOVE&&app->hovered_!=id){int old=app->hovered_;app->hovered_=id;if(app->controls_.contains(old))InvalidateRect(app->controls_[old],nullptr,FALSE);InvalidateRect(window,nullptr,FALSE);TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,window,0};TrackMouseEvent(&track);}
  if(message==WM_MOUSELEAVE&&app->hovered_==id){app->hovered_=0;InvalidateRect(window,nullptr,FALSE);}
  if(message==WM_SETFOCUS||message==WM_KILLFOCUS)InvalidateRect(window,nullptr,FALSE);
  if(message==WM_SETCURSOR&&IsWindowEnabled(window)){SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;}
  if(message==WM_NCDESTROY)RemoveWindowSubclass(window,buttonProc,1);
  return DefSubclassProc(window,message,wParam,lParam);
}
LRESULT CALLBACK Desktop::editProc(HWND window,UINT message,WPARAM wParam,LPARAM lParam,UINT_PTR,DWORD_PTR data){
  auto* app=reinterpret_cast<Desktop*>(data);
  if(message==WM_IME_STARTCOMPOSITION)app->addressComposing_=true;
  if(message==WM_IME_ENDCOMPOSITION)app->addressComposing_=false;
  if(message==WM_NCDESTROY)RemoveWindowSubclass(window,editProc,2);
  LRESULT result=DefSubclassProc(window,message,wParam,lParam);
  if(message==WM_PAINT&&!app->addressComposing_&&GetWindowTextLengthW(window)==0){HDC dc=GetDC(window);RECT rect{};GetClientRect(window,&rect);auto font=reinterpret_cast<HFONT>(SendMessageW(window,WM_GETFONT,0,0));auto old=SelectObject(dc,font);SetTextColor(dc,RGB(143,156,172));SetBkMode(dc,TRANSPARENT);DrawTextW(dc,L"LINK 주소를 입력하세요",-1,&rect,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);SelectObject(dc,old);ReleaseDC(window,dc);}
  if(message==WM_SETTEXT||message==WM_IME_STARTCOMPOSITION||message==WM_IME_ENDCOMPOSITION)InvalidateRect(window,nullptr,TRUE);
  return result;
}
void Desktop::paint(){
  PAINTSTRUCT ps{};HDC target=BeginPaint(window_,&ps);HDC dc=CreateCompatibleDC(target);HBITMAP bitmap=CreateCompatibleBitmap(target,std::max(1,width_),std::max(1,height_));auto oldBitmap=SelectObject(dc,bitmap);
  RECT all{0,0,width_,height_};FillRect(dc,&all,background_);const bool active=navigator_.current()!=nullptr||bool(xr_);
  if(connection_.active()){
    BitBlt(target,0,0,width_,height_,dc,0,0,SRCCOPY);SelectObject(dc,oldBitmap);DeleteObject(bitmap);DeleteDC(dc);EndPaint(window_,&ps);return;
  }
  auto rounded=[&](RECT r,COLORREF fill,COLORREF stroke,int radius){HBRUSH brush=CreateSolidBrush(fill);HPEN pen=CreatePen(PS_SOLID,1,stroke);auto oldBrush=SelectObject(dc,brush);auto oldPen=SelectObject(dc,pen);RoundRect(dc,r.left,r.top,r.right,r.bottom,radius,radius);SelectObject(dc,oldPen);SelectObject(dc,oldBrush);DeleteObject(pen);DeleteObject(brush);};
  if(active){
    RECT bar{0,0,contentWidth_,px(64)};FillRect(dc,&bar,paper_);
    HPEN line=CreatePen(PS_SOLID,1,RGB(229,234,239));auto old=SelectObject(dc,line);MoveToEx(dc,0,px(63),nullptr);LineTo(dc,contentWidth_,px(63));SelectObject(dc,old);DeleteObject(line);
    if(!xr_&&!shellError_&&contentWidth_>px(540))drawText(dc,photoOpen_?L"← → 사진 이동   ·   Esc 닫기":vehicleDriving_?L"WASD 주행  ·  Space 제동  ·  C 시점":walking()?(mouseLookLocked_?L"마우스 둘러보기  ·  Esc 커서 해제":L"화면 클릭: 둘러보기  ·  WASD 이동"):L"드래그 회전  ·  우클릭 이동  ·  휠 확대",{contentWidth_-px(308),height_-px(23),contentWidth_-px(17),height_-px(3)},RGB(102,116,134),11,false,DT_RIGHT|DT_TOP|DT_SINGLELINE);
  }else{
    drawText(dc,L"LINK Browser",{px(26),px(24),px(210),px(45)},RGB(107,119,134),12);
    drawText(dc,L"LINK",{0,homeAnchor_-px(121),contentWidth_,homeAnchor_-px(20)},RGB(30,41,55),83,true,DT_CENTER|DT_TOP|DT_SINGLELINE);
    drawText(dc,L"Every World. One Link.",{0,homeAnchor_-px(14),contentWidth_,homeAnchor_+px(14)},RGB(119,132,149),15,false,DT_CENTER|DT_TOP|DT_SINGLELINE);
    drawText(dc,L"Linked Interactive Network",{px(26),height_-px(34),contentWidth_-px(26),height_-px(11)},RGB(115,129,147),10);
    drawText(dc,L"v0.1.0-alpha",{px(26),height_-px(34),contentWidth_-px(26),height_-px(11)},RGB(115,129,147),10,false,DT_RIGHT|DT_TOP|DT_SINGLELINE);
  }
  const bool addressFocus=GetFocus()==address_;
  if(!active){RECT shadow=addressPill_;OffsetRect(&shadow,0,px(3));rounded(shadow,RGB(245,247,249),RGB(245,247,249),px(60));}
  rounded(addressPill_,RGB(255,255,255),addressFocus?RGB(100,177,164):RGB(218,225,232),px(active?23:58));
  drawIcon(dc,FocusAddress,addressPill_.left+px(active?20:28),(addressPill_.top+addressPill_.bottom)/2,px(active?16:19),addressFocus?RGB(25,139,123):RGB(139,153,168));
  if(toolsOpen_){
    RECT side{contentWidth_,0,width_,height_};FillRect(dc,&side,paper_);HPEN line=CreatePen(PS_SOLID,1,RGB(224,231,238));auto old=SelectObject(dc,line);MoveToEx(dc,contentWidth_,0,nullptr);LineTo(dc,contentWidth_,height_);SelectObject(dc,old);DeleteObject(line);
    drawText(dc,L"개발자 도구",{contentWidth_+px(19),px(21),width_-px(55),px(44)},RGB(44,61,78),14,true);
    for(auto [child,title]:std::initializer_list<std::pair<HWND,const wchar_t*>>{{nodes_,L"공간 구조"},{inspector_,L"노드 검사기"},{logs_,L"실행 로그"}}){RECT r{};GetWindowRect(child,&r);MapWindowPoints(nullptr,window_,reinterpret_cast<POINT*>(&r),2);drawText(dc,title,{r.left,r.top-px(25),r.right,r.top-px(3)},RGB(104,119,138),11,true);RECT border=r;InflateRect(&border,1,1);FrameRect(dc,&border,static_cast<HBRUSH>(GetStockObject(LTGRAY_BRUSH)));}
    auto c=counters();std::wostringstream info;info<<L"worlds "<<c.activeWorlds<<L"  bindings "<<c.activeBindings<<L"  textures "<<textures_.count()<<L" / "<<textures_.bytes()/1024/1024<<L" MiB";drawText(dc,info.str(),{contentWidth_+px(18),height_-px(27),width_-px(14),height_-px(7)},RGB(136,150,166),9);
  }
  BitBlt(target,0,0,width_,height_,dc,0,0,SRCCOPY);SelectObject(dc,oldBitmap);DeleteObject(bitmap);DeleteDC(dc);EndPaint(window_,&ps);
}
void Desktop::render(bool present){
  auto* runtime=navigator_.current();if((!runtime&&!connection_.active()&&!vrBrowserVisible())||!glContext_||viewWidth_<=0||viewHeight_<=0||minimized_||!renderError_.empty())return;
  wglMakeCurrent(glDc_,glContext_);
  if(photoOpen_){renderPhoto();if(present)SwapBuffers(glDc_);++frames_;return;}
  const double nearZ=.05,top=nearZ*std::tan(45*pi/360),aspect=double(viewWidth_)/viewHeight_;
  VrFov fov;fov.angleLeft=std::atan(-top*aspect/nearZ);fov.angleRight=-fov.angleLeft;fov.angleDown=-45*pi/360;fov.angleUp=-fov.angleDown;
  try{drawPresentedScene(camera_,vrProjectionMatrix(fov,nearZ,500),viewWidth_,viewHeight_);}
  catch(const std::exception& error){renderError_=error.what();connection_.cancel();log(true,"Rendering stopped: "+renderError_);refreshShell();return;}
  if(present)SwapBuffers(glDc_);++frames_;
}
void Desktop::advanceConnection(double seconds,bool focused){
  if(!connection_.active())return;
  if(!navigator_.error().empty()||!renderError_.empty()){connection_.cancel();connectionTarget_.clear();refreshShell();return;}
  const auto* runtime=navigator_.current();
  const bool ready=runtime&&runtime->world().address==connectionTarget_&&!navigator_.loading()&&!textures_.loading()&&renderError_.empty();
  connection_.advance(seconds,ready,focused);++connectionFrames_;
  if(!connection_.active()){
    connectionFinished_=true;walkKeys_.fill(false);vrLastHead_.reset();
    log(false,"LINK connection completed");refreshShell();if(runtime)SetFocus(viewport_);
  }
}
void Desktop::drawPresentedScene(const Camera& camera,const VrMatrix& projection,int width,int height){
  if(!connection_.active()){if(vrBrowserVisible()){drawVrBrowser(camera,projection,width,height);return;}drawScene(camera,projection,width,height);if(!vrRendering_)drawVehicleHud(width,height);return;}
  auto visual=connection_.frame();
  if(visual.destinationVisible())drawScene(camera,projection,width,height);
  else{glViewport(0,0,width,height);glDepthMask(GL_TRUE);glClearColor(1,1,1,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);}
  Matrix view;
  if(vrRendering_){view=product(camera.view(),connectionAnchor_);visual.comfort=true;if(!connectionAnchorReady_){visual.phase=ConnectionPhase::Hold;visual.lightAlpha=1;visual.coverAlpha=1;}}
  drawConnectionFlow(visual,view.m,projection.m);
}
void Desktop::drawScene(const Camera& camera,const VrMatrix& projection,int width,int height){
  auto* runtime=navigator_.current();if(!runtime)return;
  models_.prepareScene(*runtime);
  const auto background=static_cast<unsigned>(std::stoul(runtime->world().background.substr(1),nullptr,16));
  glClearColor(float((background>>16)&255)/255,float((background>>8)&255)/255,float(background&255)/255,1);
  glViewport(0,0,width,height);glEnable(GL_DEPTH_TEST);glEnable(GL_LIGHTING);glDisable(GL_TEXTURE_2D);
  glDepthMask(GL_TRUE);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
  glMatrixMode(GL_PROJECTION);glLoadMatrixd(projection.m.data());glMatrixMode(GL_MODELVIEW);const auto view=camera.view();glLoadMatrixd(view.m.data());
  models_.drawSky(runtime->world(),view.m,projection.m);
  if(runtime->world().fog){const auto& fog=*runtime->world().fog;const auto color=static_cast<unsigned>(std::stoul(fog.color.substr(1),nullptr,16));GLfloat rgba[]={float((color>>16)&255)/255,float((color>>8)&255)/255,float(color&255)/255,1};glEnable(GL_FOG);glFogi(GL_FOG_MODE,GL_LINEAR);glFogfv(GL_FOG_COLOR,rgba);glFogf(GL_FOG_START,float(fog.start));glFogf(GL_FOG_END,float(fog.end));}else glDisable(GL_FOG);
  GLfloat ambient[]={.26f,.28f,.30f,1},key[]={.74f,.72f,.66f,1},fill[]={.22f,.28f,.33f,1},keyPos[]={-.6f,1,.8f,0},fillPos[]={.7f,.4f,-.8f,0};glLightModelfv(GL_LIGHT_MODEL_AMBIENT,ambient);glLightfv(GL_LIGHT0,GL_DIFFUSE,key);glLightfv(GL_LIGHT0,GL_SPECULAR,key);glLightfv(GL_LIGHT0,GL_POSITION,keyPos);glLightfv(GL_LIGHT1,GL_DIFFUSE,fill);glLightfv(GL_LIGHT1,GL_POSITION,fillPos);
  if(runtime->world().grid){glDisable(GL_LIGHTING);glColor3f(.17f,.25f,.25f);glBegin(GL_LINES);for(int i=-12;i<=12;++i){glVertex3d(i,-.025,-12);glVertex3d(i,-.025,12);glVertex3d(-12,-.025,i);glVertex3d(12,-.025,i);}glEnd();glEnable(GL_LIGHTING);}
  auto matrices=sceneMatrices(*runtime);std::vector<std::size_t> opaque,transparent;
  for(std::size_t i=0;i<runtime->nodes().size();++i)if(runtime->nodes()[i].definition.kind==Kind::Element&&matrices.visible[i]){auto material=runtime->material(i);if(material.opacity<=0)continue;const auto* text=runtime->nodes()[i].definition.text.empty()?nullptr:textures_.text(runtime->nodes()[i].definition.id);const bool alphaText=text&&!text->textBackground;(material.opacity<1||alphaText?transparent:opaque).push_back(i);}
  std::sort(transparent.begin(),transparent.end(),[&](auto a,auto b){return dot(sub(matrices.world[a].point({0,0,0}),camera.eye()),camera.forward())>dot(sub(matrices.world[b].point({0,0,0}),camera.eye()),camera.forward());});
  auto draw=[&](std::size_t i){glPushMatrix();struct MatrixPop{~MatrixPop(){glPopMatrix();}} pop;glMultMatrixd(matrices.world[i].m.data());const auto& node=runtime->nodes()[i].definition;auto material=runtime->material(i);const Texture* texture=node.image.empty()?textures_.text(node.id):textures_.image(node.image);if(node.geometry.type==Geometry::Type::Particles){if(const auto* engine=runtime->particleEngine())particleCloud(*engine,i,matrices.world[i],camera,material);}else if(node.geometry.type==Geometry::Type::Model)models_.draw(runtime->nodes()[i],runtime->world(),material,matrices.world[i].m,view.m);else if(texture)texturedQuad(*texture,node.geometry.size[0],node.geometry.size[1],material.opacity);else{applyMaterial(material);geometry(node.geometry);}};
  glDisable(GL_BLEND);glDepthMask(GL_TRUE);for(auto i:opaque)draw(i);glEnable(GL_BLEND);glDepthMask(GL_FALSE);for(auto i:transparent)draw(i);glDepthMask(GL_TRUE);glDisable(GL_BLEND);glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
  // Small additive shells soften authored light sources while keeping their real geometry.
  glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_CURRENT_BIT|GL_POLYGON_BIT);glDisable(GL_LIGHTING);glDisable(GL_TEXTURE_2D);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE);glDepthMask(GL_FALSE);
  for(std::size_t i=0;i<runtime->nodes().size();++i){const auto& node=runtime->nodes()[i].definition;if(node.kind!=Kind::Element||node.geometry.type==Geometry::Type::Particles||!matrices.visible[i]||!node.image.empty()||!node.text.empty())continue;const auto material=runtime->material(i);if(material.emission<=0||material.opacity<=0)continue;const auto rgb=static_cast<unsigned>(std::stoul(material.color.substr(1),nullptr,16));
    for(auto [scale,alpha]:{std::pair{1.10,.018},std::pair{1.045,.045}}){glColor4d(double((rgb>>16)&255)/255,double((rgb>>8)&255)/255,double(rgb&255)/255,alpha*std::min(material.emission,2.)*material.opacity);glPushMatrix();glMultMatrixd(matrices.world[i].m.data());glScaled(scale,scale,scale);geometry(node.geometry);glPopMatrix();}
  }glPopAttrib();
  if(toolsOpen_&&!selected_.empty()){glDisable(GL_LIGHTING);glColor3f(.68f,.87f,.66f);glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);glLineWidth(1.5f);glEnable(GL_POLYGON_OFFSET_LINE);glPolygonOffset(-1,-1);
    for(std::size_t i=0;i<runtime->nodes().size();++i){if(runtime->nodes()[i].definition.kind!=Kind::Element||!matrices.visible[i])continue;auto p=i;bool selected=false;while(p!=noParent){if(runtime->nodes()[p].definition.id==selected_){selected=true;break;}p=runtime->nodes()[p].definition.parent;}if(selected){glPushMatrix();glMultMatrixd(matrices.world[i].m.data());geometry(runtime->nodes()[i].definition.geometry);glPopMatrix();}}
    glDisable(GL_POLYGON_OFFSET_LINE);glLineWidth(1);glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);glEnable(GL_LIGHTING);
  }
  drawSpellAim(camera);
}
void Desktop::renderPhoto(){
  glDisable(GL_FOG);glViewport(0,0,viewWidth_,viewHeight_);glClearColor(.055f,.065f,.07f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,viewWidth_,0,viewHeight_,-1,1);glMatrixMode(GL_MODELVIEW);glLoadIdentity();glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);
  if(photoIndex_<photoNodes_.size()){auto* runtime=navigator_.current();if(runtime){const auto& image=runtime->nodes()[photoNodes_[photoIndex_]].definition.image;const Texture* texture=textures_.image(image); // Fallback while a larger viewer image is unavailable.
      auto found=runtime->world().images.find(image);(void)found;
      const auto* large=viewerTexture_;if(large)texture=large;
      if(texture){double availableW=std::max(1,viewWidth_-px(54)),availableH=std::max(1,viewHeight_-px(143));double w=availableW,h=w/texture->aspect;if(h>availableH){h=availableH;w=h*texture->aspect;}glPushMatrix();glTranslated(viewWidth_/2.,(viewHeight_+px(3))/2.,0);texturedQuad(*texture,w,h);glPopMatrix();}
  }}glEnable(GL_DEPTH_TEST);
}

std::filesystem::path Desktop::sessionFile() const {
  if(!profileDirectory.empty())return profileDirectory/(profile+".sessions");
  std::vector<wchar_t> path(32768);const auto size=GetEnvironmentVariableW(L"LOCALAPPDATA",path.data(),static_cast<DWORD>(path.size()));
  const auto base=size&&size<path.size()?std::filesystem::path(path.data()):std::filesystem::temp_directory_path();
  return base/L"LINK"/L"profiles"/(profile+".sessions");
}
std::string Desktop::readSessionToken(const std::string& key) const {
  try{
    std::ifstream input(sessionFile(),std::ios::binary);if(!input)return {};
    std::string body((std::istreambuf_iterator<char>(input)),{});if(body.size()>65536)return {};
    Cursor cursor(lex(body,"LINK profile"));const auto value=cursor.value();if(!cursor.done())return {};
    const auto found=value.map().find(key);if(found==value.map().end())return {};
    const auto token=found->second.string();return token.size()<=256?token:std::string{};
  }catch(...){return {};}
}
void Desktop::saveSessionToken(const std::string& key,const std::string& token){
  if(token.empty()||token.size()>256)return;
  Value::Map tokens;
  try{
    std::ifstream input(sessionFile(),std::ios::binary);
    if(input){std::string body((std::istreambuf_iterator<char>(input)),{});if(body.size()<=65536){Cursor cursor(lex(body,"LINK profile"));auto value=cursor.value();if(cursor.done())tokens=value.map();}}
  }catch(...){tokens.clear();}
  if(tokens.size()>=128&&!tokens.contains(key))tokens.erase(tokens.begin());tokens.insert_or_assign(key,token);
  const auto file=sessionFile();std::filesystem::create_directories(file.parent_path());auto temporary=file;temporary+=L".tmp";
  {std::ofstream output(temporary,std::ios::binary|std::ios::trunc);output<<Value(tokens).display();if(!output)throw std::runtime_error("Cannot save LINK profile");}
  if(!MoveFileExW(temporary.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Cannot replace LINK profile");
}
void Desktop::startShared(Runtime& runtime){
  stopShared();
  const auto& extensions=runtime.world().extensions;
  sharedObserver_=std::find(extensions.begin(),extensions.end(),"npc-travel-v1")!=extensions.end();
  if(!sharedObserver_&&std::find(extensions.begin(),extensions.end(),"shared-state-v1")==extensions.end())return;
  try{
    const auto remote=parseRemoteLink(runtime.world().address);
    if(sharedObserver_){
      shared_=std::make_unique<SharedSession>(runtime.world().address,"","Explorer",SharedProfile::NpcTravel);
      sharedStatus_="NPC 세계 연결 중";
    }else{
      sharedKey_=remote.authority()+"/"+remote.world;
      sharedSavedToken_=readSessionToken(sharedKey_);shared_=std::make_unique<SharedSession>(runtime.world().address,sharedSavedToken_,playerName);
      sharedStatus_="멀티플레이어 서버 연결 중";
      const auto generation=sharedGeneration_;
      runtime.setActionSink([this,generation](const std::string& kind,Value::Map payload){return generation==sharedGeneration_&&shared_&&shared_->sendAction(kind,std::move(payload));});
    }
    sharedError_.clear();sharedFirst_=true;sharedRespawn_.reset();sharedTeleport_.reset();
    log(false,"Shared world connecting: "+runtime.world().address);
  }catch(const std::exception&){sharedError_="공유 세계는 원격 LINK 서버 주소로 접속해주세요.";log(true,"Shared world requires a remote LINK server.");}
}
void Desktop::stopShared(){
  spellAim_={};
  voice_.setActive(false);voice_.leave();vrBrowser_.setVoiceState(false,false,true);
  ++sharedGeneration_;
  if(shared_){shared_->stop();shared_.reset();}
  sharedStatus_.clear();sharedError_.clear();sharedKey_.clear();sharedSavedToken_.clear();sharedTeleport_.reset();sharedRespawn_.reset();sharedFirst_=true;sharedObserver_=false;npcLatest_.reset();
}
void Desktop::pollShared(){
  if(!shared_)return;auto* runtime=navigator_.current();if(!runtime)return;
  try{
    if(auto snapshot=shared_->poll()){
      const auto viewerBefore=camera_.eye();
      if(sharedObserver_){
        sharedStatus_="NPC 연결됨 · "+std::to_string(snapshot->at("npcs").array().size())+"명 · 서버 간 자율 이동";
      }else{
        const auto& self=snapshot->at("self").map();
        const auto position=valueVec3(self.at("position"));const double respawn=self.at("respawn").number();
        if(sharedFirst_||!sharedRespawn_||respawn!=*sharedRespawn_){
          camera_.jump(position,add(position,camera_.forward()));sharedTeleport_=position;vrLastHead_.reset();
          sharedFirst_=false;sharedRespawn_=respawn;
        }
        sharedStatus_="멀티플레이어 연결됨 · "+self.at("name").string();
      }
      if(sharedObserver_&&!npcSmokePath.empty())npcLatest_=*snapshot;
      runtime->setSharedState(std::move(*snapshot));
      if(sharedObserver_&&!npcSmokePath.empty()){
        ++npcObservations_;const auto difference=sub(camera_.eye(),viewerBefore);
        npcCameraStable_=npcCameraStable_&&dot(difference,difference)<1e-18;
      }
    }
    const auto error=shared_->error();if(!error.empty()&&error!=sharedError_){
      sharedError_=error;log(true,"Shared session: "+error);
      if(sharedObserver_)runtime->setSharedState({{"tick",0},{"time",0},{"world",parseRemoteLink(runtime->world().address).world},{"npcs",Value::Array{}}});
    }
    const auto token=shared_->token();
    if(!token.empty()&&token!=sharedSavedToken_){saveSessionToken(sharedKey_,token);sharedSavedToken_=token;log(false,"Shared player profile saved.");}
  }catch(const std::exception&){log(true,"Invalid shared-world state or profile storage failure.");stopShared();sharedError_="공유 세계 상태를 처리하지 못했습니다. 다시 접속해주세요.";}
}
void Desktop::updateViewer(Runtime& runtime,const Camera& camera,const std::optional<VrPose>& weapon){
  const auto rotation=[](Vec3 right,Vec3 up,Vec3 backward){
    const double y=std::asin(std::clamp(backward[0],-1.,1.));double x=0,z=0;
    if(std::abs(std::cos(y))>1e-6){x=std::atan2(-backward[1],backward[2]);z=std::atan2(-up[0],right[0]);}
    else x=std::atan2(right[1],up[1]);
    return Vec3{x*180/pi,y*180/pi,z*180/pi};
  };
  const auto forward=camera.forward(),right=camera.right(),up=camera.up();const auto angles=rotation(right,up,mul(forward,-1));
  Vec3 weaponPosition=add(camera.eye(),add(mul(forward,.55),add(mul(right,.28),mul(up,-.27))));
  Vec3 weaponAngles={angles[0]+30,angles[1],angles[2]-20};
  if(weapon){weaponPosition=weapon->position;weaponAngles=rotation(vrRotate(weapon->orientation,{1,0,0}),vrRotate(weapon->orientation,{0,1,0}),vrRotate(weapon->orientation,{0,0,1}));}
  const Vec3 rawDirection=weapon?vrRotate(weapon->orientation,{0,0,-1}):forward;
  const Vec3 pointer=weapon?vrTransformPoint(*weapon,{0,.04,.12}):camera.eye();
  const bool aimReady=!photoOpen_&&!navigator_.loading()&&!textures_.loading()&&!connection_.active()&&
    (xr_?vrInputFocused_&&vrHeadTracked_&&weapon.has_value()&&!vrBrowserVisible():!minimized_);
  double pointerDistance=12;const auto pointerHit=xr_?raycastRay(runtime,pointer,rawDirection,&pointerDistance):noParent;
  const bool pointingUi=pointerHit!=noParent&&pointerDistance<=12&&isUiInteraction(runtime,runtime.nodes()[pointerHit].definition.id);
  spellAim_=spellAim(runtime,VrRay{pointer,rawDirection},aimReady&&!pointingUi);
  if(spellAim_.valid&&!xr_)spellAim_.pointerOrigin=weaponPosition;
  const auto direction=spellAim_.valid?spellAim_.direction:rawDirection;
  runtime.setViewerState(Value::Map{{"position",vecValue(camera.eye())},{"rotation",vecValue(angles)},{"forward",vecValue(forward)},
    {"weaponForward",vecValue(direction)},{"weaponPosition",vecValue(weaponPosition)},{"weaponRotation",vecValue(weaponAngles)}});
  if(shared_&&!sharedObserver_&&!sharedFirst_)shared_->updatePose(camera.eye(),std::atan2(-forward[0],-forward[2])*180/pi);
}
void Desktop::syncDynamicText(Runtime& runtime){
  for(const auto& [id,text]:runtime.takeTextChanges())textures_.queueText(id,text);
  textures_.stepText(1);
}

void Desktop::startVr(){
  endMouseLook();
  if(xr_)return;
  try{
    closePhoto();wglMakeCurrent(glDc_,glContext_);
    auto session=std::make_unique<OpenXrSession>();session->initialize(glDc_,glContext_);
    if(shared_&&!sharedFirst_)sharedTeleport_=camera_.eye();
    connection_.setComfort(true);connectionAnchorReady_=false;
    vrRuntime_=session->runtimeName();xr_=std::move(session);vrRigReset_=true;vrRecenter_=false;vrLastHead_.reset();vrRays_={};
    vrFrames_=vrHeadSamples_=vrLeftSamples_=vrRightSamples_=vrClicks_=vrMenuInteractions_=0;vrError_.clear();
    vehiclePedalsArmed_=false;vehicleDrivingFrames_=vehiclePedalSuppressedFrames_=vehiclePedalArms_=0;vehicleMaxSpeedKph_=vehicleSeatError_=0;
    vrFocusedFrames_=vrMovementFrames_=vrTurnFrames_=0;vrMovedDistance_=vrTurnRadians_=0;
    vrLeftProfile_.clear();vrRightProfile_.clear();vrBindingStatus_=xr_->bindingStatus();vrLoggedInputState_.clear();vrNextInputLog_={};
    vrInputFocused_=vrHeadTracked_=vrLeftStickActive_=vrRightStickActive_=false;
    vrInputState_.clear();vrSessionState_.clear();setVrInputStatus("waiting-session",L"VR 연결 대기 · 헤드셋에서 LINK 앱을 열어주세요");
    using GetInterval=int(WINAPI*)();using SetInterval=BOOL(WINAPI*)(int);
    const auto get=reinterpret_cast<GetInterval>(wglGetProcAddress("wglGetSwapIntervalEXT"));
    const auto set=reinterpret_cast<SetInterval>(wglGetProcAddress("wglSwapIntervalEXT"));
    if(get&&set){vrOldSwapInterval_=get();vrSwapChanged_=set(0)!=FALSE;}
    vrBrowserPanelReady_=false;vrBrowserOpen_=!navigator_.current();vrBrowserNavigationPending_=navigator_.loading();
    browserHomeFrames_=browserPanelFrames_=browserUiClicks_=browserVirtualKeyPresses_=browserMenuOpens_=0;
    browserRoomAVisited_=browserRoomBVisited_=browserReturnedHome_=false;browserStartedHome_=!navigator_.current();
    if(vrBrowserOpen_){vrBrowser_.showHome(navigator_.error());camera_.jump({0,1.65,0},{0,1.65,-2.1});}
    layout();SetFocus(viewport_);
    SetWindowTextW(window_,L"LINK Browser — VR / OpenXR");log(false,"OpenXR ready: "+vrRuntime_);
  }catch(const std::exception& error){vrWanted_=false;vrError_=error.what();log(true,vrError_);}
}
void Desktop::stopVr(){
  if(camera_.tracked){const auto pose=vrLastHead_.value_or(*camera_.tracked);camera_.jump(pose.position,add(pose.position,mul(vrRotate(pose.orientation,{0,0,-1}),3)));}
  connection_.setComfort(false);connectionAnchorReady_=false;
  if(xr_){if(glContext_)wglMakeCurrent(glDc_,glContext_);xr_->abortFrame();xr_->shutdown();xr_.reset();}
  if(vrSwapChanged_&&glContext_){using SetInterval=BOOL(WINAPI*)(int);const auto set=reinterpret_cast<SetInterval>(wglGetProcAddress("wglSwapIntervalEXT"));if(set)set(vrOldSwapInterval_);}
  vrSwapChanged_=false;vrRendering_=false;vrLastHead_.reset();vrRays_={};vrRigReset_=true;walkKeys_.fill(false);vrReferenceChangePending_=false;
  if(glContext_){wglMakeCurrent(glDc_,glContext_);vrBrowserGraphics_.clear();}
  vrBrowserOpen_=vrBrowserPanelReady_=vrBrowserNavigationPending_=false;vrBrowserHighSurrogate_=0;
  vrInputText_.clear();if(window_&&IsWindow(window_)&&viewport_)layout();
  if(window_&&IsWindow(window_))SetWindowTextW(window_,L"LINK Browser — Linked Interactive Network");
}
void Desktop::setVrInputStatus(const std::string& state,const std::wstring& text){
  vrInputText_=text;
  if(state!=vrInputState_){
    vrInputState_=state;log(false,"OpenXR input: "+state+" (session="+(xr_?xr_->sessionStateName():"NONE")+")");
  }
}
void Desktop::recordVrInput(const OpenXrSession::Frame& frame){
  if(xr_){const auto& profiles=xr_->interactionProfiles();vrLeftProfile_=profiles[0];vrRightProfile_=profiles[1];vrBindingStatus_=xr_->bindingStatus();}
  const auto now=Clock::now();if(now<vrNextInputLog_&&vrInputState_==vrLoggedInputState_)return;vrNextInputLog_=now+std::chrono::seconds(1);vrLoggedInputState_=vrInputState_;
  auto path=vrInputLogPath;
  if(path.empty()&&!vrSmokePath.empty()){path=vrSmokePath;path.replace_extension(L".input.log");}
  if(path.empty()&&!profileDirectory.empty())path=profileDirectory/L"vr-input.log";
  if(path.empty()){
    std::vector<wchar_t> folder(32768);const auto length=GetEnvironmentVariableW(L"LOCALAPPDATA",folder.data(),static_cast<DWORD>(folder.size()));
    if(length&&length<folder.size())path=std::filesystem::path(folder.data())/L"LINK"/L"diagnostics"/L"vr-input.log";
  }
  if(path.empty())return;
  try{
    if(!path.parent_path().empty())std::filesystem::create_directories(path.parent_path());
    std::error_code error;const bool truncate=std::filesystem::exists(path,error)&&std::filesystem::file_size(path,error)>1024*1024;
    std::ofstream output(path,std::ios::binary|(truncate?std::ios::trunc:std::ios::app));
    const auto pose=[](const OpenXrSession::Pose& value){return Value::Map{{"positionValid",value.positionValid},{"orientationValid",value.orientationValid},{"positionTracked",value.positionTracked},{"orientationTracked",value.orientationTracked}};};
    Value::Map diagnostic{{"process",static_cast<double>(GetCurrentProcessId())},{"session",vrSessionState_},{"state",vrInputState_},{"focused",frame.inputFocused},{"shouldRender",frame.shouldRender},
      {"head",pose(frame.head)},{"leftAim",pose(frame.hands[0].aim)},{"rightAim",pose(frame.hands[1].aim)},
      {"leftAimActive",frame.hands[0].active},{"rightAimActive",frame.hands[1].active},{"leftStickActive",frame.hands[0].stickActive},{"rightStickActive",frame.hands[1].stickActive},
      {"leftInteractionProfile",vrLeftProfile_},{"rightInteractionProfile",vrRightProfile_},{"bindingStatus",vrBindingStatus_},
      {"loadingWorld",navigator_.loading()},{"loadingTextures",textures_.loading()},
      {"rigMovementFrames",static_cast<double>(vrMovementFrames_)},{"rigTurnFrames",static_cast<double>(vrTurnFrames_)}};
    output<<Value(diagnostic).display()<<'\n';
  }catch(...){/* Optional local diagnostics must never interrupt rendering. */}
}
void Desktop::reportVr(const std::filesystem::path& path,bool okay,const std::string& error,bool check){
  if(!path.parent_path().empty())std::filesystem::create_directories(path.parent_path());
  const bool synthetic=vrRuntime_.find("LINK Synthetic Test Runtime")!=std::string::npos;
  Value report=Value::Map{{"syntheticRuntime",synthetic},{"desktopWorldLoaded",navigator_.current()!=nullptr},{"passed",okay},{"kind",check?"openxr-capability-check":"openxr-frame-smoke"},{"runtime",vrRuntime_},{"failure",error},
    {"submittedFrames",static_cast<double>(vrFrames_)},{"trackedHeadSamples",static_cast<double>(vrHeadSamples_)},
    {"focusedInputFrames",static_cast<double>(vrFocusedFrames_)},{"sessionState",vrSessionState_},{"inputState",vrInputState_},
    {"inputFocused",vrInputFocused_},{"headTracked",vrHeadTracked_},{"leftStickActive",vrLeftStickActive_},{"rightStickActive",vrRightStickActive_},
    {"locomotionAvailable",navigator_.current()&&navigator_.current()->world().walk.has_value()},
    {"leftControllerSamples",static_cast<double>(vrLeftSamples_)},{"rightControllerSamples",static_cast<double>(vrRightSamples_)},
    {"menuInteractions",static_cast<double>(vrMenuInteractions_)},{"rigMovementFrames",static_cast<double>(vrMovementFrames_)},{"rigTurnFrames",static_cast<double>(vrTurnFrames_)},{"rigMovedDistance",vrMovedDistance_},{"rigTurnRadians",vrTurnRadians_},
    {"leftInteractionProfile",vrLeftProfile_},{"rightInteractionProfile",vrRightProfile_},{"bindingStatus",vrBindingStatus_},{"triggerInteractions",static_cast<double>(vrClicks_)},{"headsetFramesVerified",!check&&okay&&!synthetic},
    {"connectionStarted",connectionStarted_},{"connectionCompleted",connectionFinished_},{"connectionFrames",static_cast<double>(connectionFrames_)},
    {"connectionTrackedFrames",static_cast<double>(connectionHeadFrames_)},{"connectionCoveredMovementFrames",static_cast<double>(connectionCoveredMovement_)},
    {"vehicleDrivingFrames",static_cast<double>(vehicleDrivingFrames_)},{"vehicleMaxSpeedKph",vehicleMaxSpeedKph_},
    {"vehiclePedalSuppressedFrames",static_cast<double>(vehiclePedalSuppressedFrames_)},{"vehiclePedalArms",static_cast<double>(vehiclePedalArms_)},
    {"vehicleSeatError",vehicleSeatError_},{"vehicleDistance",navigator_.current()&&navigator_.current()->vehicle()?navigator_.current()->vehicle()->telemetry().distance:0.},
    {"humanComfortVerified",false},{"graphics",glDescription_}};
  std::ofstream output(path,std::ios::binary);output<<report.display()<<'\n';if(!output)throw std::runtime_error("Cannot write VR report");
}
void Desktop::drawVrRays(){
  glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_LINE_BIT|GL_POINT_BIT|GL_DEPTH_BUFFER_BIT);
  glDisable(GL_LIGHTING);glDisable(GL_TEXTURE_2D);glDisable(GL_FOG);glDepthMask(GL_FALSE);glLineWidth(2);
  for(std::size_t hand=0;hand<2;++hand)if(vrRays_[hand]&&!(hand==1&&spellAim_.valid&&!vrBrowserVisible())){
    const auto& ray=*vrRays_[hand];const auto point=add(ray.origin,mul(ray.direction,std::min(vrDistances_[hand],12.)));
    glColor3f(hand?.25f:.40f,hand?.85f:.65f,hand?.75f:1.f);glBegin(GL_LINES);glVertex3dv(ray.origin.data());glVertex3dv(point.data());glEnd();
    if(vrDistances_[hand]<12){glPointSize(7);glBegin(GL_POINTS);glVertex3dv(point.data());glEnd();}
  }
  glPopAttrib();
}
void Desktop::frameVr(double desktopDelta){
  if(!xr_)return;
  try{
    wglMakeCurrent(glDc_,glContext_);xr_->pollEvents();
    const std::string sessionState=xr_->sessionStateName();
    if(sessionState!=vrSessionState_){vrSessionState_=sessionState;log(false,"OpenXR session: "+sessionState);}
    if(xr_->exitRequested()){vrWanted_=false;stopVr();return;}
    if(!xr_->focused())voice_.setActive(false);
    if(!xr_->running()){
      vehicleNeutral();walkKeys_.fill(false);vrInputFocused_=vrHeadTracked_=vrLeftStickActive_=vrRightStickActive_=false;
      setVrInputStatus("waiting-session",L"VR 연결 대기 · 헤드셋에서 LINK 앱을 열어주세요");
      // STOPPING may leave a valid idle session that later becomes READY again.
      // Keep the ordinary desktop world live while waiting for that transition.
      if(auto* runtime=navigator_.current();runtime&&!minimized_&&viewWidth_>0&&viewHeight_>0){
        vehicleControls(desktopDelta,GetFocus()==viewport_&&!modalLoops_);updateWalk(desktopDelta);updateViewer(*runtime,camera_);runtime->update(std::clamp(desktopDelta,0.,.1));vehicleCamera();syncDynamicText(*runtime);
      }
      render();return;
    }
    const auto frame=xr_->beginFrame();if(!frame.begun)return;
    if(frame.exitPressed){xr_->endFrame(false);vrWanted_=false;stopVr();return;}
    auto* runtime=navigator_.current();
    vrReferenceChangePending_=vrReferenceChangePending_||frame.referenceSpaceChanged;
    const bool tracked=frame.head.valid()&&frame.head.positionTracked&&frame.head.orientationTracked;
    const bool visible=frame.shouldRender&&frame.head.valid()&&frame.eyes[0].pose.valid()&&frame.eyes[1].pose.valid();
    const auto handTracked=[&](std::size_t index){const auto& hand=frame.hands[index];return hand.active&&hand.aim.valid()&&hand.aim.positionTracked&&hand.aim.orientationTracked;};
    vrInputFocused_=xr_->focused()&&frame.inputFocused;vrHeadTracked_=tracked;
    if(!vrInputFocused_)voice_.setActive(false);
    vrLeftStickActive_=frame.hands[0].stickActive;
    vrRightStickActive_=frame.hands[1].stickActive;
    if(vrInputFocused_)++vrFocusedFrames_;
    if(!vrInputFocused_)setVrInputStatus("waiting-focus",L"VR 입력 포커스 대기 · 헤드셋의 안내를 확인하고 Meta 메뉴를 닫아주세요");
    else if(!tracked)setVrInputStatus("waiting-head-tracking",L"VR 머리 추적 대기 · 헤드셋의 추적 상태를 확인해주세요");
    else if(!visible)setVrInputStatus("waiting-frame",L"VR 화면 준비 중 · 헤드셋 연결 상태를 확인해주세요");
    else if(!vrLeftStickActive_&&!vrRightStickActive_)setVrInputStatus("waiting-controllers",L"VR 컨트롤러 입력 연결 대기 · 컨트롤러 전원과 입력 프로필을 확인해주세요");
    else {
      std::wstring text=std::wstring(L"VR · 왼쪽 스틱 ")+(vrLeftStickActive_?L"준비":L"대기")+L" · 오른쪽 스틱 "+(vrRightStickActive_?L"준비":L"대기");
      if(runtime&&!runtime->world().walk)text+=L" · 관찰 모드(걷기 설정 없음)";
      if(!handTracked(0)||!handTracked(1))text+=L" · 광선 추적 대기(스틱·버튼 사용 가능)";
      text+=L" · 오른쪽 스틱 누르기: 브라우저 · F8 종료 · F9 시점 맞추기";
      if(runtime&&runtime->vehicle())text+=vehicleDriving_?L" · 오른쪽 트리거 가속 · 왼쪽 트리거 제동 · 왼쪽 스틱 조향 · Y 하차":L" · 자동차 근처에서 Y 탑승";
      setVrInputStatus(vrLeftStickActive_&&vrRightStickActive_?"ready":"partial-controllers",text);
    }
    recordVrInput(frame);refreshShell();
    const double localHeight=frame.floorLevel?0.:(runtime&&runtime->world().walk?runtime->world().walk->eyeHeight:1.65);
    const auto normalize=[&](const VrPose& pose){auto result=pose;result.position[1]+=localHeight;return result;};
    if(frame.browserMenuPressed&&vrInputFocused_&&tracked&&visible&&!connection_.active()&&!modalLoops_){
      ++browserMenuOpens_;if(vrBrowserVisible()&&runtime&&!vrBrowserNavigationPending_){vrBrowserOpen_=false;vrBrowserPanelReady_=false;vrLastHead_.reset();}else showVrBrowser();
    }
    if(vrBrowserVisible()||!runtime){frameVrBrowser(frame,localHeight,tracked,visible);return;}
    if(visible){
      const auto head=normalize(frame.head);
      const bool vehicleRecenter=vrRigReset_||vrRecenter_||frame.recenterPressed||frame.referenceSpaceChanged||vrReferenceChangePending_;
      if(vrRigReset_||vrRecenter_||frame.recenterPressed){connectionAnchorReady_=false;vrRig_=vrResetRig(runtime->world(),head);vrRigReset_=vrRecenter_=vrReferenceChangePending_=false;vrLastHead_.reset();}
      else if(vrReferenceChangePending_&&vrLastHead_){
        const auto oldForward=vrRotate(vrLastHead_->orientation,{0,0,-1}),newForward=vrRotate(head.orientation,{0,0,-1});
        vrRig_.yaw=std::atan2(-oldForward[0],-oldForward[2])-std::atan2(-newForward[0],-newForward[2]);
        vrRig_.position=sub(vrLastHead_->position,vrRotate(vrQuaternionFromYaw(vrRig_.yaw),head.position));vrRig_.turnArmed=false;vrReferenceChangePending_=false;
      }
      if(sharedTeleport_){
        const auto current=vrStageToWorld(vrRig_,head).position;
        vrRig_.position[0]+=(*sharedTeleport_)[0]-current[0];vrRig_.position[2]+=(*sharedTeleport_)[2]-current[2];
        sharedTeleport_.reset();vrLastHead_.reset();
      }
      const bool worldPreparedInput=vrInputFocused_&&tracked&&!navigator_.loading()&&!textures_.loading();
      bool inputReady=worldPreparedInput&&!connection_.active()&&!modalLoops_;
      if(!vrWorldControlsArmed_){
        bool neutral=true;for(const auto& source:frame.hands){
          if(source.stickActive&&(std::abs(source.thumbstick[0])>.18f||std::abs(source.thumbstick[1])>.18f))neutral=false;
          if(source.selectValue>.1f)neutral=false;
        }
        if(inputReady&&neutral)vrWorldControlsArmed_=true;else inputReady=false;
      }
      vehicleStageHead_=head;
      if(inputReady&&runtime->vehicle()&&frame.menuPressed)vehicleCommand('E');
      VrInput input;input.focused=inputReady;input.headTracked=tracked;
      input.moveActive=frame.hands[0].stickActive;input.turnActive=frame.hands[1].stickActive;
      input.move={frame.hands[0].thumbstick[0],frame.hands[0].thumbstick[1]};input.turn=frame.hands[1].thumbstick[0];
      const auto headBeforeMove=vrStageToWorld(vrRig_,head).position;const auto yawBeforeMove=vrRig_.yaw;
      if(!vehicleDriving_)vrAdvanceRig(vrRig_,runtime->world(),head,input,frame.dt,vrOptions);
      const auto headAfterMove=vrStageToWorld(vrRig_,head).position;
      const double distanceMoved=std::hypot(headAfterMove[0]-headBeforeMove[0],headAfterMove[2]-headBeforeMove[2]);
      const double angleTurned=std::abs(std::remainder(vrRig_.yaw-yawBeforeMove,2*pi));
      if(distanceMoved>1e-9){++vrMovementFrames_;vrMovedDistance_+=distanceMoved;}
      if(angleTurned>1e-9){++vrTurnFrames_;vrTurnRadians_+=angleTurned;}
      if(connection_.active()&&(distanceMoved>1e-9||angleTurned>1e-9))++connectionCoveredMovement_;
      const auto worldHead=vrStageToWorld(vrRig_,head);
      if(inputReady&&vrLastHead_)if(const auto* portal=enteredPortal(runtime->world(),vrLastHead_->position,worldHead.position)){log(false,"VR portal "+portal->id+" -> "+portal->address);request(portal->address);}
      vrLastHead_=worldHead;
      Camera viewer;viewer.tracked=worldHead;std::optional<VrPose> weapon;
      if(handTracked(1)){
        const auto aim=vrStageToWorld(vrRig_,normalize(frame.hands[1].aim));
        weapon=vrCompose(aim,{{0,-.04,-.12},{0,0,0,1}}); // Authored weapons point along local -Z.
      }
      updateViewer(*runtime,viewer,weapon);
      if(inputReady&&frame.spellNextPressed)runtime->input("spell_next","controller");
      if(inputReady&&!runtime->vehicle()&&!connection_.active()&&frame.menuPressed&&runtime->input("menu","controller"))++vrMenuInteractions_;
      vehicleControls(frame.dt,inputReady,&frame);
      if(worldPreparedInput)runtime->update(frame.dt);
      updateViewer(*runtime,viewer,weapon);
      if(vehicleDriving_)vehicleVrCamera(head,vehicleRecenter);
      syncDynamicText(*runtime);
      if(tracked)++vrHeadSamples_;
      for(std::size_t hand=0;hand<2;++hand){
        const bool usable=inputReady&&!vehicleDriving_&&!connection_.active()&&handTracked(hand);vrRays_[hand]=vrControllerRay(vrRig_,normalize(frame.hands[hand].aim),usable);vrDistances_[hand]=12;
        if(usable){if(hand==0)++vrLeftSamples_;else ++vrRightSamples_;}
        if(vrRays_[hand]){
          double distance=12;const auto hit=raycastRay(*runtime,vrRays_[hand]->origin,vrRays_[hand]->direction,&distance);
          if(hit!=noParent&&distance<=12)vrDistances_[hand]=distance;
          if(frame.hands[hand].selectPressed){
            updateViewer(*runtime,viewer,weapon);
            const auto id=hit!=noParent&&distance<=12?runtime->nodes()[hit].definition.id:std::string{};
            if(!id.empty()&&(runtime->vehicle()||runtime->hasInteraction(id))){selected_=vehicleInteract(id)?id:runtime->interact(id);++vrClicks_;xr_->haptic(hand);refreshInspector();}
            else if(hand==1&&runtime->input("primary","controller")){xr_->haptic(hand);}
            else if(!id.empty()){selected_=runtime->interact(id);++vrClicks_;refreshInspector();}
          }
        }
      }
      if(connection_.active()&&tracked&&(!connectionAnchorReady_||frame.recenterPressed||frame.referenceSpaceChanged)){
        const auto forward=vrRotate(worldHead.orientation,{0,0,-1});Transform anchor;
        anchor.position=worldHead.position;anchor.rotation={0,std::atan2(-forward[0],-forward[2])*180/pi,0};
        connectionAnchor_=localMatrix(anchor);connectionAnchorReady_=true;
      }
      if(connection_.active()&&tracked)++connectionHeadFrames_;
      advanceConnection(frame.dt,vrInputFocused_&&tracked&&visible);
      vrRendering_=true;
      for(std::size_t eye=0;eye<2;++eye){
        xr_->bindEye(eye);Camera camera;camera.tracked=vrStageToWorld(vrRig_,normalize(frame.eyes[eye].pose));
        drawPresentedScene(camera,vrProjectionMatrix(frame.eyes[eye].fov),frame.eyes[eye].width,frame.eyes[eye].height);if(!connection_.active())drawVrRays();
      }
      if(!minimized_)xr_->mirror(viewWidth_,viewHeight_);xr_->endFrame();vrRendering_=false;
      if(!minimized_)SwapBuffers(glDc_);++vrFrames_;++frames_;
    }else{
      vehicleNeutral();walkKeys_.fill(false);vrRig_.turnArmed=false;vrRays_={};xr_->endFrame(false);
    }
  }catch(const std::exception& error){
    if(xr_)xr_->abortFrame();vrError_=error.what();vrWanted_=false;log(true,vrError_);stopVr();refreshShell();render();
  }
}

void Desktop::request(const std::string& input){
  endMouseLook();
  auto address=input;
  if(address.find("://")==std::string::npos){
    VrBrowser entry;entry.setAddress(address);
    if(const auto command=entry.submit())address=command->address;
  }
  const bool entrance=address=="link://local/nexus"&&(!navigator_.current()||navigator_.current()->world().address!=address);
  connection_.cancel();connectionTarget_.clear();connectionAnchorReady_=false;
  if(xr_&&vrBrowserVisible()){vrBrowserNavigationPending_=true;vrBrowserOpen_=true;vrBrowser_.setStatus("Connecting to "+address,true);}
  vehicleNeutral();walkKeys_.fill(false);navigator_.request(address);SetWindowTextW(address_,wide(address).c_str());lastError_.clear();renderError_.clear();
  if(entrance){
    connection_.start(bool(xr_)||vrWanted_||initialVr);connectionTarget_=address;connectionStarted_=true;connectionFinished_=false;
    connectionFrames_=connectionHeadFrames_=connectionCoveredMovement_=0;vrLastHead_.reset();dragButton_=0;ReleaseCapture();
    log(false,"LINK connection started");
  }
  refreshShell();if(connection_.active()){SetFocus(viewport_);if(!xr_)render();}
}
bool Desktop::walking()const{if(vrBrowserVisible())return false;auto* runtime=navigator_.current();return runtime&&runtime->world().walk.has_value();}
bool Desktop::movementKey(WPARAM key)const{return (key==VK_SPACE&&vehicleDriving_)||key=='W'||key=='A'||key=='S'||key=='D'||key==VK_UP||key==VK_LEFT||key==VK_DOWN||key==VK_RIGHT;}
void Desktop::lookWalk(int dx,int dy){
  if(connection_.active()||vehicleDriving_)return;
  const auto eye=camera_.eye();camera_.yaw-=dx*.004;camera_.pitch=std::clamp(camera_.pitch+dy*.004,-1.2,1.2);camera_.target=add(eye,mul(camera_.forward(),camera_.distance));
}
void Desktop::updateWalk(double seconds){
  if(vehicleDriving_||connection_.active()||!walking()||photoOpen_||navigator_.loading()||textures_.loading()||GetFocus()!=viewport_)return;
  const double forward=double(walkKeys_['W']||walkKeys_[VK_UP])-double(walkKeys_['S']||walkKeys_[VK_DOWN]);
  const double right=double(walkKeys_['D']||walkKeys_[VK_RIGHT])-double(walkKeys_['A']||walkKeys_[VK_LEFT]);
  if(forward==0&&right==0)return;
  auto& world=navigator_.current()->world();const auto from=camera_.eye(),to=advanceWalk(*world.walk,from,camera_.forward(),forward,right,seconds);
  camera_.target=add(camera_.target,sub(to,from));
  if(!gallerySmokePath.empty()&&galleryStage_==2&&dot(sub(to,from),sub(to,from))>1e-12){++galleryWalkSteps_;galleryWalkDistance_+=std::sqrt(dot(sub(to,from),sub(to,from)));}
  if(const auto* portal=enteredPortal(world,from,to)){const auto address=portal->address;log(false,"Portal "+portal->id+" -> "+address);request(address);}
}
void Desktop::command(int id){
  endMouseLook();
  if(id==BookmarkToggle){const auto target=utf8(windowText(address_));if(!vrBrowser_.toggleBookmark(target))MessageBoxW(window_,wide(vrBrowser_.error()).c_str(),L"LINK 즐겨찾기",MB_OK|MB_ICONINFORMATION);layout();return;}
  if(id==BookmarkList){showBookmarks();return;}
  if(id>=BookmarkFirst&&id<BookmarkFirst+static_cast<int>(BookmarkStore::maximum)){const auto index=static_cast<std::size_t>(id-BookmarkFirst);if(index<vrBrowser_.bookmarks().size())request(vrBrowser_.bookmarks()[index]);return;}
  if(id>=BookmarkRemoveFirst&&id<BookmarkRemoveFirst+static_cast<int>(BookmarkStore::maximum)){const auto index=static_cast<std::size_t>(id-BookmarkRemoveFirst);if(index<vrBrowser_.bookmarks().size()){const auto address=vrBrowser_.bookmarks()[index];vrBrowser_.toggleBookmark(address);layout();}return;}
  if(id==VoiceToggle){toggleVoice();return;}if(id==VoiceMute){toggleVoiceMute();return;}

  if(id==Cancel&&connection_.active()){command(Home);return;}
  if(id==Home||id==Stop){connection_.cancel();connectionTarget_.clear();connectionAnchorReady_=false;}
  if(id==BrowserPanel){if(xr_)showVrBrowser();return;}
  if(id==VrToggle){if(xr_){vrWanted_=false;stopVr();vrError_.clear();}else{vrWanted_=true;startVr();}refreshShell();return;}
  if(id==VrRecenter){vrRecenter_=true;return;}
  if(id==VrSnap||id==VrSmooth){vrOptions.turnMode=id==VrSnap?VrTurnMode::Snap:VrTurnMode::Smooth;vrRig_.turnArmed=false;return;}
  if(id==Menu){showMenu();return;}
  if(id==DeveloperTools||id==DeveloperClose){toggleTools();return;}
  if(id==ErrorDetails){if(!toolsOpen_)toggleTools();SetFocus(logs_);return;}
  if(id==FocusAddress&&xr_){showVrBrowser();vrBrowser_.setEditing(true);SetFocus(viewport_);return;}
  if(id==FocusAddress){SetFocus(address_);SendMessageW(address_,EM_SETSEL,0,-1);return;}
  if(id==Open){auto value=utf8(windowText(address_));if(!value.empty())request(value);}
  if(id==EnterLink)request("link://local/nexus");
  if(id==Gallery)request("link://local/heukryong");
  if(id==MotorLab)request("link://local/motor-lab");
  if(id==RoomA)request("link://local/room-a");if(id==RoomB)request("link://local/room-b");
  if(id==Reload){auto address=displayAddress_;if(!address.empty())request(address);}
  if(id==Home||id==Stop){
    const bool keepVr=bool(xr_),hadWorld=navigator_.current()!=nullptr;
    if(!keepVr){vrWanted_=false;stopVr();}vrError_.clear();clearWorldGraphics();navigator_.stop();selected_.clear();displayAddress_.clear();
    mode_=id==Home?L"시작 화면":L"실행 중지됨";lastError_.clear();renderError_.clear();SetWindowTextW(address_,L"");
    if(keepVr){vrBrowserOpen_=true;vrBrowserNavigationPending_=false;vrBrowserPanelReady_=false;vrRigReset_=true;vrLastHead_.reset();vrBrowser_.showHome();if(hadWorld)browserReturnedHome_=true;}
    refreshInspector();refreshShell();layout();SetFocus(keepVr?viewport_:address_);InvalidateRect(window_,nullptr,FALSE);
  }
  if(id==Cancel){vrBrowserNavigationPending_=false;vrBrowser_.setStatus("Connection cancelled");navigator_.cancel();if(textures_.loading()){clearWorldGraphics();navigator_.stop();mode_=L"사진 준비 취소";}lastError_.clear();log(false,"Loading cancelled.");}
  if(id==PreviousPhoto)movePhoto(-1);
  if(id==NextPhoto)movePhoto(1);
  if(id==ClosePhoto)closePhoto();
  if(id==NodeList){int row=static_cast<int>(SendMessageW(nodes_,LB_GETCURSEL,0,0));if(row>=0&&static_cast<std::size_t>(row)<nodeIds_.size()){selected_=nodeIds_[row];refreshInspector();}}
  refreshShell();
}
void Desktop::toggleTools(){
  endMouseLook();
  toolsOpen_=!toolsOpen_;if(!toolsOpen_&&(GetFocus()==nodes_||GetFocus()==inspector_||GetFocus()==logs_||GetFocus()==controls_[DeveloperClose]))SetFocus(navigator_.current()?viewport_:address_);
  layout();render();
}
void Desktop::showBookmarks(){
  endMouseLook();
  vehicleNeutral();walkKeys_.fill(false);HMENU menu=CreatePopupMenu(),remove=CreatePopupMenu();
  AppendMenuW(menu,MF_STRING,BookmarkToggle,vrBrowser_.isBookmarked(utf8(windowText(address_)))?L"현재 주소 즐겨찾기 해제\tCtrl+D":L"현재 주소 즐겨찾기 등록\tCtrl+D");
  if(vrBrowser_.bookmarks().empty())AppendMenuW(menu,MF_STRING|MF_GRAYED,0,L"저장한 세계가 없습니다");
  else {AppendMenuW(menu,MF_SEPARATOR,0,nullptr);for(std::size_t i=0;i<vrBrowser_.bookmarks().size();++i){const auto label=wide(vrBrowser_.bookmarks()[i]);AppendMenuW(menu,MF_STRING,BookmarkFirst+i,label.c_str());AppendMenuW(remove,MF_STRING,BookmarkRemoveFirst+i,label.c_str());}AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(remove),L"즐겨찾기 삭제");}
  RECT anchor{};GetWindowRect(controls_[BookmarkList],&anchor);const auto selected=TrackPopupMenuEx(menu,TPM_RETURNCMD|TPM_RIGHTALIGN|TPM_TOPALIGN,anchor.right,anchor.bottom+px(5),window_,nullptr);
  if(vrBrowser_.bookmarks().empty())DestroyMenu(remove);DestroyMenu(menu);if(selected)command(selected);
}
void Desktop::showMenu(){
  endMouseLook();
  vehicleNeutral();walkKeys_.fill(false);HMENU menu=CreatePopupMenu();const bool active=navigator_.current()!=nullptr,loading=navigator_.loading()||textures_.loading();
  AppendMenuW(menu,MF_STRING,BookmarkList,L"즐겨찾기");
  AppendMenuW(menu,MF_STRING,FocusAddress,L"주소로 이동\tCtrl+L");AppendMenuW(menu,MF_STRING|(!displayAddress_.empty()?0:MF_GRAYED),Reload,L"새로 고침\tF5");
  AppendMenuW(menu,MF_STRING,Home,L"홈");AppendMenuW(menu,MF_STRING|(active?0:MF_GRAYED),Stop,L"실행 중지");if(loading)AppendMenuW(menu,MF_STRING,Cancel,L"로딩 취소\tEsc");
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  AppendMenuW(menu,MF_STRING,VrToggle,xr_?L"VR 모드 종료\tF8":L"VR 모드 시작\tF8");
  if(xr_)AppendMenuW(menu,MF_STRING,BrowserPanel,L"VR 브라우저 패널\tF6");
  if(xr_)AppendMenuW(menu,MF_STRING,VrRecenter,L"VR 시점 다시 맞추기\tF9");
  AppendMenuW(menu,MF_STRING|(vrOptions.turnMode==VrTurnMode::Snap?MF_CHECKED:0),VrSnap,L"VR 스냅 회전");
  AppendMenuW(menu,MF_STRING|(vrOptions.turnMode==VrTurnMode::Smooth?MF_CHECKED:0),VrSmooth,L"VR 부드러운 회전");
  if(shared_&&!sharedObserver_){const auto voice=voice_.status();AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING|(shared_->connected()?0:MF_GRAYED),VoiceToggle,voice.enabled?L"음성채팅 나가기":L"음성채팅 참여");AppendMenuW(menu,MF_STRING|(voice.enabled?0:MF_GRAYED),VoiceMute,voice.muted?L"마이크 켜기":L"마이크 음소거");}
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING|(toolsOpen_?MF_CHECKED:0),DeveloperTools,L"개발자 도구\tF12");
  RECT anchor{};GetWindowRect(controls_[Menu],&anchor);int selected=TrackPopupMenuEx(menu,TPM_RETURNCMD|TPM_RIGHTALIGN|TPM_TOPALIGN,anchor.right,anchor.bottom+px(5),window_,nullptr);DestroyMenu(menu);if(selected)command(selected);
}
bool Desktop::shortcut(WPARAM key,bool control,bool repeated){
  if(key==VK_ESCAPE&&mouseLookLocked_){endMouseLook();return true;}
  if(connection_.active()){
    if(key==VK_ESCAPE){command(Home);return true;}
    if(control&&(key=='L'||key=='l')){command(Home);command(FocusAddress);return true;}
    if(key==VK_TAB||key==VK_F5||key==VK_F12||key==VK_RETURN)return true;
  }
  if(key==VK_F6&&xr_){showVrBrowser();return true;}
  if(vrBrowserVisible()&&GetFocus()==viewport_&&!control){
    if(key==VK_RETURN){if(!repeated)if(auto next=vrBrowser_.submit())applyVrBrowserCommand(*next);return true;}
    if(key==VK_BACK){if(vrBrowser_.editing())vrBrowser_.backspace();return true;}
    if(key==VK_ESCAPE){if(vrBrowser_.keyboardOpen())vrBrowser_.setEditing(false);else if(navigator_.current())applyVrBrowserCommand({VrBrowserCommand::Kind::Resume,{}});else if(navigator_.loading())command(Cancel);return true;}
    if(key!=VK_F8&&key!=VK_F9&&key!=VK_F12)return false;
  }
  if(!control&&!(GetKeyState(VK_MENU)&0x8000)&&GetFocus()==viewport_&&!photoOpen_&&!navigator_.loading()&&!textures_.loading()&&!connection_.active()&&(!xr_||(vrInputFocused_&&vrHeadTracked_))){
    if(auto* current=navigator_.current();current&&current->vehicle()){
      if(key=='E'||key=='R'||key=='X'||key=='C'||key=='B'||key=='T'||(key==VK_ESCAPE&&vehicleTest_)){
        if(!repeated)vehicleCommand(key);return true;
      }
    }
  }
  if(!control&&!(GetKeyState(VK_MENU)&0x8000)&&GetFocus()==viewport_&&!photoOpen_&&!navigator_.loading()&&!textures_.loading()&&!connection_.active()&&(!xr_||(vrInputFocused_&&vrHeadTracked_))){
    std::string action;if(key=='F')action="primary";if(key=='0')action="spell_melee";if(key>='1'&&key<='4')action="spell_"+std::string(1,static_cast<char>(key));
    if(!action.empty())if(auto* runtime=navigator_.current();runtime&&std::find(runtime->world().extensions.begin(),runtime->world().extensions.end(),"input-v1")!=runtime->world().extensions.end()){
      if(!repeated){if(action=="primary"&&!xr_)updateViewer(*runtime,camera_);runtime->input(action,"keyboard");}return true;
    }
  }
  if(key==VK_TAB&&!control&&!(GetKeyState(VK_SHIFT)&0x8000)&&!(GetKeyState(VK_MENU)&0x8000)&&GetFocus()==viewport_&&!photoOpen_&&!navigator_.loading()&&!textures_.loading()){
    auto* runtime=navigator_.current();
    if(runtime&&std::find(runtime->world().extensions.begin(),runtime->world().extensions.end(),"input-v1")!=runtime->world().extensions.end()&&(!xr_||(xr_->focused()&&vrInputFocused_&&vrHeadTracked_))){
      if(!repeated){runtime->input("menu","keyboard");endMouseLook();}return true;
    }
  }
  if(key==VK_F8){command(VrToggle);return true;}
  if(key==VK_F9){if(xr_)command(VrRecenter);return true;}
  if(control&&(key=='D'||key=='d')){if(!repeated)command(BookmarkToggle);return true;}
  if(control&&(key=='L'||key=='l')){command(FocusAddress);return true;}
  if(key==VK_F12){command(DeveloperTools);return true;}
  if(key==VK_F5){command(Reload);return true;}
  if(key==VK_RETURN&&GetFocus()==address_){command(Open);return true;}
  if(key==VK_ESCAPE){if(photoOpen_){closePhoto();return true;}if(navigator_.loading()||textures_.loading()){command(Cancel);return true;}}
  if(photoOpen_&&(key==VK_LEFT||key==VK_RIGHT)){movePhoto(key==VK_LEFT?-1:1);return true;}
  return false;
}
void Desktop::refreshShell(){
  auto* runtime=navigator_.current();const bool active=runtime!=nullptr,loading=navigator_.loading()||textures_.loading(),error=!navigator_.error().empty()||!renderError_.empty()||!vrError_.empty();
  bool changed=connection_.active()!=shellConnection_||active!=shellActive_||loading!=shellLoading_||error!=shellError_||bool(xr_)!=shellVr_;shellActive_=active;shellLoading_=loading;shellError_=error;shellVr_=bool(xr_);shellConnection_=connection_.active();
  std::wstring text=runtime?wide(runtime->world().name):L"";
  if(navigator_.loading())text=L"공간을 여는 중…";else if(textures_.loading())text=L"사진 준비 중 · "+std::to_wstring(textures_.completed())+L" / "+std::to_wstring(textures_.total());
  else if(!vrError_.empty())text=L"VR: "+wide(vrError_);
  else if(error)text=active?L"공간을 열지 못했습니다 · 현재 공간 유지":L"공간을 열지 못했습니다. 주소를 확인해 주세요.";
  else if(!sharedError_.empty())text=(sharedObserver_?L"NPC: ":L"멀티플레이어: ")+wide(sharedError_);
  else if(xr_)text=vrInputText_.empty()?L"VR 연결 대기":vrInputText_;
  else if(runtime&&runtime->vehicle()){
    const auto& t=runtime->vehicle()->telemetry();std::wostringstream info;info<<L"Motor Lab · "<<int(std::abs(t.speedKph))<<L" km/h · ";if(!vehicleResult_.empty())info<<wide(vehicleResult_)<<L" · ";info<<(vehicleDriving_?L"E 하차 · WASD 주행 · Space 제동 · C 시점":L"E 탑승 · X 부품 보기")<<L" · R 복구 · T 제동시험 · B 충돌시험";text=info.str();
  }
  else if(shared_)text=wide(sharedStatus_)+(sharedObserver_?L" · 포탈로 다음 공간 이동 · F8 VR":L" · 클릭/트리거 공격 · Tab 스테이터스 · F8 VR");
  if(connection_.active())text=L"LINK  ·  Esc로 접속 취소";
  setText(status_,text);if(changed)layout();
}
void Desktop::clearWorldGraphics(){
  endMouseLook();
  stopShared();
  vehicleNeutral();vehicleDriving_=vehicleCockpit_=vehicleVrAnchored_=false;vehicleResult_.clear();
  walkKeys_.fill(false);
  photoOpen_=false;viewerTexture_=nullptr;photoNodes_.clear();
  if(glContext_)wglMakeCurrent(glDc_,glContext_);
  textures_.clear();models_.clear();setPhotoControls();
}
void Desktop::jumpView(int index){
  auto* runtime=navigator_.current();if(!runtime||runtime->world().views.empty())return;
  closePhoto();walkKeys_.fill(false);const auto size=static_cast<int>(runtime->world().views.size());viewIndex_=(index%size+size)%size;
  const auto& view=runtime->world().views[viewIndex_];camera_.jump(view.position,view.target);render();
}
void Desktop::setPhotoControls(){
  for(auto id:{PreviousPhoto,NextPhoto,ClosePhoto,PhotoTitle}){
    auto found=controls_.find(id);if(found==controls_.end())continue;
    ShowWindow(found->second,photoOpen_?SW_SHOW:SW_HIDE);
    if(photoOpen_)SetWindowPos(found->second,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
  }
  InvalidateRect(window_,nullptr,FALSE);
}
void Desktop::openPhoto(std::size_t index){
  endMouseLook();
  auto* runtime=navigator_.current();if(!runtime||photoNodes_.empty())return;
  walkKeys_.fill(false);photoIndex_=index%photoNodes_.size();const auto& node=runtime->nodes()[photoNodes_[photoIndex_]].definition;
  selected_=node.id;wglMakeCurrent(glDc_,glContext_);viewerTexture_=nullptr;
  try{viewerTexture_=&textures_.viewer(runtime->world().images.at(node.image));}
  catch(const std::exception& error){log(true,std::string("Photo viewer: ")+error.what());}
  photoOpen_=true;std::wostringstream title;title<<wide(node.name)<<L"  ·  "<<(photoIndex_+1)<<L" / "<<photoNodes_.size();setText(controls_[PhotoTitle],title.str());setPhotoControls();refreshInspector();render();
}
void Desktop::closePhoto(){photoOpen_=false;viewerTexture_=nullptr;if(glContext_)wglMakeCurrent(glDc_,glContext_);textures_.clearViewer();setPhotoControls();}
void Desktop::movePhoto(int direction){if(photoNodes_.empty())return;auto size=static_cast<int>(photoNodes_.size());auto next=(static_cast<int>(photoIndex_)+direction)%size;openPhoto(static_cast<std::size_t>((next+size)%size));}
void Desktop::log(bool error,const std::string& message){
  std::cout<<(error?"[error] ":"[info] ")<<message<<'\n';SYSTEMTIME time{};GetLocalTime(&time);std::wostringstream line;line<<std::setfill(L'0')<<std::setw(2)<<time.wHour<<L":"<<std::setw(2)<<time.wMinute<<L":"<<std::setw(2)<<time.wSecond<<(error?L"  ! ":L"  · ")<<wide(message);logLines_.push_back(line.str());if(logLines_.size()>40)logLines_.erase(logLines_.begin());
  if(logs_){std::wstring all;for(const auto& l:logLines_)all+=l+L"\r\n";SetWindowTextW(logs_,all.c_str());SendMessageW(logs_,EM_SETSEL,static_cast<WPARAM>(-1),static_cast<LPARAM>(-1));SendMessageW(logs_,EM_SCROLLCARET,0,0);}
}
void Desktop::refreshInspector(){
  auto* runtime=navigator_.current();std::string structure;if(runtime)for(const auto& n:runtime->nodes())structure+=n.definition.id+"\n";
  if(structure!=lastStructure_){lastStructure_=structure;SendMessageW(nodes_,LB_RESETCONTENT,0,0);nodeIds_.clear();if(runtime)for(const auto& n:runtime->nodes()){int depth=0;auto parent=n.definition.parent;while(parent!=noParent){++depth;parent=runtime->nodes()[parent].definition.parent;}auto kind=n.definition.kind==Kind::Object?L"O  ":n.definition.kind==Kind::Component?L"C  ":L"·  ";std::wstring label(depth*2,L' ');label+=kind;label+=wide(n.definition.name.empty()?n.definition.id:n.definition.name);SendMessageW(nodes_,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));nodeIds_.push_back(n.definition.id);}}
  if(!runtime||selected_.empty()){
    if(walking()){
      std::wstring help=L"화면을 클릭한 뒤 이동하세요.\r\n\r\nWASD / 방향키: 걷기\r\n마우스 이동: 둘러보기 · Esc: 커서 해제";
      if(!photoNodes_.empty())help+=L"\r\n사진 더블클릭: 크게 보기";
      if(!runtime->world().portals.empty())help+=L"\r\n\r\n포탈로 걸어 들어가 다음 공간으로 이동하세요.";
      else help+=L"\r\n\r\n걸음을 옮겨 새로운 공간을 탐험하세요.";
      setText(inspector_,help);
    }else setText(inspector_,L"공간 또는 목록에서 노드를 선택하세요.\r\n\r\n마우스 왼쪽: 회전 / 클릭: 상호작용\r\n마우스 오른쪽: 이동\r\n휠: 확대 · 축소");
    return;
  }
  try{const auto& n=runtime->find(selected_);std::wostringstream text;auto kind=n.definition.kind==Kind::Object?L"Object":n.definition.kind==Kind::Component?L"Component":L"Element";text<<wide(n.definition.name)<<L"  ["<<kind<<L"]\r\nID     "<<wide(n.definition.id)<<L"\r\nParent "<<(n.definition.parent==noParent?L"(root)":wide(runtime->nodes()[n.definition.parent].definition.id))<<L"\r\n\r\nLOCAL STATE\r\n";
    for(const auto& [key,value]:n.state)text<<wide(key)<<L" = "<<wide(value.display())<<L"\r\n";if(n.state.empty())text<<L"{}\r\n";
    auto owner=n.definition.config.find("owner");if(owner!=n.definition.config.end()&&std::holds_alternative<std::string>(owner->second.data)){
      try{const auto& ownerNode=runtime->find(owner->second.string());text<<L"\r\nOWNER LOCAL STATE\r\n"<<wide(ownerNode.definition.id)<<L"\r\n";for(const auto& [key,value]:ownerNode.state)text<<wide(key)<<L" = "<<wide(value.display())<<L"\r\n";}catch(const std::exception& e){text<<L"\r\nOwner: "<<wide(e.what());}
    }
    text<<L"\r\nTRANSFORM  (m / degree)\r\n"<<std::fixed<<std::setprecision(2);auto vec=[&](const wchar_t* label,const Vec3& v){text<<label<<v[0]<<L", "<<v[1]<<L", "<<v[2]<<L"\r\n";};vec(L"Pos   ",n.transform.position);vec(L"Rot   ",n.transform.rotation);vec(L"Scale ",n.transform.scale);text<<L"Visible "<<(n.transform.visible?L"true":L"false")<<L"\r\n";
    setText(inspector_,text.str());auto found=std::find(nodeIds_.begin(),nodeIds_.end(),selected_);if(found!=nodeIds_.end())SendMessageW(nodes_,LB_SETCURSEL,found-nodeIds_.begin(),0);
  }catch(const std::exception&){selected_.clear();setText(inspector_,L"선택한 노드가 제거되었습니다.");}
}
void Desktop::click(int x,int y){
  auto* runtime=navigator_.current();if(vrBrowserVisible()||connection_.active()||!runtime||photoOpen_)return;
  if(!xr_)updateViewer(*runtime,camera_);
  const auto hit=raycast(*runtime,camera_,x,y,viewWidth_,viewHeight_);
  if(hit==noParent){runtime->input("primary","keyboard");return;}
  const auto id=runtime->nodes()[hit].definition.id;
  if(!runtime->hasInteraction(id)&&!runtime->vehicle())runtime->input("primary","keyboard");
  selected_=vehicleInteract(id)?id:runtime->interact(id);if(selected_.empty())selected_=id;
  for(std::size_t i=0;i<photoNodes_.size();++i)if(photoNodes_[i]==hit)photoIndex_=i;++clicks_;refreshInspector();
}
bool Desktop::clickBinding(std::size_t binding){
  auto* runtime=navigator_.current();if(!runtime)return false;
  auto nearest=[&](std::size_t node){while(node!=noParent&&runtime->nodes()[node].definition.script.empty())node=runtime->nodes()[node].definition.parent;return node;};
  auto send=[&](int x,int y){
    auto hit=raycast(*runtime,camera_,x,y,viewWidth_,viewHeight_);if(hit==noParent||nearest(hit)!=binding)return false;
    if(walking()&&!xr_){
      // Owned diagnostics follow the same enter / aim / center-click sequence.
      const double tangent=std::tan(45*pi/360),aspect=double(viewWidth_)/viewHeight_;
      const auto direction=unit(add(camera_.forward(),add(mul(camera_.right(),(2.*x/viewWidth_-1)*aspect*tangent),mul(camera_.up(),(1-2.*y/viewHeight_)*tangent))));
      const auto previous=camera_;SetFocus(viewport_);
      if(!mouseLookLocked_){SendMessageW(viewport_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(viewWidth_/2,viewHeight_/2));SendMessageW(viewport_,WM_LBUTTONUP,0,MAKELPARAM(viewWidth_/2,viewHeight_/2));}
      if(!mouseLookLocked_)return false;
      camera_.jump(previous.eye(),add(previous.eye(),mul(direction,previous.distance)));x=viewWidth_/2;y=viewHeight_/2;
      const auto centered=raycast(*runtime,camera_,x,y,viewWidth_,viewHeight_);
      if(centered==noParent||nearest(centered)!=binding){camera_=previous;return false;}
    }
    const auto before=clicks_;SendMessageW(viewport_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));SendMessageW(viewport_,WM_LBUTTONUP,0,MAKELPARAM(x,y));return clicks_>before;
  };
  auto matrices=sceneMatrices(*runtime);double tangent=std::tan(45*pi/360),aspect=double(viewWidth_)/viewHeight_;
  for(std::size_t i=0;i<runtime->nodes().size();++i){if(runtime->nodes()[i].definition.kind!=Kind::Element||nearest(i)!=binding)continue;auto to=sub(matrices.world[i].point({0,0,0}),camera_.eye());double depth=dot(to,camera_.forward());if(depth<=.05)continue;int x=int((dot(to,camera_.right())/(depth*tangent*aspect)+1)*viewWidth_/2),y=int((1-dot(to,camera_.up())/(depth*tangent))*viewHeight_/2);if(x>=0&&x<viewWidth_&&y>=0&&y<viewHeight_&&send(x,y))return true;}
  // Fall back to a bounded screen scan if another piece occludes an element's center.
  for(int y=viewHeight_/8;y<viewHeight_*7/8;y+=11)for(int x=viewWidth_/8;x<viewWidth_*7/8;x+=11)if(send(x,y))return true;
  return false;
}
void Desktop::frame(){
  if(frameInProgress_)return;
  frameInProgress_=true;
  struct FrameGuard{bool& active;~FrameGuard(){active=false;}} frameGuard{frameInProgress_};
  auto now=Clock::now();double delta=std::chrono::duration<double>(now-previous_).count();previous_=now;
  navigator_.poll();auto* runtime=navigator_.current();auto c=counters();
  if(runtime&&createdSeen_!=c.createdWorlds){
    connectionAnchorReady_=false;clearWorldGraphics();createdSeen_=c.createdWorlds;camera_.reset(runtime->world());vrRigReset_=true;vrLastHead_.reset();displayAddress_=runtime->world().address;selected_.clear();mode_=L"실행 중";lastStructure_.clear();renderError_.clear();viewIndex_=0;photoIndex_=0;
    for(std::size_t i=0;i<runtime->nodes().size();++i)if(photoImage(runtime->nodes()[i].definition))photoNodes_.push_back(i);
    texturesStarted_=now;
    try{models_.load(runtime->world());textures_.begin(runtime->world());}catch(const std::exception& error){renderError_=error.what();connection_.cancel();clearWorldGraphics();navigator_.stop();runtime=nullptr;log(true,renderError_);mode_=L"공간 준비 실패";}
    if(runtime)startShared(*runtime);
    layout();if(runtime)SetFocus(viewport_);InvalidateRect(window_,nullptr,FALSE);
  }
  if(runtime&&textures_.loading()&&(!minimized_||xr_)){
    const auto stepStart=Clock::now();
    try{textures_.step();}catch(const std::exception& error){renderError_=error.what();connection_.cancel();clearWorldGraphics();navigator_.stop();runtime=nullptr;log(true,renderError_);mode_=L"공간 준비 실패";}
    maxTextureStepMs_=std::max(maxTextureStepMs_,std::chrono::duration<double,std::milli>(Clock::now()-stepStart).count());
  }
  pollShared();
  refreshShell();
  if(navigator_.error()!=lastError_){lastError_=navigator_.error();InvalidateRect(window_,nullptr,FALSE);}
  if(vrStartupPending_&&!navigator_.loading()&&!textures_.loading())vrStartupPending_=false;
  if(vrWanted_&&!xr_&&!vrStartupPending_)startVr();
  if(!xr_)advanceConnection(delta,!minimized_);
  if(runtime&&!xr_&&!minimized_&&viewWidth_>0&&viewHeight_>0){vehicleControls(delta,GetFocus()==viewport_&&!modalLoops_);updateWalk(delta);updateViewer(*runtime,camera_);runtime->update(std::clamp(delta,0.,.1));updateViewer(*runtime,camera_);vehicleCamera();syncDynamicText(*runtime);}
  if(now-lastInspect_>std::chrono::milliseconds(200)){refreshInspector();lastInspect_=now;if(toolsOpen_){RECT footer{contentWidth_,height_-px(31),width_,height_};InvalidateRect(window_,&footer,FALSE);}}
  if(mouseLookLocked_&&!mouseLookEligible())endMouseLook();
  if(xr_)frameVr(delta);else render();
  pollVoice();
  if(!mouseLookSmokePath.empty())mouseLookSmoke();
  else if(!vrBrowserSmokePath.empty())vrBrowserSmoke();
  if(!vrSmokePath.empty()){
    if(vrFrames_>=120&&!connection_.active()){
      const auto path=vrSmokePath;vrSmokePath.clear();const bool okay=vrHeadSamples_>0&&vrFocusedFrames_>0;
      const std::string failure=!vrHeadSamples_?"No physically tracked head samples":!vrFocusedFrames_?"No focused OpenXR input frames. Enable Unknown Sources in Meta Quest Link Settings > General, reopen LINK in the headset, and close the Meta menu.":"";
      reportVr(path,okay,failure,false);exitCode_=okay?0:2;vrWanted_=false;stopVr();DestroyWindow(window_);return;
    }
    if(Clock::now()-started_>std::chrono::seconds(40)||(!xr_&&!vrWanted_)){const auto path=vrSmokePath;vrSmokePath.clear();reportVr(path,false,vrError_.empty()?"No renderable headset frames. Wear the headset and launch Quest Link, then retry.":vrError_,false);exitCode_=2;stopVr();DestroyWindow(window_);return;}
  }
  if(!magicSmokePath.empty())magicSmoke();else if(!vehicleSmokePath.empty())vehicleSmoke();else if(!nexusSmokePath.empty())nexusSmoke();else if(!npcSmokePath.empty())npcSmoke();else if(!lightingSmokePath.empty())lightingSmoke();else if(!modelSmokePath.empty())modelSmoke();else if(!particleSmokePath.empty())particleSmoke();else if(!shellSmokePath.empty())shellSmoke();else if(!afterlightSmokePath.empty())afterlightSmoke();else if(!gallerySmokePath.empty())gallerySmoke();else if(!smokePath.empty())smoke();
  else if(!capturePath.empty()&&!navigator_.loading()&&!textures_.loading()&&now-started_>std::chrono::seconds(2)){capture(capturePath);capturePath.clear();}
}

void Desktop::lightingSmoke(){
 const auto fail=[&](const std::string& message){lightingFailure_=message;finishLightingSmoke(false);};
 if(Clock::now()-started_>std::chrono::seconds(45)){fail("Lighting world timeout");return;}
 if(!renderError_.empty()||!navigator_.error().empty()){fail(renderError_.empty()?navigator_.error():renderError_);return;}
 if(navigator_.loading()||textures_.loading())return;auto* runtime=navigator_.current();
 const auto take=[&](const std::wstring& suffix){auto path=lightingSmokePath;path.replace_extension(suffix);render();return capture(path);};
 if(lightingStage_==3){if(runtime||models_.count()||models_.stats().bytes||textures_.count()||counters().activeWorlds||counters().activeBindings){fail("Lighting resources remained after Home");return;}if(glGetError()!=GL_NO_ERROR){fail("GL error after lighting cleanup");return;}if(!take(L".home.bmp")){fail("Home capture failed");return;}finishLightingSmoke(true);return;}
 if(!runtime)return;
 if(lightingStage_==0){
  if(!runtime->world().lighting||!models_.count()){fail("Expected a lighting-v1 model world");return;}
  const auto stats=models_.stats();const auto& lighting=*runtime->world().lighting;
  if(!stats.materialMaps||stats.bytes>192ull*1024*1024||stats.hdrEnvironment!=static_cast<bool>(lighting.environment)||(lighting.shadow.enabled&&(!stats.shadowMaps||!stats.shadowPasses))){fail("Lighting GPU setup or budget did not match the world");return;}
  lightingAssets_=models_.count();lightingTriangles_=models_.triangles();lightingStats_=stats;
  if(!take(L".entry.bmp")){fail("Entry frame capture failed");return;}lightingStage_=1;return;
 }
 if(lightingStage_==1){
  if(glGetError()!=GL_NO_ERROR){fail("PBR/shadow rendering produced an OpenGL error");return;}
  if(lightingViews_<runtime->world().views.size()){
   const auto& view=runtime->world().views[lightingViews_];camera_.jump(view.position,view.target);
   if(!take(L".view-"+std::to_wstring(lightingViews_)+L".bmp")){fail("Detail frame capture failed");return;}++lightingViews_;return;
  }
  if(models_.stats().shadowPasses!=lightingStats_.shadowPasses){fail("Moving only the camera must reuse the same world-anchored shadow map");return;}
  request(runtime->world().address);lightingStage_=2;return;
 }
 if(lightingStage_==2){if(models_.count()!=lightingAssets_||models_.triangles()!=lightingTriangles_||models_.stats().bytes!=lightingStats_.bytes){fail("Reload did not restore the lighting allocation");return;}command(Home);lightingStage_=3;}
}
void Desktop::finishLightingSmoke(bool okay){
 if(!lightingSmokePath.parent_path().empty())std::filesystem::create_directories(lightingSmokePath.parent_path());std::ofstream out(lightingSmokePath);
 out<<"{\n  \"passed\": "<<(okay?"true":"false")<<",\n  \"failure\": "<<std::quoted(lightingFailure_)<<",\n  \"models\": "<<lightingAssets_<<",\n  \"triangles\": "<<lightingTriangles_<<",\n  \"materialMapSlots\": "<<lightingStats_.materialMaps<<",\n  \"modelGpuBytes\": "<<lightingStats_.bytes<<",\n  \"hdrEnvironment\": "<<(lightingStats_.hdrEnvironment?"true":"false")<<",\n  \"shadowPasses\": "<<lightingStats_.shadowPasses<<",\n  \"viewsCaptured\": "<<lightingViews_<<",\n  \"reloadAndCleanup\": "<<(okay?"true":"false")<<"\n}\n";out.close();
 std::cout<<(okay?"Lighting world smoke PASS\n":"Lighting world smoke FAIL: "+lightingFailure_+"\n");lightingSmokePath.clear();exitCode_=okay?0:2;DestroyWindow(window_);
}

void Desktop::nexusSmoke(){
  const auto fail=[&](const std::string& why){finishNexusSmoke(false,why);};
  if(Clock::now()-started_>std::chrono::seconds(60)){fail("Nexus entry smoke timed out");return;}
  if(expectConnectionFailure){
    if(navigator_.error().empty()&&renderError_.empty())return;
    const bool restored=connectionStarted_&&!connection_.active()&&!navigator_.loading()&&!navigator_.current()&&IsWindowVisible(address_)&&IsWindowVisible(controls_[EnterLink])&&IsWindowVisible(controls_[ErrorDetails])&&models_.count()==0&&textures_.count()==0;
    auto failureCapture=nexusSmokePath;failureCapture.replace_extension(L".failed.bmp");capture(failureCapture);
    if(!nexusSmokePath.parent_path().empty())std::filesystem::create_directories(nexusSmokePath.parent_path());
    std::ofstream output(nexusSmokePath);output<<Value(Value::Map{{"passed",restored},{"loadFailureVisible",IsWindowVisible(controls_[ErrorDetails])!=FALSE},{"connectionCancelled",!connection_.active()},{"liveModels",static_cast<double>(models_.count())}}).display()<<'\n';output.close();
    nexusSmokePath.clear();exitCode_=restored?0:2;DestroyWindow(window_);return;
  }
  if(!navigator_.error().empty()||!renderError_.empty()){fail("Nexus world or renderer failed");return;}
  const auto take=[&](const wchar_t* suffix){auto path=nexusSmokePath;path.replace_extension(suffix);return capture(path);};
  auto* runtime=navigator_.current();
  if(nexusStage_==0){
    if(Clock::now()-started_<std::chrono::milliseconds(350))return;
    nexusHome_=!runtime&&homeLayoutFits();
    if(!nexusHome_){fail("Enter LINK home layout failed");return;}
    if(!take(L".home.bmp")){fail("Nexus home capture failed");return;}
    SendMessageW(controls_[EnterLink],BM_CLICK,0,0);nexusStage_=-1;return;
  }
  if(nexusStage_==-1){
    if(!connection_.active()){fail("Entry did not begin a browser connection sequence");return;}
    if(connection_.frame().elapsed<.4||!runtime||navigator_.loading()||textures_.loading())return;
    SendMessageW(window_,WM_KEYDOWN,VK_ESCAPE,0);
    nexusCancelled_=!connection_.active()&&!navigator_.loading()&&!navigator_.current()&&homeLayoutFits();
    if(!nexusCancelled_){fail("Escape did not cancel the prepared connection and restore Home");return;}
    if(!take(L".cancelled.bmp")){fail("Cancellation capture failed");return;}
    SendMessageW(controls_[EnterLink],BM_CLICK,0,0);nexusStage_=1;return;
  }
  if(nexusStage_==1&&connection_.active()){
    const auto& visual=connection_.frame();
    if(!nexusTunnel_&&visual.phase==ConnectionPhase::Tunnel&&visual.elapsed>.65){if(!take(L".tunnel.bmp")){fail("Tunnel capture failed");return;}nexusTunnel_=true;}
    if(!nexusStream_&&visual.phase==ConnectionPhase::Tunnel&&visual.elapsed>2.5){if(!take(L".stream.bmp")){fail("Data flow capture failed");return;}nexusStream_=true;}
    if(!nexusLight_&&visual.phase==ConnectionPhase::Light&&visual.lightAlpha>.97){if(!take(L".light.bmp")){fail("Connection light capture failed");return;}nexusLight_=true;}
    if(!nexusReveal_&&visual.phase==ConnectionPhase::Reveal&&visual.coverAlpha<.55){if(!take(L".reveal.bmp")){fail("World reveal capture failed");return;}nexusReveal_=true;}
    if(runtime&&!nexusInputLocked_&&!navigator_.loading()&&!textures_.loading()){
      const auto before=camera_.eye();const auto clicks=clicks_;walkKeys_['W']=true;updateWalk(.1);walkKeys_.fill(false);
      SendMessageW(viewport_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(viewWidth_/2,viewHeight_/2));SendMessageW(viewport_,WM_LBUTTONUP,0,MAKELPARAM(viewWidth_/2,viewHeight_/2));
      const auto moved=sub(before,camera_.eye());nexusInputLocked_=dot(moved,moved)<1e-18&&clicks_==clicks&&runtime->find("nexus_gate").state.at("interactions").number()==0;
      if(!nexusInputLocked_){fail("World input leaked through the connection presentation");return;}
    }
    return;
  }
  if(connection_.active())return;
  if(nexusStage_==6){
    if(runtime||models_.count()||models_.stats().bytes||textures_.count()||counters().activeWorlds||counters().activeBindings||glGetError()!=GL_NO_ERROR){fail("Nexus retained resources or GL errors after Home");return;}
    if(!nexusCancelled_||!nexusTunnel_||!nexusStream_||!nexusLight_||!nexusReveal_||!nexusInputLocked_){fail("Connection journey phases were not verified");return;}
    finishNexusSmoke(true);return;
  }
  if(!runtime||navigator_.loading()||textures_.loading())return;
  if(nexusStage_==4){
    if(runtime->world().id!="hello-world")return;
    walkKeys_.fill(false);nexusPortal_=true;
    if(!take(L".hello-world.bmp")){fail("Portal destination capture failed");return;}
    request("link://local/nexus");nexusStage_=5;return;
  }
  if(runtime->world().id!="nexus"){fail("Enter LINK did not open Nexus");return;}
  if(nexusStage_==1){
    if(models_.count()==0||runtime->activeBindings()==0||runtime->world().portals.size()!=1){fail("Nexus model, Script or portal contract failed");return;}
    nexusModelCount_=models_.count();nexusTriangles_=models_.triangles();
    if(!take(L".arrival.bmp")){fail("Nexus arrival capture failed");return;}
    nexusEntryEye_=camera_.eye();nexusEntryForward_=camera_.forward();
    SetFocus(address_);nexusStage_=2;return;
  }
  if(nexusStage_==2){
    if(!runtime->find("nexus_intro").state.at("ready").boolean())return;
    nexusIntro_=true;
    const auto moved=sub(camera_.eye(),nexusEntryEye_),turned=sub(camera_.forward(),nexusEntryForward_);
    nexusCameraStable_=dot(moved,moved)<1e-16&&dot(turned,turned)<1e-16;
    if(!nexusCameraStable_){fail("Entry animation changed the viewer camera");return;}
    if(!take(L".revealed.bmp")){fail("Nexus revealed frame capture failed");return;}
    const auto& nodes=runtime->nodes();auto gate=std::find_if(nodes.begin(),nodes.end(),[](const auto& node){return node.definition.id=="nexus_gate";});
    if(gate==nodes.end()||!clickBinding(static_cast<std::size_t>(gate-nodes.begin()))){fail("Native mouse ray could not activate the Nexus gate");return;}
    nexusStage_=3;return;
  }
  if(nexusStage_==3){
    const auto& state=runtime->find("nexus_gate").state;
    if(!state.at("charged").boolean()||state.at("interactions").number()<1){fail("Nexus gate Script did not charge");return;}
    nexusInteraction_=true;camera_.jump({0,1.65,-12},{0,2,-18});
    if(!take(L".gate.bmp")){fail("Nexus gate close-up capture failed");return;}
    SetFocus(viewport_);walkKeys_['W']=true;nexusStage_=4;return;
  }
  if(nexusStage_==5){
    nexusReload_=models_.count()==nexusModelCount_&&runtime->find("nexus_gate").state.at("interactions").number()==0;
    if(!nexusReload_){fail("Nexus reload did not reset local state");return;}
    command(Home);nexusStage_=6;
  }
}
void Desktop::finishNexusSmoke(bool okay,const std::string& failure){
  if(!nexusSmokePath.parent_path().empty())std::filesystem::create_directories(nexusSmokePath.parent_path());
  std::ofstream output(nexusSmokePath);output<<Value(Value::Map{{"passed",okay},{"failure",failure},{"homeEntry",nexusHome_},{"cancelled",nexusCancelled_},{"dataTunnel",nexusTunnel_},{"movingStream",nexusStream_},{"connectionLight",nexusLight_},{"worldReveal",nexusReveal_},{"inputLocked",nexusInputLocked_},{"cameraIndependent",nexusCameraStable_},{"intro",nexusIntro_},{"nativeGateRaycast",nexusInteraction_},{"walkPortal",nexusPortal_},{"reload",nexusReload_},{"models",static_cast<double>(nexusModelCount_)},{"triangles",static_cast<double>(nexusTriangles_)},{"liveModelsAfterHome",static_cast<double>(models_.count())},{"renderedFrames",static_cast<double>(frames_)},{"headsetVerified",false}}).display()<<'\n';output.close();
  std::cout<<(okay?"Nexus smoke PASS\n":"Nexus smoke FAIL\n");nexusSmokePath.clear();exitCode_=okay?0:2;DestroyWindow(window_);
}

void Desktop::npcSmoke(){
  const auto fail=[&](const std::string& why){finishNpcSmoke(false,why);};
  if(Clock::now()-started_>std::chrono::seconds(80)){fail("NPC round trip timed out");return;}
  if(!navigator_.error().empty()||!renderError_.empty()||!sharedError_.empty()){fail("World, renderer or NPC observation failed");return;}
  auto* runtime=navigator_.current();
  if(npcStage_==5){
    if(runtime||models_.count()||models_.stats().bytes||textures_.count()||shared_||counters().activeWorlds||counters().activeBindings){fail("NPC world resources remained after Home");return;}
    if(!npcCameraStable_||npcObservations_==0){fail("NPC observation camera isolation failed");return;}
    if(glGetError()!=GL_NO_ERROR){fail("GL error after NPC cleanup");return;}finishNpcSmoke(true);return;
  }
  if(!runtime||navigator_.loading()||textures_.loading()||!shared_||!shared_->connected()||!npcLatest_)return;
  const auto& npcs=npcLatest_->at("npcs").array();const auto& slot=runtime->find("npc_slot");
  const auto take=[&](const wchar_t* suffix){auto path=npcSmokePath;path.replace_extension(suffix);return capture(path);};
  if(npcStage_==0){
    if(npcs.empty()||!slot.transform.visible)return;
    const auto& npc=npcs.front().map();npcIdentity_=npc.at("id").string();npcEpoch_=npc.at("epoch").number();npcJourney_=npc.at("journey").number();npcSource_=runtime->world().address;
    if(models_.count()==0||runtime->world().portals.empty()||!shared_->token().empty()||!shared_->playerId().empty()){fail("NPC observer/model/portal contract failed");return;}
    npcDestination_=runtime->world().portals.front().address;
    if(npcDestination_==npcSource_){fail("NPC destination must be a different address");return;}
    if(!take(L".source.bmp")){fail("NPC source capture failed");return;}npcStage_=1;return;
  }
  if(npcStage_==1||npcStage_==3){
    if(!npcs.empty()||slot.transform.visible)return;
    if(npcStage_==1){npcDeparture_=true;if(!take(L".departed.bmp")){fail("NPC departure capture failed");return;}npcStage_=2;request(npcDestination_);}
    else{npcStage_=4;request(npcSource_);}return;
  }
  if(npcStage_==2||npcStage_==4){
    if(npcs.empty()||!slot.transform.visible)return;
    const auto& npc=npcs.front().map();
    if(npc.at("id").string()!=npcIdentity_||npc.at("epoch").number()<=npcEpoch_||npc.at("journey").number()<=npcJourney_){fail("NPC identity or travel state was lost");return;}
    if(!npcCameraStable_||npcObservations_==0){fail("Applying NPC observations moved the viewer camera");return;}
    if(runtime->find("traveler_model").animation.clip.empty()||runtime->activeBindings()==0){fail("NPC animation or Script binding is inactive");return;}
    npcEpoch_=npc.at("epoch").number();npcJourney_=npc.at("journey").number();
    if(npcStage_==2){npcArrival_=true;if(!take(L".destination.bmp")){fail("NPC destination capture failed");return;}npcStage_=3;}
    else{npcReturn_=true;npcReturnedEpoch_=npcEpoch_;if(!take(L".returned.bmp")){fail("NPC return capture failed");return;}npcStage_=5;command(Home);}return;
  }
}
void Desktop::finishNpcSmoke(bool okay,const std::string& failure){
  if(!npcSmokePath.parent_path().empty())std::filesystem::create_directories(npcSmokePath.parent_path());
  std::ofstream out(npcSmokePath);out<<Value(Value::Map{{"viewerCameraIndependent",npcCameraStable_&&npcObservations_>0},{"observations",static_cast<double>(npcObservations_)},{"passed",okay},{"failure",failure},{"npcId",npcIdentity_},{"source",npcSource_},{"destination",npcDestination_},{"departed",npcDeparture_},{"arrived",npcArrival_},{"returned",npcReturn_},{"returnedEpoch",npcReturnedEpoch_},{"journey",npcJourney_},{"renderedFrames",static_cast<double>(frames_)},{"liveModelsAfterHome",static_cast<double>(models_.count())},{"headsetVerified",false}}).display()<<'\n';out.close();
  std::cout<<(okay?"NPC travel smoke PASS\n":"NPC travel smoke FAIL\n");npcSmokePath.clear();exitCode_=okay?0:2;DestroyWindow(window_);
}

void Desktop::modelSmoke(){
  const auto fail=[&](const std::string& message){modelFailure_=message;finishModelSmoke(false);};
  if(Clock::now()-started_>std::chrono::seconds(40)){fail("Model demo smoke timeout");return;}
  if(!renderError_.empty()||!navigator_.error().empty()){fail(renderError_.empty()?navigator_.error():renderError_);return;}
  if(navigator_.loading()||textures_.loading())return;
  auto* runtime=navigator_.current();
  const auto take=[&](const wchar_t* extension){auto path=modelSmokePath;path.replace_extension(extension);render();return capture(path);};
  if(modelStage_==4){
    if(runtime||models_.count()||models_.triangles()||textures_.count()||counters().activeWorlds||counters().activeBindings){fail("Home retained model, Script or image resources");return;}
    if(glGetError()!=GL_NO_ERROR){fail("GL error after model cleanup");return;}
    if(!take(L".home.bmp")){fail("Home capture failed");return;}finishModelSmoke(true);return;
  }
  if(!runtime)return;
  try{
    if(runtime->activeBindings()!=static_cast<std::size_t>(std::count_if(runtime->nodes().begin(),runtime->nodes().end(),[](const auto& node){return !node.definition.script.empty();}))){fail("Model world Script binding is not active");return;}
    auto& hero=runtime->find("hero_model");const auto asset=runtime->world().models.at(hero.definition.geometry.model);
    if(modelStage_==0){
      modelAssets_=models_.count();modelTriangles_=models_.triangles();
      if(modelAssets_!=2||!modelTriangles_){fail("Expected the two original character and garden GLBs");return;}
      for(const auto* clip:{"Idle","Walk","Attack"})if(std::none_of(asset->animations.begin(),asset->animations.end(),[&](const auto& animation){return animation.name==clip;})){fail("Missing character animation clip");return;}
      // Evaluate actual bone deformation independently of the playback clock.
      const auto idle=evaluateModel(*asset,"Idle",0,false),attack=evaluateModel(*asset,"Attack",.32,false);double change=0;
      for(std::size_t node=0;node<asset->nodes.size();++node){const auto& part=asset->nodes[node];if(part.mesh<0||part.skin<0)continue;for(const auto& primitive:asset->meshes[part.mesh].primitives){const auto a=deformModelPrimitive(*asset,idle,node,primitive),b=deformModelPrimitive(*asset,attack,node,primitive);for(std::size_t i=0;i<a.size();++i)for(int axis=0;axis<3;++axis)change=std::max(change,std::abs(a[i].position[axis]-b[i].position[axis]));}}
      if(change<.05){fail("Attack must visibly deform the skinned character mesh");return;}
      if(!take(L".garden.bmp")){fail("Garden capture failed");return;}
      const auto matrices=sceneMatrices(*runtime);const auto heroIndex=static_cast<std::size_t>(&hero-runtime->nodes().data());const auto center=matrices.world[heroIndex].point({0,1.3,0});
      camera_.jump(add(center,{.55,.13,4.2}),center);modelTime_=Clock::now();modelStage_=1;return;
    }
    if(modelStage_==1&&Clock::now()-modelTime_>std::chrono::milliseconds(450)){
      if(!take(L".hero.bmp")){fail("Character close-up capture failed");return;}
      const auto& nodes=runtime->nodes();const auto controller=std::find_if(nodes.begin(),nodes.end(),[](const auto& node){return node.definition.id=="hero_controller";});
      if(controller==nodes.end()||!clickBinding(static_cast<std::size_t>(controller-nodes.begin()))||hero.animation.clip!="Attack"||!hero.animation.playing){fail("Real model raycast did not start Attack");return;}
      modelTime_=Clock::now();modelStage_=2;return;
    }
    if(modelStage_==2&&Clock::now()-modelTime_>std::chrono::milliseconds(260)){
      if(!take(L".attack.bmp")){fail("Attack capture failed");return;}
      if(glGetError()!=GL_NO_ERROR){fail("GL state or model buffer upload produced an error");return;}
      request(runtime->world().address);modelStage_=3;return;
    }
    if(modelStage_==3){
      if(models_.count()!=modelAssets_||models_.triangles()!=modelTriangles_||hero.animation.clip.empty()){fail("Reload failed to restore model resources and Script playback");return;}
      command(Home);modelStage_=4;return;
    }
  }catch(const std::exception& error){fail(error.what());}
}
void Desktop::finishModelSmoke(bool okay){
  if(!modelSmokePath.parent_path().empty())std::filesystem::create_directories(modelSmokePath.parent_path());
  std::ofstream out(modelSmokePath);out<<"{\n  \"passed\": "<<(okay?"true":"false")<<",\n  \"failure\": "<<std::quoted(modelFailure_)<<",\n  \"models\": "<<modelAssets_<<",\n  \"triangles\": "<<modelTriangles_<<",\n  \"renderedFrames\": "<<frames_<<",\n  \"raycastAttackSkinningReloadCleanup\": "<<(okay?"true":"false")<<",\n  \"liveModelsAfterHome\": "<<models_.count()<<"\n}\n";out.close();
  std::cout<<(okay?"Model demo smoke PASS\n":"Model demo smoke FAIL: "+modelFailure_+"\n");modelSmokePath.clear();exitCode_=okay?0:2;DestroyWindow(window_);
}

bool Desktop::capture(const std::filesystem::path& path){
  if(width_<=0||height_<=0)return false;
  // Flush native child-control repaint messages before copying the client surface.
  RedrawWindow(window_,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);
  HDC source=GetDC(window_),memory=CreateCompatibleDC(source);BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=width_;info.bmiHeader.biHeight=height_;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=24;info.bmiHeader.biCompression=BI_RGB;
  void* bits=nullptr;HBITMAP bitmap=CreateDIBSection(source,&info,DIB_RGB_COLORS,&bits,nullptr,0);if(!bitmap){DeleteDC(memory);ReleaseDC(window_,source);return false;}
  auto old=SelectObject(memory,bitmap);BitBlt(memory,0,0,width_,height_,source,0,0,SRCCOPY|CAPTUREBLT);
  // Re-render into the back buffer before readback. Front-buffer ownership can
  // be clipped by other windows or monitor edges even when the scene is valid.
  if((navigator_.current()||connection_.active()||vrBrowserVisible())&&glContext_&&viewWidth_>0&&viewHeight_>0){
    RECT viewportBounds{};GetClientRect(viewport_,&viewportBounds);MapWindowPoints(viewport_,window_,reinterpret_cast<POINT*>(&viewportBounds),2);int capturedWidth=viewportBounds.right-viewportBounds.left,capturedHeight=viewportBounds.bottom-viewportBounds.top;
    render(false);wglMakeCurrent(glDc_,glContext_);std::vector<unsigned char> rgb(static_cast<std::size_t>(capturedWidth)*capturedHeight*3);glPixelStorei(GL_PACK_ALIGNMENT,1);glReadBuffer(GL_BACK);glReadPixels(0,0,capturedWidth,capturedHeight,GL_RGB,GL_UNSIGNED_BYTE,rgb.data());
    int stride=(width_*3+3)&~3;auto* dest=static_cast<unsigned char*>(bits);int originX=viewportBounds.left,originY=viewportBounds.top;
    std::vector<RECT> overlays;if(photoOpen_)for(auto id:{PreviousPhoto,NextPhoto,ClosePhoto,PhotoTitle}){RECT rect{};GetWindowRect(controls_[id],&rect);MapWindowPoints(nullptr,window_,reinterpret_cast<POINT*>(&rect),2);overlays.push_back(rect);}
    for(int y=0;y<capturedHeight;++y)for(int x=0;x<capturedWidth;++x){int dy=height_-originY-capturedHeight+y,dx=originX+x;if(dy<0||dy>=height_||dx<0||dx>=width_)continue;POINT point{dx,height_-1-dy};if(std::any_of(overlays.begin(),overlays.end(),[&](const RECT& rect){return PtInRect(&rect,point)!=FALSE;}))continue;auto s=(static_cast<std::size_t>(y)*capturedWidth+x)*3;auto d=static_cast<std::size_t>(dy)*stride+dx*3;dest[d]=rgb[s+2];dest[d+1]=rgb[s+1];dest[d+2]=rgb[s];}
  }
  std::size_t bytes=static_cast<std::size_t>((width_*3+3)&~3)*height_;BITMAPFILEHEADER header{};header.bfType=0x4d42;header.bfOffBits=sizeof(header)+sizeof(BITMAPINFOHEADER);header.bfSize=static_cast<DWORD>(header.bfOffBits+bytes);
  bool okay=false;try{if(!path.parent_path().empty())std::filesystem::create_directories(path.parent_path());std::ofstream file(path,std::ios::binary);file.write(reinterpret_cast<const char*>(&header),sizeof(header));file.write(reinterpret_cast<const char*>(&info.bmiHeader),sizeof(info.bmiHeader));file.write(static_cast<const char*>(bits),static_cast<std::streamsize>(bytes));okay=bool(file);}catch(...){}
  SelectObject(memory,old);DeleteObject(bitmap);DeleteDC(memory);ReleaseDC(window_,source);log(!okay,okay?"Native screenshot saved: "+utf8(path.wstring()):"Could not save native screenshot");return okay;
}
void Desktop::smoke(){
  if(Clock::now()-started_>std::chrono::seconds(45)){smokeFailure_="Native smoke test timed out";finishSmoke(false);return;}
  auto* runtime=navigator_.current();
  if(smokeStage_==0){if(!runtime||navigator_.loading())return;smokeNodeCount_=runtime->nodes().size();smokeTime_=Clock::now();smokeStage_=1;return;}
  if(smokeStage_==1){
    if(!runtime||Clock::now()-smokeTime_<std::chrono::milliseconds(300))return;
    std::size_t owner=noParent;for(std::size_t i=0;i<runtime->nodes().size();++i)if(!runtime->nodes()[i].definition.script.empty()&&runtime->nodes()[i].state.contains("isOpen")){owner=i;break;}
    if(owner==noParent){smokeFailure_="Example has no inspectable door isOpen state";finishSmoke(false);return;}
    auto before=Value(runtime->nodes()[owner].state).display();bool found=clickBinding(owner);
    smokeClicked_=found&&clicks_==1&&before!=Value(runtime->nodes()[owner].state).display()&&selected_==runtime->nodes()[owner].definition.id;
    if(!smokeClicked_){smokeFailure_="Native raycast click did not change the owning door state";finishSmoke(false);return;}
    smokeStage_=2;smokeTime_=Clock::now();return;
  }
  if(smokeStage_==2){
    if(Clock::now()-smokeTime_<std::chrono::milliseconds(750))return;
    std::size_t owner=noParent;for(std::size_t i=0;runtime&&i<runtime->nodes().size();++i)if(!runtime->nodes()[i].definition.script.empty()&&runtime->nodes()[i].state.contains("isOpen")){owner=i;break;}
    if(owner==noParent){smokeFailure_="Door binding disappeared during animation";finishSmoke(false);return;}
    if(smokeDoorCycles_<2){
      bool shouldOpen=smokeDoorCycles_==1;
      if(shouldOpen&&std::abs(runtime->nodes()[owner].transform.rotation[1])>1.5){smokeFailure_="Door close state and hinge visual transform diverged";finishSmoke(false);return;}
      if(!clickBinding(owner)||runtime->nodes()[owner].state.at("isOpen").boolean()!=shouldOpen){smokeFailure_="Repeated native door click did not toggle the state";finishSmoke(false);return;}
      ++smokeDoorCycles_;smokeTime_=Clock::now();return;
    }
    if(std::abs(runtime->nodes()[owner].transform.rotation[1])<10){smokeFailure_="Reopened door did not animate its hinge transform";finishSmoke(false);return;}
    auto before=camera_.eye();auto clickCount=clicks_;SendMessageW(viewport_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(40,40));SendMessageW(viewport_,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(65,47));SendMessageW(viewport_,WM_LBUTTONUP,0,MAKELPARAM(65,47));SendMessageW(viewport_,WM_RBUTTONDOWN,MK_RBUTTON,MAKELPARAM(40,40));SendMessageW(viewport_,WM_MOUSEMOVE,MK_RBUTTON,MAKELPARAM(45,43));SendMessageW(viewport_,WM_RBUTTONUP,0,MAKELPARAM(45,43));SendMessageW(viewport_,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0);
    smokeDrag_=before!=camera_.eye()&&clicks_==clickCount;if(!smokeDrag_){smokeFailure_="Orbit/pan/zoom route failed or delivered an unwanted interaction";finishSmoke(false);return;}
    render();refreshInspector();RedrawWindow(window_,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);auto path=capturePath;if(path.empty()){path=smokePath;path.replace_extension(L".bmp");}if(!capture(path)){smokeFailure_="Could not capture native framebuffer";finishSmoke(false);return;}capturePath.clear();request("link://local/room-b");smokeStage_=3;return;
  }
  if(smokeStage_==3){
    if(navigator_.loading())return;if(!runtime){smokeFailure_="Room transition failed: "+navigator_.error();finishSmoke(false);return;}
    if(!smokeStones_){
      std::size_t soft=noParent,hard=noParent;std::string softOwner,hardOwner;
      for(std::size_t i=0;i<runtime->nodes().size();++i){const auto& n=runtime->nodes()[i];auto owner=n.definition.config.find("owner");if(n.definition.script.empty()||owner==n.definition.config.end()||!std::holds_alternative<std::string>(owner->second.data))continue;const auto& state=runtime->find(owner->second.string()).state;auto strength=state.find("strength");if(strength==state.end())continue;if(strength->second.number()==10){soft=i;softOwner=owner->second.string();}if(strength->second.number()==100){hard=i;hardOwner=owner->second.string();}}
      if(soft==noParent||hard==noParent||!clickBinding(soft)){smokeFailure_="Could not raycast the soft stone";finishSmoke(false);return;}
      bool independent=runtime->find(softOwner).state.at("strength").number()==0&&runtime->find(softOwner).state.at("broken").boolean()&&runtime->find(hardOwner).state.at("strength").number()==100;
      if(!independent||!clickBinding(hard)){smokeFailure_="Soft stone click changed the wrong state or hard stone raycast failed";finishSmoke(false);return;}
      smokeStones_=runtime->find(softOwner).state.at("strength").number()==0&&runtime->find(hardOwner).state.at("strength").number()==90&&!runtime->find(hardOwner).state.at("broken").boolean()&&runtime->nodes()[soft].state.at("hits").number()==1&&runtime->nodes()[hard].state.at("hits").number()==1;
      if(!smokeStones_){smokeFailure_="Native stone clicks did not preserve independent state";finishSmoke(false);return;}
      render();auto stonePath=smokePath;stonePath.replace_extension(L".stones.bmp");capture(stonePath);
    }
    ++switches_;if(switches_<20){request(switches_%2?"link://local/room-a":"link://local/room-b");return;}
    if(counters().activeWorlds!=1){smokeFailure_="Transition test found more than one active world";finishSmoke(false);return;}
    request("link://local/nonexistent-smoke-world");smokeStage_=4;return;
  }
  if(smokeStage_==4){
    if(navigator_.loading())return;smokePreserved_=runtime!=nullptr&&!navigator_.error().empty()&&counters().activeWorlds==1;
    if(!smokePreserved_){smokeFailure_="Failed navigation did not preserve the active world";finishSmoke(false);return;}
    command(Home);smokeStage_=5;return;
  }
  if(smokeStage_==5){smokeHome_=counters().activeWorlds==0&&counters().activeBindings==0;if(!smokeHome_){smokeFailure_="Home did not release runtime resources";finishSmoke(false);return;}request("link://local/room-a");smokeStage_=6;return;}
  if(smokeStage_==6){if(navigator_.loading())return;if(!runtime){smokeFailure_="Reopening after Home failed";finishSmoke(false);return;}command(Stop);smokeStage_=7;return;}
  if(smokeStage_==7){smokeStopped_=counters().activeWorlds==0&&counters().activeBindings==0;if(!smokeStopped_){smokeFailure_="Stop did not release runtime resources";finishSmoke(false);return;}finishSmoke(true);}
}
void Desktop::finishSmoke(bool okay){
  auto escape=[](const std::string& text){std::string out;for(char c:text){if(c=='"'||c=='\\')out+='\\';if(c=='\n')out+="\\n";else if(c=='\r')out+="\\r";else out+=c;}return out;};
  auto c=counters();if(!smokePath.parent_path().empty())std::filesystem::create_directories(smokePath.parent_path());std::ofstream file(smokePath);file<<"{\n  \"passed\": "<<(okay?"true":"false")<<",\n  \"failure\": \""<<escape(smokeFailure_)<<"\",\n  \"backend\": \"Win32 + WGL/OpenGL 1.1\",\n  \"gl\": \""<<escape(glDescription_)<<"\",\n  \"viewport\": ["<<viewWidth_<<", "<<viewHeight_<<"],\n  \"roomANodes\": "<<smokeNodeCount_<<",\n  \"nativeRaycastClick\": "<<(smokeClicked_?"true":"false")<<",\n  \"nativeDoorRepeatAndTransform\": "<<(smokeDoorCycles_==2?"true":"false")<<",\n  \"nativeStoneIndependence\": "<<(smokeStones_?"true":"false")<<",\n  \"orbitPanZoomWithoutClick\": "<<(smokeDrag_?"true":"false")<<",\n  \"transitions\": "<<switches_<<",\n  \"failureRetainsCurrent\": "<<(smokePreserved_?"true":"false")<<",\n  \"homeReleased\": "<<(smokeHome_?"true":"false")<<",\n  \"stopReleased\": "<<(smokeStopped_?"true":"false")<<",\n  \"activeWorldsAfterHome\": "<<(smokeHome_?0:c.activeWorlds)<<",\n  \"activeBindingsAfterHome\": "<<(smokeHome_?0:c.activeBindings)<<",\n  \"activeWorldsAfterStop\": "<<c.activeWorlds<<",\n  \"activeBindingsAfterStop\": "<<c.activeBindings<<",\n  \"createdWorlds\": "<<c.createdWorlds<<",\n  \"destroyedWorlds\": "<<c.destroyedWorlds<<",\n  \"renderedFrames\": "<<frames_<<",\n  \"smokeElapsedSeconds\": "<<std::chrono::duration<double>(Clock::now()-started_).count()<<",\n  \"persistentWglContexts\": 1,\n  \"worldGpuAllocations\": 0\n}\n";file.close();std::cout<<(okay?"Native smoke PASS\n":"Native smoke FAIL: "+smokeFailure_+"\n");smokePath.clear();exitCode_=okay?0:2;DestroyWindow(window_);
}
bool Desktop::clickImage(bool doubleClick){
  auto* runtime=navigator_.current();if(!runtime||photoNodes_.empty())return false;
  const auto matrices=sceneMatrices(*runtime);const auto forward=camera_.forward(),right=camera_.right(),up=camera_.up();const auto tangent=std::tan(45*pi/360),aspect=double(viewWidth_)/viewHeight_;
  for(const auto index:photoNodes_){
    const auto to=sub(matrices.world[index].point({0,0,0}),camera_.eye());const auto depth=dot(to,forward);if(depth<=.05)continue;
    int x=int((dot(to,right)/(depth*tangent*aspect)+1)*viewWidth_/2),y=int((1-dot(to,up)/(depth*tangent))*viewHeight_/2);
    if(x<0||x>=viewWidth_||y<0||y>=viewHeight_||raycast(*runtime,camera_,x,y,viewWidth_,viewHeight_)!=index)continue;
    SendMessageW(viewport_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));SendMessageW(viewport_,WM_LBUTTONUP,0,MAKELPARAM(x,y));
    if(doubleClick)SendMessageW(viewport_,WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(x,y));
    return selected_==runtime->nodes()[index].definition.id&&(!doubleClick||photoOpen_);
  }
  return false;
}
void Desktop::particleSmoke(){
  const auto fail=[&](const std::string& text){particleFailure_=text;finishParticleSmoke(false);};
  if(Clock::now()-started_>std::chrono::seconds(30)){fail("Particle verification timeout: "+navigator_.error()+renderError_);return;}
  if(navigator_.loading()||textures_.loading())return;
  auto* runtime=navigator_.current();
  if(particleStage_==4){
    if(runtime||textures_.count()||counters().activeWorlds||counters().activeBindings){fail("Home retained particle world resources");return;}
    finishParticleSmoke(true);return;
  }
  if(!runtime||runtime->world().id!="particle-life"||!runtime->particleEngine()){fail("Particle laboratory did not activate");return;}
  if(runtime->activeBindings()!=1){fail("Particle algorithm stopped with a Script error");return;}
  const auto* engine=runtime->particleEngine();
  if(particleStage_==0){
    particleInitial_=runtime->particleCount();
    if(particleInitial_!=56||!photoNodes_.empty()||textures_.imageCount()){fail("Unexpected particle population or image asset");return;}
    particleStart_=engine->get("organisms",1)->position;particleTime_=Clock::now();particleStage_=1;return;
  }
  if(particleStage_==1){
    if(Clock::now()-particleTime_<std::chrono::milliseconds(700))return;
    if(engine->get("organisms",1)->position==particleStart_){fail("Native particle simulation did not move");return;}
    auto scene=particleSmokePath;scene.replace_extension(L".scene.bmp");if(!capture(scene)){fail("Particle frame capture failed");return;}
    const auto matrices=sceneMatrices(*runtime);const auto tangent=std::tan(45*pi/360),aspect=double(viewWidth_)/viewHeight_;
    bool clicked=false;
    for(std::size_t node=0;node<runtime->nodes().size()&&!clicked;++node)if(runtime->nodes()[node].definition.id=="organisms"){
      for(const auto& [id,particle]:engine->live(node)){
        (void)id;const auto to=sub(matrices.world[node].point(particle.position),camera_.eye());const auto depth=dot(to,camera_.forward());
        if(depth<=.05)continue;
        const int x=int((dot(to,camera_.right())/(depth*tangent*aspect)+1)*viewWidth_/2),y=int((1-dot(to,camera_.up())/(depth*tangent))*viewHeight_/2);
        if(x<0||x>=viewWidth_||y<0||y>=viewHeight_||raycast(*runtime,camera_,x,y,viewWidth_,viewHeight_)!=node)continue;
        SendMessageW(viewport_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));SendMessageW(viewport_,WM_LBUTTONUP,0,MAKELPARAM(x,y));
        clicked=true;break;
      }
    }
    if(!clicked||runtime->find("culture").state.at("focus").number()!=1){fail("Particle raycast did not reach the owning Script");return;}
    particleTime_=Clock::now();particleStage_=2;return;
  }
  if(particleStage_==2){
    if(Clock::now()-particleTime_<std::chrono::milliseconds(250))return;
    const auto ids=engine->ids("nutrients");
    if(ids.empty()||engine->get("nutrients",ids.front())->position[0]<.8){fail("Interaction did not move the energy source");return;}
    command(Reload);particleStage_=3;return;
  }
  if(particleStage_==3){
    if(runtime->find("culture").state.at("focus").number()!=0||runtime->particleCount()!=56||!engine->get("organisms",1)){fail("Reload did not reset particles and Script state");return;}
    command(Home);particleStage_=4;
  }
}
void Desktop::finishParticleSmoke(bool okay){
  if(!particleSmokePath.parent_path().empty())std::filesystem::create_directories(particleSmokePath.parent_path());
  std::ofstream output(particleSmokePath);
  output<<"{\n  \"passed\": "<<(okay?"true":"false")<<",\n  \"failure\": "<<std::quoted(particleFailure_)<<",\n  \"initialParticles\": "<<particleInitial_<<",\n  \"realParticleRaycast\": "<<(okay?"true":"false")<<",\n  \"reloadAndCleanup\": "<<(okay?"true":"false")<<",\n  \"liveTexturesAfterHome\": "<<textures_.count()<<",\n  \"renderedFrames\": "<<frames_<<"\n}\n";
  output.close();std::cout<<(okay?"Particle native smoke PASS\n":"Particle native smoke FAIL: "+particleFailure_+"\n");
  particleSmokePath.clear();exitCode_=okay?0:2;DestroyWindow(window_);
}
void Desktop::afterlightSmoke(){
  const auto fail=[&](const std::string& message){afterlightFailure_=message;finishAfterlightSmoke(false);};
  if(Clock::now()-started_>std::chrono::seconds(40)){fail("AFTERLIGHT native verification timed out");return;}
  auto* runtime=navigator_.current();
  if(navigator_.loading()||textures_.loading())return;
  if(afterlightStage_==9){
    if(runtime||textures_.count()||textures_.bytes()||counters().activeWorlds||counters().activeBindings||textures_.created()!=textures_.deleted()){fail("Home retained scene resources");return;}
    finishAfterlightSmoke(true);return;
  }
  if(!runtime||runtime->world().id!="afterlight"){fail("AFTERLIGHT did not activate");return;}
  const auto take=[&](const wchar_t* suffix){auto path=afterlightSmokePath;path.replace_extension(suffix);render();return capture(path);};
  const auto binding=[&](const std::string& id){for(std::size_t i=0;i<runtime->nodes().size();++i)if(runtime->nodes()[i].definition.id==id)return i;return noParent;};
  if(afterlightStage_==0){
    afterlightBytes_=textures_.bytes();
    const auto* floor=textures_.image("assets/oak_floor.png");if(!floor||floor->width!=2048){fail("Floor did not retain its authored 2048-pixel detail");return;}
    if(textures_.imageCount()!=runtime->world().images.size()||!photoNodes_.empty()||afterlightBytes_>150ull*1024*1024){fail("Image allocation or architectural surface classification failed");return;}
    SetWindowPos(window_,nullptr,30,30,std::min(1600,GetSystemMetrics(SM_CXSCREEN)-60),std::min(1000,GetSystemMetrics(SM_CYSCREEN)-80),SWP_NOZORDER);
    camera_.reset(runtime->world());afterlightTime_=Clock::now();afterlightStage_=1;return;
  }
  if(Clock::now()-afterlightTime_<std::chrono::milliseconds(180))return;
  if(afterlightStage_==1){
    if(!take(L".afternoon.bmp")){fail("Afternoon capture failed");return;}
    jumpView(1);afterlightTime_=Clock::now();afterlightStage_=2;return;
  }
  if(afterlightStage_==2){
    if(!take(L".reading.bmp")||!clickBinding(binding("book_hinge"))||!runtime->find("book_hinge").state.at("isOpen").boolean()){fail("Native raycast did not open the book");return;}
    afterlightTime_=Clock::now();afterlightStage_=3;return;
  }
  if(afterlightStage_==3){
    if(Clock::now()-afterlightTime_<std::chrono::milliseconds(1100))return;
    if(std::abs(runtime->find("book_hinge").transform.rotation[2]-135)>.1||!take(L".book-open.bmp")){fail("Book hinge animation or capture failed");return;}
    if(!clickBinding(binding("book_hinge"))||runtime->find("book_hinge").state.at("isOpen").boolean()){fail("Native raycast did not close the open cover");return;}
    jumpView(2);afterlightTime_=Clock::now();afterlightStage_=4;return;
  }
  if(afterlightStage_==4){
    if(!take(L".daylight.bmp")){fail("Daylight capture failed");return;}
    camera_.jump({.95,1.55,.82},{2.28,1.13,-.43});afterlightTime_=Clock::now();afterlightStage_=5;return;
  }
  if(afterlightStage_==5){
    if(!take(L".lamp-off.bmp")||!clickBinding(binding("lamp_control"))||!runtime->find("lamp_control").state.at("isOn").boolean()||!runtime->find("lamp_pool").transform.visible){fail("Native raycast did not switch on the lamp");return;}
    afterlightTime_=Clock::now();afterlightStage_=6;return;
  }
  if(afterlightStage_==6){
    if(!take(L".lamp-on.bmp")){fail("Lamp capture failed");return;}
    jumpView(0);afterlightWalkStart_=camera_.eye();SetFocus(viewport_);SendMessageW(viewport_,WM_KEYDOWN,'W',0);
    afterlightTime_=Clock::now();afterlightStage_=7;return;
  }
  if(afterlightStage_==7){
    SendMessageW(viewport_,WM_KEYUP,'W',0);
    if(dot(sub(camera_.eye(),afterlightWalkStart_),sub(camera_.eye(),afterlightWalkStart_))<.001){fail("Native walking input did not move the camera");return;}
    const auto& bounds=*runtime->world().walk;const auto eye=camera_.eye();
    if(eye[0]<bounds.min[0]||eye[0]>bounds.max[0]||eye[2]<bounds.min[2]||eye[2]>bounds.max[2]){fail("Native walking escaped authored bounds");return;}
    command(Reload);afterlightTime_=Clock::now();afterlightStage_=8;return;
  }
  if(afterlightStage_==8){
    if(runtime->find("book_hinge").state.at("isOpen").boolean()||runtime->find("lamp_control").state.at("isOn").boolean()||textures_.imageCount()!=runtime->world().images.size()){fail("Reload did not reset interaction and image state");return;}
    command(Home);afterlightStage_=9;
  }
}
void Desktop::finishAfterlightSmoke(bool okay){
  if(!afterlightSmokePath.parent_path().empty())std::filesystem::create_directories(afterlightSmokePath.parent_path());
  std::ofstream file(afterlightSmokePath);file<<"{\n  \"passed\": "<<(okay?"true":"false")<<",\n  \"failure\": "<<std::quoted(afterlightFailure_)<<",\n  \"stage\": "<<afterlightStage_<<",\n  \"sceneTextureBytes\": "<<afterlightBytes_<<",\n  \"realMouseRaycastBookAndLamp\": "<<(okay?"true":"false")<<",\n  \"walkingReloadAndCleanup\": "<<(okay?"true":"false")<<",\n  \"liveTexturesAfterHome\": "<<textures_.count()<<",\n  \"createdTextures\": "<<textures_.created()<<",\n  \"deletedTextures\": "<<textures_.deleted()<<"\n}\n";file.close();
  std::cout<<(okay?"AFTERLIGHT native smoke PASS\n":"AFTERLIGHT native smoke FAIL: "+afterlightFailure_+"\n");afterlightSmokePath.clear();exitCode_=okay?0:2;DestroyWindow(window_);
}

void Desktop::gallerySmoke(){
  if(Clock::now()-started_>std::chrono::seconds(75)){galleryFailure_="Gallery verification timed out: "+navigator_.error()+renderError_;finishGallerySmoke(false);return;}
  auto* runtime=navigator_.current();if(navigator_.loading()||textures_.loading())return;
  const auto take=[&](const wchar_t* suffix){auto path=gallerySmokePath;path.replace_extension(suffix);render();refreshInspector();return capture(path);};
  if(galleryStage_==5){if(!take(L".home.bmp")){galleryFailure_="Home capture failed";finishGallerySmoke(false);return;}finishGallerySmoke(true);return;}
  if(!runtime){galleryFailure_="No active corridor: "+navigator_.error()+renderError_;finishGallerySmoke(false);return;}
  if(galleryStage_==0){
    galleryImages_=textures_.imageCount();galleryTexts_=textures_.textCount();galleryBytes_=textures_.bytes();
    if(galleryImages_!=runtime->world().images.size()||galleryImages_==0||photoNodes_.size()!=galleryImages_||galleryTexts_!=0||!runtime->world().walk||runtime->world().portals.size()!=1){galleryFailure_="Corridor requires current photos, walking, one portal, and no decorative text";finishGallerySmoke(false);return;}
    if(!take(L".gallery.bmp")){galleryFailure_="Gallery capture failed";finishGallerySmoke(false);return;}
    // Use a photo's actual viewpoint so this remains stable as the selection changes.
    const auto& firstPhoto=runtime->nodes()[photoNodes_.front()].definition;
    for(std::size_t i=0;i<runtime->world().views.size();++i)if(runtime->world().views[i].name==firstPhoto.name){jumpView(static_cast<int>(i));break;}
    galleryPhotoClicked_=clickImage(true);galleryViewer_=photoOpen_&&viewerTexture_;
    if(!galleryPhotoClicked_||!galleryViewer_){galleryFailure_="Photo raycast or double-click viewer failed";finishGallerySmoke(false);return;}
    take(L".photo.bmp");auto previous=photoIndex_;command(NextPhoto);command(PreviousPhoto);galleryViewer_=photoOpen_&&photoIndex_==previous;command(ClosePhoto);
    for(auto photo:photoNodes_)if(runtime->nodes()[photo].definition.image.starts_with("assets/owner-")){
      for(std::size_t i=0;i<runtime->world().views.size();++i)if(runtime->world().views[i].name==runtime->nodes()[photo].definition.name){jumpView(static_cast<int>(i));take(L".owner.bmp");break;}
      break;
    }
    jumpView(0);SetFocus(viewport_);const auto lookStart=camera_.eye(),lookDirection=camera_.forward();int x=viewWidth_/2,y=viewHeight_/2;
    SendMessageW(viewport_,WM_RBUTTONDOWN,MK_RBUTTON,MAKELPARAM(x,y));mouseLookDelta(32,16);SendMessageW(viewport_,WM_RBUTTONUP,0,MAKELPARAM(x,y));endMouseLook();
    galleryLook_=std::sqrt(dot(sub(camera_.eye(),lookStart),sub(camera_.eye(),lookStart)))<1e-8&&dot(sub(camera_.forward(),lookDirection),sub(camera_.forward(),lookDirection))>.001; // Looking must rotate without orbiting the walker.
    jumpView(0);SetFocus(viewport_);SendMessageW(viewport_,WM_KEYDOWN,'A',0);galleryTime_=Clock::now();galleryStage_=1;return;
  }
  if(galleryStage_==1){
    if(Clock::now()-galleryTime_<std::chrono::milliseconds(1300))return;
    SendMessageW(viewport_,WM_KEYUP,'A',0);galleryBounds_=std::abs(camera_.eye()[0]-runtime->world().walk->min[0])<1e-6;
    if(!galleryBounds_||!galleryLook_){galleryFailure_="Walking bounds or anchored mouse look failed";finishGallerySmoke(false);return;}
    jumpView(0);galleryWalkStart_=camera_.eye();const auto& portal=runtime->world().portals.front();galleryPortalAddress_=portal.address;galleryExpectedDistance_=std::abs(portal.position[2]-galleryWalkStart_[2])-portal.size[2]/2;
    SetFocus(viewport_);SendMessageW(viewport_,WM_KEYDOWN,'W',0);galleryTime_=Clock::now();galleryStage_=2;return;
  }
  if(galleryStage_==2){
    if(runtime->world().address!=galleryPortalAddress_){
      const auto& portal=runtime->world().portals.front();
      if(!galleryPortalCaptured_&&std::abs(camera_.eye()[2]-portal.position[2])<4){galleryPortalCaptured_=take(L".portal.bmp");}
      if(Clock::now()-galleryTime_>std::chrono::seconds(35)){galleryFailure_="Walking through the portal did not change the LINK address";finishGallerySmoke(false);}return;
    }
    galleryPortal_=true;galleryWalk_=galleryWalkSteps_>100&&galleryWalkDistance_>=galleryExpectedDistance_-.01;
    galleryText3d_=runtime->world().images.empty()&&runtime->find("hello_world_text").definition.name=="Hello World!"&&std::count_if(runtime->nodes().begin(),runtime->nodes().end(),[](const auto& node){return node.definition.id.starts_with("hello_stroke_")&&node.definition.geometry.type==Geometry::Type::Box&&node.definition.geometry.size[2]>=.2;})>20;
    const auto* hologram=textures_.text("link_hologram_text");galleryHologram_=textures_.textCount()==1&&hologram&&hologram->id&&!hologram->textBackground;
    if(!galleryWalk_||!galleryText3d_||!galleryHologram_||!galleryPortalCaptured_){galleryFailure_="Corridor traversal, extruded greeting, or transparent introduction texture failed";finishGallerySmoke(false);return;}
    take(L".hello.bmp");if(runtime->world().views.size()>2){jumpView(2);take(L".hello-side.bmp");}
    request(initialAddress.empty()?"link://local/heukryong":initialAddress);galleryStage_=3;return;
  }
  if(galleryStage_==3){command(Reload);galleryStage_=4;return;}
  if(galleryStage_==4){
    galleryReload_=textures_.imageCount()==galleryImages_&&photoNodes_.size()==galleryImages_&&textures_.textCount()==0&&runtime->world().walk.has_value();
    command(Home);galleryReleased_=textures_.count()==0&&textures_.bytes()==0&&textures_.created()==textures_.deleted()&&counters().activeWorlds==0;
    if(!galleryViewer_||!galleryReload_||!galleryReleased_){galleryFailure_="Viewer/reload/resource ownership check failed";finishGallerySmoke(false);return;}
    galleryStage_=5;
  }
}
void Desktop::finishGallerySmoke(bool okay){
  auto escape=[](const std::string& text){std::string out;for(char c:text){if(c=='"'||c=='\\')out+='\\';if(c=='\n')out+="\\n";else if(c=='\r')out+="\\r";else out+=c;}return out;};
  if(!gallerySmokePath.parent_path().empty())std::filesystem::create_directories(gallerySmokePath.parent_path());
  std::ofstream out(gallerySmokePath);
  out<<"{\n  \"passed\": "<<(okay?"true":"false")<<",\n  \"failure\": \""<<escape(galleryFailure_)<<"\",\n  \"images\": "<<galleryImages_<<",\n  \"textPlaques\": "<<galleryTexts_<<",\n  \"galleryTextureBytes\": "<<galleryBytes_;
  out<<",\n  \"nativePhotoRaycast\": "<<(galleryPhotoClicked_?"true":"false")<<",\n  \"largeViewerAndNavigation\": "<<(galleryViewer_?"true":"false");
  out<<",\n  \"nativeKeyboardWalk\": "<<(galleryWalk_?"true":"false")<<",\n  \"walkBounds\": "<<(galleryBounds_?"true":"false")<<",\n  \"anchoredMouseLook\": "<<(galleryLook_?"true":"false")<<",\n  \"walkSteps\": "<<galleryWalkSteps_<<",\n  \"walkDistance\": "<<galleryWalkDistance_;
  out<<",\n  \"portalTransition\": "<<(galleryPortal_?"true":"false")<<",\n  \"portalAddress\": \""<<escape(galleryPortalAddress_)<<"\",\n  \"extrudedHelloWorld\": "<<(galleryText3d_?"true":"false");
  out<<",\n  \"transparentLinkIntroduction\": "<<(galleryHologram_?"true":"false");
  out<<",\n  \"reload\": "<<(galleryReload_?"true":"false")<<",\n  \"releasedAfterHome\": "<<(galleryReleased_?"true":"false")<<",\n  \"createdTextures\": "<<textures_.created()<<",\n  \"deletedTextures\": "<<textures_.deleted()<<",\n  \"liveTextures\": "<<textures_.count()<<",\n  \"liveTextureBytes\": "<<textures_.bytes();
  out<<",\n  \"maxTextureStepMs\": "<<maxTextureStepMs_<<",\n  \"elapsedSeconds\": "<<std::chrono::duration<double>(Clock::now()-started_).count()<<",\n  \"gl\": \""<<escape(glDescription_)<<"\"\n}\n";
  out.close();std::cout<<(okay?"Gallery smoke PASS\n":"Gallery smoke FAIL: "+galleryFailure_+"\n");gallerySmokePath.clear();exitCode_=okay?0:2;DestroyWindow(window_);
}
bool Desktop::homeLayoutFits()const{
  if(navigator_.current()||!windowText(address_).empty())return false;
  RECT previous{};bool first=true;
  for(auto id:{Gallery,RoomA,RoomB,MotorLab,EnterLink}){HWND child=controls_.at(id);if(!IsWindowVisible(child))return false;RECT rect{};GetWindowRect(child,&rect);MapWindowPoints(nullptr,window_,reinterpret_cast<POINT*>(&rect),2);if(rect.left<0||rect.right>contentWidth_||rect.top<addressPill_.bottom||rect.bottom>height_-px(44))return false;if(!first&&(rect.left<previous.right||rect.top!=previous.top||rect.bottom!=previous.bottom||rect.right-rect.left!=previous.right-previous.left))return false;previous=rect;first=false;}
  RECT edit{};GetWindowRect(address_,&edit);MapWindowPoints(nullptr,window_,reinterpret_cast<POINT*>(&edit),2);return edit.left>addressPill_.left&&edit.right<addressPill_.right&&edit.top>=addressPill_.top&&edit.bottom<=addressPill_.bottom;
}
void Desktop::shellSmoke(){
  if(Clock::now()-started_>std::chrono::seconds(25)){shellFailureMessage_="Shell smoke timed out";finishShellSmoke(false);return;}
  auto save=[&](const wchar_t* extension){auto path=shellSmokePath;path.replace_extension(extension);return capture(path);};
  auto fail=[&](const std::string& message){shellFailureMessage_=message;finishShellSmoke(false);};
  if(shellStage_==0){
    if(Clock::now()-started_<std::chrono::milliseconds(350))return;
    shellHome_=homeLayoutFits()&&!toolsOpen_&&!IsWindowVisible(nodes_)&&!IsWindowVisible(inspector_)&&!IsWindowVisible(logs_)&&!IsWindowVisible(status_);
    if(!shellHome_){fail("Home must start with an empty address, five world shortcuts, and hidden developer tools");return;}save(L".home.bmp");
    SetWindowTextW(address_,L"link://local/room-a");SetFocus(controls_[Menu]);BYTE keys[256]{};GetKeyboardState(keys);BYTE simulated[256]{};std::copy_n(keys,256,simulated);simulated[VK_CONTROL]|=0x80;SetKeyboardState(simulated);SendMessageW(window_,WM_KEYDOWN,'L',0);SetKeyboardState(keys);DWORD begin=0,end=0;SendMessageW(address_,EM_GETSEL,reinterpret_cast<WPARAM>(&begin),reinterpret_cast<LPARAM>(&end));shellFocus_=GetFocus()==address_&&begin==0&&end==windowText(address_).size();SetWindowTextW(address_,L"");
    int width=viewWidth_;SendMessageW(window_,WM_KEYDOWN,VK_F12,0);shellTools_=toolsOpen_&&IsWindowVisible(nodes_)&&viewWidth_<width&&homeLayoutFits();SendMessageW(window_,WM_KEYDOWN,VK_F12,0);shellTools_=shellTools_&&!toolsOpen_&&!IsWindowVisible(nodes_)&&viewWidth_==width;
    RECT original{};GetWindowRect(window_,&original);SetWindowPos(window_,nullptr,0,0,900,650,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);shellResize_=homeLayoutFits();save(L".small.bmp");
    UINT originalDpi=dpi_;RECT enlarged{original.left,original.top,original.left+1440,original.top+900};SendMessageW(window_,WM_DPICHANGED,MAKELPARAM(144,144),reinterpret_cast<LPARAM>(&enlarged));shellDpi_=dpi_==144&&homeLayoutFits();save(L".dpi150.bmp");SendMessageW(window_,WM_DPICHANGED,MAKELPARAM(originalDpi,originalDpi),reinterpret_cast<LPARAM>(&original));
    if(!shellFocus_||!shellTools_||!shellResize_||!shellDpi_){fail("Address focus, F12, resize, or synthetic 150-percent layout failed");return;}
    SendMessageW(controls_[RoomA],BM_CLICK,0,0);shellStage_=1;return;
  }
  if(shellStage_==1){
    if(navigator_.loading())return;if(!navigator_.current()){fail("Room A shortcut did not open a world");return;}
    save(L".world.bmp");int width=viewWidth_;SendMessageW(window_,WM_KEYDOWN,VK_F12,0);save(L".tools.bmp");SendMessageW(window_,WM_KEYDOWN,VK_F12,0);shellTools_=shellTools_&&width==viewWidth_&&!toolsOpen_;
    shellCreated_=counters().createdWorlds;SendMessageW(window_,WM_KEYDOWN,VK_F5,0);shellStage_=2;return;
  }
  if(shellStage_==2){
    if(navigator_.loading())return;shellReload_=navigator_.current()&&counters().createdWorlds>shellCreated_;if(!shellReload_){fail("F5 did not reload the current world");return;}
    request("link://local/room-b");SendMessageW(window_,WM_KEYDOWN,VK_ESCAPE,0);shellCancel_=!navigator_.loading()&&navigator_.current()!=nullptr;
    SetWindowTextW(address_,L"link://local/missing-shell-smoke");SetFocus(address_);SendMessageW(window_,WM_KEYDOWN,VK_RETURN,0);shellStage_=3;return;
  }
  if(shellStage_==3){
    if(navigator_.loading())return;shellFailure_=navigator_.current()&&!navigator_.error().empty()&&IsWindowVisible(status_)&&IsWindowVisible(controls_[ErrorDetails]);save(L".error.bmp");
    SendMessageW(controls_[ErrorDetails],BM_CLICK,0,0);shellFailure_=shellFailure_&&toolsOpen_&&GetFocus()==logs_;if(toolsOpen_)SendMessageW(window_,WM_KEYDOWN,VK_F12,0);
    if(!shellFailure_||!shellCancel_){fail("Failed navigation or cancellation was not recoverable and visible");return;}SendMessageW(controls_[Home],BM_CLICK,0,0);shellStage_=4;return;
  }
  if(shellStage_==4){SendMessageW(window_,WM_KEYDOWN,VK_F5,0);if(!homeLayoutFits()||navigator_.loading()||counters().activeWorlds||counters().activeBindings){fail("Home or its disabled reload retained a runtime");return;}finishShellSmoke(true);}
}
void Desktop::finishShellSmoke(bool okay){
  if(!shellSmokePath.parent_path().empty())std::filesystem::create_directories(shellSmokePath.parent_path());std::ofstream out(shellSmokePath);out<<"{\n  \"passed\": "<<(okay?"true":"false")<<",\n  \"failure\": \""<<shellFailureMessage_<<"\",\n  \"emptyHomeThreeShortcuts\": "<<(shellHome_?"true":"false")<<",\n  \"ctrlLSelectsAddress\": "<<(shellFocus_?"true":"false")<<",\n  \"developerToolsToggleRestoresViewport\": "<<(shellTools_?"true":"false")<<",\n  \"smallWindowBounds\": "<<(shellResize_?"true":"false")<<",\n  \"syntheticDpi150Bounds\": "<<(shellDpi_?"true":"false")<<",\n  \"f5Reload\": "<<(shellReload_?"true":"false")<<",\n  \"escapeCancels\": "<<(shellCancel_?"true":"false")<<",\n  \"failureVisibleAndDetailed\": "<<(shellFailure_?"true":"false")<<",\n  \"activeWorldsAfterHome\": "<<counters().activeWorlds<<",\n  \"liveTexturesAfterHome\": "<<textures_.count()<<"\n}\n";out.close();shellSmokePath.clear();exitCode_=okay?0:2;DestroyWindow(window_);
}
LRESULT Desktop::message(UINT message,WPARAM wParam,LPARAM lParam){
  switch(message){
    case WM_CREATE:createControls();layout();SetTimer(window_,1,16,nullptr);return 0;
    case WM_SIZE:endMouseLook();minimized_=wParam==SIZE_MINIMIZED;if(minimized_){voice_.setActive(false);endMouseLook();}if(!minimized_&&viewport_)layout();return 0;
    case WM_GETMINMAXINFO:{auto* info=reinterpret_cast<MINMAXINFO*>(lParam);info->ptMinTrackSize={px(720),px(560)};return 0;}
    case WM_DPICHANGED:{endMouseLook();dpi_=HIWORD(wParam);auto* rect=reinterpret_cast<RECT*>(lParam);SetWindowPos(window_,nullptr,rect->left,rect->top,rect->right-rect->left,rect->bottom-rect->top,SWP_NOZORDER|SWP_NOACTIVATE);createFonts();layout();return 0;}
    case WM_COMMAND:if(LOWORD(wParam)==Address&&HIWORD(wParam)==EN_CHANGE){InvalidateRect(address_,nullptr,TRUE);if(controls_.contains(BookmarkToggle))InvalidateRect(controls_[BookmarkToggle],nullptr,FALSE);return 0;}if(LOWORD(wParam)==Address&&(HIWORD(wParam)==EN_SETFOCUS||HIWORD(wParam)==EN_KILLFOCUS)){InvalidateRect(window_,&addressPill_,FALSE);return 0;}if(HIWORD(wParam)==BN_CLICKED||(LOWORD(wParam)==NodeList&&HIWORD(wParam)==LBN_SELCHANGE))command(LOWORD(wParam));return 0;
    case WM_KEYDOWN:if(shortcut(wParam,(GetKeyState(VK_CONTROL)&0x8000)!=0,(lParam&(1LL<<30))!=0))return 0;break;
    case WM_DRAWITEM:if(wParam){drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(lParam));return TRUE;}break;
    case WM_ACTIVATEAPP:if(!wParam){voice_.setActive(false);endMouseLook();}break;
    case WM_ENTERMENULOOP:case WM_ENTERSIZEMOVE:
      endMouseLook();voice_.setActive(false);
      vehicleNeutral();walkKeys_.fill(false);++modalLoops_;if(xr_)SetTimer(window_,1,1,nullptr);return 0;
    case WM_EXITMENULOOP:case WM_EXITSIZEMOVE:
      if(modalLoops_)--modalLoops_;if(!modalLoops_)SetTimer(window_,1,16,nullptr);return 0;
    case WM_TIMER:if(wParam==1&&(!xr_||!xr_->running()||modalLoops_))frame();return 0;
    case WM_PAINT:paint();return 0;
    case WM_ERASEBKGND:return 1;
    case WM_CTLCOLORSTATIC:{auto dc=reinterpret_cast<HDC>(wParam);auto child=reinterpret_cast<HWND>(lParam);if(child==controls_[PhotoTitle]){SetTextColor(dc,RGB(225,233,239));SetBkColor(dc,RGB(14,17,18));return reinterpret_cast<LRESULT>(photoBrush_);}SetTextColor(dc,child==status_&&shellError_?RGB(166,102,46):RGB(94,112,132));SetBkColor(dc,RGB(255,255,255));return reinterpret_cast<LRESULT>(background_);}
    case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:{auto dc=reinterpret_cast<HDC>(wParam);SetTextColor(dc,RGB(51,65,85));SetBkColor(dc,RGB(255,255,255));return reinterpret_cast<LRESULT>(background_);}
    case WM_CLOSE:DestroyWindow(window_);return 0;
    case WM_DESTROY:endMouseLook();KillTimer(window_,1);vrWanted_=false;stopVr();clearWorldGraphics();navigator_.stop();destroyGl();PostQuitMessage(exitCode_);return 0;
  }return DefWindowProcW(window_,message,wParam,lParam);
}
LRESULT Desktop::viewMessage(UINT message,WPARAM wParam,LPARAM lParam){
  if(message==WM_INPUT){mouseLookInput(reinterpret_cast<HRAWINPUT>(lParam));return DefWindowProcW(viewport_,message,wParam,lParam);}
  if(message==WM_SETCURSOR&&mouseLookLocked_){if(!mouseLookTestMode())SetCursor(nullptr);return TRUE;}
  int x=GET_X_LPARAM(lParam),y=GET_Y_LPARAM(lParam);
  if(vrBrowserVisible()){
    if(message==WM_LBUTTONDOWN||message==WM_LBUTTONUP||message==WM_LBUTTONDBLCLK||message==WM_RBUTTONDOWN||message==WM_RBUTTONUP||message==WM_MOUSEMOVE||message==WM_MOUSEWHEEL)return 0;
  }
  if(connection_.active()){
    if(message==WM_SETCURSOR){SetCursor(LoadCursorW(nullptr,IDC_ARROW));return TRUE;}
    if(message==WM_LBUTTONDOWN||message==WM_LBUTTONUP||message==WM_RBUTTONDOWN||message==WM_RBUTTONUP||message==WM_MOUSEMOVE||message==WM_MOUSEWHEEL)return 0;
    if((message==WM_KEYDOWN||message==WM_KEYUP)&&movementKey(wParam))return 0;
  }
  switch(message){
    case WM_GETDLGCODE:if(vrBrowserVisible())return DLGC_WANTALLKEYS|DLGC_WANTCHARS|DLGC_WANTARROWS;if(walking())return DLGC_WANTARROWS|DLGC_WANTCHARS;break;
    case WM_CHAR:if(vrBrowserVisible()){vrBrowserCharacter(static_cast<wchar_t>(wParam));return 0;}break;
    case WM_KEYDOWN:case WM_KEYUP:if(walking()&&movementKey(wParam)){if(!photoOpen_)walkKeys_[static_cast<std::size_t>(wParam)]=message==WM_KEYDOWN;return 0;}break;
    case WM_KILLFOCUS:endMouseLook();walkKeys_.fill(false);vehicleNeutral();break;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{PAINTSTRUCT ps{};BeginPaint(viewport_,&ps);EndPaint(viewport_,&ps);render();return 0;}
    case WM_LBUTTONDBLCLK:if(!photoOpen_){if(!mouseLookLocked_&&clickUi(x,y))return 0;if(mouseLookLocked_){x=viewWidth_/2;y=viewHeight_/2;}click(x,y);auto* runtime=navigator_.current();if(runtime&&!selected_.empty()&&photoImage(runtime->find(selected_).definition))openPhoto(photoIndex_);}return 0;
    case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:
      if(photoOpen_)return 0;SetFocus(viewport_);
      if(mouseLookLocked_){mouseLookButtons_|=message==WM_LBUTTONDOWN?1u:2u;return 0;}
      if(message==WM_LBUTTONDOWN){uiPointerDown_=uiTargetAt(x,y);if(!uiPointerDown_.empty()){SetCapture(viewport_);dragButton_=1;lastMouse_=downMouse_={x,y};dragged_=false;return 0;}}
      if(beginMouseLook())return 0;
      SetCapture(viewport_);dragButton_=message==WM_LBUTTONDOWN?1:2;lastMouse_=downMouse_={x,y};dragged_=false;return 0;
    case WM_MOUSEMOVE:if(mouseLookLocked_)return 0;if(!uiPointerDown_.empty()){if(std::abs(x-downMouse_.x)+std::abs(y-downMouse_.y)>3)dragged_=true;lastMouse_={x,y};return 0;}if(dragButton_){int dx=x-lastMouse_.x,dy=y-lastMouse_.y;if(std::abs(x-downMouse_.x)+std::abs(y-downMouse_.y)>3)dragged_=true;if(dragged_){if(walking()){if(mouseLookEligible())lookWalk(dx,dy);}else if(dragButton_==1){camera_.yaw-=dx*.008;camera_.pitch=std::clamp(camera_.pitch+dy*.008,-1.48,1.48);}else{double scale=camera_.distance*.0017;camera_.target=add(camera_.target,add(mul(camera_.right(),-dx*scale),mul(camera_.up(),dy*scale)));}}lastMouse_={x,y};return 0;}break;
    case WM_LBUTTONUP:case WM_RBUTTONUP:{
      if(!uiPointerDown_.empty()){if(message!=WM_LBUTTONUP)return 0;const auto expected=uiPointerDown_;const bool activate=!dragged_;uiPointerDown_.clear();dragButton_=0;ReleaseCapture();if(activate)clickUi(x,y,expected);return 0;}
      if(mouseLookLocked_){const unsigned button=message==WM_LBUTTONUP?1u:2u;const bool pressed=(mouseLookButtons_&button)!=0;mouseLookButtons_&=~button;if(pressed&&button==1)click(viewWidth_/2,viewHeight_/2);return 0;}
      bool interact=dragButton_==1&&message==WM_LBUTTONUP&&!dragged_;dragButton_=0;ReleaseCapture();if(interact)click(x,y);return 0;}
    case WM_CAPTURECHANGED:endMouseLook();dragButton_=0;return 0;
    case WM_MOUSEWHEEL:if(!photoOpen_&&!walking())camera_.distance=std::clamp(camera_.distance*std::exp(-GET_WHEEL_DELTA_WPARAM(wParam)*.001),.3,220.);return 0;
    case WM_CANCELMODE:endMouseLook();break;
    case WM_DESTROY:endMouseLook();destroyGl();return 0;
  }return DefWindowProcW(viewport_,message,wParam,lParam);
}
LRESULT CALLBACK Desktop::windowProc(HWND window,UINT message,WPARAM wParam,LPARAM lParam){
  auto* app=reinterpret_cast<Desktop*>(GetWindowLongPtrW(window,GWLP_USERDATA));if(message==WM_NCCREATE){app=static_cast<Desktop*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);app->window_=window;SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));}
  if(!app)return DefWindowProcW(window,message,wParam,lParam);
  try{return app->message(message,wParam,lParam);}catch(const std::exception& e){app->log(true,e.what());if(message==WM_CREATE)return -1;return 0;}
}
LRESULT CALLBACK Desktop::viewProc(HWND window,UINT message,WPARAM wParam,LPARAM lParam){
  auto* app=reinterpret_cast<Desktop*>(GetWindowLongPtrW(window,GWLP_USERDATA));if(message==WM_NCCREATE){app=static_cast<Desktop*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);app->viewport_=window;SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));}
  if(!app)return DefWindowProcW(window,message,wParam,lParam);try{return app->viewMessage(message,wParam,lParam);}catch(const std::exception& e){app->log(true,e.what());return 0;}
}
int Desktop::run(int show){
  auto savedWorlds=sessionFile();savedWorlds.replace_extension(L".bookmarks");vrBrowser_.setBookmarkFile(savedWorlds);
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);INITCOMMONCONTROLSEX common{sizeof(common),ICC_STANDARD_CLASSES};InitCommonControlsEx(&common);HINSTANCE instance=GetModuleHandleW(nullptr);WNDCLASSEXW frame{};frame.cbSize=sizeof(frame);frame.hInstance=instance;frame.lpfnWndProc=windowProc;frame.hCursor=LoadCursorW(nullptr,IDC_ARROW);frame.hIcon=LoadIconW(nullptr,IDI_APPLICATION);frame.lpszClassName=L"LINK.NativeShell";frame.style=CS_HREDRAW|CS_VREDRAW;RegisterClassExW(&frame);
  WNDCLASSEXW view{};view.cbSize=sizeof(view);view.hInstance=instance;view.lpfnWndProc=viewProc;view.hCursor=LoadCursorW(nullptr,IDC_CROSS);view.lpszClassName=L"LINK.WorldViewport";view.style=CS_OWNDC|CS_DBLCLKS;RegisterClassExW(&view);
  HWND main=CreateWindowExW(0,frame.lpszClassName,L"LINK Browser — Linked Interactive Network",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,1280,820,nullptr,nullptr,instance,this);
  if(!main)throw std::runtime_error("Native LINK window initialization failed");ShowWindow(main,show);UpdateWindow(main);SetFocus(address_);vrWanted_=initialVr;vrStartupPending_=initialVr&&!initialAddress.empty();
  if(!vrCheckPath.empty()){
    bool okay=false;std::string error;
    try{OpenXrSession probe;wglMakeCurrent(glDc_,glContext_);probe.initialize(glDc_,glContext_);vrRuntime_=probe.runtimeName();okay=true;probe.shutdown();}catch(const std::exception& e){error=e.what();}
    reportVr(vrCheckPath,okay,error,true);exitCode_=okay?0:2;DestroyWindow(main);return exitCode_;
  }
  if(!initialAddress.empty())request(initialAddress);else if(!vehicleSmokePath.empty())request("link://local/motor-lab");else if(!lightingSmokePath.empty())request("link://local/stone-sanctum");else if(!modelSmokePath.empty())request("link://local/moon-garden");else if(!particleSmokePath.empty())request("link://local/particle-life");else if(!afterlightSmokePath.empty())request("link://local/afterlight");else if(!gallerySmokePath.empty())request("link://local/heukryong");else if(!smokePath.empty())request("link://local/room-a");
  const auto dispatch=[&](MSG& message){
    if(message.message==WM_KEYDOWN&&shortcut(message.wParam,(GetKeyState(VK_CONTROL)&0x8000)!=0,(message.lParam&(1LL<<30))!=0))return;
    if(vrBrowserVisible()&&GetFocus()==viewport_&&(message.message==WM_KEYDOWN||message.message==WM_KEYUP||message.message==WM_CHAR)){TranslateMessage(&message);DispatchMessageW(&message);return;}
    if((message.message==WM_KEYDOWN||message.message==WM_KEYUP)&&GetFocus()==viewport_&&walking()&&movementKey(message.wParam)){TranslateMessage(&message);DispatchMessageW(&message);return;}
    if(!IsDialogMessageW(main,&message)){TranslateMessage(&message);DispatchMessageW(&message);}
  };
  MSG message{};
  for(;;){
    if(xr_&&xr_->running()){
      int processed=0;
      while(processed++<64&&PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){
        if(message.message==WM_QUIT)return static_cast<int>(message.wParam);dispatch(message);
      }
      if(IsWindow(main))this->frame();
    }else{
      const auto result=GetMessageW(&message,nullptr,0,0);if(result<=0)break;dispatch(message);
    }
  }
  return static_cast<int>(message.wParam);
}
#include "mouse_look_desktop.inc"
#include "mouse_look_smoke.inc"
#include "aim_desktop.inc"
#include "voice_desktop.inc"
#include "magic_desktop.inc"
#include "vehicle_desktop.inc"
#include "vr_browser_desktop.inc"
} // namespace
int runDesktop(int argc,wchar_t** argv){
  std::vector<wchar_t> module(32768);GetModuleFileNameW(nullptr,module.data(),static_cast<DWORD>(module.size()));std::filesystem::path root=std::filesystem::path(module.data()).parent_path()/L"worlds";
  for(int i=1;i<argc;++i)if(std::wstring(argv[i])==L"--worlds"&&i+1<argc)root=std::filesystem::absolute(argv[++i]);
  try{
    configureRemoteResourceCache(true);
    Desktop app(root);
    for(int i=1;i<argc;++i){
      std::wstring arg=argv[i];
      if(arg==L"--worlds"){++i;continue;}
      if(arg==L"--profile"&&i+1<argc){
        app.profile=utf8(argv[++i]);
        if(app.profile.empty()||app.profile.size()>64||app.profile.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_")!=std::string::npos)throw std::runtime_error("Invalid profile name");
      }
      else if(arg==L"--player-name"&&i+1<argc){app.playerName=utf8(argv[++i]);if(app.playerName.empty()||app.playerName.size()>48)throw std::runtime_error("Player name must be 1-48 UTF-8 bytes");}
      else if(arg==L"--profile-directory"&&i+1<argc)app.profileDirectory=std::filesystem::absolute(argv[++i]);
      else if(arg==L"--vr")app.initialVr=true;
      else if(arg==L"--vr-check"&&i+1<argc)app.vrCheckPath=argv[++i];
      else if(arg==L"--vr-browser-smoke"&&i+1<argc){app.vrBrowserSmokePath=argv[++i];app.initialVr=true;}
      else if(arg==L"--vr-smoke"&&i+1<argc){app.vrSmokePath=argv[++i];app.initialVr=true;}
      else if(arg==L"--vr-input-log"&&i+1<argc)app.vrInputLogPath=argv[++i];
      else if(arg==L"--vr-turn"&&i+1<argc){const std::wstring mode=argv[++i];if(mode==L"snap")app.vrOptions.turnMode=VrTurnMode::Snap;else if(mode==L"smooth")app.vrOptions.turnMode=VrTurnMode::Smooth;else throw std::runtime_error("--vr-turn must be snap or smooth");}
      else if((arg==L"--vr-snap-angle"||arg==L"--vr-turn-speed")&&i+1<argc){const auto text=utf8(argv[++i]);double number=0;const auto parsed=std::from_chars(text.data(),text.data()+text.size(),number);if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||!std::isfinite(number))throw std::runtime_error("VR option needs a finite number");if(arg==L"--vr-snap-angle"){if(number!=30&&number!=45&&number!=90)throw std::runtime_error("--vr-snap-angle must be 30, 45 or 90");app.vrOptions.snapDegrees=number;}else{if(number<=0||number>360)throw std::runtime_error("--vr-turn-speed must be greater than 0 and at most 360");app.vrOptions.smoothDegreesPerSecond=number;}}
      else if(arg==L"--open"&&i+1<argc)app.initialAddress=utf8(argv[++i]);
      else if(arg==L"--capture"&&i+1<argc)app.capturePath=argv[++i];
      else if(arg==L"--smoke-test"&&i+1<argc)app.smokePath=argv[++i];
      else if(arg==L"--gallery-smoke"&&i+1<argc)app.gallerySmokePath=argv[++i];
      else if(arg==L"--shell-smoke"&&i+1<argc)app.shellSmokePath=argv[++i];
      else if(arg==L"--mouse-look-smoke"&&i+1<argc)app.mouseLookSmokePath=argv[++i];
      else if(arg==L"--afterlight-smoke"&&i+1<argc)app.afterlightSmokePath=argv[++i];
      else if(arg==L"--particle-smoke"&&i+1<argc)app.particleSmokePath=argv[++i];
      else if(arg==L"--model-smoke"&&i+1<argc)app.modelSmokePath=argv[++i];
      else if(arg==L"--lighting-smoke"&&i+1<argc)app.lightingSmokePath=argv[++i];
      else if(arg==L"--npc-smoke"&&i+1<argc)app.npcSmokePath=argv[++i];
      else if(arg==L"--magic-smoke"&&i+1<argc)app.magicSmokePath=argv[++i];
      else if(arg==L"--vehicle-smoke"&&i+1<argc)app.vehicleSmokePath=argv[++i];
      else if(arg==L"--nexus-smoke"&&i+1<argc)app.nexusSmokePath=argv[++i];
      else if(arg==L"--connection-failure-smoke"&&i+1<argc){app.nexusSmokePath=argv[++i];app.expectConnectionFailure=true;app.initialAddress="link://local/nexus";}
      else if(arg==L"--help"){
        std::cout<<"LINK Browser — Linked Interactive Network\nEvery World. One Link.\n\nLINK [--worlds ABSOLUTE_DIRECTORY] [--open link://local/room-a] [--capture screenshot.bmp] [--smoke-test report.json] [--gallery-smoke report.json] [--shell-smoke report.json] [--mouse-look-smoke report.json] [--afterlight-smoke report.json] [--particle-smoke report.json] [--model-smoke report.json] [--lighting-smoke report.json] [--npc-smoke report.json --open link://IPv4:port/traveler-a] [--magic-smoke report.json --open link://IPv4:port/link-game] [--vehicle-smoke report.json] [--nexus-smoke report.json] [--connection-failure-smoke report.json --worlds MISSING_WORLD_FIXTURE]\n";
        std::cout<<"\nVR: --vr [--vr-turn snap|smooth] [--vr-snap-angle 30|45|90] [--vr-turn-speed DEGREES_PER_SECOND]\nDiagnostics: --vr-check report.json | --vr-smoke report.json | --vr-browser-smoke report.json | --vr-input-log input.log\nF8 toggles PC VR; F9 recenters.\n";
        return 0;
      }else{std::cerr<<"Unknown or incomplete argument: "<<utf8(arg)<<'\n';return 1;}
    }
    if(!app.magicSmokePath.empty()&&app.initialAddress.empty())throw std::runtime_error("--magic-smoke requires --open with a remote game world address");
    if(!app.npcSmokePath.empty()&&app.initialAddress.empty())throw std::runtime_error("--npc-smoke requires --open with a remote NPC world address");
    if(int(!app.vrCheckPath.empty())+int(!app.vrSmokePath.empty())+int(!app.vrBrowserSmokePath.empty())>1)throw std::runtime_error("Choose one OpenXR diagnostic mode");
    if(!app.vrBrowserSmokePath.empty()&&!app.initialAddress.empty())throw std::runtime_error("--vr-browser-smoke starts on Home; omit --open");
    return app.run(SW_SHOWNORMAL);
  }catch(const std::exception& error){std::cerr<<"LINK startup failed: "<<error.what()<<'\n';return 1;}
}
} // namespace linkworld

int wmain(int argc,wchar_t** argv){return linkworld::runDesktop(argc,argv);}
