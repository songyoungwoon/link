#include "link/vr_browser.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>

namespace linkworld {
namespace {
bool finite(Vec3 v){return std::all_of(v.begin(),v.end(),[](double n){return std::isfinite(n);});}
// Reject overlong sequences, surrogate values, truncated input and non-Unicode scalars.
bool validUtf8(const std::string& input,bool address=false){
  for(std::size_t i=0;i<input.size();){
    const auto initial=static_cast<unsigned char>(input[i]);std::uint32_t scalar=0;std::size_t bytes=0;
    if(initial<0x80){scalar=initial;bytes=1;}
    else if(initial>=0xC2&&initial<=0xDF){scalar=initial&0x1F;bytes=2;}
    else if(initial>=0xE0&&initial<=0xEF){scalar=initial&0x0F;bytes=3;}
    else if(initial>=0xF0&&initial<=0xF4){scalar=initial&7;bytes=4;}
    else return false;
    if(i+bytes>input.size())return false;
    for(std::size_t j=1;j<bytes;++j){const auto byte=static_cast<unsigned char>(input[i+j]);if((byte&0xC0)!=0x80)return false;scalar=(scalar<<6)|(byte&0x3F);}
    if((bytes==2&&scalar<0x80)||(bytes==3&&scalar<0x800)||(bytes==4&&scalar<0x10000)||scalar>0x10FFFF||(scalar>=0xD800&&scalar<=0xDFFF))return false;
    if(address&&(scalar<0x20||scalar==0x7F))return false;
    i+=bytes;
  }
  return true;
}
std::string message(const std::string& input){
  if(!validUtf8(input))return "Invalid text";
  std::string result=input.substr(0,512);
  while(!validUtf8(result)&&!result.empty())result.pop_back();
  for(char& c:result)if(static_cast<unsigned char>(c)<0x20)c=' ';
  return result;
}
std::string trimmed(std::string text){
  const auto space=[](unsigned char c){return c==' '||c=='\t'||c=='\r'||c=='\n';};
  const auto first=std::find_if_not(text.begin(),text.end(),space),last=std::find_if_not(text.rbegin(),text.rend(),space).base();
  return first<last?std::string(first,last):std::string{};
}
std::string lowerAscii(std::string text){for(char& c:text)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return text;}
bool localSegment(const std::string& text){return !text.empty()&&std::all_of(text.begin(),text.end(),[](unsigned char c){return(c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-';});}
}
bool VrBrowserRect::contains(double u,double v) const noexcept{
  return std::isfinite(u)&&std::isfinite(v)&&std::isfinite(x)&&std::isfinite(y)&&std::isfinite(width)&&std::isfinite(height)&&width>0&&height>0&&u>=x&&v>=y&&u<x+width&&v<y+height;
}
std::optional<VrBrowserPointer> vrBrowserRayHit(const VrRay& ray,const VrPose& panel,double width,double height,double maxDistance) noexcept{
  if(!vrValidPose(panel)||!finite(ray.origin)||!finite(ray.direction)||!std::isfinite(width)||!std::isfinite(height)||!std::isfinite(maxDistance)||width<=0||height<=0||maxDistance<=0)return std::nullopt;
  try{
    const auto inverse=vrInverse(panel);const auto origin=vrTransformPoint(inverse,ray.origin);auto direction=vrRotate(inverse.orientation,ray.direction);
    const auto length=std::hypot(std::hypot(direction[0],direction[1]),direction[2]);if(length<1e-9)return std::nullopt;
    for(auto& component:direction)component/=length;
    if(origin[2]<=1e-6||direction[2]>=-1e-8)return std::nullopt;
    const auto distance=-origin[2]/direction[2];if(distance<.001||distance>maxDistance)return std::nullopt;
    const double x=origin[0]+direction[0]*distance,y=origin[1]+direction[1]*distance;
    const double u=x/width+.5,v=.5-y/height;
    if(u<0||u>=1||v<0||v>=1)return std::nullopt;
    return VrBrowserPointer{u,v,distance};
  }catch(...){return std::nullopt;}
}
bool VrBrowser::setBookmarkFile(const std::filesystem::path& file){
  const bool okay=bookmarks_.load(file);bookmarkPage_=0;if(!okay)error_=bookmarks_.error();changed();return okay;
}
bool VrBrowser::toggleBookmark(const std::string& address){
  if(!bookmarks_.toggle(address)){setError(bookmarks_.error());return false;}
  bookmarkPage_=std::min(bookmarkPage_,bookmarks().empty()?std::size_t{0}:(bookmarks().size()-1)/4);error_.clear();changed();return true;
}
void VrBrowser::setVoiceState(bool available,bool enabled,bool muted,const std::string& summary){
  const auto clean=message(summary);if(voiceAvailable_!=available||voiceEnabled_!=enabled||voiceMuted_!=muted||voiceSummary_!=clean){voiceAvailable_=available;voiceEnabled_=enabled;voiceMuted_=muted;voiceSummary_=clean;changed();}
}
void VrBrowser::showHome(const std::string& error){
  home_=true;keyboardOpen_=editing_=busy_=shift_=false;address_.clear();status_.clear();hovered_.clear();error_=message(error);changed();
}
void VrBrowser::showToolbar(const std::string& currentAddress){
  home_=false;keyboardOpen_=editing_=busy_=shift_=false;status_.clear();error_.clear();hovered_.clear();
  if(!setAddress(currentAddress))address_.clear();changed();
}
bool VrBrowser::setAddress(const std::string& utf8){
  if(utf8.size()>addressBytes||!validUtf8(utf8,true))return false;
  if(address_!=utf8){address_=utf8;error_.clear();changed();}return true;
}
bool VrBrowser::appendText(const std::string& utf8){
  if(!editing_||utf8.empty()||utf8.size()>addressBytes-address_.size()||!validUtf8(utf8,true))return false;
  address_+=utf8;error_.clear();changed();return true;
}
void VrBrowser::backspace(){
  if(address_.empty())return;
  std::size_t last=address_.size()-1;while(last>0&&(static_cast<unsigned char>(address_[last])&0xC0)==0x80)--last;
  address_.erase(last);error_.clear();changed();
}
void VrBrowser::clearAddress(){if(!address_.empty()||!error_.empty()){address_.clear();error_.clear();changed();}}
void VrBrowser::setEditing(bool editing){if(editing_!=editing||keyboardOpen_!=editing){editing_=keyboardOpen_=editing;changed();}}
void VrBrowser::setStatus(const std::string& text,bool busy){const auto clean=message(text);if(status_!=clean||busy_!=busy){status_=clean;busy_=busy;changed();}}
void VrBrowser::setError(const std::string& error){const auto clean=message(error);if(error_!=clean){error_=clean;changed();}}
void VrBrowser::setHovered(const std::string& id){
  std::string next;
  if(!id.empty())for(const auto& widget:widgets())if(widget.id==id&&widget.enabled){next=id;break;}
  if(hovered_!=next){hovered_=std::move(next);changed();}
}
std::vector<VrBrowserWidget> VrBrowser::widgets() const{
  std::vector<VrBrowserWidget> result;result.reserve(80);
  const auto add=[&](const std::string& id,const std::string& label,VrBrowserRect rect,VrBrowserWidgetKind kind=VrBrowserWidgetKind::Button,bool enabled=true,bool accent=false){result.push_back({id,label,rect,kind,enabled,accent});};
  if(!home_){add("home","Home",{.055,.13,.13,.055});add("reload","Reload",{.20,.13,.13,.055},VrBrowserWidgetKind::Button,!busy_);add("resume","Resume world",{.345,.13,.22,.055},VrBrowserWidgetKind::Button,!busy_,true);}
  if(busy_)add("cancel","Cancel loading",{.64,.13,.16,.055});
  if(!home_&&!busy_)add("voice_mute",voiceMuted_?"Unmute mic":"Mute mic",{.585,.13,.215,.055},VrBrowserWidgetKind::Button,voiceEnabled_);
  add("stop_vr","Exit VR",{.82,.13,.125,.055});
  add("address",address_.empty()?"link://world":address_,{.055,.215,.715,.08},VrBrowserWidgetKind::Address);
  add("open","Open",{.79,.215,.155,.08},VrBrowserWidgetKind::Button,!busy_,true);
  add("enter_link","Enter LINK",{.34,.335,.32,.075},VrBrowserWidgetKind::Button,!busy_,true);
  add("bookmark_toggle",isBookmarked(address_)?"Remove saved":"Save world",{.055,.335,.23,.075},VrBrowserWidgetKind::Button,!busy_&&bookmarkAddress(address_).has_value());
  if(!home_)add("voice_toggle",voiceEnabled_?"Leave voice":"Join voice",{.69,.335,.255,.075},VrBrowserWidgetKind::Button,!busy_&&voiceAvailable_,voiceEnabled_);
  add("gallery","흑룡이 전시회",{.055,.45,.2075,.11},VrBrowserWidgetKind::Button,!busy_);
  add("room_a","Room A",{.2825,.45,.2075,.11},VrBrowserWidgetKind::Button,!busy_);
  add("room_b","Room B",{.51,.45,.2075,.11},VrBrowserWidgetKind::Button,!busy_);
  add("motor_lab","Motor Lab",{.7375,.45,.2075,.11},VrBrowserWidgetKind::Button,!busy_);
  if(!keyboardOpen_&&!bookmarks().empty()){
    const auto begin=bookmarkPage_*4,end=std::min(begin+4,bookmarks().size());
    for(std::size_t index=begin;index<end;++index){const double y=.612+(index-begin)*.065;
      add("bookmark_open:"+std::to_string(index),bookmarks()[index],{.055,y,.80,.055},VrBrowserWidgetKind::Button,!busy_);
      add("bookmark_remove:"+std::to_string(index),"X",{.88,y,.065,.055},VrBrowserWidgetKind::Button,!busy_);
    }
    if(bookmarks().size()>4){add("bookmarks_previous","Previous",{.055,.89,.20,.05},VrBrowserWidgetKind::Button,!busy_&&bookmarkPage_>0);add("bookmarks_next","Next",{.745,.89,.20,.05},VrBrowserWidgetKind::Button,!busy_&&end<bookmarks().size());}
  }
  if(keyboardOpen_){
    constexpr double start=.055,span=.89,gap=.005,width=(span-9*gap)/10,height=.047;
    const std::array<std::string,4> rows{"1234567890","qwertyuiop","asdfghjkl","zxcvbnm./:"};
    for(std::size_t row=0;row<rows.size();++row){const double offset=(10-rows[row].size())*(width+gap)/2;
      for(std::size_t column=0;column<rows[row].size();++column){const auto c=rows[row][column];const char shown=shift_&&c>='a'&&c<='z'?static_cast<char>(c-'a'+'A'):c;
        add(std::string("key:")+c,std::string(1,shown),{start+offset+column*(width+gap),.612+row*.057,width,height},VrBrowserWidgetKind::Key);
      }
    }
    add("key:shift",shift_?"abc":"ABC",{.055,.844,.095,.049},VrBrowserWidgetKind::Key);
    const std::string punctuation="-_%[]@?";
    for(std::size_t i=0;i<punctuation.size();++i)add(std::string("key:")+punctuation[i],std::string(1,punctuation[i]),{.16+i*.075,.844,.068,.049},VrBrowserWidgetKind::Key);
    add("key:clear","Clear",{.055,.905,.15,.05},VrBrowserWidgetKind::Key);
    add("key:space","Space",{.215,.905,.20,.05},VrBrowserWidgetKind::Key);
    add("key:backspace","Backspace",{.425,.905,.20,.05},VrBrowserWidgetKind::Key);
    add("key:close","Hide keys",{.635,.905,.145,.05},VrBrowserWidgetKind::Key);
    add("key:enter","Go",{.79,.905,.155,.05},VrBrowserWidgetKind::Key,!busy_,true);
  }
  return result;
}
std::optional<std::string> VrBrowser::hit(double u,double v) const{
  for(const auto& widget:widgets())if(widget.enabled&&widget.rect.contains(u,v))return widget.id;
  return std::nullopt;
}
std::optional<VrBrowserCommand> VrBrowser::activate(const std::string& id){
  const auto items=widgets();const auto found=std::find_if(items.begin(),items.end(),[&](const auto& item){return item.id==id&&item.enabled;});
  if(found==items.end())return std::nullopt;
  if(id=="address"){setEditing(true);return std::nullopt;}
  if(id=="bookmark_toggle"){toggleBookmark(address_);return std::nullopt;}
  if(id=="voice_toggle")return VrBrowserCommand{VrBrowserCommand::Kind::ToggleVoice,{}};
  if(id=="voice_mute")return VrBrowserCommand{VrBrowserCommand::Kind::ToggleVoiceMute,{}};
  if(id=="bookmarks_previous"){--bookmarkPage_;changed();return std::nullopt;}
  if(id=="bookmarks_next"){++bookmarkPage_;changed();return std::nullopt;}
  for(std::size_t index=0;index<bookmarks().size();++index){
    if(id=="bookmark_open:"+std::to_string(index)){setEditing(false);setAddress(bookmarks()[index]);return VrBrowserCommand{VrBrowserCommand::Kind::Open,address_};}
    if(id=="bookmark_remove:"+std::to_string(index)){const auto saved=bookmarks()[index];toggleBookmark(saved);return std::nullopt;}
  }
  if(id=="open"||id=="key:enter")return submit();
  if(id=="home")return VrBrowserCommand{VrBrowserCommand::Kind::Home,{}};
  if(id=="reload")return VrBrowserCommand{VrBrowserCommand::Kind::Reload,address_};
  if(id=="resume")return VrBrowserCommand{VrBrowserCommand::Kind::Resume,{}};
  if(id=="stop_vr")return VrBrowserCommand{VrBrowserCommand::Kind::StopVr,{}};
  if(id=="cancel")return VrBrowserCommand{VrBrowserCommand::Kind::Cancel,{}};
  const std::map<std::string,std::string> shortcuts{{"enter_link","nexus"},{"gallery","heukryong"},{"room_a","room-a"},{"room_b","room-b"},{"motor_lab","motor-lab"}};
  if(const auto shortcut=shortcuts.find(id);shortcut!=shortcuts.end()){setEditing(false);return VrBrowserCommand{VrBrowserCommand::Kind::Open,"link://local/"+shortcut->second};}
  if(id=="key:shift"){shift_=!shift_;changed();}
  else if(id=="key:close")setEditing(false);
  else if(id=="key:clear")clearAddress();
  else if(id=="key:backspace")backspace();
  else if(id=="key:space")appendText(" ");
  else if(id.starts_with("key:")&&id.size()==5){char c=id.back();if(shift_&&c>='a'&&c<='z')c=static_cast<char>(c-'a'+'A');appendText(std::string(1,c));}
  return std::nullopt;
}
std::optional<VrBrowserCommand> VrBrowser::submit(){
  if(busy_)return std::nullopt;
  auto target=trimmed(address_);const auto term=lowerAscii(target);
  const std::map<std::string,std::string> catalog{{"link","nexus"},{"enter link","nexus"},{"hello world","hello-world"},{"room a","room-a"},{"room b","room-b"},{"motor lab","motor-lab"},{"gallery","heukryong"},{"heukryong","heukryong"},{"흑룡이","heukryong"},{"흑룡이 전시회","heukryong"}};
  if(const auto item=catalog.find(term);item!=catalog.end())target="link://local/"+item->second;
  else if(target.starts_with("link://")){}
  else if(target.find("://")!=std::string::npos){setError("Use a LINK address: link://server/world");return std::nullopt;}
  else if(localSegment(target))target="link://local/"+target;
  else if(target.starts_with("local/")||target.find('/')!=std::string::npos)target="link://"+target;
  else{setError(target.empty()?"Enter a LINK address or choose a world":"Use a LINK address: link://server/world");return std::nullopt;}
  if(target.size()>addressBytes||target=="link://"||target.find(' ')!=std::string::npos){setError("Enter a complete LINK address without spaces");return std::nullopt;}
  setAddress(target);setEditing(false);return VrBrowserCommand{VrBrowserCommand::Kind::Open,target};
}
} // namespace linkworld
