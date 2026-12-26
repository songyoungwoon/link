// Browser-owned VR chrome. No world Runtime is created for the Home screen.
bool Desktop::vrBrowserVisible() const{return xr_&&(vrBrowserOpen_||!navigator_.current());}
void Desktop::showVrBrowser(){
  if(!xr_)return;const bool alreadyVisible=vrBrowserVisible();
  vrWorldControlsArmed_=false;vehicleNeutral();walkKeys_.fill(false);dragButton_=0;ReleaseCapture();
  vrBrowserOpen_=true;vrBrowserPanelReady_=false;vrBrowserHighSurrogate_=0;
  if(!alreadyVisible){if(auto* runtime=navigator_.current())vrBrowser_.showToolbar(runtime->world().address);else vrBrowser_.showHome();}
  SetFocus(viewport_);refreshShell();
}
void Desktop::applyVrBrowserCommand(const VrBrowserCommand& action){
  switch(action.kind){
    case VrBrowserCommand::Kind::Open:
      vrBrowser_.setAddress(action.address);vrBrowserNavigationPending_=true;vrBrowserOpen_=true;vrBrowser_.setError("");vrBrowser_.setStatus("Connecting to "+action.address,true);
      SetWindowTextW(address_,wide(action.address).c_str());request(action.address);break;
    case VrBrowserCommand::Kind::Home:command(Home);break;
    case VrBrowserCommand::Kind::ToggleVoice:toggleVoice();break;
    case VrBrowserCommand::Kind::ToggleVoiceMute:toggleVoiceMute();break;
    case VrBrowserCommand::Kind::Reload:
      if(auto* runtime=navigator_.current())applyVrBrowserCommand({VrBrowserCommand::Kind::Open,runtime->world().address});break;
    case VrBrowserCommand::Kind::Resume:
      if(navigator_.current()&&!navigator_.loading()&&!textures_.loading()){
        vrBrowserOpen_=false;vrBrowserPanelReady_=false;vrBrowserNavigationPending_=false;vrLastHead_.reset();vrBrowserHighSurrogate_=0;walkKeys_.fill(false);vehicleNeutral();
      }break;
    case VrBrowserCommand::Kind::Cancel:{
      const auto address=vrBrowser_.address();command(Cancel);if(!navigator_.current()){vrBrowser_.showHome();vrBrowser_.setAddress(address);}
      vrBrowser_.setStatus("Connection cancelled");break;
    }
    case VrBrowserCommand::Kind::StopVr:vrWanted_=false;stopVr();refreshShell();break;
  }
}
void Desktop::vrBrowserCharacter(wchar_t code){
  if(!vrBrowserVisible()||!vrBrowser_.editing()||!vrInputFocused_||!vrHeadTracked_||connection_.active())return;
  if(code<32||code==127)return;
  if(code>=0xD800&&code<=0xDBFF){vrBrowserHighSurrogate_=code;return;}
  std::wstring value;
  if(code>=0xDC00&&code<=0xDFFF){if(!vrBrowserHighSurrogate_)return;value.push_back(vrBrowserHighSurrogate_);}
  vrBrowserHighSurrogate_=0;value.push_back(code);vrBrowser_.appendText(utf8(value));
  SetWindowTextW(address_,wide(vrBrowser_.address()).c_str());
}
void Desktop::drawVrBrowser(const Camera& camera,const VrMatrix& projection,int width,int height){
  glViewport(0,0,width,height);glClearColor(.88f,.93f,.95f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
  glMatrixMode(GL_PROJECTION);glLoadMatrixd(projection.m.data());glMatrixMode(GL_MODELVIEW);const auto view=camera.view();glLoadMatrixd(view.m.data());
  glDisable(GL_FOG);glDisable(GL_LIGHTING);glDisable(GL_CULL_FACE);glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);
  // A stable floor horizon provides a quiet spatial reference around the panel.
  glDisable(GL_TEXTURE_2D);glColor3d(.79,.86,.88);glBegin(GL_QUADS);glVertex3d(-500,-.02,-500);glVertex3d(500,-.02,-500);glVertex3d(500,-.02,500);glVertex3d(-500,-.02,500);glEnd();
  vrBrowserGraphics_.update(vrBrowser_);VrMatrix matrix;matrix.m=view.m;
  vrBrowserGraphics_.draw(vrBrowserPanel_,matrix,projection,2.1,1.4);
}
void Desktop::frameVrBrowser(const OpenXrSession::Frame& frame,double localHeight,bool tracked,bool visible){
  if(!xr_)return;
  const auto normalize=[&](const VrPose& pose){auto result=pose;result.position[1]+=localHeight;return result;};
  if(!visible){vehicleNeutral();walkKeys_.fill(false);vrRays_={};vrRig_.turnArmed=false;xr_->endFrame(false);return;}
  const auto head=normalize(frame.head);
  if(vrReferenceChangePending_&&vrLastHead_&&navigator_.current()&&!vrRigReset_){
    const auto oldForward=vrRotate(vrLastHead_->orientation,{0,0,-1}),newForward=vrRotate(head.orientation,{0,0,-1});
    vrRig_.yaw=std::atan2(-oldForward[0],-oldForward[2])-std::atan2(-newForward[0],-newForward[2]);
    vrRig_.position=sub(vrLastHead_->position,vrRotate(vrQuaternionFromYaw(vrRig_.yaw),head.position));vrRig_.turnArmed=false;
  }
  const auto anchor=[&]{
    if(!navigator_.current()&&vrRigReset_){vrRig_={};vrRigReset_=false;vrLastHead_.reset();}
    const auto worldHead=vrStageToWorld(vrRig_,head);const auto forward=vrRotate(worldHead.orientation,{0,0,-1});
    const double yaw=std::atan2(-forward[0],-forward[2]);
    vrBrowserPanel_.orientation=vrQuaternionFromYaw(yaw);
    vrBrowserPanel_.position=add(worldHead.position,vrRotate(vrBrowserPanel_.orientation,{0,-.08,-2.1}));
    vrBrowserPanelReady_=true;vrRecenter_=false;vrReferenceChangePending_=false;
  };
  if(!vrBrowserPanelReady_||vrRecenter_||frame.recenterPressed||frame.referenceSpaceChanged||vrReferenceChangePending_)anchor();
  if(vrBrowserNavigationPending_&&!navigator_.loading()){
    if(!navigator_.error().empty()||!renderError_.empty()){
      vrBrowserNavigationPending_=false;vrBrowser_.setStatus("");vrBrowser_.setError(navigator_.error().empty()?renderError_:navigator_.error());
    }else if(auto* loaded=navigator_.current();loaded&&!textures_.loading()&&!connection_.active()){
      vrBrowserNavigationPending_=false;vrBrowserOpen_=false;vrBrowserPanelReady_=false;vrBrowser_.setStatus("");vrBrowser_.setEditing(false);
      vrWorldControlsArmed_=false;vrRig_=vrResetRig(loaded->world(),head);vrRigReset_=false;vrLastHead_.reset();walkKeys_.fill(false);
    }
  }
  const bool chrome=vrBrowserVisible();
  const bool ready=chrome&&vrInputFocused_&&tracked&&!modalLoops_&&!connection_.active();
  if(chrome){++browserPanelFrames_;if(!navigator_.current())++browserHomeFrames_;}
  vehicleNeutral();walkKeys_.fill(false);vrRig_.turnArmed=false;
  std::optional<std::string> hovered;double hoverDistance=9;bool activated=false;
  for(std::size_t hand=0;hand<2;++hand){
    const auto& source=frame.hands[hand];const bool usable=ready&&source.active&&source.aim.valid()&&source.aim.positionTracked&&source.aim.orientationTracked;
    vrRays_[hand]=vrControllerRay(vrRig_,normalize(source.aim),usable);vrDistances_[hand]=8;
    if(usable){if(hand==0)++vrLeftSamples_;else ++vrRightSamples_;}
    if(vrRays_[hand])if(auto point=vrBrowserRayHit(*vrRays_[hand],vrBrowserPanel_,2.1,1.4,8)){
      vrDistances_[hand]=point->distance;
      if(auto widget=vrBrowser_.hit(point->u,point->v)){
        if(point->distance<hoverDistance){hovered=*widget;hoverDistance=point->distance;}
        if(source.selectPressed&&!activated){
          activated=true;++browserUiClicks_;if(widget->starts_with("key:")&&widget->size()==5)++browserVirtualKeyPresses_;
          auto command=vrBrowser_.activate(*widget);if(command)applyVrBrowserCommand(*command);
          if(!xr_)return;
          xr_->haptic(hand,.23f,.018);SetWindowTextW(address_,wide(vrBrowser_.address()).c_str());
        }
      }
    }
  }
  vrBrowser_.setHovered(ready?hovered.value_or(""):"");
  if(!vrBrowserPanelReady_&&vrBrowserVisible())anchor();
  camera_.tracked=vrStageToWorld(vrRig_,head);vrLastHead_=*camera_.tracked;
  if(tracked)++vrHeadSamples_;
  if(auto* current=navigator_.current();current&&!vrBrowserVisible()){
    if(current->world().id=="room-a")browserRoomAVisited_=true;
    if(current->world().id=="room-b")browserRoomBVisited_=true;
  }
  if(connection_.active()&&tracked){
    if(!connectionAnchorReady_){Transform transform;transform.position=camera_.eye();const auto f=camera_.forward();transform.rotation[1]=std::atan2(-f[0],-f[2])*180/pi;connectionAnchor_=localMatrix(transform);connectionAnchorReady_=true;}
    ++connectionHeadFrames_;
  }
  // Complete the visual transition on the next frame, when world-entry rig reset
  // and chrome dismissal can happen together before either eye is submitted.
  vrRendering_=true;
  for(std::size_t eye=0;eye<2;++eye){
    xr_->bindEye(eye);Camera viewer;viewer.tracked=vrStageToWorld(vrRig_,normalize(frame.eyes[eye].pose));
    drawPresentedScene(viewer,vrProjectionMatrix(frame.eyes[eye].fov),frame.eyes[eye].width,frame.eyes[eye].height);
    if(!connection_.active()&&vrBrowserVisible())drawVrRays();
  }
  if(!minimized_)xr_->mirror(viewWidth_,viewHeight_);xr_->endFrame();vrRendering_=false;
  if(!minimized_)SwapBuffers(glDc_);++vrFrames_;++frames_;
  advanceConnection(frame.dt,vrInputFocused_&&tracked);
}
void Desktop::vrBrowserSmoke(){
  const auto finish=[&](bool passed,const std::string& failure){
    if(!vrBrowserSmokePath.parent_path().empty())std::filesystem::create_directories(vrBrowserSmokePath.parent_path());
    const auto path=vrBrowserSmokePath;vrBrowserSmokePath.clear();const bool synthetic=vrRuntime_.find("LINK Synthetic Test Runtime")!=std::string::npos;
    Value::Map result{{"passed",passed},{"failure",failure},{"syntheticRuntime",synthetic},{"headsetFramesVerified",false},{"humanComfortVerified",false},
      {"runtime",vrRuntime_},{"trackedHeadSamples",static_cast<double>(vrHeadSamples_)},{"submittedFrames",static_cast<double>(vrFrames_)},{"browserStartedHome",browserStartedHome_},{"browserHomeFrames",static_cast<double>(browserHomeFrames_)},
      {"browserPanelFrames",static_cast<double>(browserPanelFrames_)},{"browserRoomAVisited",browserRoomAVisited_},{"browserRoomBVisited",browserRoomBVisited_},
      {"browserReturnedHome",browserReturnedHome_},{"browserVirtualKeyPresses",static_cast<double>(browserVirtualKeyPresses_)},
      {"browserMenuOpens",static_cast<double>(browserMenuOpens_)},{"browserUiClicks",static_cast<double>(browserUiClicks_)},
      {"worldAddress",navigator_.current()?navigator_.current()->world().address:""},{"uiUploads",static_cast<double>(vrBrowserGraphics_.stats().uploads)}};
    auto preview=path;preview.replace_extension(L".final.bmp");capture(preview);
    vrWanted_=false;stopVr();result["uiTexturesAfterVr"]=static_cast<double>(vrBrowserGraphics_.stats().textures);
    std::ofstream output(path);output<<Value(result).display()<<'\n';output.close();exitCode_=passed?0:2;DestroyWindow(window_);
  };
  if(!xr_&&!vrWanted_){finish(false,vrError_.empty()?"OpenXR stopped before browser workflow completed":vrError_);return;}
  if(!browserHomeFrames_&&navigator_.current()){finish(false,"VR browser must start on Home without a world");return;}
  if(vrFrames_==18||vrFrames_==165){auto path=vrBrowserSmokePath;path.replace_extension(vrFrames_==18?L".home.bmp":L".keyboard.bmp");capture(path);}
  if(vrFrames_>=360){
    const bool okay=browserStartedHome_&&browserRoomAVisited_&&browserRoomBVisited_&&browserReturnedHome_&&browserVirtualKeyPresses_>=19&&browserUiClicks_>=24;
    finish(okay,okay?"":"Incomplete controller-only VR browser workflow");return;
  }
  if(Clock::now()-started_>std::chrono::seconds(55))finish(false,"VR browser workflow timed out");
}
