// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
// Real loopback signaling and encrypted Opus media, deterministic PCM; no device.
#include "link/voice.hpp"
#include "link/shared.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <thread>
#include <vector>
namespace {
using namespace linkworld;
using Clock=std::chrono::steady_clock;
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
void until(const std::function<bool()>& ready,int seconds,const char* reason,const std::function<std::string()>& diagnostic={}){const auto deadline=Clock::now()+std::chrono::seconds(seconds);while(Clock::now()<deadline){if(ready())return;std::this_thread::sleep_for(std::chrono::milliseconds(20));}throw std::runtime_error(std::string(reason)+(diagnostic?": "+diagnostic():""));}
struct AudioAudit {double energyA=0,energyB=0;std::size_t samplesA=0,samplesB=0;};
AudioAudit exchange(VoiceChat& first,VoiceChat& second,int frames){
  AudioAudit result;std::array<float,960> a{},b{};std::array<float,8192> rendered{};auto next=Clock::now();
  for(int frame=0;frame<frames;++frame){
    for(std::size_t sample=0;sample<a.size();++sample){const auto t=static_cast<double>(frame*960+sample)/48000.;a[sample]=static_cast<float>(.2*std::sin(2*std::numbers::pi*440*t));b[sample]=static_cast<float>(.2*std::sin(2*std::numbers::pi*660*t));}
    first.injectPcm(a);second.injectPcm(b);
    auto count=first.takeRenderedPcm(rendered);for(std::size_t i=0;i<count;++i)result.energyA+=rendered[i]*rendered[i];result.samplesA+=count;
    count=second.takeRenderedPcm(rendered);for(std::size_t i=0;i<count;++i)result.energyB+=rendered[i]*rendered[i];result.samplesB+=count;
    next+=std::chrono::milliseconds(20);std::this_thread::sleep_until(next);
  }
  return result;
}
}
int main(int argc,char** argv){
 try{
  using namespace linkworld;
  if(argc!=3||std::string(argv[1])!="--address")throw std::runtime_error("Usage: link_voice_probe --address link://127.0.0.1:PORT/link-game");
  const std::string address=argv[2];
  SharedSession firstGame(address,"","Voice QA One"),secondGame(address,"","Voice QA Two");
  until([&]{require(firstGame.error().empty()&&secondGame.error().empty(),"Owned game sessions failed");return firstGame.connected()&&secondGame.connected();},6,"Owned game joins timed out");
  VoiceChat first,second;const auto diagnostic=[&]{const auto a=first.status(),b=second.status();return a.message+" / "+b.message+"; connected peers "+std::to_string(a.peers)+"/"+std::to_string(b.peers);};first.join(address,firstGame.token(),firstGame.playerId(),false);second.join(address,secondGame.token(),secondGame.playerId(),false);
  require(first.status().muted&&second.status().muted,"Voice must begin muted before explicit opt-in");first.setActive(true);second.setActive(true);first.setMuted(false);second.setMuted(false);
  until([&]{return first.status().connected&&second.status().connected&&first.status().peers==1&&second.status().peers==1;},12,"Native DTLS-SRTP peers did not connect",diagnostic);
  const auto audit=exchange(first,second,70);
  const auto initialA=first.status(),initialB=second.status();
  if(!(initialA.sentFrames>=20&&initialB.sentFrames>=20&&initialA.receivedFrames>=15&&initialB.receivedFrames>=15))throw std::runtime_error("Native peers did not exchange enough real Opus frames: sent "+std::to_string(initialA.sentFrames)+"/"+std::to_string(initialB.sentFrames)+", decoded "+std::to_string(initialA.receivedFrames)+"/"+std::to_string(initialB.receivedFrames)+"; "+diagnostic());
  require(audit.samplesA>0&&audit.samplesB>0&&std::sqrt(audit.energyA/audit.samplesA)>.01&&std::sqrt(audit.energyB/audit.samplesB)>.01,"Decoded audio did not reach both playback rings");
  first.setMuted(true);exchange(first,second,6);const auto mutedFrames=first.status().sentFrames;exchange(first,second,12);
  require(first.status().sentFrames==mutedFrames,"Muted audio must not be transmitted");
  first.setMuted(false);first.setActive(false);exchange(first,second,6);const auto inactiveFrames=first.status().sentFrames;exchange(first,second,12);
  require(first.status().sentFrames==inactiveFrames,"An unfocused browser must not transmit microphone audio");
  first.setActive(true);exchange(first,second,15);require(first.status().sentFrames>inactiveFrames,"Explicitly reactivated voice must resume");
  second.leave();until([&]{return first.status().peers==0;},4,"Departed voice peer was not cleaned up");
  second.join(address,secondGame.token(),secondGame.playerId(),false);second.setActive(true);second.setMuted(false);
  until([&]{return first.status().peers==1&&second.status().peers==1;},12,"Voice rejoin generation did not reconnect",diagnostic);
  const auto rejoined=exchange(first,second,35);require(second.status().receivedFrames>=10&&rejoined.energyB>.1,"Rejoined peer did not decode fresh audio");
  first.leave();second.leave();require(!first.status().enabled&&!second.status().enabled,"Leaving must immediately disable browser voice");
  std::cout<<"{\"passed\":true,\"realWebRtcMedia\":true,\"headsetVerified\":false,\"audioHardwareVerified\":false,\"defaultMuted\":true,\"twoWayDecodedPcm\":true,\"muteStopsTransmit\":true,\"focusStopsTransmit\":true,\"peerCleanup\":true,\"newGenerationReconnect\":true,\"sentFrames\":"<<initialA.sentFrames+initialB.sentFrames<<",\"receivedFrames\":"<<initialA.receivedFrames+initialB.receivedFrames<<"}\n";
  return 0;
 }catch(const std::exception& error){std::cerr<<"FAIL native voice: "<<error.what()<<'\n';return 1;}
}
