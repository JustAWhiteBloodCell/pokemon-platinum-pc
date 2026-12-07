#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>

#include "assets/zone.h"
#include "cache/store.h"
#include "formats/event.h"
#include "fs/tree.h"
#include "rom/rom.h"

// Who stands in a zone and what they look like (docs/design/play.md, "People"): the zone's events, and which
// character of data/mmodel/mmodel.narc each look is drawn with.
namespace pt::assets {

using rom::Error;
using rom::Result;

// The look table: pairs {u32 look, u32 texture set's member}, ending with look 0xFFFF, in overlay 5 (`likely`:
// found by its structure; look 0 is the player's boy, 263 the girl).
inline constexpr std::uint32_t kLookOverlay = 5;
inline constexpr std::uint32_t kLookTableAddress = 0x021FC9B4;

// Look to member, read from the overlay's bytes loaded at `ramAddress`. Every member must be below `members`.
Result<std::map<std::uint16_t, std::uint32_t>> readLooks(rom::Bytes overlay, std::uint32_t ramAddress, std::size_t members);
Result<std::map<std::uint16_t, std::uint32_t>> readLooks(const rom::Image &image, const fs::Tree &tree);

// The models of mmodel.narc by their names.
Result<std::map<std::string, std::uint32_t>> characterModels(const fs::Tree &tree);

// The character of a texture set of mmodel.narc: drawn on the model named as the set's first palette if there is
// one (a rock, a tree), else on the billboard (a `guess`, docs/design/play.md).
Result<Character> loadLook(const fs::Tree &tree, cache::Store *store, std::uint32_t textures,
						   const std::map<std::string, std::uint32_t> &models);

// The billboard most characters are drawn on.
inline constexpr std::uint32_t kBillboardModel = 421;

// Looks 91 to 96 are not in the look table: they are signboards, a mailbox and the like, drawn as models 429 to 434 of
// mmodel.narc (board_a to board_f) with their own textures (`confirmed`, docs/re/looks.md).
inline constexpr std::uint16_t kFirstBoardLook = 91;
inline constexpr std::uint16_t kBoardLooks = 6;
inline constexpr std::uint32_t kFirstBoardModel = 429;
std::optional<std::uint32_t> boardModel(std::uint16_t look);

// Looks 101 on stand for the look in a saved variable, read when the person is placed: look 101 is variable 0x4020's
// (`confirmed`; 102 to 116 as 0x4021 to 0x402F is a `guess`, docs/re/looks.md). Placement resolves them, not drawing.
inline constexpr std::uint16_t kFirstVariableLook = 101;
inline constexpr std::uint16_t kFirstLookVariable = 0x4020;

// The zone's events (signs, people, warps, triggers), from the zone table.
Result<formats::Events> zoneEvents(const rom::Image &image, const fs::Tree &tree, std::uint16_t zone);

}  // namespace pt::assets
