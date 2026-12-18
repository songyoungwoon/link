#include "link/loader.hpp"
#include "link/runtime.hpp"
#include "link/shared.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <map>
#include <thread>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
namespace {
using namespace linkworld;
using Clock=std::chrono::steady_clock;
void require(bool okay,const std::string& reason){if(!okay)throw std::runtime_error(reason);}
std::filesystem::path utf8Path(const std::string& text){std::u8string value;for(unsigned char c:text)value.push_back(static_cast<char8_t>(c));return std::filesystem::path(value);}
Value::Map viewer(Vec3 position,Vec3 aim){return {{"position",vecValue(position)},{"rotation",vecValue({0,0,0})},{"forward",vecValue({0,0,-1})},{"weaponPosition",vecValue({position[0]+.28,position[1]-.3,position[2]-.45})},{"weaponRotation",vecValue({0,0,0})},{"weaponForward",vecValue(aim)}};}
Value::Map waitSnapshot(SharedSession& session){const auto deadline=Clock::now()+std::chrono::seconds(5);while(Clock::now()<deadline){if(auto state=session.poll())return std::move(*state);require(session.error().empty(),"Native shared join failed: "+session.error());std::this_thread::sleep_for(std::chrono::milliseconds(5));}throw std::runtime_error("Native shared join timed out");}
const Value::Map& magic(const Value::Map& state){return state.at("magic").map();}
bool ownedEntity(const Value::Map& state,const char* list,const std::string& owner,const std::string& spell,double* y=nullptr){
  for(const auto& item:magic(state).at(list).array()){const auto& value=item.map();if(value.at("owner").string()==owner&&value.at("spell").string()==spell){if(y)*y=valueVec3(value.at("position"))[1];return true;}}
  return false;
}
int run(const std::vector<std::string>& args){
 try{
  std::string root,address;for(std::size_t i=1;i<args.size();++i){if(args[i]=="--worlds"&&i+1<args.size())root=args[++i];else if(args[i]=="--address"&&i+1<args.size())address=args[++i];else throw std::runtime_error("Usage: magic_world_probe --worlds ROOT --address link://IPv4:port/link-game");}
  require(!root.empty()&&!address.empty(),"World root and temporary game address are required");
  auto world=loadWorld("link://local/link-game",utf8Path(root));require(world->nodes.size()<=500,"Magic world exceeded the existing node limit");
  std::size_t bindings=0;for(const auto& node:world->nodes)if(!node.script.empty())++bindings;
  std::vector<std::string> errors;const auto log=[&](bool error,const std::string& message){if(error)errors.push_back(message);};
  Runtime caster(world,log),observer(world,log);caster.setViewerState(viewer(world->eye,{0,1,0}));observer.setViewerState(viewer(world->eye,{0,0,-1}));caster.start();observer.start();caster.update(.02);observer.update(.02);
  require(errors.empty(),errors.empty()?"":"Actual authored magic startup failed: "+errors.front());
  require(caster.particleCount()==256&&observer.particleCount()==256,"Magic fixed particle pools must allocate exactly 256 particles per world");
  const auto bodyIds=caster.particleEngine()->ids("magic_bodies"),trailIds=caster.particleEngine()->ids("magic_trails"),burstIds=caster.particleEngine()->ids("magic_bursts");
  require(!caster.find("magic_hand").transform.visible&&!caster.find("magic_projectile_fx").transform.visible&&!caster.find("magic_impact_fx").transform.visible,"Disconnected magic presentation must start hidden");
  SharedSession first(address,"","Mage One"),second(address,"","Mage Two");
  auto own=waitSnapshot(first),peer=waitSnapshot(second);const auto owner=first.playerId();const auto pose=valueVec3(own.at("self").map().at("position"));first.updatePose(pose,0);second.updatePose(valueVec3(peer.at("self").map().at("position")),0);
  caster.setViewerState(viewer(pose,{0,1,0}));observer.setViewerState(viewer(valueVec3(peer.at("self").map().at("position")),{0,0,-1}));
  int snapshots=0,queued=0;bool sinkContract=true;
  caster.setActionSink([&](const std::string& kind,Value::Map payload){
    if(kind=="cast"){
      sinkContract=sinkContract&&payload.size()==2&&payload.contains("spell")&&payload.contains("direction");
      const auto direction=valueVec3(payload.at("direction"));sinkContract=sinkContract&&std::abs(std::sqrt(direction[0]*direction[0]+direction[1]*direction[1]+direction[2]*direction[2])-1)<.00001;
      ++queued;
    }
    return first.sendAction(kind,std::move(payload));
  });
  const auto pump=[&]{
    if(auto fresh=first.poll()){own=std::move(*fresh);++snapshots;}
    if(auto fresh=second.poll())peer=std::move(*fresh);
    require(first.error().empty(),"Caster native connection failed: "+first.error());require(second.error().empty(),"Observer native connection failed: "+second.error());
    caster.setSharedState(own);observer.setSharedState(peer);caster.update(.02);observer.update(.02);
    require(errors.empty(),errors.empty()?"":"Authored magic Script failed: "+errors.front());
    require(caster.particleCount()==256&&observer.particleCount()==256,"Particle pools grew during normal spell presentation");
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  };
  const auto wait=[&](auto condition,const char* reason,double seconds=3.){const auto deadline=Clock::now()+std::chrono::milliseconds(static_cast<int>(seconds*1000));while(Clock::now()<deadline){pump();if(condition())return;}throw std::runtime_error(reason);};
  for(int i=0;i<8;++i)pump();
  int active=0;for(const auto& player:own.at("players").array()){const auto& value=player.map();if(value.at("active").boolean())++active;require(!value.contains("mana")&&!value.contains("token"),"Other player records must not expose private magic resources or credentials");}
  require(active==2,"Actual shared world did not contain both mage connections");
  require(caster.find("magic_hand").transform.visible&&!caster.find("weapon_control").transform.visible,"Default fireball must show its casting hand and hide the sword");
  require(caster.input("spell_next","controller"),"Controller spell-cycle input was not accepted");caster.update(.02);require(caster.find("magic_control").state.at("selected").string()=="frost","Controller cycle must move fireball to frost");
  require(caster.input("spell_melee","keyboard"),"Sword selection input was not accepted");caster.update(.02);require(caster.find("weapon_control").transform.visible&&!caster.find("magic_hand").transform.visible,"Melee selection must restore the authored sword");
  caster.input("spell_1","keyboard");caster.update(.02);
  caster.input("menu","keyboard");caster.update(.02);const auto beforeMenu=queued;
  caster.input("primary","controller");caster.input("spell_2","keyboard");caster.update(.02);
  require(queued==beforeMenu&&caster.find("magic_control").state.at("selected").string()=="fireball","Open status UI must suppress casting and spell selection");
  caster.input("menu","controller");caster.update(.02);
  const double initialMana=magic(own).at("mana").number();require(caster.input("primary","keyboard"),"Primary cast semantic event was not accepted");
  bool fireVisible=false,peerFire=false,highFlight=false;double fireY=0;
  wait([&]{
    const bool local=ownedEntity(own,"projectiles",owner,"fireball",&fireY),remote=ownedEntity(peer,"projectiles",owner,"fireball");
    fireVisible=fireVisible||(local&&caster.find("magic_projectile_fx").transform.visible);
    peerFire=peerFire||(remote&&observer.find("magic_projectile_fx").transform.visible);
    highFlight=highFlight||(local&&fireY>4);
    return fireVisible&&peerFire&&highFlight&&magic(own).at("mana").number()<initialMana;
  },"Real fireball did not cross native transport, rise above player bounds and appear for both clients");
  const double afterFire=magic(own).at("mana").number();
  wait([&]{return magic(own).at("cooldowns").array().at(1).map().at("remaining").number()==0;},"Global recovery did not complete before frost");
  caster.input("spell_2","keyboard");caster.input("primary","controller");
  wait([&]{return ownedEntity(own,"projectiles",owner,"frost")&&ownedEntity(peer,"projectiles",owner,"frost")&&magic(own).at("mana").number()<afterFire;},"Frost cast did not produce an authoritative shared projectile");
  const double afterFrost=magic(own).at("mana").number();
  wait([&]{return magic(own).at("cooldowns").array().at(2).map().at("remaining").number()==0;},"Global recovery did not complete before lightning");
  caster.setViewerState(viewer(pose,{0,0,-1}));caster.input("spell_3","keyboard");caster.input("primary","keyboard");
  wait([&]{return ownedEntity(own,"effects",owner,"lightning")&&ownedEntity(peer,"effects",owner,"lightning")&&caster.find("magic_lightning_beam").transform.visible&&observer.find("magic_lightning_beam").transform.visible&&magic(own).at("mana").number()<afterFrost;},"Lightning did not produce an authoritative beam for both authored worlds");
  const double afterLightning=magic(own).at("mana").number();
  caster.input("spell_4","controller");caster.update(.02);require(caster.find("magic_control").state.at("selected").string()=="heal","Healing spell selection is missing");
  require(queued==3&&sinkContract,"Authored Scripts must send only spell and unit direction, exactly once per cast input");
  const auto hudDeadline=Clock::now()+std::chrono::seconds(1);while(Clock::now()<hudDeadline&&caster.find("magic_status").definition.text.find("MENDING LIGHT")==std::string::npos)pump();
  require(caster.find("magic_status").definition.text.find("MP ")!=std::string::npos,"Magic HUD must show authoritative mana");
  require(caster.particleEngine()->ids("magic_bodies")==bodyIds&&caster.particleEngine()->ids("magic_trails")==trailIds&&caster.particleEngine()->ids("magic_bursts")==burstIds,"Repeated spell rendering must reuse bounded particle IDs");
  first.stop();second.stop();
  for(int i=0;i<35;++i){caster.update(.02);observer.update(.02);}
  require(!caster.find("magic_projectile_fx").transform.visible&&!caster.find("magic_impact_fx").transform.visible&&!caster.find("magic_lightning_beam").transform.visible,"Stale network state must not leave ghost projectiles, impacts or beams");
  // The presentation fixture bypasses network validation to stress actual
  // authored bindings under normal per-hook and shared Script phase budgets.
  auto saturatedOwn=own,saturatedPeer=peer;
  Value::Array stressProjectiles,stressEffects,stressStatuses;
  for(int i=0;i<16;++i){
    stressProjectiles.emplace_back(Value::Map{{"id",20000+i},{"owner",owner},{"spell",i%2?"frost":"fireball"},{"position",vecValue({double(i)-8,8,double(i)*.4-12})},{"direction",vecValue({0,0,-1})},{"speed",i%2?24:20},{"remaining",1.2}});
  }
  for(const auto& monster:own.at("monsters").array()){
    if(stressStatuses.size()==12)break;
    stressStatuses.emplace_back(Value::Map{{"target",monster.map().at("id")},{"slow",.45},{"remaining",2.5}});
  }
  require(stressStatuses.size()==12,"Full-cap presentation fixture requires twelve monster status targets");
  const char* effectSpells[]={"fireball","frost","lightning","heal"};
  const double effectDurations[]={.65,.7,.32,1.};
  for(int pass=0;pass<3;++pass){
    // Mixed effects cover every branch; all-lightning and all-frost stress
    // repeated per-spark branch work and every fixed impact slot.
    for(int frame=0;frame<32;++frame){
      stressEffects.clear();
      for(int i=0;i<16;++i){
        const int kind=pass==0?i%4:(pass==1?2:1);
        const Vec3 position={double(i)-8,1,double(i)*.3-10};
        const Vec3 endpoint=kind==2?Vec3{position[0]+4,position[1]+2,position[2]-12}:position;
        stressEffects.emplace_back(Value::Map{{"id",30000+i},{"owner",owner},{"spell",effectSpells[kind]},{"position",vecValue(position)},{"end",vecValue(endpoint)},{"radius",kind==0?3.:(kind==1?1.5:(kind==2?.16:2.2))},{"remaining",effectDurations[kind]*(1.-double(frame%8)/10.)}});
      }
      for(auto* state:{&saturatedOwn,&saturatedPeer}){
        state->at("tick")=own.at("tick").number()+1+pass*32+frame;
        auto& resources=state->at("magic").map();
        resources["projectiles"]=stressProjectiles;resources["effects"]=stressEffects;resources["statuses"]=stressStatuses;
      }
      caster.setSharedState(saturatedOwn);observer.setSharedState(saturatedPeer);caster.update(.02);observer.update(.02);
      require(errors.empty(),errors.empty()?"":"Full-cap authored magic Script exceeded its budget: "+errors.front());
      require(caster.activeBindings()==bindings&&observer.activeBindings()==bindings,"Full-cap magic presentation disabled an authored binding");
      require(caster.particleCount()==256&&observer.particleCount()==256,"Full-cap magic presentation changed fixed pool sizes");
      require(caster.find("magic_projectile_fx").transform.visible&&caster.find("magic_impact_fx").transform.visible,"Full-cap magic presentation did not show both populated pools");
      require(caster.find("magic_lightning_beam").transform.visible==(pass!=2),"Lightning beam did not follow the current full-cap effects");
    }
  }
  require(caster.particleEngine()->ids("magic_bodies")==bodyIds&&caster.particleEngine()->ids("magic_trails")==trailIds&&caster.particleEngine()->ids("magic_bursts")==burstIds,"Full-cap stress allocated replacement particle IDs");
  for(const auto& [system,ids]:std::map<std::string,std::vector<std::uint32_t>>{{"magic_bodies",bodyIds},{"magic_trails",trailIds},{"magic_bursts",burstIds}}){
    for(const auto id:ids){const auto particle=caster.particleEngine()->get(system,id);require(particle&&particle->position[1]>-100&&particle->radius>0,"A full-cap particle slot stayed parked or invalid");}
  }
  for(int frame=0;frame<35;++frame){caster.update(.02);observer.update(.02);}
  require(!caster.find("magic_projectile_fx").transform.visible&&!caster.find("magic_impact_fx").transform.visible&&!caster.find("magic_lightning_beam").transform.visible,"Saturated stale state left magic visible");
  for(auto* state:{&saturatedOwn,&saturatedPeer}){
    state->at("tick")=own.at("tick").number()+1000;
    auto& resources=state->at("magic").map();resources["projectiles"]=Value::Array{};resources["effects"]=Value::Array{};resources["statuses"]=Value::Array{};
  }
  caster.setSharedState(saturatedOwn);observer.setSharedState(saturatedPeer);caster.update(.02);observer.update(.02);
  require(!caster.find("magic_projectile_fx").transform.visible&&!caster.find("magic_impact_fx").transform.visible&&!caster.find("magic_lightning_beam").transform.visible,"Empty fresh state failed to clear saturated magic presentation");
  require(caster.particleCount()==256&&observer.particleCount()==256,"Magic cleanup changed fixed pool sizes");
  require(errors.empty()&&caster.activeBindings()==bindings&&observer.activeBindings()==bindings,"Actual authored bindings failed during the complete magic flow");
  std::cout<<Value(Value::Map{{"passed",true},{"headless",true},{"graphicsVerified",false},{"headsetVerified",false},{"nodes",static_cast<double>(world->nodes.size())},{"bindings",static_cast<double>(bindings)},{"bindingErrors",static_cast<double>(errors.size())},{"activePlayers",active},{"networkSnapshots",snapshots},{"particleCount",static_cast<double>(caster.particleCount())},{"queuedCasts",queued},{"fireballShared",fireVisible&&peerFire},{"flightAbovePlayerBounds",highFlight},{"frostShared",true},{"lightningBeamShared",true},{"spellSelection",true},{"statusSuppressesCasting",true},{"privateMana",true},{"manaSpent",initialMana-afterLightning},{"fixedParticleIds",true},{"staleEffectsHidden",true},{"fullCapScriptBudget",true},{"fullCapProjectiles",16},{"fullCapEffects",16},{"fullCapStatuses",12},{"fullCapFrames",96},{"fullCapCleanup",true}}).display()<<'\n';return 0;
 }catch(const std::exception& error){std::cerr<<"Magic world probe failed: "<<error.what()<<'\n';return 2;}
}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv){std::vector<std::string> args;for(int i=0;i<argc;++i){const auto size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,argv[i],-1,nullptr,0,nullptr,nullptr);if(size<=0)return 2;std::string value(static_cast<std::size_t>(size),'\0');if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,argv[i],-1,value.data(),size,nullptr,nullptr))return 2;value.pop_back();args.push_back(std::move(value));}return run(args);}
#else
int main(int argc,char** argv){std::vector<std::string> args;for(int i=0;i<argc;++i)args.emplace_back(argv[i]);return run(args);}
#endif
