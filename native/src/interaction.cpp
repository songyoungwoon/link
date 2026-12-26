// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "link/interaction.hpp"
#include "link/runtime.hpp"
#include <algorithm>
namespace linkworld {
bool isUiInteraction(const Runtime& runtime,const std::string& hitId) noexcept {
  try {
    const auto& nodes=runtime.nodes();
    const auto found=std::find_if(nodes.begin(),nodes.end(),[&](const auto& node){return node.definition.id==hitId;});
    if(found==nodes.end())return false;
    const auto picked=static_cast<std::size_t>(found-nodes.begin());
    const RuntimeNode* binding=nullptr;
    auto ancestor=picked;
    for(std::size_t depth=0;ancestor!=noParent;++depth){
      if(depth>=nodes.size()||ancestor>=nodes.size())return false;
      const auto& node=nodes[ancestor];
      if(!node.transform.visible||!node.definition.raycast)return false;
      if(!binding&&!node.definition.script.empty())binding=&node;
      ancestor=node.definition.parent;
    }
    if(!binding)return false;
    const auto role=binding->definition.config.find("inputRole");
    if(role==binding->definition.config.end())return false;
    const auto* value=std::get_if<std::string>(&role->second.data);
    if(!value||*value!="ui")return false;
    if(found->definition.kind==Kind::Element&&runtime.material(picked).opacity<=0)return false;
    return runtime.hasInteraction(hitId);
  }catch(...){return false;}
}
} // namespace linkworld
