// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "quest_renderer.hpp"
#include "link/model.hpp"
#include "link/frustum.hpp"
#include "link/particles.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace linkworld::quest {
namespace {
constexpr double pi=3.14159265358979323846;
constexpr double infinity=std::numeric_limits<double>::infinity();
Vec3 add(Vec3 a,Vec3 b){return {a[0]+b[0],a[1]+b[1],a[2]+b[2]};}
Vec3 sub(Vec3 a,Vec3 b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
Vec3 mul(Vec3 a,double s){return {a[0]*s,a[1]*s,a[2]*s};}
double dot(Vec3 a,Vec3 b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
Vec3 cross(Vec3 a,Vec3 b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
Vec3 unit(Vec3 a){const auto length=std::sqrt(dot(a,a));return length>1e-14?mul(a,1/length):Vec3{0,1,0};}
Matrix product(const Matrix& a,const Matrix& b){Matrix r;r.m.fill(0);for(int c=0;c<4;++c)for(int row=0;row<4;++row)for(int k=0;k<4;++k)r.m[c*4+row]+=a.m[k*4+row]*b.m[c*4+k];return r;}
Matrix localMatrix(const Transform& t){
  Matrix result;result.m[12]=t.position[0];result.m[13]=t.position[1];result.m[14]=t.position[2];
  for(int axis=0;axis<3;++axis){Matrix a;const auto c=std::cos(t.rotation[axis]*pi/180),s=std::sin(t.rotation[axis]*pi/180);
    if(axis==0){a.m[5]=c;a.m[6]=s;a.m[9]=-s;a.m[10]=c;}
    if(axis==1){a.m[0]=c;a.m[2]=-s;a.m[8]=s;a.m[10]=c;}
    if(axis==2){a.m[0]=c;a.m[1]=s;a.m[4]=-s;a.m[5]=c;}
    result=product(result,a);
  }
  Matrix scale;scale.m[0]=t.scale[0];scale.m[5]=t.scale[1];scale.m[10]=t.scale[2];return product(result,scale);
}
Matrix poseMatrix(const VrPose& pose){
  const auto right=vrRotate(pose.orientation,{1,0,0}),up=vrRotate(pose.orientation,{0,1,0}),backward=vrRotate(pose.orientation,{0,0,1});Matrix m;
  for(int i=0;i<3;++i){m.m[i]=right[i];m.m[4+i]=up[i];m.m[8+i]=backward[i];m.m[12+i]=pose.position[i];}return m;
}
bool inverse(const Matrix& a,Matrix& out){
  const auto& m=a.m;const auto det=m[0]*(m[5]*m[10]-m[9]*m[6])-m[4]*(m[1]*m[10]-m[9]*m[2])+m[8]*(m[1]*m[6]-m[5]*m[2]);if(!std::isfinite(det)||std::abs(det)<1e-12)return false;
  out.m[0]=(m[5]*m[10]-m[9]*m[6])/det;out.m[4]=(m[8]*m[6]-m[4]*m[10])/det;out.m[8]=(m[4]*m[9]-m[8]*m[5])/det;
  out.m[1]=(m[9]*m[2]-m[1]*m[10])/det;out.m[5]=(m[0]*m[10]-m[8]*m[2])/det;out.m[9]=(m[8]*m[1]-m[0]*m[9])/det;
  out.m[2]=(m[1]*m[6]-m[5]*m[2])/det;out.m[6]=(m[4]*m[2]-m[0]*m[6])/det;out.m[10]=(m[0]*m[5]-m[4]*m[1])/det;
  const auto p=mul(out.direction({m[12],m[13],m[14]}),-1);out.m[12]=p[0];out.m[13]=p[1];out.m[14]=p[2];return true;
}
std::vector<bool> visibility(const Runtime& runtime){std::vector<bool> visible(runtime.nodes().size());for(std::size_t i=0;i<visible.size();++i){const auto& node=runtime.nodes()[i];visible[i]=node.transform.visible&&(node.definition.parent==noParent||visible.at(node.definition.parent));}return visible;}
double intersect(const Geometry& g,Vec3 o,Vec3 d){
  if(g.type==Geometry::Type::Model){Geometry box;Vec3 center{};for(int i=0;i<3;++i){box.size[i]=std::max(.001,g.modelMax[i]-g.modelMin[i]);center[i]=(g.modelMax[i]+g.modelMin[i])/2;}return intersect(box,sub(o,center),d);}
  if(g.type==Geometry::Type::Frame){double best=infinity;Geometry box;box.size={g.size[0],g.border,g.depth};for(double sign:{-1.,1.})best=std::min(best,intersect(box,sub(o,{0,sign*(g.size[1]-g.border)/2,0}),d));box.size={g.border,g.size[1]-2*g.border,g.depth};for(double sign:{-1.,1.})best=std::min(best,intersect(box,sub(o,{sign*(g.size[0]-g.border)/2,0,0}),d));return best;}
  if(g.type==Geometry::Type::Sphere){const double a=dot(d,d),b=2*dot(o,d),c=dot(o,o)-g.radius*g.radius,disc=b*b-4*a*c;if(a<1e-20||disc<0)return infinity;const double n=(-b-std::sqrt(disc))/(2*a),f=(-b+std::sqrt(disc))/(2*a);return n>1e-6?n:f>1e-6?f:infinity;}
  if(g.type==Geometry::Type::Plane){if(std::abs(d[2])<1e-12)return infinity;const auto t=-o[2]/d[2];const auto p=add(o,mul(d,t));return t>1e-6&&std::abs(p[0])<=g.size[0]/2&&std::abs(p[1])<=g.size[1]/2?t:infinity;}
  if(g.type==Geometry::Type::Cylinder){double best=infinity;const auto half=g.height/2,k=(g.radiusTop-g.radius)/g.height,c=(g.radius+g.radiusTop)/2;const auto a=d[0]*d[0]+d[2]*d[2]-k*k*d[1]*d[1],b=2*(o[0]*d[0]+o[2]*d[2]-(k*o[1]+c)*k*d[1]),cc=o[0]*o[0]+o[2]*o[2]-(k*o[1]+c)*(k*o[1]+c);const auto side=[&](double t){const auto y=o[1]+t*d[1];if(t>1e-6&&y>=-half&&y<=half)best=std::min(best,t);};if(std::abs(a)<1e-12){if(std::abs(b)>1e-12)side(-cc/b);}else{const auto disc=b*b-4*a*cc;if(disc>=0){side((-b-std::sqrt(disc))/(2*a));side((-b+std::sqrt(disc))/(2*a));}}if(std::abs(d[1])>1e-12)for(int end=0;end<2;++end){const auto y=end?half:-half,r=end?g.radiusTop:g.radius,t=(y-o[1])/d[1];const auto p=add(o,mul(d,t));if(t>1e-6&&p[0]*p[0]+p[2]*p[2]<=r*r)best=std::min(best,t);}return best;}
  double near=0,far=infinity;for(int i=0;i<3;++i){const auto half=g.size[i]/2;if(std::abs(d[i])<1e-12){if(o[i]<-half||o[i]>half)return infinity;continue;}double a=(-half-o[i])/d[i],b=(half-o[i])/d[i];if(a>b)std::swap(a,b);near=std::max(near,a);far=std::min(far,b);if(near>far)return infinity;}return near>1e-6?near:far>1e-6?far:infinity;
}
std::array<float,4> rgba(const std::string& color,double alpha=1){unsigned rgb=0xc4d9d0;try{if(color.size()==7&&color[0]=='#')rgb=static_cast<unsigned>(std::stoul(color.substr(1),nullptr,16));}catch(...){}return {float((rgb>>16)&255)/255,float((rgb>>8)&255)/255,float(rgb&255)/255,float(std::clamp(alpha,0.,1.))};}
void glCheck(const char* operation){const auto error=glGetError();if(error!=GL_NO_ERROR)throw std::runtime_error(std::string("Quest GLES ")+operation+" error "+std::to_string(error));}
GLuint shader(GLenum type,const char* source){const auto value=glCreateShader(type);if(!value)throw std::runtime_error("Quest GLES shader allocation failed");glShaderSource(value,1,&source,nullptr);glCompileShader(value);GLint okay=0;glGetShaderiv(value,GL_COMPILE_STATUS,&okay);if(!okay){GLint size=0;glGetShaderiv(value,GL_INFO_LOG_LENGTH,&size);std::string log(std::max(1,size),'\0');glGetShaderInfoLog(value,static_cast<GLsizei>(log.size()),nullptr,log.data());glDeleteShader(value);throw std::runtime_error("Quest GLES shader compile: "+log);}return value;}
struct Vertex {float position[3],normal[3],uv[2],color[4];};
Vertex vertex(Vec3 p,Vec3 normal,std::array<double,2> uv={0,0},std::array<double,4> color={1,1,1,1}){return {{float(p[0]),float(p[1]),float(p[2])},{float(normal[0]),float(normal[1]),float(normal[2])},{float(uv[0]),float(uv[1])},{float(color[0]),float(color[1]),float(color[2]),float(color[3])}};}
void triangle(std::vector<Vertex>& out,Vec3 a,Vec3 b,Vec3 c,Vec3 normal){out.push_back(vertex(a,normal,{0,1}));out.push_back(vertex(b,normal,{1,1}));out.push_back(vertex(c,normal,{1,0}));}
void quad(std::vector<Vertex>& out,Vec3 a,Vec3 b,Vec3 c,Vec3 d,Vec3 normal){out.push_back(vertex(a,normal,{0,1}));out.push_back(vertex(b,normal,{1,1}));out.push_back(vertex(c,normal,{1,0}));out.push_back(vertex(a,normal,{0,1}));out.push_back(vertex(c,normal,{1,0}));out.push_back(vertex(d,normal,{0,0}));}
void box(std::vector<Vertex>& out,Vec3 size,Vec3 offset={0,0,0}){const auto x=size[0]/2,y=size[1]/2,z=size[2]/2;const auto p=[&](double a,double b,double c){return add(offset,{a,b,c});};quad(out,p(-x,-y,z),p(x,-y,z),p(x,y,z),p(-x,y,z),{0,0,1});quad(out,p(x,-y,-z),p(-x,-y,-z),p(-x,y,-z),p(x,y,-z),{0,0,-1});quad(out,p(x,-y,z),p(x,-y,-z),p(x,y,-z),p(x,y,z),{1,0,0});quad(out,p(-x,-y,-z),p(-x,-y,z),p(-x,y,z),p(-x,y,-z),{-1,0,0});quad(out,p(-x,y,z),p(x,y,z),p(x,y,-z),p(-x,y,-z),{0,1,0});quad(out,p(-x,-y,-z),p(x,-y,-z),p(x,-y,z),p(-x,-y,z),{0,-1,0});}
std::vector<Vertex> primitive(const Geometry& g){
  std::vector<Vertex> out;
  if(g.type==Geometry::Type::Plane){const auto x=g.size[0]/2,y=g.size[1]/2;quad(out,{-x,-y,0},{x,-y,0},{x,y,0},{-x,y,0},{0,0,1});}
  else if(g.type==Geometry::Type::Box)box(out,g.size);
  else if(g.type==Geometry::Type::Frame){for(double sign:{-1.,1.})box(out,{g.size[0],g.border,g.depth},{0,sign*(g.size[1]-g.border)/2,0});for(double sign:{-1.,1.})box(out,{g.border,g.size[1]-2*g.border,g.depth},{sign*(g.size[0]-g.border)/2,0,0});}
  else if(g.type==Geometry::Type::Sphere){constexpr int slices=20,stacks=12;const auto p=[&](double u,double v){return Vec3{std::cos(v)*std::cos(u),std::sin(v),std::cos(v)*std::sin(u)};};for(int j=0;j<stacks;++j)for(int i=0;i<slices;++i){const auto a=-pi/2+pi*j/stacks,b=-pi/2+pi*(j+1)/stacks,u=2*pi*i/slices,v=2*pi*(i+1)/slices;const std::array<Vec3,4> points{p(u,a),p(v,a),p(v,b),p(u,b)};for(int index:{0,1,2,0,2,3})out.push_back(vertex(mul(points[index],g.radius),points[index],{index==0||index==3?double(i)/slices:double(i+1)/slices,index<2?double(j)/stacks:double(j+1)/stacks}));}}
  else if(g.type==Geometry::Type::Cylinder){constexpr int slices=24;const auto h=g.height/2;for(int i=0;i<slices;++i){const auto a=2*pi*i/slices,b=2*pi*(i+1)/slices;const auto na=unit({std::cos(a),(g.radius-g.radiusTop)/g.height,std::sin(a)}),nb=unit({std::cos(b),(g.radius-g.radiusTop)/g.height,std::sin(b)});const std::array<Vec3,4> p{Vec3{g.radius*std::cos(a),-h,g.radius*std::sin(a)},Vec3{g.radiusTop*std::cos(a),h,g.radiusTop*std::sin(a)},Vec3{g.radiusTop*std::cos(b),h,g.radiusTop*std::sin(b)},Vec3{g.radius*std::cos(b),-h,g.radius*std::sin(b)}};for(int index:{0,1,2,0,2,3})out.push_back(vertex(p[index],index<2?na:nb));if(g.radius>0)triangle(out,{0,-h,0},p[0],p[3],{0,-1,0});if(g.radiusTop>0)triangle(out,{0,h,0},p[2],p[1],{0,1,0});}}
  return out;
}
std::string geometryKey(const Geometry& g){std::ostringstream out;out.precision(17);out<<int(g.type)<<':'<<g.size[0]<<':'<<g.size[1]<<':'<<g.size[2]<<':'<<g.radius<<':'<<g.radiusTop<<':'<<g.height<<':'<<g.border<<':'<<g.depth;return out.str();}
struct Mesh {
  GLuint vao=0,vbo=0;GLsizei count=0;std::size_t capacity=0;double animationTime=-std::numeric_limits<double>::max();std::string clip;bool loop=true;
  Mesh()=default;Mesh(const Mesh&)=delete;Mesh& operator=(const Mesh&)=delete;
  ~Mesh(){if(vbo)glDeleteBuffers(1,&vbo);if(vao)glDeleteVertexArrays(1,&vao);}
  void upload(const std::vector<Vertex>& vertices,bool dynamic=false){
    if(vertices.size()>static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()))throw std::runtime_error("Quest mesh exceeds GLES draw limit");
    if(!vao){glGenVertexArrays(1,&vao);glGenBuffers(1,&vbo);glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER,vbo);glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,position)));glEnableVertexAttribArray(1);glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,normal)));glEnableVertexAttribArray(2);glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,uv)));glEnableVertexAttribArray(3);glVertexAttribPointer(3,4,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,color)));}
    else {glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER,vbo);}
    const auto bytes=vertices.size()*sizeof(Vertex);if(bytes>capacity||!dynamic){glBufferData(GL_ARRAY_BUFFER,static_cast<GLsizeiptr>(bytes),vertices.data(),dynamic?GL_DYNAMIC_DRAW:GL_STATIC_DRAW);capacity=bytes;}else if(bytes)glBufferSubData(GL_ARRAY_BUFFER,0,static_cast<GLsizeiptr>(bytes),vertices.data());count=static_cast<GLsizei>(vertices.size());glBindVertexArray(0);
  }
};
const char* vertexSource=R"GLSL(#version 300 es
precision highp float;
layout(location=0) in vec3 aPosition;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUv;
layout(location=3) in vec4 aColor;
uniform mat4 uModel;
uniform mat4 uViewProjection;
out vec3 vNormal;
out vec3 vWorld;
out vec2 vUv;
out vec4 vColor;
void main(){vec4 world=uModel*vec4(aPosition,1.0);vWorld=world.xyz;vNormal=transpose(inverse(mat3(uModel)))*aNormal;vUv=aUv;vColor=aColor;gl_Position=uViewProjection*world;}
)GLSL";
const char* fragmentSource=R"GLSL(#version 300 es
precision mediump float;
in vec3 vNormal;
in vec3 vWorld;
in vec2 vUv;
in vec4 vColor;
uniform vec4 uColor;
uniform sampler2D uTexture;
uniform bool uTextured;
uniform bool uUnlit;
uniform float uEmission;
uniform vec3 uSunDirection;
uniform vec3 uEye;
uniform bool uFog;
uniform vec3 uFogColor;
uniform vec2 uFogRange;
out vec4 fragColor;
void main(){vec4 color=uColor*vColor;if(uTextured){vec4 sampled=texture(uTexture,vUv);sampled.rgb/=max(sampled.a,0.001);color*=sampled;}if(color.a<0.01)discard;vec3 n=normalize(vNormal);if(!gl_FrontFacing)n=-n;float sun=max(dot(n,normalize(uSunDirection)),0.0);float light=uUnlit?1.0:(0.40+0.60*sun);vec3 rgb=color.rgb*(light+min(uEmission,4.0)*0.25);if(uFog){float f=clamp((distance(vWorld,uEye)-uFogRange.x)/max(0.01,uFogRange.y-uFogRange.x),0.0,1.0);rgb=mix(rgb,uFogColor,f);}fragColor=vec4(clamp(rgb,0.0,1.0),color.a);}
)GLSL";
} // namespace

