// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "quest_app.hpp"
#include <cstring>
#include <limits>
namespace linkworld::quest {
namespace {
template<class T>T xrValue(XrStructureType type){T value{};value.type=type;return value;}
VrFov fov(const XrFovf& value){return {value.angleLeft,value.angleRight,value.angleUp,value.angleDown};}
std::array<float,16> projection(const XrFovf& value){const auto source=vrProjectionMatrix(fov(value));std::array<float,16> result{};for(std::size_t i=0;i<16;++i)result[i]=static_cast<float>(source.m[i]);return result;}
bool validFov(const XrFovf& f){return std::isfinite(f.angleLeft)&&std::isfinite(f.angleRight)&&std::isfinite(f.angleUp)&&std::isfinite(f.angleDown)&&f.angleLeft<f.angleRight&&f.angleDown<f.angleUp;}
}
void App::initializeGraphics(){
 display_=eglGetDisplay(EGL_DEFAULT_DISPLAY);require(display_!=EGL_NO_DISPLAY,"Could not obtain the Android EGL display.");
 EGLint major=0,minor=0;require(eglInitialize(display_,&major,&minor)==EGL_TRUE,"Could not initialize EGL.");
 require(eglBindAPI(EGL_OPENGL_ES_API)==EGL_TRUE,"Could not select OpenGL ES.");
 const EGLint attributes[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT_KHR,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_DEPTH_SIZE,0,EGL_NONE};
 EGLint count=0;require(eglChooseConfig(display_,attributes,&config_,1,&count)==EGL_TRUE&&count==1,"OpenGL ES 3 EGL configuration is unavailable.");
 const EGLint contextAttributes[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
 context_=eglCreateContext(display_,config_,EGL_NO_CONTEXT,contextAttributes);require(context_!=EGL_NO_CONTEXT,"Could not create the OpenGL ES 3 context.");
 const EGLint surfaceAttributes[]={EGL_WIDTH,1,EGL_HEIGHT,1,EGL_NONE};surface_=eglCreatePbufferSurface(display_,config_,surfaceAttributes);require(surface_!=EGL_NO_SURFACE,"Could not create the EGL maintenance surface.");
 require(eglMakeCurrent(display_,surface_,surface_,context_)==EGL_TRUE,"Could not activate the Android GLES context.");
 renderer_.initialize();const auto* version=glGetString(GL_VERSION);log(std::string("GLES initialized: ")+(version?reinterpret_cast<const char*>(version):"unknown"));
}
XrPath App::path(const char* text){XrPath value=XR_NULL_PATH;check(xrStringToPath(instance_,text,&value),text);return value;}
void App::createAction(XrAction& action,const char* name,XrActionType type){
 auto info=xrValue<XrActionCreateInfo>(XR_TYPE_ACTION_CREATE_INFO);info.actionType=type;std::snprintf(info.actionName,sizeof(info.actionName),"%s",name);std::snprintf(info.localizedActionName,sizeof(info.localizedActionName),"%s",name);info.countSubactionPaths=2;info.subactionPaths=handPaths_.data();check(xrCreateAction(actionSet_,&info,&action),"xrCreateAction");
}
void App::initializeActions(){
 handPaths_={path("/user/hand/left"),path("/user/hand/right")};auto set=xrValue<XrActionSetCreateInfo>(XR_TYPE_ACTION_SET_CREATE_INFO);std::snprintf(set.actionSetName,sizeof(set.actionSetName),"link_world");std::snprintf(set.localizedActionSetName,sizeof(set.localizedActionSetName),"LINK Browser");check(xrCreateActionSet(instance_,&set,&actionSet_),"xrCreateActionSet");
 createAction(aim_,"aim",XR_ACTION_TYPE_POSE_INPUT);createAction(trigger_,"trigger",XR_ACTION_TYPE_FLOAT_INPUT);createAction(stick_,"stick",XR_ACTION_TYPE_VECTOR2F_INPUT);createAction(menu_,"inventory",XR_ACTION_TYPE_BOOLEAN_INPUT);createAction(browserAction_,"browser",XR_ACTION_TYPE_BOOLEAN_INPUT);createAction(spell_,"next_spell",XR_ACTION_TYPE_BOOLEAN_INPUT);createAction(back_,"back",XR_ACTION_TYPE_BOOLEAN_INPUT);createAction(recenter_,"recenter",XR_ACTION_TYPE_BOOLEAN_INPUT);createAction(haptic_,"haptic",XR_ACTION_TYPE_VIBRATION_OUTPUT);
 std::vector<XrActionSuggestedBinding> bindings;const auto bind=[&](XrAction action,const char* name){bindings.push_back({action,path(name)});};
 bind(aim_,"/user/hand/left/input/aim/pose");bind(aim_,"/user/hand/right/input/aim/pose");bind(trigger_,"/user/hand/left/input/trigger/value");bind(trigger_,"/user/hand/right/input/trigger/value");bind(stick_,"/user/hand/left/input/thumbstick");bind(stick_,"/user/hand/right/input/thumbstick");bind(menu_,"/user/hand/left/input/y/click");bind(browserAction_,"/user/hand/right/input/thumbstick/click");bind(spell_,"/user/hand/left/input/thumbstick/click");bind(back_,"/user/hand/right/input/b/click");bind(recenter_,"/user/hand/left/input/x/click");bind(recenter_,"/user/hand/right/input/a/click");bind(haptic_,"/user/hand/left/output/haptic");bind(haptic_,"/user/hand/right/output/haptic");
 auto suggested=xrValue<XrInteractionProfileSuggestedBinding>(XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING);suggested.interactionProfile=path("/interaction_profiles/oculus/touch_controller");suggested.countSuggestedBindings=static_cast<std::uint32_t>(bindings.size());suggested.suggestedBindings=bindings.data();check(xrSuggestInteractionProfileBindings(instance_,&suggested),"xrSuggestInteractionProfileBindings(Touch)");
 auto attach=xrValue<XrSessionActionSetsAttachInfo>(XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO);attach.countActionSets=1;attach.actionSets=&actionSet_;check(xrAttachSessionActionSets(session_,&attach),"xrAttachSessionActionSets");
 for(std::size_t index=0;index<2;++index){auto info=xrValue<XrActionSpaceCreateInfo>(XR_TYPE_ACTION_SPACE_CREATE_INFO);info.action=aim_;info.subactionPath=handPaths_[index];info.poseInActionSpace=identity();check(xrCreateActionSpace(session_,&info,&handSpaces_[index]),"xrCreateActionSpace");}
}
void App::initializeXr(){
 PFN_xrInitializeLoaderKHR initialize=nullptr;check(xrGetInstanceProcAddr(XR_NULL_HANDLE,"xrInitializeLoaderKHR",reinterpret_cast<PFN_xrVoidFunction*>(&initialize)),"xrGetInstanceProcAddr(Android loader)");require(initialize!=nullptr,"Android OpenXR loader initialization is unavailable.");
 auto loader=xrValue<XrLoaderInitInfoAndroidKHR>(XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR);loader.applicationVM=app_->activity->vm;loader.applicationContext=app_->activity->clazz;check(initialize(reinterpret_cast<const XrLoaderInitInfoBaseHeaderKHR*>(&loader)),"xrInitializeLoaderKHR");
 std::uint32_t count=0;check(xrEnumerateInstanceExtensionProperties(nullptr,0,&count,nullptr),"xrEnumerateInstanceExtensionProperties");require(count>0&&count<=512,"OpenXR extension enumeration is invalid.");std::vector<XrExtensionProperties> available(count);for(auto& extension:available)extension=xrValue<XrExtensionProperties>(XR_TYPE_EXTENSION_PROPERTIES);check(xrEnumerateInstanceExtensionProperties(nullptr,count,&count,available.data()),"xrEnumerateInstanceExtensionProperties");
 const char* extensions[]={XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME};for(const auto* required:extensions)require(std::any_of(available.begin(),available.end(),[&](const auto& item){return std::strcmp(item.extensionName,required)==0;}),"The headset runtime lacks Android/OpenGL ES OpenXR support.");
 auto android=xrValue<XrInstanceCreateInfoAndroidKHR>(XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR);android.applicationVM=app_->activity->vm;android.applicationActivity=app_->activity->clazz;
 auto info=xrValue<XrInstanceCreateInfo>(XR_TYPE_INSTANCE_CREATE_INFO);info.next=&android;std::snprintf(info.applicationInfo.applicationName,sizeof(info.applicationInfo.applicationName),"LINK Browser");std::snprintf(info.applicationInfo.engineName,sizeof(info.applicationInfo.engineName),"LINK native");info.applicationInfo.applicationVersion=1;info.applicationInfo.engineVersion=1;info.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);info.enabledExtensionCount=2;info.enabledExtensionNames=extensions;check(xrCreateInstance(&info,&instance_),"xrCreateInstance(Android)");
 auto properties=xrValue<XrInstanceProperties>(XR_TYPE_INSTANCE_PROPERTIES);check(xrGetInstanceProperties(instance_,&properties),"xrGetInstanceProperties");log(std::string("OpenXR runtime: ")+properties.runtimeName);
 auto system=xrValue<XrSystemGetInfo>(XR_TYPE_SYSTEM_GET_INFO);system.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;check(xrGetSystem(instance_,&system,&system_),"xrGetSystem(HMD)");
 PFN_xrGetOpenGLESGraphicsRequirementsKHR getRequirements=nullptr;check(xrGetInstanceProcAddr(instance_,"xrGetOpenGLESGraphicsRequirementsKHR",reinterpret_cast<PFN_xrVoidFunction*>(&getRequirements)),"xrGetInstanceProcAddr(GLES requirements)");require(getRequirements!=nullptr,"OpenXR GLES requirements function is unavailable.");auto requirements=xrValue<XrGraphicsRequirementsOpenGLESKHR>(XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR);check(getRequirements(instance_,system_,&requirements),"xrGetOpenGLESGraphicsRequirementsKHR");GLint glMajor=0,glMinor=0;glGetIntegerv(GL_MAJOR_VERSION,&glMajor);glGetIntegerv(GL_MINOR_VERSION,&glMinor);require(XR_MAKE_VERSION(glMajor,glMinor,0)>=requirements.minApiVersionSupported,"The current GLES context is older than the headset runtime requires.");
 auto graphics=xrValue<XrGraphicsBindingOpenGLESAndroidKHR>(XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR);graphics.display=display_;graphics.config=config_;graphics.context=context_;auto session=xrValue<XrSessionCreateInfo>(XR_TYPE_SESSION_CREATE_INFO);session.next=&graphics;session.systemId=system_;check(xrCreateSession(instance_,&session,&session_),"xrCreateSession(GLES Android)");
 count=0;check(xrEnumerateReferenceSpaces(session_,0,&count,nullptr),"xrEnumerateReferenceSpaces");require(count>0&&count<=32,"OpenXR reference-space enumeration is invalid.");std::vector<XrReferenceSpaceType> spaces(count);check(xrEnumerateReferenceSpaces(session_,count,&count,spaces.data()),"xrEnumerateReferenceSpaces");require(std::find(spaces.begin(),spaces.end(),XR_REFERENCE_SPACE_TYPE_STAGE)!=spaces.end(),"A floor-level Quest boundary is required. Configure your boundary and restart LINK.");
 auto space=xrValue<XrReferenceSpaceCreateInfo>(XR_TYPE_REFERENCE_SPACE_CREATE_INFO);space.poseInReferenceSpace=identity();space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_STAGE;check(xrCreateReferenceSpace(session_,&space,&space_),"xrCreateReferenceSpace(STAGE)");space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_VIEW;check(xrCreateReferenceSpace(session_,&space,&headSpace_),"xrCreateReferenceSpace(VIEW)");
 count=0;check(xrEnumerateEnvironmentBlendModes(instance_,system_,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,0,&count,nullptr),"xrEnumerateEnvironmentBlendModes");require(count>0&&count<=32,"OpenXR blend-mode enumeration is invalid.");std::vector<XrEnvironmentBlendMode> modes(count);check(xrEnumerateEnvironmentBlendModes(instance_,system_,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,count,&count,modes.data()),"xrEnumerateEnvironmentBlendModes");require(std::find(modes.begin(),modes.end(),XR_ENVIRONMENT_BLEND_MODE_OPAQUE)!=modes.end(),"This headset does not provide opaque VR rendering.");
 initializeActions();count=0;check(xrEnumerateViewConfigurationViews(instance_,system_,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,0,&count,nullptr),"xrEnumerateViewConfigurationViews");require(count==2,"LINK requires a two-eye stereo headset.");std::array<XrViewConfigurationView,2> configuration{};for(auto& view:configuration)view=xrValue<XrViewConfigurationView>(XR_TYPE_VIEW_CONFIGURATION_VIEW);check(xrEnumerateViewConfigurationViews(instance_,system_,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,2,&count,configuration.data()),"xrEnumerateViewConfigurationViews");require(count==2,"OpenXR stereo view count changed.");
 count=0;check(xrEnumerateSwapchainFormats(session_,0,&count,nullptr),"xrEnumerateSwapchainFormats");require(count>0&&count<=128,"OpenXR swapchain-format enumeration is invalid.");std::vector<std::int64_t> formats(count);check(xrEnumerateSwapchainFormats(session_,count,&count,formats.data()),"xrEnumerateSwapchainFormats");require(std::find(formats.begin(),formats.end(),GL_RGBA8)!=formats.end(),"Headset runtime does not offer an RGBA8 swapchain.");
 GLint maximum=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maximum);require(maximum>=64,"GLES maximum texture size is invalid.");
 for(std::size_t index=0;index<2;++index){auto& eye=eyes_[index];const auto& recommended=configuration[index];require(recommended.recommendedImageRectWidth>=64&&recommended.recommendedImageRectHeight>=64,"Headset eye dimensions are invalid.");eye.width=std::min<std::uint32_t>(static_cast<std::uint32_t>(std::lround(recommended.recommendedImageRectWidth*.75)),static_cast<std::uint32_t>(maximum));eye.height=std::min<std::uint32_t>(static_cast<std::uint32_t>(std::lround(recommended.recommendedImageRectHeight*.75)),static_cast<std::uint32_t>(maximum));
  auto swapchain=xrValue<XrSwapchainCreateInfo>(XR_TYPE_SWAPCHAIN_CREATE_INFO);swapchain.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_SAMPLED_BIT;swapchain.format=GL_RGBA8;swapchain.sampleCount=1;swapchain.width=eye.width;swapchain.height=eye.height;swapchain.faceCount=swapchain.arraySize=swapchain.mipCount=1;check(xrCreateSwapchain(session_,&swapchain,&eye.chain),"xrCreateSwapchain");
  count=0;check(xrEnumerateSwapchainImages(eye.chain,0,&count,nullptr),"xrEnumerateSwapchainImages");require(count>0&&count<=16,"OpenXR swapchain image count is invalid.");eye.images.resize(count);for(auto& image:eye.images)image=xrValue<XrSwapchainImageOpenGLESKHR>(XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR);check(xrEnumerateSwapchainImages(eye.chain,count,&count,reinterpret_cast<XrSwapchainImageBaseHeader*>(eye.images.data())),"xrEnumerateSwapchainImages");
  glGenFramebuffers(1,&eye.framebuffer);glGenRenderbuffers(1,&eye.depth);require(eye.framebuffer&&eye.depth,"Could not allocate stereo framebuffer resources.");glBindFramebuffer(GL_FRAMEBUFFER,eye.framebuffer);glBindRenderbuffer(GL_RENDERBUFFER,eye.depth);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,static_cast<GLsizei>(eye.width),static_cast<GLsizei>(eye.height));glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,eye.depth);require(glGetError()==GL_NO_ERROR,"Could not allocate stereo depth buffers.");
 }
 glBindFramebuffer(GL_FRAMEBUFFER,0);glBindRenderbuffer(GL_RENDERBUFFER,0);log("Quest standalone OpenXR initialized with STAGE tracking and Touch controls.");
}

