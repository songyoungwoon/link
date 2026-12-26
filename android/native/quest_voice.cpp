// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "quest_app.hpp"
namespace linkworld::quest {
void App::stopVoice(){
 voicePermissionPending_=false;voicePermissionAddress_.clear();voice_.setActive(false);voice_.leave();browser_.setVoiceState(false,false,true);
}
void App::startVoice(){
 if(!shared_||sharedObserver_||!shared_->connected()||currentAddress_.empty()||!navigator_||navigator_->loading())return;
 try{voice_.join(currentAddress_,shared_->token(),shared_->playerId());voice_.setActive(focused_&&resumed_&&running_);voice_.setMuted(false);}
 catch(const std::exception&){browser_.setError("Voice could not start. Rejoin the world and retry.");}
}
void App::toggleVoice(){
 if(voice_.status().enabled||voicePermissionPending_){stopVoice();return;}
 if(!shared_||sharedObserver_||!shared_->connected()||navigator_->loading())return;
 const auto permission=env_->CallIntMethod(app_->activity->clazz,method("getMicrophonePermissionState","()I"));jniCheck("microphone permission");
 if(permission==1){browser_.setError("");startVoice();return;}
 voicePermissionPending_=true;voicePermissionAddress_=currentAddress_;
 env_->CallVoidMethod(app_->activity->clazz,method("requestMicrophonePermission","()V"));jniCheck("request microphone");
 browser_.setVoiceState(true,true,true,"Allow microphone access in the system dialog");
}
void App::toggleVoiceMute(){const auto state=voice_.status();if(state.enabled)voice_.setMuted(!state.muted);}
void App::pollVoice(){
 const bool available=LINK_HAS_VOICE&&shared_&&!sharedObserver_&&shared_->connected()&&navigator_&&!navigator_->loading()&&!preparing_;
 if(!available){if(voicePermissionPending_||voice_.status().enabled)stopVoice();browser_.setVoiceState(false,false,true);return;}
 if(voicePermissionPending_){
  if(voicePermissionAddress_!=currentAddress_){stopVoice();return;}
  const auto permission=env_->CallIntMethod(app_->activity->clazz,method("getMicrophonePermissionState","()I"));jniCheck("microphone permission result");
  if(permission==1){voicePermissionPending_=false;voicePermissionAddress_.clear();startVoice();}
  else if(permission<0){voicePermissionPending_=false;voicePermissionAddress_.clear();browser_.setError("Microphone permission was denied. Enable it in app settings to use voice.");}
  else return;
 }
 voice_.setActive(focused_&&resumed_&&running_);
 const auto state=voice_.status();
 if(!state.enabled&&!state.message.empty())browser_.setError(state.message);
 browser_.setVoiceState(available,state.enabled,state.muted,state.message);
}
} // namespace linkworld::quest
