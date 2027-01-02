// Battles from the field: the player's choices, the turn's end and the white-out.

#include "apps/play.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <format>
#include <map>
#include <memory>
#include <numbers>
#include <numeric>
#include <set>

#include "apps/pt_zone_draw.h"
#include "assets/zone_people.h"
#include "formats/gamescript.h"
#include "formats/sound.h"
#include "formats/species.h"
#include "rom/bytes.h"
#include "script/looks.h"
#include "script/score.h"
#include "script/shop.h"
#include "sim/eggs.h"
#include "sim/mart.h"
#include "sim/medicine.h"
#include "sim/new_game.h"
#include "sim/options.h"
#include "sim/trade.h"
#include "apps/play_parts.h"

namespace pt::apps {

using rom::Error;
using rom::Result;
using namespace parts;

Game::BattlePlace Game::battlePlace() const {
	constexpr std::uint16_t kSurfingBackground = 1;
	constexpr std::uint8_t kDayFrom = 4, kEveningFrom = 17, kNightFrom = 20;
	BattlePlace place;
	place.time = hour_ < kDayFrom || hour_ >= kNightFrom ? 2 : hour_ >= kEveningFrom ? 1 : 0;
	const std::vector<std::uint8_t> &backgrounds = wildWorld_->zoneBackgrounds;
	const std::uint8_t own = state_.zone < backgrounds.size() ? backgrounds[state_.zone] : 0;
	place.background = state_.ride == sim::Ride::Surf ? kSurfingBackground : own;
	auto permission = world_->permission(state_.zone, state_.x, state_.z);
	const bool tile = permission && *permission != sim::FieldWorld::none;
	const auto behaviour = static_cast<std::uint8_t>(tile ? *permission & 0xFF : 0);
	place.ground = sim::wild::terrainOf(*wildWorld_, behaviour, own).value_or(0);
	return place;
}

// The lookups of sim::wild::arrive, with none of its draws.
std::optional<Game::EncounterCheck> Game::encounterHere() const {
	constexpr std::uint8_t kDeepGrass = 3;  // the behaviour (encounters.md, The general check)
	const sim::wild::World &wild = *wildWorld_;
	const auto permission = world_->permission(state_.zone, state_.x, state_.z);
	if (!permission || *permission == sim::FieldWorld::none || state_.zone >= wild.zoneRecords.size()) {
		return std::nullopt;
	}
	const auto behaviour = static_cast<std::uint8_t>(*permission & 0xFF);
	const std::uint8_t tile = wild.tiles[behaviour];
	const std::uint16_t id = wild.zoneRecords[state_.zone];
	if ((tile & sim::wild::encounterBit) == 0 || id >= wild.records.size() || !wild.records[id] ||
		std::ranges::none_of(wild_.party, sim::battle::able)) {
		return std::nullopt;
	}
	const sim::wild::When now = when(state_, scripts_);
	EncounterCheck check;
	check.water = (tile & sim::wild::waterBit) != 0;
	check.rate = check.water ? wild.records[id]->surf.rate : wild.records[id]->grassRate;
	check.general = sim::generalCheck(wild.meetingDays, now.month, now.day, now.bike || behaviour == kDeepGrass);
	return check.rate == 0 ? std::nullopt : std::optional(check);
}

rom::Result<sim::battle::Turn> Game::choose(const sim::wild::Choice &choice) {
	sim::wild::State wild = wild_;
	const bool marsh = wild.battle && wild.battle->marsh;
	sim::wild::Choice now = choice;
	now.hour = hour_;
	auto turn = sim::wild::choose(wild, *wildWorld_, now);
	if (!turn) {
		return turn;
	}
	if (auto taken = afterTurn(std::move(wild)); !taken) {
		return std::unexpected(taken.error());
	}
	// The Great Marsh's battle gives the balls left back to the visit, and a catch counts in its record (O123).
	if (turn->marsh) {
		scripts_.marsh.balls = turn->marsh->balls;
	}
	if (!marsh || wild_.battle) {
		return turn;
	}
	const bool caught = wild_.last == sim::wild::Outcome::Caught;
	if (caught) {
		std::uint8_t &catches = scripts_.marsh.record[script::kMarshCatches];
		catches = static_cast<std::uint8_t>(std::min(catches + 1, 0xFF));
	}
	// With no balls left the visit ends: 8802 after a catch, 8809 otherwise (field-movement.md, Great Marsh steps).
	if (scripts_.marsh.balls == 0) {
		const std::uint16_t ending = caught ? kMarshNoBallsScript : kMarshOutOfBallsScript;
		if (auto started = script::start(scripts_, files_, formats::resolveScript(ending, 0, 0)); !started) {
			return std::unexpected(Error{"the Great Marsh's end: " + started.error().message});
		}
		scripts_.number = ending;
	}
	return turn;
}

rom::Result<sim::battle::Turn> Game::chooseDouble(const std::array<sim::battle::Choice, 2> &choices) {
	sim::wild::State wild = wild_;
	auto turn = sim::wild::chooseDouble(wild, *wildWorld_, choices, hour_);
	if (!turn) {
		return turn;
	}
	if (auto taken = afterTurn(std::move(wild)); !taken) {
		return std::unexpected(taken.error());
	}
	return turn;
}

std::optional<sim::wild::Given> Game::itemGives(const sim::battle::Choice::Use &use) const {
	return sim::wild::given(wild_, *wildWorld_, use);
}

rom::Result<void> Game::answer(std::optional<std::uint8_t> member) {
	sim::wild::State wild = wild_;
	if (auto answered = sim::wild::answer(wild, *wildWorld_, member); !answered) {
		return std::unexpected(Error{answered.error().message});
	}
	return afterTurn(std::move(wild));
}

std::optional<std::uint16_t> Game::moveWaiting() const {
	return sim::wild::moveWaiting(wild_, wildWorld_->battle);
}

rom::Result<void> Game::learnMove(std::optional<std::uint8_t> slot) {
	if (auto learnt = sim::wild::learn(wild_, wildWorld_->battle, slot); !learnt) {
		return std::unexpected(Error{learnt.error().message});
	}
	if (!wild_.battle && !wild_.doubles) {
		beginEvolution(wild_);
	}
	return {};
}

rom::Result<void> Game::replaceDouble(std::uint8_t member) {
	sim::wild::State wild = wild_;
	if (auto sent = sim::wild::replaceDouble(wild, *wildWorld_, member); !sent) {
		return std::unexpected(Error{sent.error().message});
	}
	return afterTurn(std::move(wild));
}

rom::Result<void> Game::afterTurn(sim::wild::State wild) {
	while (!evolutionScene_ && sim::wild::moveWaiting(wild, wildWorld_->battle)) {
		if (auto kept = sim::wild::learn(wild, wildWorld_->battle, std::nullopt); !kept) {
			return std::unexpected(Error{kept.error().message});
		}
	}
	const bool asked = scripts_.battle.has_value();
	const bool facility = scripts_.frontier && scripts_.frontier->battle;
	const bool on = wild.battle || wild.doubles;
	sim::FieldState state = state_;
	script::ScriptState scripts = scripts_;
	if (facility && !on && wild.last) {
		// The scene goes on with 136's result; a loss wakes nobody (frontier-scripts.md, The Frontier's battles).
		auto fought = facilityParty(wild.foughtParty, wildWorld_->battle);
		if (!fought) {
			return std::unexpected(fought.error());
		}
		endFrontierBattle(scripts, *wild.last,
						  {.party = std::move(*fought),
						   .foeItems = {wild.foughtFoeItems.begin(), wild.foughtFoeItems.end()},
						   .turns = wild.foughtTurns});
		wild.foughtParty.clear();
	} else if (asked && !on && wild.last) {
		// The script's wait ends, with the result 236, 237 and 700 read (game-scripts.md).
		scripts.battleResult = battleResult(*wild.last);
		scripts.battle.reset();
		scripts.trainerMusic.reset();
	} else if (!on && wild.last == sim::wild::Outcome::Lost) {
		if (auto woke = whiteOut(wild, state, scripts); !woke) {
			return std::unexpected(woke.error());
		}
		if (auto set = giratinaForms(wild.party, script::GiratinaForms::ByItem); !set) {
			return set;
		}
		box_ = {};
		box_.frame = frameOf(scripts.options);
	}
	// A battle that ended gives the field back, which starts again (field-movement.md, Level scripts); a white-out's
	// start was its warp's. After a loss the field does not start: a script that asked goes on at once, as Giratina's
	// 236 and 235 do (distortion-world.md, Listed people at a field start).
	const bool ended = !on && (wild_.battle || wild_.doubles);
	if (ended && !facility && wild.last != sim::wild::Outcome::Lost) {
		// Beside the companion the party is healed (field-movement.md, After a battle beside a companion).
		if (script::flag(scripts, script::kCompanionFlag).value_or(false)) {
			healParty(wild.party);
		}
		if (auto started = startField(state, scripts); !started) {
			return started;
		}
		putUpFloors(state.zone, std::nullopt, wild.field);
	}
	if (ended) {
		journalBattle(wild, scripts);
		beginEvolution(wild);
	}
	if (state.zone != state_.zone) {
		script::zoneMusicStarts(scripts);
	}
	state_ = std::move(state);
	scripts_ = std::move(scripts);
	wild_ = std::move(wild);
	return evolutionScene_ ? rom::Result<void>{} : evolveAtOnce();
}

rom::Result<void> Game::wakeAsAfterLoss() {
	sim::FieldState state = state_;
	script::ScriptState scripts = scripts_;
	if (auto woke = whiteOut(wild_, state, scripts); !woke) {
		return woke;
	}
	script::zoneMusicStarts(scripts);
	box_ = {};
	box_.frame = frameOf(scripts.options);
	state_ = std::move(state);
	scripts_ = std::move(scripts);
	return {};
}

rom::Result<void> Game::whiteOut(const sim::wild::State &wild, sim::FieldState &state,
								 script::ScriptState &scripts) const {
	constexpr std::uint16_t clearedFlag = 0x961, zeroedVariable = 0x403F;
	constexpr std::uint16_t homeScript = 0x7E4, centreScript = 0x7E5;
	auto respawn = sim::wild::respawnOf(wild, *wildWorld_);
	if (!respawn) {
		return std::unexpected(respawn.error());
	}
	// A white-out makes the town's outside tile the escape location (field-movement.md, From the party menu).
	const sim::FieldState left = state;
	state = {};
	state.previousZone = left.zone;
	state.returnPoint = left.returnPoint;
	state.escape = sim::Location{respawn->outsideZone, respawn->outsideX, respawn->outsideZ, sim::Facing::Down};
	state.zone = respawn->zone;
	state.x = respawn->x;
	state.z = respawn->z;
	state.facing = sim::Facing::Up;
	state.arrived = sim::Arrival::Warped;
	auto y = world_->height(state.zone, state.x, state.z, 0);
	if (!y) {
		return std::unexpected(y.error());
	}
	if (*y != sim::FieldWorld::noHeight) {
		state.y = static_cast<std::int32_t>(*y);
	}
	if (auto entered = world_->enter(state, scripts); !entered) {
		return std::unexpected(entered.error());
	}
	if (auto set = script::setFlag(scripts, clearedFlag, false); !set) {
		return std::unexpected(Error{set.error().message});
	}
	if (auto set = script::setVariable(scripts, zeroedVariable, 0); !set) {
		return std::unexpected(Error{set.error().message});
	}
	scripts.contexts.clear();
	scripts.startedAt.reset();
	scripts.held = false;
	scripts.turnToPlayer = false;
	scripts.message.reset();
	// The respawn is a warp: the zone's entry and the field's start (field-movement.md, Level scripts).
	if (auto told = journalZone(left.zone, state.zone, false, scripts); !told) {
		return told;
	}
	if (auto entered = enterZone(state, scripts); !entered) {
		return entered;
	}
	if (auto started = startField(state, scripts); !started) {
		return started;
	}
	const std::uint16_t number = wild.respawn == sim::wild::homeRespawn ? homeScript : centreScript;
	if (auto started = script::start(scripts, files_, formats::resolveScript(number, 0, 0)); !started) {
		return std::unexpected(Error{"the white-out's script: " + started.error().message});
	}
	scripts.number = number;
	return {};
}

void Game::goOnWith(const Generators &generators) {
	wild_.field.state = generators.field;
	wild_.steps = generators.steps;
	twister_ = generators.twister;
}

void Game::pin(const Pins &pins) {
	if (pins.field) {
		wild_.field.state = *pins.field;
	}
	if (pins.steps) {
		wild_.steps = *pins.steps;
	}
	if (pins.keysRead) {
		passSecond_ = !*pins.keysRead;
	}
	if (pins.battleSeed) {
		wild_.battleSeed = *pins.battleSeed;
	}
}

}  // namespace pt::apps
