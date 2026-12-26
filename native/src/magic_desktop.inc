// Runs only when --magic-smoke is explicitly requested. All input uses the
// browser's native keyboard route; authoritative effects arrive over LINK TCP.
struct MagicSmokeEvidence {
  std::size_t nodes=0,bindings=0,particles=0,worldTextures=0,worldModels=0,captures=0;
  std::vector<std::uint32_t> bodyIds,trailIds,burstIds;
  double preCastMana=0,observedSpend=0,lastMana=0,lastHp=0,menuCast=0,menuMana=0,queuedCasts=0;
  bool fixedParticleIds=true,menuSuppressed=false,menuManaPreserved=false,homeReleased=false;
  bool freeCursorPalette=false,uiNoCast=false,resumeClickConsumed=false;
};
MagicSmokeEvidence magicEvidence;

void Desktop::magicSmoke(){
  auto& evidence=magicEvidence;
  const auto fail=[&](const std::string& reason){finishMagicSmoke(false,reason);};
  if(Clock::now()-started_>std::chrono::seconds(45)){fail("Magic graphics smoke timeout at stage "+std::to_string(magicStage_));return;}
  if(!navigator_.error().empty()||!renderError_.empty()||!sharedError_.empty()){fail(navigator_.error()+renderError_+sharedError_);return;}
  if(navigator_.loading()||textures_.loading()||connection_.active())return;
  auto* runtime=navigator_.current();
  if(magicStage_==12){
    evidence.homeReleased=!runtime&&!shared_&&!textures_.count()&&!models_.count()&&!models_.stats().bytes&&!counters().activeWorlds&&!counters().activeBindings;
    if(!evidence.homeReleased){fail("Magic world resources survived Home");return;}
    if(glGetError()!=GL_NO_ERROR){fail("OpenGL error after magic world cleanup");return;}
    finishMagicSmoke(true);return;
  }
  if(!runtime||!runtime->sharedState())return;
  const auto& snapshot=*runtime->sharedState();
  const auto& self=snapshot.at("self").map();
  const auto& magic=snapshot.at("magic").map();
  const auto& owner=self.at("id").string();
  const double mana=magic.at("mana").number(),hp=self.at("hp").number();
  evidence.lastMana=mana;evidence.lastHp=hp;
  const auto elapsed=std::chrono::duration<double>(Clock::now()-magicTime_).count();
  const auto press=[&](WPARAM key){SendMessageW(window_,WM_KEYDOWN,key,0);SendMessageW(window_,WM_KEYUP,key,0);};
  const auto advance=[&](int stage){magicStage_=stage;magicTime_=Clock::now();};
  const auto take=[&](const wchar_t* suffix){
    auto path=magicSmokePath;path.replace_extension(suffix);
    if(!capture(path)||glGetError()!=GL_NO_ERROR)return false;
    ++evidence.captures;return true;
  };
  const auto hasSpell=[&](const char* collection,const char* spell){
    const auto& items=magic.at(collection).array();
    return std::any_of(items.begin(),items.end(),[&](const Value& value){const auto& item=value.map();return item.at("owner").string()==owner&&item.at("spell").string()==spell&&item.at("remaining").number()>0;});
  };
  const auto liveParticles=[&](const char* system){
    const auto* engine=runtime->particleEngine();if(!engine)return false;
    for(auto id:engine->ids(system)){const auto particle=engine->get(system,id);if(particle&&particle->position[1]>-100&&particle->radius>.01)return true;}
    return false;
  };
  const auto paid=[&](){
    const double spent=evidence.preCastMana-mana;
    if(spent<.5)return false;
    evidence.observedSpend+=spent;return true;
  };
  if(magicStage_==0){
    if(frames_<8||snapshot.at("tick").number()<2)return;
    evidence=MagicSmokeEvidence{};
    evidence.nodes=runtime->nodes().size();evidence.bindings=runtime->activeBindings();evidence.particles=runtime->particleCount();
    evidence.worldTextures=textures_.count();evidence.worldModels=models_.count();
    const auto expected=static_cast<std::size_t>(std::count_if(runtime->nodes().begin(),runtime->nodes().end(),[](const auto& node){return !node.definition.script.empty();}));
    if(runtime->world().id!="link-game"||evidence.bindings!=expected||!expected||evidence.nodes>500||evidence.particles!=256||!evidence.worldTextures){fail("Authored magic world, all Script bindings, GPU text or fixed particle contract failed");return;}
    const auto* engine=runtime->particleEngine();
    if(!engine){fail("No magic particle engine");return;}
    evidence.bodyIds=engine->ids("magic_bodies");evidence.trailIds=engine->ids("magic_trails");evidence.burstIds=engine->ids("magic_bursts");
    if(evidence.bodyIds.size()!=32||evidence.trailIds.size()!=96||evidence.burstIds.size()!=128){fail("Authored magic slot budgets are incorrect");return;}
    magicInitialMana_=mana;magicInitialHp_=hp;
    if(hp<=0||hp>=self.at("maxHp").number()){fail("Isolated GPU fixture must join with partially depleted HP");return;}
    SetFocus(viewport_);const auto position=valueVec3(self.at("position"));camera_.jump(position,add(position,Vec3{0,.14,-1}));
    updateViewer(*runtime,camera_);runtime->update(.02);
    const double beforeUiCast=runtime->find("magic_control").state.at("cast").number();
    const auto sendClick=[&](int x,int y){SendMessageW(viewport_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));SendMessageW(viewport_,WM_LBUTTONUP,0,MAKELPARAM(x,y));};
    sendClick(viewWidth_/2,viewHeight_/2);
    if(!mouseLookLocked_){fail("Palette regression could not enter mouse look");return;}
    press(VK_ESCAPE);
    const auto choose=[&](const std::string& spell){
      const auto& nodes=runtime->nodes();const auto found=std::find_if(nodes.begin(),nodes.end(),[&](const auto& node){return node.definition.id=="select_"+spell+"_rune";});
      if(found==nodes.end())return false;const auto matrices=sceneMatrices(*runtime);const auto point=matrices.world[static_cast<std::size_t>(found-nodes.begin())].point({0,0,0});
      const auto offset=sub(point,camera_.eye());const double depth=dot(offset,camera_.forward()),tangent=std::tan(45*pi/360),aspect=double(viewWidth_)/viewHeight_;if(depth<=0)return false;
      const int x=static_cast<int>((1+dot(offset,camera_.right())/(depth*tangent*aspect))*viewWidth_/2),y=static_cast<int>((1-dot(offset,camera_.up())/(depth*tangent))*viewHeight_/2);
      if(uiTargetAt(x,y).empty())return false;sendClick(x,y);
      return !mouseLookLocked_&&runtime->find("magic_control").state.at("selected").string()==spell;
    };
    evidence.freeCursorPalette=choose("frost")&&choose("heal");
    evidence.uiNoCast=runtime->find("magic_control").state.at("cast").number()==beforeUiCast;
    if(!evidence.freeCursorPalette||!evidence.uiNoCast){fail("Esc/free-cursor palette selection locked the pointer or leaked into casting");return;}
    const auto beforeResumeClicks=clicks_;sendClick(2,2);
    evidence.resumeClickConsumed=mouseLookLocked_&&clicks_==beforeResumeClicks&&runtime->find("magic_control").state.at("cast").number()==beforeUiCast;
    if(!evidence.resumeClickConsumed){fail("Returning to combat leaked the resume click into casting");return;}
    if(!take(L".overview.bmp")){fail("Overview GPU capture failed");return;}
    press('1');advance(1);return;
  }
  const auto expectedBindings=static_cast<std::size_t>(std::count_if(runtime->nodes().begin(),runtime->nodes().end(),[](const auto& node){return !node.definition.script.empty();}));
  const auto* engine=runtime->particleEngine();
  evidence.fixedParticleIds=evidence.fixedParticleIds&&engine&&runtime->particleCount()==256&&engine->ids("magic_bodies")==evidence.bodyIds&&engine->ids("magic_trails")==evidence.trailIds&&engine->ids("magic_bursts")==evidence.burstIds;
  if(!evidence.fixedParticleIds||runtime->activeBindings()!=expectedBindings){fail("Magic Scripts failed or particle slots changed while casting");return;}
  if(magicStage_==1&&elapsed>.12){
    if(runtime->find("magic_control").state.at("selected").string()!="fireball"){fail("Native key 1 did not select fireball");return;}
    evidence.preCastMana=mana;SendMessageW(viewport_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(viewWidth_/2,viewHeight_/2));SendMessageW(viewport_,WM_LBUTTONUP,0,MAKELPARAM(viewWidth_/2,viewHeight_/2));advance(2);return;
  }
  if(magicStage_==2&&elapsed>.18&&hasSpell("projectiles","fireball")&&runtime->find("magic_projectile_fx").transform.visible&&liveParticles("magic_bodies")&&liveParticles("magic_trails")){
    if(!paid()||!take(L".fireball.bmp")){fail("Fireball did not spend authoritative mana or render body/trail GPU capture");return;}
    magicFireball_=true;magicStage_=3;return;
  }
  if(magicStage_==3&&elapsed>.45){press('2');evidence.preCastMana=mana;press('F');advance(4);return;}
  if(magicStage_==4&&elapsed>.18&&hasSpell("projectiles","frost")&&runtime->find("magic_projectile_fx").transform.visible&&liveParticles("magic_bodies")&&liveParticles("magic_trails")){
    if(runtime->find("magic_control").state.at("selected").string()!="frost"||!paid()||!take(L".frost.bmp")){fail("Frost native selection, mana or GPU capture failed");return;}
    magicFrost_=true;magicStage_=5;return;
  }
  if(magicStage_==5&&elapsed>.45){press('3');evidence.preCastMana=mana;press('F');advance(6);return;}
  if(magicStage_==6&&hasSpell("effects","lightning")&&runtime->find("magic_impact_fx").transform.visible&&runtime->find("magic_lightning_beam").transform.visible&&liveParticles("magic_bursts")){
    if(runtime->find("magic_control").state.at("selected").string()!="lightning"||!paid()||!take(L".lightning.bmp")){fail("Lightning native selection, mana or GPU beam capture failed");return;}
    magicLightning_=true;magicStage_=7;return;
  }
  if(magicStage_==7&&elapsed>.45){
    const auto position=valueVec3(self.at("position"));camera_.jump(position,add(position,Vec3{0,-.85,-1}));press('4');advance(8);return;
  }
  if(magicStage_==8&&elapsed>.12){evidence.preCastMana=mana;press('F');advance(9);return;}
  if(magicStage_==9&&elapsed>.40&&hasSpell("effects","heal")&&runtime->find("magic_impact_fx").transform.visible&&liveParticles("magic_bursts")){
    if(runtime->find("magic_control").state.at("selected").string()!="heal"||hp<=magicInitialHp_||!paid()||!take(L".heal.bmp")){fail("Heal did not restore authoritative HP, spend mana or render GPU ring");return;}
    magicHeal_=true;evidence.queuedCasts=runtime->find("magic_control").state.at("cast").number();
    if(evidence.queuedCasts!=4){fail("Four native casts did not queue exactly four actions");return;}
    // Select a ready attack before testing the menu. A cooling-down heal would
    // otherwise conceal a broken menu guard.
    press('1');advance(10);return;
  }
  if(magicStage_==10&&elapsed>.30){
    bool fireballReady=false;for(const auto& value:magic.at("cooldowns").array()){const auto& cooldown=value.map();if(cooldown.at("spell").string()=="fireball")fireballReady=cooldown.at("remaining").number()==0;}
    if(!fireballReady)return;
    evidence.menuCast=runtime->find("magic_control").state.at("cast").number();evidence.menuMana=mana;
    press(VK_TAB);if(!runtime->find("journey_hud").state.at("statusOpen").boolean()){fail("Native Tab did not open status menu");return;}
    press('F');advance(11);return;
  }
  if(magicStage_==11&&elapsed>.35){
    evidence.menuSuppressed=runtime->find("journey_hud").state.at("statusOpen").boolean()&&runtime->find("magic_control").state.at("cast").number()==evidence.menuCast;
    // Regeneration may raise mana during a slow graphics test; it must not fall.
    evidence.menuManaPreserved=mana>=evidence.menuMana-.01;
    if(!evidence.menuSuppressed||!evidence.menuManaPreserved){fail("Status menu leaked native F into a spell or spent mana");return;}
    press(VK_TAB);if(runtime->find("journey_hud").state.at("statusOpen").boolean()){fail("Native Tab did not close status menu");return;}
    if(evidence.observedSpend<70||!magicFireball_||!magicFrost_||!magicLightning_||!magicHeal_){fail("Not all four authoritative spells were observed");return;}
    command(Home);advance(12);return;
  }
}

