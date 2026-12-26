// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "link/voice.hpp"
#include "link/remote.hpp"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include <rtc/rtc.hpp>
#include <opus.h>
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#include <miniaudio.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <limits>
#include <map>
#include <mutex>
#include <numbers>
#include <optional>
#include <string_view>
#include <vector>
#include <set>
#include <stop_token>
#include <thread>
#include <utility>
namespace linkworld {
namespace {
using Clock=std::chrono::steady_clock;
using Json=nlohmann::json;
constexpr std::size_t bodyLimit=32768,pcmCapacity=8192,frameSamples=960;
constexpr int sampleRate=48000;
constexpr std::uint8_t joinMessage=32,joinedMessage=33,stepMessage=34,stateMessage=35,leaveMessage=36,failMessage=37;
struct VoiceError:std::runtime_error{using std::runtime_error::runtime_error;};
[[noreturn]] void fail(const char* text){throw VoiceError(text);}
bool playerOkay(const std::string& value){return !value.empty()&&value.size()<=64&&std::all_of(value.begin(),value.end(),[](unsigned char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-';});}
void keys(const Json& value,std::initializer_list<const char*> names){if(!value.is_object()||value.size()!=names.size())fail("Voice response shape is invalid.");for(auto name:names)if(!value.contains(name))fail("Voice response is incomplete.");}
std::string text(const Json& value,const char* key,std::size_t limit,bool empty=false){if(!value.contains(key)||!value.at(key).is_string())fail("Voice response text is invalid.");const auto result=value.at(key).get<std::string>();if((!empty&&result.empty())||result.size()>limit||result.find('\0')!=std::string::npos)fail("Voice response text exceeds its limit.");return result;}
Json parseJson(const std::string& body){
  try{
    std::vector<std::set<std::string>> objects;std::size_t values=0;
    auto callback=[&](int depth,Json::parse_event_t event,Json& parsed){
      if(depth>16||++values>4096)fail("Voice JSON budget exceeded.");
      if(event==Json::parse_event_t::object_start)objects.emplace_back();
      else if(event==Json::parse_event_t::object_end){if(objects.empty())fail("Voice JSON is invalid.");objects.pop_back();}
      else if(event==Json::parse_event_t::key){if(objects.empty()||!objects.back().insert(parsed.get<std::string>()).second)fail("Voice JSON contains duplicate fields.");}
      return true;
    };
    return Json::parse(body,callback);
  }catch(...){fail("Voice returned malformed or excessive JSON.");}
}
struct Participant {std::string playerId,sessionId;};
bool sessionOkay(const std::string& value){return value.size()==32&&std::all_of(value.begin(),value.end(),[](unsigned char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});}
std::vector<Participant> peerList(const Json& value,const std::string& self){
  if(!value.is_array()||value.size()>7)fail("Voice participant limit exceeded.");
  std::vector<Participant> result;std::set<std::string> seen;
  for(const auto& item:value){keys(item,{"playerId","sessionId"});auto id=text(item,"playerId",64),epoch=text(item,"sessionId",32);if(!playerOkay(id)||id==self||!sessionOkay(epoch)||!seen.insert(id).second)fail("Voice participant is invalid.");result.push_back({std::move(id),std::move(epoch)});}return result;
}
std::uint32_t readU32(const char* bytes){std::uint32_t value=0;for(int i=0;i<4;++i)value=(value<<8)|static_cast<unsigned char>(bytes[i]);return value;}
void writeU32(char* bytes,std::uint32_t value){for(int i=3;i>=0;--i){bytes[i]=static_cast<char>(value&255);value>>=8;}}
std::array<char,16> header(std::uint8_t type,std::uint32_t id,std::size_t length){std::array<char,16> bytes{'L','I','N','K',0,1,static_cast<char>(type),0};writeU32(bytes.data()+8,id);writeU32(bytes.data()+12,static_cast<std::uint32_t>(length));return bytes;}
#ifdef _WIN32
using Socket=SOCKET;constexpr Socket invalidSocket=INVALID_SOCKET;
int socketError(){return WSAGetLastError();}bool wouldBlock(int code){return code==WSAEWOULDBLOCK||code==WSAEINPROGRESS||code==WSAEALREADY;}
void closeSocket(Socket value){closesocket(value);}
#else
using Socket=int;constexpr Socket invalidSocket=-1;
int socketError(){return errno;}bool wouldBlock(int code){return code==EWOULDBLOCK||code==EAGAIN||code==EINPROGRESS||code==EALREADY;}
void closeSocket(Socket value){::close(value);}
#endif
struct Signaling {
  RemoteLink remote;Socket socket=invalidSocket;
#ifdef _WIN32
  bool winsock=false;
#endif
  void checkpoint(std::stop_token stop,Clock::time_point deadline){if(stop.stop_requested())fail("Voice session stopped.");if(Clock::now()>=deadline)fail("Voice connection timed out.");}
  void waitReady(bool writing,Clock::time_point deadline,std::stop_token stop){
    for(;;){checkpoint(stop,deadline);fd_set reads,writes,errors;FD_ZERO(&reads);FD_ZERO(&writes);FD_ZERO(&errors);if(writing)FD_SET(socket,&writes);else FD_SET(socket,&reads);FD_SET(socket,&errors);
      const auto remaining=std::chrono::duration_cast<std::chrono::microseconds>(deadline-Clock::now()).count();timeval timeout{};timeout.tv_usec=static_cast<long>(std::clamp<std::int64_t>(remaining,1,50000));
#ifdef _WIN32
      const int result=::select(0,&reads,&writes,&errors,&timeout);
#else
      const int result=::select(socket+1,&reads,&writes,&errors,&timeout);
#endif
      if(result<0){
#ifndef _WIN32
        if(errno==EINTR)continue;
#endif
        fail("Voice socket wait failed.");}
      checkpoint(stop,deadline);if(FD_ISSET(socket,&errors))fail("Voice TCP connection failed.");if(result)return;
    }
  }
  void sendAll(std::string_view body,Clock::time_point deadline,std::stop_token stop){
    std::size_t offset=0;while(offset<body.size()){checkpoint(stop,deadline);
#ifdef _WIN32
      const auto count=::send(socket,body.data()+offset,static_cast<int>(body.size()-offset),0);
#else
#ifdef MSG_NOSIGNAL
      constexpr int flags=MSG_NOSIGNAL;
#else
      constexpr int flags=0;
#endif
      const auto count=::send(socket,body.data()+offset,body.size()-offset,flags);
#endif
      if(count<0){const auto code=socketError();
#ifndef _WIN32
        if(code==EINTR)continue;
#endif
        if(wouldBlock(code)){waitReady(true,deadline,stop);continue;}fail("Voice send failed.");}
      if(count==0)fail("Voice server disconnected.");offset+=static_cast<std::size_t>(count);
    }
  }
  void receiveAll(char* target,std::size_t size,Clock::time_point deadline,std::stop_token stop){
    std::size_t offset=0;while(offset<size){checkpoint(stop,deadline);
#ifdef _WIN32
      const auto count=::recv(socket,target+offset,static_cast<int>(size-offset),0);
#else
      const auto count=::recv(socket,target+offset,size-offset,0);
#endif
      if(count<0){const auto code=socketError();
#ifndef _WIN32
        if(code==EINTR)continue;
#endif
        if(wouldBlock(code)){waitReady(false,deadline,stop);continue;}fail("Voice receive failed.");}
      if(count==0)fail("Voice server disconnected.");offset+=static_cast<std::size_t>(count);
    }
  }
  void sendFrame(std::uint8_t type,std::uint32_t request,const Json& payload,Clock::time_point deadline,std::stop_token stop){const auto body=payload.dump();if(body.size()>bodyLimit)fail("Voice request exceeds its byte budget.");const auto bytes=header(type,request,body.size());sendAll({bytes.data(),bytes.size()},deadline,stop);sendAll(body,deadline,stop);}
  Json receiveFrame(std::uint8_t expected,std::uint32_t request,Clock::time_point deadline,std::stop_token stop){
    std::array<char,16> bytes{};receiveAll(bytes.data(),bytes.size(),deadline,stop);
    if(std::string_view(bytes.data(),4)!="LINK"||bytes[4]!=0||bytes[5]!=1||bytes[7]!=0||readU32(bytes.data()+8)!=request)fail("Voice response header or request ID is invalid.");
    const auto type=static_cast<std::uint8_t>(bytes[6]);const auto size=readU32(bytes.data()+12);
    if(expected==joinedMessage&&request==0&&type==21&&size&&size<=bodyLimit)fail("This server does not support voice yet. Restart the updated LINK Game server.");
    if((type!=expected&&type!=failMessage)||!size||size>bodyLimit)fail("Voice response type or size is invalid.");
    std::string body(size,'\0');receiveAll(body.data(),body.size(),deadline,stop);auto result=parseJson(body);
    if(type==failMessage)fail("Voice server rejected the session. Rejoin the game and voice.");return result;
  }
  void connect(std::stop_token stop){
    const auto deadline=Clock::now()+std::chrono::seconds(4);checkpoint(stop,deadline);
#ifdef _WIN32
    WSADATA data{};if(WSAStartup(MAKEWORD(2,2),&data))fail("Voice socket initialization failed.");winsock=true;
#endif
    socket=::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(socket==invalidSocket)fail("Voice could not create a socket.");
#ifdef _WIN32
    u_long enabled=1;if(ioctlsocket(socket,FIONBIO,&enabled)!=0)fail("Voice could not configure a nonblocking socket.");
#else
    const auto flags=fcntl(socket,F_GETFL,0);if(flags<0||fcntl(socket,F_SETFL,flags|O_NONBLOCK)<0)fail("Voice could not configure a nonblocking socket.");
    if(socket>=FD_SETSIZE)fail("Voice socket exceeds select capacity.");
#ifdef SO_NOSIGPIPE
    const int noSignal=1;setsockopt(socket,SOL_SOCKET,SO_NOSIGPIPE,&noSignal,sizeof(noSignal));
#endif
#endif
    const int noDelay=1;
#ifdef _WIN32
    if(setsockopt(socket,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&noDelay),sizeof(noDelay))!=0)fail("Voice socket configuration failed.");
#else
    if(setsockopt(socket,IPPROTO_TCP,TCP_NODELAY,&noDelay,sizeof(noDelay))!=0)fail("Voice socket configuration failed.");
#endif
    sockaddr_in endpoint{};endpoint.sin_family=AF_INET;endpoint.sin_port=htons(remote.port);
#ifdef _WIN32
    if(InetPtonA(AF_INET,remote.host.c_str(),&endpoint.sin_addr)!=1)fail("Voice requires a numeric IPv4 address.");
#else
    if(inet_pton(AF_INET,remote.host.c_str(),&endpoint.sin_addr)!=1)fail("Voice requires a numeric IPv4 address.");
#endif
    if(::connect(socket,reinterpret_cast<const sockaddr*>(&endpoint),sizeof(endpoint))!=0){if(!wouldBlock(socketError()))fail("Voice TCP connection failed.");waitReady(true,deadline,stop);int error=0;
#ifdef _WIN32
      int size=sizeof(error);if(getsockopt(socket,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&error),&size)!=0||error)fail("Voice TCP connection failed.");
#else
      socklen_t size=sizeof(error);if(getsockopt(socket,SOL_SOCKET,SO_ERROR,&error,&size)!=0||error)fail("Voice TCP connection failed.");
#endif
    }
  }
  void close(std::uint32_t nextId) noexcept {
    if(socket!=invalidSocket){const auto leave=header(leaveMessage,nextId,0);
#ifdef _WIN32
      (void)::send(socket,leave.data(),static_cast<int>(leave.size()),0);::shutdown(socket,SD_BOTH);
#else
#ifdef MSG_NOSIGNAL
      (void)::send(socket,leave.data(),leave.size(),MSG_NOSIGNAL);
#else
      (void)::send(socket,leave.data(),leave.size(),0);
#endif
      ::shutdown(socket,SHUT_RDWR);
#endif
      closeSocket(socket);socket=invalidSocket;}
#ifdef _WIN32
    if(winsock){WSACleanup();winsock=false;}
#endif
  }
};

// Single producer / single consumer: device callbacks never allocate or take a lock.
struct PcmRing {
  std::array<float,pcmCapacity> data{};
  alignas(64) std::atomic<std::uint64_t> read{0},written{0};
  std::size_t push(std::span<const float> samples) noexcept {
    const auto w=written.load(std::memory_order_relaxed),r=read.load(std::memory_order_acquire);
    const auto count=std::min(samples.size(),pcmCapacity-static_cast<std::size_t>(w-r));
    for(std::size_t i=0;i<count;++i)data[(w+i)%pcmCapacity]=std::isfinite(samples[i])?std::clamp(samples[i],-1.f,1.f):0.f;
    written.store(w+count,std::memory_order_release);return count;
  }
  std::size_t pop(std::span<float> samples) noexcept {
    const auto r=read.load(std::memory_order_relaxed),w=written.load(std::memory_order_acquire);
    const auto count=std::min(samples.size(),static_cast<std::size_t>(w-r));
    for(std::size_t i=0;i<count;++i)samples[i]=data[(r+i)%pcmCapacity];
    read.store(r+count,std::memory_order_release);return count;
  }
  std::size_t available() const noexcept {return static_cast<std::size_t>(written.load(std::memory_order_acquire)-read.load(std::memory_order_relaxed));}
  // Only called by the consumer, including device playback while inactive.
  void discard() noexcept {read.store(written.load(std::memory_order_acquire),std::memory_order_release);}
};
struct EncodedFrame {rtc::binary bytes;std::uint32_t timestamp=0;};
struct Peer {
  std::string id,sessionId;std::shared_ptr<rtc::PeerConnection> connection;std::shared_ptr<rtc::Track> track;
  std::atomic<bool> connected=false,closed=false;
  std::mutex incomingMutex;std::deque<EncodedFrame> incoming;
  // Decoder and jitter state are used exclusively by the media worker.
  OpusDecoder* decoder=nullptr;std::vector<EncodedFrame> jitter;
  std::optional<std::uint32_t> expected;int missing=0;Clock::time_point receivedAt{};
  bool remoteReady=false;std::vector<rtc::Candidate> earlyCandidates;
  ~Peer(){if(decoder)opus_decoder_destroy(decoder);}
};
struct State {
  std::atomic<bool> stopped=false,active=false,muted=true,online=false,microphoneReady=false,signalOverflow=false;
  std::atomic<float> level=0;
  std::atomic<std::uint64_t> sent=0,received=0;
  bool device=true;
  mutable std::mutex mutex;std::string message="Connecting voice...";
  std::vector<std::shared_ptr<Peer>> peers;std::deque<Json> signals;
  PcmRing capture,playback;
  void note(std::string value){std::lock_guard lock(mutex);message=std::move(value);}
  void enqueue(Json value){if(stopped.load())return;std::lock_guard lock(mutex);if(signals.size()>=64){signalOverflow=true;return;}signals.push_back(std::move(value));}
};
void captureAudio(ma_device* device,void*,const void* input,ma_uint32 count){
  auto* state=static_cast<State*>(device->pUserData);
  if(input&&!state->stopped.load()&&state->active.load()&&!state->muted.load())state->capture.push({static_cast<const float*>(input),count});
}
void playbackAudio(ma_device* device,void* output,const void*,ma_uint32 count){
  auto* state=static_cast<State*>(device->pUserData);auto target=std::span<float>(static_cast<float*>(output),count);
  std::fill(target.begin(),target.end(),0.f);
  if(state->stopped.load()||!state->active.load()){state->playback.discard();return;}
  state->playback.pop(target);
}
void closePeer(const std::shared_ptr<Peer>& peer) noexcept {
  peer->closed=true;peer->connected=false;
  try{if(peer->track){peer->track->resetCallbacks();peer->track->close();}if(peer->connection){peer->connection->resetCallbacks();peer->connection->close();}}catch(...){}
}
std::shared_ptr<Peer> createPeer(const std::shared_ptr<State>& state,const std::string& self,const std::string& id,const std::string& sessionId,const std::vector<std::string>& servers){
  auto peer=std::make_shared<Peer>();peer->id=id;peer->sessionId=sessionId;
  rtc::Configuration config;config.disableAutoNegotiation=true;config.forceMediaTransport=true;
  for(const auto& server:servers)config.iceServers.emplace_back(server);
  auto pc=std::make_shared<rtc::PeerConnection>(config);peer->connection=pc;
  const auto weakState=std::weak_ptr<State>(state);const auto weakPeer=std::weak_ptr<Peer>(peer);
  pc->onLocalDescription([weakState,weakPeer,id,sessionId](rtc::Description description){if(auto peer=weakPeer.lock();peer&&!peer->closed.load())if(auto current=weakState.lock())current->enqueue({{"to",id},{"sessionId",sessionId},{"kind","sdp"},{"type",description.typeString()},{"sdp",std::string(description)}});});
  pc->onLocalCandidate([weakState,weakPeer,id,sessionId](rtc::Candidate candidate){if(auto peer=weakPeer.lock();peer&&!peer->closed.load())if(auto current=weakState.lock())current->enqueue({{"to",id},{"sessionId",sessionId},{"kind","candidate"},{"candidate",std::string(candidate)},{"mid",candidate.mid()}});});
  pc->onStateChange([weakPeer](rtc::PeerConnection::State value){if(auto current=weakPeer.lock()){current->connected=value==rtc::PeerConnection::State::Connected;if(value==rtc::PeerConnection::State::Failed||value==rtc::PeerConnection::State::Closed)current->closed=true;}});
  rtc::Description::Audio audio("audio",rtc::Description::Direction::SendRecv);
  audio.addOpusCodec(111,"minptime=10;useinbandfec=1;stereo=0;sprop-stereo=0");
  const auto ssrc=static_cast<std::uint32_t>(std::hash<std::string>{}(self)|1u);
  audio.addSSRC(ssrc,self,"link-voice",self);
  peer->track=pc->addTrack(audio);
  auto packetConfig=std::make_shared<rtc::RtpPacketizationConfig>(ssrc,self,111,sampleRate);
  auto packetizer=std::make_shared<rtc::OpusRtpPacketizer>(packetConfig);
  // Incoming media traverses this chain in reverse: RTCP must inspect RTP
  // headers before the depacketizer removes them.
  packetizer->addToChain(std::make_shared<rtc::OpusRtpDepacketizer>());
  packetizer->addToChain(std::make_shared<rtc::RtcpReceivingSession>());
  packetizer->addToChain(std::make_shared<rtc::RtcpSrReporter>(packetConfig));
  peer->track->setMediaHandler(packetizer);
  peer->track->onFrame([weakPeer](rtc::binary data,rtc::FrameInfo info){
    if(data.empty()||data.size()>1275)return;
    if(auto current=weakPeer.lock()){if(current->closed.load())return;std::lock_guard lock(current->incomingMutex);if(current->incoming.size()>=12)current->incoming.pop_front();current->incoming.push_back({std::move(data),info.timestamp});}
  });
  return peer;
}
void resetDecode(Peer& peer){peer.jitter.clear();peer.expected.reset();peer.missing=0;if(peer.decoder)opus_decoder_ctl(peer.decoder,OPUS_RESET_STATE);}
void receiveAudio(Peer& peer,std::span<float> output,const std::shared_ptr<State>& state){
  std::deque<EncodedFrame> arrived;{std::lock_guard lock(peer.incomingMutex);arrived.swap(peer.incoming);}
  for(auto& frame:arrived){
    if(peer.expected){const auto delta=static_cast<std::int32_t>(frame.timestamp-*peer.expected);if(delta<0)continue;if(delta>sampleRate){resetDecode(peer);}}
    if(peer.jitter.size()>=12)resetDecode(peer);
    if(std::none_of(peer.jitter.begin(),peer.jitter.end(),[&](const auto& old){return old.timestamp==frame.timestamp;}))peer.jitter.push_back(std::move(frame));
  }
  if(!peer.expected){if(peer.jitter.size()<2)return;const auto first=std::min_element(peer.jitter.begin(),peer.jitter.end(),[](const auto& a,const auto& b){return static_cast<std::int32_t>(a.timestamp-b.timestamp)<0;});peer.expected=first->timestamp;}
  if(!peer.decoder){int error=0;peer.decoder=opus_decoder_create(sampleRate,1,&error);if(!peer.decoder||error!=OPUS_OK)return;}
  const auto found=std::find_if(peer.jitter.begin(),peer.jitter.end(),[&](const auto& frame){return frame.timestamp==*peer.expected;});
  int count=0;
  if(found!=peer.jitter.end()){
    count=opus_decode_float(peer.decoder,reinterpret_cast<const unsigned char*>(found->bytes.data()),static_cast<opus_int32>(found->bytes.size()),output.data(),static_cast<int>(output.size()),0);
    peer.jitter.erase(found);peer.missing=0;if(count>0){state->received.fetch_add(1);peer.receivedAt=Clock::now();}
  }else if(++peer.missing<=3)count=opus_decode_float(peer.decoder,nullptr,0,output.data(),static_cast<int>(output.size()),0);
  if(count<0)std::fill(output.begin(),output.end(),0.f);
  *peer.expected+=static_cast<std::uint32_t>(frameSamples);
  peer.jitter.erase(std::remove_if(peer.jitter.begin(),peer.jitter.end(),[&](const auto& frame){return static_cast<std::int32_t>(frame.timestamp-*peer.expected)<0;}),peer.jitter.end());
  if(peer.missing>3)resetDecode(peer);
}

struct Session {
  std::shared_ptr<State> state=std::make_shared<State>();
  RemoteLink remote;std::string token,id;
  std::jthread signaling,media;std::mutex wakeMutex;std::condition_variable wake;
  Session(RemoteLink endpoint,std::string bearer,std::string player,bool device):remote(std::move(endpoint)),token(std::move(bearer)),id(std::move(player)){state->device=device;}
  void begin(){signaling=std::jthread([this](std::stop_token stop){signalLoop(stop);});media=std::jthread([this](std::stop_token stop){mediaLoop(stop);});}
  void requestStop() noexcept {state->stopped=true;state->active=false;state->muted=true;signaling.request_stop();media.request_stop();wake.notify_all();}
  void stop() noexcept {requestStop();if(signaling.joinable())signaling.join();if(media.joinable())media.join();}
  ~Session(){stop();}
  void synchronizePeers(const std::vector<Participant>& participants,const std::vector<std::string>& servers){
    std::vector<std::shared_ptr<Peer>> peers,removed;
    {std::lock_guard lock(state->mutex);peers=state->peers;}
    peers.erase(std::remove_if(peers.begin(),peers.end(),[&](const auto& peer){if(std::none_of(participants.begin(),participants.end(),[&](const auto& person){return person.playerId==peer->id&&person.sessionId==peer->sessionId;})){removed.push_back(peer);return true;}return false;}),peers.end());
    for(const auto& peer:removed)closePeer(peer);
    for(const auto& other:participants)if(std::none_of(peers.begin(),peers.end(),[&](const auto& peer){return peer->id==other.playerId;})){
      auto peer=createPeer(state,id,other.playerId,other.sessionId,servers);peers.push_back(peer);
      // Exactly one participant initiates per pair; this avoids simultaneous offers.
      if(id<other.playerId)peer->connection->setLocalDescription(rtc::Description::Type::Offer);
    }
    {std::lock_guard lock(state->mutex);state->peers=std::move(peers);}
  }
  void acceptMessages(const Json& messages){
    if(!messages.is_array()||messages.size()>64)fail("Voice signal inbox exceeds its budget.");
    std::vector<std::shared_ptr<Peer>> peers;{std::lock_guard lock(state->mutex);peers=state->peers;}
    for(const auto& message:messages){
      const auto from=text(message,"from",64),epoch=text(message,"sessionId",32),kind=text(message,"kind",16);
      const auto found=std::find_if(peers.begin(),peers.end(),[&](const auto& peer){return peer->id==from&&peer->sessionId==epoch;});
      if(found==peers.end())continue;
      if(kind=="sdp"){
        keys(message,{"from","sessionId","kind","type","sdp"});const auto type=text(message,"type",8),sdp=text(message,"sdp",12288);
        if((type!="offer"&&type!="answer")||(type=="offer"&&from>id)||(type=="answer"&&from<id))fail("Voice offer direction is invalid.");
        (*found)->connection->setRemoteDescription(rtc::Description(sdp,type));
        (*found)->remoteReady=true;for(const auto& early:(*found)->earlyCandidates)(*found)->connection->addRemoteCandidate(early);(*found)->earlyCandidates.clear();
        if(type=="offer")(*found)->connection->setLocalDescription(rtc::Description::Type::Answer);
      }else if(kind=="candidate"){
        keys(message,{"from","sessionId","kind","candidate","mid"});const auto candidate=text(message,"candidate",2048,true),mid=text(message,"mid",64,true);if(candidate.empty())continue;if(mid.empty())fail("Voice ICE candidate is missing its media identifier.");
        if((*found)->remoteReady)(*found)->connection->addRemoteCandidate(rtc::Candidate(candidate,mid));else{if((*found)->earlyCandidates.size()>=32)fail("Voice early candidate limit exceeded.");(*found)->earlyCandidates.emplace_back(candidate,mid);}
      }else fail("Voice signal kind is unsupported.");
    }
  }
  void signalLoop(std::stop_token stop) noexcept {
    Signaling wire;wire.remote=remote;std::uint32_t nextId=1;
    try{
      wire.connect(stop);auto deadline=Clock::now()+std::chrono::seconds(4);
      wire.sendFrame(joinMessage,0,{{"version",1},{"world",remote.world},{"playerId",id},{"token",token}},deadline,stop);
      auto joined=wire.receiveFrame(joinedMessage,0,deadline,stop);keys(joined,{"playerId","sessionId","peers","iceServers"});
      if(!sessionOkay(text(joined,"sessionId",32)))fail("Voice session identity is invalid.");
      if(text(joined,"playerId",64)!=id)fail("Voice identity does not match the game.");
      std::vector<std::string> servers;const auto& ice=joined.at("iceServers");if(!ice.is_array()||ice.size()>8)fail("Voice ICE server limit exceeded.");
      for(const auto& value:ice){if(!value.is_string())fail("Voice ICE server is invalid.");auto url=value.get<std::string>();if(url.empty()||url.size()>2048||url.find('\0')!=std::string::npos||(!url.starts_with("stun:")&&!url.starts_with("turn:")&&!url.starts_with("turns:")))fail("Voice ICE server is invalid.");servers.push_back(std::move(url));}
      synchronizePeers(peerList(joined.at("peers"),id),servers);state->online=true;state->note("Voice connected");
      auto next=Clock::now()+std::chrono::milliseconds(67);
      while(!stop.stop_requested()){
        {std::unique_lock lock(wakeMutex);wake.wait_until(lock,next,[&]{return stop.stop_requested();});}if(stop.stop_requested())break;
        if(state->signalOverflow.load())fail("Voice signaling queue overflowed. Rejoin voice.");
        Json messages=Json::array();std::size_t bytes=32;
        {std::lock_guard lock(state->mutex);while(!state->signals.empty()&&messages.size()<16){const auto& front=state->signals.front();if(std::none_of(state->peers.begin(),state->peers.end(),[&](const auto& peer){return !peer->closed.load()&&peer->id==front.at("to").get<std::string>()&&peer->sessionId==front.at("sessionId").get<std::string>();})){state->signals.pop_front();continue;}const auto size=front.dump().size();if(size>bodyLimit-64)fail("Voice signal exceeds its byte limit.");if(bytes+size>bodyLimit-64)break;bytes+=size+1;messages.push_back(std::move(state->signals.front()));state->signals.pop_front();}}
        const auto sent=Clock::now();deadline=sent+std::chrono::seconds(2);
        wire.sendFrame(stepMessage,nextId,{{"messages",std::move(messages)}},deadline,stop);
        const auto received=wire.receiveFrame(stateMessage,nextId,deadline,stop);keys(received,{"peers","messages"});
        synchronizePeers(peerList(received.at("peers"),id),servers);acceptMessages(received.at("messages"));
        if(nextId==std::numeric_limits<std::uint32_t>::max())fail("Voice request sequence exhausted.");++nextId;next=sent+std::chrono::milliseconds(67);
      }
    }catch(const VoiceError& error){if(!stop.stop_requested())state->note(error.what());}
    catch(...){if(!stop.stop_requested())state->note("Voice negotiation failed. Rejoin voice.");}
    state->online=false;state->stopped=true;state->muted=true;wake.notify_all();wire.close(nextId);
    std::vector<std::shared_ptr<Peer>> peers;
    {std::lock_guard lock(state->mutex);peers.swap(state->peers);state->signals.clear();}
    for(const auto& peer:peers)closePeer(peer);
  }
  void mediaLoop(std::stop_token stop) noexcept {
    ma_device speaker{},microphone{};bool speakerReady=false,micReady=false,micFailed=false;
    OpusEncoder* encoder=nullptr;
    try{
      int error=0;encoder=opus_encoder_create(sampleRate,1,OPUS_APPLICATION_VOIP,&error);if(!encoder||error!=OPUS_OK)fail("Voice codec could not start.");
      opus_encoder_ctl(encoder,OPUS_SET_BITRATE(24000));opus_encoder_ctl(encoder,OPUS_SET_COMPLEXITY(5));opus_encoder_ctl(encoder,OPUS_SET_INBAND_FEC(1));opus_encoder_ctl(encoder,OPUS_SET_PACKET_LOSS_PERC(5));
      if(state->device){
        auto config=ma_device_config_init(ma_device_type_playback);config.playback.format=ma_format_f32;config.playback.channels=1;config.sampleRate=sampleRate;config.periodSizeInFrames=480;config.periods=3;config.performanceProfile=ma_performance_profile_low_latency;config.dataCallback=playbackAudio;config.pUserData=state.get();
#ifdef __ANDROID__
        config.aaudio.usage=ma_aaudio_usage_voice_communication;
#endif
        if(ma_device_init(nullptr,&config,&speaker)!=MA_SUCCESS)fail("Voice speaker is unavailable.");speakerReady=true;if(ma_device_start(&speaker)!=MA_SUCCESS)fail("Voice speaker could not start.");
      }else state->microphoneReady=true;
      std::array<float,frameSamples> input{},mix{},decoded{};std::array<unsigned char,1275> encoded{};std::uint32_t timestamp=0;auto next=Clock::now();
      while(!stop.stop_requested()&&!state->stopped.load()){
        const bool active=state->active.load(),transmit=active&&!state->muted.load()&&state->online.load();
        if(state->device){
          if(transmit&&!micReady&&!micFailed){
            auto config=ma_device_config_init(ma_device_type_capture);config.capture.format=ma_format_f32;config.capture.channels=1;config.sampleRate=sampleRate;config.periodSizeInFrames=480;config.periods=3;config.performanceProfile=ma_performance_profile_low_latency;config.dataCallback=captureAudio;config.pUserData=state.get();
#ifdef __ANDROID__
            config.aaudio.usage=ma_aaudio_usage_voice_communication;config.aaudio.inputPreset=ma_aaudio_input_preset_voice_communication;config.opensl.recordingPreset=ma_opensl_recording_preset_voice_communication;
#endif
            if(ma_device_init(nullptr,&config,&microphone)!=MA_SUCCESS){micFailed=true;state->muted=true;state->note("Microphone unavailable. Check permission or device.");}
            else {micReady=true;if(state->stopped.load()||!state->active.load()||state->muted.load()||!state->online.load()){ma_device_uninit(&microphone);micReady=false;}else if(ma_device_start(&microphone)!=MA_SUCCESS){ma_device_uninit(&microphone);micReady=false;micFailed=true;state->muted=true;state->note("Microphone could not start. Check permission or device.");}}
            state->microphoneReady=micReady;
          }else if(!transmit&&micReady){ma_device_uninit(&microphone);micReady=false;state->microphoneReady=false;}
        }
        std::vector<std::shared_ptr<Peer>> peers;{std::lock_guard lock(state->mutex);peers=state->peers;}
        if(!active||!transmit){state->capture.discard();state->level=0;}
        if(!active){
          for(const auto& peer:peers){std::lock_guard lock(peer->incomingMutex);peer->incoming.clear();resetDecode(*peer);}
        }else{
          mix.fill(0.f);
          for(const auto& peer:peers){if(peer->closed.load()||!peer->connected.load())continue;decoded.fill(0.f);receiveAudio(*peer,decoded,state);for(std::size_t i=0;i<frameSamples;++i)mix[i]+=decoded[i];}
          for(auto& sample:mix)sample=std::clamp(sample,-1.f,1.f);
          state->playback.push(mix);
          if(transmit&&state->capture.available()>=frameSamples){
            state->capture.pop(input);double sum=0;for(float sample:input)sum+=sample*sample;state->level=static_cast<float>(std::sqrt(sum/frameSamples));
            const auto count=opus_encode_float(encoder,input.data(),static_cast<int>(frameSamples),encoded.data(),static_cast<opus_int32>(encoded.size()));
            if(count>0)for(const auto& peer:peers)if(!state->muted.load()&&state->active.load()&&!peer->closed.load()&&peer->connected.load()&&peer->track->isOpen()){
              try{peer->track->sendFrame(reinterpret_cast<const rtc::byte*>(encoded.data()),static_cast<std::size_t>(count),rtc::FrameInfo(timestamp));state->sent.fetch_add(1);}catch(...){}
            }
          }
        }
        timestamp+=static_cast<std::uint32_t>(frameSamples);next+=std::chrono::milliseconds(20);
        if(next<Clock::now()-std::chrono::milliseconds(20)){next=Clock::now();state->capture.discard();}
        std::unique_lock lock(wakeMutex);wake.wait_until(lock,next,[&]{return stop.stop_requested();});
      }
    }catch(const VoiceError& error){if(!stop.stop_requested())state->note(error.what());state->muted=true;}
    catch(...){if(!stop.stop_requested())state->note("Voice audio device failed.");state->muted=true;}
    if(micReady)ma_device_uninit(&microphone);if(speakerReady)ma_device_uninit(&speaker);if(encoder)opus_encoder_destroy(encoder);state->microphoneReady=false;state->level=0;
  }
};
// The final browser voice owner waits for library cleanup only at destruction,
// after its reaper joined every session. No RTC callback captures a raw session.
struct RtcUsers {std::mutex mutex;std::size_t count=0;};
RtcUsers& rtcUsers(){static RtcUsers users;return users;}
struct RtcGuard {
  RtcGuard(){auto& users=rtcUsers();std::lock_guard lock(users.mutex);if(users.count++==0){rtc::InitLogger(rtc::LogLevel::None);rtc::SetThreadPoolSize(4);}}
  ~RtcGuard(){auto& users=rtcUsers();std::lock_guard lock(users.mutex);if(--users.count==0){try{rtc::Cleanup().wait();}catch(...){}}}
};
} // namespace
struct VoiceChat::Impl {
  RtcGuard library;
  mutable std::mutex mutex;std::condition_variable wake;
  std::shared_ptr<Session> current;std::deque<std::shared_ptr<Session>> retired;std::string error;
  std::jthread reaper;
  Impl():reaper([this](std::stop_token stop){
    for(;;){std::shared_ptr<Session> session;{std::unique_lock lock(mutex);wake.wait(lock,[&]{return stop.stop_requested()||!retired.empty();});if(retired.empty()){if(stop.stop_requested())return;continue;}session=std::move(retired.front());retired.pop_front();}session->stop();}
  }){}
  ~Impl(){retire();reaper.request_stop();wake.notify_all();if(reaper.joinable())reaper.join();}
  void retire() noexcept {std::lock_guard lock(mutex);if(current){current->requestStop();retired.push_back(std::move(current));wake.notify_all();}}
  std::shared_ptr<Session> session() const {std::lock_guard lock(mutex);return current;}
};
VoiceChat::VoiceChat():impl_(std::make_unique<Impl>()){}
VoiceChat::~VoiceChat()=default;
void VoiceChat::join(std::string address,std::string token,std::string playerId,bool useAudioDevice){
  leave();
  try{
    auto remote=parseRemoteLink(address);
    if(remote.world!="link-game"||!playerOkay(playerId)||token.empty()||token.size()>512||!std::all_of(token.begin(),token.end(),[](unsigned char c){return c>=33&&c<=126;}))fail("Join the multiplayer game before enabling voice.");
    auto session=std::make_shared<Session>(std::move(remote),std::move(token),std::move(playerId),useAudioDevice);
    {std::lock_guard lock(impl_->mutex);if(impl_->retired.size()>=4)fail("Voice is still closing. Try again shortly.");impl_->error.clear();impl_->current=session;}
    session->begin();
  }catch(...){leave();std::lock_guard lock(impl_->mutex);impl_->error="Voice could not join. Check the game connection and retry.";}
}
void VoiceChat::leave()noexcept{if(impl_)impl_->retire();}
void VoiceChat::setActive(bool active)noexcept{if(auto session=impl_->session()){session->state->active=active;if(!active)session->state->level=0;session->wake.notify_all();}}
void VoiceChat::setMuted(bool muted)noexcept{if(auto session=impl_->session()){session->state->muted=muted;if(muted)session->state->level=0;session->wake.notify_all();}}
VoiceStatus VoiceChat::status()const{
  VoiceStatus result;auto session=impl_->session();if(!session){std::lock_guard lock(impl_->mutex);result.message=impl_->error;return result;}
  const auto state=session->state;result.enabled=!state->stopped.load();result.connected=state->online.load();result.muted=state->muted.load();result.microphoneReady=state->microphoneReady.load();result.inputLevel=state->level.load();result.sentFrames=state->sent.load();result.receivedFrames=state->received.load();
  {std::lock_guard lock(state->mutex);result.message=state->message;for(const auto& peer:state->peers)if(peer->connected.load())++result.peers;}return result;
}
std::size_t VoiceChat::injectPcm(std::span<const float> samples)noexcept{if(auto session=impl_->session()){auto& state=*session->state;if(!state.device&&state.active.load()&&!state.muted.load()&&!state.stopped.load())return state.capture.push(samples);}return 0;}
std::size_t VoiceChat::takeRenderedPcm(std::span<float> samples)noexcept{if(auto session=impl_->session()){auto& state=*session->state;if(!state.device){if(!state.active.load()||state.stopped.load()){state.playback.discard();std::fill(samples.begin(),samples.end(),0.f);return 0;}return state.playback.pop(samples);}}return 0;}
} // namespace linkworld
