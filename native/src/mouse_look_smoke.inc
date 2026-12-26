// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
// Owned-window lifecycle checks; no SendInput or physical mouse/keyboard events.
// The host suppresses OS cursor clipping/warping/hiding in this explicit mode.
struct MouseLookSmokeEvidence {
  bool entryClickConsumed=false,relativeWithoutButton=false,anchoredEye=false;
  bool escapeRelease=false,unlockedIgnoresDelta=false,addressRelease=false;
  bool menuRelease=false,focusRelease=false,activationRelease=false;
  bool navigationRelease=false,observationDragPreserved=false,homeCleanup=false;
  double yawDelta=0,pitchDelta=0;
};
MouseLookSmokeEvidence mouseLookEvidence;
void Desktop::mouseLookSmoke(){
  auto& evidence=mouseLookEvidence;
  const auto fail=[&](const std::string& reason){finishMouseLookSmoke(false,reason);};
  if(Clock::now()-mouseLookSmokeStarted_>std::chrono::seconds(35)){fail("Mouse look smoke timed out");return;}
  if(!navigator_.error().empty()||!renderError_.empty()){fail(navigator_.error()+renderError_);return;}
  if(navigator_.loading()||textures_.loading()||connection_.active())return;
  auto* runtime=navigator_.current();
  const auto delta=[](Vec3 a,Vec3 b){const auto d=sub(a,b);return std::sqrt(dot(d,d));};
  const auto enter=[&]{
    SetFocus(viewport_);
    const int x=viewWidth_/2,y=viewHeight_/2;
    SendMessageW(viewport_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
    SendMessageW(viewport_,WM_LBUTTONUP,0,MAKELPARAM(x,y));
    return mouseLookLocked_;
  };
  if(mouseLookStage_==0){
    endMouseLook();request("link://local/vr-room");mouseLookStage_=1;return;
  }
  if(mouseLookStage_==1){
    if(!runtime||runtime->world().id!="vr-room"){fail("Owned walking world did not load");return;}
    camera_.jump({0,1.65,3},{0,1.05,0});
    const auto originalClicks=clicks_;
    const bool beacon=runtime->find("beacon_control").state.at("active").boolean();
    if(!enter()){fail("Explicit viewport click did not enter mouse look");return;}
    evidence.entryClickConsumed=clicks_==originalClicks&&runtime->find("beacon_control").state.at("active").boolean()==beacon;
    if(!evidence.entryClickConsumed){fail("The initial capture click leaked into a world interaction");return;}
    const auto eye=camera_.eye();const double yaw=camera_.yaw,pitch=camera_.pitch;
    if(dragButton_){fail("Capture entry unexpectedly requires a held mouse button");return;}
    mouseLookDelta(24,-12);
    evidence.yawDelta=camera_.yaw-yaw;evidence.pitchDelta=camera_.pitch-pitch;
    evidence.relativeWithoutButton=dragButton_==0&&std::abs(evidence.yawDelta)>.0001&&std::abs(evidence.pitchDelta)>.0001;
    evidence.anchoredEye=delta(eye,camera_.eye())<1e-9;
    if(!evidence.relativeWithoutButton||!evidence.anchoredEye){fail("Relative mouse motion did not rotate around the stationary eye without dragging");return;}
    SendMessageW(window_,WM_KEYDOWN,VK_ESCAPE,0);
    evidence.escapeRelease=!mouseLookLocked_;
    const auto unlockedDirection=camera_.forward();mouseLookDelta(40,20);
    evidence.unlockedIgnoresDelta=delta(unlockedDirection,camera_.forward())<1e-12;
    if(!evidence.escapeRelease||!evidence.unlockedIgnoresDelta){fail("Escape did not release mouse look or free-pointer motion still rotates");return;}
    if(!enter()){fail("Click did not resume after Escape");return;}
    command(FocusAddress);evidence.addressRelease=!mouseLookLocked_&&GetFocus()==address_;
    if(!evidence.addressRelease){fail("Address-bar focus did not release mouse look");return;}
    if(!enter()){fail("Click did not resume after address entry");return;}
    SendMessageW(window_,WM_ENTERMENULOOP,0,0);
    evidence.menuRelease=!mouseLookLocked_;
    SendMessageW(window_,WM_EXITMENULOOP,0,0);
    if(!evidence.menuRelease){fail("Entering a browser menu did not release mouse look");return;}
    if(!enter()){fail("Click did not resume after menu close");return;}
    SendMessageW(window_,WM_ACTIVATEAPP,FALSE,0);
    evidence.activationRelease=!mouseLookLocked_;
    SendMessageW(window_,WM_ACTIVATEAPP,TRUE,0);
    if(!evidence.activationRelease||mouseLookLocked_){fail("Application deactivation failed to release or reactivation captured implicitly");return;}
    if(!enter()){fail("Click did not resume after reactivation");return;}
    SetFocus(address_);evidence.focusRelease=!mouseLookLocked_;
    if(!evidence.focusRelease){fail("Viewport focus loss did not release mouse look");return;}
    if(!enter()){fail("Click did not resume before navigation");return;}
    request("link://local/room-a");evidence.navigationRelease=!mouseLookLocked_;
    if(!evidence.navigationRelease){fail("World navigation retained mouse capture");return;}
    mouseLookStage_=2;return;
  }
  if(mouseLookStage_==2){
    if(!runtime||runtime->world().id!="room-a"){fail("Owned observation world did not load");return;}
    SetFocus(viewport_);const auto eye=camera_.eye();const double yaw=camera_.yaw;
    SendMessageW(viewport_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(40,40));
    SendMessageW(viewport_,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(65,47));
    SendMessageW(viewport_,WM_LBUTTONUP,0,MAKELPARAM(65,47));
    evidence.observationDragPreserved=!mouseLookLocked_&&std::abs(camera_.yaw-yaw)>.0001&&delta(eye,camera_.eye())>.0001;
    if(!evidence.observationDragPreserved){fail("Observation-world drag controls changed");return;}
    command(Home);mouseLookStage_=3;return;
  }
  if(mouseLookStage_==3){
    evidence.homeCleanup=!runtime&&!mouseLookLocked_&&!textures_.count()&&!models_.count()&&!models_.stats().bytes&&!counters().activeWorlds&&!counters().activeBindings;
    if(!evidence.homeCleanup){fail("Home retained mouse look or world resources");return;}
    if(glGetError()!=GL_NO_ERROR){fail("Mouse look lifecycle produced an OpenGL error");return;}
    finishMouseLookSmoke(true);
  }
}
void Desktop::finishMouseLookSmoke(bool okay,const std::string& failure){
  endMouseLook();const auto& e=mouseLookEvidence;
  const Value report=Value::Map{{"passed",okay},{"failure",failure},{"headsetVerified",false},{"physicalMouseVerified",false},{"globalInputInjected",false},
    {"entryClickConsumed",e.entryClickConsumed},{"relativeWithoutButton",e.relativeWithoutButton},{"anchoredEye",e.anchoredEye},
    {"escapeRelease",e.escapeRelease},{"unlockedIgnoresDelta",e.unlockedIgnoresDelta},{"addressRelease",e.addressRelease},
    {"menuRelease",e.menuRelease},{"focusRelease",e.focusRelease},{"activationRelease",e.activationRelease},
    {"navigationRelease",e.navigationRelease},{"observationDragPreserved",e.observationDragPreserved},{"homeCleanup",e.homeCleanup},
    {"yawDelta",e.yawDelta},{"pitchDelta",e.pitchDelta}};
  if(!mouseLookSmokePath.parent_path().empty())std::filesystem::create_directories(mouseLookSmokePath.parent_path());
  std::ofstream out(mouseLookSmokePath,std::ios::binary);out<<report.display()<<'\n';out.close();
  std::cout<<(okay?"Mouse look smoke PASS\n":"Mouse look smoke FAIL: "+failure+"\n");
  mouseLookSmokePath.clear();exitCode_=okay?0:2;DestroyWindow(window_);
}
