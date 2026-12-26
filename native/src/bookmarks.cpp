// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#include "link/bookmarks.hpp"
#include "link/remote.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <fstream>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
namespace linkworld {
std::optional<std::string> bookmarkAddress(const std::string& source){
  if(source.size()>2048)return std::nullopt;
  const auto first=source.find_first_not_of(" \t\r\n"),last=source.find_last_not_of(" \t\r\n");
  if(first==std::string::npos)return std::nullopt;
  auto address=source.substr(first,last-first+1);
  for(unsigned char c:address)if(c<=32||c==127)return std::nullopt;
  try{
    if(address.starts_with("link://local/")){
      // Reuse the remote world-segment validation, without touching disk/network.
      const auto parsed=parseRemoteLink("link://127.0.0.1/"+address.substr(13));
      return "link://local/"+parsed.world;
    }
    const auto parsed=parseRemoteLink(address);
    auto normalized="link://"+parsed.authority()+"/"+parsed.world;
    return normalized.size()<=2048?std::optional<std::string>{std::move(normalized)}:std::nullopt;
  }catch(...){return std::nullopt;}
}
bool BookmarkStore::contains(const std::string& address) const{
  const auto normalized=bookmarkAddress(address);
  return normalized&&std::find(entries_.begin(),entries_.end(),*normalized)!=entries_.end();
}
bool BookmarkStore::load(const std::filesystem::path& file){
  file_=file;entries_.clear();error_.clear();
  if(file.empty())return true;
  try{
    std::error_code problem;
    const bool exists=std::filesystem::exists(file,problem);
    if(problem){error_="Cannot read saved worlds";return false;}
    if(!exists)return true;
    std::ifstream input(file,std::ios::binary);
    std::array<char,65537> buffer{};input.read(buffer.data(),buffer.size());
    if(input.bad()||!input.eof()||input.gcount()>65536){error_="Saved worlds file is unreadable or too large";return false;}
    std::istringstream lines(std::string(buffer.data(),static_cast<std::size_t>(input.gcount())));
    std::string row;std::getline(lines,row);if(!row.empty()&&row.back()=='\r')row.pop_back();if(row!="LINK-BOOKMARKS 1"){error_="Saved worlds file is invalid";return false;}
    while(std::getline(lines,row)){
      if(!row.empty()&&row.back()=='\r')row.pop_back();
      if(const auto normalized=bookmarkAddress(row);normalized&&entries_.size()<maximum&&std::find(entries_.begin(),entries_.end(),*normalized)==entries_.end())entries_.push_back(*normalized);
    }
    return true;
  }catch(...){error_="Cannot read saved worlds";return false;}
}
bool BookmarkStore::save(const std::vector<std::string>& next){
  if(file_.empty())return true; // In-memory model previews/tests intentionally have no storage.
  std::filesystem::path temporary;
  try{
    if(!file_.parent_path().empty())std::filesystem::create_directories(file_.parent_path());
    static std::atomic<unsigned long long> sequence{0};
    temporary=file_;temporary+=".tmp-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(++sequence);
    {std::ofstream output(temporary,std::ios::binary|std::ios::trunc);output<<"LINK-BOOKMARKS 1\n";for(const auto& entry:next)output<<entry<<'\n';output.flush();if(!output)throw std::runtime_error("write failed");}
#ifdef _WIN32
    if(!MoveFileExW(temporary.c_str(),file_.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("replace failed");
#else
    std::filesystem::rename(temporary,file_);
#endif
    return true;
  }catch(...){if(!temporary.empty()){std::error_code ignored;std::filesystem::remove(temporary,ignored);}error_="Cannot save worlds; the saved list was kept unchanged";return false;}
}
bool BookmarkStore::toggle(const std::string& address){
  error_.clear();const auto normalized=bookmarkAddress(address);
  if(!normalized){error_="Enter a complete LINK address before saving";return false;}
  auto next=entries_;const auto found=std::find(next.begin(),next.end(),*normalized);
  if(found!=next.end())next.erase(found);
  else {if(next.size()>=maximum){error_="Saved worlds limit reached (24)";return false;}next.push_back(*normalized);}
  if(!save(next))return false;
  entries_=std::move(next);return true;
}
} // namespace linkworld
