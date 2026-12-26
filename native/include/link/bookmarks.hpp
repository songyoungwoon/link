// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
namespace linkworld {
// Browser-owned addresses only. Character credentials and world Script cannot
// access this list. Remote addresses use the same parser as navigation.
std::optional<std::string> bookmarkAddress(const std::string&);
class BookmarkStore {
public:
  static constexpr std::size_t maximum=24;
  bool load(const std::filesystem::path&);
  bool toggle(const std::string&);
  bool contains(const std::string&) const;
  const std::vector<std::string>& entries() const noexcept{return entries_;}
  const std::string& error() const noexcept{return error_;}
private:
  std::filesystem::path file_;
  std::vector<std::string> entries_;
  std::string error_;
  bool save(const std::vector<std::string>&);
};
} // namespace linkworld
