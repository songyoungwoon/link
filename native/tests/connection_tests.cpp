// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "link/connection.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace linkworld;
namespace {
void require(bool pass,const char* message){if(!pass)throw std::runtime_error(message);}
bool near(double a,double b){return std::abs(a-b)<1e-9;}
bool same(const ConnectionFrame& a,const ConnectionFrame& b){
  return a.phase==b.phase&&a.comfort==b.comfort&&a.elapsed==b.elapsed&&a.tunnelProgress==b.tunnelProgress&&a.flowDistance==b.flowDistance&&a.flowSpeed==b.flowSpeed&&a.lightAlpha==b.lightAlpha&&a.coverAlpha==b.coverAlpha&&a.revealProgress==b.revealProgress;
}
void bounded(const ConnectionFrame& frame){
  for(double value:{frame.elapsed,frame.tunnelProgress,frame.flowDistance,frame.flowSpeed,frame.lightAlpha,frame.coverAlpha,frame.revealProgress})
    require(std::isfinite(value)&&value>=0,"Connection visual values must remain finite and nonnegative");
  require(frame.elapsed<=ConnectionSequence::duration&&frame.tunnelProgress<=1&&frame.lightAlpha<=1&&frame.coverAlpha<=1&&frame.revealProgress<=1,"Connection presentation values exceed their bounds");
}
void readyDestination(){
  ConnectionSequence sequence;
  require(!sequence.active()&&sequence.frame().destinationVisible()&&!sequence.frame().tunnelVisible(),"Idle presentation must not obscure the browser");
  sequence.start();
  require(sequence.active()&&sequence.frame().tunnelVisible()&&!sequence.frame().destinationVisible()&&sequence.frame().coverAlpha==1,"Start must immediately cover the destination with the tunnel");
  bool tunnel=false,light=false,reveal=false;double previousDistance=0;int samples=0;
  while(sequence.active()&&samples++<200){
    const auto frame=sequence.advance(.05,true);bounded(frame);
    require(frame.flowDistance>=previousDistance,"Forward flow must never reverse");previousDistance=frame.flowDistance;
    if(frame.phase==ConnectionPhase::Tunnel){tunnel=true;require(!frame.destinationVisible()&&frame.lightAlpha==0,"Tunnel must not leak the destination");}
    if(frame.phase==ConnectionPhase::Light){light=true;require(!frame.destinationVisible()&&frame.coverAlpha==1,"Light phase must still cover the destination");}
    if(frame.phase==ConnectionPhase::Reveal){reveal=true;require(frame.destinationVisible()&&frame.elapsed>=ConnectionSequence::lightEnd,"Only the ready world can be exposed after the light");}
  }
  require(tunnel&&light&&reveal&&sequence.frame().phase==ConnectionPhase::Complete,"Ready connection must traverse every phase and terminate");
  require(near(sequence.frame().elapsed,6.9)&&sequence.frame().coverAlpha==0&&!sequence.active(),"Connection should finish completely uncovered at its bounded duration");
  const auto completed=sequence.frame();sequence.advance(1,false);require(same(completed,sequence.frame()),"Finished sequences must remain inert until restart");
}
void slowDestination(){
  ConnectionSequence sequence;sequence.start();
  for(int i=0;i<100;++i)sequence.advance(.1,false);
  auto held=sequence.frame();require(held.phase==ConnectionPhase::Hold&&held.coverAlpha==1&&held.lightAlpha==1&&!held.destinationVisible()&&held.flowSpeed==0,"A slow destination must remain fully covered in stationary light");
  for(int i=0;i<10000;++i)sequence.advance(.1,false);
  require(same(held,sequence.frame()),"Readiness hold must remain bounded through prolonged loading");
  sequence.advance(0,true);require(sequence.frame().phase==ConnectionPhase::Reveal&&sequence.frame().coverAlpha==1&&sequence.frame().revealProgress==0,"Ready handoff begins fully covered, without a destination flash");
  sequence.advance(.1,true);require(sequence.frame().coverAlpha<1&&sequence.frame().coverAlpha>0,"Reveal should fade continuously into the destination");
  sequence.advance(0,false);require(sequence.frame().phase==ConnectionPhase::Hold&&sequence.frame().coverAlpha==1&&!sequence.frame().destinationVisible(),"Resource loss during reveal must hide the destination immediately");
  for(int i=0;i<10;++i)sequence.advance(.1,true);
  require(sequence.frame().phase==ConnectionPhase::Complete,"A recovered destination can finish its reveal");
}
void focusAndBadTime(){
  ConnectionSequence sequence;sequence.start();sequence.advance(.05,true);
  const auto before=sequence.frame();
  for(double value:{-1.,0.,std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity(),-std::numeric_limits<double>::infinity()}){
    sequence.advance(value,true);require(same(before,sequence.frame()),"Invalid timing values must not advance visual motion");
  }
  sequence.advance(100000,true);require(near(sequence.frame().elapsed,before.elapsed+.1),"A resumed or blocked frame must not jump through the whole sequence");
  const auto paused=sequence.frame();for(int i=0;i<100;++i)sequence.advance(.1,false,false);
  require(same(paused,sequence.frame()),"Unfocused presentation must preserve its full visual sample");
  sequence.advance(.02,true,true);require(near(sequence.frame().elapsed,paused.elapsed+.02),"Focus return must resume from the same point");
}
void restartAndComfort(){
  ConnectionSequence normal,comfort;normal.start();comfort.start(true);
  for(int i=0;i<36;++i){normal.advance(.1,true);comfort.advance(.1,true);}
  require(normal.frame().phase==comfort.frame().phase&&near(normal.frame().elapsed,comfort.frame().elapsed),"Comfort mode must preserve the connection timeline");
  require(comfort.frame().comfort&&comfort.frame().flowDistance<normal.frame().flowDistance*.5&&comfort.frame().flowSpeed<normal.frame().flowSpeed*.5,"Comfort mode must reduce surrounding artificial flow");
  const auto desktop=normal.frame();normal.setComfort(true);
  require(normal.frame().phase==desktop.phase&&normal.frame().elapsed==desktop.elapsed&&normal.frame().coverAlpha==desktop.coverAlpha&&normal.frame().lightAlpha==desktop.lightAlpha,"Changing render modality must preserve connection timing and coverage");
  require(normal.frame().comfort&&near(normal.frame().flowSpeed,desktop.flowSpeed*.30)&&near(normal.frame().flowDistance,desktop.flowDistance*.30),"Entering VR must immediately reduce artificial flow");
  normal.setComfort(false);require(!normal.frame().comfort&&near(normal.frame().flowSpeed,desktop.flowSpeed)&&near(normal.frame().elapsed,desktop.elapsed),"Returning to desktop must preserve timeline and restore its flow profile");
  normal.cancel();require(!normal.active()&&normal.frame().phase==ConnectionPhase::Idle&&normal.frame().coverAlpha==0&&normal.frame().destinationVisible(),"Cancellation must remove the connection cover immediately");
  normal.start(true);require(normal.frame().elapsed==0&&normal.frame().flowDistance==0&&normal.frame().phase==ConnectionPhase::Tunnel&&normal.frame().comfort,"Restart must reset timeline, motion and comfort state");
  normal.reset();require(!normal.frame().comfort&&normal.frame().flowDistance==0&&!normal.active(),"Reset must release every presentation state");
}
void deterministicSampling(){
  ConnectionSequence a,b;a.start();b.start();
  for(int i=0;i<30;++i)a.advance(.1,true);
  for(int i=0;i<300;++i)b.advance(.01,true);
  require(a.frame().phase==b.frame().phase&&near(a.frame().elapsed,b.frame().elapsed)&&near(a.frame().flowDistance,b.frame().flowDistance)&&near(a.frame().flowSpeed,b.frame().flowSpeed),"Equal logical time should produce equal flow independent of frame subdivision");
}
}
int main(){try{readyDestination();slowDestination();focusAndBadTime();restartAndComfort();deterministicSampling();std::cout<<"Connection timeline, readiness hold, reveal, focus, cancellation and comfort PASS\n";return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
