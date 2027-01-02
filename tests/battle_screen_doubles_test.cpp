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
	state.kind = sim::battle::Kind::Trainer;
	const sim::battle::BattleState single = battle(sim::battle::Kind::Trainer);
	state.battlers = {single.battlers[0], single.battlers[1], single.battlers[0], single.battlers[1]};
	state.battlers[0].pp = {35, 40, 0, 0};
	state.battlers[2].pp = {35, 40, 0, 0};
	const auto step = [&](apps::DoubleScreen &s, std::initializer_list<Action> keys) {
		return apps::stepDoubleScreen(s, press(keys), d, pacing);
	};
	apps::DoubleScreen s = apps::openDouble(state, d);
	PT_CHECK(!step(s, {}) && s.menu == apps::BattleMenu::Commands && s.asking == 0);
	PT_CHECK(!step(s, {Action::Confirm}) && s.menu == apps::BattleMenu::Moves);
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
	turn.actions = {{.battler = 2, .slot = 1, .target = 1, .move = 45, .hit = true},
					{.battler = 2, .slot = 1, .target = 3, .move = 45, .hit = true},
					{.battler = 0, .target = 1, .move = 33, .hit = true, .damage = 15}};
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
	apps::cryFoes(opening, pacing);
	PT_CHECK(opening.beats.size() == 3 && opening.beats[0].kind == K::Cry && opening.beats[0].side == 1 &&
			 opening.beats[1].kind == K::Wait && opening.beats[1].frames == 25 && opening.beats[2].side == 3);
	// Battler 1's species cries late, after battler 3's.
	apps::Pacing slow;
	sim::battle::BattleState late = state;
	late.battlers[1].species = 2;
	late.battlers[3].species = 1;
	slow.cryDelays = {{}, {}, {.front = 20, .back = 0}};
	opening = apps::openDouble(late, d);
	apps::cryFoes(opening, slow);
	PT_CHECK(opening.beats.size() == 4 && opening.beats[0].frames == 25 && opening.beats[1].side == 3 &&
			 opening.beats[2].frames == 14 && opening.beats[3].side == 1);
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
	felled.actions = {{.battler = 1, .target = 0, .move = 33, .hit = true, .damage = state.battlers[0].hp}};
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
	PT_CHECK(!w.sending && w.beats.size() == 3 && w.beats[0].kind == Beat::Kind::Enter && w.beats[1].kind == Beat::Kind::OwnSwitch && w.beats[2].entry == 979);
	PT_CHECK(w.shown.battlers[0].species != 7);  // until its Enter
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

// The row of balls that two trainers' foes share: three of each, a party of one leaving two places empty, and the one that
// comes in first of its three; one still to come in shows the fallen one. One trainer's six, both out first.
void rowsOfTwo() {
	using enum apps::RowBall;
	const sim::battle::BattleState single = battle(sim::battle::Kind::Trainer);
	sim::battle::BattleState state;
	state.twoTrainers = true;
	state.battlers = {single.battlers[0], single.battlers[1], single.battlers[0], single.battlers[1]};
	state.reserves = 1;
	state.reserve[0] = single.battlers[1];
	state.reserve[0].status = 1;
	state.reserveMember[0] = 2;
	const auto row = [&](std::array<bool, 2> waits, std::array<std::uint8_t, 2> sizes) {
		return apps::rowOfTwo({&state, &state}, waits, sizes);
	};
	PT_CHECK((row({}, {3, 1}) == std::array{Well, Fainted, Status, Well, Empty, Empty}));
	state.secondReserves = 2;
	state.secondReserve = {single.battlers[1], single.battlers[1]};
	state.secondReserveMember = {1, 2};
	PT_CHECK((row({false, true}, {1, 5}) == std::array{Well, Empty, Empty, Fainted, Well, Well}));
	state.secondMember = 2;  // after a switch: the third is out, and the first waits, burned
	state.secondReserveMember = {1, 0};
	state.secondReserve[1].status = 1;
	PT_CHECK((row({}, {1, 3}) == std::array{Well, Empty, Empty, Well, Well, Status}));
	state.twoTrainers = false;
	PT_CHECK((row({}, {4, 0}) == std::array{Well, Well, Status, Fainted, Empty, Empty}));
}

