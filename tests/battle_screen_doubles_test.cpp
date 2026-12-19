// The double and multi battles' screen, on synthetic data.
#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <string>

#include "battle_screen.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace pt::battle_screen_test {

using apps::Beat;
using input::Action;

// A double battle (battle-view.md, Double battles): battler 0 then 2 is asked; a move at one foe goes to the target
// grid, Growl's kind at both foes does not; a fainted foe is not taken; Cancel goes back a menu; a turn's beats.
void doubles() {
	const apps::Pacing pacing;
	sim::battle::Data d = data();
	d.moves[45].effect = 18;  // Growl: lowers Attack, at both foes
	d.moves[45].target = 4;
	sim::battle::BattleState state;
	const sim::battle::BattleState single = battle(sim::battle::Kind::Trainer);
	state.battlers = {single.battlers[0], single.battlers[1], single.battlers[0], single.battlers[1]};
	state.battlers[0].pp = {35, 40, 0, 0};
	state.battlers[2].pp = {35, 40, 0, 0};
	const auto step = [&](apps::DoubleScreen &s, std::initializer_list<Action> keys) {
		return apps::stepDoubleScreen(s, press(keys), d, pacing);
	};
	apps::DoubleScreen s = apps::openDouble(state, d);
	PT_CHECK(!step(s, {}) && s.menu == apps::BattleMenu::Commands && s.asking == 0);
	PT_CHECK(!step(s, {Action::Right}) && !step(s, {Action::Confirm}) && s.notice && s.menu == apps::BattleMenu::Commands);
	PT_CHECK(!step(s, {Action::Left}) && !step(s, {Action::Confirm}) && s.menu == apps::BattleMenu::Moves && !s.notice);
	PT_CHECK(!step(s, {Action::Confirm}) && s.menu == apps::BattleMenu::Targets && s.target == 0);  // the left foe
	PT_CHECK(!step(s, {Action::Down}) && s.target == 2 && !step(s, {Action::Confirm}) && s.menu == apps::BattleMenu::Targets);
	PT_CHECK(!step(s, {Action::Up}) && !step(s, {Action::Right}) && s.target == 1);
	PT_CHECK(!step(s, {Action::Confirm}) && s.asking == 2 && s.menu == apps::BattleMenu::Commands);
	PT_CHECK(s.chosen[0] == (sim::battle::Choice{0, 1}));
	PT_CHECK(!step(s, {Action::Cancel}) && s.asking == 0 && s.menu == apps::BattleMenu::Commands);
	PT_CHECK(!step(s, {Action::Confirm}) && !step(s, {Action::Confirm}) && !step(s, {Action::Confirm}) && s.asking == 2);
	s.command = 3;  // Cancel in place of Run
	PT_CHECK(!step(s, {Action::Confirm}) && s.asking == 0 && s.menu == apps::BattleMenu::Commands && s.command == 0);
	PT_CHECK(!step(s, {Action::Confirm}) && !step(s, {Action::Confirm}) && !step(s, {Action::Confirm}) && s.asking == 2);
	PT_CHECK(!step(s, {Action::Confirm}) && !step(s, {Action::Right}) && s.move == 1);
	auto both = step(s, {Action::Confirm});  // Growl: no target grid
	PT_CHECK(both && (*both)[0] == (sim::battle::Choice{0, 3}) && (*both)[1].slot == 1 &&
			 s.menu == apps::BattleMenu::None);

	// controls.md, The PC interface: move key 1 opens battler 0's targets, a click on the right foe takes it; move key
	// 2, Growl, at both foes, chooses for battler 2 at once.
	apps::DoubleScreen p = apps::openDouble(state, d);
	PT_CHECK(!step(p, {}) && !step(p, {Action::Move1}) && p.menu == apps::BattleMenu::Targets);
	const input::Pointer rightFoe{std::array<float, 2>{150 / 256.0f, 160 / 192.0f}, true, true, false};
	PT_CHECK(!apps::stepDoubleScreen(p, {}, d, pacing, {}, rightFoe) && p.asking == 2 && p.chosen[0] == (sim::battle::Choice{0, 1}));
	auto keyed = step(p, {Action::Move2});
	PT_CHECK(keyed && (*keyed)[1].slot == 1 && p.menu == apps::BattleMenu::None);

	// Battler 0 down: battler 2 is asked first; the left foe down: the cursor starts on the right.
	sim::battle::BattleState down = state;
	down.battlers[0].hp = 0;
	down.battlers[3].hp = 0;
	apps::DoubleScreen t = apps::openDouble(down, d);
	PT_CHECK(!step(t, {}) && t.asking == 2 && !step(t, {Action::Confirm}) && !step(t, {Action::Confirm}) && t.target == 1);
	PT_CHECK(!step(t, {Action::Left}) && !step(t, {Action::Confirm}) && t.menu == apps::BattleMenu::Targets);
	PT_CHECK(!step(t, {Action::Cancel}) && !step(t, {Action::Cancel}) && t.menu == apps::BattleMenu::Commands);
	PT_CHECK(!step(t, {Action::Cancel}) && t.asking == 2);  // no battler 0 to go back to
	PT_CHECK(!step(t, {Action::Confirm}) && !step(t, {Action::Confirm}));
	auto alone = step(t, {Action::Confirm});
	PT_CHECK(alone && (*alone)[1] == (sim::battle::Choice{0, 1}));

	// A turn: Growl from 2 at both under one line, Tackle from 0 at 1 that makes it faint, battler 0's gain.
	sim::battle::Turn turn;
	turn.actions = {{2, 1, 1, 45, false, true, 0}, {2, 1, 3, 45, false, true, 0}, {0, 0, 1, 33, false, true, 15}};
	turn.gains.push_back({0, {.experience = 30, .levels = 1, .learnt = {}}});
	sim::battle::BattleState after = state;
	after.battlers[1].hp = 0;
	after.battlers[0].level = 7;
	apps::DoubleScreen u = apps::openDouble(state, d);
	apps::playDoubleTurn(u, turn, after, d, text(), pacing);
	std::vector<std::pair<Beat::Kind, std::uint16_t>> kinds;
	for (const Beat &b : u.beats) {
		kinds.emplace_back(b.kind, b.kind == Beat::Kind::Line ? b.entry : b.kind == Beat::Kind::Drain ? b.hp : 0);
	}
	using K = Beat::Kind;
	PT_CHECK(kinds == (std::vector<std::pair<K, std::uint16_t>>{
						  {K::Line, 3 * 45}, {K::Line, 3 * 33}, {K::Sound, 0}, {K::Drain, 0}, {K::Wait, 0}, {K::Cry, 0},
						  {K::Wait, 0}, {K::Line, 32}, {K::Line, 1}, {K::Level, 0}, {K::Line, 3}}));
	// The fainting foe's cry from its side (play-audio.md, Cries).
	PT_CHECK(u.beats[5].side == 1 && u.beats[5].entry == apps::kCryFaint);
	PT_CHECK(u.beats[0].side == 2 && u.beats[7].side == 1 && u.beats[8].side == 0 && u.beats[8].number == 30 && u.beats[10].number == 7);
	apps::DoubleScreen opening = apps::openDouble(state, d);
	apps::cryFoes(opening);
	PT_CHECK(opening.beats.size() == 3 && opening.beats[0].kind == K::Cry && opening.beats[0].side == 1 &&
			 opening.beats[1].kind == K::Wait && opening.beats[2].side == 3);
	PT_CHECK(u.shown.battlers[1].hp == 15 && u.shown.battlers[0].level == 6);
	std::uint32_t frames = 0;
	while (u.menu == apps::BattleMenu::None && !u.done && frames < 100000) {
		(void)step(u, {});
		++frames;
	}
	PT_CHECK(u.shown.battlers[1].hp == 0 && u.shown.battlers[0].level == 7 && u.menu == apps::BattleMenu::Commands);
	apps::DoubleScreen v = apps::openDouble(state, d);
	apps::playDoubleTurn(v, {}, std::nullopt, d, text(), pacing);
	PT_CHECK(!step(v, {}) && v.done);

	// Battler 0 faints with members left: the members, with no way back; one out or fainted is not taken.
	sim::battle::BattleState waiting = state;
	waiting.battlers[0].hp = 0;
	waiting.replacing = 0;
	waiting.reserves = 1;
	sim::battle::Turn felled;
	felled.actions = {{1, 0, 0, 33, false, true, state.battlers[0].hp}};
	apps::DoubleScreen w = apps::openDouble(state, d);
	w.party = {state.battlers[0], state.battlers[2], state.battlers[0], state.battlers[0]};
	w.party[0].hp = 0;
	w.party[2].species = 7;
	w.party[3].hp = 0;
	w.out = {0, 1};
	apps::playDoubleTurn(w, felled, waiting, d, text(), pacing);
	frames = 0;
	while (w.menu == apps::BattleMenu::None && !w.done && frames < 100000) {
		(void)step(w, {});
		++frames;
	}
	PT_CHECK(w.menu == apps::BattleMenu::Members && w.member == 0 && !w.done);
	PT_CHECK(!step(w, {Action::Confirm}) && !w.sending && !step(w, {Action::Cancel}) && w.menu == apps::BattleMenu::Members);
	PT_CHECK(!step(w, {Action::Right}) && !step(w, {Action::Confirm}) && !w.sending);    // 1 is out
	PT_CHECK(!step(w, {Action::Down}) && w.member == 3 && !step(w, {Action::Confirm}) && !w.sending);  // fainted
	PT_CHECK(!step(w, {Action::Left}) && !step(w, {Action::Confirm}) && w.sending == 2 && w.menu == apps::BattleMenu::None);
	PT_CHECK(!step(w, {}) && w.menu == apps::BattleMenu::None);  // waits for the caller
	sim::battle::BattleState replaced = waiting;
	replaced.battlers[0] = w.party[2];
	replaced.replacing = 4;
	replaced.reserves = 0;
	apps::playDoubleReplace(w, replaced, text(), pacing);
	PT_CHECK(!w.sending && w.beats.size() == 4 && w.beats[0].kind == Beat::Kind::SendIn && w.beats[1].entry == 979 && w.beats[2].kind == Beat::Kind::Cry);
	PT_CHECK(w.shown.battlers[0].species != 7);  // until its SendIn
	frames = 0;
	while (w.menu == apps::BattleMenu::None && !w.done && frames < 100000) {
		(void)step(w, {});
		++frames;
	}
	PT_CHECK(w.shown.battlers[0].species == 7 && w.shown.battlers[0].hp > 0 && w.menu == apps::BattleMenu::Commands &&
			 w.asking == 0);
}