Vec3 Matrix::point(Vec3 p)const{return {m[0]*p[0]+m[4]*p[1]+m[8]*p[2]+m[12],m[1]*p[0]+m[5]*p[1]+m[9]*p[2]+m[13],m[2]*p[0]+m[6]*p[1]+m[10]*p[2]+m[14]};}
Vec3 Matrix::direction(Vec3 p)const{return {m[0]*p[0]+m[4]*p[1]+m[8]*p[2],m[1]*p[0]+m[5]*p[1]+m[9]*p[2],m[2]*p[0]+m[6]*p[1]+m[10]*p[2]};}
std::vector<Matrix> sceneMatrices(const Runtime& runtime){std::vector<Matrix> out(runtime.nodes().size());for(std::size_t i=0;i<out.size();++i){const auto& n=runtime.nodes()[i];const auto local=localMatrix(n.transform);out[i]=n.definition.parent==noParent?local:product(out.at(n.definition.parent),local);}return out;}
std::string raycast(const Runtime& runtime,const VrRay& ray,double* hitDistance){
  double closest=infinity;std::string hit;const auto matrices=sceneMatrices(runtime);const auto visible=visibility(runtime);const auto direction=unit(ray.direction);
  if(!std::isfinite(dot(ray.direction,ray.direction))||dot(ray.direction,ray.direction)<1e-16){if(hitDistance)*hitDistance=infinity;return {};}
  for(std::size_t i=0;i<runtime.nodes().size();++i){const auto& node=runtime.nodes()[i];if(node.definition.kind!=Kind::Element||!visible[i]||runtime.material(i).opacity<=0)continue;bool enabled=true;for(auto a=i;a!=noParent;a=runtime.nodes()[a].definition.parent)if(!runtime.nodes()[a].definition.raycast){enabled=false;break;}if(!enabled)continue;Matrix inv;if(!inverse(matrices[i],inv))continue;const auto origin=inv.point(ray.origin),localDirection=inv.direction(direction);double distance=infinity;
    if(node.definition.geometry.type==Geometry::Type::Particles){if(const auto* particles=runtime.particleEngine())for(const auto& [id,particle]:particles->live(i)){(void)id;Geometry sphere;sphere.type=Geometry::Type::Sphere;sphere.radius=particle.radius;distance=std::min(distance,intersect(sphere,sub(origin,particle.position),localDirection));}}
    else distance=intersect(node.definition.geometry,origin,localDirection);
    if(distance<closest){closest=distance;hit=node.definition.id;}
  }
  if(hitDistance)*hitDistance=closest;return hit;
}

