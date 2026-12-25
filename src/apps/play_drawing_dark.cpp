// PlayDrawing's dark rooms (docs/re/map-blocks.md, Kind 2).
#include <algorithm>
#include <cmath>

#include "apps/play_dark.h"
#include "apps/play_drawing.h"
#include "apps/play_grass.h"
#include "apps/play_parts.h"
#include "sim/map_block_state.h"

namespace pt::apps {

namespace {

// The rooms whose scripts run 369, and the one of them that is darker.
constexpr std::array<std::uint16_t, 4> kDarkRooms{89, 90, 93, 95};
constexpr std::uint16_t kDarkestRoom = 90;
constexpr std::uint8_t kDark = 0x6D, kDarkest = 0x77, kBeaten = 0x5B;  // the fog's thickness, of 128
constexpr std::uint8_t kGymBadge = 1 << 4;
constexpr std::uint8_t kFogShade = 8;  // 1 of 31 in 8 bits
constexpr std::uint8_t kFogSlope = 10;
// The black fog of the depths, in the Distortion World and the Canalave Gym.
constexpr std::uint16_t kDistortionFogOffset = 0x7600, kCanalaveFogOffset = 0x76A0;
constexpr std::uint8_t kDeepFogSlope = 6;
constexpr std::uint8_t kDistortionFogAlpha = 16;

constexpr float kModelLength = 64, kModelWide = 32, kTile = 16;

// A beam by its length in whole tiles: how far out its wide end is, its length and its width; and, to the side, how far
// south, all in units.
struct Reach {
	float out = 0, length = 0, wide = 0;
};
using Reaches = std::array<Reach, kLongestBeam + 1>;
constexpr Reaches kUp{{{15, 4, 24}, {31, 20, 32}, {47, 32, 32}, {63, 48, 32}, {79, 64, 32}, {95, 80, 32}}};
constexpr Reaches kDown{{{13, 4, 24}, {27, 20, 32}, {44, 32, 32}, {60, 48, 32}, {78, 64, 32}, {93, 80, 32}}};
constexpr Reaches kSide{{{13, 8, 32}, {29, 24, 32}, {45, 40, 32}, {61, 56, 32}, {78, 72, 32}, {85, 80, 32}}};
constexpr std::array<float, kLongestBeam + 1> kSouth{6, 9, 10, 10, 10, 10};
constexpr float kHeight = 16, kHeightUp = 1;

}  // namespace

bool isDarkRoom(std::uint16_t zone) { return std::ranges::contains(kDarkRooms, zone); }

std::optional<render::Fog> zoneFog(std::uint16_t zone, std::uint8_t badges) {
	render::Fog fog;
	const bool distortion = zone >= sim::distortion::kFirstZone && zone <= sim::distortion::kLastZone;
	if (distortion || zone == sim::map_block::kCanalaveGym) {
		// Thicker by 2 of 128 an entry with the distance.
		for (std::size_t i = 0; i < fog.density.size(); ++i) {
			fog.density[i] = static_cast<std::uint8_t>(2 * i);
		}
		fog.offset = distortion ? kDistortionFogOffset : kCanalaveFogOffset;
		fog.slope = kDeepFogSlope;
		fog.color = {0, 0, 0, render::kOpaque};
		// The gym's is 0, but there nothing under the field is blended with it (map-blocks.md, Kind 3).
		fog.alpha = distortion ? kDistortionFogAlpha : render::kFogOpaque;
		return fog;
	}
	if (!isDarkRoom(zone)) {
		return std::nullopt;
	}
	fog.density.fill((badges & kGymBadge) != 0 ? kBeaten : zone == kDarkestRoom ? kDarkest : kDark);
	fog.slope = kFogSlope;
	fog.color = {kFogShade, kFogShade, kFogShade, render::kOpaque};
	return fog;
}

Beam beamOf(sim::Facing facing, float tiles) {
	constexpr float kSteps = 10;
	const float reach = std::floor(std::clamp(tiles, 0.0f, static_cast<float>(kLongestBeam)) * kSteps) / kSteps;
	const auto whole = static_cast<std::size_t>(reach);
	const std::size_t next = std::min<std::size_t>(whole + 1, kLongestBeam);
	const float part = reach - static_cast<float>(whole);
	const auto between = [&](float a, float b) { return a + (b - a) * part; };
	const Reaches &reaches = facing == sim::Facing::Up ? kUp : facing == sim::Facing::Down ? kDown : kSide;
	const float out = between(reaches[whole].out, reaches[next].out);
	const float south = between(kSouth[whole], kSouth[next]);
	Beam beam;
	beam.wide = between(reaches[whole].wide, reaches[next].wide) / kModelWide;
	beam.length = between(reaches[whole].length, reaches[next].length) / kModelLength;
	switch (facing) {
	case sim::Facing::Up: beam.place = {0, kHeightUp, -out}; break;
	case sim::Facing::Down: beam.place = {0, kHeight, out}; break;
	case sim::Facing::Left: beam.place = {-out, kHeight, south}; break;
	case sim::Facing::Right: beam.place = {out, kHeight, south}; break;
	}
	return beam;
}

std::array<float, 3> turnBeam(sim::Facing facing, const std::array<float, 3> &at) {
	const auto [x, y, z] = at;
	// The game's turns, about x, then y, then z: 270, 180, 0; 90, 180, 180; 0, 270, 270; 0, 90, 90.
	switch (facing) {
	case sim::Facing::Up: return {-x, z, y};
	case sim::Facing::Down: return {x, z, -y};
	case sim::Facing::Left: return {y, z, x};
	case sim::Facing::Right: return {-y, z, -x};
	}
	return at;
}

rom::Result<void> PlayDrawing::drawBeams(const sim::FieldState &state, const std::array<float, 3> &focus, float radius) {
	if (!isDarkRoom(state.zone)) {
		return {};
	}
	constexpr std::int64_t kBlocked = 0x8000;
	constexpr std::uint64_t kFramesAnUpdate = 2;
	auto frame = effectFrame(kBeamModel, std::span(&kBeamMoves, 1), state.frames / kFramesAnUpdate, true);
	if (!frame) {
		return std::unexpected(frame.error());
	}
	const bool player = !state.unseen && !sim::hiddenInWarp(state);
	// How far a beam reaches: to the middle of the first tile ahead that stops a walk, or to who stands there.
	const auto reach = [&](const sim::Person &person, const std::array<float, 3> &at, std::int32_t full) -> rom::Result<float> {
		constexpr std::array<std::array<std::int32_t, 2>, 4> kWays{{{0, -1}, {0, 1}, {-1, 0}, {1, 0}}};
		const auto way = kWays[static_cast<std::size_t>(person.facing)];
		const auto from = tileEntered(person);
		const auto tilesTo = [&](float x, float z) {
			return (std::fabs(x - at[0]) + std::fabs(z - at[2])) / kTile - 1;
		};
		for (std::int32_t k = 1; k <= full; ++k) {
			const std::array<std::int32_t, 2> tile{from[0] + way[0] * k, from[1] + way[1] * k};
			auto permission = tiles_->permission(state.zone, tile[0], tile[1]);
			if (!permission) {
				return std::unexpected(permission.error());
			}
			std::optional<std::array<float, 3>> stop;
			if (*permission == sim::FieldWorld::none || (*permission & kBlocked) != 0) {
				stop = {(static_cast<float>(tile[0]) + 0.5f) * kTile, 0, (static_cast<float>(tile[1]) + 0.5f) * kTile};
			}
			const auto stands = [&](const sim::Person &other) { return tileEntered(other) == tile; };
			if (player && stands(asPerson(state))) {
				stop = focusOf(state);
			}
			for (const sim::Person &other : state.people) {
				if (sim::drawn(other) && stands(other)) {
					stop = focusOf(other);
				}
			}
			if (stop) {
				return std::clamp(way[0] != 0 ? tilesTo((*stop)[0], at[2]) : tilesTo(at[0], (*stop)[2]), 0.0f,
								  static_cast<float>(full));
			}
		}
		return static_cast<float>(full);
	};
	const auto draw = [&](const sim::Person &person, const std::array<float, 3> &at, std::int32_t full) -> rom::Result<void> {
		if (std::max(std::fabs(at[0] - focus[0]), std::fabs(at[2] - focus[2])) > radius) {
			return {};
		}
		const auto tiles = reach(person, at, std::min(full, kLongestBeam));
		if (!tiles) {
			return std::unexpected(tiles.error());
		}
		const Beam beam = beamOf(person.facing, *tiles);
		const std::size_t first = indices_.size();
		addFrame(**frame, [&](render::Vertex v) {
			const auto turned = turnBeam(person.facing, {v.position[0] * beam.wide, v.position[1] * beam.length, v.position[2]});
			for (std::size_t k = 0; k < at.size(); ++k) {
				v.position[k] = at[k] + beam.place[k] + turned[k];
			}
			return v;
		}, batches_);
		nearestFirst(first);
		return {};
	};
	for (const sim::Person &person : state.people) {
		if (sim::drawn(person) && person.sight == kBeamSight && person.range != 0) {
			if (auto drawn = draw(person, focusOf(person), person.range); !drawn) {
				return drawn;
			}
		}
	}
	return player ? draw(asPerson(state), focusOf(state), kPlayerBeam) : rom::Result<void>{};
}

void PlayDrawing::nearestFirst(std::size_t first) {
	using Triangle = std::array<std::uint32_t, render::kTriangleCorners>;
	std::vector<std::pair<float, Triangle>> triangles;
	for (std::size_t i = first; i + render::kTriangleCorners <= indices_.size(); i += render::kTriangleCorners) {
		Triangle corners{};
		float toward = 0;
		for (std::size_t c = 0; c < corners.size(); ++c) {
			corners[c] = indices_[i + c];
			for (std::size_t k = 0; k < 3; ++k) {
				toward += vertices_[corners[c]].position[k] * camera_.offset[k];
			}
		}
		triangles.emplace_back(-toward, corners);
	}
	std::ranges::stable_sort(triangles, {}, &std::pair<float, Triangle>::first);
	for (std::size_t i = 0; i < triangles.size(); ++i) {
		std::ranges::copy(triangles[i].second, indices_.begin() + static_cast<std::ptrdiff_t>(first + i * render::kTriangleCorners));
	}
}

}  // namespace pt::apps