void App::resetEdges(){for(auto* group:{&triggers_,&menus_,&browsers_,&spells_,&backs_,&recenters_})for(auto& edge:*group)edge.reset();hands_={};worldArmed_=false;rig_.turnArmed=false;}
void App::events(){
 if(!instance_)return;
 for(;;){auto event=xrValue<XrEventDataBuffer>(XR_TYPE_EVENT_DATA_BUFFER);const auto result=xrPollEvent(instance_,&event);if(result==XR_EVENT_UNAVAILABLE)break;check(result,"xrPollEvent");
  if(event.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING){voice_.setActive(false);done_=true;running_=focused_=false;resetEdges();break;}
  if(event.type==XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING){const auto& change=*reinterpret_cast<const XrEventDataReferenceSpaceChangePending*>(&event);if(change.session==session_&&change.referenceSpaceType==XR_REFERENCE_SPACE_TYPE_STAGE){referenceChanged_=true;referenceChangeTime_=change.changeTime;resetEdges();}continue;}
  if(event.type!=XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED)continue;const auto& change=*reinterpret_cast<const XrEventDataSessionStateChanged*>(&event);if(change.session!=session_)continue;const auto previous=state_;state_=change.state;focused_=state_==XR_SESSION_STATE_FOCUSED&&resumed_;if(!focused_)voice_.setActive(false);if(previous!=state_){resetEdges();log("OpenXR session state "+std::to_string(state_));}
  if(state_==XR_SESSION_STATE_STOPPING){focused_=false;resetEdges();if(running_){check(xrEndSession(session_),"xrEndSession");running_=false;}previousTime_=0;}
  else if(state_==XR_SESSION_STATE_EXITING||state_==XR_SESSION_STATE_LOSS_PENDING){running_=focused_=false;done_=true;}
 }
 if(!running_&&state_==XR_SESSION_STATE_READY&&resumed_&&!done_){auto begin=xrValue<XrSessionBeginInfo>(XR_TYPE_SESSION_BEGIN_INFO);begin.primaryViewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;check(xrBeginSession(session_,&begin),"xrBeginSession");running_=true;previousTime_=0;resetEdges();}
}
bool App::boolean(XrAction action,std::size_t index,Edge& edge){
 if(!focused_||!resumed_){edge.reset();return false;}auto info=xrValue<XrActionStateGetInfo>(XR_TYPE_ACTION_STATE_GET_INFO);info.action=action;info.subactionPath=handPaths_[index];auto value=xrValue<XrActionStateBoolean>(XR_TYPE_ACTION_STATE_BOOLEAN);check(xrGetActionStateBoolean(session_,&info,&value),"xrGetActionStateBoolean");return edge.press(value.isActive==XR_TRUE,value.currentState==XR_TRUE);
}
Hand App::hand(std::size_t index,XrTime time){
 Hand result;if(!focused_||!resumed_){triggers_[index].reset();return result;}auto info=xrValue<XrActionStateGetInfo>(XR_TYPE_ACTION_STATE_GET_INFO);info.subactionPath=handPaths_[index];info.action=aim_;auto aim=xrValue<XrActionStatePose>(XR_TYPE_ACTION_STATE_POSE);check(xrGetActionStatePose(session_,&info,&aim),"xrGetActionStatePose");if(aim.isActive){auto location=xrValue<XrSpaceLocation>(XR_TYPE_SPACE_LOCATION);check(xrLocateSpace(handSpaces_[index],space_,time,&location),"xrLocateSpace(hand aim)");result.aim=pose(location.pose);result.tracked=tracked(location.locationFlags)&&vrValidPose(result.aim);}
 info.action=trigger_;auto trigger=xrValue<XrActionStateFloat>(XR_TYPE_ACTION_STATE_FLOAT);check(xrGetActionStateFloat(session_,&info,&trigger),"xrGetActionStateFloat");const bool active=trigger.isActive==XR_TRUE&&std::isfinite(trigger.currentState);if(active)result.trigger=std::clamp(trigger.currentState,0.f,1.f);const bool down=result.trigger>=(triggers_[index].previous?.40f:.55f);if(!active||!result.tracked)triggers_[index].reset();else if(!triggers_[index].armed&&result.trigger>=.40f)triggers_[index].previous=down;else result.pressed=triggers_[index].press(true,down);
 info.action=stick_;auto stick=xrValue<XrActionStateVector2f>(XR_TYPE_ACTION_STATE_VECTOR2F);check(xrGetActionStateVector2f(session_,&info,&stick),"xrGetActionStateVector2f");result.stickActive=stick.isActive==XR_TRUE&&std::isfinite(stick.currentState.x)&&std::isfinite(stick.currentState.y);if(result.stickActive)result.stick={std::clamp(static_cast<double>(stick.currentState.x),-1.,1.),std::clamp(static_cast<double>(stick.currentState.y),-1.,1.)};return result;
}
void App::updateWorld(XrTime time,double dt,const VrPose& stageHead,bool headTracked){
 if(navigator_->poll()){
  if(navigator_->error().empty()&&navigator_->current())prepareWorld();
  else if(!navigator_->error().empty()&&lastNavError_!=navigator_->error()){lastNavError_=navigator_->error();browser_.setStatus("World connection failed");browser_.setError(lastNavError_);panelOpen_=true;panelAnchor_=false;resetEdges();}
 }
 textureStep();pollShared();auto* runtime=navigator_->current();
 if(runtime&&headTracked){
  if(resetRig_){rig_=vrResetRig(runtime->world(),stageHead);vrCalibrateEyeHeight(rig_,stageHead,runtime->world().eye[1]);resetRig_=false;recenterView_=false;referenceChanged_=referenceChanged_&&time<referenceChangeTime_;lastHead_.reset();log("VR eye-height entry: trackedY="+std::to_string(stageHead.position[1])+" worldY="+std::to_string(vrStageToWorld(rig_,stageHead).position[1]));}
  else if(recenterView_){const auto previous=vrStageToWorld(rig_,stageHead).position;rig_=vrResetRig(runtime->world(),stageHead);const auto reset=vrStageToWorld(rig_,stageHead).position;rig_.position[0]+=previous[0]-reset[0];rig_.position[2]+=previous[2]-reset[2];vrCalibrateEyeHeight(rig_,stageHead,runtime->world().eye[1]);recenterView_=false;panelAnchor_=false;lastHead_.reset();worldArmed_=false;log("VR eye-height recenter: trackedY="+std::to_string(stageHead.position[1])+" worldY="+std::to_string(vrStageToWorld(rig_,stageHead).position[1]));}
  else if(referenceChanged_&&time>=referenceChangeTime_&&lastHead_){const auto oldForward=vrRotate(lastHead_->orientation,{0,0,-1}),newForward=vrRotate(stageHead.orientation,{0,0,-1});rig_.yaw=std::atan2(-oldForward[0],-oldForward[2])-std::atan2(-newForward[0],-newForward[2]);rig_.position=sub(lastHead_->position,vrRotate(vrQuaternionFromYaw(rig_.yaw),stageHead.position));rig_.turnArmed=false;referenceChanged_=false;}
  if(pendingTeleport_){const auto current=vrStageToWorld(rig_,stageHead).position;rig_.position[0]+=(*pendingTeleport_)[0]-current[0];rig_.position[2]+=(*pendingTeleport_)[2]-current[2];pendingTeleport_.reset();lastHead_.reset();worldArmed_=false;}
 }
 if(!runtime&&headTracked&&referenceChanged_&&time>=referenceChangeTime_){panelAnchor_=false;referenceChanged_=false;}
 const bool inputReady=focused_&&resumed_&&headTracked;
 if(inputReady){hands_[0]=hand(0,time);hands_[1]=hand(1,time);}else resetEdges();
 auto worldHead=runtime?vrStageToWorld(rig_,stageHead):stageHead;
 if(inputReady){
  const bool recenterLeft=boolean(recenter_,0,recenters_[0]),recenterRight=boolean(recenter_,1,recenters_[1]);
  if(recenterLeft||recenterRight){if(runtime)recenterView_=true;panelAnchor_=false;resetEdges();}
  if(boolean(browserAction_,1,browsers_[1])&&runtime&&!navigator_->loading()&&!preparing_){
   if(panelOpen_)apply({VrBrowserCommand::Kind::Resume,{}});else {browser_.showToolbar(currentAddress_);panelOpen_=true;panelAnchor_=false;resetEdges();}
  }
  if(boolean(back_,1,backs_[1])){
   if(browser_.keyboardOpen())browser_.setEditing(false);
   else if(runtime&&panelOpen_&&!navigator_->loading()&&!preparing_)apply({VrBrowserCommand::Kind::Resume,{}});
   else if(runtime){browser_.showToolbar(currentAddress_);panelOpen_=true;panelAnchor_=false;resetEdges();}
   else done_=true;
  }
 }
 if(panelOpen_){
  worldArmed_=false;if(headTracked&&!panelAnchor_)anchorPanel(worldHead);std::string hovered;
  if(inputReady){for(std::size_t index=0;index<2;++index)if(hands_[index].tracked){const auto aim=runtime?vrStageToWorld(rig_,hands_[index].aim):hands_[index].aim;VrRay ray{aim.position,vrRotate(aim.orientation,{0,0,-1})};if(auto point=vrBrowserRayHit(ray,panel_)){const auto hit=browser_.hit(point->u,point->v);if(hit){hovered=*hit;if(hands_[index].pressed){const auto next=browser_.activate(*hit);if(next)apply(*next);worldArmed_=false;break;}}}}}
  browser_.setHovered(hovered);if(navigator_->current()&&headTracked)lastHead_=worldHead;updatePanel();return;
 }
 if(!runtime||preparing_||navigator_->loading()||!headTracked)return;
 const bool ready=inputReady&&(!shared_||sharedObserver_||!firstShared_);
 if(!worldArmed_){bool neutral=true;for(const auto& input:hands_)if(input.trigger>.1f||(input.stickActive&&(std::abs(input.stick[0])>.18||std::abs(input.stick[1])>.18)))neutral=false;if(ready&&neutral)worldArmed_=true;}
 const bool controls=ready&&worldArmed_;VrInput input;input.focused=controls;input.headTracked=headTracked;input.moveActive=hands_[0].stickActive;input.turnActive=hands_[1].stickActive;input.move=hands_[0].stick;input.turn=hands_[1].stick[0];vrAdvanceRig(rig_,runtime->world(),stageHead,input,dt);worldHead=vrStageToWorld(rig_,stageHead);
 if(controls&&lastHead_)if(const auto* portal=enteredPortal(runtime->world(),lastHead_->position,worldHead.position)){open(resolvePortalAddress(portal->address,currentAddress_,worlds_));updatePanel();return;}if(headTracked)lastHead_=worldHead;
 std::optional<VrPose> weapon;if(hands_[1].tracked)weapon=vrCompose(vrStageToWorld(rig_,hands_[1].aim),{{0,-.04,-.12},{0,0,0,1}});updateViewer(*runtime,worldHead,weapon);
 if(controls){if(boolean(menu_,0,menus_[0]))runtime->input("menu","controller");if(boolean(spell_,0,spells_[0]))runtime->input("spell_next","controller");}
 else {menus_[0].reset();spells_[0].reset();}
 if(ready)runtime->update(dt);
 updateViewer(*runtime,worldHead,weapon);
 if(controls){for(std::size_t index=0;index<2;++index)if(hands_[index].tracked&&hands_[index].pressed){updateViewer(*runtime,worldHead,weapon);const auto aim=vrStageToWorld(rig_,hands_[index].aim);VrRay ray{aim.position,vrRotate(aim.orientation,{0,0,-1})};double distance=12;const auto id=raycast(*runtime,ray,&distance);log(std::string("VR trigger ")+(index==1?"right":"left")+" hit="+(id.empty()?"none":id)+" interaction="+std::to_string(!id.empty()&&distance<=12&&runtime->hasInteraction(id)));bool interacted=false;if(!id.empty()&&distance<=12&&runtime->hasInteraction(id)){runtime->interact(id);interacted=true;}else if(index==1)interacted=runtime->input("primary","controller");if(interacted){auto feedback=xrValue<XrHapticActionInfo>(XR_TYPE_HAPTIC_ACTION_INFO);feedback.action=haptic_;feedback.subactionPath=handPaths_[index];auto vibration=xrValue<XrHapticVibration>(XR_TYPE_HAPTIC_VIBRATION);vibration.duration=25000000;vibration.frequency=XR_FREQUENCY_UNSPECIFIED;vibration.amplitude=.25f;(void)xrApplyHapticFeedback(session_,&feedback,reinterpret_cast<const XrHapticBaseHeader*>(&vibration));}}}
 for(auto& [id,text]:runtime->takeTextChanges()){const auto found=textDefinitions_.find(id);if(found==textDefinitions_.end())continue;auto job=found->second;job.text=std::move(text);jobs_.erase(std::remove_if(jobs_.begin(),jobs_.end(),[&](const auto& queued){return queued.id==id;}),jobs_.end());jobs_.push_back(std::move(job));}
}

