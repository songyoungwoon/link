#pragma once
#include "vr.hpp"
#include "bookmarks.hpp"
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace linkworld {
// Normalized texture coordinates: origin at the panel's upper-left corner.
struct VrBrowserRect {
  double x=0,y=0,width=0,height=0;
  bool contains(double u,double v) const noexcept;
};
enum class VrBrowserWidgetKind { Address,Button,Key };
struct VrBrowserWidget {
  std::string id,label;VrBrowserRect rect;
  VrBrowserWidgetKind kind=VrBrowserWidgetKind::Button;
  bool enabled=true,accent=false;
};
struct VrBrowserCommand {
  enum class Kind { Open,Home,Reload,Resume,Cancel,StopVr,ToggleVoice,ToggleVoiceMute };
  Kind kind=Kind::Open;std::string address;
};
struct VrBrowserPointer { double u=0,v=0,distance=0; };
// Panel lies on local Z=0, has its front on +Z, and retains physical head pose.
std::optional<VrBrowserPointer> vrBrowserRayHit(const VrRay&,const VrPose& panel,
  double width=2.4,double height=1.6,double maxDistance=8) noexcept;

// Browser chrome owns this state; it is not a scripted World and has no Runtime.
class VrBrowser {
public:
  static constexpr std::size_t addressBytes=2048;
  bool setBookmarkFile(const std::filesystem::path&);
  const std::vector<std::string>& bookmarks() const noexcept{return bookmarks_.entries();}
  bool toggleBookmark(const std::string&);
  bool isBookmarked(const std::string& address) const{return bookmarks_.contains(address);}
  void setVoiceState(bool available,bool enabled,bool muted,const std::string& summary={});
  const std::string& voiceSummary() const noexcept{return voiceSummary_;}
  void showHome(const std::string& error={});
  void showToolbar(const std::string& currentAddress);
  bool home() const noexcept{return home_;}
  bool keyboardOpen() const noexcept{return keyboardOpen_;}
  bool editing() const noexcept{return editing_;}
  bool busy() const noexcept{return busy_;}
  const std::string& address() const noexcept{return address_;}
  const std::string& status() const noexcept{return status_;}
  const std::string& error() const noexcept{return error_;}
  const std::string& hovered() const noexcept{return hovered_;}
  std::size_t revision() const noexcept{return revision_;}
  bool setAddress(const std::string& utf8);
  bool appendText(const std::string& utf8);
  void backspace();void clearAddress();void setEditing(bool);
  void setStatus(const std::string& message,bool busy=false);
  void setError(const std::string&);void setHovered(const std::string& id);
  std::vector<VrBrowserWidget> widgets() const;
  std::optional<std::string> hit(double u,double v) const;
  std::optional<VrBrowserCommand> activate(const std::string& id);
  std::optional<VrBrowserCommand> submit();
private:
  BookmarkStore bookmarks_;std::size_t bookmarkPage_=0;
  bool voiceAvailable_=false,voiceEnabled_=false,voiceMuted_=true;std::string voiceSummary_;
  bool home_=true,keyboardOpen_=false,editing_=false,busy_=false,shift_=false;
  std::string address_,status_,error_,hovered_;std::size_t revision_=1;
  void changed() noexcept{++revision_;}
};
} // namespace linkworld
