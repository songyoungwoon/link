// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
void Desktop::drawSpellAim(const Camera& camera){
 if(!spellAim_.valid||(!xr_&&!mouseLookLocked_)||photoOpen_||vrBrowserVisible()||(xr_&&(!vrInputFocused_||!vrHeadTracked_)))return;
 const auto finite=[](Vec3 v){return std::all_of(v.begin(),v.end(),[](double x){return std::isfinite(x);});};
 if(!finite(spellAim_.pointerOrigin)||!finite(spellAim_.point))return;
 const auto offset=sub(spellAim_.point,camera.eye());const double distance=std::sqrt(dot(offset,offset));
 if(!std::isfinite(distance)||distance<.08||dot(offset,camera.forward())<=.05)return;
 const auto color=spellAim_.color;
 if(color.size()!=7||color[0]!='#')return;
 unsigned rgb=0;try{rgb=static_cast<unsigned>(std::stoul(color.substr(1),nullptr,16));}catch(...){return;}
 using UseProgram=void(APIENTRY*)(GLuint);
 const auto address=wglGetProcAddress("glUseProgram");const auto number=reinterpret_cast<std::intptr_t>(address);
 const auto useProgram=number>3&&number!=-1?reinterpret_cast<UseProgram>(address):nullptr;
 GLint previousProgram=0;if(useProgram){glGetIntegerv(0x8B8D,&previousProgram);useProgram(0);}
 glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_CURRENT_BIT|GL_DEPTH_BUFFER_BIT|GL_LINE_BIT|GL_POLYGON_BIT);
 glDisable(GL_LIGHTING);glDisable(GL_TEXTURE_2D);glDisable(GL_FOG);glDisable(GL_CULL_FACE);
 glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_FALSE);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
 const double red=double((rgb>>16)&255)/255,green=double((rgb>>8)&255)/255,blue=double(rgb&255)/255;
 auto side=unit(cross(sub(spellAim_.point,spellAim_.pointerOrigin),camera.forward()));if(dot(side,side)<.5)side=camera.right();
 const auto from=spellAim_.pointerOrigin,to=spellAim_.point;
 glBegin(GL_QUADS);glColor4d(red,green,blue,.50);glVertex3dv(add(from,mul(side,.003)).data());glVertex3dv(sub(from,mul(side,.003)).data());glColor4d(red,green,blue,.18);glVertex3dv(sub(to,mul(side,.009)).data());glVertex3dv(add(to,mul(side,.009)).data());glEnd();
 // A world-space marker is rendered through each eye's ordinary projection.
 const double radius=std::clamp(distance*.0035,.008,.15),inner=radius*.74;
 const auto center=sub(to,mul(unit(offset),.012)),right=camera.right(),up=camera.up();
 glColor4d(red,green,blue,.96);glBegin(GL_QUAD_STRIP);
 for(int i=0;i<=40;++i){const double angle=2*pi*i/40;const auto axis=add(mul(right,std::cos(angle)),mul(up,std::sin(angle)));glVertex3dv(add(center,mul(axis,radius)).data());glVertex3dv(add(center,mul(axis,inner)).data());}glEnd();
 glBegin(GL_TRIANGLE_FAN);glVertex3dv(center.data());
 for(int i=0;i<=20;++i){const double angle=2*pi*i/20;glVertex3dv(add(center,add(mul(right,std::cos(angle)*radius*.18),mul(up,std::sin(angle)*radius*.18))).data());}glEnd();
 glPopAttrib();if(useProgram)useProgram(static_cast<GLuint>(previousProgram));
}