// Both foes and the player's second fall: the members first, then everyone who comes in, one after the other in battler
// order, each place empty until its ball opens (battle-view.md, In a double battle).
void comersInADouble() {
	const apps::Pacing pacing;
	const sim::battle::Data d = data();
	const sim::battle::BattleState single = battle(sim::battle::Kind::Trainer);
	sim::battle::BattleState state;
	state.kind = sim::battle::Kind::Trainer;
	state.count = 4;
	state.twoTrainers = true;
	state.battlers = {single.battlers[0], single.battlers[1], single.battlers[0], single.battlers[1]};
	const auto other = [&](std::uint8_t b) {
		sim::battle::Battler in = state.battlers[b];
		in.species = static_cast<std::uint16_t>(b + 1);
		return in;
	};
	apps::DoubleScreen s = apps::openDouble(state, d);
	s.beats.clear();
	s.menu = apps::BattleMenu::None;
	s.trainerNames[0] = {std::vector<std::uint16_t>{1}, std::vector<std::uint16_t>{2}};
	s.trainerNames[1] = {std::vector<std::uint16_t>{3}, std::vector<std::uint16_t>{4, 5}};
	s.foeParty = {2, 2};
	s.party = {state.battlers[0], state.battlers[2], other(2)};
	s.out = {0, 1};
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .target = 1, .move = 33, .hit = true, .damage = state.battlers[1].hp},
					{.battler = 0, .target = 3, .move = 33, .hit = true, .damage = state.battlers[3].hp},
					{.battler = 3, .target = 2, .move = 33, .hit = true, .damage = state.battlers[2].hp}};
	auto after = state;
	after.battlers[1] = other(1);
	after.battlers[3] = other(3);
	after.battlers[2].hp = 0;
	after.replacing = 2;
	apps::playDoubleTurn(s, turn, after, d, text(), pacing);
	PT_CHECK((s.comers == std::vector<std::uint8_t>{1, 3}));
	for (int f = 0; f < 10000 && s.menu == apps::BattleMenu::None; ++f) {
		(void)apps::stepDoubleScreen(s, {}, d, pacing);
	}
	PT_CHECK(s.menu == apps::BattleMenu::Members && s.shown.battlers[1].hp == 0 && s.shown.battlers[3].hp == 0);
	s.menu = apps::BattleMenu::None;
	after.battlers[2] = other(2);
	after.replacing = sim::battle::kNoBattler;
	apps::playDoubleReplace(s, after, text(), pacing);
	std::vector<std::uint8_t> came;
	std::vector<std::uint16_t> lines, sounds;
	apps::OpeningArt art;
	for (int f = 0; f < 10000 && s.menu == apps::BattleMenu::None; ++f) {
		(void)apps::stepDoubleScreen(s, {}, d, pacing);
		for (std::uint8_t b = 1; b < 4; ++b) {
			if (s.shown.battlers[b].species == b + 1 && std::ranges::find(came, b) == came.end()) {
				came.push_back(b);
				apps::BattleStage stage;
				if (b == 2) {
					apps::stageOwnSwitch(stage, s.own[2], art, sim::battle::kPokeBall);
				} else {
					apps::stageNextFoe(stage, s.nextFoes[b / 2u], art, sim::battle::kPokeBall);
				}
				for (std::uint8_t at = 0; at < 4; ++at) {
					PT_CHECK(stage.pokemon[at].hidden == (at == b) && stage.hpBoxes[at].has_value() == (at != b));
				}
			}
		}
		if (s.line && (lines.empty() || lines.back() != s.line->entry)) {
			lines.push_back(s.line->entry);
		}
		for (const auto &sound : s.panned) {
			sounds.push_back(sound.sequence);
		}
	}
	PT_CHECK((came == std::vector<std::uint8_t>{1, 2, 3}));
	PT_CHECK((lines == std::vector<std::uint16_t>{972, 979, 972}));
	PT_CHECK(std::ranges::count(sounds, apps::kBallOpenSound) == 3);
	PT_CHECK(s.menu == apps::BattleMenu::Commands && s.comers.empty() && !s.nextFoes[0].empty && !s.nextFoes[1].empty);
	for (std::size_t b = 0; b < 4; ++b) {
		PT_CHECK(s.shown.battlers[b].species == after.battlers[b].species && s.shown.battlers[b].hp == after.battlers[b].hp);
	}
}

