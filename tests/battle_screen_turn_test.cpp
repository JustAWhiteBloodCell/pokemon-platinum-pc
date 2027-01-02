// The battle screen's turns beyond a move: berries, throws, switches, Baton Pass and the question.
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

namespace {

// A thrown ball's beats: each sound at its frame from the throw's sound, the foe hidden in the ball, then the line.
using Heard = std::pair<std::uint32_t, std::uint16_t>;

struct Thrown {
	std::vector<std::pair<std::uint32_t, std::uint16_t>> sounds;  // frame from the throw's sound, sequence
	std::vector<std::uint16_t> lines;
	std::optional<std::uint32_t> hidden, shown, cried, broke;  // frames from the throw's sound
};

Thrown playThrown(const sim::battle::Turn::Throw &thrown, const apps::Pacing &pacing = {}) {
	const auto d = data();
	apps::BattleText t = text();
	t.items.resize(10);
	apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), d, t, pacing);
	s.beats.clear();
	s.playerName = {0x12B, 0x12B};
	sim::battle::Turn turn;
	turn.thrown = thrown;
	if (!thrown.caught) {
		turn.actions = {{.battler = 1, .slot = 1, .move = 45, .hit = true}};
	}
	auto after = battle(sim::battle::Kind::Wild);
	apps::playTurn(s, turn, thrown.caught ? std::nullopt : std::optional(after),
				   thrown.caught ? std::optional(sim::wild::Outcome::Caught) : std::nullopt, d, t, pacing);
	Thrown out;
	std::optional<std::uint32_t> from;
	for (std::uint32_t frame = 0; frame < 5000 && s.menu == apps::BattleMenu::None && !s.done; ++frame) {
		const bool hidden = s.foeHidden;
		(void)apps::stepBattleScreen(s, {}, pacing);
		for (const std::uint16_t id : s.sounds) {
			from = from.value_or(frame);
			out.sounds.emplace_back(frame - *from, id);
		}
		if (from && !out.cried && !s.cries.empty()) {
			out.cried = frame - *from;
		}
		if (from && s.foeHidden != hidden) {
			(s.foeHidden ? out.hidden : out.shown) = frame - *from;
		}
		if (from && !out.broke && s.line && s.line->entry == 863) {
			out.broke = frame - *from;
		}
		if (s.line && (out.lines.empty() || out.lines.back() != s.line->entry)) {
			out.lines.push_back(s.line->entry);
		}
	}
	return out;
}

}  // namespace

// A held berry (battle-view.md, Held items): after the holder's own move, its animation's sounds, the bar filling,
// then its line with the item's name; then the target's; with the scene off, no animation; at the turn's end for one
// no move reached, to its maximum at most.
void berry() {
	const auto d = data();
	auto start = battle(sim::battle::Kind::Wild);
	start.battlers[0].hp = 11;
	start.battlers[0].item = 158;
	start.battlers[1].hp = 7;
	start.battlers[1].item = 155;
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .move = 33, .hit = true, .damage = 1}};
	turn.berried = {5, 8, 0, 0};
	auto after = start;
	after.battlers[0].item = after.battlers[1].item = 0;
	after.battlers[0].hp = 16;
	after.battlers[1].hp = 14;
	for (const bool scene : {true, false}) {
		apps::Pacing pacing;
		if (!scene) {
			pacing.move = pacing.moveNoScene;
		}
		apps::BattleScreen s = apps::openBattle(start, d, text(), pacing);
		s.beats.clear();
		apps::playTurn(s, turn, after, std::nullopt, d, text(), pacing);
		std::vector<Beat> beats(s.beats.begin(), s.beats.end());
		// The move's line, its sound, the drain and its wait: then the user's berry.
		const std::size_t first = 4;
		const std::size_t each = scene ? 10 : 3;
		PT_CHECK(beats.size() == first + 2 * each);
		if (beats.size() != first + 2 * each) {
			continue;
		}
		if (scene) {
			PT_CHECK(beats[first].kind == Beat::Kind::Wait && beats[first].frames == 11);
			PT_CHECK(beats[first + 1].kind == Beat::Kind::Sound && beats[first + 1].number == 2026);
			PT_CHECK(beats[first + 5].number == 1807 && beats[first + 6].frames == 79);
		}
		const Beat &fill = beats[first + each - 3], &said = beats[first + each - 1];
		PT_CHECK(fill.kind == Beat::Kind::Drain && fill.side == 0 && fill.hp == 16);
		PT_CHECK(beats[first + each - 2].frames == 6);
		PT_CHECK(said.entry == 899 && said.side == 0 && said.item == 158 && said.frames == said.out + 30);
		// Then the target's, the hit having left it at 6: the wild one's line.
		const Beat &foeFill = beats[first + 2 * each - 3], &foeSaid = beats[first + 2 * each - 1];
		PT_CHECK(foeFill.side == 1 && foeFill.hp == 14 && foeSaid.entry == 900 && foeSaid.item == 155);
	}
	// Not eaten: above half, or the item still held after the turn.
	apps::Pacing pacing;
	auto kept = after;
	kept.battlers[0].item = 158;
	kept.battlers[0].hp = 11;
	kept.battlers[1].hp = 6;
	apps::BattleScreen k = apps::openBattle(start, d, text(), pacing);
	k.beats.clear();
	sim::battle::Turn none = turn;
	none.berried = {5, 0, 0, 0};
	apps::playTurn(k, none, kept, std::nullopt, d, text(), pacing);
	PT_CHECK(k.beats.size() == 4);
	apps::BattleScreen e = apps::openBattle(start, d, text(), pacing);
	e.beats.clear();
	sim::battle::Turn idle;
	idle.berried = {0, 9, 0, 0};
	auto full = after;
	full.battlers[0].hp = 11;
	full.battlers[1].hp = 15;
	apps::playTurn(e, idle, full, std::nullopt, d, text(), pacing);
	PT_CHECK(e.beats.size() == 10 && e.beats[7].hp == 15 && e.beats[9].entry == 900);
}

