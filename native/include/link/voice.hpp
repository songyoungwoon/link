// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
namespace linkworld {
struct VoiceStatus {
  bool enabled=false,connected=false,muted=true,microphoneReady=false;
  std::size_t peers=0;
  float inputLevel=0;
  std::string message;
  std::uint64_t sentFrames=0,receivedFrames=0;
};
// Opt-in browser-owned voice. The host obtains microphone consent before join.
// LINK authenticates membership; libdatachannel protects peer audio with DTLS-SRTP.
// World Scripts never receive microphone samples, peer credentials or signaling.
class VoiceChat {
public:
  VoiceChat();
  ~VoiceChat();
  VoiceChat(const VoiceChat&)=delete;
  VoiceChat& operator=(const VoiceChat&)=delete;
  // Joins muted and inactive. SetActive from current browser focus; only
  // setMuted(false) after an explicit user choice.
  // Socket, device and codec operations are owned by background workers.
  void join(std::string address,std::string token,std::string playerId,bool useAudioDevice=true);
  void leave() noexcept;
  void setActive(bool) noexcept;
  void setMuted(bool) noexcept;
  VoiceStatus status() const;
  // Deterministic device-free integration harness. These are disabled for real
  // audio devices, accept mono48kHz PCM and never expose remote data to Script.
  std::size_t injectPcm(std::span<const float>) noexcept;
  std::size_t takeRenderedPcm(std::span<float>) noexcept;
private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace linkworld