void Desktop::finishMagicSmoke(bool okay,const std::string& failure){
  const auto& e=magicEvidence;
  if(!magicSmokePath.parent_path().empty())std::filesystem::create_directories(magicSmokePath.parent_path());
  if(!okay){auto screenshot=magicSmokePath;screenshot.replace_extension(L".failed.bmp");capture(screenshot);}
  const Value report=Value::Map{
    {"passed",okay},{"failure",failure},{"stage",magicStage_},{"nodes",static_cast<double>(e.nodes)},
    {"bindings",static_cast<double>(e.bindings)},{"particleCount",static_cast<double>(e.particles)},
    {"fixedParticleIds",e.fixedParticleIds},{"worldTextures",static_cast<double>(e.worldTextures)},{"worldModels",static_cast<double>(e.worldModels)},
    {"nativeKeyboardFireball",magicFireball_},{"nativeKeyboardFrost",magicFrost_},{"nativeKeyboardLightning",magicLightning_},{"nativeKeyboardHeal",magicHeal_},
    {"freeCursorPalette",e.freeCursorPalette},{"uiDoesNotCast",e.uiNoCast},{"resumeClickConsumed",e.resumeClickConsumed},
    {"queuedCasts",e.queuedCasts},{"initialMana",magicInitialMana_},{"finalMana",e.lastMana},{"manaSpent",e.observedSpend},
    {"initialHp",magicInitialHp_},{"finalHp",e.lastHp},{"statusSuppressesCasting",e.menuSuppressed},{"statusPreservesMana",e.menuManaPreserved},
    {"homeReleasesResources",e.homeReleased},{"liveModelsAfterHome",static_cast<double>(models_.count())},{"liveTexturesAfterHome",static_cast<double>(textures_.count())},
    {"gpuCaptures",static_cast<double>(e.captures)},{"renderedFrames",static_cast<double>(frames_)},{"graphics",glDescription_},
    {"graphicsVerified",okay},{"headsetVerified",false}};
  std::ofstream out(magicSmokePath);out<<report.display()<<'\n';out.close();
  std::cout<<(okay?"Magic GPU smoke PASS\n":"Magic GPU smoke FAIL: "+failure+"\n");
  magicSmokePath.clear();exitCode_=okay?0:2;DestroyWindow(window_);
}