// A move that calls another (battle-view.md): the caller's line and animation, once, and then the called move's.
void callers() {
	using Kind = Beat::Kind;
	constexpr std::uint16_t kMetronome = 118, kCalled = 33, kUses = 3;
	const auto d = data();
	apps::MoveSounds sounds;
	for (auto &row : sounds) {
		row.resize(kMetronome + 1);
	}
	const auto told = [&](std::uint8_t user, std::uint16_t caller, int actions, const apps::Pacing &pacing) {
		apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), d, text(), pacing);
		s.beats.clear();
		sim::battle::Turn turn;
		for (int n = 0; n < actions; ++n) {
			turn.actions.push_back({.battler = user, .target = static_cast<std::uint8_t>(user ^ 1), .move = kCalled, .calledBy = caller, .hit = true, .damage = 1});
		}
		apps::playTurn(s, turn, battle(sim::battle::Kind::Wild), std::nullopt, d, text(), pacing, &sounds);
		std::vector<std::pair<Kind, std::uint32_t>> out;
		for (const Beat &b : s.beats) {
			if (b.kind == Kind::Pictures || b.kind == Kind::PicturesEnd || (b.kind == Kind::Line && b.entry / kUses == kMetronome) ||
				(b.kind == Kind::Line && b.entry / kUses == kCalled)) {
				out.emplace_back(b.kind, b.kind == Kind::Line ? b.entry / kUses : b.number);
			}
		}
		return out;
	};
	using Seen = std::vector<std::pair<Kind, std::uint32_t>>;
	const Seen called{{Kind::Line, kCalled}, {Kind::Pictures, kCalled}, {Kind::PicturesEnd, 0}};
	Seen both{{Kind::Line, kMetronome}, {Kind::Pictures, kMetronome}, {Kind::PicturesEnd, 0}};
	both.insert(both.end(), called.begin(), called.end());
	for (const std::uint8_t user : {std::uint8_t{0}, std::uint8_t{1}}) {
		PT_CHECK(told(user, 0, 1, {}) == called && told(user, kMetronome, 1, {}) == both);
		PT_CHECK(std::ranges::count(told(user, kMetronome, 2, {}), std::pair{Kind::Line, std::uint32_t{kMetronome}}) == 1);
		apps::Pacing off;
		off.move = off.moveNoScene;
		PT_CHECK(told(user, kMetronome, 1, off) == (Seen{{Kind::Line, kMetronome}, {Kind::Line, kCalled}}));
	}
}

