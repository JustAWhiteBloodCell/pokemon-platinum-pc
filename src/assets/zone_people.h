#pragma once

#include <array>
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

// Boards (signboards, mailboxes and the like: looks 91-96, 183, 209, 262) are not in the look table. Each is a model of
// data/mmodel/fldeff.narc, by a table in overlay 5 of nine pairs {u32 look, u32 member}, and is drawn moved from its
// tile by a vector of a second table, of {u32 look, then x, y, z in 20.12}, ending with look 0xFFFF (`confirmed`,
// docs/re/looks.md).
inline constexpr std::uint32_t kBoardTableAddress = 0x02200230;
inline constexpr std::size_t kBoardCount = 9;
inline constexpr std::uint32_t kBoardOffsetAddress = 0x021FB51C;
inline constexpr const char *kBoardArchive = "data/mmodel/fldeff.narc";
struct Board {
	std::uint32_t member = 0;		   // of fldeff.narc: the model, with its own textures
	std::array<float, 3> offset{};	   // in the field's units, 16 a tile; +z is south
	bool operator==(const Board &) const = default;
};
// Look to board, from the overlay's bytes loaded at `ramAddress`. Every member must be below `members`.
Result<std::map<std::uint16_t, Board>> readBoards(rom::Bytes overlay, std::uint32_t ramAddress, std::size_t members);
Result<std::map<std::uint16_t, Board>> readBoards(const rom::Image &image, const fs::Tree &tree);

// Looks 101 to 116 stand for the look in saved variables 0x4020 to 0x402F, read when the person is placed
// (`confirmed`, docs/re/looks.md). Placement resolves them, not drawing.
inline constexpr std::uint16_t kFirstVariableLook = 101;
inline constexpr std::uint16_t kLastVariableLook = 116;
inline constexpr std::uint16_t kFirstLookVariable = 0x4020;

// The zone's events (signs, people, warps, triggers), from the zone table.
Result<formats::Events> zoneEvents(const rom::Image &image, const fs::Tree &tree, std::uint16_t zone);

}  // namespace pt::assets
