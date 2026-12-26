// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "link/voice.hpp"
namespace linkworld {
struct VoiceChat::Impl {};
VoiceChat::VoiceChat():impl_(std::make_unique<Impl>()){}
VoiceChat::~VoiceChat()=default;
void VoiceChat::join(std::string,std::string,std::string,bool){}
void VoiceChat::leave()noexcept{}
void VoiceChat::setActive(bool)noexcept{}
void VoiceChat::setMuted(bool)noexcept{}
VoiceStatus VoiceChat::status()const{VoiceStatus state;state.message="Voice is not included in this build";return state;}
std::size_t VoiceChat::injectPcm(std::span<const float>)noexcept{return 0;}
std::size_t VoiceChat::takeRenderedPcm(std::span<float>)noexcept{return 0;}
} // namespace linkworld