struct Renderer::Impl {
  GLuint program=0;GLint model=-1,viewProjection=-1,color=-1,textured=-1,unlit=-1,emission=-1,sun=-1,eyeUniform=-1,fog=-1,fogColor=-1,fogRange=-1;
  std::size_t colorDrawCalls=0,frustumCulledModels=0;
  Matrix camera;VrPose eye;double pixelScale=1;std::map<std::string,std::unique_ptr<Mesh>> meshes;std::map<std::string,GLuint> textures;std::unique_ptr<Mesh> particleMesh,aimMesh;std::vector<Vertex> aimVertices;
  ~Impl(){meshes.clear();particleMesh.reset();aimMesh.reset();if(program)glDeleteProgram(program);}
  Mesh& geometry(const Geometry& g){const auto key="primitive:"+geometryKey(g);auto found=meshes.find(key);if(found!=meshes.end())return *found->second;auto mesh=std::make_unique<Mesh>();mesh->upload(primitive(g));auto* out=mesh.get();meshes.emplace(key,std::move(mesh));return *out;}
  bool draw(Mesh& mesh,const Matrix& matrix,std::array<float,4> rgbaValue,bool isUnlit=false,double glow=0,GLuint texture=0){
    Matrix inv;if(!inverse(matrix,inv)||!mesh.count)return false;std::array<float,16> values{};std::transform(matrix.m.begin(),matrix.m.end(),values.begin(),[](double n){return float(n);});glUseProgram(program);glUniformMatrix4fv(model,1,GL_FALSE,values.data());glUniform4fv(color,1,rgbaValue.data());glUniform1i(textured,texture?1:0);glUniform1i(unlit,isUnlit?1:0);glUniform1f(emission,float(glow));glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,texture);glBindVertexArray(mesh.vao);glDrawArrays(GL_TRIANGLES,0,mesh.count);glBindVertexArray(0);return true;
  }
  void particles(const Runtime& runtime,std::size_t nodeIndex,const Matrix& matrix,const Material& material){
    const auto* engine=runtime.particleEngine();if(!engine)return;const auto& live=engine->live(nodeIndex);if(live.empty())return;Matrix inv;if(!inverse(matrix,inv))return;const auto right=unit(inv.direction(vrRotate(eye.orientation,{1,0,0}))),up=unit(inv.direction(vrRotate(eye.orientation,{0,1,0})));const auto normal=unit(cross(right,up));std::vector<Vertex> vertices;vertices.reserve(live.size()*18);constexpr int slices=6;
    for(const auto& [id,p]:live){(void)id;if(p.radius<.001||p.position[1]<-500)continue;const auto tint=rgba(p.color);const std::array<double,4> particleColor{tint[0],tint[1],tint[2],1};for(int slice=0;slice<slices;++slice){const auto a=2*pi*slice/slices,b=2*pi*(slice+1)/slices;const auto first=add(p.position,add(mul(right,std::cos(a)*p.radius),mul(up,std::sin(a)*p.radius))),second=add(p.position,add(mul(right,std::cos(b)*p.radius),mul(up,std::sin(b)*p.radius)));vertices.push_back(vertex(p.position,normal,{.5,.5},particleColor));vertices.push_back(vertex(first,normal,{0,0},particleColor));vertices.push_back(vertex(second,normal,{1,0},particleColor));}}
    if(!particleMesh)particleMesh=std::make_unique<Mesh>();particleMesh->upload(vertices,true);glDepthMask(GL_FALSE);draw(*particleMesh,matrix,{1,1,1,float(material.opacity)},true,material.emission);glDepthMask(GL_TRUE);
  }
  void modelGeometry(const RuntimeNode& node,const World& world,const Matrix& matrix,const Material& style){
    const auto found=world.models.find(node.definition.geometry.model);if(found==world.models.end()||!found->second)return;const auto& asset=*found->second;const bool animated=!node.animation.clip.empty();
    // Animated/skinned GLB bind-pose bounds do not constrain the next pose.
    if(asset.animations.empty()&&asset.skins.empty()&&!aabbIntersectsFrustum(asset.minimum,asset.maximum,product(camera,matrix).m)){++frustumCulledModels;return;}
    ModelFrame frame;bool evaluated=false;
    for(std::size_t ni=0;ni<asset.nodes.size();++ni){const auto& assetNode=asset.nodes[ni];if(ni>=asset.sceneActive.size()||!asset.sceneActive[ni]||assetNode.mesh<0)continue;const auto& primitives=asset.meshes.at(static_cast<std::size_t>(assetNode.mesh)).primitives;
      for(std::size_t piIndex=0;piIndex<primitives.size();++piIndex){const auto& source=primitives[piIndex];const auto key="model:"+node.definition.id+":"+std::to_string(ni)+":"+std::to_string(piIndex);auto& mesh=meshes[key];if(!mesh)mesh=std::make_unique<Mesh>();
        if(!mesh->vao||mesh->clip!=node.animation.clip||mesh->loop!=node.animation.loop||(animated&&mesh->animationTime!=node.animation.time)){if(!evaluated){frame=evaluateModel(asset,node.animation.clip,node.animation.time,node.animation.loop);evaluated=true;}const auto deformed=deformModelPrimitive(asset,frame,ni,source);std::vector<Vertex> vertices;vertices.reserve(source.indices.size());for(const auto index:source.indices){const auto& v=deformed.at(index);vertices.push_back(vertex(v.position,v.normal,v.uv,v.color));}mesh->upload(vertices,animated);mesh->animationTime=node.animation.time;mesh->clip=node.animation.clip;mesh->loop=node.animation.loop;}
        auto tint=rgba(style.color,style.opacity);bool isUnlit=style.shading=="unlit";double glow=style.emission;
        if(source.material>=0){const auto& m=asset.materials.at(static_cast<std::size_t>(source.material));for(int c=0;c<4;++c)tint[c]*=float(m.baseColor[c]);isUnlit=isUnlit||m.unlit;glow+=std::max({m.emissive[0],m.emissive[1],m.emissive[2]});}
        if(tint[3]<.001f)continue;if(tint[3]<.99f)glDepthMask(GL_FALSE);if(draw(*mesh,matrix,tint,isUnlit,glow))++colorDrawCalls;glDepthMask(GL_TRUE);
      }
    }
  }
};
Renderer::Renderer():impl_(std::make_unique<Impl>()){}
Renderer::~Renderer()=default;
void Renderer::shutdown() noexcept {impl_.reset();}
void Renderer::initialize(){
  auto& p=*impl_;if(p.program)return;const auto vs=shader(GL_VERTEX_SHADER,vertexSource);GLuint fs=0;try{fs=shader(GL_FRAGMENT_SHADER,fragmentSource);p.program=glCreateProgram();glAttachShader(p.program,vs);glAttachShader(p.program,fs);glLinkProgram(p.program);GLint okay=0;glGetProgramiv(p.program,GL_LINK_STATUS,&okay);if(!okay){GLint size=0;glGetProgramiv(p.program,GL_INFO_LOG_LENGTH,&size);std::string message(std::max(1,size),'\0');glGetProgramInfoLog(p.program,static_cast<GLsizei>(message.size()),nullptr,message.data());throw std::runtime_error("Quest GLES program link: "+message);}}catch(...){glDeleteShader(vs);if(fs)glDeleteShader(fs);if(p.program)glDeleteProgram(p.program);p.program=0;throw;}glDeleteShader(vs);glDeleteShader(fs);
  p.model=glGetUniformLocation(p.program,"uModel");p.viewProjection=glGetUniformLocation(p.program,"uViewProjection");p.color=glGetUniformLocation(p.program,"uColor");p.textured=glGetUniformLocation(p.program,"uTextured");p.unlit=glGetUniformLocation(p.program,"uUnlit");p.emission=glGetUniformLocation(p.program,"uEmission");p.sun=glGetUniformLocation(p.program,"uSunDirection");p.eyeUniform=glGetUniformLocation(p.program,"uEye");p.fog=glGetUniformLocation(p.program,"uFog");p.fogColor=glGetUniformLocation(p.program,"uFogColor");p.fogRange=glGetUniformLocation(p.program,"uFogRange");glUseProgram(p.program);glUniform1i(glGetUniformLocation(p.program,"uTexture"),0);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDisable(GL_CULL_FACE);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glCheck("initialize");
}
void Renderer::clearWorld(){impl_->textures.clear();impl_->meshes.clear();impl_->particleMesh.reset();impl_->aimMesh.reset();impl_->aimVertices.clear();impl_->colorDrawCalls=impl_->frustumCulledModels=0;}
void Renderer::begin(const VrPose& eye,const std::array<float,16>& projection,int width,int height,const std::string& background){
  auto& p=*impl_;if(!p.program)throw std::runtime_error("Quest renderer must be initialized before drawing");p.eye=eye;p.pixelScale=std::max(1.,std::abs(double(projection[5]))*std::max(1,height)*.5);Matrix projectionMatrix;std::transform(projection.begin(),projection.end(),projectionMatrix.m.begin(),[](float n){return double(n);});Matrix view;view.m=vrViewMatrix(eye).m;p.camera=product(projectionMatrix,view);std::array<float,16> values{};std::transform(p.camera.m.begin(),p.camera.m.end(),values.begin(),[](double n){return float(n);});const auto color=rgba(background);glViewport(0,0,width,height);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_TRUE);glDisable(GL_CULL_FACE);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glClearColor(color[0],color[1],color[2],1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);glUseProgram(p.program);glUniformMatrix4fv(p.viewProjection,1,GL_FALSE,values.data());glUniform3f(p.sun,-.55f,.78f,.30f);glUniform3f(p.eyeUniform,float(eye.position[0]),float(eye.position[1]),float(eye.position[2]));glUniform1i(p.fog,0);
}
void Renderer::world(Runtime& runtime){
  auto& p=*impl_;const auto matrices=sceneMatrices(runtime);const auto visible=visibility(runtime);const auto& world=runtime.world();
  if(world.lighting){const auto& d=world.lighting->sunDirection;glUseProgram(p.program);glUniform3f(p.sun,float(d[0]),float(d[1]),float(d[2]));}
  if(world.fog){const auto color=rgba(world.fog->color);glUseProgram(p.program);glUniform1i(p.fog,1);glUniform3f(p.fogColor,color[0],color[1],color[2]);glUniform2f(p.fogRange,float(world.fog->start),float(world.fog->end));}
  // Draw opaque geometry first; order translucent elements back-to-front.
  std::vector<std::size_t> order;std::vector<Material> materials(runtime.nodes().size());std::vector<double> distances(runtime.nodes().size());order.reserve(runtime.nodes().size());for(std::size_t i=0;i<runtime.nodes().size();++i)if(visible[i]&&runtime.nodes()[i].definition.kind==Kind::Element){order.push_back(i);materials[i]=runtime.material(i);const auto offset=sub(matrices[i].point({0,0,0}),p.eye.position);distances[i]=dot(offset,offset);}
  std::stable_sort(order.begin(),order.end(),[&](std::size_t a,std::size_t b){const bool ta=materials[a].opacity<.99||runtime.nodes()[a].definition.geometry.type==Geometry::Type::Particles,tb=materials[b].opacity<.99||runtime.nodes()[b].definition.geometry.type==Geometry::Type::Particles;if(ta!=tb)return !ta;return ta&&distances[a]>distances[b];});
  for(const auto index:order){const auto& node=runtime.nodes()[index];const auto& material=materials[index];if(material.opacity<=0)continue;const auto& g=node.definition.geometry;
    if(g.type==Geometry::Type::Particles){p.particles(runtime,index,matrices[index],material);continue;}
    if(g.type==Geometry::Type::Model){p.modelGeometry(node,world,matrices[index],material);continue;}
    const auto texture=p.textures.find(node.definition.id);const GLuint textureId=texture==p.textures.end()?0:texture->second;
    if((!node.definition.text.empty()||!node.definition.image.empty())&&!textureId)continue;
    if(textureId||material.opacity<.99)glDepthMask(GL_FALSE);p.draw(p.geometry(g),matrices[index],textureId?std::array<float,4>{1,1,1,float(material.opacity)}:rgba(material.color,material.opacity),textureId||material.shading=="unlit",material.emission,textureId);glDepthMask(GL_TRUE);
  }
  glUniform1i(p.fog,0);
}
ModelDrawStats Renderer::modelStats() const noexcept{return {impl_->colorDrawCalls,impl_->frustumCulledModels};}
void Renderer::panel(GLuint texture,const VrPose& pose,double width,double height){if(!texture||width<=0||height<=0)return;Geometry g;g.type=Geometry::Type::Plane;g.size={width,height,0};glUseProgram(impl_->program);glUniform1i(impl_->fog,0);const bool depth=glIsEnabled(GL_DEPTH_TEST);glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);impl_->draw(impl_->geometry(g),poseMatrix(pose),{1,1,1,1},true,0,texture);glDepthMask(GL_TRUE);if(depth)glEnable(GL_DEPTH_TEST);}
void Renderer::ray(const VrRay& ray,double length,bool active){if(!active||length<=0||!std::isfinite(length))return;const auto d=unit(ray.direction);auto right=cross(d,{0,1,0});if(dot(right,right)<1e-8)right={1,0,0};right=unit(right);const auto backward=cross(right,d);Matrix matrix;const auto center=add(ray.origin,mul(d,length/2));for(int i=0;i<3;++i){matrix.m[i]=right[i];matrix.m[4+i]=d[i]*length;matrix.m[8+i]=backward[i];matrix.m[12+i]=center[i];}Geometry g;g.type=Geometry::Type::Cylinder;g.height=1;g.radius=g.radiusTop=.004;glUseProgram(impl_->program);glUniform1i(impl_->fog,0);impl_->draw(impl_->geometry(g),matrix,{.42f,.95f,1.f,.85f},true,.5);}
void Renderer::aim(const SpellAim& sight){
  if(!impl_||!impl_->program||!sight.valid)return;
  const auto finite=[](const Vec3& v){return std::all_of(v.begin(),v.end(),[](double n){return std::isfinite(n)&&std::abs(n)<1e6;});};
  if(!finite(sight.pointerOrigin)||!finite(sight.point)||!finite(impl_->eye.position)||!std::isfinite(sight.range)||sight.range<=0||sight.range>1000)return;
  const auto toward=sub(sight.point,impl_->eye.position);const auto distance=std::sqrt(dot(toward,toward));
  if(!std::isfinite(distance)||distance<.06||dot(toward,vrRotate(impl_->eye.orientation,{0,0,-1}))<.055)return;
  const auto beam=sub(sight.point,sight.pointerOrigin);const auto length=std::sqrt(dot(beam,beam));if(!std::isfinite(length)||length<1e-5||length>1000)return;
  // Fixed bounded geometry: one thin ribbon, a ring, and a small central disc.
  // A pixel-size floor keeps the same target readable on small mirrored windows.
  const double radius=std::clamp(std::max(distance*.004,distance*2.5/impl_->pixelScale),.008,.15);
  const auto right=vrRotate(impl_->eye.orientation,{1,0,0}),up=vrRotate(impl_->eye.orientation,{0,1,0});
  const auto normal=unit(mul(toward,-1));const auto center=add(sight.point,mul(normal,std::min(.015,radius*.2)));
  auto ribbonRight=cross(unit(beam),normal);if(dot(ribbonRight,ribbonRight)<1e-8)ribbonRight=right;ribbonRight=unit(ribbonRight);
  auto& vertices=impl_->aimVertices;vertices.clear();vertices.reserve(222);
  const auto color=rgba(sight.color);const std::array<double,4> beamStart{color[0],color[1],color[2],.16},beamEnd{color[0],color[1],color[2],.54},ringColor{color[0],color[1],color[2],.94},dotColor{1,1,1,.98};
  const auto a=add(sight.pointerOrigin,mul(ribbonRight,.002)),b=sub(sight.pointerOrigin,mul(ribbonRight,.002));
  const auto c=sub(center,mul(ribbonRight,.001)),d=add(center,mul(ribbonRight,.001));
  vertices.push_back(vertex(a,normal,{0,0},beamStart));vertices.push_back(vertex(b,normal,{0,0},beamStart));vertices.push_back(vertex(c,normal,{0,0},beamEnd));
  vertices.push_back(vertex(a,normal,{0,0},beamStart));vertices.push_back(vertex(c,normal,{0,0},beamEnd));vertices.push_back(vertex(d,normal,{0,0},beamEnd));
  const auto onCircle=[&](double angle,double size){return add(center,add(mul(right,std::cos(angle)*size),mul(up,std::sin(angle)*size)));};
  constexpr int segments=24;
  for(int i=0;i<segments;++i){const double start=2*pi*i/segments,end=2*pi*(i+1)/segments;
    const auto outerA=onCircle(start,radius),outerB=onCircle(end,radius),innerA=onCircle(start,radius*.78),innerB=onCircle(end,radius*.78);
    for(const auto& point:{outerA,innerA,innerB,outerA,innerB,outerB})vertices.push_back(vertex(point,normal,{0,0},ringColor));
    vertices.push_back(vertex(center,normal,{0,0},dotColor));vertices.push_back(vertex(onCircle(start,radius*.35),normal,{0,0},dotColor));vertices.push_back(vertex(onCircle(end,radius*.35),normal,{0,0},dotColor));
  }
  // Aim is an overlay within the world, not through walls. Restore every GL
  // binding/state touched here so another pass can keep its own blend/depth setup.
  struct Restore {
    GLint program=0,vao=0,buffer=0,active=0,texture=0,depthFunc=0,sourceRgb=0,destRgb=0,sourceAlpha=0,destAlpha=0,fogValue=0;
    GLboolean depth=GL_FALSE,blend=GL_FALSE,cull=GL_FALSE,write=GL_FALSE;GLuint aimProgram;GLint fog;
    Restore(GLuint p,GLint f):aimProgram(p),fog(f){
      glGetIntegerv(GL_CURRENT_PROGRAM,&program);glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&buffer);glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
      glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);glActiveTexture(static_cast<GLenum>(active));
      depth=glIsEnabled(GL_DEPTH_TEST);blend=glIsEnabled(GL_BLEND);cull=glIsEnabled(GL_CULL_FACE);glGetBooleanv(GL_DEPTH_WRITEMASK,&write);glGetIntegerv(GL_DEPTH_FUNC,&depthFunc);
      glGetIntegerv(GL_BLEND_SRC_RGB,&sourceRgb);glGetIntegerv(GL_BLEND_DST_RGB,&destRgb);glGetIntegerv(GL_BLEND_SRC_ALPHA,&sourceAlpha);glGetIntegerv(GL_BLEND_DST_ALPHA,&destAlpha);glGetUniformiv(aimProgram,fog,&fogValue);
    }
    ~Restore(){
      glUseProgram(aimProgram);glUniform1i(fog,fogValue);glBindVertexArray(static_cast<GLuint>(vao));glBindBuffer(GL_ARRAY_BUFFER,static_cast<GLuint>(buffer));
      glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,static_cast<GLuint>(texture));glActiveTexture(static_cast<GLenum>(active));
      glDepthFunc(static_cast<GLenum>(depthFunc));glDepthMask(write);if(depth)glEnable(GL_DEPTH_TEST);else glDisable(GL_DEPTH_TEST);if(blend)glEnable(GL_BLEND);else glDisable(GL_BLEND);if(cull)glEnable(GL_CULL_FACE);else glDisable(GL_CULL_FACE);
      glBlendFuncSeparate(static_cast<GLenum>(sourceRgb),static_cast<GLenum>(destRgb),static_cast<GLenum>(sourceAlpha),static_cast<GLenum>(destAlpha));glUseProgram(static_cast<GLuint>(program));
    }
  } restore(impl_->program,impl_->fog);
  glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_FALSE);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDisable(GL_CULL_FACE);glUseProgram(impl_->program);glUniform1i(impl_->fog,0);
  if(!impl_->aimMesh)impl_->aimMesh=std::make_unique<Mesh>();impl_->aimMesh->upload(vertices,true);impl_->draw(*impl_->aimMesh,Matrix{},{1,1,1,1},true,.25);
}
GLuint Renderer::uploadRgba(int width,int height,const void* pixels){if(width<=0||height<=0||width>4096||height>4096||!pixels)throw std::runtime_error("Quest texture requires bounded non-empty RGBA pixels");GLuint value=0;glGenTextures(1,&value);glBindTexture(GL_TEXTURE_2D,value);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);const auto error=glGetError();if(error!=GL_NO_ERROR){glDeleteTextures(1,&value);throw std::runtime_error("Quest GLES texture upload failed "+std::to_string(error));}return value;}
void Renderer::releaseTexture(GLuint texture){if(!texture)return;for(auto at=impl_->textures.begin();at!=impl_->textures.end();)if(at->second==texture)at=impl_->textures.erase(at);else ++at;glDeleteTextures(1,&texture);}
void Renderer::setNodeTexture(const std::string& id,GLuint texture){if(texture)impl_->textures[id]=texture;else impl_->textures.erase(id);}
} // namespace linkworld::quest