void App::frame(){
 if(!running_)return;
 auto wait=xrValue<XrFrameWaitInfo>(XR_TYPE_FRAME_WAIT_INFO);auto timing=xrValue<XrFrameState>(XR_TYPE_FRAME_STATE);check(xrWaitFrame(session_,&wait,&timing),"xrWaitFrame");auto begin=xrValue<XrFrameBeginInfo>(XR_TYPE_FRAME_BEGIN_INFO);check(xrBeginFrame(session_,&begin),"xrBeginFrame");bool begun=true;bool render=false;
 std::array<XrView,2> views{};for(auto& view:views)view=xrValue<XrView>(XR_TYPE_VIEW);
 const auto finish=[&](bool submit,bool reportErrors){
  if(!begun)return;glBindFramebuffer(GL_FRAMEBUFFER,0);bool complete=true;XrResult failure=XR_SUCCESS;
  for(const auto& eye:eyes_)complete=complete&&eye.acquired&&eye.waited;if(eyes_[0].waited||eyes_[1].waited)glFlush();
  for(auto& eye:eyes_)if(eye.acquired&&eye.waited){auto release=xrValue<XrSwapchainImageReleaseInfo>(XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO);const auto result=xrReleaseSwapchainImage(eye.chain,&release);if(XR_SUCCEEDED(result)){eye.acquired=false;eye.waited=false;}else if(XR_SUCCEEDED(failure))failure=result;}
  std::array<XrCompositionLayerProjectionView,2> projections{};for(std::size_t index=0;index<2;++index){auto& target=projections[index];target=xrValue<XrCompositionLayerProjectionView>(XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW);target.pose=views[index].pose;target.fov=views[index].fov;target.subImage.swapchain=eyes_[index].chain;target.subImage.imageRect.extent={static_cast<int32_t>(eyes_[index].width),static_cast<int32_t>(eyes_[index].height)};}
  auto layer=xrValue<XrCompositionLayerProjection>(XR_TYPE_COMPOSITION_LAYER_PROJECTION);layer.space=space_;layer.viewCount=2;layer.views=projections.data();const auto* header=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);auto end=xrValue<XrFrameEndInfo>(XR_TYPE_FRAME_END_INFO);end.displayTime=timing.predictedDisplayTime;end.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;if(submit&&render&&complete&&XR_SUCCEEDED(failure)&&!done_){end.layerCount=1;end.layers=&header;}const auto result=xrEndFrame(session_,&end);begun=false;if(result==XR_ERROR_SESSION_LOST||result==XR_ERROR_INSTANCE_LOST||result==XR_SESSION_LOSS_PENDING)done_=true;if(reportErrors){check(failure,"xrReleaseSwapchainImage");check(result,"xrEndFrame");}
 };
 try{
  const auto duration=previousTime_>0&&timing.predictedDisplayTime>=previousTime_?timing.predictedDisplayTime-previousTime_:timing.predictedDisplayPeriod;const auto dt=std::clamp(static_cast<double>(duration)*1e-9,0.,.05);previousTime_=timing.predictedDisplayTime;
  auto head=xrValue<XrSpaceLocation>(XR_TYPE_SPACE_LOCATION);check(xrLocateSpace(headSpace_,space_,timing.predictedDisplayTime,&head),"xrLocateSpace(head)");const auto stageHead=pose(head.pose);const bool headTracked=tracked(head.locationFlags)&&vrValidPose(stageHead);
  auto locate=xrValue<XrViewLocateInfo>(XR_TYPE_VIEW_LOCATE_INFO);locate.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;locate.displayTime=timing.predictedDisplayTime;locate.space=space_;auto state=xrValue<XrViewState>(XR_TYPE_VIEW_STATE);std::uint32_t count=0;check(xrLocateViews(session_,&locate,&state,2,&count,views.data()),"xrLocateViews");
  render=timing.shouldRender==XR_TRUE&&count==2&&(state.viewStateFlags&XR_VIEW_STATE_POSITION_VALID_BIT)&&(state.viewStateFlags&XR_VIEW_STATE_ORIENTATION_VALID_BIT);for(const auto& view:views)render=render&&vrValidPose(pose(view.pose))&&validFov(view.fov);
  focused_=state_==XR_SESSION_STATE_FOCUSED&&resumed_;
  if(focused_){const XrActiveActionSet active{actionSet_,XR_NULL_PATH};auto sync=xrValue<XrActionsSyncInfo>(XR_TYPE_ACTIONS_SYNC_INFO);sync.countActiveActionSets=1;sync.activeActionSets=&active;const auto result=xrSyncActions(session_,&sync);if(result==XR_SESSION_NOT_FOCUSED){focused_=false;voice_.setActive(false);resetEdges();}else check(result,"xrSyncActions");}
  else resetEdges();
  updateWorld(timing.predictedDisplayTime,dt,stageHead,headTracked);
  if(done_)render=false;
  if(render){
   for(auto& eye:eyes_){
    if(!eye.acquired){auto acquire=xrValue<XrSwapchainImageAcquireInfo>(XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO);check(xrAcquireSwapchainImage(eye.chain,&acquire,&eye.index),"xrAcquireSwapchainImage");eye.acquired=true;eye.waited=false;require(eye.index<eye.images.size(),"OpenXR returned an invalid swapchain image index.");}
    if(!eye.waited){auto imageWait=xrValue<XrSwapchainImageWaitInfo>(XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO);imageWait.timeout=50000000;const auto result=xrWaitSwapchainImage(eye.chain,&imageWait);if(result==XR_TIMEOUT_EXPIRED){render=false;break;}check(result,"xrWaitSwapchainImage");eye.waited=true;}
   }
  }else {
   // A timed-out acquire stays owned until a successful wait. Never release an
   // image without waiting and never acquire a replacement while one is held.
   for(auto& eye:eyes_)if(eye.acquired&&!eye.waited){auto imageWait=xrValue<XrSwapchainImageWaitInfo>(XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO);imageWait.timeout=0;const auto result=xrWaitSwapchainImage(eye.chain,&imageWait);if(result==XR_SUCCESS)eye.waited=true;else if(result!=XR_TIMEOUT_EXPIRED)check(result,"xrWaitSwapchainImage(drain)");}
  }
  if(render){
   auto* runtime=navigator_->current();const bool drawWorld=runtime&&!preparing_&&!navigator_->loading();
   for(std::size_t index=0;index<2;++index){auto& eye=eyes_[index];require(eye.acquired&&eye.waited,"Stereo image ownership is incomplete.");glBindFramebuffer(GL_FRAMEBUFFER,eye.framebuffer);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,eye.images[eye.index].image,0);const GLenum draw=GL_COLOR_ATTACHMENT0;glDrawBuffers(1,&draw);require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"The OpenXR eye framebuffer is incomplete.");const auto camera=runtime?vrStageToWorld(rig_,pose(views[index].pose)):pose(views[index].pose);renderer_.begin(camera,projection(views[index].fov),static_cast<int>(eye.width),static_cast<int>(eye.height),drawWorld?runtime->world().background:"#07141C");if(drawWorld)renderer_.world(*runtime);if(drawWorld&&!panelOpen_&&focused_&&headTracked)renderer_.aim(spellAim_);if(panelOpen_&&panelTexture_)renderer_.panel(panelTexture_,panel_);
    if(focused_&&headTracked)for(std::size_t handIndex=0;handIndex<hands_.size();++handIndex)if(const auto& input=hands_[handIndex];input.tracked&&!(handIndex==1&&!panelOpen_&&spellAim_.valid)){const auto aim=runtime?vrStageToWorld(rig_,input.aim):input.aim;const VrRay ray{aim.position,vrRotate(aim.orientation,{0,0,-1})};double distance=5;if(panelOpen_){if(auto point=vrBrowserRayHit(ray,panel_)){distance=point->distance;}}else if(drawWorld){distance=12;(void)raycast(*runtime,ray,&distance);}renderer_.ray(ray,distance,true);}
    require(glGetError()==GL_NO_ERROR,"OpenGL ES reported an error during stereo rendering.");
   }
  }
  finish(render,true);++frames_;
 }catch(...){finish(false,false);throw;}
}
void App::shutdown() noexcept {
 voice_.setActive(false);voice_.leave();
 resetEdges();focused_=running_=false;
 try{
  if(display_!=EGL_NO_DISPLAY&&context_!=EGL_NO_CONTEXT)eglMakeCurrent(display_,surface_,surface_,context_);
  if(shared_){shared_->stop();shared_.reset();}
  if(context_!=EGL_NO_CONTEXT){try{clearWorld();}catch(...){}if(panelTexture_){renderer_.releaseTexture(panelTexture_);panelTexture_=0;}renderer_.shutdown();}
  if(navigator_){navigator_->stop();navigator_.reset();}
  for(auto& eye:eyes_){
   if(eye.acquired&&!eye.waited&&eye.chain){auto wait=xrValue<XrSwapchainImageWaitInfo>(XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO);wait.timeout=0;if(xrWaitSwapchainImage(eye.chain,&wait)==XR_SUCCESS)eye.waited=true;}
   if(eye.acquired&&eye.waited&&eye.chain){auto release=xrValue<XrSwapchainImageReleaseInfo>(XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO);(void)xrReleaseSwapchainImage(eye.chain,&release);}eye.acquired=eye.waited=false;
   if(eye.framebuffer){glDeleteFramebuffers(1,&eye.framebuffer);eye.framebuffer=0;}if(eye.depth){glDeleteRenderbuffers(1,&eye.depth);eye.depth=0;}if(eye.chain){(void)xrDestroySwapchain(eye.chain);eye.chain=XR_NULL_HANDLE;}eye.images.clear();
  }
  for(auto& space:handSpaces_)if(space){(void)xrDestroySpace(space);space=XR_NULL_HANDLE;}if(headSpace_){(void)xrDestroySpace(headSpace_);headSpace_=XR_NULL_HANDLE;}if(space_){(void)xrDestroySpace(space_);space_=XR_NULL_HANDLE;}if(session_){(void)xrDestroySession(session_);session_=XR_NULL_HANDLE;}if(actionSet_){(void)xrDestroyActionSet(actionSet_);actionSet_=XR_NULL_HANDLE;}if(instance_){(void)xrDestroyInstance(instance_);instance_=XR_NULL_HANDLE;}
  if(display_!=EGL_NO_DISPLAY){eglMakeCurrent(display_,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);if(surface_!=EGL_NO_SURFACE){eglDestroySurface(display_,surface_);surface_=EGL_NO_SURFACE;}if(context_!=EGL_NO_CONTEXT){eglDestroyContext(display_,context_);context_=EGL_NO_CONTEXT;}eglTerminate(display_);display_=EGL_NO_DISPLAY;}
 }catch(...){log("Quest shutdown encountered a resource error",true);}
 if(attached_&&app_&&app_->activity&&app_->activity->vm){app_->activity->vm->DetachCurrentThread();attached_=false;env_=nullptr;}
}
void App::run(){
 bootstrap();
 while(!done_&&!app_->destroyRequested&&(!app_->window||!resumed_)){int events=0;android_poll_source* source=nullptr;const int result=ALooper_pollOnce(100,nullptr,&events,reinterpret_cast<void**>(&source));if(result>=0&&source)source->process(app_,source);}
 if(done_||app_->destroyRequested)return;
 initializeGraphics();initializeXr();if(!currentAddress_.empty())open(currentAddress_);
 while(!done_&&!app_->destroyRequested){
  int messages=0;android_poll_source* source=nullptr;int result=0;bool first=true;
  while((result=ALooper_pollOnce(first&&!running_?100:0,nullptr,&messages,reinterpret_cast<void**>(&source)))>=0){first=false;if(source)source->process(app_,source);if(done_||app_->destroyRequested)break;}
  if(done_||app_->destroyRequested)break;events();pollVoice();if(running_)frame();
 }
 if(!app_->destroyRequested)ANativeActivity_finish(app_->activity);shutdown();
}
} // namespace linkworld::quest