// Both of the player's down: the members, the first one in, the members again, the second one in, then the menu
// (battle-view.md, In a double battle).
void bothInADouble() {
	const apps::Pacing pacing;
	const sim::battle::Data d = data();
	const sim::battle::BattleState single = battle(sim::battle::Kind::Trainer);
	sim::battle::BattleState state;
	state.kind = sim::battle::Kind::Trainer;
	state.count = 4;
	state.battlers = {single.battlers[0], single.battlers[1], single.battlers[0], single.battlers[1]};
	const sim::battle::Battler fresh = state.battlers[0];
	apps::DoubleScreen s = apps::openDouble(state, d);
	s.beats.clear();
	s.menu = apps::BattleMenu::None;
	s.party = {fresh, fresh, fresh, fresh};
	s.out = {0, 1};
	sim::battle::Turn turn;
	turn.actions = {{.battler = 1, .target = 0, .move = 33, .hit = true, .damage = fresh.hp},
					{.battler = 3, .target = 2, .move = 33, .hit = true, .damage = fresh.hp}};
	auto after = state;
	after.battlers[0].hp = after.battlers[2].hp = 0;
	after.replacing = 0;
	apps::playDoubleTurn(s, turn, after, d, text(), pacing);
	const auto toMenu = [&] {
		std::size_t sent = 0;
		for (int f = 0; f < 10000 && s.menu == apps::BattleMenu::None; ++f) {
			(void)apps::stepDoubleScreen(s, {}, d, pacing);
			sent += static_cast<std::size_t>(std::ranges::count(s.panned, apps::kBallOpenSound, &apps::PannedSound::sequence));
		}
		return sent;
	};
	PT_CHECK(toMenu() == 0 && s.menu == apps::BattleMenu::Members);
	for (const std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
		s.menu = apps::BattleMenu::None;
		after.battlers[b] = fresh;
		after.replacing = b == 0 ? std::uint8_t{2} : sim::battle::kNoBattler;
		apps::playDoubleReplace(s, after, text(), pacing);
		PT_CHECK(toMenu() == 1 && s.shown.battlers[b].hp == fresh.hp);
		PT_CHECK(s.menu == (b == 0 ? apps::BattleMenu::Members : apps::BattleMenu::Commands));
	}
}

// A switch by choice in a double battle: the members open on Pokémon and close on Cancel, the other's pick is not taken
// again, and the turn's beats call one back and send the other out before any move.
void switchInADouble() {
	const apps::Pacing pacing;
	const sim::battle::Data d = data();
	const sim::battle::BattleState single = battle(sim::battle::Kind::Trainer);
	sim::battle::BattleState state;
	state.battlers = {single.battlers[0], single.battlers[1], single.battlers[0], single.battlers[1]};
	state.count = sim::battle::kDoubleCount;
	state.battlers[0].pp = state.battlers[2].pp = {35, 40, 0, 0};
	const auto step = [&](apps::DoubleScreen &s, std::initializer_list<Action> keys) {
		return apps::stepDoubleScreen(s, press(keys), d, pacing);
	};
	apps::DoubleScreen s = apps::openDouble(state, d);
	s.party = {state.battlers[0], state.battlers[2], state.battlers[0], state.battlers[0]};
	s.party[2].species = 2;
	s.party[3].species = 3;
	s.out = {0, 1};
	(void)step(s, {});
	const auto members = [&] {
		s.command = 2;
		(void)step(s, {Action::Confirm});
		return s.menu == apps::BattleMenu::Members;
	};
	PT_CHECK(members() && s.member == 0 && !step(s, {Action::Confirm}) && s.menu == apps::BattleMenu::Members);  // it is out
	PT_CHECK(!step(s, {Action::Cancel}) && s.menu == apps::BattleMenu::Commands && s.asking == 0);
	PT_CHECK(members());
	s.member = 2;
	s.shown.battlers[3].ability = std::to_underlying(sim::battle::Ability::ShadowTag);  // either foe keeps it in
	PT_CHECK(!step(s, {Action::Confirm}) && s.stays && s.asking == 0 && s.menu == apps::BattleMenu::Members);
	PT_CHECK(!step(s, {Action::Confirm}) && !s.stays && s.menu == apps::BattleMenu::Members);
	s.shown.battlers[3].ability = 0;
	PT_CHECK(!step(s, {Action::Confirm}) && s.asking == 2 && s.menu == apps::BattleMenu::Commands);
	PT_CHECK(members());
	s.member = 2;
	PT_CHECK(!step(s, {Action::Confirm}) && s.menu == apps::BattleMenu::Members);  // the first's pick
	(void)step(s, {Action::Cancel});
	s.command = 0;
	(void)step(s, {Action::Confirm});
	(void)step(s, {Action::Confirm});
	const auto chosen = step(s, {Action::Confirm});
	PT_CHECK(chosen && (*chosen)[0].switchTo == 2 && !(*chosen)[1].switchTo && (*chosen)[1].target == 3);

	sim::battle::Turn turn;
	turn.switchOrder = {0};
	turn.actions = {{.battler = 1, .target = 0, .move = 33, .hit = true, .damage = 4}};
	auto after = state;
	after.battlers[0] = s.party[2];
	after.battlers[0].hp = static_cast<std::uint16_t>(s.party[2].hp - 4);
	apps::playDoubleTurn(s, turn, after, d, text(), pacing);
	PT_CHECK(s.shown.battlers[0].species == state.battlers[0].species);
	std::vector<std::uint16_t> lines;
	std::uint16_t before = 0, struck = 0;
	for (int f = 0; f < 10000 && s.menu == apps::BattleMenu::None; ++f) {
		(void)step(s, {});
		if (s.line && (lines.empty() || lines.back() != s.line->entry)) {
			lines.push_back(s.line->entry);
			before = s.line->entry == 985 ? s.shown.battlers[0].species : before;
			struck = s.line->entry == 979 ? s.shown.battlers[0].species : struck;
		}
	}
	PT_CHECK(lines.size() >= 3 && lines[0] == 985 && lines[1] == 979 && before == state.battlers[0].species && struck == 2);
	PT_CHECK(s.menu == apps::BattleMenu::Commands && s.shown.battlers[0].hp == after.battlers[0].hp);
}

