#include "sim/map_block.h"

#include <algorithm>
#include <format>
#include <string>
#include <utility>

#include "rom/bytes.h"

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

std::uint8_t slideLength(const Veilstone &gym, BagTile from, Facing way) {
	const auto side = static_cast<int>(kGridSide);
	const auto rail = [&](int x, int z) { return gym.rails[static_cast<std::size_t>(z * side + x)]; };
	if (from.x >= side || from.z >= side || !mayLeave(rail(from.x, from.z), way)) {
		return 0;
	}
	const int dx = way == Facing::Left ? -1 : way == Facing::Right ? 1 : 0;
	const int dz = way == Facing::Up ? -1 : way == Facing::Down ? 1 : 0;
	int x = from.x, z = from.z;
	std::uint8_t tiles = 0;
	for (;;) {
		const int nx = x + dx, nz = z + dz;
		if (nx < 0 || nz < 0 || nx >= side || nz >= side || rail(nx, nz) == Rail::Wall ||
			std::ranges::find(gym.fixed, BagTile{static_cast<std::uint8_t>(nx), static_cast<std::uint8_t>(nz)}) !=
				gym.fixed.end()) {
			return tiles;
		}
		x = nx, z = nz;
		++tiles;
		if (rail(x, z) == Rail::Stop) {
			return tiles;
		}
	}
}

}  // namespace pt::sim::map_block
