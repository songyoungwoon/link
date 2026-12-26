// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
void Desktop::toggleVoice(){
 if(voice_.status().enabled){voice_.setActive(false);voice_.leave();pollVoice();return;}
 auto* runtime=navigator_.current();
 if(!runtime||navigator_.loading()||!shared_||sharedObserver_||!shared_->connected())return;
 try{voice_.join(runtime->world().address,shared_->token(),shared_->playerId());pollVoice();voice_.setMuted(false);pollVoice();}
 catch(const std::exception&){vrBrowser_.setError("Voice could not start. Check microphone access and retry.");}
}
void Desktop::toggleVoiceMute(){const auto state=voice_.status();if(state.enabled)voice_.setMuted(!state.muted);pollVoice();}
void Desktop::pollVoice(){
 const bool available=LINK_HAS_VOICE&&shared_&&!sharedObserver_&&shared_->connected()&&navigator_.current()&&!navigator_.loading();
 if(!available&&voice_.status().enabled){voice_.setActive(false);voice_.leave();}
 const bool active=available&&!modalLoops_&&!minimized_&&(xr_?vrInputFocused_:GetForegroundWindow()==window_);
 voice_.setActive(active);const auto state=voice_.status();
 if(!state.enabled&&!state.message.empty())vrBrowser_.setError(state.message);
 vrBrowser_.setVoiceState(available,state.enabled,state.muted,state.message);
}