// The partner and the second foe switch before any move (battle-view.md, In a double battle): the partner's goes back and
// the next one is thrown as the player's own; the foe's goes back to its ball, then the row, the line and the next one.
void trainersSwitchInADouble() {
	constexpr std::uint16_t kPartners = 2, kFoes = 3;  // the newcomers' species
	const apps::Pacing pacing;
	const sim::battle::Data d = data();
	const sim::battle::BattleState single = battle(sim::battle::Kind::Trainer);
	sim::battle::BattleState state;
	state.multi = true;
	state.battlers = {single.battlers[0], single.battlers[1], single.battlers[0], single.battlers[1]};
	state.partnerReserves = state.secondReserves = 1;
	state.partnerReserve[0] = state.battlers[2];
	state.partnerReserve[0].species = kPartners;
	state.secondReserve[0] = state.battlers[3];
	state.secondReserve[0].species = kFoes;
	state.partnerReserveMember[0] = state.secondReserveMember[0] = 1;
	apps::DoubleScreen s = apps::openDouble(state, d);
	s.beats.clear();
	s.menu = apps::BattleMenu::None;
	s.trainerNames[0] = {std::vector<std::uint16_t>{1}, std::vector<std::uint16_t>{2}};
	s.trainerNames[1] = {std::vector<std::uint16_t>{3}, std::vector<std::uint16_t>{4, 5}};
	s.foeParty = {1, 2};
	sim::battle::Turn turn;
	turn.switchedIn[2] = turn.switchedIn[3] = 1;
	turn.switchOrder = {3, 2};
	turn.actions = {{.battler = 0, .target = 3, .move = 33, .hit = true, .damage = 4}};
	auto after = state;
	after.battlers[2] = state.partnerReserve[0];
	after.battlers[3] = state.secondReserve[0];
	after.battlers[3].hp = static_cast<std::uint16_t>(after.battlers[3].hp - 4);
	apps::playDoubleTurn(s, turn, after, d, text(), pacing);
	PT_CHECK(s.shown.battlers[2].species == state.battlers[2].species && s.shown.battlers[3].species == state.battlers[3].species);
	std::vector<std::uint16_t> lines;
	std::vector<int> opens;  // each ball's sound, going back or coming out
	int row = 0, withdrew = 0;
	bool ballStood = false, emptied = false;
	apps::OpeningArt art;
	for (int f = 0; f < 10000 && s.menu == apps::BattleMenu::None; ++f) {
		(void)apps::stepDoubleScreen(s, {}, d, pacing);
		if (s.line && (lines.empty() || lines.back() != s.line->entry)) {
			lines.push_back(s.line->entry);
			withdrew = s.line->entry == 989 ? f : withdrew;
			PT_CHECK(s.line->entry != 985 || s.shown.battlers[2].species == state.battlers[2].species);
			PT_CHECK(s.line->entry != 979 || s.shown.battlers[2].species == kPartners);
			PT_CHECK(s.line->entry != 989 || s.shown.battlers[3].species == state.battlers[3].species);
			PT_CHECK(s.line->entry != 972 || s.shown.battlers[3].species == kFoes);
		}
		for (const auto &sound : s.panned) {
			if (sound.sequence == apps::kBallOpenSound) {
				opens.push_back(f);
			}
		}
		row = std::ranges::contains(s.sounds, apps::kBallRowSound) ? f : row;  // from both sides alike
		if (s.nextFoes[1].empty && !emptied) {
			emptied = true;
			PT_CHECK(s.nextFoes[1].row[4] == apps::RowBall::Well && s.nextFoes[1].row[1] == apps::RowBall::Empty);
		}
		apps::BattleStage stage;
		apps::stageOwnSwitch(stage, s.own[3], art, sim::battle::kPokeBall);
		ballStood = ballStood || (s.own[3].part == apps::OwnSwitch::Part::GoesBack && stage.pokemon[3].hidden);
	}
	PT_CHECK(lines.size() >= 4 && (std::vector(lines.begin(), lines.begin() + 4) == std::vector<std::uint16_t>{989, 972, 985, 979}));
	PT_CHECK(opens.size() == 4 && ballStood && emptied);
	// As the game's: its row sounds 86 frames after the foe's went back (battle-view.md, In a double battle).
	constexpr int kBackToRowSound = 86;
	PT_CHECK(opens.size() == 4 && opens[0] > withdrew && row == opens[0] + kBackToRowSound && opens[1] > row);
	PT_CHECK(s.menu == apps::BattleMenu::Commands && !s.nextFoes[1].empty && s.shown.battlers[3].hp == after.battlers[3].hp);
}

