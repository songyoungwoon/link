// Copyright 2026 Song Youngwoon
// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <string>
namespace linkworld {
class Runtime;
// Classifies an existing pick without selecting it or publishing an action.
// Only the nearest active onInteract binding may opt in with config.inputRole="ui".
// Hidden/non-pickable ancestry and malformed or unknown roles are not UI targets.
bool isUiInteraction(const Runtime&,const std::string& hitId) noexcept;
} // namespace linkworld
