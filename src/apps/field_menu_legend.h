#pragma once

#include <cstdint>

#include "apps/legend_shot.h"
#include "render/types.h"
#include "script/state_types.h"

// Command 763's Spear Pillar scene as play shows it (docs/design/field-menus.md, The Spear Pillar scene): the field
// darkens to black, then the scene's 3D view (legend_drawing.h) shows, white or black over it as legend_shot.h says, with
// its messages. Its time, messages, cries and draws are the simulation's (sim/legend_scene.h).
namespace pt::apps {

// The field darkens to black over this many frames from 763 (script-commands/700-799.md, Command 763).
inline constexpr std::uint32_t kLegendDark = 10;

// How opaque the black over the field is before the scene's picture is up, 0 to render::kOpaque.
[[nodiscard]] std::uint8_t legendDarkness(const script::LegendRun &run);

// `level`, 0 to render::kOpaque, of one grey `shade` over the whole of `picture`, its clear pixels too.
void veil(render::Picture &picture, std::uint8_t shade, std::uint8_t level);

}  // namespace pt::apps
