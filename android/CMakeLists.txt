# Copyright 2026 Song Youngwoon
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.22)
project(LINKQuest LANGUAGES C CXX)
if(NOT ANDROID)
  message(FATAL_ERROR "Use the Android NDK toolchain, or scripts/build-quest.ps1.")
endif()
set(LINK_QUEST_BUILD ON CACHE BOOL "Build the standalone Quest browser" FORCE)
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/.." "${CMAKE_CURRENT_BINARY_DIR}/browser")
