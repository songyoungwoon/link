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
#include "link/vr_browser_renderer.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace linkworld {
namespace {
constexpr int textureWidth=1536,textureHeight=1024;
constexpr GLenum currentProgram=0x8B8D,activeTexture=0x84E0,texture0=0x84C0;
constexpr GLenum maximumTextureUnits=0x84E2,texture3d=0x806F,textureCube=0x8513;
constexpr GLenum pixelUnpackBuffer=0x88EC,pixelUnpackBufferBinding=0x88EF;
constexpr GLenum bgra=0x80E1,clampToEdge=0x812F,functionAdd=0x8006;
using UseProgram=void(APIENTRY*)(GLuint);
using ActiveTexture=void(APIENTRY*)(GLenum);
using BindBuffer=void(APIENTRY*)(GLenum,GLuint);
using BlendEquation=void(APIENTRY*)(GLenum);
template<class T> T optionalFunction(const char* name) noexcept {
  const auto value=wglGetProcAddress(name);
  if(!value||value==reinterpret_cast<PROC>(1)||value==reinterpret_cast<PROC>(2)||
     value==reinterpret_cast<PROC>(3)||value==reinterpret_cast<PROC>(-1))return nullptr;
  return reinterpret_cast<T>(value);
}
// Attribute stacks preserve fixed-function state but not GLSL programs, matrix
// contents or the active texture selector. Those have explicit matching scopes.
class DrawState {
public:
  DrawState():use_(optionalFunction<UseProgram>("glUseProgram")),active_(optionalFunction<ActiveTexture>("glActiveTexture")),equation_(optionalFunction<BlendEquation>("glBlendEquation")){
    glGetIntegerv(GL_MATRIX_MODE,&mode_);
    if(use_)glGetIntegerv(currentProgram,&program_);
    if(active_)glGetIntegerv(activeTexture,&unit_);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glMatrixMode(GL_PROJECTION);glPushMatrix();
    glMatrixMode(GL_MODELVIEW);glPushMatrix();
    if(use_)use_(0);
    GLint units=1;if(active_)glGetIntegerv(maximumTextureUnits,&units);units=std::clamp(units,1,32);
    for(GLint i=0;i<units;++i){
      if(active_)active_(texture0+static_cast<GLenum>(i));
      glDisable(GL_TEXTURE_1D);glDisable(GL_TEXTURE_2D);
      if(active_){glDisable(texture3d);glDisable(textureCube);}
    }
    if(active_)active_(texture0);
    glMatrixMode(GL_TEXTURE);glPushMatrix();glLoadIdentity();
    glDisable(GL_LIGHTING);glDisable(GL_COLOR_MATERIAL);glDisable(GL_FOG);
    glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_STENCIL_TEST);
    glDisable(GL_ALPHA_TEST);glDisable(GL_SCISSOR_TEST);glDisable(GL_POLYGON_OFFSET_FILL);
    for(unsigned i=0;i<6;++i)glDisable(GL_CLIP_PLANE0+i);
    glEnable(GL_CULL_FACE);glCullFace(GL_BACK);glFrontFace(GL_CCW);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    glShadeModel(GL_SMOOTH);if(equation_)equation_(functionAdd);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
  }
  ~DrawState(){
    if(active_)active_(texture0);glMatrixMode(GL_TEXTURE);glPopMatrix();
    glMatrixMode(GL_MODELVIEW);glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();
    glPopAttrib();if(use_)use_(static_cast<GLuint>(program_));
    if(active_)active_(static_cast<GLenum>(unit_));glMatrixMode(static_cast<GLenum>(mode_));
  }
private:
  UseProgram use_;ActiveTexture active_;BlendEquation equation_;GLint mode_=GL_MODELVIEW,program_=0,unit_=texture0;
};
class UploadState {
public:
  UploadState():active_(optionalFunction<ActiveTexture>("glActiveTexture")),bind_(optionalFunction<BindBuffer>("glBindBuffer")){
    if(active_)glGetIntegerv(activeTexture,&unit_);glPushAttrib(GL_TEXTURE_BIT|GL_ENABLE_BIT|GL_PIXEL_MODE_BIT);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    if(active_)active_(texture0);
    if(bind_){glGetIntegerv(pixelUnpackBufferBinding,&unpack_);bind_(pixelUnpackBuffer,0);}
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
    glPixelTransferi(GL_MAP_COLOR,GL_FALSE);
    glPixelTransferf(GL_RED_SCALE,1);glPixelTransferf(GL_GREEN_SCALE,1);glPixelTransferf(GL_BLUE_SCALE,1);glPixelTransferf(GL_ALPHA_SCALE,1);
    glPixelTransferf(GL_RED_BIAS,0);glPixelTransferf(GL_GREEN_BIAS,0);glPixelTransferf(GL_BLUE_BIAS,0);glPixelTransferf(GL_ALPHA_BIAS,0);
  }
  ~UploadState(){
    if(bind_)bind_(pixelUnpackBuffer,static_cast<GLuint>(unpack_));
    glPopClientAttrib();glPopAttrib();if(active_)active_(static_cast<GLenum>(unit_));
  }
private:ActiveTexture active_;BindBuffer bind_;GLint unit_=texture0,unpack_=0;
};
std::wstring wide(const std::string& input){
  if(input.empty())return {};
  if(input.size()>static_cast<std::size_t>(std::numeric_limits<int>::max()))return L"Text is too long";
  const int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,input.data(),static_cast<int>(input.size()),nullptr,0);
  if(!length)return L"Invalid UTF-8 text";
  std::wstring result(static_cast<std::size_t>(length),L'\0');
  MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,input.data(),static_cast<int>(input.size()),result.data(),length);return result;
}
RECT pixelRect(const VrBrowserRect& rect){return {static_cast<LONG>(std::lround(rect.x*textureWidth)),static_cast<LONG>(std::lround(rect.y*textureHeight)),
  static_cast<LONG>(std::lround((rect.x+rect.width)*textureWidth)),static_cast<LONG>(std::lround((rect.y+rect.height)*textureHeight))};}
