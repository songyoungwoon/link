// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
// Portable counterpart to link_probe.cpp for the real POSIX socket backend.
// Set LINK_POSIX_TEST_INTERRUPTS=1 to interrupt blocking select/recv via SIGALRM.
#include "link/remote.hpp"
#include "link/core.hpp"
#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <stop_token>
#include <thread>
#include <sys/time.h>
namespace {
volatile std::sig_atomic_t interruptCount=0;
void alarmHandler(int){interruptCount=interruptCount+1;}
void enableInterrupts(){
  const auto* setting=std::getenv("LINK_POSIX_TEST_INTERRUPTS");
  if(!setting||std::string(setting)!="1")return;
  struct sigaction action{};action.sa_handler=alarmHandler;sigemptyset(&action.sa_mask);
  // No SA_RESTART: socket waits must recover from EINTR themselves.
  if(sigaction(SIGALRM,&action,nullptr)<0)throw std::runtime_error("Cannot configure test signal handler");
  itimerval timer{};timer.it_value.tv_usec=10000;timer.it_interval.tv_usec=10000;
  if(setitimer(ITIMER_REAL,&timer,nullptr)<0)throw std::runtime_error("Cannot configure test signal timer");
}
}
int main(int argc,char** argv){
  if(argc<4||argc>6){std::cerr<<"Usage: posix_remote_probe LINK resource maximum-bytes [cancel-after-ms | --repeat count]\n";return 1;}
  const auto started=std::chrono::steady_clock::now();
  try{
    enableInterrupts();const auto endpoint=linkworld::parseRemoteLink(argv[1]);
    const std::string resource=argv[2];const auto limit=std::stoull(argv[3]);
    std::stop_source stop;std::jthread timer;
    if(argc==5){const auto delay=std::stoul(argv[4]);timer=std::jthread([&stop,delay]{std::this_thread::sleep_for(std::chrono::milliseconds(delay));stop.request_stop();});}
    std::string body;
    if(argc==6){
      if(std::string(argv[4])!="--repeat")throw std::runtime_error("expected --repeat count");
      const auto count=std::stoul(argv[5]);if(count<1||count>300)throw std::runtime_error("repeat count must be between 1 and 300");
      linkworld::RemoteSession session(endpoint);for(unsigned long i=0;i<count;++i)body=session.fetch(resource,limit,stop.get_token());session.close();
    }else body=linkworld::fetchRemoteResource(endpoint,resource,limit,stop.get_token());
    std::cout<<"bytes="<<body.size()<<"\nhex=";
    for(std::size_t i=0;i<std::min<std::size_t>(32,body.size());++i)std::cout<<std::hex<<std::setfill('0')<<std::setw(2)<<static_cast<unsigned>(static_cast<unsigned char>(body[i]));
    std::cout<<"\nsignalInterrupts="<<std::dec<<interruptCount<<'\n';return 0;
  }catch(const std::exception& error){
    std::cerr<<error.what()<<"\nelapsedMs="<<std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count()<<"\nsignalInterrupts="<<interruptCount<<'\n';return 2;
  }
}
