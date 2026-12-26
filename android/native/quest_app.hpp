// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <android_native_app_glue.h>
#include <android/asset_manager.h>
#include <android/bitmap.h>
#include <android/log.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <jni.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include "quest_renderer.hpp"
#include "link/loader.hpp"
#include "link/navigation.hpp"
#include "link/remote.hpp"
#include "link/shared.hpp"
#include "link/aim.hpp"
#include "link/voice.hpp"
#include "link/walk.hpp"
#include "link/vr_browser.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
namespace linkworld::quest {
inline constexpr double pi=3.14159265358979323846;
inline void log(const std::string& text,bool error=false){__android_log_write(error?ANDROID_LOG_ERROR:ANDROID_LOG_INFO,"LINKQuest",text.c_str());}
inline void check(XrResult r,const char* op){if(XR_FAILED(r))throw std::runtime_error(std::string(op)+" failed: OpenXR "+std::to_string(r));}
inline void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
inline Vec3 add(Vec3 a,Vec3 b){for(int i=0;i<3;++i)a[i]+=b[i];return a;}
inline Vec3 sub(Vec3 a,Vec3 b){for(int i=0;i<3;++i)a[i]-=b[i];return a;}
inline Vec3 mul(Vec3 a,double n){for(auto& v:a)v*=n;return a;}
inline VrPose pose(const XrPosef& p){return {{p.position.x,p.position.y,p.position.z},{p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w}};}
inline XrPosef identity(){XrPosef p{};p.orientation.w=1;return p;}
inline bool tracked(XrSpaceLocationFlags f){return(f&XR_SPACE_LOCATION_POSITION_VALID_BIT)&&(f&XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)&&(f&XR_SPACE_LOCATION_POSITION_TRACKED_BIT)&&(f&XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT);}
std::string readFile(const std::filesystem::path&);
void writeFile(const std::filesystem::path&,const std::string&);
jstring javaString(JNIEnv*,const std::string&);
struct Edge {bool armed=false,previous=false;bool press(bool active,bool down){if(!active){reset();return false;}if(!armed){if(!down)armed=true;previous=down;return false;}bool result=down&&!previous;previous=down;return result;}void reset(){armed=previous=false;}};
struct Hand {VrPose aim;bool tracked=false,stickActive=false,pressed=false;float trigger=0;std::array<double,2> stick{};};
struct Eye {XrSwapchain chain=XR_NULL_HANDLE;std::vector<XrSwapchainImageOpenGLESKHR> images;GLuint framebuffer=0,depth=0;std::uint32_t width=0,height=0,index=0;bool acquired=false,waited=false;};
struct TextureJob {std::string id,text,color;std::filesystem::path image;bool background=false;double aspect=2;};
// State is confined to Android's native app thread. Networking owns its workers.
class App {
public:
 explicit App(android_app* app):app_(app){}
 ~App(){shutdown();}
 void run();void command(int32_t);
 android_app* app_;JNIEnv* env_=nullptr;bool attached_=false,resumed_=false,done_=false,running_=false,focused_=false;
 EGLDisplay display_=EGL_NO_DISPLAY;EGLConfig config_=nullptr;EGLContext context_=EGL_NO_CONTEXT;EGLSurface surface_=EGL_NO_SURFACE;
 XrInstance instance_=XR_NULL_HANDLE;XrSystemId system_=XR_NULL_SYSTEM_ID;XrSession session_=XR_NULL_HANDLE;XrSessionState state_=XR_SESSION_STATE_UNKNOWN;
 XrSpace space_=XR_NULL_HANDLE,headSpace_=XR_NULL_HANDLE;std::array<XrSpace,2> handSpaces_{};
 XrActionSet actionSet_=XR_NULL_HANDLE;XrAction aim_=XR_NULL_HANDLE,trigger_=XR_NULL_HANDLE,stick_=XR_NULL_HANDLE,menu_=XR_NULL_HANDLE,browserAction_=XR_NULL_HANDLE,spell_=XR_NULL_HANDLE,back_=XR_NULL_HANDLE,recenter_=XR_NULL_HANDLE,haptic_=XR_NULL_HANDLE;
 std::array<XrPath,2> handPaths_{};std::array<Edge,2> triggers_{},menus_{},browsers_{},spells_{},backs_{},recenters_{};
 std::array<Hand,2> hands_{};std::array<Eye,2> eyes_{};Renderer renderer_;VrBrowser browser_;VrPose panel_{{0,1.57,-2.1},{}};GLuint panelTexture_=0;std::size_t panelRevision_=0;
 SpellAim spellAim_;
 VoiceChat voice_;bool voicePermissionPending_=false;std::string voicePermissionAddress_;
 void toggleVoice();void toggleVoiceMute();void startVoice();void stopVoice();void pollVoice();
 std::unique_ptr<Navigator> navigator_;std::unique_ptr<SharedSession> shared_;std::filesystem::path private_,worlds_,sessionPath_;
 bool panelOpen_=true,panelAnchor_=false,resetRig_=true,recenterView_=false,worldArmed_=false,referenceChanged_=false,preparing_=false;VrRig rig_;std::optional<VrPose> lastHead_;std::optional<Vec3> pendingTeleport_;std::optional<double> lastRespawn_;bool firstShared_=true,sharedObserver_=false;
 std::deque<TextureJob> jobs_;std::map<std::string,GLuint> textures_;std::map<std::string,TextureJob> textDefinitions_;std::map<std::string,std::size_t> textureSizes_;std::size_t textureBytes_=0;std::string currentAddress_,savedToken_,lastNavError_;
 XrTime previousTime_=0,referenceChangeTime_=0;std::uint64_t frames_=0;
 void bootstrap();void initializeGraphics();void initializeXr();void initializeActions();void events();void frame();void shutdown() noexcept;
 void extractWorlds();std::string asset(const std::string&,std::size_t);void jniCheck(const char*);jmethodID method(const char*,const char*);GLuint bitmap(jobject);
 void updatePanel();void anchorPanel(const VrPose&);void apply(const VrBrowserCommand&);void open(std::string);void home();void clearWorld();void prepareWorld();void textureStep();void pollShared();void updateViewer(Runtime&,const VrPose&,const std::optional<VrPose>&);
 void resetEdges();XrPath path(const char*);void createAction(XrAction&,const char*,XrActionType);bool boolean(XrAction,std::size_t,Edge&);Hand hand(std::size_t,XrTime);
 void updateWorld(XrTime,double,const VrPose&,bool);void showError(const std::string&);
};
} // namespace linkworld::quest
