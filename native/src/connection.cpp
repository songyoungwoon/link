// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "link/connection.hpp"
#include <algorithm>
#include <cmath>

namespace linkworld {
namespace {
double unit(double value) noexcept {return std::clamp(value,0.,1.);}
double smooth(double value) noexcept {value=unit(value);return value*value*(3.-2.*value);}
}
bool ConnectionFrame::active() const noexcept {
  return phase!=ConnectionPhase::Idle&&phase!=ConnectionPhase::Complete;
}
bool ConnectionFrame::destinationVisible() const noexcept {
  return phase==ConnectionPhase::Idle||phase==ConnectionPhase::Reveal||phase==ConnectionPhase::Complete;
}
bool ConnectionFrame::tunnelVisible() const noexcept {
  return phase==ConnectionPhase::Tunnel||phase==ConnectionPhase::Light;
}
void ConnectionSequence::start(bool comfort) noexcept {
  frame_={};frame_.phase=ConnectionPhase::Tunnel;frame_.comfort=comfort;sample();
}
void ConnectionSequence::setComfort(bool comfort) noexcept {
  if(frame_.comfort==comfort)return;
  frame_.comfort=comfort;
  if(frame_.phase!=ConnectionPhase::Idle)sample();
}
void ConnectionSequence::cancel() noexcept {reset();}
void ConnectionSequence::reset() noexcept {frame_={};}
const ConnectionFrame& ConnectionSequence::advance(double seconds,bool destinationReady,bool focused) noexcept {
  if(!frame_.active()||!focused)return frame_;
  const double step=std::isfinite(seconds)?std::clamp(seconds,0.,.1):0.;
  if(frame_.phase==ConnectionPhase::Reveal&&!destinationReady){
    // Resource loss must never leave an uncovered destination, even for dt=0.
    frame_.phase=ConnectionPhase::Hold;frame_.elapsed=lightEnd;sample();return frame_;
  }
  if(frame_.phase==ConnectionPhase::Hold){
    if(!destinationReady)return frame_;
    frame_.phase=ConnectionPhase::Reveal;frame_.elapsed=lightEnd;
  }
  frame_.elapsed=std::min(duration,frame_.elapsed+step);
  if(frame_.elapsed>=lightEnd-1e-12){
    frame_.elapsed=std::max(lightEnd,frame_.elapsed);
    if(!destinationReady){frame_.phase=ConnectionPhase::Hold;frame_.elapsed=lightEnd;}
    else if(frame_.elapsed>=duration-1e-12){frame_.phase=ConnectionPhase::Complete;frame_.elapsed=duration;}
    else frame_.phase=ConnectionPhase::Reveal;
  }else if(frame_.elapsed>=tunnelSeconds-1e-12){
    frame_.phase=ConnectionPhase::Light;frame_.elapsed=std::max(tunnelSeconds,frame_.elapsed);
  }else frame_.phase=ConnectionPhase::Tunnel;
  sample();return frame_;
}
void ConnectionSequence::sample() noexcept {
  if(frame_.phase==ConnectionPhase::Idle){frame_={};return;}
  const double t=std::min(frame_.elapsed,tunnelSeconds),p=unit(t/tunnelSeconds);
  const double lightTime=std::clamp(frame_.elapsed-tunnelSeconds,0.,lightSeconds);
  const double motionScale=frame_.comfort?.30:1.;
  frame_.tunnelProgress=p;
  // Integral of the smooth acceleration curve keeps sampling frame-independent.
  frame_.flowDistance=motionScale*(8.*t+16.*tunnelSeconds*(p*p*p-.5*p*p*p*p)+24.*lightTime);
  frame_.flowSpeed=motionScale*(8.+16.*smooth(p));
  frame_.revealProgress=0;frame_.lightAlpha=0;frame_.coverAlpha=1;
  switch(frame_.phase){
    case ConnectionPhase::Light:
      frame_.lightAlpha=smooth(lightTime/lightSeconds);break;
    case ConnectionPhase::Hold:
      frame_.lightAlpha=1;frame_.flowSpeed=0;break;
    case ConnectionPhase::Reveal:
      frame_.flowSpeed=0;frame_.revealProgress=unit((frame_.elapsed-lightEnd)/revealSeconds);
      frame_.coverAlpha=1.-smooth(frame_.revealProgress);break;
    case ConnectionPhase::Complete:
      frame_.flowSpeed=0;frame_.revealProgress=1;frame_.coverAlpha=0;break;
    case ConnectionPhase::Idle:break;
    case ConnectionPhase::Tunnel:break;
  }
}
} // namespace linkworld