// A double battle opens (battle-view.md, Opening): the rows, the lines, each side's two balls 25 frames apart and their
// cries, and the menu with everything at rest.
void openingInADouble() {
	const apps::Pacing pacing;
	const sim::battle::Data d = data();
	const sim::battle::BattleState single = battle(sim::battle::Kind::Trainer);
	for (const bool two : {false, true}) {
		sim::battle::BattleState state;
		state.kind = sim::battle::Kind::Trainer;
		state.count = 4;
		state.twoTrainers = two;
		state.battlers = {single.battlers[0], single.battlers[1], single.battlers[0], single.battlers[1]};
		apps::DoubleScreen s = apps::openDouble(state, d);
		s.trainerNames[0] = {std::vector<std::uint16_t>{1}, std::vector<std::uint16_t>{2}};
		if (two) {
			s.trainerNames[1] = {std::vector<std::uint16_t>{3}, std::vector<std::uint16_t>{4}};
		}
		s.foeParty = two ? std::array<std::uint8_t, 2>{2, 5} : std::array<std::uint8_t, 2>{4, 0};
		apps::playDoubleOpening(s, {state.battlers[0], state.battlers[2], state.battlers[0]}, text(), pacing);
		PT_CHECK(s.opening && s.opening->twoTrainers == two);
		if (!s.opening) {
			return;
		}
		using enum apps::RowBall;
		PT_CHECK((s.opening->rows[0] == std::array{Well, Well, Well, Empty, Empty, Empty}));
		PT_CHECK(s.opening->rows[1] == (two ? std::array{Well, Well, Empty, Well, Well, Well} : std::array{Well, Well, Well, Well, Empty, Empty}));
		std::vector<int> opens, cries;
		std::array<int, 4> out{}, boxed{};
		std::size_t wells = 0, empties = 0;
		std::vector<std::uint16_t> lines;
		const formats::Image none;
		for (int f = 1; f < 10000 && s.menu == apps::BattleMenu::None; ++f) {
			(void)apps::stepDoubleScreen(s, {}, d, pacing);
			for (const auto &sound : s.panned) {
				if (sound.sequence == apps::kBallOpenSound) {
					opens.push_back(f);
				}
			}
			wells += static_cast<std::size_t>(std::ranges::count(s.sounds, 0x712));
			empties += static_cast<std::size_t>(std::ranges::count(s.sounds, 0x713));
			cries.insert(cries.end(), s.cries.size(), f);
			if (s.line && (lines.empty() || lines.back() != s.line->entry)) {
				lines.push_back(s.line->entry);
			}
			for (std::size_t b = 0; b < 4 && s.opening; ++b) {
				const apps::BattleStage stage = apps::openingStage(*s.opening, {}, {none, none}, s.balls);
				out[b] = out[b] == 0 && !stage.pokemon[b].hidden ? f : out[b];
				boxed[b] = boxed[b] == 0 && stage.hpBoxes[b] == 0 ? f : boxed[b];
			}
		}
		PT_CHECK(s.menu == apps::BattleMenu::Commands && !s.opening && s.asking == 0);
		// The foes' balls sound as the player's row does: three Pokémon and three empty places twice.
		PT_CHECK(wells == 6 && empties == 6);
		PT_CHECK(opens.size() == 4 && opens[1] == opens[0] + 25 && opens[3] == opens[2] + 25);
		PT_CHECK(cries.size() == 4 && cries[0] == opens[0] + 16 && cries[3] == opens[3] + 16);
		PT_CHECK(out[1] == opens[0] && out[3] == opens[1] && out[0] == opens[2] && out[2] == opens[3]);
		PT_CHECK(boxed[1] > opens[1] && boxed[3] == boxed[1] + 12 && boxed[2] == boxed[0] + 12 && boxed[3] < opens[2]);
		PT_CHECK(lines == (two ? std::vector<std::uint16_t>{992, 991, 978} : std::vector<std::uint16_t>{969, 973, 978}));
	}
	// A slow animation keeps what follows waiting, the second one's longer (battle-view.md, The animation as one comes in).
	const auto waits = [&](std::size_t slow) {
		apps::Pacing timed;
		timed.letter = 1;
		timed.cryDelays.assign(5, {.moves = 100, .backMoves = 100});
		timed.cryDelays[slow + 1] = {.moves = 200, .backMoves = 200};
		sim::battle::BattleState state;
		state.kind = sim::battle::Kind::Trainer;
		state.count = 4;
		state.battlers = {single.battlers[0], single.battlers[1], single.battlers[0], single.battlers[1]};
		for (std::size_t b = 0; b < 4; ++b) {
			state.battlers[b].species = static_cast<std::uint16_t>(b + 1);
		}
		apps::DoubleScreen s = apps::openDouble(state, d);
		s.trainerNames[0] = {std::vector<std::uint16_t>{1}, std::vector<std::uint16_t>{2}};
		apps::playDoubleOpening(s, {state.battlers[0], state.battlers[2]}, text(), timed);
		std::array<int, 3> at{};  // the foes' line, the player's, the menu
		for (int f = 1; f < 10000 && s.menu == apps::BattleMenu::None; ++f) {
			(void)apps::stepDoubleScreen(s, {}, d, timed);
			at[0] = at[0] == 0 && s.line && s.line->entry == 973 ? f : at[0];
			at[1] = at[1] == 0 && s.line && s.line->entry == 978 ? f : at[1];
			at[2] = f;
		}
		return std::array{at[1] - at[0], at[2] - at[1]};
	};
	const auto mine = waits(0), foes = waits(1), mySecond = waits(2), theirSecond = waits(3);
	PT_CHECK(mine[0] == mySecond[0] && foes[0] == mine[0] + 75 && theirSecond[0] == mine[0] + 100);
	PT_CHECK(foes[1] == theirSecond[1] && mine[1] == foes[1] + 79 && mySecond[1] == foes[1] + 100);
}

