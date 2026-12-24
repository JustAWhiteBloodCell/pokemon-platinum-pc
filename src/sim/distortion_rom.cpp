#include <algorithm>
#include <format>
#include <string>
#include <utility>

#include "fs/tree.h"
#include "rom/bytes.h"
#include "sim/distortion.h"

// The Distortion World's tables from the ROM (docs/re/distortion-world.md): tw_arc, tw_arc_attr, and overlay 9's
// step triggers and sequences.
namespace pt::sim::distortion {
namespace {

using rom::le16;
using rom::le32;

std::unexpected<rom::Error> fail(std::string message) {
	return std::unexpected(rom::Error{std::move(message)});
}

constexpr std::size_t kMostTriggerZones = 16, kMostRows = 64, kMostOps = 32;
constexpr std::size_t kZoneRow = 8, kTriggerRow = 16, kOpBytes = 8;
// The ops whose argument points to a word: the word is the op's value (distortion-world.md, the ops' table).
constexpr std::array<std::uint8_t, 6> kWordOps{3, 5, 6, 8, 9, 17};
constexpr std::uint8_t kActionOp = 0, kPlatformOp = 1, kPersonOp = 2, kEffectOp = 7, kWallUpOp = 4, kWallDownOp = 10;
// The records ops point to.
constexpr std::size_t kActionBytes = 8, kPersonBytes = 4, kEffectBytes = 0x24, kEffectLife = 0x20;
constexpr std::size_t kPlatformBytes = 0x18, kPlatformMove = 6, kPlatformSpeed = 0xC;
// A wall walk's record: the axis bits, the zone flag, the move in tiles, the target in units, the mid target in tiles,
// the speed (distortion-world.md, Wall walks).
constexpr std::size_t kWallBytes = 0x24, kWallFlag = 4, kWallMove = 6, kWallTarget = 0xC, kWallMid = 0x12,
					  kWallSpeed = 0x18;
constexpr std::uint32_t kAxisMask = 3, kAxes = 3, kUnitFx = 0x1000, kTileFx = 0x10000;

}  // namespace

Result<Triggers> parseTriggers(std::span<const std::uint8_t> code, std::uint32_t base,
							   std::span<const WallSpot> walls) {
	// The offset in `code` of a pointer that must hold `size` bytes.
	auto at = [&](std::uint32_t pointer, std::size_t size) -> Result<std::size_t> {
		if (pointer < base || !rom::fits(code, pointer - base, size)) {
			return fail(std::format("distortion triggers: pointer {:#x} outside the overlay", pointer));
		}
		return pointer - base;
	};
	// The fields of `op` that its argument's record gives.
	auto record = [&](Op &op, std::uint32_t pointer) -> Result<void> {
		const auto s16 = [&](std::size_t o) { return static_cast<std::int16_t>(le16(code, o)); };
		const bool word = std::ranges::contains(kWordOps, op.number);
		const std::size_t size = word					  ? 4
								 : op.number == kActionOp	  ? kActionBytes
								 : op.number == kPersonOp	  ? kPersonBytes
								 : op.number == kEffectOp	  ? kEffectBytes
								 : op.number == kPlatformOp ? kPlatformBytes
								 : op.number == kWallUpOp || op.number == kWallDownOp ? kWallBytes
															  : 0;
		if (size == 0) {
			return {};
		}
		auto o = at(pointer, size);
		if (!o) {
			return std::unexpected(o.error());
		}
		if (word) {
			op.value = le32(code, *o);
		} else if (op.number == kActionOp) {
			op.value = le32(code, *o);
			op.action = le32(code, *o + 4);
		} else if (op.number == kPersonOp) {
			op.zone = le16(code, *o);
			op.value = le16(code, *o + 2);
		} else if (op.number == kEffectOp) {
			op.frames = le32(code, *o + kEffectLife);
		} else if (op.number == kWallUpOp || op.number == kWallDownOp) {
			const std::uint32_t axis = le32(code, *o) & kAxisMask;
			if (axis >= kAxes) {
				return fail(std::format("distortion triggers: a wall walk on axis {}", axis));
			}
			op.axis = static_cast<std::uint8_t>(axis);
			op.down = le16(code, *o + kWallFlag) == 1;
			op.move = {s16(*o + kWallMove), s16(*o + kWallMove + 2), s16(*o + kWallMove + 4)};
			op.target = s16(*o + kWallTarget + 2 * axis) * static_cast<std::int32_t>(kUnitFx);
			op.mid = s16(*o + kWallMid + 2 * axis) * static_cast<std::int32_t>(kTileFx);
			for (std::size_t k = 0; k < op.speed.size(); ++k) {
				op.speed[k] = static_cast<std::int32_t>(le32(code, *o + kWallSpeed + 4 * k));
			}
			if (op.speed[axis] == 0) {
				return fail("distortion triggers: a wall walk with no speed");
			}
		} else {
			op.object = le16(code, *o);
			op.carry = le16(code, *o + 2) == 1;
			op.move = {s16(*o + kPlatformMove), s16(*o + kPlatformMove + 2), s16(*o + kPlatformMove + 4)};
			for (std::size_t k = 0; k < op.speed.size(); ++k) {
				op.speed[k] = static_cast<std::int32_t>(le32(code, *o + kPlatformSpeed + 4 * k));
			}
		}
		return {};
	};
	Triggers out;
	std::map<std::uint32_t, std::uint16_t> known;  // sequences by pointer
	auto sequence = [&](std::uint32_t pointer) -> Result<std::uint16_t> {
		if (auto k = known.find(pointer); k != known.end()) {
			return k->second;
		}
		std::vector<Op> ops;
		for (std::size_t n = 0; n < kMostOps; ++n) {
			auto o = at(pointer + static_cast<std::uint32_t>(n * kOpBytes), kOpBytes);
			if (!o) {
				return std::unexpected(o.error());
			}
			const std::uint32_t number = le32(code, *o), argument = le32(code, *o + 4);
			if (number > kOpEnd) {
				return fail(std::format("distortion triggers: op {}", number));
			}
			Op op{.number = static_cast<std::uint8_t>(number), .value = argument};
			auto read = record(op, argument);
			if (!read) {
				return std::unexpected(read.error());
			}
			ops.push_back(op);
			if (op.number == kOpEnd) {
				const auto index = static_cast<std::uint16_t>(out.sequences.size());
				out.sequences.push_back(std::move(ops));
				known.emplace(pointer, index);
				return index;
			}
		}
		return fail("distortion triggers: a sequence without its end");
	};
	for (std::size_t k = 0;; ++k) {
		if (k > kMostTriggerZones) {
			return fail("distortion triggers: the table has no end");
		}
		auto row = at(base + static_cast<std::uint32_t>(kTriggerTable + k * kZoneRow), kZoneRow);
		if (!row) {
			return std::unexpected(row.error());
		}
		const std::uint32_t zone = le32(code, *row), list = le32(code, *row + 4);
		if (list == 0) {
			for (const WallSpot &w : walls) {
				auto s = sequence(w.pointer);
				if (!s) {
					return std::unexpected(s.error());
				}
				out.walls.push_back({w, *s});
			}
			return out;
		}
		std::vector<Trigger> &triggers = out.zones[static_cast<std::uint16_t>(zone)];
		for (std::size_t n = 0;; ++n) {
			if (n > kMostRows) {
				return fail("distortion triggers: a list without its end");
			}
			auto r = at(list + static_cast<std::uint32_t>(n * kTriggerRow), kTriggerRow);
			if (!r) {
				return std::unexpected(r.error());
			}
			const std::uint32_t pointer = le32(code, *r + 12);
			if (pointer == 0) {
				break;
			}
			const std::uint16_t kind = le16(code, *r + 8);
			if (kind >= kListedKinds) {
				return fail(std::format("distortion triggers: condition kind {}", kind));
			}
			auto s = sequence(pointer);
			if (!s) {
				return std::unexpected(s.error());
			}
			const auto s16 = [&](std::size_t o) { return static_cast<std::int16_t>(le16(code, o)); };
			triggers.push_back({{s16(*r), s16(*r + 2), static_cast<std::int16_t>(le32(code, *r + 4))},
								static_cast<ListedWhen>(kind), le16(code, *r + 10), *s});
		}
	}
}

Result<Lifts> parseLifts(std::span<const std::uint8_t> code, std::uint32_t base) {
	// The lift lists' rows, a record's and a ride row's sizes, and the most lifts a zone lists.
	constexpr std::size_t kListRows = 8, kListRow = 8, kLiftBytes = 0x18, kRideBytes = 0x20, kMostLifts = 32;
	constexpr std::uint16_t kKinds = 3;
	auto at = [&](std::uint32_t pointer, std::size_t size) -> Result<std::size_t> {
		if (pointer < base || !rom::fits(code, pointer - base, size)) {
			return fail(std::format("distortion lifts: pointer {:#x} outside the overlay", pointer));
		}
		return pointer - base;
	};
	const auto s16 = [&](std::size_t o) { return static_cast<std::int16_t>(le16(code, o)); };
	if (!rom::fits(code, kLiftTable, kListRows * kListRow)) {
		return fail("distortion lifts: the lists' table is outside the overlay");
	}
	Lifts out;
	std::size_t rows = 0;
	for (std::size_t i = 0; i < kListRows; ++i) {
		const std::size_t row = kLiftTable + i * kListRow;
		std::vector<Lift> &lifts = out.zones[static_cast<std::uint16_t>(le32(code, row))];
		const std::uint32_t list = le32(code, row + 4);
		for (std::size_t n = 0;; ++n) {
			if (n > kMostLifts) {
				return fail("distortion lifts: a list without its end");
			}
			auto p = at(list + static_cast<std::uint32_t>(4 * n), 4);
			if (!p) {
				return std::unexpected(p.error());
			}
			if (le32(code, *p) == 0) {
				break;
			}
			auto r = at(le32(code, *p), kLiftBytes);
			if (!r) {
				return std::unexpected(r.error());
			}
			const std::uint16_t kind = le16(code, *r + 0xA);
			if (kind >= kKinds) {
				return fail(std::format("distortion lifts: kind {}", kind));
			}
			if (const std::uint32_t when = le32(code, *r + 0x14); when >= kLiftBits && when != kLiftAlways) {
				return fail(std::format("distortion lifts: condition {}", when));
			}
			lifts.push_back({le16(code, *r), {s16(*r + 2), s16(*r + 4), s16(*r + 6)}, le16(code, *r + 8),
							 static_cast<LiftKind>(kind), le32(code, *r + 0xC), le32(code, *r + 0x10),
							 le32(code, *r + 0x14)});
			rows = std::max<std::size_t>(rows, lifts.back().row + 1u);
		}
	}
	if (!rom::fits(code, kRideTable, rows * kRideBytes)) {
		return fail("distortion lifts: the ride rows are outside the overlay");
	}
	for (std::size_t k = 0; k < rows; ++k) {
		const std::size_t r = kRideTable + k * kRideBytes;
		if (le32(code, r + 0x10) != 0 || le32(code, r + 0x18) != 0) {
			return fail(std::format("distortion lifts: ride row {} moves other than up or down", k));
		}
		const std::uint16_t sets = le16(code, r + 0x1C), clears = le16(code, r + 0x1E);
		if (sets > kNoLiftBit || clears > kNoLiftBit) {
			return fail(std::format("distortion lifts: ride row {} changes bit {} or {}", k, sets, clears));
		}
		out.rides.push_back({{s16(r + 4), s16(r + 6), s16(r + 8)},
							 {static_cast<std::int32_t>(le32(code, r + 0x10)), static_cast<std::int32_t>(le32(code, r + 0x14)),
							  static_cast<std::int32_t>(le32(code, r + 0x18))},
							 le16(code, r + 2), sets, clears});
	}
	return out;
}

Result<Tables> readTables(const rom::Image &image) {
	const auto ov = std::ranges::find(image.overlays(), kListedOverlay, &rom::Overlay::id);
	if (ov == image.overlays().end()) {
		return fail("the Distortion World's overlay 9 is missing");
	}
	auto code = rom::codeAt(image, {kListedOverlay, 0}, ov->ramSize);
	if (!code) {
		return fail("the Distortion World's overlay: " + code.error().message);
	}
	auto triggers = parseTriggers(*code, ov->ramAddress, kWallSpots);
	if (!triggers) {
		return std::unexpected(triggers.error());
	}
	const fs::Tree tree(image);
	auto arc = tree.archive("fielddata/tornworld/tw_arc.narc");
	auto attr = tree.archive("fielddata/tornworld/tw_arc_attr.narc");
	if (!arc || !attr) {
		return fail("the Distortion World's tw_arc or tw_arc_attr is missing");
	}
	auto index = arc->member(0);
	auto rows = index ? formats::tornworld::readIndex(*index) : std::unexpected(index.error());
	if (!rows) {
		return std::unexpected(rows.error());
	}
	auto lifts = parseLifts(*code, ov->ramAddress);
	if (!lifts) {
		return std::unexpected(lifts.error());
	}
	Tables tables;
	tables.walls = std::move(triggers->walls);
	tables.sequences = std::move(triggers->sequences);
	tables.lifts = std::move(lifts->zones);
	tables.rides = std::move(lifts->rides);
	for (const formats::tornworld::ZoneRow &row : *rows) {
		auto bytes = arc->member(row.member);
		auto data = bytes ? formats::tornworld::readZone(*bytes) : std::unexpected(bytes.error());
		if (!data) {
			return std::unexpected(data.error());
		}
		Zone zone{row.origin, std::move(*data), {}, {}};
		for (const formats::tornworld::Region &g : zone.data.regions) {
			auto member = attr->member(g.grid);
			auto grid = member ? formats::tornworld::readGrid(*member) : std::unexpected(member.error());
			if (!grid) {
				return std::unexpected(grid.error());
			}
			zone.grids.push_back(*grid);
		}
		tables.zones.emplace(static_cast<std::uint16_t>(row.zone), std::move(zone));
	}
	for (auto &[zone, list] : triggers->zones) {
		tables.zones[zone].triggers = std::move(list);
	}
	return tables;
}

Result<std::map<std::uint16_t, std::uint16_t>> parseZonesBelow(std::span<const std::uint8_t> code) {
	constexpr std::size_t kBelowAt = 8;
	constexpr std::uint32_t kMostZone = UINT16_MAX;
	if (!rom::fits(code, kZoneOrderTable, kZoneOrderRows * kZoneOrderRow)) {
		return fail("the zones' order runs past overlay 9's end");
	}
	std::map<std::uint16_t, std::uint16_t> out;
	for (std::size_t i = 0; i < kZoneOrderRows; ++i) {
		const std::size_t row = kZoneOrderTable + i * kZoneOrderRow;
		const std::uint32_t zone = rom::le32(code, row), below = rom::le32(code, row + kBelowAt);
		if (zone > kMostZone || below > kMostZone) {
			return fail(std::format("the zones' order: row {} names zone {} and {}", i, zone, below));
		}
		if (below != kNoZoneLink) {
			out[static_cast<std::uint16_t>(zone)] = static_cast<std::uint16_t>(below);
		}
	}
	return out;
}

}  // namespace pt::sim::distortion
