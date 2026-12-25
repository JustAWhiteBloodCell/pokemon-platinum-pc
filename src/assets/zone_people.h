#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>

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

// The look table: pairs {u32 look, u32 texture set's member}, ending with look 0xFFFF, in overlay 5 (docs/re/looks.md).
inline constexpr std::uint32_t kLookOverlay = 5;
inline constexpr rom::CodeTable kLookTable{kLookOverlay, 0x2BC34};

// Look to member, read from bytes of the overlay that start at offset `start` in it. Every member must be below
// `members`.
Result<std::map<std::uint16_t, std::uint32_t>> readLooks(rom::Bytes overlay, std::uint32_t start, std::size_t members);
Result<std::map<std::uint16_t, std::uint32_t>> readLooks(const rom::Image &image, const fs::Tree &tree);

// What people of a look have: pairs {u32 look, u32 bits}, ending with look 0xFFFF, in overlay 5; bits 4 and 5 are 0 for
// a look without a shadow (docs/design/overworld-view.md, Shadows). Read as readLooks reads.
inline constexpr rom::CodeTable kLookBits{kLookOverlay, 0x2B414};
Result<std::set<std::uint16_t>> readShadowless(rom::Bytes overlay, std::uint32_t start);
Result<std::set<std::uint16_t>> readShadowless(const rom::Image &image);
// What people of a look leave in sand and snow, bits 6 to 9 of the same words: 1 feet, 2 a bicycle's track. A look that
// leaves nothing is not in the map.
enum class LookPrints : std::uint8_t { Feet = 1, Bicycle = 2 };
Result<std::map<std::uint16_t, LookPrints>> readPrints(rom::Bytes overlay, std::uint32_t start);
Result<std::map<std::uint16_t, LookPrints>> readPrints(const rom::Image &image);

// The model a look is drawn on, by two tables of overlay 5 (docs/re/looks.md, Models): records {u32 look, u32 kind, two
// words of its movement}, ending with look 0xFFFF, and pairs {u32 kind, u32 member}, ending with kind 0xFFFF.
inline constexpr rom::CodeTable kLookKinds{kLookOverlay, 0x2C9FC};
inline constexpr rom::CodeTable kKindModels{kLookOverlay, 0x2A704};
// Look to the model's member of mmodel.narc. Read as readLooks reads; a kind without a model is refused.
Result<std::map<std::uint16_t, std::uint32_t>> readLookModels(rom::Bytes overlay, std::uint32_t start, std::size_t members);
Result<std::map<std::uint16_t, std::uint32_t>> readLookModels(const rom::Image &image, const fs::Tree &tree);

// A look's character: its texture set on its model.
Result<Character> loadLook(const fs::Tree &tree, cache::Store *store, std::uint16_t look,
						   const std::map<std::uint16_t, std::uint32_t> &sets,
						   const std::map<std::uint16_t, std::uint32_t> &models);

// The billboard most characters are drawn on: 32 by 32 units.
inline constexpr std::uint32_t kBillboardModel = 421;

// Boards (signboards, mailboxes and the like: looks 91-96, 183, 209, 262) are not in the look table. Each is a model of
// data/mmodel/fldeff.narc, by a table in overlay 5 of nine pairs {u32 look, u32 member}, and is drawn moved from its
// tile by a vector of a second table, of {u32 look, then x, y, z in 20.12}, ending with look 0xFFFF
// (docs/re/looks.md).
inline constexpr rom::CodeTable kBoardTable{kLookOverlay, 0x2F4B0};
inline constexpr std::size_t kBoardCount = 9;
inline constexpr rom::CodeTable kBoardOffsets{kLookOverlay, 0x2A79C};
inline constexpr const char *kBoardArchive = "data/mmodel/fldeff.narc";
struct Board {
	std::uint32_t member = 0;		   // of fldeff.narc: the model, with its own textures
	std::array<float, 3> offset{};	   // in the field's units, 16 a tile; +z is south
	bool operator==(const Board &) const = default;
};
// Look to board, from bytes of the overlay that start at offset `start` in it. Every member must be below `members`.
Result<std::map<std::uint16_t, Board>> readBoards(rom::Bytes overlay, std::uint32_t start, std::size_t members);
Result<std::map<std::uint16_t, Board>> readBoards(const rom::Image &image, const fs::Tree &tree);

// Looks 101 to 116 stand for the look in saved variables 0x4020 to 0x402F, read when the person is placed
// (docs/re/looks.md). Placement resolves them, not drawing.
inline constexpr std::uint16_t kFirstVariableLook = 101;
inline constexpr std::uint16_t kLastVariableLook = 116;
inline constexpr std::uint16_t kFirstLookVariable = 0x4020;

// The zone's events (signs, people, warps, triggers), from the zone table.
Result<formats::Events> zoneEvents(const rom::Image &image, const fs::Tree &tree, std::uint16_t zone);

}  // namespace pt::assets
