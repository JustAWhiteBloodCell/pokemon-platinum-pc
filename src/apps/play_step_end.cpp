// Game::endStep: what a finished step meets, from a trigger to an encounter.

#include "apps/play.h"

#include <cstdlib>

#include "formats/gamescript.h"
#include "sim/day_care.h"
#include "sim/eggs.h"
#include "sim/field_poison.h"
#include "apps/play_parts.h"

namespace pt::apps {

using rom::Error;
using namespace parts;

namespace {

// The steps walked, a variable command 534 reads and 533 clears (field-movement.md, Friendship by walking).
rom::Result<void> countWalkedStep(script::ScriptState &scripts) {
	constexpr std::uint16_t kWalkedSteps = 0x403A, kMostWalked = 10000;
	const auto walked = script::variable(scripts, kWalkedSteps);
	if (!walked) {
		return std::unexpected(Error{walked.error().message});
	}
	const auto more = static_cast<std::uint16_t>(*walked < kMostWalked ? *walked + 1 : kMostWalked);
	if (auto set = script::setVariable(scripts, kWalkedSteps, more); !set) {
		return std::unexpected(Error{set.error().message});
	}
	return {};
}

}  // namespace

// What a tile reached ends the step on: a step trigger, the Great Marsh, an egg's cycle, a repel or an encounter.
rom::Result<void> Game::endStep(const sim::FieldState &state, sim::FieldState &next, script::ScriptState &scripts,
								sim::wild::State &wild, std::uint8_t &eggSteps, sim::day_care::DayCare &dayCare,
								sim::Twister &twister, Starts starts) {
	if (next.ride == sim::Ride::Surf && state.ride != sim::Ride::Surf) {
		sim::radar::clear(wild.radar);
	}
	if (starts == Starts::None) {
		return {};
	}
	// A walk or run that ended one tile on: the step routine's encounter check (encounters.md). Not when a script
	// moved the player or a warp took them elsewhere.
	const auto moved = std::abs(next.x - state.x) + std::abs(next.z - state.z);
	// A ledge's landing runs the step's end as a walk's does (the explainer's reading, field-movement.md, Ledges).
	const bool landed = moved == 1 || (moved == sim::kLedgeTiles && state.motion == sim::Motion::Jump) ||
						(moved == sim::kLeapTiles && state.motion == sim::Motion::Leap);
	// A repel's count loses a step first; the step that ends it meets nothing and starts its script (field-menus.md,
	// Repel). Push tiles' ways end no step (field-movement.md, Push tiles).
	const bool stepped = landed && next.motion == sim::Motion::Stand && state.motion != sim::Motion::Spin &&
						 state.scripted.empty() && scripts.contexts.empty() && !state.passage && !next.passage;
	// A Great Marsh visit counts the step, and may end on it; then nothing else follows the step (field-movement.md,
	// Great Marsh steps).
	// The step trigger on the tile reached comes first (field-movement.md, Step triggers): its script holds the player
	// there, and no Great Marsh step, repel or encounter follows.
	std::optional<std::uint16_t> triggered;
	if (stepped && next.zone == state.zone) {
		auto number = world_->trigger(next, scripts);
		if (!number) {
			return std::unexpected(Error{number.error().message});
		}
		triggered = *number;
	}
	// The step out of a door counts for nothing (field-movement.md, Friendship by walking).
	const bool counts = stepped && !state.doorExit;
	std::optional<std::uint16_t> marshEnd;
	bool poisonEnd = false;
	if (counts && !triggered) {
		// The Pokétch's pedometer counts a step that starts no trigger's script (docs/design/poketch.md).
		script::watch::countStep(scripts.watch);
		// Poison is the chain's first link (field-movement.md, Poison): a member left at 1 HP starts its script, and
		// nothing else follows the step.
		const sim::poison::Hurt hurt = sim::poison::step(wild.party, scripts.poisonSteps);
		poisonEnd = hurt == sim::poison::Hurt::AtEnd;
		if (hurt != sim::poison::Hurt::None) {
			poisonHurt_ = next.frames;
			scripts.sounds.push_back(sim::poison::kSound);
		}
	}
	if (counts) {
		if (auto charged = chargeRadar(wild); !charged) {
			return charged;
		}
		sim::radar::walkedFrom(wild.radar, state.x, state.z);
	}
	if (counts && !triggered && !poisonEnd) {
		auto ended = marshStep(scripts);
		if (!ended) {
			return std::unexpected(ended.error());
		}
		marshEnd = *ended;
	}
	// The Day Care's step comes before the egg cycle's (script-commands/400-499.md, A walking step): its Pokémon
	// gain, and the egg's roll may draw.
	if (counts && !triggered && !poisonEnd && !marshEnd) {
		sim::day_care::step(dayCare, wild.field, twister, wildWorld_->battle);
	}
	if (triggered) {
		if (auto started = world_->startScript(next, scripts, files_, *triggered); !started) {
			return std::unexpected(Error{started.error().message});
		}
		// Its first command runs 2 frames after the tile is reached (tools/harness/field_trigger.py): a frame's wait.
		scripts.contexts.back().wait = 1;
	} else if (marshEnd) {
		if (auto started = script::start(scripts, files_, formats::resolveScript(*marshEnd, 0, 0)); !started) {
			return std::unexpected(Error{"the Great Marsh's end: " + started.error().message});
		}
		scripts.number = *marshEnd;
	} else if (poisonEnd) {
		if (auto started = script::start(scripts, files_, formats::resolveScript(sim::poison::kScript, 0, 0)); !started) {
			return std::unexpected(Error{"field poison: " + started.error().message});
		}
		scripts.number = sim::poison::kScript;
	} else if (counts && sim::eggs::step(wild.party, eggSteps)) {
		// An egg at 0 on the cycle (field-movement.md, Egg cycles): record 0xB, score event 0xF, then its script.
		if (auto counted = countRecord(scripts, sim::eggs::kHatchRecord); !counted) {
			return std::unexpected(counted.error());
		}
		if (auto added = addScore(scripts, sim::eggs::kHatchScore); !added) {
			return std::unexpected(added.error());
		}
		if (auto started = script::start(scripts, files_, formats::resolveScript(sim::eggs::kHatchScript, 0, 0));
			!started) {
			return std::unexpected(Error{"the egg's hatch: " + started.error().message});
		}
		scripts.number = sim::eggs::kHatchScript;
	} else if (counts && sim::wild::repelStep(wild)) {
		if (auto started = script::start(scripts, files_, formats::resolveScript(sim::wild::repelEndScript, 0, 0));
			!started) {
			return std::unexpected(Error{"the repel's end: " + started.error().message});
		}
		scripts.number = sim::wild::repelEndScript;
	} else if (counts) {
		// Before the encounter's draws (field-movement.md, Friendship by walking).
		sim::eggs::befriend(wild, wildWorld_->placeOf(next.zone), wildWorld_->battle.holds);
		if (auto counted = countWalkedStep(scripts); !counted) {
			return std::unexpected(Error{counted.error().message});
		}
		auto permission = world_->permission(next.zone, next.x, next.z);
		if (!permission) {
			return std::unexpected(permission.error());
		}
		// Deep mud meets nothing as it catches the player: its presses do (play_mud.cpp).
		if (*permission != sim::FieldWorld::none && next.mud == 0) {
			const auto behaviour = static_cast<std::uint8_t>(*permission & 0xFF);
			// In the Great Marsh a battle that begins is the Marsh's, with the visit's balls (O123).
			auto patched = sim::wild::patchStep(wild, *wildWorld_, next.zone, behaviour, when(next, scripts), radarPlace(next));
			if (!patched) {
				return std::unexpected(patched.error());
			}
			auto met = *patched ? patched
					   : script::flag(scripts, script::kMarshFlag).value_or(false)
						   ? sim::wild::beginMarsh(wild, *wildWorld_, next.zone, behaviour, when(next, scripts), scripts.marsh.balls)
						   : sim::wild::arrive(wild, *wildWorld_, next.zone, behaviour, when(next, scripts));
			if (!met) {
				return std::unexpected(met.error());
			}
		}
	}
	// Last, a board above the player where the step or a turn ended (talking.md, Signboards), waiting as a trigger does.
	const bool turned = state.motion == sim::Motion::Turn && next.motion == sim::Motion::Stand && state.scripted.empty();
	if ((stepped || turned) && next.zone == state.zone && !wild.battle && !wild.doubles) {
		auto read = world_->readBoard(next, scripts, files_);
		if (!read) {
			return std::unexpected(read.error());
		}
		if (*read) {
			scripts.contexts.back().wait = 1;
		}
	}
	if (next.zone != state.zone) {
		sim::wild::entered(wild, *wildWorld_, next.zone);
	}
	return {};
}

}  // namespace pt::apps