class Raster {
public:
  Raster(){
    dc_=CreateCompatibleDC(nullptr);if(!dc_)throw std::runtime_error("Could not create VR browser drawing context");
    BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=textureWidth;
    info.bmiHeader.biHeight=-textureHeight;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    bitmap_=CreateDIBSection(dc_,&info,DIB_RGB_COLORS,&pixels_,nullptr,0);
    if(!bitmap_||!pixels_){DeleteDC(dc_);dc_=nullptr;throw std::runtime_error("Could not create VR browser panel pixels");}
    oldBitmap_=SelectObject(dc_,bitmap_);oldFont_=GetCurrentObject(dc_,OBJ_FONT);SetBkMode(dc_,TRANSPARENT);
    fill({0,0,textureWidth,textureHeight},RGB(251,253,253));
  }
  ~Raster(){
    if(dc_){SelectObject(dc_,oldFont_);SelectObject(dc_,oldBitmap_);}
    for(const auto& entry:fonts_)DeleteObject(entry.second);
    if(bitmap_)DeleteObject(bitmap_);if(dc_)DeleteDC(dc_);
  }
  Raster(const Raster&)=delete;Raster& operator=(const Raster&)=delete;
  void fill(RECT rect,COLORREF color){HBRUSH brush=CreateSolidBrush(color);FillRect(dc_,&rect,brush);DeleteObject(brush);}
  void round(RECT rect,COLORREF color,int radius,COLORREF border){
    auto brush=CreateSolidBrush(color);auto pen=CreatePen(PS_SOLID,2,border);
    const auto oldBrush=SelectObject(dc_,brush),oldPen=SelectObject(dc_,pen);
    RoundRect(dc_,rect.left,rect.top,rect.right,rect.bottom,radius,radius);
    SelectObject(dc_,oldBrush);SelectObject(dc_,oldPen);DeleteObject(brush);DeleteObject(pen);
  }
  void line(std::initializer_list<POINT> points,COLORREF color,int width=3){
    const auto pen=CreatePen(PS_SOLID,width,color);const auto old=SelectObject(dc_,pen);bool initial=true;
    for(const auto point:points){if(initial){MoveToEx(dc_,point.x,point.y,nullptr);initial=false;}else LineTo(dc_,point.x,point.y);}
    SelectObject(dc_,old);DeleteObject(pen);
  }
  void ellipse(RECT rect,COLORREF fillColor,COLORREF strokeColor,int width=3){
    auto brush=CreateSolidBrush(fillColor);auto pen=CreatePen(PS_SOLID,width,strokeColor);
    const auto oldBrush=SelectObject(dc_,brush),oldPen=SelectObject(dc_,pen);
    Ellipse(dc_,rect.left,rect.top,rect.right,rect.bottom);
    SelectObject(dc_,oldBrush);SelectObject(dc_,oldPen);DeleteObject(brush);DeleteObject(pen);
  }
  void text(const std::wstring& value,RECT rect,int size,COLORREF color,bool bold=false,bool center=false){
    const auto key=std::pair{size,bold};auto found=fonts_.find(key);
    if(found==fonts_.end()){
      auto font=CreateFontW(-size,0,0,0,bold?FW_SEMIBOLD:FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
      if(!font)throw std::runtime_error("Could not create VR browser typeface");found=fonts_.emplace(key,font).first;
    }
    SelectObject(dc_,found->second);SetTextColor(dc_,color);
    DrawTextW(dc_,value.data(),static_cast<int>(value.size()),&rect,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS|(center?DT_CENTER:DT_LEFT));
  }
  std::wstring tail(const std::wstring& value,int maxWidth,int size){
    text(L"",{0,0,1,1},size,RGB(0,0,0));
    std::wstring result=value;SIZE extent{};
    GetTextExtentPoint32W(dc_,result.data(),static_cast<int>(result.size()),&extent);
    if(extent.cx<=maxWidth)return result;
    std::size_t low=0,high=result.size();
    while(low<high){const auto middle=low+(high-low)/2;const auto candidate=L"…"+result.substr(middle);
      GetTextExtentPoint32W(dc_,candidate.data(),static_cast<int>(candidate.size()),&extent);
      if(extent.cx<=maxWidth)high=middle;else low=middle+1;
    }
    if(low<result.size()&&result[low]>=0xDC00&&result[low]<=0xDFFF)++low;
    return L"…"+result.substr(low);
  }
  void* pixels(){
    GdiFlush();auto* bytes=static_cast<std::uint8_t*>(pixels_);
    for(std::size_t i=3;i<static_cast<std::size_t>(textureWidth)*textureHeight*4;i+=4)bytes[i]=255;
    return pixels_;
  }
private:
  HDC dc_=nullptr;HBITMAP bitmap_=nullptr;HGDIOBJ oldBitmap_=nullptr,oldFont_=nullptr;void* pixels_=nullptr;
  std::map<std::pair<int,bool>,HFONT> fonts_;
};
constexpr COLORREF ink=RGB(31,54,63),muted=RGB(105,125,135),accent=RGB(16,119,108),lineColor=RGB(223,233,236);
void shortcutIcon(Raster& raster,const std::string& id,int cx,int cy,bool enabled){
  const COLORREF color=enabled?accent:RGB(165,180,184),base=enabled?RGB(233,246,242):RGB(243,247,247);
  raster.ellipse({cx-26,cy-26,cx+26,cy+26},base,base,1);
  if(id=="gallery"){
    raster.line({{cx-16,cy+13},{cx-16,cy-9},{cx-7,cy-2},{cx+7,cy-2},{cx+16,cy-9},{cx+16,cy+13}},color);
    raster.ellipse({cx-5,cy+3,cx-2,cy+6},color,color,1);raster.ellipse({cx+3,cy+3,cx+6,cy+6},color,color,1);
    raster.line({{cx-5,cy+13},{cx,cy+16},{cx+5,cy+13}},color,2);
  }else if(id=="motor_lab"){
    raster.line({{cx-19,cy+8},{cx-16,cy-3},{cx-9,cy-5},{cx-5,cy-13},{cx+8,cy-13},{cx+14,cy-4},{cx+19,cy},{cx+19,cy+8},{cx-19,cy+8}},color);
    raster.ellipse({cx-14,cy+5,cx-5,cy+14},base,color,3);raster.ellipse({cx+7,cy+5,cx+16,cy+14},base,color,3);
  }else if(id=="room_b"){
    raster.line({{cx-17,cy-7},{cx+1,cy-18},{cx+18,cy-4},{cx+13,cy+15},{cx-11,cy+18},{cx-17,cy-7},{cx,cy},{cx+18,cy-4}},color);
    raster.line({{cx,cy},{cx+1,cy-18}},color);raster.line({{cx,cy},{cx-11,cy+18}},color);
  }else{
    raster.line({{cx-13,cy+18},{cx-13,cy-18},{cx+13,cy-14},{cx+13,cy+18}},color);
    raster.line({{cx-13,cy-18},{cx+5,cy-12},{cx+5,cy+18}},color);
    raster.ellipse({cx-3,cy+2,cx+1,cy+6},color,color,1);
  }
}
void rasterize(const VrBrowser& browser,Raster& raster){
  raster.round({2,2,textureWidth-2,textureHeight-2},RGB(251,253,253),36,lineColor);
  raster.text(L"LINK",{90,28,405,126},79,ink,true);
  raster.text(L"Every World. One Link.",{345,65,1005,111},29,muted);
  raster.round({1282,54,1446,104},RGB(232,246,242),25,RGB(232,246,242));
  raster.text(browser.home()?L"HOME / VR":L"BROWSE / VR",{1288,54,1440,104},21,accent,true,true);
  for(const auto& widget:browser.widgets()){
    const auto rect=pixelRect(widget.rect);const bool hover=widget.enabled&&browser.hovered()==widget.id;
    const int w=rect.right-rect.left,h=rect.bottom-rect.top;
    if(widget.kind==VrBrowserWidgetKind::Address){
      raster.round(rect,RGB(255,255,255),h,widget.enabled&&(hover||browser.editing())?accent:lineColor);
      const int cx=rect.left+36,cy=(rect.top+rect.bottom)/2;
      raster.line({{cx-7,cy-7},{cx+7,cy-7},{cx+7,cy+7},{cx-7,cy+7},{cx-7,cy-7}},accent,2);
      raster.line({{cx-13,cy-12},{cx+1,cy-12},{cx+1,cy+2}},accent,2);
      auto content=wide(browser.address());const bool empty=content.empty();
      if(empty)content=L"Enter a link:// address";
      if(browser.editing()&&!empty)content=raster.tail(content,w-88,31)+L" |";
      raster.text(content,{rect.left+67,rect.top+4,rect.right-17,rect.bottom-4},31,empty?muted:ink);
      continue;
    }
    if(widget.kind==VrBrowserWidgetKind::Key){
      const COLORREF fill=!widget.enabled?RGB(246,249,249):widget.accent?(hover?RGB(12,94,86):accent):(hover?RGB(226,246,240):RGB(255,255,255));
      raster.round(rect,fill,15,hover?accent:lineColor);
      raster.text(wide(widget.label),{rect.left+4,rect.top,rect.right-4,rect.bottom},widget.label.size()>7?22:27,
        !widget.enabled?RGB(165,180,184):widget.accent?RGB(255,255,255):ink,widget.accent,true);
      continue;
    }
    const bool card=h>=94&&w>=130&&!widget.accent;
    const COLORREF fill=!widget.enabled?RGB(246,249,249):widget.accent?(hover?RGB(12,68,73):RGB(18,74,80)):(hover?RGB(231,246,241):RGB(247,250,250));
    raster.round(rect,fill,card?24:std::min(h,32),hover?RGB(98,174,160):widget.accent?fill:lineColor);
    if(card){
      shortcutIcon(raster,widget.id,(rect.left+rect.right)/2,rect.top+37,widget.enabled);
      raster.text(wide(widget.label),{rect.left+10,rect.top+70,rect.right-10,rect.bottom-7},27,widget.enabled?ink:muted,false,true);
    }else raster.text(wide(widget.label),{rect.left+13,rect.top+1,rect.right-13,rect.bottom-1},widget.accent?31:25,
      !widget.enabled?RGB(165,180,184):widget.accent?RGB(255,255,255):ink,widget.accent,true);
  }
  if(!browser.keyboardOpen()&&browser.bookmarks().empty()){
    raster.text(browser.home()?L"Your next world starts here.":L"Every world is one address away.",{180,660,1356,712},32,ink,false,true);
    raster.text(L"Point a controller and press the trigger to select.",{160,725,1376,772},26,muted,false,true);
    raster.text(L"Select the address field to open the VR keyboard.",{160,774,1376,819},24,muted,false,true);
  }
  std::string status=browser.error().empty()?browser.status():browser.error();
  if(status.empty()&&!browser.voiceSummary().empty())status=browser.voiceSummary();
  if(status.empty())status=browser.busy()?"Opening world...":"Point + trigger to select  /  Right stick click: browser  /  B: exit VR";
  raster.text(wide(status),{84,981,1452,1016},23,browser.error().empty()?muted:RGB(169,64,53));
}
std::array<double,16> poseMatrix(const VrPose& pose){
  const auto right=vrRotate(pose.orientation,{1,0,0}),up=vrRotate(pose.orientation,{0,1,0}),back=vrRotate(pose.orientation,{0,0,1});
  return {right[0],right[1],right[2],0,up[0],up[1],up[2],0,back[0],back[1],back[2],0,pose.position[0],pose.position[1],pose.position[2],1};
}
} // namespace
struct VrBrowserRenderer::Impl {GLuint texture=0;std::size_t revision=0,uploads=0;const VrBrowser* model=nullptr;};
VrBrowserRenderer::VrBrowserRenderer():impl_(std::make_unique<Impl>()){}
VrBrowserRenderer::~VrBrowserRenderer(){if(wglGetCurrentContext())clear();}
void VrBrowserRenderer::update(const VrBrowser& browser){
  auto& state=*impl_;if(state.texture&&state.model==&browser&&state.revision==browser.revision())return;
  if(!wglGetCurrentContext())throw std::runtime_error("VR browser UI requires its current OpenGL context");
  Raster raster;rasterize(browser,raster);UploadState scope;
  if(!state.texture)glGenTextures(1,&state.texture);
  if(!state.texture)throw std::runtime_error("Could not allocate VR browser panel texture");
  glBindTexture(GL_TEXTURE_2D,state.texture);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,clampToEdge);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,clampToEdge);
  glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,textureWidth,textureHeight,0,bgra,GL_UNSIGNED_BYTE,raster.pixels());
  state.revision=browser.revision();state.model=&browser;++state.uploads;
}
void VrBrowserRenderer::draw(const VrPose& panel,const VrMatrix& view,const VrMatrix& projection,double width,double height) const{
  if(!impl_->texture||!vrValidPose(panel)||!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)return;
  DrawState scope;glMatrixMode(GL_PROJECTION);glLoadMatrixd(projection.m.data());
  glMatrixMode(GL_MODELVIEW);glLoadMatrixd(view.m.data());const auto model=poseMatrix(panel);glMultMatrixd(model.data());
  glDisable(GL_BLEND);glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,impl_->texture);glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);glColor4d(1,1,1,1);
  glBegin(GL_QUADS);
  glTexCoord2d(0,0);glVertex3d(-width/2,height/2,0);
  glTexCoord2d(0,1);glVertex3d(-width/2,-height/2,0);
  glTexCoord2d(1,1);glVertex3d(width/2,-height/2,0);
  glTexCoord2d(1,0);glVertex3d(width/2,height/2,0);
  glEnd();
}
void VrBrowserRenderer::clear() noexcept{
  if(!impl_)return;if(impl_->texture&&wglGetCurrentContext())glDeleteTextures(1,&impl_->texture);
  impl_->texture=0;impl_->revision=0;impl_->model=nullptr;
}
VrBrowserGraphicsStats VrBrowserRenderer::stats() const noexcept{
  return {impl_->texture?std::size_t{1}:std::size_t{0},impl_->texture?static_cast<std::size_t>(textureWidth)*textureHeight*4:0,impl_->uploads};
}
} // namespace linkworld