void throwing() {
	// Two shakes and out: the game's frames from the throw's sound (battle-view.md, Catching).
	const Thrown two = playThrown({.ball = 4, .shakes = 2, .caught = false});
	const std::vector<std::pair<std::uint32_t, std::uint16_t>> twoSounds{
		{0, 0x70A}, {39, 0x708}, {186, 0x5E6}, {200, 0x5E6}, {212, 0x5E7}, {220, 0x5E8}, {224, 0x5E9},
		{272, 0x5FE}, {342, 0x5FE}, {425, 0x706}};
	PT_CHECK(two.sounds == twoSounds);
	PT_CHECK(two.hidden == 105u && two.shown == 427u);
	PT_CHECK(two.lines.size() >= 3 && two.lines[0] == 857 && two.lines[1] == 865 && two.lines[2] == 3 * 45 + 1);
	const Thrown none = playThrown({.ball = 4, .shakes = 0, .caught = false});
	PT_CHECK(none.sounds.size() == 8 && none.sounds.back() == Heard(285, 0x706));
	PT_CHECK(none.lines.size() >= 2 && none.lines[1] == 863);
	// One that breaks out cries 18 frames later, and after its species' delay.
	PT_CHECK(none.cried == 285u + 18);
	apps::Pacing slow;
	slow.cryDelays.assign(battle(sim::battle::Kind::Wild).battlers[1].species + 1u, {.front = 60, .back = 0});
	const Thrown late = playThrown({.ball = 4, .shakes = 0, .caught = false}, slow);
	PT_CHECK(late.cried == 285u + 18 + 119 && late.lines.size() >= 2 && late.lines[1] == 863);
	// The line waits for its animation, too.
	const auto breaks = [&](std::uint16_t moves) {
		slow.cryDelays.back() = {.moves = moves};
		return playThrown({.ball = 4, .shakes = 0, .caught = false}, slow).broke;
	};
	PT_CHECK(breaks(50) == 285u + 72 && breaks(60) == 285u + 21 + 60 && breaks(150) == 285u + 21 + 150);
	// A catch: three shakes whatever the draws, the click, the catch's line; the foe stays in the ball.
	const Thrown caught = playThrown({.ball = 1, .shakes = 0, .caught = true});
	PT_CHECK(caught.sounds.size() == 11 && caught.sounds[9] == Heard(408, 0x5FE) &&
			 caught.sounds[10] == Heard(472, 0x709));  // a Master Ball's come 4 frames sooner
	PT_CHECK(caught.hidden == 105u && !caught.shown);
	PT_CHECK(caught.lines == (std::vector<std::uint16_t>{857, 867}));
}

// A fighter that can't be switched out: the line in place of the turn, until a press; one that may leave goes.
void staysIn() {
	const apps::Pacing pacing;
	apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), data(), text(), pacing);
	(void)runBeats(s, pacing);
	s.party.assign(2, s.shown.battlers[0]);
	s.menu = apps::BattleMenu::Members;
	s.member = 1;
	const auto key = [&](Action a) { return apps::stepBattleScreen(s, press({a}), pacing); };
	s.shown.battlers[0].condition = sim::battle::kHeld;
	PT_CHECK(!key(Action::Confirm) && s.stays && s.menu == apps::BattleMenu::Members);
	PT_CHECK(!apps::stepBattleScreen(s, {}, pacing) && s.stays && !key(Action::Cancel) && !s.stays);
	PT_CHECK(s.menu == apps::BattleMenu::Members && s.member == 1);
	s.shown.battlers[0].condition = 0;
	const auto left = key(Action::Confirm);
	PT_CHECK(left && left->kind == sim::wild::Choice::Kind::Switch && left->member == 1 && !s.stays);

	// Run, barred the same way: a line and the menu again. Beside a trapping ability the line names its holder and it.
	const auto runs = [&] {
		(void)runBeats(s, pacing);
		s.command = 3;
		const auto choice = key(Action::Confirm);
		return std::pair{choice.has_value(), s.beats.empty() ? apps::Beat{} : s.beats.front()};
	};
	s.menu = apps::BattleMenu::None;
	s.shown.battlers[0].condition = sim::battle::kHeld;
	auto [chosen, said] = runs();
	PT_CHECK(!chosen && said.entry == 794 && said.ability == 0);
	s.shown.battlers[0].condition = 0;
	s.shown.battlers[1].ability = std::to_underlying(sim::battle::Ability::ShadowTag);
	std::tie(chosen, said) = runs();
	PT_CHECK(!chosen && said.entry == 40 && said.side == 1 && said.ability == s.shown.battlers[1].ability);
	s.shown.battlers[1].ability = 0;
	PT_CHECK(runs().first);
}

