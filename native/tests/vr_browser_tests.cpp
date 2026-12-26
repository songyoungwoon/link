#include "link/vr_browser.hpp"
#include <algorithm>
#include <cmath>
#include <chrono>
#include <fstream>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>

namespace {
using namespace linkworld;
void check(bool value,const std::string& message){if(!value)throw std::runtime_error("VR browser test: "+message);}
bool close(double a,double b){return std::abs(a-b)<1e-9;}
void checkLayout(const VrBrowser& model){
  const auto widgets=model.widgets();std::set<std::string> ids;
  for(std::size_t i=0;i<widgets.size();++i){const auto& item=widgets[i];const auto& r=item.rect;
    check(ids.insert(item.id).second,"widget IDs remain unique");
    check(r.x>=0&&r.y>=0&&r.width>0&&r.height>0&&r.x+r.width<=1&&r.y+r.height<=1,"all widgets fit the normalized panel");
    if(item.enabled)check(model.hit(r.x+r.width/2,r.y+r.height/2)==std::optional<std::string>(item.id),"each widget has an unambiguous clickable center");
    for(std::size_t j=0;j<i;++j){const auto& q=widgets[j].rect;
      check(std::min(r.x+r.width,q.x+q.width)-std::max(r.x,q.x)<=1e-9||std::min(r.y+r.height,q.y+q.height)-std::max(r.y,q.y)<=1e-9,"widgets do not obscure another interactive target");
    }
  }
}
void bookmarkTests(){
  check(bookmarkAddress(" link://192.168.0.2/link-game ")==std::optional<std::string>("link://192.168.0.2:8000/link-game"),"remote bookmarks normalize default ports");
  check(bookmarkAddress("link://local/room%2Da")==std::optional<std::string>("link://local/room-a"),"local bookmarks normalize the loader world segment");
  for(const auto& address:{"http://127.0.0.1/world","link://local/../room-a","link://local/room-a?token=secret","link://user:password@192.168.0.2/world","link://192.168.0.2:0/world","link://local/a/b","link://local/a\nb"})check(!bookmarkAddress(address),"invalid or credential-bearing bookmark rejected");
  struct OwnedDirectory{std::filesystem::path path;~OwnedDirectory(){std::error_code ignored;const auto actual=std::filesystem::weakly_canonical(path,ignored),temporary=std::filesystem::weakly_canonical(std::filesystem::temp_directory_path(),ignored);if(!ignored&&actual.parent_path()==temporary&&actual.filename().string().starts_with("link-bookmarks-"))std::filesystem::remove_all(actual,ignored);}};
  OwnedDirectory owned{std::filesystem::temp_directory_path()/("link-bookmarks-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))};
  std::filesystem::create_directory(owned.path);const auto file=owned.path/"saved.links";
  VrBrowser browser;check(browser.setBookmarkFile(file),"missing file starts with an empty saved list");browser.showHome();
  browser.setAddress("link://192.168.0.2:8002/link-game");const auto revision=browser.revision();browser.activate("bookmark_toggle");
  check(browser.isBookmarked(browser.address())&&browser.revision()>revision&&std::filesystem::is_regular_file(file),"save world writes persistent data and invalidates the UI");
  checkLayout(browser);const auto open=browser.activate("bookmark_open:0");check(open&&open->kind==VrBrowserCommand::Kind::Open&&open->address==browser.address(),"saved world opens its exact normalized address");
  VrBrowser resumed;check(resumed.setBookmarkFile(file)&&resumed.bookmarks()==browser.bookmarks(),"saved addresses survive a browser restart");
  check(resumed.toggleBookmark("link://192.168.0.2:08002/link-game")&&resumed.bookmarks().empty(),"equivalent ports cannot create duplicate bookmarks");
  for(int index=0;index<24;++index)check(resumed.toggleBookmark("link://local/world-"+std::to_string(index)),"bounded saved slots can be filled");
  check(!resumed.toggleBookmark("link://local/extra")&&resumed.bookmarks().size()==BookmarkStore::maximum,"overflow keeps all previously saved entries");
  resumed.showHome();checkLayout(resumed);check(!resumed.hit(.2,.89)||resumed.hit(.2,.89)==std::optional<std::string>("bookmarks_previous"),"pager targets are explicit");
  resumed.activate("bookmarks_next");checkLayout(resumed);check(resumed.activate("bookmark_open:4")->address=="link://local/world-4","pagination opens the intended saved world");
  resumed.setEditing(true);checkLayout(resumed);check(!resumed.activate("bookmark_remove:4"),"hidden saved list cannot delete during keyboard input");resumed.setEditing(false);
  resumed.activate("bookmark_remove:4");check(resumed.bookmarks().size()==23&&!resumed.isBookmarked("link://local/world-4"),"remove affects only the selected bookmark");checkLayout(resumed);
  resumed.showToolbar("link://local/room-a");resumed.setVoiceState(true,false,true);checkLayout(resumed);check(resumed.activate("voice_toggle")->kind==VrBrowserCommand::Kind::ToggleVoice&&!resumed.activate("voice_mute"),"voice opt-in is a host command and mic stays unavailable before joining");
  resumed.setVoiceState(true,true,false,"Voice connected");checkLayout(resumed);check(resumed.activate("voice_mute")->kind==VrBrowserCommand::Kind::ToggleVoiceMute&&resumed.voiceSummary()=="Voice connected","mic state and summary come from the voice host");
  resumed.setStatus("Loading",true);checkLayout(resumed);check(!resumed.activate("bookmark_open:0")&&!resumed.activate("voice_toggle"),"loading suppresses saved navigation and voice state changes");
  {std::ofstream output(file,std::ios::binary|std::ios::trunc);output<<"LINK-BOOKMARKS 1\r\nlink://local/room-a\r\nlink://local/room%2Da\r\ninvalid\r\n";}
  BookmarkStore recovered;check(recovered.load(file)&&recovered.entries()==std::vector<std::string>{"link://local/room-a"},"bounded loading skips malformed and duplicate rows and accepts CRLF");
  {std::ofstream output(file,std::ios::binary|std::ios::trunc);output<<std::string(65537,'x');}
  check(!recovered.load(file)&&recovered.entries().empty(),"oversized files are rejected without unbounded reads");
  const auto blocked=owned.path/"directory";std::filesystem::create_directory(blocked);BookmarkStore unavailable;check(!unavailable.load(blocked)&&!unavailable.toggle("link://local/room-a")&&unavailable.entries().empty(),"failed atomic replacement cannot create a phantom saved entry");
}
Value layout(const VrBrowser& model){
  Value::Array list;
  for(const auto& widget:model.widgets())list.emplace_back(Value::Map{{"id",widget.id},{"x",widget.rect.x},{"y",widget.rect.y},{"width",widget.rect.width},{"height",widget.rect.height},{"enabled",widget.enabled}});
  return list;
}
void exportLayouts(){
  VrBrowser home,homeKeys,toolbar,toolbarKeys;home.showHome();homeKeys.showHome();homeKeys.setEditing(true);
  toolbar.showToolbar("link://local/room-a");toolbarKeys.showToolbar("link://local/room-a");toolbarKeys.setEditing(true);
  std::cout<<Value(Value::Map{{"home",layout(home)},{"homeKeyboard",layout(homeKeys)},{"toolbar",layout(toolbar)},{"toolbarKeyboard",layout(toolbarKeys)}}).display()<<'\n';
}
}
int main(int argc,char** argv){
  try{
    if(argc==2&&std::string(argv[1])=="--layout"){exportLayouts();return 0;}
    bookmarkTests();
    VrBrowser browser;browser.showHome();check(browser.home()&&!browser.editing()&&!browser.keyboardOpen()&&!browser.busy(),"home exists independently of a loaded world");checkLayout(browser);
    check(!browser.activate("made_up")&&!browser.editing(),"unknown actions cannot mutate state");
    for(const auto& [id,address]:std::vector<std::pair<std::string,std::string>>{{"enter_link","nexus"},{"gallery","heukryong"},{"room_a","room-a"},{"room_b","room-b"},{"motor_lab","motor-lab"}}){
      const auto command=browser.activate(id);check(command&&command->kind==VrBrowserCommand::Kind::Open&&command->address=="link://local/"+address,"shortcuts request the intended LINK world");
    }
    check(!browser.appendText("x")&&browser.address().empty(),"unfocused physical typing does not enter the address");
    const auto before=browser.revision();browser.activate("address");check(browser.editing()&&browser.keyboardOpen()&&browser.revision()>before,"address selection opens focused VR keyboard");checkLayout(browser);
    for(const std::string key:{"key:r","key:o","key:o","key:m","key:-","key:b"})browser.activate(key);
    const auto entered=browser.activate("key:enter");check(entered&&entered->address=="link://local/room-b"&&!browser.editing()&&!browser.keyboardOpen(),"controller-only keyboard can enter and open a new world");
    browser.setEditing(true);browser.clearAddress();browser.activate("key:shift");browser.activate("key:a");browser.activate("key:shift");browser.activate("key:b");
    check(browser.address()=="Ab","virtual shift and lower case have predictable state");browser.activate("key:backspace");check(browser.address()=="A","keyboard backspace removes a character");
    browser.clearAddress();check(browser.appendText("흑룡이")&&browser.address()=="흑룡이","physical UTF-8 text is retained without reinterpretation");browser.backspace();check(browser.address()=="흑룡","backspace removes one complete UTF-8 scalar");browser.backspace();browser.backspace();check(browser.address().empty(),"repeated Unicode backspace reaches an empty field safely");
    check(!browser.setAddress(std::string("\xC0\xAF",2))&&!browser.setAddress(std::string("\xED\xA0\x80",3))&&!browser.setAddress(std::string("\xF4\x90\x80\x80",4)),"overlong, surrogate and out-of-range UTF-8 rejected");
    check(!browser.appendText(std::string("\0",1))&&!browser.setAddress("line\nbreak")&&!browser.setAddress("tab\there"),"address cannot contain embedded control characters");
    check(browser.setAddress(std::string(VrBrowser::addressBytes,'a'))&&!browser.appendText("b")&&browser.address().size()==VrBrowser::addressBytes,"bounded input rejects overflow without truncating existing state");
    check(!browser.setAddress(std::string(VrBrowser::addressBytes+1,'c'))&&browser.address()==std::string(VrBrowser::addressBytes,'a'),"oversized programmatic edit is atomic");
    check(!browser.submit()&&!browser.error().empty(),"normalization cannot exceed the address byte budget");
    for(const auto& [typed,wanted]:std::vector<std::pair<std::string,std::string>>{{"room-a","link://local/room-a"},{" local/hello-world ","link://local/hello-world"},{"192.168.1.50:8001/room-b","link://192.168.1.50:8001/room-b"},{"LINK","link://local/nexus"},{"흑룡이","link://local/heukryong"}}){
      check(browser.setAddress(typed),"test address accepted");const auto command=browser.submit();check(command&&command->address==wanted,"address search resolves local, catalog and remote forms");
    }
    browser.setAddress("https://example.com");check(!browser.submit()&&browser.error().find("LINK")!=std::string::npos,"unsupported URL schemes produce an actionable error");
    browser.setAddress("link://");check(!browser.submit(),"incomplete LINK scheme cannot start navigation");browser.setAddress("");check(!browser.submit(),"empty submit keeps the browser usable");
    browser.showToolbar("link://local/room-a");check(!browser.home()&&browser.address()=="link://local/room-a","in-world browser preserves the current address");checkLayout(browser);
    check(browser.activate("home")->kind==VrBrowserCommand::Kind::Home&&browser.activate("resume")->kind==VrBrowserCommand::Kind::Resume&&browser.activate("reload")->kind==VrBrowserCommand::Kind::Reload,"toolbar distinguishes Home, resume and reload");
    browser.setStatus("Loading the world",true);check(browser.busy()&&!browser.activate("open")&&!browser.activate("room_b")&&!browser.activate("resume")&&!browser.submit(),"busy state cannot duplicate navigation or resume interaction");checkLayout(browser);
    check(browser.activate("cancel")->kind==VrBrowserCommand::Kind::Cancel&&browser.activate("stop_vr")->kind==VrBrowserCommand::Kind::StopVr&&browser.activate("home")->kind==VrBrowserCommand::Kind::Home,"loading still permits cancellation, home and VR exit");
    browser.setStatus("",false);browser.setEditing(true);checkLayout(browser);browser.activate("key:close");check(!browser.editing()&&!browser.keyboardOpen(),"hiding keys releases browser text focus");
    auto revision=browser.revision();browser.setHovered("home");check(browser.hovered()=="home"&&browser.revision()>revision,"hover updates renderer cache key");revision=browser.revision();browser.setHovered("home");check(browser.revision()==revision,"unchanged hover avoids text rerasterization");browser.setHovered("invalid");check(browser.hovered().empty(),"unknown hover cannot manufacture a widget");
    browser.showHome("A world could not be loaded");check(browser.home()&&!browser.error().empty()&&!browser.busy()&&browser.address().empty(),"navigation failure can present VR home without a Runtime");
    VrBrowserRect a{.125,.25,.25,.25},b{.375,.25,.25,.25};check(a.contains(.125,.25)&&!a.contains(.375,.3)&&b.contains(.375,.3),"shared widget edges belong to exactly one half-open rectangle");
    check(!a.contains(std::numeric_limits<double>::quiet_NaN(),.3)&&!VrBrowserRect{0,0,std::numeric_limits<double>::infinity(),1}.contains(.2,.2),"nonfinite rectangle inputs cannot become hits");
    const VrPose panel{{0,1.5,-2},{}};const VrRay ray{{0,1.5,0},{0,0,-2}};const auto center=vrBrowserRayHit(ray,panel,2.1,1.4);
    check(center&&close(center->u,.5)&&close(center->v,.5)&&close(center->distance,2),"ray distance is in meters independently of direction magnitude");
    const auto upperLeft=vrBrowserRayHit({{-.8,2,0},{0,0,-1}},panel,2.1,1.4);check(upperLeft&&upperLeft->u<.5&&upperLeft->v<.5,"ray maps physical upper-left to texture upper-left");
    const VrPose rotated{{3,2,-4},vrQuaternionFromYaw(.73)};const auto origin=vrTransformPoint(rotated,{.2,.3,2});const auto direction=vrRotate(rotated.orientation,{0,0,-1});
    const auto rotatedHit=vrBrowserRayHit({origin,direction},rotated,2.1,1.4);check(rotatedHit&&close(rotatedHit->u,.5+.2/2.1)&&close(rotatedHit->v,.5-.3/1.4),"world-space rotated browser panels retain correct pointer coordinates");
    check(!vrBrowserRayHit({{0,1.5,-3},{0,0,1}},panel)&&!vrBrowserRayHit({{0,1.5,0},{1,0,0}},panel)&&!vrBrowserRayHit({{0,1.5,0},{0,0,0}},panel),"back-side, parallel and zero-direction rays cannot activate UI");
    check(!vrBrowserRayHit(ray,panel,0,1.4)&&!vrBrowserRayHit(ray,panel,2.1,1.4,1)&&!vrBrowserRayHit(ray,{{0,0,0},{0,0,0,0}}),"invalid panel size, reach or orientation is rejected");
    check(!browser.hit(std::numeric_limits<double>::infinity(),.2)&&!browser.hit(-1,.2),"out-of-panel pointer cannot hit a shortcut");
    std::cout<<"VR browser bookmarks persistence, voice controls, layout, keyboard, navigation, UTF-8 budgets and ray geometry passed\n";return 0;
  }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