// Two wild Pokémon beside a companion (battle-view.md, Opening): they cry as they stand there, the two lines, the player's
// side's two balls, the menu; then Run is a choice, and its turn says so.
// The bag in a double battle: whom an item is for, by each battler, the HP it gives, and a ball at the foe that is left.
void bagInADouble() {
	constexpr std::uint16_t kPotion = 17;
	const apps::Pacing pacing;
	const sim::battle::Data d = data();
	const sim::battle::BattleState single = battle(sim::battle::Kind::Wild);
	sim::battle::BattleState state;
	state.kind = sim::battle::Kind::Wild;
	state.battlers = {single.battlers[0], single.battlers[1], single.battlers[0], single.battlers[1]};
	state.battlers[0].hp = 5;
	apps::DoubleScreen s = apps::openDouble(state, d);
	const auto key = [&](Action a) { return apps::stepDoubleScreen(s, press({a}), d, pacing); };
	(void)apps::stepDoubleScreen(s, {}, d, pacing);
	s.party.assign(3, state.battlers[0]);
	s.party[2].moves = {33, 45, 0, 0};
	s.out = {0, 1};
	const auto open = [&](bool asksMove) {
		s.itemUse = apps::ItemUse{.item = kPotion, .asksMove = asksMove, .looks = std::vector<apps::FighterLooks>(3)};
		s.menu = apps::BattleMenu::Members;
		s.member = 0;
	};
	PT_CHECK(!key(Action::Right) && !key(Action::Confirm) && s.menu == apps::BattleMenu::Pockets);
	PT_CHECK(!key(Action::Confirm) && s.menu == apps::BattleMenu::Pockets);  // the pocket screen has the keys
	open(false);
	PT_CHECK(!key(Action::Cancel) && s.menu == apps::BattleMenu::Pockets && !s.itemUse);
	open(false);
	PT_CHECK(!key(Action::Confirm) && s.asking == 2 && s.menu == apps::BattleMenu::Commands && !s.itemUse);
	apps::showGiven(s, sim::wild::Given{.battler = 0, .hp = 4});  // the second menu shows the HP; going back takes it away
	PT_CHECK(s.drainHp[0] == 9 * 256 && s.drainHp[2] == state.battlers[2].hp * 256u);
	apps::showGiven(s, std::nullopt);
	PT_CHECK(s.drainHp[0] == 5 * 256);
	open(true);
	PT_CHECK(!key(Action::Down) && !key(Action::Confirm) && s.menu == apps::BattleMenu::Moves && s.member == 2);
	PT_CHECK(!key(Action::Down) && !key(Action::Confirm) && !key(Action::Up) && !key(Action::Right));  // no move there
	const auto made = key(Action::Confirm);
	using Use = sim::battle::Choice::Use;
	PT_CHECK(made && (*made)[0].use == (Use{.item = kPotion, .member = 0}));
	PT_CHECK(made && (*made)[1].use == (Use{.item = kPotion, .member = 2, .moveSlot = 1}));

	const auto run = [&] {
		for (int f = 0; f < 10000 && s.menu == apps::BattleMenu::None && !s.done; ++f) {
			(void)apps::stepDoubleScreen(s, {}, d, pacing);
		}
	};
	sim::battle::Turn healed;
	healed.aids.push_back({.item = kPotion, .battler = 0, .hp = 9, .heals = true});
	sim::battle::BattleState after = state;
	after.battlers[0].hp = 9;
	apps::playDoubleTurn(s, healed, after, d, text(), pacing);
	const auto drain = std::ranges::find(s.beats, Beat::Kind::Drain, &Beat::kind);
	PT_CHECK(s.beats.front().entry == 1206 && drain != s.beats.end() && drain->side == 0 && drain->hp == 9 && s.beats.back().entry == 1214);
	run();
	PT_CHECK(s.shown.battlers[0].hp == 9 && s.menu == apps::BattleMenu::Commands);

	s.shown.battlers[1].hp = after.battlers[1].hp = 0;
	sim::battle::Turn missed;
	missed.thrown = {sim::battle::kPokeBall, 1, false};
	s.menu = apps::BattleMenu::None;
	apps::playDoubleTurn(s, missed, after, d, text(), pacing);
	bool flew = false;
	for (int f = 0; f < 10000 && s.menu == apps::BattleMenu::None; ++f) {
		(void)apps::stepDoubleScreen(s, {}, d, pacing);
		if (s.thrown) {
			flew = true;
			PT_CHECK(s.thrownAt == 3 && s.thrown->shakes == 1 && !s.thrown->caught);
		}
	}
	PT_CHECK(flew && !s.thrown && s.menu == apps::BattleMenu::Commands);
	// The flight ends as far from a single battle's place as the foe's ball place is.
	const std::vector<formats::Image> cells(20, formats::Image{8, 8, std::vector<std::uint8_t>(256, 255)});
	const apps::BallThrow landed{.ball = sim::battle::kPokeBall, .shakes = 3, .caught = true, .frames = 200};
	const auto alone = apps::throwStage(landed, cells, {}), ofFour = apps::throwStage(landed, cells, {}, 3);
	const apps::BallPlace from = apps::ballPlace(1, false), to = apps::ballPlace(3, true);
	PT_CHECK(alone.pictures.size() == 1 && ofFour.pictures.size() == 1);
	PT_CHECK(!alone.pictures.empty() && !ofFour.pictures.empty() &&
	         ofFour.pictures[0].left - alone.pictures[0].left == to.x - from.x &&
	         ofFour.pictures[0].top - alone.pictures[0].top == to.y - from.y);
	PT_CHECK(ofFour.pokemon[3].hidden && !ofFour.pokemon[1].hidden);
}

