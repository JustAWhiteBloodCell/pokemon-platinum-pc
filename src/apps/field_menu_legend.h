#pragma once

#include <cstdint>

#include "script/state_types.h"

// Command 763's Spear Pillar scene as play shows it (docs/design/field-menus.md, The Spear Pillar scene): the field
// darkens to black, and the scene's messages print over the black. Its 3D view and 2D scenes are not drawn (O245); its
// time, messages, cries and draws are the simulation's (sim/legend_scene.h).
namespace pt::apps {

// The field darkens to black over this many frames from 763 (script-commands/700-799.md, Command 763).
inline constexpr std::uint32_t kLegendDark = 10;

// How opaque the black over the field is, 0 to render::kOpaque.
[[nodiscard]] std::uint8_t legendDarkness(const script::LegendRun &run);

}  // namespace pt::apps
