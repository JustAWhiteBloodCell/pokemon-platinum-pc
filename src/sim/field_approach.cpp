#include <algorithm>
#include <array>
#include <vector>

#include "sim/field.h"
#include "sim/field_parts.h"

namespace pt::sim {

using namespace field_parts;

namespace {

constexpr std::array kOpposite{Facing::Down, Facing::Up, Facing::Right, Facing::Left};
// A hidden trainer's hop, fx32 above its tile, for each two frames from kRiseFrom (tools/harness/field_approach.py).
constexpr std::array<std::int32_t, (kRiseTo - kRiseFrom) / 2> kRise{0, 0x4000, 0x8000, 0xB000, 0xC000, 0xB000, 0x9000,
																	0x6000};
// The frames a hidden trainer's approach gains by having no "!".
constexpr std::uint32_t kHiddenGain = kEmoteTo - kRiseTo;

bool hidden(const Person &p) { return p.movement >= kFirstHiddenMovement && p.movement <= kLastHiddenMovement; }

const Person *personOf(const FieldState &state, const Approach &a) {
	const auto p = std::ranges::find_if(state.people, [&](const Person &o) { return o.index == a.index; });
	return p == state.people.end() ? nullptr : &*p;
}

// The frames of the approach of a trainer that is hidden or not.
std::uint32_t walkFrom(bool hidden) { return hidden ? kApproachWalkFrom - kHiddenGain : kApproachWalkFrom; }
std::uint32_t endOf(const Approach &a, bool hidden) {
	return (hidden ? kApproachTurnFrom - kHiddenGain : kApproachTurnFrom) + kApproachStepFrames * a.steps;
}

// Sets the trainer as frame `a.elapsed` of its approach makes it.
void walk(const Approach &a, Person &p) {
	if (a.elapsed == 1) {
		p.facing = a.direction;
	}
	const std::uint32_t from = walkFrom(hidden(p));
	if (a.elapsed < from || a.steps == 0) {
		return;
	}
	const std::uint32_t t = a.elapsed - from;
	const std::uint32_t step = t / kApproachStepFrames, frame = t % kApproachStepFrames;
	if (step > a.steps || (step == a.steps && frame > 0)) {
		return;
	}
	if (step > 0 && frame == 0) {
		// The step before ends: the tile changes as a walk's does, on its last frame.
		const auto [dx, dz] = ahead(a.direction);
		p.x += dx;
		p.z += dz;
	}
	const bool walking = step < a.steps;
	p.motion = walking ? Motion::Walk : Motion::Stand;
	p.frame = walking ? static_cast<std::uint16_t>(frame) : 0;
	p.length = walking ? static_cast<std::uint16_t>(kApproachStepFrames) : 0;
}

}  // namespace

bool emoting(const FieldState &state, const Approach &a) {
	const Person *p = personOf(state, a);
	return (p == nullptr || !hidden(*p)) && a.elapsed >= kEmoteFrom && a.elapsed < kEmoteTo;
}

std::int32_t riseOf(const FieldState &state, const Person &p) {
	if (!hidden(p)) {
		return 0;
	}
	const auto a = std::ranges::find_if(state.approaches, [&](const Approach &o) { return o.index == p.index; });
	if (a == state.approaches.end() || a->elapsed < kRiseFrom) {
		return -kHiddenDepth;
	}
	const std::uint32_t at = (a->elapsed - kRiseFrom) / 2;
	return at < kRise.size() ? kRise[at] : 0;
}

std::optional<std::uint8_t> coverOf(const FieldState &state, const Person &p) {
	if (!hidden(p) || riseOf(state, p) != -kHiddenDepth) {
		return std::nullopt;
	}
	return static_cast<std::uint8_t>(p.movement - kFirstHiddenMovement);
}

void startApproach(FieldState &state, const Approach &a, std::uint8_t distance) {
	Approach started = a;
	started.steps = distance > 0 ? static_cast<std::uint8_t>(distance - 1) : 0;
	started.elapsed = 0;
	std::erase_if(state.approaches, [&](const Approach &o) { return o.slot == a.slot; });
	state.approaches.push_back(started);
}

std::vector<std::uint8_t> playApproaches(FieldState &state) {
	std::vector<std::uint8_t> ended;
	std::vector<Approach> going;
	for (Approach a : state.approaches) {
		++a.elapsed;
		const auto p = std::ranges::find_if(state.people, [&](const Person &o) { return o.index == a.index; });
		const bool rising = p != state.people.end() && hidden(*p);
		if (p != state.people.end()) {
			walk(a, *p);
		}
		if (a.elapsed < endOf(a, rising)) {
			going.push_back(a);
			continue;
		}
		// The player faces the trainer, and the trainer's own movement ends (the explainer's reading: code 0); a hidden
		// trainer stays out.
		if (a.turnsPlayer) {
			state.facing = kOpposite[static_cast<std::size_t>(a.direction)];
		}
		if (p != state.people.end()) {
			p->movement = 0;
		}
		ended.push_back(a.slot);
	}
	state.approaches = std::move(going);
	return ended;
}

void field_parts::approachTrainers(FieldState &state, script::ScriptState &scripts) {
	for (const std::uint8_t slot : playApproaches(state)) {
		if (auto &seen = scripts.sightings[slot]) {
			seen->walking = false;
		}
	}
	// 182 set a record walking: its trainer starts, on this frame. Only slot 0's trainer turns the player, unless the
	// two are single trainers (trainer-sight.md, The approach).
	for (std::uint8_t slot = 0; slot < script::kSightSlots; ++slot) {
		const auto &seen = scripts.sightings[slot];
		if (!seen || !seen->walking ||
			std::ranges::any_of(state.approaches, [&](const Approach &a) { return a.slot == slot; })) {
			continue;
		}
		const bool two = scripts.sightings[0] && scripts.sightings[0]->kind == script::SightKind::Two;
		startApproach(state, Approach{seen->person, slot, static_cast<Facing>(seen->direction), 0, slot == 0 || two, 0},
					  seen->distance);
	}
}

}  // namespace pt::sim