void openingOfAPair() {
	constexpr std::uint16_t kWildPair = 967, kPartnerAndGo = 993, kGotAway = 781;
	constexpr std::uint8_t kRun = 3;
	const apps::Pacing pacing;
	const sim::battle::Data d = data();
	const sim::battle::BattleState single = battle(sim::battle::Kind::Wild);
	sim::battle::BattleState state;
	state.kind = sim::battle::Kind::Wild;
	state.count = 4;
	state.multi = true;
	state.battlers = {single.battlers[0], single.battlers[1], single.battlers[0], single.battlers[1]};
	apps::DoubleScreen s = apps::openDouble(state, d);
	apps::playDoubleOpening(s, {state.battlers[0]}, text(), pacing);
	std::size_t opens = 0;
	std::vector<int> pans;
	std::vector<std::uint16_t> lines;
	for (int f = 1; f < 10000 && s.menu == apps::BattleMenu::None; ++f) {
		(void)apps::stepDoubleScreen(s, {}, d, pacing);
		for (const auto &sound : s.panned) {
			opens += sound.sequence == apps::kBallOpenSound ? 1u : 0u;
		}
		for (const apps::Cry &heard : s.cries) {
			pans.push_back(heard.pan);
		}
		if (s.line && (lines.empty() || lines.back() != s.line->entry)) {
			lines.push_back(s.line->entry);
		}
	}
	PT_CHECK(opens == 2 && pans.size() == 4 && pans[0] == pans[1] && pans[2] == pans[3] && pans[0] != pans[2]);
	PT_CHECK(lines == (std::vector<std::uint16_t>{kWildPair, kPartnerAndGo}));
	PT_CHECK(s.menu == apps::BattleMenu::Commands && !s.opening && s.asking == 0);
	const input::Actions confirm = press({Action::Confirm});
	s.command = kRun;
	const auto made = apps::stepDoubleScreen(s, confirm, d, pacing);
	PT_CHECK(made && (*made)[0].run);
	sim::battle::Turn turn;
	turn.ran = true;
	apps::playDoubleTurn(s, turn, std::nullopt, d, text(), pacing);
	PT_CHECK(!s.beats.empty() && s.beats.back().kind == Beat::Kind::Line && s.beats.back().entry == kGotAway && s.ending);
	// Against a trainer the game refuses.
	state.kind = sim::battle::Kind::Trainer;
	apps::DoubleScreen t = apps::openDouble(state, d);
	(void)apps::stepDoubleScreen(t, {}, d, pacing);
	t.command = kRun;
	PT_CHECK(!apps::stepDoubleScreen(t, confirm, d, pacing) && t.beats.size() == 1);
}

