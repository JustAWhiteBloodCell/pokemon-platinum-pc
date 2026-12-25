#include "script/tram.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <vector>

#include "script/movement.h"
#include "script/runner.h"

namespace pt::script {

namespace {

constexpr std::int32_t kUnit = 1 << 12, kTileUnits = 16;
constexpr std::array<std::int32_t, kTramStops> kStopRows{40, 82, 108};

// Alone: the units an update, by the units left to the stop. Going south it brakes a little sooner.
struct Pace {
	std::int32_t over = 0;  // for more left than this
	std::int32_t speed = 0;
};
constexpr std::array<Pace, 5> kPaces{
	{{104 * kUnit, 8 * kUnit}, {72 * kUnit, 4 * kUnit}, {40 * kUnit, 2 * kUnit}, {24 * kUnit, kUnit}, {0, kUnit / 2}}};
constexpr std::int32_t kSoonerSouth = 8 * kUnit;
constexpr std::uint16_t kFirstMove = 7, kMoveEvery = 2;  // frames after 527, and between updates
constexpr std::uint16_t kGoesOnAfter = 3;                // the last update
constexpr std::uint16_t kBrakeHeardBefore = 3;           // the first slower update

// Aboard: each tile is a walk of one of the script's families, by the tiles to the nearer end of the ride.
constexpr std::array<std::uint8_t, 7> kFamilies{0, 1, 2, 2, 3, 3, 4};
constexpr std::int32_t kBrakeTiles = 6;
constexpr std::uint16_t kBellFrame = 4, kStartFrame = 62;  // frames after 527
constexpr std::uint16_t kAboardEnd = 6;                    // the script goes on so long after the last step
constexpr std::uint16_t kAboardBrakeBefore = 2;

constexpr std::uint16_t kStartSound = 0x6D9, kBrakeSound = 0x6DA, kBellSound = 0x6DB;

bool isSouth(const TramRide &ride) { return ride.to > ride.from; }

// The tram's z after `updates` of a ride alone.
std::int32_t aloneAfter(const TramRide &ride, std::int32_t updates) {
	const std::int32_t to = tramStopZ(ride.to), way = isSouth(ride) ? 1 : -1;
	std::int32_t z = tramStopZ(ride.from);
	for (std::int32_t k = 0; k < updates && z != to; ++k) {
		const std::int32_t left = std::abs(to - z) - (isSouth(ride) ? kSoonerSouth : 0);
		const auto pace = std::ranges::find_if(kPaces, [&](const Pace &p) { return left > p.over; });
		z += way * (pace == kPaces.end() ? kPaces.back().speed : pace->speed);
	}
	return z;
}

struct Updates {
	std::uint16_t all = 0, full = 0;  // of the ride, and of them at full speed
};
Updates updatesOf(const TramRide &ride) {
	Updates out;
	const std::int32_t to = tramStopZ(ride.to);
	for (std::int32_t z = tramStopZ(ride.from); z != to; ++out.all) {
		const std::int32_t next = aloneAfter(ride, out.all + 1);
		if (std::abs(next - z) == kPaces.front().speed) {
			++out.full;
		}
		z = next;
	}
	return out;
}

std::int32_t tilesOf(const TramRide &ride) { return std::abs(kStopRows.at(ride.to) - kStopRows.at(ride.from)); }

// The player's steps aboard, a tile each.
std::vector<MoveStep> stepsOf(const TramRide &ride) {
	constexpr std::uint16_t kUp = 0, kDown = 1;
	std::vector<MoveStep> out;
	const std::int32_t tiles = tilesOf(ride);
	for (std::int32_t k = 0; k < tiles; ++k) {
		const auto near = static_cast<std::size_t>(std::min(k, tiles - 1 - k));
		const std::uint8_t family = kFamilies[std::min(near, kFamilies.size() - 1)];
		const auto code = static_cast<std::uint16_t>(kWalkFirst + family * kFamilyCodes + (isSouth(ride) ? kDown : kUp));
		if (!out.empty() && out.back().action == code) {
			++out.back().count;
		} else {
			out.push_back({code, 1});
		}
	}
	return out;
}

// The frames the first `tiles` of the steps take.
std::uint16_t framesOf(const std::vector<MoveStep> &steps, std::int32_t tiles) {
	std::int32_t frames = 0;
	for (const MoveStep &step : steps) {
		const std::int32_t now = std::min<std::int32_t>(step.count, tiles);
		frames += now * action(step.action).value_or(Action{}).frames;
		tiles -= now;
	}
	return static_cast<std::uint16_t>(frames);
}

// The frame the brake is heard on.
std::uint16_t brakeFrame(const TramRide &ride) {
	if (ride.aboard) {
		return static_cast<std::uint16_t>(kStartFrame + framesOf(stepsOf(ride), tilesOf(ride) - kBrakeTiles) -
										  kAboardBrakeBefore);
	}
	return static_cast<std::uint16_t>(kFirstMove + kMoveEvery * updatesOf(ride).full - kBrakeHeardBefore);
}

}  // namespace

std::int32_t tramStopZ(std::uint8_t stop) {
	return kStopRows[std::min<std::size_t>(stop, kStopRows.size() - 1)] * kTileUnits * kUnit;
}

std::int32_t tramZ(std::uint8_t stop, const std::optional<TramRide> &ride) {
	if (!ride) {
		return tramStopZ(stop);
	}
	if (ride->aboard || ride->elapsed < kFirstMove) {
		return tramStopZ(ride->from);
	}
	return aloneAfter(*ride, (ride->elapsed - kFirstMove) / kMoveEvery + 1);
}

bool tramCarries(const std::optional<TramRide> &ride) {
	return ride && ride->aboard && ride->elapsed >= kStartFrame;
}

std::uint16_t tramRideFrames(const TramRide &ride) {
	if (ride.aboard) {
		return static_cast<std::uint16_t>(kStartFrame + framesOf(stepsOf(ride), tilesOf(ride)) + kAboardEnd);
	}
	return static_cast<std::uint16_t>(kFirstMove + kMoveEvery * (updatesOf(ride).all - 1) + kGoesOnAfter);
}

void stepTram(ScriptState &state) {
	if (!state.tramRide) {
		return;
	}
	TramRide &ride = *state.tramRide;
	++ride.elapsed;
	if (ride.aboard && ride.elapsed == kBellFrame) {
		state.sounds.push_back(kBellSound);
	}
	// The field takes a movement a frame after it is asked for.
	if (ride.aboard && ride.elapsed == kStartFrame - kMovementLead) {
		state.moves.push_back({kPlayerObject, stepsOf(ride)});
		++state.moving;
	}
	if (ride.aboard && ride.elapsed == kStartFrame) {
		state.sounds.push_back(kStartSound);
	}
	if (ride.elapsed == brakeFrame(ride)) {
		state.sounds.push_back(kBrakeSound);
	}
	if (ride.elapsed >= tramRideFrames(ride)) {
		state.tramRide.reset();
	}
}

}  // namespace pt::script
