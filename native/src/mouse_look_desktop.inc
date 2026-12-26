// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
bool Desktop::mouseLookTestMode()const{
 return !mouseLookSmokePath.empty()||!smokePath.empty()||!gallerySmokePath.empty()||!shellSmokePath.empty()||
  !afterlightSmokePath.empty()||!particleSmokePath.empty()||!modelSmokePath.empty()||!lightingSmokePath.empty()||
  !npcSmokePath.empty()||!nexusSmokePath.empty()||!vehicleSmokePath.empty()||!magicSmokePath.empty();
}
bool Desktop::mouseLookEligible()const{
 if(!walking()||xr_||vrWanted_||photoOpen_||vehicleDriving_||minimized_||modalLoops_||connection_.active()||navigator_.loading()||textures_.loading()||GetFocus()!=viewport_)return false;
 if(!mouseLookTestMode()&&GetForegroundWindow()!=window_)return false;
 try{if(navigator_.current()->find("journey_hud").state.at("statusOpen").boolean())return false;}catch(...){}
 return viewWidth_>0&&viewHeight_>0;
}
bool Desktop::clipMouseLook(){
 if(mouseLookTestMode())return true;
 RECT client{};if(!GetClientRect(viewport_,&client))return false;
 POINT first{client.left,client.top},last{client.right,client.bottom};
 if(!ClientToScreen(viewport_,&first)||!ClientToScreen(viewport_,&last)||last.x<=first.x||last.y<=first.y)return false;
 RECT clipped{first.x,first.y,last.x,last.y};return ClipCursor(&clipped)!=FALSE;
}
bool Desktop::beginMouseLook(){
 if(mouseLookLocked_)return true;if(!mouseLookEligible())return false;
 if(viewport_&&GetCapture()==viewport_)ReleaseCapture();
 if(!mouseLookTestMode()){
  RAWINPUTDEVICE mouse{0x01,0x02,0,viewport_};
  if(!RegisterRawInputDevices(&mouse,1,sizeof(mouse))){log(true,"Mouse look could not register input.");return false;}
  mouseLookRawRegistered_=true;
 }
 if(!clipMouseLook()){endMouseLook();return false;}
 mouseLookLocked_=true;mouseLookButtons_=0;dragButton_=0;dragged_=false;
 if(!mouseLookTestMode())SetCursor(nullptr);
 InvalidateRect(window_,nullptr,FALSE);return true;
}
void Desktop::endMouseLook(){
 const bool wasLocked=mouseLookLocked_,ownedCapture=viewport_&&GetCapture()==viewport_;
 if(wasLocked||mouseLookRawRegistered_||ownedCapture)walkKeys_.fill(false);
 mouseLookLocked_=false;mouseLookButtons_=0;dragButton_=0;dragged_=false;uiPointerDown_.clear();
 if(mouseLookRawRegistered_){RAWINPUTDEVICE mouse{0x01,0x02,RIDEV_REMOVE,nullptr};RegisterRawInputDevices(&mouse,1,sizeof(mouse));mouseLookRawRegistered_=false;}
 if(viewport_&&GetCapture()==viewport_)ReleaseCapture();
 if(wasLocked&&!mouseLookTestMode()){ClipCursor(nullptr);SetCursor(LoadCursorW(nullptr,IDC_ARROW));}
 if(wasLocked&&window_)InvalidateRect(window_,nullptr,FALSE);
}
void Desktop::mouseLookDelta(int dx,int dy){
 if(!mouseLookLocked_)return;if(!mouseLookEligible()){endMouseLook();return;}
 if(dx<-32768||dx>32768||dy<-32768||dy>32768||(!dx&&!dy))return;
 lookWalk(dx,dy);
}
void Desktop::mouseLookInput(HRAWINPUT input){
 if(!mouseLookLocked_)return;
 RAWINPUT value{};UINT bytes=sizeof(value);
 const UINT read=GetRawInputData(input,RID_INPUT,&value,&bytes,sizeof(RAWINPUTHEADER));
 if(read==static_cast<UINT>(-1)||read<sizeof(RAWINPUTHEADER)+sizeof(RAWMOUSE)||value.header.dwType!=RIM_TYPEMOUSE)return;
 if(value.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE)return;
 mouseLookDelta(value.data.mouse.lLastX,value.data.mouse.lLastY);
}

// UI clicks use the actual free cursor and never fall through to combat.
std::string Desktop::uiTargetAt(int x,int y)const{
 const auto* runtime=navigator_.current();
 if(!runtime||xr_||photoOpen_||minimized_||modalLoops_||viewWidth_<=0||viewHeight_<=0||connection_.active()||navigator_.loading()||textures_.loading())return {};
 const auto hit=raycast(*runtime,camera_,x,y,viewWidth_,viewHeight_);
 if(hit==noParent)return {};
 const auto& nodes=runtime->nodes();const auto& id=nodes[hit].definition.id;
 if(!isUiInteraction(*runtime,id))return {};
 auto binding=hit;while(binding!=noParent&&nodes[binding].definition.script.empty())binding=nodes[binding].definition.parent;
 return binding==noParent?std::string{}:nodes[binding].definition.id;
}
bool Desktop::clickUi(int x,int y,const std::string& expected){
 const auto id=uiTargetAt(x,y);if(id.empty()||(!expected.empty()&&expected!=id))return false;
 auto* runtime=navigator_.current();if(!runtime)return false;
 updateViewer(*runtime,camera_);selected_=runtime->interact(id);if(selected_.empty())selected_=id;
 ++clicks_;refreshInspector();return true;
}