// A move that sends its user out asks who comes in, for each battler; the first's pick is not the second's; B goes back to the moves.
void passesInADouble() {
	const apps::Pacing pacing;
	sim::battle::Data d = data();
	d.moves[1] = {.effect = std::to_underlying(sim::battle::Effect::HealingWish), .kind = 2, .pp = 10, .target = 0x10};
	const sim::battle::BattleState single = battle(sim::battle::Kind::Trainer);
	sim::battle::BattleState state;
	state.kind = sim::battle::Kind::Trainer;
	state.count = 4;
	state.battlers = {single.battlers[0], single.battlers[1], single.battlers[0], single.battlers[1]};
	for (const std::size_t b : {0u, 2u}) {
		state.battlers[b].moves = {1, 0, 0, 0};
		state.battlers[b].pp = {10, 0, 0, 0};
	}
	const auto open = [&](std::size_t members) {
		apps::DoubleScreen s = apps::openDouble(state, d);
		s.party.assign(members, single.battlers[0]);
		s.out = {0, 1};
		for (auto &looks : s.looks) {
			looks.sendsBack[0] = true;
		}
		return s;
	};
	const auto step = [&](apps::DoubleScreen &s, std::initializer_list<Action> keys) { return apps::stepDoubleScreen(s, press(keys), d, pacing); };
	const auto toMembers = [&](apps::DoubleScreen &s) {
		for (int i = 0; i < 4 && s.menu != apps::BattleMenu::Members; ++i) {
			(void)step(s, {i == 0 ? Action::Start : Action::Confirm});
		}
		return s.menu == apps::BattleMenu::Members && s.passing.has_value();
	};
	apps::DoubleScreen s = open(4);
	PT_CHECK(toMembers(s) && s.member == 0);
	PT_CHECK(!step(s, {Action::Confirm}) && s.menu == apps::BattleMenu::Members);  // itself
	PT_CHECK(!step(s, {Action::Cancel}) && s.menu == apps::BattleMenu::Moves && !s.passing);
	PT_CHECK(toMembers(s));
	PT_CHECK(!step(s, {Action::Down}) && !step(s, {Action::Confirm}) && s.asking == 2 && s.chosen[0].passTo == 2);
	PT_CHECK(toMembers(s) && s.member == 1);
	(void)step(s, {Action::Left});
	(void)step(s, {Action::Down});
	PT_CHECK(s.member == 2 && !step(s, {Action::Confirm}) && s.menu == apps::BattleMenu::Members);  // the first's pick
	(void)step(s, {Action::Right});
	const auto both = step(s, {Action::Confirm});
	PT_CHECK(both && (*both)[0].passTo == 2 && (*both)[1].passTo == 3 && !s.passing);
	// With nobody left to come in, the move at once.
	apps::DoubleScreen two = open(2);
	PT_CHECK(!toMembers(two));
}

}  // namespace pt::battle_screen_test
