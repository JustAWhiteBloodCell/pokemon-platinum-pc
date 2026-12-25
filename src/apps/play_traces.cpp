#include "apps/play_traces.h"

#include <set>
#include <utility>

#include "apps/play_grass.h"

namespace pt::apps {

namespace {

constexpr std::uint64_t kLongGap = 16;  // frames without a picture after which there are none

std::uint64_t lifeOf(Trace kind) { return kTraceLooks[static_cast<std::size_t>(kind)].frames; }

}  // namespace

bool dustOn(std::uint8_t behaviour, bool onBridge) {
	constexpr std::uint8_t kShallow = 0x17, kNone = 0x20;
	constexpr std::uint8_t kFirstDeepSnow = 0xA1, kLastSnow = 0xA8;  // deep snow, mud, marsh grass and light snow
	return !sim::isWater(behaviour, onBridge) && behaviour != kShallow && behaviour != kNone &&
		   (behaviour < kFirstDeepSnow || behaviour > kLastSnow);
}

rom::Result<void> Traces::followOne(std::int32_t key, const sim::Person &person, bool onBridge, std::uint64_t frames,
									const BehaviourAt &behaviourAt) {
	const auto [at, isNew] = motions_.try_emplace(key, person.motion);
	const sim::Motion before = std::exchange(at->second, person.motion);
	if (isNew || before != sim::Motion::Jump || person.motion == sim::Motion::Jump) {
		return {};
	}
	const std::array<std::int32_t, 2> tile{person.x, person.z};
	auto behaviour = behaviourAt(tile);
	if (!behaviour) {
		return std::unexpected(behaviour.error());
	}
	if (dustOn(*behaviour, onBridge)) {
		traces_.push_back({Trace::Dust, tile, person.y, frames});
	}
	return {};
}

rom::Result<void> Traces::follow(const sim::FieldState &state, const BehaviourAt &behaviourAt) {
	if (state.zone != zone_ || state.frames < frames_ || state.frames - frames_ > kLongGap) {
		motions_.clear();
		traces_.clear();
	}
	zone_ = state.zone;
	frames_ = state.frames;
	std::erase_if(traces_, [&](const TraceLeft &trace) { return state.frames - trace.since >= lifeOf(trace.kind); });
	constexpr std::int32_t kPlayer = GrassUnderfoot::kPlayer;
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
	std::erase_if(motions_, [&](const auto &entry) { return !present.contains(entry.first); });
	return {};
}

}  // namespace pt::apps