// Baton Pass (battle-moves.md, Baton Pass): with a member able to come in, the move opens the members, and the one
// picked is the move's passTo; B goes back to the moves. With none able, the move is chosen at once.
void batonPassPicks() {
	const apps::Pacing pacing;
	const auto start = battle(sim::battle::Kind::Trainer);
	apps::BattleScreen s = apps::openBattle(start, data(), text(), pacing);
	(void)runBeats(s, pacing);
	s.party = {start.battlers[0], start.battlers[0], start.battlers[0]};
	s.party[1].hp = 0;
	s.sendsBack[1] = true;
	s.shown.battlers[0].moves[1] = 226;
	s.shown.battlers[0].pp[1] = 5;
	const auto pick = [&](std::initializer_list<Action> keys) { return apps::stepBattleScreen(s, press(keys), pacing); };
	s.menu = apps::BattleMenu::Moves;
	s.move = 1;
	PT_CHECK(!pick({Action::Confirm}) && s.menu == apps::BattleMenu::Members && s.passing == 1 && s.member == 0);
	PT_CHECK(!pick({Action::Cancel}) && s.menu == apps::BattleMenu::Moves && !s.passing);
	(void)pick({Action::Confirm});
	(void)pick({Action::Down});
	const auto passed = pick({Action::Confirm});
	PT_CHECK(passed && passed->kind == sim::wild::Choice::Kind::Move && passed->slot == 1 && passed->passTo == 2 &&
			 s.menu == apps::BattleMenu::None && !s.passing);
	// No one to pass to: the move at once, and it fails in the battle.
	s.party[2].hp = 0;
	s.menu = apps::BattleMenu::Moves;
	const auto alone = pick({Action::Confirm});
	PT_CHECK(alone && alone->kind == sim::wild::Choice::Kind::Move && alone->slot == 1 && !alone->passTo);
	// fighterLooks marks the move by its effect.
	auto d = data();
	sim::battle::Battler passer = start.battlers[0];
	passer.moves[3] = 1;
	if (d.moves.size() > 1) {
		d.moves[1].effect = static_cast<std::uint16_t>(sim::battle::Effect::BatonPass);
	}
	const apps::FighterLooks looks = apps::fighterLooks(passer, d, false);
	PT_CHECK(looks.sendsBack[3] && !looks.sendsBack[0]);
	// U-turn and Healing Wish too (battle-moves.md, U-turn; battle-moves-4.md, Healing Wish).
	for (const auto effect : {sim::battle::Effect::UTurn, sim::battle::Effect::HealingWish}) {
		if (d.moves.size() > 1) {
			d.moves[1].effect = static_cast<std::uint16_t>(effect);
		}
		PT_CHECK(apps::fighterLooks(passer, d, false).sendsBack[3]);
	}
}

// The members' menu, a switch's beats and the fighter drawn after it; and the menu that stays after a faint.
void switching() {
	staysIn();
	const apps::Pacing pacing;
	const auto d = data();
	const auto start = battle(sim::battle::Kind::Wild);
	apps::BattleScreen s = apps::openBattle(start, d, text(), pacing);
	(void)runBeats(s, pacing);
	s.party = {start.battlers[0], start.battlers[0], start.battlers[1]};
	s.party[1].hp = 0;
	s.party[2].hp = 9;
	s.command = 2;
	(void)apps::stepBattleScreen(s, press({Action::Confirm}), pacing);
	PT_CHECK(s.menu == apps::BattleMenu::Members && s.member == 0);
	PT_CHECK(!apps::stepBattleScreen(s, press({Action::Confirm}), pacing));  // the member already out
	(void)apps::stepBattleScreen(s, press({Action::Right}), pacing);
	PT_CHECK(s.member == 1 && !apps::stepBattleScreen(s, press({Action::Confirm}), pacing));  // fainted
	(void)apps::stepBattleScreen(s, press({Action::Down}), pacing);
	PT_CHECK(s.member == 1);  // no member 3
	(void)apps::stepBattleScreen(s, press({Action::Left}), pacing);
	(void)apps::stepBattleScreen(s, press({Action::Down}), pacing);
	auto sw = apps::stepBattleScreen(s, press({Action::Confirm}), pacing);
	PT_CHECK(sw && sw->kind == sim::wild::Choice::Kind::Switch && sw->member == 2 && s.menu == apps::BattleMenu::None);

	apps::playSwitch(s, 2, apps::fighterLooks(s.party[2], d, true), text(), pacing);
	sim::battle::Turn turn;
	turn.actions = {{.battler = 1, .slot = 0, .target = 0, .move = 33, .hit = true, .damage = 4}};
	auto after = start;
	after.battlers[0] = s.party[2];
	after.battlers[0].hp = 5;
	apps::playTurn(s, turn, after, std::nullopt, d, text(), pacing);
	PT_CHECK(s.beats.size() >= 9 && s.beats[1].entry == 984 && s.beats[1].frames == s.own.backLetters + apps::kBackToOutLine &&
			 s.beats[3].kind == Beat::Kind::SendIn && s.beats[4].entry == 979 &&
			 s.beats[4].frames == s.own.outLetters + apps::kOutLettersToTurn && s.beats[7].kind == Beat::Kind::Sound &&
			 s.beats[8].kind == Beat::Kind::Drain && s.beats[8].side == 0 && s.beats[8].hp == 5);
	PT_CHECK(s.shown.battlers[0].species == 387 && s.coming && s.coming->hp == 9);
	while (!s.beats.empty() && s.coming) {
		(void)apps::stepBattleScreen(s, {}, pacing);
	}
	PT_CHECK(s.shown.battlers[0].species == 396 && s.shown.battlers[0].hp == 9 && !s.coming && s.traded &&
			 s.female[0] == true && s.maxPp[1] == 40);
	(void)runBeats(s, pacing);
	PT_CHECK(s.menu == apps::BattleMenu::Commands && s.shown.battlers[0].hp == 5);

	// After a faint: the members, with no way back; the member comes out with no call back.
	s.menu = apps::BattleMenu::None;
	s.mustSwitch = true;
	s.fighting = 2;
	(void)runBeats(s, pacing);
	PT_CHECK(s.menu == apps::BattleMenu::Members && s.member == 2);
	(void)apps::stepBattleScreen(s, press({Action::Cancel}), pacing);
	PT_CHECK(s.menu == apps::BattleMenu::Members);
	s.party[0].hp = 3;
	apps::playSwitch(s, 0, apps::fighterLooks(s.party[0], d, false), text(), pacing);
	PT_CHECK(!s.mustSwitch && s.beats.size() == 4 && s.beats[1].kind == Beat::Kind::SendIn && s.beats[2].entry == 979);

	// A trainer's battle: Pokémon opens the members too.
	apps::BattleScreen t = apps::openBattle(battle(sim::battle::Kind::Trainer), d, text(), pacing);
	(void)runBeats(t, pacing);
	t.command = 2;
	(void)apps::stepBattleScreen(t, press({Action::Confirm}), pacing);
	PT_CHECK(t.menu == apps::BattleMenu::Members && !t.notice);
}

