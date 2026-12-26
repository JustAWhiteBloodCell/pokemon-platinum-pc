// The Distortion World's hooks in play's step (docs/design/distortion-world.md, Hooks in play's step).

#include "apps/play.h"

namespace pt::apps {

namespace distortion = sim::distortion;

const distortion::Zone *Game::distortionZone(std::uint16_t zone) const {
	if (!distortion_) {
		return nullptr;
	}
	const auto z = distortion_->zones.find(zone);
	return z == distortion_->zones.end() ? nullptr : &z->second;
}

std::vector<distortion::Floating> Game::floating() const {
	if (!distortion_) {
		return {};
	}
	auto shown = distortion::floating(*distortion_, state_.zone, state_, scripts_);
	std::ranges::move(distortion::floatingBelow(*distortion_, state_.zone, state_, scripts_), std::back_inserter(shown));
	return shown;
}

std::map<std::uint16_t, ZoneBelow> Game::zonesBelow() const {
	std::map<std::uint16_t, ZoneBelow> out;
	if (!distortion_) {
		return out;
	}
	for (const auto &[number, zone] : distortion_->zones) {
		const auto below = distortion::zoneBelow(number);
		const auto found = below ? distortion_->zones.find(*below) : distortion_->zones.end();
		if (found != distortion_->zones.end()) {
			const auto units = distortion::unitsTo(zone, found->second);
			ZoneBelow &put = out[number];
			put.zone = *below;
			std::ranges::transform(units, put.by.begin(), [](std::int32_t v) { return static_cast<float>(v); });
		}
	}
	return out;
}

std::optional<DistortionBackdrop::Look> Game::backdrop() const {
	constexpr std::uint16_t kStory = 0x4055;
	const distortion::Zone *zone = distortionZone(state_.zone);
	return zone == nullptr ? std::nullopt
						   : std::optional(DistortionBackdrop::Look{distortion::tileOf(*zone, state_).y,
																	 script::variable(scripts_, kStory).value_or(0)});
}

void Game::putUpFloors(std::uint16_t zone, std::optional<std::uint16_t> from, sim::Lcg &rng) const {
	if (!distortion_) {
		return;
	}
	std::uint32_t draws = from ? distortion::floorDraws(*distortion_, zone, *from) : distortion::floorDraws(*distortion_, zone);
	for (; draws > 0; --draws) {
		static_cast<void>(rng.next());  // each floor's start in its bobbing, which only the drawing would show
	}
}

rom::Result<std::optional<sim::FieldState>> Game::distortionStep(const sim::FieldState &state,
																  script::ScriptState &scripts,
																  const sim::FieldInput &pad,
																  std::vector<std::uint16_t> &sounds) {
	const distortion::Zone *zone = distortionZone(state.zone);
	if (zone == nullptr) {
		return std::nullopt;
	}
	sim::FieldState next = state;
	distortion::State &d = next.distortionField;
	if (distortion::busy(d)) {
		const distortion::StartScript start = [&](std::uint16_t number) -> rom::Result<void> {
			if (auto started = world_->startScript(next, scripts, files_, number); !started) {
				return std::unexpected(rom::Error{started.error().message});
			}
			return {};
		};
		auto asked = distortion::frame(*distortion_, *zone, next, d, scripts, start);
		if (!asked) {
			return std::unexpected(asked.error());
		}
		if (asked->sound) {
			sounds.push_back(*asked->sound);
		}
		return next;
	}
	const bool free = scripts.contexts.empty() && state.scripted.empty();
	const sim::FieldInput held = free ? pad : sim::FieldInput{};
	// The field decides on even frames (field-movement.md, Timings): a press on a transition's tile is seen then.
	const auto way = distortion::wayOf(held);
	const bool pressed = way && state.motion == sim::Motion::Stand && (state.frames + 1) % 2 == 0;
	if (pressed) {
		distortion::pressFloors(*zone, next, d, scripts, *way);
	}
	if (pressed &&
		(distortion::press(*zone, next, d, *way) || distortion::wallPress(*distortion_, next.zone, *zone, next, d, *way))) {
		++next.frames;
		return next;
	}
	if (d.plane != distortion::Plane::Normal) {
		distortion::walk(*zone, next, d, held, scripts.runningShoes);
		return next;
	}
	return std::nullopt;
}

rom::Result<void> Game::distortionAfter(const sim::FieldState &state, sim::FieldState &next,
										script::ScriptState &scripts) {
	if (next.zone != state.zone) {
		// Another zone: what the last one played ends, and the player is on its normal map (distortion-world.md,
		// State); but a lift's ride or a wall walk goes on into the zone it leads to (Lifts, Wall walks).
		if (!distortion::carries(*distortion_, next.distortionField)) {
			next.distortionField = {};
		}
		next.distortionField.changedFloors = 0;
		return {};
	}
	const distortion::Zone *zone = distortionZone(next.zone);
	if (zone == nullptr) {
		return {};
	}
	if (distortion::lateLiftComes(next.zone, scripts_, scripts)) {
		scripts.sounds.push_back(distortion::kFloorSound);
	}
	const bool moving = state.motion == sim::Motion::Walk || state.motion == sim::Motion::Run ||
						state.motion == sim::Motion::Leap;
	const bool stepped = moving && next.motion == sim::Motion::Stand &&
						 distortion::tileOf(*zone, state) != distortion::tileOf(*zone, next) && scripts.contexts.empty();
	if (!stepped) {
		return {};
	}
	// A lift on the tile rides first (distortion-world.md, Lifts).
	auto rode = distortion::rideLift(*distortion_, next.zone, *zone, next, next.distortionField, scripts);
	if (!rode) {
		return std::unexpected(rode.error());
	}
	if (*rode) {
		return {};
	}
	if (auto after = distortion::afterStep(*zone, next, next.distortionField, scripts); !after) {
		return after;
	}
	if (distortion::busy(next.distortionField)) {
		return {};
	}
	auto spot = distortion::spotScript(next.zone, *zone, next, scripts);
	if (!spot) {
		return std::unexpected(spot.error());
	}
	if (*spot) {
		if (auto started = world_->startScript(next, scripts, files_, **spot); !started) {
			return std::unexpected(rom::Error{started.error().message});
		}
	}
	return {};
}

rom::Result<void> Game::startField(sim::FieldState &state, script::ScriptState &scripts) const {
	// Between the two, the Distortion World's setup (distortion-world.md, Listed people at a field start).
	auto ran = runLevel(state, scripts, sim::LevelKind::Start);
	auto placed = ran ? world_->placeListed(state, scripts) : ran;
	return placed ? runLevel(state, scripts, sim::LevelKind::Built) : placed;
}

rom::Result<void> Game::fieldStarted() {
	script::ScriptState scripts = scripts_;
	if (auto ran = startField(state_, scripts); !ran) {
		return ran;
	}
	scripts_ = std::move(scripts);
	putUpFloors(state_.zone, std::nullopt, wild_.field);
	return {};
}

}  // namespace pt::apps
