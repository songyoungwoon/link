// Native host controls for the opt-in vehicle-v1 profile. No world-specific coordinates.
void Desktop::vehicleNeutral(){
  vehiclePedalsArmed_=false;
  if(auto* runtime=navigator_.current();runtime&&runtime->vehicle())runtime->setVehicleInput({0,0,1,true});
  if(vehicleTest_)vehicleResult_="Test stopped";
  vehicleTest_=0;vehicleTestTime_=0;
}
bool Desktop::vehicleCommand(WPARAM key){
  auto* runtime=navigator_.current();if(!runtime||!runtime->vehicle())return false;
  auto& car=*runtime->vehicle();
  if(key==VK_ESCAPE){vehicleNeutral();walkKeys_.fill(false);return true;}
  if(key=='E'){
    if(car.telemetry().speedKph>1.8){vehicleResult_="Stop before leaving the vehicle";return true;}
    if(!vehicleDriving_){
      const auto viewer=xr_&&vrLastHead_?vrLastHead_->position:camera_.eye();
      const auto difference=sub(viewer,car.position());
      if(std::hypot(difference[0],difference[2])>10){vehicleResult_="Walk closer to the car to enter";return true;}
      car.setExploded(false);vehicleDriving_=true;vehicleVrAnchored_=false;vehiclePedalsArmed_=false;vehicleResult_.clear();
    }else{
      vehicleNeutral();vehicleDriving_=false;vehicleVrAnchored_=false;
      const auto f=car.forward(),right=Vec3{-f[2],0,f[0]};
      auto eye=add(car.position(),add(mul(right,3.5),mul(f,-2.5)));eye[1]=1.65;
      auto aim=car.position();aim[1]=.9;camera_.jump(eye,aim);
      if(xr_){const auto current=vrStageToWorld(vrRig_,vehicleStageHead_).position;vrRig_.position=add(vrRig_.position,sub(eye,current));vrLastHead_.reset();}
    }
    walkKeys_.fill(false);runtime->setVehicleInput({0,0,1,true});vehicleCamera();return true;
  }
  if(key=='R'){
    vehicleNeutral();runtime->vehicleAction("reset");vehicleResult_="Vehicle repaired and reset";vehicleVrAnchored_=false;vehicleCamera();return true;
  }
  if(key=='C'){
    vehicleCockpit_=!vehicleCockpit_;if(!vehicleDriving_){const auto pose=car.camera(false);camera_.jump(pose.eye,pose.target);}else vehicleCamera();return true;
  }
  if(key=='X'){
    if(car.telemetry().speedKph>.72){vehicleResult_="Stop before inspecting parts";return true;}
    if(vehicleDriving_)vehicleCommand('E');
    vehicleNeutral();runtime->vehicleAction("inspect");const auto pose=car.camera(false);
    if(car.exploded()){
      const auto forward=car.forward(),right=Vec3{-forward[2],0,forward[0]};
      const auto eye=add(car.position(),add(mul(right,7.8),add(mul(forward,-6),Vec3{0,4.5,0})));
      camera_.jump(eye,pose.target);
    }else camera_.jump(pose.eye,pose.target);
    vehicleResult_=car.exploded()?"Exploded assembly / click a part to inspect":"Assembly restored";return true;
  }
  if(key=='B'||key=='T'){
    vehicleNeutral();walkKeys_.fill(false);
    if(!car.startTest(key=='B'?"crash":"brake")){vehicleResult_="No safe test launch configured";return true;}
    vehicleDriving_=true;vehicleCockpit_=false;vehicleVrAnchored_=false;
    vehicleTest_=key=='B'?3:1;vehicleTestTime_=0;vehicleBrakeMeters_=0;
    vehicleResult_=key=='B'?"CRASH TEST / approaching the barrier":"BRAKE TEST / accelerating to 80 km/h";
    vehicleCamera();return true;
  }
  return false;
}
bool Desktop::vehicleInteract(const std::string& id){
  auto* runtime=navigator_.current();if(!runtime||!runtime->vehicle())return false;
  const auto& nodes=runtime->nodes();auto found=std::find_if(nodes.begin(),nodes.end(),[&](const auto& n){return n.definition.id==id;});
  if(found==nodes.end())return false;
  std::size_t index=static_cast<std::size_t>(found-nodes.begin());
  while(index!=noParent){
    const auto& node=nodes[index];
    if(node.definition.config.contains("vehiclePart")&&runtime->vehicle()->exploded()){
      const auto& parts=runtime->vehicle()->parts();
      auto part=std::find_if(parts.begin(),parts.end(),[&](const auto& item){return item.id==node.definition.id;});
      if(part!=parts.end()){std::ostringstream text;text<<part->id<<" / "<<part->mass<<" kg / damage "<<int(part->damage*100)<<"%";vehicleResult_=text.str();log(false,vehicleResult_);}return true;
    }
    if(node.definition.config.contains("vehicle"))return vehicleCommand('E');
    index=node.definition.parent;
  }
  return false;
}
void Desktop::vehicleControls(double seconds,bool ready,const OpenXrSession::Frame* frame){
  auto* runtime=navigator_.current();if(!runtime||!runtime->vehicle())return;
  auto& car=*runtime->vehicle();VehicleInput input;
  ready=ready&&!connection_.active()&&!navigator_.loading()&&!textures_.loading()&&!photoOpen_&&!modalLoops_;
  if(!ready){vehicleNeutral();return;}
  if(!vehicleDriving_||car.exploded()){runtime->setVehicleInput({0,0,1,true});return;}
  const auto key=[&](int first,int second){return walkKeys_[first]||walkKeys_[second];};
  input.throttle=double(key('W',VK_UP))-double(key('S',VK_DOWN));
  input.steering=double(key('D',VK_RIGHT))-double(key('A',VK_LEFT));
  input.handbrake=walkKeys_[VK_SPACE];
  if(frame){
    const bool active=frame->hands[0].selectActive&&frame->hands[1].selectActive&&frame->hands[0].stickActive;
    const bool neutral=active&&frame->hands[0].selectValue<.1f&&frame->hands[1].selectValue<.1f&&std::abs(frame->hands[0].thumbstick[0])<.12f&&std::abs(frame->hands[0].thumbstick[1])<.12f;
    if(!active)vehiclePedalsArmed_=false;
    if(!vehiclePedalsArmed_){
      if(neutral){vehiclePedalsArmed_=true;++vehiclePedalArms_;}
      else{++vehiclePedalSuppressedFrames_;runtime->setVehicleInput({0,0,1,true});return;}
    }
    const auto deadzone=[](double v){return std::isfinite(v)&&std::abs(v)>.12?std::clamp(v,-1.,1.):0.;};
    if(frame->hands[0].stickActive)input.steering=deadzone(frame->hands[0].thumbstick[0]);
    // Select activity is independent of aim pose tracking; neutral NaNs explicitly.
    input.throttle=std::isfinite(frame->hands[1].selectValue)?std::clamp(double(frame->hands[1].selectValue),0.,1.):0.;
    input.brake=std::isfinite(frame->hands[0].selectValue)?std::clamp(double(frame->hands[0].selectValue),0.,1.):0.;
    if(frame->hands[0].stickActive&&frame->hands[0].thumbstick[1]<-.55&&input.throttle<.1)input.throttle=std::max(-1.,double(frame->hands[0].thumbstick[1]));
  }
  const bool manual=std::abs(input.throttle)>.01||std::abs(input.steering)>.01||input.brake>.01||input.handbrake;
  if(vehicleTest_&&manual){vehicleTest_=0;vehicleResult_="Manual driving";}
  if(vehicleTest_){
    vehicleTestTime_+=std::isfinite(seconds)?std::clamp(seconds,0.,.05):0.;
    if(vehicleTest_==1){
      input.throttle=1;
      if(car.telemetry().speedKph>=80||vehicleTestTime_>=14){vehicleBrakeStart_=car.telemetry().distance;vehicleBrakeSpeed_=std::abs(car.telemetry().speedKph);vehicleTest_=2;vehicleResult_="BRAKE TEST / full braking";input.throttle=0;input.brake=1;}
    }else if(vehicleTest_==2){
      input.brake=1;vehicleBrakeMeters_=std::max(0.,car.telemetry().distance-vehicleBrakeStart_);
      if(car.telemetry().speedKph<.432){vehicleTest_=0;input.handbrake=true;std::ostringstream text;text<<std::fixed<<std::setprecision(1)<<"Braking "<<vehicleBrakeSpeed_<<" -> 0 km/h / "<<vehicleBrakeMeters_<<" m";vehicleResult_=text.str();}
    }else{
      input.throttle=1;
      if(car.telemetry().impacts>0||vehicleTestTime_>18){vehicleTest_=0;input.throttle=0;input.brake=1;input.handbrake=true;std::ostringstream text;text<<std::fixed<<std::setprecision(1)<<"Impact "<<car.telemetry().lastImpactSpeedKph<<" km/h / "<<int(car.telemetry().damage*100)<<"% damage";vehicleResult_=text.str();}
    }
  }
  runtime->setVehicleInput(input);
}
void Desktop::vehicleCamera(){
  if(!vehicleDriving_||xr_)return;
  auto* runtime=navigator_.current();if(!runtime||!runtime->vehicle())return;
  const auto pose=runtime->vehicle()->camera(vehicleCockpit_);camera_.jump(pose.eye,pose.target);
}
void Desktop::vehicleVrCamera(const VrPose& head,bool recenter){
  auto* runtime=navigator_.current();if(!vehicleDriving_||!runtime||!runtime->vehicle())return;
  const auto& car=*runtime->vehicle();const auto seat=car.camera(true).eye;const auto f=car.forward();
  if(!vehicleVrAnchored_||recenter){
    vehicleSeatHead_=head;const auto facing=vrRotate(head.orientation,{0,0,-1});
    vehicleSeatYaw_=-std::atan2(-facing[0],-facing[2]);vehicleVrAnchored_=true;
  }
  vrRig_.yaw=std::atan2(-f[0],-f[2])+vehicleSeatYaw_;
  vrRig_.position=sub(seat,vrRotate(vrQuaternionFromYaw(vrRig_.yaw),vehicleSeatHead_.position));
  vrRig_.turnArmed=false;
  const auto expected=add(seat,vrRotate(vrQuaternionFromYaw(vrRig_.yaw),sub(head.position,vehicleSeatHead_.position)));
  const auto difference=sub(vrStageToWorld(vrRig_,head).position,expected);
  vehicleSeatError_=std::max(vehicleSeatError_,std::sqrt(dot(difference,difference)));
  vehicleMaxSpeedKph_=std::max(vehicleMaxSpeedKph_,car.telemetry().speedKph);++vehicleDrivingFrames_;
}
void Desktop::drawVehicleHud(int width,int height){
  const auto* runtime=navigator_.current();if(!runtime||!runtime->vehicle()||textures_.loading())return;
  const auto* text=textures_.text("motor_telemetry");if(!text)return;
  glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_POLYGON_BIT|GL_TEXTURE_BIT);
  glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_LIGHTING);glDisable(GL_CULL_FACE);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
  glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();glOrtho(0,width,0,height,-1,1);
  glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
  const double w=std::min(490.,std::max(270.,width*.43)),h=w/text->aspect;
  glDisable(GL_TEXTURE_2D);glColor4d(.025,.045,.065,.84);glBegin(GL_QUADS);glVertex2d(15,15);glVertex2d(39+w,15);glVertex2d(39+w,39+h);glVertex2d(15,39+h);glEnd();
  glTranslated(27+w/2,27+h/2,0);texturedQuad(*text,w,h);
  glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);glPopAttrib();
}
void Desktop::vehicleSmoke(){
  auto* runtime=navigator_.current();
  const auto fail=[&](const std::string& reason){finishVehicleSmoke(false,reason);};
  const auto elapsed=std::chrono::duration<double>(Clock::now()-vehicleSmokeTime_).count();
  const auto take=[&](const wchar_t* suffix){auto path=vehicleSmokePath;path.replace_extension(suffix);return capture(path);};
  if(Clock::now()-started_>std::chrono::seconds(80)){fail("Vehicle smoke timeout");return;}
  if(!navigator_.error().empty()||!renderError_.empty()){fail(navigator_.error()+renderError_);return;}
  if(navigator_.loading()||textures_.loading())return;
  if(vehicleStage_==9){
    if(runtime||models_.count()||textures_.count()||counters().activeWorlds){fail("Vehicle resources survived Home");return;}
    finishVehicleSmoke(true);return;
  }
  if(!runtime||!runtime->vehicle())return;
  auto& car=*runtime->vehicle();const auto& t=car.telemetry();
  const auto press=[&](WPARAM key){SendMessageW(window_,WM_KEYDOWN,key,0);};
  if(vehicleStage_==0){
    if(frames_<8)return;vehicleSmokeParts_=car.parts().size();
    if(vehicleSmokeParts_<20||models_.count()<5){fail("Vehicle is missing its authored 3D parts");return;}
    if(!take(L".overview.bmp")){fail("Overview capture failed");return;}
    SetFocus(viewport_);press('X');if(!car.exploded()){fail("Native inspect command failed");return;}
    render(false);take(L".assembly.bmp");press('X');press('E');
    if(!vehicleDriving_){fail("Native enter command failed");return;}
    vehicleSmokeStart_=car.position();SendMessageW(viewport_,WM_KEYDOWN,'W',0);vehicleSmokeTime_=Clock::now();vehicleStage_=1;return;
  }
  if(vehicleStage_==1&&elapsed>2.0){
    SendMessageW(viewport_,WM_KEYUP,'W',0);vehicleSmokeSpeed_=std::abs(t.speed);vehicleSmokeDriven_=vehicleSmokeSpeed_>4&&std::hypot(t.position[0]-vehicleSmokeStart_[0],t.position[2]-vehicleSmokeStart_[2])>3;
    if(!vehicleSmokeDriven_){fail("W key did not accelerate and move assembled car");return;}
    vehicleSmokeHeading_=t.heading;SendMessageW(viewport_,WM_KEYDOWN,'D',0);vehicleSmokeTime_=Clock::now();vehicleStage_=2;return;
  }
  if(vehicleStage_==2&&elapsed>.65){
    SendMessageW(viewport_,WM_KEYUP,'D',0);vehicleSmokeTurned_=std::abs(t.heading-vehicleSmokeHeading_)>2;
    if(!vehicleSmokeTurned_){fail("Steering did not change car heading");return;}
    press('C');render(false);take(L".cockpit.bmp");SendMessageW(viewport_,WM_KEYDOWN,VK_SPACE,0);vehicleSmokeTime_=Clock::now();vehicleStage_=3;return;
  }
  if(vehicleStage_==3&&elapsed>1.7){
    SendMessageW(viewport_,WM_KEYUP,VK_SPACE,0);vehicleSmokeBraked_=std::abs(t.speed)<vehicleSmokeSpeed_*.3;
    if(!vehicleSmokeBraked_){fail("Handbrake did not decelerate car");return;}
    SendMessageW(viewport_,WM_KEYDOWN,'W',0);SetFocus(address_);vehicleSmokeTime_=Clock::now();vehicleStage_=4;return;
  }
  if(vehicleStage_==4&&elapsed>.45){
    vehicleSmokeFocus_=!walkKeys_['W']&&std::abs(t.speed)<.2;
    if(!vehicleSmokeFocus_){fail("Focus loss retained acceleration");return;}
    SetFocus(viewport_);press('B');if(vehicleTest_!=3){fail("Crash launch command failed");return;}
    vehicleSmokeTime_=Clock::now();vehicleStage_=5;return;
  }
  if(vehicleStage_==5&&t.impacts>0&&elapsed>1){
    if(std::abs(t.speed)>.2)return;
    vehicleSmokeDamage_=t.damage;vehicleSmokeImpulse_=t.lastImpulse;
    vehicleSmokeCrash_=t.damage>0&&t.lastImpulse>1000;
    if(!vehicleSmokeCrash_){fail("Barrier collision did not damage parts");return;}
    render(false);take(L".impact.bmp");press('X');render(false);take(L".damaged-parts.bmp");
    press('T');if(vehicleTest_!=1){fail("Brake-test launch command failed");return;}
    vehicleSmokeTime_=Clock::now();vehicleStage_=6;return;
  }
  if(vehicleStage_==6&&!vehicleTest_&&elapsed>1){
    if(vehicleBrakeMeters_<1||vehicleBrakeSpeed_<30){fail("Acceleration/braking test did not measure a stopping distance");return;}
    take(L".braking.bmp");press('R');vehicleSmokeReset_=car.telemetry().damage==0&&car.telemetry().detachedParts==0;
    if(!vehicleSmokeReset_){fail("Repair did not restore damaged parts");return;}
    command(Reload);vehicleSmokeTime_=Clock::now();vehicleStage_=7;return;
  }
  if(vehicleStage_==7&&elapsed>.5){
    if(car.telemetry().impacts||car.exploded()||vehicleDriving_){fail("Reload retained previous vehicle state");return;}
    take(L".restored.bmp");command(Home);vehicleStage_=9;return;
  }
}
void Desktop::finishVehicleSmoke(bool okay,const std::string& failure){
  if(!vehicleSmokePath.parent_path().empty())std::filesystem::create_directories(vehicleSmokePath.parent_path());
  if(!okay){auto screenshot=vehicleSmokePath;screenshot.replace_extension(L".failed.bmp");capture(screenshot);}
  const Value report=Value::Map{{"passed",okay},{"failure",failure},{"parts",static_cast<double>(vehicleSmokeParts_)},{"nativeKeyboardDriving",vehicleSmokeDriven_},
    {"steering",vehicleSmokeTurned_},{"braking",vehicleSmokeBraked_},{"focusLossStopsInput",vehicleSmokeFocus_},{"crashDamage",vehicleSmokeCrash_},
    {"impactDamage",vehicleSmokeDamage_},{"impactImpulseNs",vehicleSmokeImpulse_},{"brakingDistanceMeters",vehicleBrakeMeters_},{"reset",vehicleSmokeReset_},
    {"liveModelsAfterHome",static_cast<double>(models_.count())},{"liveTexturesAfterHome",static_cast<double>(textures_.count())},{"headsetVerified",false}};
  std::ofstream out(vehicleSmokePath);out<<report.display()<<'\n';out.close();
  std::cout<<(okay?"Vehicle smoke PASS\n":"Vehicle smoke FAIL: "+failure+"\n");vehicleSmokePath.clear();exitCode_=okay?0:2;DestroyWindow(window_);
}