// SHIFT's question (battle-view.md, Battle style): after the beats, the foe hidden; Keep battling answers none;
// Switch Pokémon opens the members, Cancel goes back, and a member standing and not out is the answer.
void question() {
	const apps::Pacing pacing;
	sim::battle::Data d = data();
	d.trainers.resize(3);
	d.trainers[2].trainerClass = 1;
	apps::BattleText words = text();
	words.battle.resize(1300);
	words.trainerClasses.resize(2);
	words.trainerNames.resize(3);
	for (const bool keep : {true, false}) {
		apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Trainer), d, words, pacing);
		(void)runBeats(s, pacing);
		s.menu = apps::BattleMenu::None;
		s.party = {s.shown.battlers[0], s.shown.battlers[0], s.shown.battlers[0]};
		s.party[1].hp = 0;
		apps::askSwitch(s, 2, d, words, pacing);
		PT_CHECK(s.asking && s.beats.size() == 2 && s.beats[1].entry == 835);
		(void)runBeats(s, pacing);
		PT_CHECK(s.menu == apps::BattleMenu::Question && s.answerCursor == 0 && s.nextFoe && s.nextFoe->empty && !s.answered);
		if (keep) {
			(void)apps::stepBattleScreen(s, press({Action::Down}), pacing);
			(void)apps::stepBattleScreen(s, press({Action::Confirm}), pacing);
			PT_CHECK(s.answered && !*s.answered && s.menu == apps::BattleMenu::None);
			continue;
		}
		(void)apps::stepBattleScreen(s, press({Action::Confirm}), pacing);
		PT_CHECK(s.menu == apps::BattleMenu::Members && s.member == 0);
		(void)apps::stepBattleScreen(s, press({Action::Cancel}), pacing);
		PT_CHECK(s.menu == apps::BattleMenu::Question);
		(void)apps::stepBattleScreen(s, press({Action::Confirm}), pacing);
		PT_CHECK(!apps::stepBattleScreen(s, press({Action::Confirm}), pacing) && !s.answered);  // out
		(void)apps::stepBattleScreen(s, press({Action::Right}), pacing);
		PT_CHECK(!apps::stepBattleScreen(s, press({Action::Confirm}), pacing) && !s.answered);  // fainted
		(void)apps::stepBattleScreen(s, press({Action::Left}), pacing);
		(void)apps::stepBattleScreen(s, press({Action::Down}), pacing);
		PT_CHECK(!apps::stepBattleScreen(s, press({Action::Confirm}), pacing));
		PT_CHECK(s.answered && *s.answered == 2 && s.menu == apps::BattleMenu::None);
	}
}

}  // namespace pt::battle_screen_test
