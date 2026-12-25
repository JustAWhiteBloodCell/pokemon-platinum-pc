#include "apps/play_traces.h"

#include <algorithm>
#include <set>
#include <utility>

#include "apps/play_grass.h"

namespace pt::apps {

namespace {

constexpr std::uint64_t kLongGap = 16;  // frames without a picture after which there are none

std::uint64_t lifeOf(Trace kind) { return kTraceLooks[static_cast<std::size_t>(kind)].frames; }

}  // namespace

bool dustOn(std::uint8_t behaviour, bool onBridge) {
	constexpr std::uint8_t kNone = 0x20;
	constexpr std::uint8_t kFirstDeepSnow = 0xA1, kLastSnow = 0xA8;  // deep snow, mud, marsh grass and light snow
	return !sim::isWater(behaviour, onBridge) && !splashOn(behaviour) && behaviour != kNone &&
		   (behaviour < kFirstDeepSnow || behaviour > kLastSnow);
}

std::optional<Trace> ringOn(std::uint8_t behaviour) {
	switch (behaviour) {
	case 0x16:
	case 0x1D: return Trace::PuddleRing;
	case 0xA4:
	case 0xA5: return Trace::MudRing;
	default: return std::nullopt;
	}
}

bool splashOn(std::uint8_t behaviour) {
	constexpr std::uint8_t kShallow = 0x17;
	return behaviour == kShallow;
}

rom::Result<void> Traces::followOne(std::int32_t key, const sim::Person &person, bool onBridge, std::uint64_t frames,
									const BehaviourAt &behaviourAt) {
	const Feet now{person.motion, {person.x, person.z}, tileEntered(person)};
	const auto [at, isNew] = feet_.try_emplace(key, now);
	const Feet before = std::exchange(at->second, now);
	const auto walks = [](sim::Motion motion) { return motion == sim::Motion::Walk || motion == sim::Motion::Run; };
	const auto ring = [&](const std::array<std::int32_t, 2> &tile, std::uint64_t shownFor) -> rom::Result<void> {
		auto behaviour = behaviourAt(tile);
		if (!behaviour) {
			return std::unexpected(behaviour.error());
		}
		if (const auto kind = ringOn(*behaviour)) {
			traces_.push_back({*kind, tile, person.y, frames - std::min(frames, shownFor)});
		}
		return {};
	};
	if (!isNew && before.motion == sim::Motion::Jump && now.motion != sim::Motion::Jump) {
		auto behaviour = behaviourAt(now.tile);
		if (!behaviour) {
			return std::unexpected(behaviour.error());
		}
		if (dustOn(*behaviour, onBridge)) {
			traces_.push_back({Trace::Dust, now.tile, person.y, frames});
		}
	}
	// A ring where a step ends, and one on the tile a step leaves.
	if (!isNew && walks(before.motion) && now.tile != before.tile && now.tile == before.entered) {
		if (auto made = ring(now.tile, walks(now.motion) ? person.frame : 0); !made) {
			return made;
		}
	}
	const bool isShown = now.entered != now.tile;
	const bool wasShown = !isNew && before.tile == now.tile && before.entered == now.entered;
	if (!isNew && walks(now.motion) && isShown && !wasShown) {
		if (auto made = ring(now.tile, person.frame - std::min(person.frame, kStepShows)); !made) {
			return made;
		}
	}
	// One splash goes with a person for as long as they are in shallow water.
	auto entered = behaviourAt(now.entered);
	if (!entered) {
		return std::unexpected(entered.error());
	}
	const auto splash = std::ranges::find(traces_, std::optional(key), &TraceLeft::person);
	if (!splashOn(*entered)) {
		if (splash != traces_.end()) {
			traces_.erase(splash);
		}
	} else if (splash == traces_.end()) {
		traces_.push_back({Trace::Splash, now.entered, person.y, frames, key});
	}
	return {};
}

rom::Result<void> Traces::follow(const sim::FieldState &state, const BehaviourAt &behaviourAt) {
	constexpr std::int32_t kPlayer = GrassUnderfoot::kPlayer;
	const auto player = feet_.find(kPlayer);
	const bool isWalkedOn = player != feet_.end() && isBeside(state, player->second.entered);
	const bool isAnew = state.frames < frames_ || state.frames - frames_ > kLongGap;
	if (isAnew || (state.zone != zone_ && !isWalkedOn)) {
		feet_.clear();
		traces_.clear();
	} else if (state.zone != zone_) {
		// Walked, or jumped, over the edge of a zone: its people are others.
		std::erase_if(feet_, [](const auto &entry) { return entry.first != kPlayer; });
		std::erase_if(traces_, [&](const TraceLeft &trace) { return trace.person && trace.person != kPlayer; });
	}
	zone_ = state.zone;
	frames_ = state.frames;
	std::erase_if(traces_, [&](const TraceLeft &trace) {
		return !trace.person && state.frames - trace.since >= lifeOf(trace.kind);
	});
	if (auto done = followOne(kPlayer, asPerson(state), state.onBridge, state.frames, behaviourAt); !done) {
		return done;
	}
	std::set<std::int32_t> present{kPlayer};
	for (const sim::Person &person : state.people) {
		if (person.hidden || !(person.grounded || person.shownGroundless)) {
			continue;
		}
		present.insert(person.index);
		if (auto done = followOne(person.index, person, false, state.frames, behaviourAt); !done) {
			return done;
		}
	}
	std::erase_if(feet_, [&](const auto &entry) { return !present.contains(entry.first); });
	std::erase_if(traces_, [&](const TraceLeft &trace) { return trace.person && !present.contains(*trace.person); });
	return {};
}

}  // namespace pt::apps
