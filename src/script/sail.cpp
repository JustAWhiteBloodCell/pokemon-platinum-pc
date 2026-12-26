#include "script/sail.h"

#include <algorithm>
#include <cstddef>

namespace pt::script {

namespace {

constexpr std::int32_t kUnit = 1 << 12, kTileUnits = 16;
constexpr std::uint16_t kMoveEvery = 2;  // frames between the prop's moves
// The prop's first moves are a quarter of a unit, the others five.
constexpr std::int32_t kSlowMoves = 24, kSlow = kUnit / 4, kFast = 5 * kUnit / 4;

// Frames after 573.
struct Trip {
	std::uint16_t firstMove = 0;
	std::uint8_t axis = 0;                       // of the prop's way: 0 x, 2 z
	std::int32_t way = 0, tiles = 0;             // it stops on the last move that is not past them
	std::int32_t aside = 0, asideMove = 0;       // the camera's way over to the prop, across the axis, and a move of it
	std::uint16_t sea = 0;                       // the scene at sea begins
	std::array<std::uint16_t, 2> soundFrames{};  // of kStartSounds, 0 for none
	std::uint16_t bridge = 0;                    // Canalave City's bridge begins to open, 0 for none
};
constexpr std::array<Trip, kSailKinds> kTrips{{
	{.sea = 28},
	{.sea = 28},
	{.firstMove = 2, .axis = 0, .way = 1, .tiles = 12, .aside = 48 * kUnit, .asideMove = kUnit / 2, .sea = 372},
	{.firstMove = 3, .axis = 2, .way = -1, .tiles = 25, .aside = 32 * kUnit, .asideMove = kUnit, .sea = 707,
	 .soundFrames = {2, 397}, .bridge = 399},
}};
constexpr std::array<std::uint16_t, 2> kStartSounds{0x6DD, 0x6DE};
constexpr std::uint16_t kSeaSound = 0x6DC;

// Frames from the scene's first picture; the field fades out before it. The game's loading takes a few frames more or
// less, so the field is back 61 to 72 frames after the warp; the ship's 61 stands for all.
constexpr std::uint16_t kFadeOutBefore = 24, kSeaFadeOut = 180, kWarp = 202, kFieldBack = kWarp + 61, kGoesOn = kWarp + 73;
constexpr std::uint16_t kFadeSteps = 6;
constexpr std::uint16_t kFramesABridgePose = 2;

const Trip &tripOf(const Sail &sail) { return kTrips.at(sail.kind); }

// The prop's or the camera's moves so far.
std::int32_t movesOf(const Sail &sail) {
	const Trip &trip = tripOf(sail);
	return trip.way == 0 || sail.elapsed < trip.firstMove ? 0 : (sail.elapsed - trip.firstMove) / kMoveEvery + 1;
}

void fade(ScriptState &state, bool in) {
	state.fade = Fade{.in = in, .white = false, .steps = kFadeSteps, .stepFrames = 1};
}

}  // namespace

const SailProp *sailProp(std::uint8_t kind) {
	const auto found = std::ranges::find(kSailProps, kind, &SailProp::kind);
	return found == kSailProps.end() ? nullptr : &*found;
}

std::array<std::int32_t, 3> sailShift(const Sail &sail) {
	const Trip &trip = tripOf(sail);
	constexpr std::int32_t kSlowUnits = kSlowMoves * kSlow;
	const std::int32_t fastest = (trip.tiles * kTileUnits * kUnit - kSlowUnits) / kFast;
	const std::int32_t moves = movesOf(sail);
	const std::int32_t gone = std::min(moves, kSlowMoves) * kSlow +
							  std::clamp(moves - kSlowMoves, 0, std::max(fastest, 0)) * kFast;
	std::array<std::int32_t, 3> out{};
	out[trip.axis] = trip.way * gone;
	return out;
}

std::array<std::int32_t, 3> sailCamera(const Sail &sail) {
	const Trip &trip = tripOf(sail);
	std::array<std::int32_t, 3> out = sailShift(sail);
	out[trip.axis == 0 ? 2 : 0] = std::min(movesOf(sail) * trip.asideMove, trip.aside);
	return out;
}

std::optional<std::uint16_t> sailBridge(const Sail &sail) {
	const Trip &trip = tripOf(sail);
	return trip.bridge != 0 && sail.elapsed >= trip.bridge
			   ? std::optional(static_cast<std::uint16_t>((sail.elapsed - trip.bridge) / kFramesABridgePose))
			   : std::nullopt;
}

std::optional<std::uint16_t> sailSea(const Sail &sail) {
	const std::uint16_t from = tripOf(sail).sea;
	return sail.elapsed >= from && sail.elapsed < from + kWarp ? std::optional(static_cast<std::uint16_t>(sail.elapsed - from))
															   : std::nullopt;
}

bool sailArrived(const Sail &sail) { return sail.elapsed >= tripOf(sail).sea + kWarp; }

std::uint16_t sailFrames(std::uint8_t kind) { return static_cast<std::uint16_t>(kTrips.at(kind).sea + kGoesOn); }

void stepSail(ScriptState &state) {
	if (!state.sail) {
		return;
	}
	Sail &sail = *state.sail;
	const Trip &trip = tripOf(sail);
	++sail.elapsed;
	for (std::size_t k = 0; k < kStartSounds.size(); ++k) {
		if (trip.soundFrames[k] != 0 && sail.elapsed == trip.soundFrames[k]) {
			state.sounds.push_back(kStartSounds[k]);
		}
	}
	const std::int32_t at = sail.elapsed - trip.sea;
	if (at == -kFadeOutBefore || at == kSeaFadeOut) {
		fade(state, false);
	}
	if (at == 0) {
		state.sounds.push_back(kSeaSound);
	}
	if (at == 0 || at == kFieldBack) {
		fade(state, true);
	}
	if (at == kWarp) {
		state.warpTo = WarpTo{sail.zone, sail.x, sail.z, sail.facing};
	}
	if (at >= kGoesOn) {
		state.sail.reset();
	}
}

}  // namespace pt::script
