// The statuses a move brings and why a move does nothing, on the battle screens (docs/design/battle-view.md, Statuses and
// failures).

#include <cstdint>
#include <optional>
#include <vector>

#include "apps/battle_screen_statuses.h"
#include "battle_screen.h"
#include "rom_fixture.h"

namespace pt::battle_screen_test {

namespace {

using sim::battle::Ability;
using sim::battle::Ailment;
using sim::battle::Outcome;

constexpr std::uint16_t kGrowl = 45, kUsed = 3 * kGrowl;

struct Heard {
	std::vector<std::uint16_t> lines, sounds;
	std::vector<std::uint16_t> drains;
};

// The player's move at a wild Pokémon with `ability`, which came to `action`.
Heard told(sim::battle::Action action, Ability ability = {}, bool scene = true) {
	apps::Pacing pacing;
	if (!scene) {
		pacing.move = pacing.moveNoScene;
	}
	const auto d = data();
	auto state = battle(sim::battle::Kind::Wild);
	state.battlers[1].ability = std::to_underlying(ability);
	apps::BattleScreen s = apps::openBattle(state, d, text(), pacing);
	s.beats.clear();
	action.move = kGrowl;
	sim::battle::Turn turn;
	turn.actions = {action};
	apps::playTurn(s, turn, state, std::nullopt, d, text(), pacing);
	Heard out;
	for (const Beat &b : s.beats) {
		if (b.kind == Beat::Kind::Line) {
			out.lines.push_back(b.entry);
		} else if (b.kind == Beat::Kind::Sound) {
			out.sounds.push_back(static_cast<std::uint16_t>(b.number));
		} else if (b.kind == Beat::Kind::Drain) {
			out.drains.push_back(b.hp);
		}
	}
	return out;
}

void given() {
	struct Row {
		Ailment ailment;
		std::uint16_t line, byAbility;
		std::uint16_t sound;
		std::size_t count;
	};
	const std::vector<Row> rows{
		{Ailment::Sleep, 47, 50, 2013, 1}, {Ailment::Poison, 63, 66, 1979, 3}, {Ailment::BadPoison, 79, 66, 1979, 3},
		{Ailment::Burn, 85, 88, 2010, 1}, {Ailment::Freeze, 101, 101, 2052, 2}, {Ailment::Paralysis, 120, 123, 1970, 1},
		{Ailment::Confusion, 156, 156, 2001, 4}, {Ailment::Love, 162, 707, 2025, 4},
	};
	for (const Row &row : rows) {
		sim::battle::Action a{.battler = 0, .target = 1, .hit = true};
		a.given = {{.ailment = row.ailment, .battler = 1}};
		const Heard on = told(a), off = told(a, {}, false);
		PT_CHECK((on.lines == std::vector<std::uint16_t>{kUsed, static_cast<std::uint16_t>(row.line + 1)}) && off.lines == on.lines);
		PT_CHECK(on.sounds == std::vector(row.count, row.sound) && off.sounds.empty());
		// The wild one's ability gives it to the player's: the fourth of the line's seven forms.
		a.given = {{.ailment = row.ailment, .battler = 0, .by = 1}};
		const bool named = row.byAbility != row.line;
		PT_CHECK(told(a).lines.back() == row.byAbility + (named ? 3 : 0));
	}
	// Rest: its own line, and the HP it gives back.
	sim::battle::Action rest{.battler = 0, .target = 0, .hit = true};
	rest.given = {{.ailment = Ailment::Sleep, .battler = 0}};
	const Heard rested = told(rest);
	PT_CHECK((rested.lines == std::vector<std::uint16_t>{kUsed, 205, 184}) && rested.drains == std::vector<std::uint16_t>{23});
}

void failures() {
	const auto line = [](Outcome outcome, std::optional<Ailment> has = {}, bool hit = false) {
		sim::battle::Action a{.battler = 0, .target = 1, .hit = hit};
		a.outcome = outcome;
		a.has = has;
		const Heard h = told(a);
		PT_CHECK(h.lines.size() == 2 && h.sounds.empty());
		return h.lines.back();
	};
	PT_CHECK(line(Outcome::Misses) == 12 && line(Outcome::Lands) == 12 && line(Outcome::Fails) == 796);
	PT_CHECK(line(Outcome::Avoided) == 25 && line(Outcome::Full) == 187);
	PT_CHECK(line(Outcome::Fails, {}, true) == 796 && line(Outcome::Protected) == 16);
	PT_CHECK(line(Outcome::Sleepless, {}, true) == 324 && line(Outcome::KeptUp, {}, true) == 327);
	PT_CHECK(line(Outcome::Safeguarded, {}, true) == 201 && line(Outcome::Misted, {}, true) == 274);
	PT_CHECK(line(Outcome::Already, Ailment::Sleep, true) == 58 && line(Outcome::Already, Ailment::Burn, true) == 99);
	PT_CHECK(line(Outcome::Already, Ailment::Paralysis, true) == 134 && line(Outcome::Already, Ailment::Poison, true) == 77);
	PT_CHECK(line(Outcome::Already, Ailment::Confusion, true) == 160);
	PT_CHECK(line(Outcome::Absorbed) == 639 && line(Outcome::Unaffected, {}, true) == 28);
	PT_CHECK(line(Outcome::Ineffective) == 735 && line(Outcome::MoveIneffective) == 715 && line(Outcome::Kindles) == 657);
	sim::battle::Action kept{.battler = 0, .target = 1, .hit = true};
	kept.outcome = Outcome::Kept;
	PT_CHECK(told(kept, Ability::Limber).lines.back() == 645 && told(kept, Ability::VitalSpirit).lines.back() == 330);
	PT_CHECK(told(kept, Ability::WaterVeil).lines.back() == 687 && told(kept, Ability::Sturdy).lines.back() == 626);
	sim::battle::Action driven{.battler = 0, .target = 1};
	driven.outcome = Outcome::Absorbed;
	driven.stages = {{sim::battle::StageNote::Kind::Moved, 1, sim::battle::Speed, 1}};
	PT_CHECK(told(driven, Ability::MotorDrive).lines.back() == 623);
	sim::battle::Action calm{.battler = 0, .target = 1, .hit = true, .calm = true};
	PT_CHECK(told(calm, Ability::OwnTempo).lines.back() == 654);
	sim::battle::Action crash{.battler = 0, .target = 1, .recoiled = 3};
	crash.outcome = Outcome::Misses;
	const Heard crashed = told(crash);
	PT_CHECK((crashed.lines == std::vector<std::uint16_t>{kUsed, 12, 268}) && crashed.drains.size() == 1);
	sim::battle::Action healed{.battler = 0, .target = 1, .absorbed = 3};
	healed.outcome = Outcome::Absorbed;
	const Heard h = told(healed, Ability::WaterAbsorb);
	PT_CHECK((h.lines == std::vector<std::uint16_t>{kUsed, 636}) && !h.drains.empty() && h.drains.front() == 18);
}

}  // namespace

void statuses() {
	given();
	failures();
}

}  // namespace pt::battle_screen_test
