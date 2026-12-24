#include "sim/map_block.h"

#include <algorithm>
#include <format>
#include <string>
#include <utility>

#include "rom/bytes.h"

// The Canalave Gym's lifts and walls, the map block's kind 3 (docs/design/map-blocks.md, Kind 3).
namespace pt::sim::map_block {
namespace {

std::unexpected<rom::Error> fail(std::string message) {
	return std::unexpected(rom::Error{std::move(message)});
}

// A lift record (map-blocks.md, Kind 3): u32 model, the ends for bit 0 and bit 1, their floors, the default bit.
constexpr std::size_t kModelAt = 0, kEndsAt = 4, kEndBytes = 3, kFloorsAt = 0xA;
constexpr std::uint32_t kSlideZModel = 0x126, kSlideXModel = 0x127, kRiseModel = 0x128, kTallRiseModel = 0x129;

// The ride's pace (tools/harness/map_block_canalave.py): a rise moves 0.5 tile on every other frame; a slide a tile
// on every 4th.
constexpr std::uint16_t kRiseEvery = 2, kSlideEvery = 4;
constexpr std::int32_t kRiseStep = FieldWorld::kTileUnits / 2;

Result<Way> wayOf(std::uint32_t model) {
	switch (model) {
	case kSlideZModel:
		return Way::AlongZ;
	case kSlideXModel:
		return Way::AlongX;
	case kRiseModel:
	case kTallRiseModel:
		return Way::Rise;
	default:
		return fail(std::format("Canalave lift model {:#x} is no lift", model));
	}
}

// One step of `from` toward `to`.
std::int32_t toward(std::int32_t from, std::int32_t to, std::int32_t step) {
	return from < to ? std::min(from + step, to) : std::max(from - step, to);
}

}  // namespace

Result<Canalave> parseCanalave(std::span<const std::uint8_t> lifts, std::span<const std::uint8_t> grids) {
	if (lifts.size() < kLifts * kLiftBytes) {
		return fail("the Canalave Gym's lift table is short");
	}
	if (grids.size() < kFloors * kGridSide * kGridSide) {
		return fail("the Canalave Gym's wall grids are short");
	}
	Canalave out;
	for (std::size_t i = 0; i < kLifts; ++i) {
		const std::size_t at = i * kLiftBytes;
		auto way = wayOf(rom::le32(lifts, at + kModelAt));
		if (!way) {
			return std::unexpected(way.error());
		}
		Lift &l = out.lifts[i];
		l.way = *way;
		l.model = rom::le32(lifts, at + kModelAt);
		for (std::size_t end = 0; end < l.ends.size(); ++end) {
			const std::size_t e = at + kEndsAt + kEndBytes * end;
			l.ends[end] = {lifts[e], lifts[e + 1], lifts[e + 2]};
			l.floors[end] = lifts[at + kFloorsAt + end];
			if (l.ends[end].x >= kGridSide || l.ends[end].z >= kGridSide || l.floors[end] >= kFloors) {
				return fail(std::format("Canalave lift {}'s end {} is off the gym", i, end));
			}
		}
	}
	for (std::size_t f = 0; f < kFloors; ++f) {
		std::ranges::copy(grids.subspan(f * kGridSide * kGridSide, kGridSide * kGridSide), out.grids[f].begin());
	}
	return out;
}

Result<Canalave> readCanalave(const rom::Image &image) {
	auto lifts = rom::codeAt(image, kLiftTable, kLifts * kLiftBytes);
	if (!lifts) {
		return fail("the Canalave Gym's lifts: " + lifts.error().message);
	}
	auto grids = rom::codeAt(image, kWallGrids, kFloors * kGridSide * kGridSide);
	if (!grids) {
		return fail("the Canalave Gym's walls: " + grids.error().message);
	}
	return parseCanalave(*lifts, *grids);
}

std::optional<std::uint8_t> floorOf(std::int32_t y) {
	if (y < 0) {
		return std::nullopt;
	}
	const std::int32_t floor = y / FieldWorld::kTileUnits / static_cast<std::int32_t>(kFloorTiles);
	if (floor >= static_cast<std::int32_t>(kFloors)) {
		return std::nullopt;
	}
	return static_cast<std::uint8_t>(floor);
}

bool blocks(const Canalave &gym, std::int32_t y, std::int32_t x, std::int32_t z) {
	const auto floor = floorOf(y);
	const auto side = static_cast<std::int32_t>(kGridSide);
	if (!floor || x < 0 || z < 0 || x >= side || z >= side) {
		return true;
	}
	return gym.grids[*floor][static_cast<std::size_t>(z * side + x)] != 0;
}

std::optional<std::uint8_t> liftAt(const Canalave &gym, std::uint32_t bits, const FieldState &field) {
	if (field.y < 0) {
		return std::nullopt;
	}
	const std::int32_t height = field.y / FieldWorld::kTileUnits;
	for (std::size_t i = 0; i < kLifts; ++i) {
		const Spot &s = gym.lifts[i].ends[bits >> i & 1];
		if (s.x == field.x && s.z == field.z && s.height == height) {
			return static_cast<std::uint8_t>(i);
		}
	}
	return std::nullopt;
}

void startRide(FieldState &field, std::uint32_t &bits, std::uint8_t lift) {
	bits ^= 1u << lift;
	field.liftRide = Ride{lift, 0};
}

bool rideFrame(const Canalave &gym, std::uint32_t bits, FieldState &field) {
	if (!field.liftRide || field.liftRide->lift >= kLifts) {
		field.liftRide.reset();
		return false;
	}
	Ride &r = *field.liftRide;
	const Lift &l = gym.lifts[r.lift];
	const Spot &to = l.ends[bits >> r.lift & 1];
	++r.frame;
	bool there = false;
	switch (l.way) {
	case Way::Rise: {
		const std::int32_t top = std::int32_t{to.height} * FieldWorld::kTileUnits;
		if (r.frame % kRiseEvery == 0) {
			field.y = toward(field.y, top, kRiseStep);
		}
		there = field.y == top;
		break;
	}
	case Way::AlongX:
		if (r.frame % kSlideEvery == 0) {
			field.x = toward(field.x, to.x, 1);
		}
		there = field.x == to.x;
		break;
	case Way::AlongZ:
		if (r.frame % kSlideEvery == 0) {
			field.z = toward(field.z, to.z, 1);
		}
		there = field.z == to.z;
		break;
	}
	if (there) {
		field.liftRide.reset();
		return false;
	}
	return true;
}

std::vector<GymModel> gymModels(const Canalave &gym, std::uint32_t bits, const FieldState &field) {
	constexpr std::uint32_t kFirstFloor = 0x12C;
	constexpr std::int32_t kMiddle = 16;  // tiles
	const auto tiles = [](std::int32_t n) { return n * FieldWorld::kTileUnits; };
	// Floor n and the lifts on it show from a tile over its height: over 1, 11 and 21 tiles.
	const auto shown = [&](std::size_t floor) {
		return floor == 0 || field.y >= tiles(static_cast<std::int32_t>((floor - 1) * kFloorTiles) + 1);
	};
	std::vector<GymModel> out;
	for (std::size_t floor = 1; floor < kFloors; ++floor) {
		if (shown(floor)) {
			out.push_back({kFirstFloor + static_cast<std::uint32_t>(floor) - 1,
						   {tiles(kMiddle), tiles(static_cast<std::int32_t>(floor * kFloorTiles)), tiles(kMiddle)}});
		}
	}
	for (std::size_t i = 0; i < kLifts; ++i) {
		const Lift &lift = gym.lifts[i];
		const std::size_t end = bits >> i & 1;
		const bool ridden = field.liftRide && field.liftRide->lift == i;
		// A lift going up is on its lower floor until it is there.
		const bool rising = ridden && lift.way == Way::Rise && end == 1;
		if (!shown(lift.floors[rising ? 0 : end])) {
			continue;
		}
		if (ridden) {
			const std::array<std::int32_t, 3> at = position(field);
			out.push_back({lift.model, {at[0], field.y, at[2]}});
			continue;
		}
		const Spot &s = lift.ends[end];
		out.push_back({lift.model, {tiles(s.x) + tiles(1) / 2, tiles(s.height), tiles(s.z) + tiles(1) / 2}});
	}
	return out;
}

}  // namespace pt::sim::map_block
