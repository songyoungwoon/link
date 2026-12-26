#include "link/interaction.hpp"
// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "quest_app.hpp"
#include "link/text.hpp"
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace linkworld::quest {
namespace {
constexpr std::size_t maxTextureBytes=96u*1024u*1024u;
bool tokenOkay(const std::string& token){return !token.empty()&&token.size()<=256&&std::all_of(token.begin(),token.end(),[](unsigned char c){return c>=33&&c<=126;});}
Value::Map sessionTokens(const std::filesystem::path& file){
  try{
    std::error_code error;const auto bytes=std::filesystem::file_size(file,error);if(error||bytes>65536)return {};
    std::ifstream input(file,std::ios::binary);if(!input)return {};std::string body((std::istreambuf_iterator<char>(input)),{});if(body.size()>65536)return {};Cursor cursor(lex(body,"private LINK profile"));auto value=cursor.value();if(!cursor.done())return {};auto tokens=value.map();if(tokens.size()>128)return {};
    for(auto at=tokens.begin();at!=tokens.end();)if(!std::holds_alternative<std::string>(at->second.data)||!tokenOkay(at->second.string()))at=tokens.erase(at);else ++at;
    return tokens;
  }catch(...){return {};}
}
std::string readToken(const std::filesystem::path& file,const std::string& key){auto tokens=sessionTokens(file);const auto value=tokens.find(key);return value==tokens.end()?std::string{}:value->second.string();}
void saveToken(const std::filesystem::path& file,const std::string& key,const std::string& token){
  if(!tokenOkay(token))throw std::runtime_error("Invalid private player credential");
  auto tokens=sessionTokens(file);if(tokens.size()>=128&&!tokens.contains(key))tokens.erase(tokens.begin());tokens.insert_or_assign(key,token);const auto body=Value(tokens).display();if(body.size()>65536)throw std::runtime_error("Private player profile exceeds its storage limit");
  std::filesystem::create_directories(file.parent_path());const auto temporary=file.string()+".tmp";
  const int fd=::open(temporary.c_str(),O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC|O_NOFOLLOW,0600);if(fd<0)throw std::runtime_error("Cannot create private player profile");
  bool okay=true;std::size_t offset=0;while(offset<body.size()){const auto count=::write(fd,body.data()+offset,body.size()-offset);if(count<0&&errno==EINTR)continue;if(count<=0){okay=false;break;}offset+=static_cast<std::size_t>(count);}
  if(okay&&::fsync(fd)!=0)okay=false;if(::close(fd)!=0)okay=false;
  if(!okay||::rename(temporary.c_str(),file.c_str())!=0){::unlink(temporary.c_str());throw std::runtime_error("Cannot save private player profile");}
}
class LocalRef {
public:
  LocalRef(JNIEnv* env,jobject value):env_(env),value_(value){}~LocalRef(){if(value_)env_->DeleteLocalRef(value_);}LocalRef(const LocalRef&)=delete;LocalRef& operator=(const LocalRef&)=delete;
  jobject get() const{return value_;}
private:JNIEnv* env_;jobject value_;
};
std::string sessionKey(const std::string& address){const auto remote=parseRemoteLink(address);return remote.authority()+"/"+remote.world;}
Vec3 euler(const VrPose& poseValue){
  const auto right=vrRotate(poseValue.orientation,{1,0,0}),up=vrRotate(poseValue.orientation,{0,1,0}),back=vrRotate(poseValue.orientation,{0,0,1});const auto yaw=std::asin(std::clamp(back[0],-1.,1.));double pitch=0,roll=0;
  if(std::abs(std::cos(yaw))>1e-6){pitch=std::atan2(-back[1],back[2]);roll=std::atan2(-up[0],right[0]);}else pitch=std::atan2(right[1],up[1]);return {pitch*180/pi,yaw*180/pi,roll*180/pi};
}
} // namespace

void App::clearWorld(){
  spellAim_={};
  stopVoice();
  // Called before the Navigator runtime is stopped/replaced, and also while a
  // new runtime is active during preparation. Do not stop Navigator here.
  if(navigator_&&navigator_->current())navigator_->current()->setActionSink({});
  if(shared_){shared_->stop();shared_.reset();}
  sharedObserver_=false;firstShared_=true;lastRespawn_.reset();pendingTeleport_.reset();savedToken_.clear();
  jobs_.clear();textDefinitions_.clear();preparing_=false;
  for(const auto& [id,texture]:textures_){(void)id;renderer_.releaseTexture(texture);}textures_.clear();textureSizes_.clear();textureBytes_=0;renderer_.clearWorld();
  currentAddress_.clear();lastHead_.reset();resetRig_=true;worldArmed_=false;
}
void App::home(){
  clearWorld();if(navigator_)navigator_->stop();browser_.showHome();panelOpen_=true;panelAnchor_=false;lastNavError_.clear();resetEdges();
}
void App::open(std::string address){
  if(address.empty()||address.size()>VrBrowser::addressBytes){showError("Enter a complete LINK address");return;}
  clearWorld();navigator_->stop();browser_.setEditing(false);browser_.setAddress(address);browser_.setStatus("Connecting to world...",true);panelOpen_=true;panelAnchor_=false;lastNavError_.clear();resetEdges();navigator_->request(std::move(address));
}
void App::apply(const VrBrowserCommand& commandValue){
  switch(commandValue.kind){
    case VrBrowserCommand::Kind::Open:open(commandValue.address);break;
    case VrBrowserCommand::Kind::Home:home();break;
    case VrBrowserCommand::Kind::Reload:{const auto address=!currentAddress_.empty()?currentAddress_:commandValue.address;if(!address.empty())open(address);break;}
    case VrBrowserCommand::Kind::Resume:if(navigator_&&navigator_->current()&&!navigator_->loading()&&!preparing_){panelOpen_=false;panelAnchor_=false;worldArmed_=false;resetEdges();}break;
    case VrBrowserCommand::Kind::Cancel:if(navigator_)navigator_->cancel();jobs_.clear();preparing_=false;browser_.setStatus("Connection cancelled");browser_.setEditing(false);panelOpen_=true;break;
    case VrBrowserCommand::Kind::ToggleVoice:toggleVoice();break;
    case VrBrowserCommand::Kind::ToggleVoiceMute:toggleVoiceMute();break;
    case VrBrowserCommand::Kind::StopVr:done_=true;break;
  }
}
void App::prepareWorld(){
  clearWorld();auto* runtime=navigator_->current();if(!runtime)return;currentAddress_=runtime->world().address;resetRig_=true;worldArmed_=false;lastHead_.reset();browser_.setAddress(currentAddress_);
  const auto& nodes=runtime->nodes();
  for(std::size_t i=0;i<nodes.size();++i){const auto& node=nodes[i].definition;if(node.kind!=Kind::Element)continue;
    if(!node.image.empty()){
      const auto found=runtime->world().images.find(node.image);if(found==runtime->world().images.end())throw std::runtime_error("World image resource is missing");TextureJob job;job.id=node.id;job.image=found->second;jobs_.push_back(std::move(job));
    }else if(!node.text.empty()){
      const auto material=runtime->material(i);TextureJob job;job.id=node.id;job.text=node.text;job.color=material.color;job.background=material.textBackground;job.aspect=node.geometry.size[0]/std::max(.001,node.geometry.size[1]);textDefinitions_.insert_or_assign(job.id,job);jobs_.push_back(std::move(job));
    }
  }
  const auto& extensions=runtime->world().extensions;sharedObserver_=std::find(extensions.begin(),extensions.end(),"npc-travel-v1")!=extensions.end();const bool multiplayer=std::find(extensions.begin(),extensions.end(),"shared-state-v1")!=extensions.end();
  if(sharedObserver_||multiplayer){
    // Parsing rejects local addresses and fixes the exact credential authority.
    const auto key=sessionKey(currentAddress_);
    if(sharedObserver_)shared_=std::make_unique<SharedSession>(currentAddress_,"","Quest Explorer",SharedProfile::NpcTravel);
    else {savedToken_=readToken(sessionPath_,key);shared_=std::make_unique<SharedSession>(currentAddress_,savedToken_,"Quest Explorer");runtime->setActionSink([this,runtime](const std::string& action,Value::Map payload){const bool delivered=navigator_&&navigator_->current()==runtime&&shared_&&!sharedObserver_&&shared_->sendAction(action,std::move(payload));if(delivered)log("World action queued: "+action);return delivered;});}
    firstShared_=true;lastRespawn_.reset();pendingTeleport_.reset();
  }
  preparing_=!jobs_.empty();
  if(preparing_){browser_.setStatus("Preparing world textures...",true);panelOpen_=true;}
  else {browser_.showToolbar(currentAddress_);panelOpen_=false;panelAnchor_=false;resetEdges();}
}
void App::textureStep(){
  if(jobs_.empty())return;const bool initial=preparing_;auto job=std::move(jobs_.front());jobs_.pop_front();
  try{
    jobject value=nullptr;
    if(!job.image.empty()){
      LocalRef path(env_,javaString(env_,job.image.string()));value=env_->CallObjectMethod(app_->activity->clazz,method("loadImage","(Ljava/lang/String;)Landroid/graphics/Bitmap;"),path.get());
    }else{
      LocalRef text(env_,javaString(env_,job.text.empty()?" ":job.text)),color(env_,javaString(env_,job.color.empty()?"#FFFFFF":job.color));value=env_->CallObjectMethod(app_->activity->clazz,method("renderText","(Ljava/lang/String;Ljava/lang/String;ZD)Landroid/graphics/Bitmap;"),text.get(),color.get(),job.background?JNI_TRUE:JNI_FALSE,static_cast<jdouble>(job.aspect));
    }
    LocalRef image(env_,value);jniCheck("World texture rasterization");if(!image.get())throw std::runtime_error("World texture could not be decoded");AndroidBitmapInfo info{};if(AndroidBitmap_getInfo(env_,image.get(),&info)!=ANDROID_BITMAP_RESULT_SUCCESS||!info.width||!info.height||info.width>4096||info.height>4096)throw std::runtime_error("World texture dimensions exceed the Quest profile");
    const auto bytes=static_cast<std::size_t>(info.width)*info.height*4;const auto oldSize=textureSizes_.find(job.id);const auto replaced=oldSize==textureSizes_.end()?0:oldSize->second;
    // Account for the old texture during replacement: both exist until upload
    // succeeds, so the actual peak is also bounded, not only the final sum.
    if(bytes>maxTextureBytes||textureBytes_>maxTextureBytes-bytes)throw std::runtime_error("World texture memory exceeds the 96 MiB Quest profile");
    const auto texture=bitmap(image.get());if(!texture)throw std::runtime_error("World texture upload failed");
    const auto old=textures_.find(job.id);if(old!=textures_.end())renderer_.releaseTexture(old->second);textures_.insert_or_assign(job.id,texture);textureSizes_.insert_or_assign(job.id,bytes);textureBytes_=textureBytes_-replaced+bytes;renderer_.setNodeTexture(job.id,texture);
    if(job.image.empty()&&textDefinitions_.contains(job.id))textDefinitions_[job.id]=job;
    if(initial&&jobs_.empty()){
      preparing_=false;browser_.showToolbar(currentAddress_);panelOpen_=false;panelAnchor_=false;worldArmed_=false;resetEdges();
    }
  }catch(const std::exception&){
    // A bad image does not terminate the Android activity or leak JNI refs.
    // Preserve existing successful textures and make navigation available.
    jobs_.clear();preparing_=false;showError("A world texture could not be prepared within the Quest resource limits");
  }
}
void App::pollShared(){
  if(!shared_||!navigator_||!navigator_->current())return;auto* runtime=navigator_->current();
  try{
    if(auto snapshot=shared_->poll()){
      if(sharedObserver_){if(!preparing_)browser_.setStatus("Connected to NPC world");}
      else {
        const auto& self=snapshot->at("self").map();const auto respawn=self.at("respawn").number();
        if(firstShared_||!lastRespawn_||respawn!=*lastRespawn_){pendingTeleport_=valueVec3(self.at("position"));lastHead_.reset();firstShared_=false;lastRespawn_=respawn;worldArmed_=false;}
      }
      runtime->setSharedState(std::move(*snapshot));
    }
    if(!sharedObserver_){const auto token=shared_->token();if(!token.empty()&&token!=savedToken_){saveToken(sessionPath_,sessionKey(currentAddress_),token);savedToken_=token;}}
    if(!shared_->error().empty()){
      // Stop() and this generic UI message deliberately avoid printing any
      // protocol payload or player bearer credential to Android logcat.
      runtime->setActionSink({});shared_->stop();shared_.reset();worldArmed_=false;showError("Shared-world connection ended. Reopen the world to reconnect.");
    }
  }catch(const std::exception&){runtime->setActionSink({});if(shared_){shared_->stop();shared_.reset();}worldArmed_=false;showError("Shared-world state or private profile storage failed. Reopen the world to reconnect.");}
}
void App::updateViewer(Runtime& runtime,const VrPose& head,const std::optional<VrPose>& weapon){
  const auto forward=vrRotate(head.orientation,{0,0,-1}),right=vrRotate(head.orientation,{1,0,0}),up=vrRotate(head.orientation,{0,1,0});const auto angles=euler(head);
  auto weaponPosition=add(head.position,add(mul(forward,.55),add(mul(right,.28),mul(up,-.27))));auto weaponAngles=Vec3{angles[0]+30,angles[1],angles[2]-20};auto weaponForward=forward;
  if(weapon){weaponPosition=weapon->position;weaponAngles=euler(*weapon);weaponForward=vrRotate(weapon->orientation,{0,0,-1});}
  const auto pointer=weapon?vrTransformPoint(*weapon,{0,.04,.12}):head.position;
  const bool aimReady=focused_&&resumed_&&running_&&worldArmed_&&weapon.has_value()&&!panelOpen_&&!preparing_&&!navigator_->loading();
  double pointerDistance=12;const auto pointerHit=raycast(runtime,VrRay{pointer,weaponForward},&pointerDistance);
  const bool pointingUi=!pointerHit.empty()&&pointerDistance<=12&&isUiInteraction(runtime,pointerHit);
  spellAim_=spellAim(runtime,VrRay{pointer,weaponForward},aimReady&&!pointingUi);
  if(spellAim_.valid)weaponForward=spellAim_.direction;
  runtime.setViewerState({{"position",vecValue(head.position)},{"rotation",vecValue(angles)},{"forward",vecValue(forward)},{"weaponPosition",vecValue(weaponPosition)},{"weaponRotation",vecValue(weaponAngles)},{"weaponForward",vecValue(weaponForward)}});
  // The XR frame must apply pending authoritative spawn/respawn before any
  // pose is sent. Otherwise a stale entry pose can overwrite the saved spawn.
  if(shared_&&!sharedObserver_&&!firstShared_&&!pendingTeleport_)shared_->updatePose(head.position,std::atan2(-forward[0],-forward[2])*180/pi);
}
} // namespace linkworld::quest
