#include "apps/play_prints.h"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <utility>

#include "apps/play_grass.h"

namespace pt::apps {

namespace {

constexpr std::int32_t kPlayer = GrassUnderfoot::kPlayer;
constexpr std::uint64_t kLongGap = 16;  // frames without a picture after which there are no prints

// Four models by the way of the step, as sim::Facing has them.
struct FootSet {
	std::uint32_t first = 0;
};
// Up and down, left and right, then the corners open to the south east, south west, north east and north west.
struct TrackSet {
	std::uint32_t first = 0;
};
constexpr FootSet kSandFeet{59}, kSnowFeet{93};
constexpr TrackSet kSandTrack{63}, kSnowTrack{150}, kTrench{97};

bool isUpright(sim::Facing way) { return way == sim::Facing::Up || way == sim::Facing::Down; }

std::uint32_t trackModel(TrackSet set, sim::Facing way, std::optional<sim::Facing> before) {
	constexpr std::uint32_t kAcross = 1, kCorners = 2, kWest = 1, kNorth = 2;
	if (!before || isUpright(*before) == isUpright(way)) {
		return set.first + (isUpright(way) ? 0 : kAcross);
	}
	// A corner is open to where the walker came from and to where they go.
	const auto goesTo = [&](sim::Facing side, sim::Facing opposite) { return way == side || *before == opposite; };
	return set.first + kCorners + (goesTo(sim::Facing::Left, sim::Facing::Right) ? kWest : 0) +
		   (goesTo(sim::Facing::Up, sim::Facing::Down) ? kNorth : 0);
}

std::optional<sim::Facing> wayBetween(const std::array<std::int32_t, 2> &from, const std::array<std::int32_t, 2> &to) {
	const std::int32_t x = to[0] - from[0], z = to[1] - from[1];
	if (std::abs(x) + std::abs(z) != 1) {
		return std::nullopt;  // a warp, or a gap between two pictures
	}
	return z < 0 ? sim::Facing::Up : z > 0 ? sim::Facing::Down : x < 0 ? sim::Facing::Left : sim::Facing::Right;
}

}  // namespace

std::optional<PrintGround> printsOn(std::uint8_t behaviour, bool onBridge) {
	switch (behaviour) {
	case 0x21: return PrintGround::Sand;
	case 0x74:
	case 0x79:
	case 0x7D: return onBridge ? std::nullopt : std::optional(PrintGround::Sand);
	case 0xA8:
	case 0xA9: return PrintGround::Snow;
	case 0x75: return onBridge ? std::nullopt : std::optional(PrintGround::Snow);
	case 0xA1:
	case 0xA2:
	case 0xA3: return PrintGround::DeepSnow;
	default: return std::nullopt;
	}
}

std::uint32_t printModel(PrintGround ground, bool isBike, sim::Facing way, std::optional<sim::Facing> before) {
	if (ground == PrintGround::DeepSnow) {
		return trackModel(kTrench, way, before);
	}
	const bool isSand = ground == PrintGround::Sand;
	return isBike ? trackModel(isSand ? kSandTrack : kSnowTrack, way, before)
				  : (isSand ? kSandFeet : kSnowFeet).first + static_cast<std::uint32_t>(way);
}

std::uint8_t printAlpha(std::uint64_t age) {
	constexpr std::uint64_t kUpdateFrames = 2, kWhole = 16, kOpaque = 31, kFades = 2;
	const std::uint64_t update = age / kUpdateFrames;
	const std::uint64_t lost = update <= kWhole ? 0 : (update - kWhole) * kFades;
	return static_cast<std::uint8_t>(kOpaque - std::min(kOpaque, lost));
}

rom::Result<void> Prints::followOne(std::int32_t key, const sim::Person &person, Makes makes, bool onBridge,
									std::uint64_t frames, const GroundAt &groundAt) {
	const auto now = tileEntered(person);
	const auto [at, isNew] = walkers_.try_emplace(key, Walker{now, {}});
	Walker &walker = at->second;
	if (person.motion == sim::Motion::Turn) {
		walker.way.reset();
	}
	if (isNew || walker.tile == now) {
		return {};
	}
	const auto left = std::exchange(walker.tile, now);
	const auto way = wayBetween(left, now);
	const auto before = std::exchange(walker.way, way);
	const bool isStep = person.motion == sim::Motion::Walk || person.motion == sim::Motion::Run;
	if (!way || !isStep || makes == Makes::None) {
		return {};
	}
	auto ground = groundAt(left, onBridge);
	if (!ground) {
		return std::unexpected(ground.error());
	}
	if (*ground) {
		const std::uint64_t shownFor = person.frame - std::min(person.frame, kStepShows);
		prints_.push_back({printModel(**ground, makes == Makes::Bicycle, *way, before), left, person.y,
						   frames - std::min(frames, shownFor)});
	}
	return {};
}

rom::Result<void> Prints::follow(const sim::FieldState &state, std::uint16_t playerLook, const GroundAt &groundAt,
								 const MakesOf &makesOf) {
	const auto player = walkers_.find(kPlayer);
	const bool isWalkedOn = player != walkers_.end() && std::abs(player->second.tile[0] - state.x) <= 1 &&
							std::abs(player->second.tile[1] - state.z) <= 1;
	const bool isAnew = state.frames < frames_ || state.frames - frames_ > kLongGap;
	if (isAnew || (state.zone != zone_ && !isWalkedOn)) {
		walkers_.clear();
		prints_.clear();
	} else if (state.zone != zone_) {
		// Walked over the edge of a zone: its people are others.
		std::erase_if(walkers_, [](const auto &entry) { return entry.first != kPlayer; });
	}
	zone_ = state.zone;
	frames_ = state.frames;
	std::erase_if(prints_, [&](const Print &print) { return printAlpha(state.frames - print.since) == 0; });
	if (auto done = followOne(kPlayer, asPerson(state), makesOf(playerLook), state.onBridge, state.frames, groundAt); !done) {
		return done;
	}
	std::set<std::int32_t> present{kPlayer};
	for (const sim::Person &person : state.people) {
		if (person.hidden || !(person.grounded || person.shownGroundless)) {
			continue;
		}
		present.insert(person.index);
		if (auto done = followOne(person.index, person, makesOf(person.look), false, state.frames, groundAt); !done) {
			return done;
		}
	}
	std::erase_if(walkers_, [&](const auto &entry) { return !present.contains(entry.first); });
	return {};
}

}  // namespace pt::apps
