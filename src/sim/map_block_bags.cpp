#include "sim/map_block.h"

#include <algorithm>
#include <format>
#include <string>
#include <utility>

#include "rom/bytes.h"
#include "sim/field_parts.h"

// The Veilstone Gym's bags, the map block's kind 4 (docs/design/map-blocks.md, Kind 4).
namespace pt::sim::map_block {
namespace {

std::unexpected<rom::Error> fail(std::string message) {
	return std::unexpected(rom::Error{std::move(message)});
}

template <std::size_t N>
Result<std::array<BagTile, N>> bagsOf(std::span<const std::uint8_t> bytes, const char *what) {
	if (bytes.size() < N * kBagBytes) {
		return fail(std::format("the Veilstone Gym's {} bags are short", what));
	}
	std::array<BagTile, N> out{};
	for (std::size_t i = 0; i < N; ++i) {
		const std::uint32_t x = rom::le32(bytes, i * kBagBytes), z = rom::le32(bytes, i * kBagBytes + 4);
		if (x >= kGridSide || z < kBagTableZ || z - kBagTableZ >= kGridSide) {
			return fail(std::format("the Veilstone Gym's {} bag {} is off the gym", what, i));
		}
		out[i] = {static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(z - kBagTableZ)};
	}
	return out;
}

// Whether a bag on a rail tile may leave it going `way`.
bool mayLeave(Rail rail, Facing way) {
	const bool upDown = way == Facing::Up || way == Facing::Down;
	switch (rail) {
	case Rail::AcrossOnly:
		return !upDown;
	case Rail::AlongOnly:
		return upDown;
	case Rail::NotLeft:
		return way != Facing::Left;
	case Rail::Free:
	case Rail::Wall:
	case Rail::Stop:
		return true;
	}
	return false;
}

}  // namespace

Result<Veilstone> parseVeilstone(std::span<const std::uint8_t> pushable, std::span<const std::uint8_t> fixed,
								 std::span<const std::uint8_t> rails) {
	Veilstone out;
	auto p = bagsOf<kPushable>(pushable, "pushable");
	if (!p) {
		return std::unexpected(p.error());
	}
	auto f = bagsOf<kFixed>(fixed, "fixed");
	if (!f) {
		return std::unexpected(f.error());
	}
	out.pushable = *p;
	out.fixed = *f;
	if (rails.size() < out.rails.size()) {
		return fail("the Veilstone Gym's rail grid is short");
	}
	for (std::size_t i = 0; i < out.rails.size(); ++i) {
		if (rails[i] >= kRails) {
			return fail(std::format("the Veilstone Gym's rail grid holds {} at {}", rails[i], i));
		}
		out.rails[i] = static_cast<Rail>(rails[i]);
	}
	return out;
}

Result<Veilstone> readVeilstone(const rom::Image &image) {
	auto pushable = rom::codeAt(image, kPushableTable, kPushable * kBagBytes);
	auto fixed = rom::codeAt(image, kFixedTable, kFixed * kBagBytes);
	auto rails = rom::codeAt(image, kRailGrid, kGridSide * kGridSide);
	if (!pushable || !fixed || !rails) {
		return fail("the Veilstone Gym's tables are not in overlay 8");
	}
	return parseVeilstone(*pushable, *fixed, *rails);
}

std::uint8_t slideLength(const Veilstone &gym, std::span<const BagTile> stacks, BagTile from, Facing way) {
	const auto side = static_cast<int>(kGridSide);
	const auto rail = [&](int x, int z) { return gym.rails[static_cast<std::size_t>(z * side + x)]; };
	if (from.x >= side || from.z >= side || !mayLeave(rail(from.x, from.z), way)) {
		return 0;
	}
	const auto [dx, dz] = field_parts::ahead(way);
	int x = from.x, z = from.z;
	std::uint8_t tiles = 0;
	for (;;) {
		const int nx = x + dx, nz = z + dz;
		if (nx < 0 || nz < 0 || nx >= side || nz >= side || rail(nx, nz) == Rail::Wall ||
			std::ranges::contains(stacks, BagTile{static_cast<std::uint8_t>(nx), static_cast<std::uint8_t>(nz)})) {
			return tiles;
		}
		x = nx, z = nz;
		++tiles;
		if (rail(x, z) == Rail::Stop) {
			return tiles;
		}
	}
}

void placeBags(const Veilstone &gym, FieldState &field, bool block) {
	const auto isBag = [](const Person &p) { return p.id == kBagId && p.index >= kBagFirstIndex; };
	if (!block) {
		std::erase_if(field.people, isBag);
		return;
	}
	if (std::ranges::any_of(field.people, isBag)) {
		return;
	}
	std::uint16_t index = kBagFirstIndex;
	const auto place = [&](BagTile t) {
		Person p;
		p.index = index++;
		p.id = kBagId;
		p.look = kBagLook;
		p.x = t.x, p.z = t.z, p.y = field.y;
		p.facing = Facing::Up;
		p.scriptless = true;
		field.people.push_back(p);
	};
	std::ranges::for_each(gym.fixed, place);
	std::ranges::for_each(gym.pushable, place);
}

bool isStack(const Person &person) {
	return person.id == kBagId && person.index >= kBagFirstIndex && person.index < kBagFirstIndex + kFixed;
}

std::optional<BagSlide> bagPush(const Veilstone &gym, const FieldState &field, Facing way) {
	if (field.motion != Motion::Stand || field.facing != way || field.bagSlide) {
		return std::nullopt;
	}
	const auto [dx, dz] = field_parts::ahead(way);
	const std::int32_t x = field.x + dx, z = field.z + dz;
	if (x < 0 || z < 0 || x >= static_cast<std::int32_t>(kGridSide) || z >= static_cast<std::int32_t>(kGridSide)) {
		return std::nullopt;
	}
	const BagTile tile{static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(z)};
	const auto bag = std::ranges::find_if(field.people, [&](const Person &p) {
		return p.id == kBagId && !p.hidden && p.x == x && p.z == z;
	});
	if (bag == field.people.end() || isStack(*bag)) {
		return std::nullopt;
	}
	std::vector<BagTile> stacks;
	for (const Person &p : field.people) {
		if (isStack(p)) {
			stacks.push_back({static_cast<std::uint8_t>(p.x), static_cast<std::uint8_t>(p.z)});
		}
	}
	const std::uint8_t tiles = slideLength(gym, stacks, tile, way);
	return BagSlide{bag->index, static_cast<std::uint8_t>(way), tiles, 0};
}

}  // namespace pt::sim::map_block