// A multi battle (battle-doubles.md, Multi battles): the partner's battler 2 is never asked, so the choices come back
// once battler 0 has its move and target. Battler 0 down with no member left ends the battle, the partner standing or
// not, so nothing is asked.
void multi() {
	const apps::Pacing pacing;
	const sim::battle::Data d = data();
	const sim::battle::BattleState single = battle(sim::battle::Kind::Trainer);
	sim::battle::BattleState state;
	state.multi = true;
	state.battlers = {single.battlers[0], single.battlers[1], single.battlers[0], single.battlers[1]};
	state.battlers[0].pp = {35, 40, 0, 0};
	const auto step = [&](apps::DoubleScreen &s, std::initializer_list<Action> keys) {
		return apps::stepDoubleScreen(s, press(keys), d, pacing);
	};
	apps::DoubleScreen s = apps::openDouble(state, d);
	PT_CHECK(!step(s, {}) && s.menu == apps::BattleMenu::Commands && s.asking == 0);
	PT_CHECK(!step(s, {Action::Confirm}) && s.menu == apps::BattleMenu::Moves);
	PT_CHECK(!step(s, {Action::Confirm}) && s.menu == apps::BattleMenu::Targets);
	const auto chosen = step(s, {Action::Confirm});
	PT_CHECK(chosen && (*chosen)[0].target == 3 && s.asking == 0 && s.menu == apps::BattleMenu::None);
	sim::battle::BattleState down = state;
	down.battlers[0].hp = 0;
	apps::DoubleScreen alone = apps::openDouble(down, d);
	PT_CHECK(!step(alone, {}) && alone.done && alone.menu == apps::BattleMenu::None);
}

}  // namespace pt::battle_screen_test
