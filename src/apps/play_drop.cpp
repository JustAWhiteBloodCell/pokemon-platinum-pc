// After an error in play (docs/design/play.md, After an error): a failed step leaves the state as it was, a script that
// fails is dropped with what it left on the screen, and a step past the error goes on without what caused it.

#include "apps/play.h"

#include <algorithm>
#include <ranges>
#include <utility>
#include <vector>

#include "apps/play_parts.h"
#include "script/runner.h"
#include "sim/battle/play_on.h"

namespace pt::apps {

using rom::Result;

namespace {

// The battle that is on ends as a run, with nothing won, lost or drawn: the members out keep what it did to them. Not a
// rule of the game.
void leave(sim::wild::State &wild) {
	const auto back = [&wild](std::uint8_t member, const sim::battle::Battler &out) {
		sim::battle::Battler &entry = wild.party[member];
		entry.hp = out.hp;
		for (std::size_t slot = 0; slot < entry.moves.size(); ++slot) {
			if (entry.moves[slot] == out.moves[slot]) {  // not a move copied for the battle
				entry.pp[slot] = out.pp[slot];
			}
		}
		entry.status = sim::battle::statusKept(out);
		entry.item = out.item;
	};
	if (wild.battle) {
		back(wild.fighting, wild.battle->battlers[0]);
	} else if (wild.doubles) {
		// The player's battlers of a double battle; a multi battle's third is the partner's.
		constexpr std::size_t kSecond = 2;
		back(wild.doublesMembers[0], wild.doubles->battlers[0]);
		if (!wild.doubles->multi) {
			back(wild.doublesMembers[1], wild.doubles->battlers[kSecond]);
		}
	}
	wild.battle.reset();
	wild.doubles.reset();
	wild.doublesMembers = {};
	wild.trainer = wild.secondTrainer = wild.partner = 0;
	wild.enemyMember = wild.participants = 0;
	wild.shift = wild.switchOffered = false;
	wild.learning.clear();
	if (wild.keptParty) {
		wild.party = std::move(*wild.keptParty);
		wild.keptParty.reset();
	}
	wild.fighting = 0;
	wild.last = sim::wild::Outcome::Ran;
}

}  // namespace

Result<void> Game::step(const sim::FieldInput &input, bool confirm, bool held) {
	return wholeStep(input, confirm, held, Starts::Any);
}

// The frame works on copies of the large parts of the state. These it changes in place, so they are put back.
Result<void> Game::wholeStep(const sim::FieldInput &input, bool confirm, bool held, Starts starts) {
	const auto kept = std::tuple(held_, passSecond_, passHeld_, passNew_, ropeEnded_, poisonHurt_, goodsHeld_, storeSecond_,
								 storeThird_, storeThirdPairs_, dayCare_, eggSteps_, scriptError_);
	const bool keptSave = startSave_ && startSave_->extraSaveMade;
	auto done = frame(input, confirm, held, starts);
	if (!done) {
		std::tie(held_, passSecond_, passHeld_, passNew_, ropeEnded_, poisonHurt_, goodsHeld_, storeSecond_, storeThird_,
				 storeThirdPairs_, dayCare_, eggSteps_, scriptError_) = kept;
		if (startSave_) {
			startSave_->extraSaveMade = keptSave;
		}
	}
	return done;
}

Result<void> Game::stepPast(const sim::FieldInput &input) {
	const sim::FieldState state = state_;
	const script::ScriptState scripts = scripts_;
	const MessageBox box = box_;
	if (!scripts_.contexts.empty()) {
		const Dropped dropped = drop(state_, scripts_);
		box_ = {};
		if (auto back = putBack(state_, scripts_, dropped); !back) {
			state_ = state;
			scripts_ = scripts;
			box_ = box;
			return back;
		}
	}
	auto done = wholeStep(input, false, false, Starts::None);
	if (!done) {
		state_ = state;
		scripts_ = scripts;
		box_ = box;
	}
	return done;
}

Game::Dropped Game::drop(sim::FieldState &state, script::ScriptState &scripts) const {
	Dropped out{scripts.startedAt, scripts.number, {}};
	for (const auto &seen : scripts.sightings) {
		if (seen) {
			out.trainers.push_back(seen->person);
		}
	}
	script::dropScripts(scripts);
	// What 98, 102 and 107 left in the field.
	for (sim::Person &p : state.people) {
		p.paused = false;
	}
	state.focusStandIn = false;
	state.drawShift = state.cameraShift = {};
	state.approaches.clear();
	return out;
}

Result<void> Game::putBack(sim::FieldState &state, script::ScriptState &scripts, const Dropped &dropped) const {
	if (dropped.start && dropped.start->warped) {
		const std::uint16_t left = state.zone;
		scripts.warpTo = dropped.start->place;
		script::zoneMusicStarts(scripts);
		if (auto placed = world_->place(state, scripts); !placed) {
			return placed;
		}
		state.y = dropped.start->y;  // 190's warp takes the ground nearest 0, which may be another floor
		if (dropped.start->surfing) {
			state.ride = sim::Ride::Surf;
		} else if (state.ride == sim::Ride::Surf) {
			state.ride = sim::Ride::Walk;
		}
		scripts.moving = 0;  // the warp ended every movement list
		if (state.zone != left) {
			if (auto entered = enterZone(state, scripts); !entered) {
				return entered;
			}
			if (auto started = startField(state, scripts); !started) {
				return started;
			}
		}
	}
	const auto add = [](std::vector<std::uint16_t> &list, std::uint16_t n) {
		if (!std::ranges::contains(list, n)) {
			list.push_back(n);
		}
	};
	add(scripts.refused.scripts, dropped.script);
	for (const std::uint16_t trainer : dropped.trainers) {
		add(scripts.refused.trainers, trainer);
	}
	return {};
}

void Game::keepStart(const sim::FieldState &state, script::ScriptState &scripts) {
	if (scripts.contexts.empty()) {
		scripts.startedAt.reset();
	} else if (!scripts.startedAt) {
		scripts.startedAt = script::ScriptStart{
			{state.zone, static_cast<std::uint16_t>(state.x), static_cast<std::uint16_t>(state.z),
			 static_cast<std::uint8_t>(state.facing)},
			state.y, state.ride == sim::Ride::Surf, false};
	}
}

sim::wild::World untold(const sim::wild::World &world) {
	sim::wild::World out = world;
	if (out.battle.playOn) {
		sim::battle::playOnIn(out.battle, {});
	}
	return out;
}

bool Game::battleStuck() const {
	using sim::wild::Choice;
	const auto members = std::views::iota(std::uint8_t{0}, static_cast<std::uint8_t>(wild_.party.size()));
	const auto slots = std::views::iota(std::uint8_t{0}, std::uint8_t{4});
	if (!wild_.battle && !wild_.doubles) {
		return false;
	}
	const sim::wild::World world = untold(*wildWorld_);
	if (sim::wild::moveWaiting(wild_, world.battle)) {
		return false;
	}
	if (wild_.battle) {
		const auto takes = [&](const Choice &choice) {
			sim::wild::State tried = wild_;
			return sim::wild::choose(tried, world, choice).has_value();
		};
		if (wild_.switchOffered) {
			sim::wild::State tried = wild_;
			return !sim::wild::answer(tried, world, std::nullopt);
		}
		return !takes({.kind = Choice::Kind::Run}) && !takes({.kind = Choice::Kind::Ball}) &&
			   std::ranges::none_of(slots, [&](std::uint8_t slot) { return takes({.kind = Choice::Kind::Move, .slot = slot}); }) &&
			   std::ranges::none_of(members, [&](std::uint8_t m) { return takes({.kind = Choice::Kind::Switch, .member = m}); });
	}
	if (wild_.doubles->replacing != sim::battle::kNoBattler) {
		return std::ranges::none_of(members, [&](std::uint8_t m) {
			sim::wild::State tried = wild_;
			return sim::wild::replaceDouble(tried, world, m).has_value();
		});
	}
	std::vector<sim::battle::Choice> each;
	for (const std::uint8_t slot : slots) {
		each.push_back({.slot = slot, .target = 1});
		each.push_back({.slot = slot, .target = 3});
	}
	return std::ranges::none_of(each, [&](const sim::battle::Choice &first) {
		return std::ranges::any_of(each, [&](const sim::battle::Choice &second) {
			sim::wild::State tried = wild_;
			return sim::wild::chooseDouble(tried, world, {first, second}).has_value();
		});
	});
}

Result<void> Game::leaveBattle() {
	if (!wild_.battle && !wild_.doubles) {
		return std::unexpected(rom::Error{"no battle is on"});
	}
	sim::wild::State wild = wild_;
	leave(wild);
	sim::FieldState state = state_;
	script::ScriptState scripts = scripts_;
	if (!scripts.contexts.empty()) {
		if (auto back = putBack(state, scripts, drop(state, scripts)); !back) {
			return back;
		}
	}
	if (auto started = startField(state, scripts); !started) {
		return started;
	}
	state_ = std::move(state);
	scripts_ = std::move(scripts);
	wild_ = std::move(wild);
	box_ = {};
	box_.frame = parts::frameOf(scripts_.options);
	return {};
}

}  // namespace pt::apps
