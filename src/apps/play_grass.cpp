#include "apps/play_grass.h"

#include <algorithm>
#include <set>

namespace pt::apps {

namespace {

constexpr std::uint64_t kLongGap = 16;  // frames without a picture after which the cards are made anew
constexpr std::uint8_t kTallTile = 0x02, kVeryTallTile = 0x03, kMarshTile = 0xA6, kDeepMarshTile = 0xA7;

bool isInAir(sim::Motion motion) {
	return motion == sim::Motion::Jump || motion == sim::Motion::Leap || motion == sim::Motion::Hop;
}

}  // namespace

std::array<std::int32_t, 2> tileEntered(sim::Person person) {
	person.frame = person.frame >= kStepShows ? person.length : std::uint16_t{0};
	const auto at = sim::position(person);
	return {at[0] / sim::FieldWorld::kTileUnits, at[2] / sim::FieldWorld::kTileUnits};
}

sim::Person asPerson(const sim::FieldState &state) {
	sim::Person out;
	out.x = state.x, out.z = state.z, out.y = state.y;
	out.facing = sim::motionWay(state);
	out.motion = state.motion;
	out.frame = state.frame, out.length = state.length;
	return out;
}

std::optional<Grass> grassOn(std::uint8_t behaviour) {
	switch (behaviour) {
	case kTallTile: return Grass::Tall;
	case kVeryTallTile: return Grass::VeryTall;
	case kMarshTile:
	case kDeepMarshTile: return Grass::Marsh;
	default: return std::nullopt;
	}
}

std::size_t GrassCard::key(std::uint64_t frames) const {
	const std::uint64_t rustle = kGrassLooks[static_cast<std::size_t>(kind)].rustle;
	return (still ? rustle : std::min(rustle, frames - since)) / kGrassPictureEvery;
}

rom::Result<void> GrassUnderfoot::followOne(std::int32_t key, const sim::Person &person, std::uint64_t frames,
											const GrassAt &grassAt) {
	const Feet now{tileEntered(person), isInAir(person.motion)};
	const auto [at, isNew] = feet_.try_emplace(key, now);
	if (!isNew && at->second == now) {
		return {};
	}
	const bool landed = !isNew && at->second.inAir && !now.inAir;
	at->second = now;
	if (now.inAir) {
		return {};
	}
	auto grass = grassAt(now.tile[0], now.tile[1]);
	if (!grass) {
		return std::unexpected(grass.error());
	}
	// Only tall grass starts at a landing.
	if (!*grass || (landed && **grass != Grass::Tall)) {
		return {};
	}
	const bool steps = now.tile != std::array{person.x, person.z};
	const std::uint64_t since = steps ? frames - std::min<std::uint64_t>(frames, person.frame) : frames;
	cards_.push_back({key, **grass, now.tile, person.y, since, !steps && !landed});
	return {};
}

rom::Result<void> GrassUnderfoot::follow(const sim::FieldState &state, const GrassAt &grassAt) {
	if (state.zone != zone_ || state.frames < frames_ || state.frames - frames_ > kLongGap) {
		feet_.clear();
		cards_.clear();
	}
	zone_ = state.zone;
	frames_ = state.frames;
	std::set<std::int32_t> present{kPlayer};
	if (auto done = followOne(kPlayer, asPerson(state), state.frames, grassAt); !done) {
		return done;
	}
	for (const sim::Person &person : state.people) {
		// One a script hides from drawing (Person::unseen) has the grass all the same.
		if (person.hidden || !(person.grounded || person.shownGroundless)) {
			continue;
		}
		present.insert(person.index);
		if (auto done = followOne(person.index, person, state.frames, grassAt); !done) {
			return done;
		}
	}
	std::erase_if(feet_, [&](const auto &entry) { return !present.contains(entry.first); });
	std::erase_if(cards_, [&](const GrassCard &card) {
		const auto feet = feet_.find(card.person);
		if (feet == feet_.end()) {
			return true;
		}
		const bool left = feet->second != Feet{card.tile, false};
		return left && (card.still || state.frames - card.since >= kGrassLooks[static_cast<std::size_t>(card.kind)].rustle);
	});
	return {};
}

}  // namespace pt::apps
