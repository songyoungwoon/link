// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "link/interaction.hpp"
#include "link/runtime.hpp"
#include <iostream>
#include <stdexcept>
namespace {
using namespace linkworld;
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::shared_ptr<World> fixture(){
  auto world=std::make_shared<World>();world->extensions={"input-v1","shared-state-v1"};
  auto add=[&](const std::string& id,Kind kind,std::size_t parent,const std::string& script="",Value::Map config={}){
    NodeDefinition node;node.id=id;node.kind=kind;node.parent=parent;node.script=script;node.config=std::move(config);world->nodes.push_back(std::move(node));return world->nodes.size()-1;
  };
  const auto root=add("root",Kind::Object,noParent);
  const auto panel=add("palette",Kind::Component,root,"palette.script",{{"inputRole","ui"}});
  const auto group=add("button_group",Kind::Component,panel);
  add("button",Kind::Element,group);
  const auto monster=add("monster",Kind::Component,root,"monster.script");
  add("monster_body",Kind::Element,monster);
  add("leaf_role",Kind::Element,monster,"",{{"inputRole","ui"}});
  const auto nested=add("nested_world_binding",Kind::Component,panel,"monster.script");
  add("nested_body",Kind::Element,nested);
  const auto input=add("input_only",Kind::Component,panel,"input.script",{{"inputRole","ui"}});
  add("input_body",Kind::Element,input);
  add("decoration",Kind::Element,root,"",{{"inputRole","ui"}});
  world->programs["palette.script"]=parseScript(R"(
on onStart(ctx){ctx.setState({selected:0});}
on onInteract(ctx,event){ctx.setState({selected:ctx.getState().selected+1});}
)","palette.script");
  world->programs["monster.script"]=parseScript(R"(
on onInteract(ctx,event){ctx.sendAction("attack",{target:"slime_0"});}
)","monster.script");
  world->programs["input.script"]=parseScript(R"(
on onInput(ctx,event){if(event.action=="primary"){ctx.sendAction("cast",{spell:"fireball",direction:[0,0,-1]});}}
)","input.script");
  return world;
}
void classification(){
  Runtime runtime(fixture());runtime.start();
  check(isUiInteraction(runtime,"button"),"A picked child must inherit its closest UI interaction binding");
  check(isUiInteraction(runtime,"palette"),"The UI binding itself retains its interaction role");
  check(!isUiInteraction(runtime,"monster_body")&&runtime.hasInteraction("monster_body"),"Ordinary monster interactions must not become UI");
  check(!isUiInteraction(runtime,"leaf_role"),"A leaf cannot reclassify an unmarked binding");
  check(!isUiInteraction(runtime,"nested_body"),"A UI ancestor cannot reclassify a nearer world interaction binding");
  check(!isUiInteraction(runtime,"input_body"),"Input-only bindings cannot claim a UI click or fall through to outer bindings");
  check(!isUiInteraction(runtime,"decoration"),"An unbound decorative node cannot claim a UI click");
  check(!isUiInteraction(runtime,"")&&!isUiInteraction(runtime,"missing"),"Unknown picks must be ignored safely");
  const auto before=runtime.find("palette").state;
  int actions=0;runtime.setActionSink([&](const std::string&,Value::Map){++actions;return true;});
  for(int i=0;i<20;++i)check(isUiInteraction(runtime,"button"),"Repeated hover classification must remain valid");
  check(runtime.find("palette").state==before&&actions==0,"UI classification must never invoke a script or publish combat");
  check(runtime.interact("button")=="palette"&&runtime.find("palette").state.at("selected").number()==1&&actions==0,"An explicit UI selection must still reach its original hook without a combat action");
  runtime.interact("monster_body");
  check(actions==1,"Non-UI world interaction behavior must remain available");
  check(runtime.input("primary","controller")&&actions==2,"Semantic primary behavior must remain separate from UI classification");
}
void visibilityAndPicking(){
  Runtime runtime(fixture());runtime.start();
  for(const char* id:{"root","palette","button_group","button"}){
    auto& node=runtime.find(id);
    node.transform.visible=false;
    check(!isUiInteraction(runtime,"button"),"Hidden ancestry cannot expose a UI target");
    node.transform.visible=true;
    node.definition.raycast=false;
    check(!isUiInteraction(runtime,"button"),"Excluded raycast ancestry cannot expose a UI target");
    node.definition.raycast=true;
  }
  runtime.find("button").overrideStyle={{"opacity",0}};
  check(!isUiInteraction(runtime,"button"),"Fully transparent picked geometry must remain excluded");
  runtime.find("button").overrideStyle.clear();
  check(isUiInteraction(runtime,"button"),"Restoring visibility must restore UI classification");
}
void invalidMetadataAndAncestry(){
  Runtime runtime(fixture());runtime.start();
  for(const Value& role:{Value(nullptr),Value(false),Value(1),Value(Value::Array{}),Value(Value::Map{}),Value(""),Value("UI"),Value("world")}){
    runtime.find("palette").definition.config["inputRole"]=role;
    check(!isUiInteraction(runtime,"button"),"Only the exact string UI role is recognized");
  }
  runtime.find("palette").definition.config.erase("inputRole");
  runtime.find("button_group").definition.config["inputRole"]="ui";
  check(!isUiInteraction(runtime,"button"),"Unbound intermediate nodes cannot opt a binding into UI");
  runtime.find("palette").definition.config["inputRole"]="ui";
  check(isUiInteraction(runtime,"button"),"Unrelated config fields must not prevent the valid UI role");
  auto& root=runtime.find("root");const auto original=root.definition.parent;
  root.definition.parent=runtime.nodes().size()+1;
  check(!isUiInteraction(runtime,"button"),"Malformed parent indices must fail closed");
  root.definition.parent=3;
  check(!isUiInteraction(runtime,"button"),"Cyclic ancestry must be bounded and fail closed");
  root.definition.parent=original;
}
void failedBinding(){
  auto world=fixture();
  world->programs["palette.script"]=parseScript(R"(
on onStart(ctx){ctx.setTransform("missing",{visible:false});}
on onInteract(ctx,event){}
)","palette.script");
  int errors=0;Runtime runtime(world,[&](bool error,const std::string&){if(error)++errors;});runtime.start();
  check(errors==1&&!runtime.hasInteraction("button")&&!isUiInteraction(runtime,"button"),"A disabled UI binding cannot claim an interaction");
}
}
int main(){try{classification();visibilityAndPicking();invalidMetadataAndAncestry();failedBinding();std::cout<<"PASS UI interaction ownership, picking visibility, invalid metadata and no side effects\n";return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
