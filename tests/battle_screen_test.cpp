// The battle screen in play (docs/design/battle-view.md, Playing): the opening, the menu's choices, a turn's beats and
// the HP drain's pace, on synthetic data; with PT_ROM, the banks it reads, and a wild battle from Route 201's grass
// played start to end through the menu, and one where the lead faints and the next member is sent in.

#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <string>

#include "apps/battle_screen.h"
#include "rom_fixture.h"
#include "sim/options.h"

using namespace pt;
using test::failures;

namespace {

using apps::Beat;
using input::Action;

input::Actions press(std::initializer_list<Action> actions) {
	input::Actions out;
	for (const Action a : actions) {
		out.set(static_cast<std::size_t>(a));
	}
	return out;
}

apps::BattleText text() {
	apps::BattleText t;
	t.battle.resize(1000);
	t.moveUse.resize(1500);
	t.species.resize(494);
	return t;
}

sim::battle::Data data() {
	sim::battle::Data d;
	d.moves.resize(500);
	d.moves[33] = {.kind = 0, .power = 35, .type = 0, .accuracy = 95, .pp = 35};
	d.moves[45] = {.kind = 2, .power = 0, .type = 0, .accuracy = 100, .pp = 40};
	d.moves[75] = {.kind = 0, .power = 55, .type = 12, .accuracy = 95, .pp = 25};
	d.types.rows = {{12, 11, 20}, {12, 12, 5}};  // grass against water, against grass
	d.types.split = 2;
	d.species.resize(494);
	d.species[387].genderRatio = 31;
	d.species[396].genderRatio = 127;
	return d;
}

sim::battle::BattleState battle(sim::battle::Kind kind) {
	sim::battle::BattleState s;
	s.kind = kind;
	s.battlers[0] = {.species = 387, .types = {12, 12}, .level = 6, .hp = 23, .maxHp = 23, .moves = {33, 45, 0, 0}, .pp = {35, 0, 0, 0}};
	s.battlers[1] = {.species = 396, .types = {0, 2}, .level = 3, .hp = 15, .maxHp = 15, .moves = {33, 45, 0, 0}, .pp = {35, 40, 0, 0}};
	s.battlers[0].personality = 0x80;
	s.battlers[1].personality = 0x10;
	return s;
}

// Steps until the menu shows or the screen is done; returns the frames taken.
std::uint32_t runBeats(apps::BattleScreen &screen, const apps::Pacing &pacing) {
	std::uint32_t frames = 0;
	while (screen.menu == apps::BattleMenu::None && !screen.done && frames < 100000) {
		(void)apps::stepBattleScreen(screen, {}, pacing);
		++frames;
	}
	return frames;
}

void opening() {
	const apps::Pacing pacing;
	apps::BattleScreen wild = apps::openBattle(battle(sim::battle::Kind::Wild), data(), text(), pacing);
	// The foe's cry with its line, the fighter's after "Go!" (play-audio.md, Cries).
	using Kind = apps::Beat::Kind;
	PT_CHECK(wild.beats.size() == 5 && wild.beats[0].kind == Kind::Cry && wild.beats[0].number == 396 &&
			 wild.beats[0].entry == apps::kCryPlain && wild.beats[1].entry == 965 && wild.beats[1].side == 1 &&
			 wild.beats[2].entry == 979 && wild.beats[2].side == 0 && wild.beats[3].kind == Kind::Cry &&
			 wild.beats[3].number == 387 && wild.beats[4].frames == pacing.sendOut);
	PT_CHECK(wild.moveTypes[0] == 0 && wild.maxPp[0] == 35 && wild.maxPp[1] == 40);
	PT_CHECK(wild.female[0] == false && wild.female[1] == true);  // 0x80 is above 31; 0x10 below 127
	(void)apps::stepBattleScreen(wild, {}, pacing);
	PT_CHECK(wild.line && wild.line->entry == 965);
	PT_CHECK((wild.cries == std::vector<apps::Cry>{{396, apps::kCryPlain, apps::kCryPanFoe}}));
	PT_CHECK(runBeats(wild, pacing) == 2 * pacing.hold + pacing.sendOut && wild.menu == apps::BattleMenu::Commands);
	apps::BattleScreen trainer = apps::openBattle(battle(sim::battle::Kind::Trainer), data(), text(), pacing);
	PT_CHECK(trainer.beats.size() == 4 && trainer.beats[1].entry == 979);
	// At half its HP or less a Pokémon appears with the weak cry.
	auto weak = battle(sim::battle::Kind::Wild);
	weak.battlers[1].hp = 7;
	PT_CHECK(apps::openBattle(weak, data(), text(), pacing).beats[0].entry == apps::kCryWeak);
	weak.battlers[1].hp = 8;
	PT_CHECK(apps::openBattle(weak, data(), text(), pacing).beats[0].entry == apps::kCryPlain);
}

// A move's line split where its animation's sounds come, from its letters being out and 10 frames on; a cry is the
// attacker's, and a cry wait stands for 28 frames; with the scene OFF the line is whole and silent.
void moveSounds() {
	using Sound = formats::move_animation::Sound;
	using SK = formats::move_animation::SoundKind;
	using Kind = apps::Beat::Kind;
	apps::MoveSounds sounds;
	sounds[0].resize(34);
	sounds[0][33] = {Sound{0, SK::Sequence, 1833, 0, 117, 0}, Sound{6, SK::Cry, 0, 9, 117, 100}, Sound{6, SK::CryWait},
					 Sound{6, SK::Sequence, 1790}};
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .move = 33, .hit = false}};
	const apps::Pacing pacing;
	apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), data(), text(), pacing);
	s.beats.clear();
	apps::playTurn(s, turn, battle(sim::battle::Kind::Wild), std::nullopt, data(), text(), pacing, &sounds);
	const std::vector<apps::Beat> b(s.beats.begin(), s.beats.end());
	PT_CHECK(b.size() >= 8);
	if (b.size() < 8) {
		return;
	}
	const std::uint32_t lead = b[0].frames, total = lead + b[2].frames + b[4].frames + b[6].frames;
	PT_CHECK(b[0].kind == Kind::Line && b[0].out == lead && b[1].kind == Kind::Sound && b[1].number == 1833 && b[1].pan == 117);
	PT_CHECK(b[2].kind == Kind::Wait && b[2].frames == 6 && b[3].kind == Kind::Cry && b[3].number == 387 && b[3].entry == 9);
	PT_CHECK(b[4].kind == Kind::Wait && b[4].frames == 28 && b[5].kind == Kind::Sound && b[5].number == 1790);
	PT_CHECK(b[6].kind == Kind::Wait && total == lead - 10 + pacing.move && b[7].entry == 12);  // then the miss
	apps::Pacing off;
	off.move = off.moveNoScene;
	apps::BattleScreen quiet = apps::openBattle(battle(sim::battle::Kind::Wild), data(), text(), off);
	quiet.beats.clear();
	apps::playTurn(quiet, turn, battle(sim::battle::Kind::Wild), std::nullopt, data(), text(), off, &sounds);
	PT_CHECK(quiet.beats.size() == 2 && quiet.beats[0].frames == quiet.beats[0].out);
}

void menu() {
	const apps::Pacing pacing;
	apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), data(), text(), pacing);
	(void)runBeats(s, pacing);
	PT_CHECK(!apps::stepBattleScreen(s, press({Action::Right}), pacing) && s.command == 1);
	PT_CHECK(!apps::stepBattleScreen(s, press({Action::Confirm}), pacing) && s.menu == apps::BattleMenu::Pockets);
	PT_CHECK(!apps::stepBattleScreen(s, press({Action::Down}), pacing) && s.command == 1);  // BattlePlay has the keys
	s.menu = apps::BattleMenu::Commands;
	PT_CHECK(!apps::stepBattleScreen(s, press({Action::Down}), pacing) && s.command == 3 && !s.notice);
	auto run = apps::stepBattleScreen(s, press({Action::Confirm}), pacing);
	PT_CHECK(run && run->kind == sim::wild::Choice::Kind::Run && s.menu == apps::BattleMenu::None);

	apps::BattleScreen t = apps::openBattle(battle(sim::battle::Kind::Trainer), data(), text(), pacing);
	(void)runBeats(t, pacing);
	t.command = 3;
	PT_CHECK(!apps::stepBattleScreen(t, press({Action::Confirm}), pacing) && t.beats.size() == 1 && t.beats[0].entry == 793);

	apps::BattleScreen f = apps::openBattle(battle(sim::battle::Kind::Wild), data(), text(), pacing);
	(void)runBeats(f, pacing);
	(void)apps::stepBattleScreen(f, press({Action::Confirm}), pacing);
	PT_CHECK(f.menu == apps::BattleMenu::Moves);
	(void)apps::stepBattleScreen(f, press({Action::Right}), pacing);
	PT_CHECK(f.move == 1 && !apps::stepBattleScreen(f, press({Action::Confirm}), pacing));  // no PP left
	(void)apps::stepBattleScreen(f, press({Action::Down}), pacing);
	PT_CHECK(f.move == 3 && !apps::stepBattleScreen(f, press({Action::Confirm}), pacing));  // no move
	(void)apps::stepBattleScreen(f, press({Action::Cancel}), pacing);
	PT_CHECK(f.menu == apps::BattleMenu::Commands);
	(void)apps::stepBattleScreen(f, press({Action::Confirm}), pacing);
	f.move = 0;
	auto tackle = apps::stepBattleScreen(f, press({Action::Confirm}), pacing);
	PT_CHECK(tackle && tackle->kind == sim::wild::Choice::Kind::Move && tackle->slot == 0);
}

void turn() {
	const apps::Pacing pacing;
	const auto d = data();
	apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), d, text(), pacing);
	(void)runBeats(s, pacing);
	s.menu = apps::BattleMenu::None;
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .slot = 0, .move = 33, .critical = true, .hit = true, .damage = 6},
					{.battler = 1, .slot = 1, .move = 45, .hit = false}};
	auto after = battle(sim::battle::Kind::Wild);
	after.battlers[1].hp = 9;
	after.battlers[0].pp[0] = 34;
	apps::playTurn(s, turn, after, std::nullopt, d, text(), pacing);
	const std::vector<Beat> beats(s.beats.begin(), s.beats.end());
	PT_CHECK(beats.size() == 7);
	if (beats.size() == 7) {
		PT_CHECK(beats[0].kind == Beat::Kind::Line && beats[0].bank == 0 && beats[0].entry == 99 && beats[0].frames == pacing.move);
		// The hit's sound by its effectiveness: Tackle on a Normal and Flying foe, 1790.
		PT_CHECK(beats[1].kind == Beat::Kind::Sound && beats[1].number == 1790 && beats[1].pan == apps::kCryPanFoe);
		PT_CHECK(beats[2].kind == Beat::Kind::Drain && beats[2].side == 1 && beats[2].hp == 9);
		PT_CHECK(beats[3].kind == Beat::Kind::Wait && beats[4].entry == 774);
		PT_CHECK(beats[5].entry == 3 * 45 + 1 && beats[6].entry == 13);  // the wild one's move, its miss
	}
	PT_CHECK(s.shown.battlers[1].hp == 15 && s.shown.battlers[0].pp[0] == 34);  // HP waits for the drain
	// The drain: 15 HP, fewer than 48, so one bar pixel (15 x 256 / 48 = 80) every 2 frames: 20 steps to 9 HP.
	for (std::uint32_t k = 0; k < pacing.move; ++k) {
		(void)apps::stepBattleScreen(s, {}, pacing);
	}
	std::uint32_t frames = 0;
	while (!s.beats.empty() && (s.beats.front().kind == Beat::Kind::Drain || s.beats.front().kind == Beat::Kind::Sound)) {
		(void)apps::stepBattleScreen(s, {}, pacing);
		++frames;
	}
	PT_CHECK(frames == 40 && s.drainHp[1] == 9 * 256 && s.shown.battlers[1].hp == 9);
	(void)runBeats(s, pacing);
	PT_CHECK(s.menu == apps::BattleMenu::Commands);

	// Grass against water: super effective; a faint ends the turn's beats; then the battle is over.
	auto water = battle(sim::battle::Kind::Wild);
	water.battlers[1].types = {11, 11};
	apps::BattleScreen w = apps::openBattle(water, d, text(), pacing);
	w.beats.clear();
	sim::battle::Turn last;
	last.actions = {{.battler = 0, .move = 75, .hit = true, .damage = 40}, {.battler = 1, .move = 33, .hit = true, .damage = 3}};
	apps::playTurn(w, last, std::nullopt, sim::wild::Outcome::Won, d, text(), pacing);
	const std::vector<Beat> end(w.beats.begin(), w.beats.end());
	// The fainting foe's cry in mode 5, before the faint's wait.
	PT_CHECK(end.size() == 8 && end[1].number == 1788 && end[2].hp == 0 && end[4].entry == 780 &&
			 end[5].kind == Beat::Kind::Cry && end[5].entry == apps::kCryFaint && end[5].side == 1 &&
			 end[6].kind == Beat::Kind::Wait && end[6].frames == pacing.faint && end[7].entry == 31 && w.ending);
	(void)runBeats(w, pacing);
	PT_CHECK(w.done);

	// Fast: the bar moves in the clock's time whatever the steps, and ends in a step once the time is out.
	apps::BattleScreen q = apps::openBattle(battle(sim::battle::Kind::Wild), d, text(), pacing);
	q.beats = {{Beat::Kind::Drain, 0, 0, 1, 3, 0}};
	apps::DrainClock fast{.mode = apps::HpDrain::Fast, .fastNs = 1000, .now = 5000};
	(void)apps::stepBattleScreen(q, {}, pacing, fast);
	PT_CHECK(q.drainHp[1] == 15 * 256 && q.beats.size() == 1);
	fast.now = 5500;
	apps::showDrain(q, fast);
	PT_CHECK(q.drainHp[1] == 9 * 256 && q.beats.size() == 1 && q.shown.battlers[1].hp == 15);
	fast.now = 6000;
	(void)apps::stepBattleScreen(q, {}, pacing, fast);
	PT_CHECK(q.beats.empty() && q.drainHp[1] == 3 * 256 && q.shown.battlers[1].hp == 3);

	// A win's experience: its line with the amount, the bar to the level's end, the level and its line, then the rest.
	sim::battle::Data g = d;
	g.species[387].growthRate = 0;
	g.growth.resize(1);
	for (std::size_t level = 0; level <= 100; ++level) {
		g.growth[0][level] = static_cast<std::uint32_t>(level * level * 10);
	}
	auto grower = battle(sim::battle::Kind::Wild);
	grower.battlers[0].experience = 400;  // level 6 starts at 360, 7 at 490
	apps::BattleScreen x = apps::openBattle(grower, g, text(), pacing);
	x.beats.clear();
	sim::battle::Turn won;
	won.gain = sim::battle::Gain{.experience = 100, .levels = 1, .learnt = {}};
	apps::playTurn(x, won, std::nullopt, sim::wild::Outcome::Won, g, text(), pacing);
	const std::vector<Beat> gains(x.beats.begin(), x.beats.end());
	PT_CHECK(gains.size() == 5 && gains[0].entry == 1 && gains[0].number == 100 && gains[1].kind == Beat::Kind::Exp &&
			 gains[1].number == 490 && gains[2].kind == Beat::Kind::Level && gains[3].entry == 3 && gains[3].number == 7 &&
			 gains[4].kind == Beat::Kind::Exp && gains[4].number == 500);
	(void)runBeats(x, pacing);
	PT_CHECK(x.done && x.exp == 500 && x.shown.battlers[0].level == 7);
	apps::BattleScreen y = apps::openBattle(grower, g, text(), pacing);
	y.beats.clear();
	y.traded = true;
	apps::playTurn(y, won, std::nullopt, sim::wild::Outcome::Won, g, text(), pacing);
	PT_CHECK(!y.beats.empty() && y.beats.front().entry == 2);

	// A line's hold is cut by Confirm once its letters are out; the move's line is not.
	apps::BattleScreen c = apps::openBattle(battle(sim::battle::Kind::Wild), d, text(), pacing);
	c.beats = {{Beat::Kind::Line, 368, 774, 1, 0, 200, 8}};
	(void)apps::stepBattleScreen(c, press({Action::Confirm}), pacing);
	PT_CHECK(c.beats.size() == 1);
	for (int k = 0; k < 7; ++k) {
		(void)apps::stepBattleScreen(c, {}, pacing);
	}
	(void)apps::stepBattleScreen(c, press({Action::Confirm}), pacing);
	PT_CHECK(c.beats.empty());
	c.beats = {{Beat::Kind::Line, 0, 99, 0, 0, 200, 200}};
	for (int k = 0; k < 10; ++k) {
		(void)apps::stepBattleScreen(c, press({Action::Confirm}), pacing);
	}
	PT_CHECK(c.beats.size() == 1);

	apps::BattleScreen r = apps::openBattle(battle(sim::battle::Kind::Wild), d, text(), pacing);
	r.beats.clear();
	apps::playTurn(r, {}, std::nullopt, sim::wild::Outcome::Ran, d, text(), pacing);
	PT_CHECK(r.beats.size() == 1 && r.beats[0].entry == 781 && r.ending);
}

// A thrown ball's beats: each sound at its frame from the throw's sound, the foe hidden in the ball, then the line.
using Heard = std::pair<std::uint32_t, std::uint16_t>;

struct Thrown {
	std::vector<std::pair<std::uint32_t, std::uint16_t>> sounds;  // frame from the throw's sound, sequence
	std::vector<std::uint16_t> lines;
	std::optional<std::uint32_t> hidden, shown;  // frames from the throw's sound
};

Thrown playThrown(const sim::battle::Turn::Throw &thrown) {
	const apps::Pacing pacing;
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
		if (from && s.foeHidden != hidden) {
			(s.foeHidden ? out.hidden : out.shown) = frame - *from;
		}
		if (s.line && (out.lines.empty() || out.lines.back() != s.line->entry)) {
			out.lines.push_back(s.line->entry);
		}
	}
	return out;
}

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
	apps::playTurn(e, idle, after, std::nullopt, d, text(), pacing);
	PT_CHECK(e.beats.size() == 10 && e.beats[7].hp == 15 && e.beats[9].entry == 900);
}

void throwing() {
	// Two shakes and out: the game's frames from the throw's sound (battle-view.md, Catching).
	const Thrown two = playThrown({.ball = 4, .shakes = 2, .caught = false});
	const std::vector<std::pair<std::uint32_t, std::uint16_t>> twoSounds{
		{0, 0x70A}, {39, 0x708}, {186, 0x5E6}, {200, 0x5E6}, {212, 0x5E7}, {220, 0x5E8}, {224, 0x5E9},
		{272, 0x5FE}, {342, 0x5FE}, {425, 0x706}};
	PT_CHECK(two.sounds == twoSounds);
	PT_CHECK(two.hidden == 62u && two.shown == 425u);
	PT_CHECK(two.lines.size() >= 3 && two.lines[0] == 857 && two.lines[1] == 865 && two.lines[2] == 3 * 45 + 1);
	const Thrown none = playThrown({.ball = 4, .shakes = 0, .caught = false});
	PT_CHECK(none.sounds.size() == 8 && none.sounds.back() == Heard(285, 0x706));
	PT_CHECK(none.lines.size() >= 2 && none.lines[1] == 863);
	// A catch: three shakes whatever the draws, the click, the catch's line; the foe stays in the ball.
	const Thrown caught = playThrown({.ball = 1, .shakes = 0, .caught = true});
	PT_CHECK(caught.sounds.size() == 11 && caught.sounds[9] == Heard(412, 0x5FE) &&
			 caught.sounds[10] == Heard(476, 0x709));
	PT_CHECK(caught.hidden == 62u && !caught.shown);
	PT_CHECK(caught.lines == (std::vector<std::uint16_t>{857, 867}));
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
	// U-turn too (battle-moves.md, U-turn).
	if (d.moves.size() > 1) {
		d.moves[1].effect = static_cast<std::uint16_t>(sim::battle::Effect::UTurn);
	}
	PT_CHECK(apps::fighterLooks(passer, d, false).sendsBack[3]);
}

// The members' menu, a switch's beats and the fighter drawn after it; and the menu that stays after a faint.
void switching() {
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
	turn.actions = {{.battler = 1, .slot = 0, .move = 33, .hit = true, .damage = 4}};
	auto after = start;
	after.battlers[0] = s.party[2];
	after.battlers[0].hp = 5;
	apps::playTurn(s, turn, after, std::nullopt, d, text(), pacing);
	PT_CHECK(s.beats.size() >= 8 && s.beats[0].entry == 985 && s.beats[1].kind == Beat::Kind::SendIn &&
			 s.beats[2].entry == 979 && s.beats[3].kind == Beat::Kind::Cry && s.beats[3].number == 396 &&
			 s.beats[4].frames == pacing.sendOut && s.beats[6].kind == Beat::Kind::Sound &&
			 s.beats[7].kind == Beat::Kind::Drain && s.beats[7].side == 0 && s.beats[7].hp == 5);
	PT_CHECK(s.shown.battlers[0].species == 387 && s.coming && s.coming->hp == 9);
	while (!s.beats.empty() && s.beats.front().kind != Beat::Kind::SendIn) {
		(void)apps::stepBattleScreen(s, {}, pacing);
	}
	(void)apps::stepBattleScreen(s, {}, pacing);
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
	PT_CHECK(!s.mustSwitch && s.beats.size() == 4 && s.beats[0].kind == Beat::Kind::SendIn);

	// A trainer's battle: no switch from the menu.
	apps::BattleScreen t = apps::openBattle(battle(sim::battle::Kind::Trainer), d, text(), pacing);
	(void)runBeats(t, pacing);
	t.command = 2;
	(void)apps::stepBattleScreen(t, press({Action::Confirm}), pacing);
	PT_CHECK(t.menu == apps::BattleMenu::Commands && t.notice);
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
		PT_CHECK(s.menu == apps::BattleMenu::Question && s.answerCursor == 0 && s.foeHidden && !s.answered);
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

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("battle_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto t = apps::readBattleText(tree);
	PT_CHECK(t.has_value());
	if (!t) {
		return;
	}
	PT_CHECK(t->battle.size() > 979 && t->moveUse.size() > 3 * 467 && t->moves.size() > 467 && t->types.size() >= 17);
	sim::battle::Battler turtwig{.species = 387};
	PT_CHECK(apps::battlerName(turtwig, *t) == (std::vector<std::uint16_t>{0x13E, 0x13F, 0x13C, 0x13E, 0x141, 0x133, 0x131}));
	sim::battle::Battler named{.species = 387};
	named.nickname = {0x12B, 0x12C, 0xFFFF};
	PT_CHECK(apps::battlerName(named, *t) == (std::vector<std::uint16_t>{0x12B, 0x12C}));
	auto d = sim::battle::readData(*image);
	PT_CHECK(d.has_value());
	if (d) {
		PT_CHECK(apps::isFemale({.species = 387, .personality = 0x1E}, *d) == true);
		PT_CHECK(apps::isFemale({.species = 387, .personality = 0x1F}, *d) == false);
	}
}

// The scene BattlePlay draws, on a software device: the menu's picture fills the DS's screen pixel for pixel.
bool drawnAsPicture(apps::BattlePlay &play, const render::Device &device) {
	auto renderer = render::Renderer::create(device, render::Settings::accurate());
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return false;
	}
	auto scene = play.scene(*renderer);
	auto drawn = scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
	const bool right = drawn && drawn->extent == render::kDsScreen;
	std::size_t differ = 0;
	for (std::size_t i = 0; right && i < drawn->rgba.size(); i += 4) {
		differ += std::equal(&drawn->rgba[i], &drawn->rgba[i + 3], &play.drawn().rgba[i]) ? 0u : 1u;
	}
	play.forget();
	return right && differ == 0;
}

// The grass step of play_test's grassToBattle, with the same pins: the battle is played by pressing Confirm (Fight,
// then the first move) until the screen lets the field go on. The beats come in the game's order, and Game is left
// with the battle won.
// With `drain` the HP bars' drain; Fast's clock goes on a 60th of a second a frame. Returns Game's state at the end.
std::vector<std::uint8_t> playFromGrass(const rom::Image &image, const fs::Tree &tree, const render::Device &device,
										apps::HpDrain drain) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	const sim::battle::Battler lead{.species = 387, .level = 6, .attack = 14, .defence = 13, .speed = 9, .spAttack = 11,
									.spDefence = 13, .hp = 23, .maxHp = 23, .moves = {33, 110, 0, 0}, .pp = {35, 40, 0, 0}};
	options.party = {lead};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return {};
	}
	apps::Game &g = **made;
	g.pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
	for (int frames = 0; frames < 60 && !play->active(g); ++frames) {
		PT_CHECK(g.step({.dx = 1}));
	}
	play->setDrain(drain, 250'000'000);
	PT_CHECK(play->active(g) && play->step(g, {}) && play->screen());
	if (!play->screen()) {
		return {};
	}
	PT_CHECK(play->screen()->line && play->screen()->line->entry == 965);
	std::vector<std::uint16_t> lines;
	int frames = 0, choices = 0;
	bool drawnOnce = false, drawnRight = false;
	for (; frames < 20000 && play->active(g); ++frames) {
		const auto &screen = *play->screen();
		if (screen.line && (lines.empty() || lines.back() != screen.line->entry)) {
			lines.push_back(screen.line->entry);
		}
		const bool asking = screen.menu != apps::BattleMenu::None;
		if (asking && !drawnOnce) {
			drawnOnce = true;
			drawnRight = drawnAsPicture(*play, device);
		}
		choices += asking && screen.menu == apps::BattleMenu::Moves ? 1 : 0;
		PT_CHECK(play->step(g, asking ? press({Action::Confirm}) : input::Actions{}, static_cast<std::uint64_t>(frames) * 1'000'000'000 / 60));
	}
	PT_CHECK(drawnRight);
	PT_CHECK(!play->active(g) && !play->screen() && g.wild().last == sim::wild::Outcome::Won);
	PT_CHECK(choices >= 1 && g.wild().party[0].pp[0] == 35 - choices);
	PT_CHECK(lines.size() >= 3 && lines[0] == 965 && lines[1] == 979);
	PT_CHECK(lines.back() == 1);  // the experience gained, last
	PT_CHECK(std::ranges::count(lines, std::uint16_t{30}) + std::ranges::count(lines, std::uint16_t{31}) +
				 std::ranges::count(lines, std::uint16_t{32}) == 1);
	std::printf("battle_screen_test: a battle from the grass in %d frames, %d turns, HP drain %s\n", frames, choices,
				drain == apps::HpDrain::Fast ? "fast" : "game");
	return g.save();
}

// The same grass with a lead that cannot hurt the foe and has 1 HP: it faints, the members' menu comes up with no way
// back, the second member is sent in and wins.
void faintThenSwitch(const rom::Image &image, const fs::Tree &tree, const render::Device &device) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	const sim::battle::Battler lead{.species = 387, .level = 6, .attack = 14, .defence = 13, .speed = 9, .spAttack = 11,
									.spDefence = 13, .hp = 1, .maxHp = 23, .moves = {45, 0, 0, 0}, .pp = {40, 0, 0, 0}};
	const sim::battle::Battler second{.species = 390, .level = 30, .attack = 80, .defence = 60, .speed = 70, .spAttack = 60,
									  .spDefence = 60, .hp = 90, .maxHp = 90, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}};
	options.party = {lead, second};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	g.pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
	for (int frames = 0; frames < 60 && !play->active(g); ++frames) {
		PT_CHECK(g.step({.dx = 1}));
	}
	PT_CHECK(play->active(g));
	play->setDrain(apps::HpDrain::Game, 0);
	std::vector<std::uint16_t> lines;
	bool asked = false, drawnRight = false;
	for (int frames = 0; frames < 40000 && play->active(g); ++frames) {
		PT_CHECK(play->step(g, {}).has_value());
		if (!play->screen()) {
			break;
		}
		const auto &screen = *play->screen();
		if (screen.line && (lines.empty() || lines.back() != screen.line->entry)) {
			lines.push_back(screen.line->entry);
		}
		if (screen.menu == apps::BattleMenu::Members && !asked) {
			asked = true;
			drawnRight = drawnAsPicture(*play, device);
			PT_CHECK(screen.mustSwitch && sim::wild::waiting(g.wild()));
			PT_CHECK(play->step(g, press({Action::Cancel})).has_value() && play->screen()->menu == apps::BattleMenu::Members);
			PT_CHECK(play->step(g, press({Action::Right})).has_value());
			PT_CHECK(play->step(g, press({Action::Confirm})).has_value());
		} else if (screen.menu != apps::BattleMenu::None && screen.menu != apps::BattleMenu::Members) {
			PT_CHECK(play->step(g, press({Action::Confirm})).has_value());
		}
	}
	PT_CHECK(asked && drawnRight);
	PT_CHECK(!play->active(g) && g.wild().last == sim::wild::Outcome::Won && g.wild().fighting == 1);
	PT_CHECK(g.wild().party[0].hp == 0 && g.wild().party[1].hp > 0);
	PT_CHECK(std::ranges::count(lines, std::uint16_t{979}) == 2 && std::ranges::count(lines, std::uint16_t{985}) == 0);
	std::printf("battle_screen_test: the lead fainted and the second member won, %zu lines\n", lines.size());
}

// The same grass with a fast lead whose only move is Baton Pass: Fight, the move, the members open, the second member
// is picked and comes in; it keeps fighting with its own moves and wins.
void batonPassBattle(const rom::Image &image, const fs::Tree &tree) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	constexpr std::uint16_t kBatonPass = 226, kTackle = 33;
	const sim::battle::Battler lead{.species = 387, .level = 30, .attack = 14, .defence = 13, .speed = 200, .spAttack = 11,
									.spDefence = 13, .hp = 60, .maxHp = 60, .moves = {kBatonPass, 0, 0, 0}, .pp = {40, 0, 0, 0}};
	const sim::battle::Battler second{.species = 390, .level = 30, .attack = 80, .defence = 60, .speed = 70, .spAttack = 60,
									  .spDefence = 60, .hp = 90, .maxHp = 90, .moves = {kTackle, 0, 0, 0}, .pp = {35, 0, 0, 0}};
	options.party = {lead, second};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	g.pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
	for (int frames = 0; frames < 60 && !play->active(g); ++frames) {
		PT_CHECK(g.step({.dx = 1}));
	}
	PT_CHECK(play->active(g));
	play->setDrain(apps::HpDrain::Game, 0);
	bool picked = false, passed = false;
	for (int frames = 0; frames < 40000 && play->active(g); ++frames) {
		if (!play->screen()) {
			PT_CHECK(play->step(g, {}).has_value());
			continue;
		}
		const auto &screen = *play->screen();
		if (screen.menu == apps::BattleMenu::Members && screen.passing && !picked) {
			picked = true;
			PT_CHECK(play->step(g, press({Action::Right})).has_value());
			PT_CHECK(play->step(g, press({Action::Confirm})).has_value());
		} else if (screen.menu != apps::BattleMenu::None) {
			PT_CHECK(play->step(g, press({Action::Confirm})).has_value());
		} else {
			PT_CHECK(play->step(g, {}).has_value());
		}
		passed = passed || (g.wild().battle && g.wild().fighting == 1);
		if (play->screen() && passed) {
			PT_CHECK(play->screen()->sendsBack[0] == false && play->screen()->maxPp[0] == 35);
		}
	}
	std::printf("battle_screen_test: Baton Pass: picked %d, passed %d, fighting %u, outcome %d\n", picked, passed,
				g.wild().fighting, static_cast<int>(g.wild().last.value_or(sim::wild::Outcome::Ran)));
	PT_CHECK(picked && passed && !play->active(g) && g.wild().last == sim::wild::Outcome::Won && g.wild().fighting == 1);
}

// The same grass with a Master Ball in the bag: Bag, the ball pocket, the ball; the throw plays and the wild Pokémon
// joins the party.
void catchFromGrass(const rom::Image &image, const fs::Tree &tree, const render::Device &device) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	options.party = {{.species = 387, .level = 6, .attack = 14, .defence = 13, .speed = 9, .spAttack = 11, .spDefence = 13,
					  .hp = 23, .maxHp = 23, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}}};
	options.bag[static_cast<std::size_t>(formats::Pocket::balls)] = {{sim::battle::kMasterBall, 2}};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	play->setPlayerName({0x12B, 0x12C});
	g.pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
	for (int frames = 0; frames < 60 && !play->active(g); ++frames) {
		PT_CHECK(g.step({.dx = 1}));
	}
	PT_CHECK(play->active(g));
	const std::uint16_t foe = g.battle() ? g.battle()->battlers[1].species : 0;
	std::vector<std::uint16_t> lines, sounds;
	bool bagDrawn = false;
	std::vector<Action> keys{Action::Right, Action::Confirm, Action::Right, Action::Right, Action::Confirm};
	for (int frames = 0; frames < 20000 && play->active(g); ++frames) {
		const bool asking = play->screen() && play->screen()->menu != apps::BattleMenu::None;
		if (asking && play->pockets() && !bagDrawn) {
			bagDrawn = drawnAsPicture(*play, device);
		}
		const input::Actions pressed = asking && !keys.empty() ? press({keys.front()}) : input::Actions{};
		if (asking && !keys.empty()) {
			keys.erase(keys.begin());
		}
		PT_CHECK(play->step(g, pressed).has_value());
		sounds.insert(sounds.end(), play->sounds().begin(), play->sounds().end());
		if (play->screen() && play->screen()->line &&
			(lines.empty() || lines.back() != play->screen()->line->entry)) {
			lines.push_back(play->screen()->line->entry);
		}
	}
	PT_CHECK(keys.empty() && bagDrawn);
	PT_CHECK(!play->active(g) && g.wild().last == sim::wild::Outcome::Caught);
	PT_CHECK(g.wild().party.size() == 2 && g.wild().party.size() == 2 && g.wild().party[1].species == foe);
	PT_CHECK(lines.size() >= 4 && lines[lines.size() - 2] == 857 && lines.back() == 867);
	PT_CHECK(std::ranges::count(sounds, std::uint16_t{0x5FE}) == 3 && std::ranges::count(sounds, std::uint16_t{0x709}) == 1);
	PT_CHECK(std::ranges::count(sounds, std::uint16_t{0x6CA}) == 2);  // the pocket changes
	const auto &balls = g.wild().bag[static_cast<std::size_t>(formats::Pocket::balls)];
	PT_CHECK(balls.size() == 1 && balls[0].count == 1);
	std::printf("battle_screen_test: caught species %u with a ball from the battle's bag\n", foe);
}

// A script's request for trainer 687's double battle against two Turtwig: the field waits, the screen asks battler 0
// then 2, Fight, Tackle and the first foe the grid offers, and the grid is drawn as its picture. The first Turtwig
// holds Leftovers, and the engine plays no held item: the turn is refused with the reason, nothing changes, and the
// screen asks again.
void doubleFromScript(const rom::Image &image, const fs::Tree &tree, const render::Device &device) {
	constexpr std::uint16_t kLeftovers = 234;
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	const sim::battle::Battler turtwig{.species = 387, .level = 6, .attack = 14, .defence = 13, .speed = 9, .spAttack = 11,
									   .spDefence = 13, .hp = 23, .maxHp = 23, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}};
	sim::battle::Battler holding = turtwig;
	holding.item = kLeftovers;
	options.party = {holding, turtwig};
	options.scripts.battle = script::BattleRequest{.enemy1 = 687};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	g.pin({.battleSeed = 0x310CFF19u});
	PT_CHECK(g.step({}) && g.doubles() && !g.battle() && play->active(g));
	const sim::FieldState still = g.state();
	PT_CHECK(g.step({.dx = 1}) && g.state() == still);  // the field waits
	if (!g.doubles()) {
		return;
	}
	const std::vector<std::uint8_t> before = g.save();
	bool drawnRight = false, askedSecond = false;
	std::string refused;
	for (int frames = 0; frames < 200 && refused.empty(); ++frames) {
		const auto &screen = play->doubleScreen();
		if (screen && screen->menu == apps::BattleMenu::Targets && screen->asking == 0) {
			drawnRight = drawnRight || drawnAsPicture(*play, device);
		}
		askedSecond = askedSecond || (screen && screen->asking == 2);
		const bool menu = screen && screen->menu != apps::BattleMenu::None;
		auto stepped = play->step(g, menu ? press({Action::Confirm}) : input::Actions{});
		refused = stepped ? "" : stepped.error().message;
	}
	PT_CHECK(drawnRight && askedSecond && refused.find("held items are not played") != std::string::npos);
	PT_CHECK(g.save() == before && play->doubleScreen() && play->doubleScreen()->menu == apps::BattleMenu::Commands &&
			 play->doubleScreen()->asking == 0);
	PT_CHECK(!g.replaceDouble(1) && g.save() == before);  // no battler waits for a member
	std::printf("battle_screen_test: trainer 687's double battle in play, the first turn refused: %s\n", refused.c_str());
}

// Command 672's multi battle as Jubilife's script starts it (battle-doubles.md, Multi battles): partner 613 with the
// player against 414 and 415, each with one Pokémon, from a script in play, run to its end with Confirm at each menu:
// the partner is never asked. A strong Turtwig wins: both prizes are paid and the field goes on.
void multiFromScript(const rom::Image &image, const fs::Tree &tree) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	const sim::battle::Battler turtwig{.species = 387, .level = 60, .attack = 200, .defence = 200, .speed = 200,
									   .spAttack = 100, .spDefence = 200, .hp = 300, .maxHp = 300, .moves = {33, 0, 0, 0},
									   .pp = {35, 0, 0, 0}};
	options.party = {turtwig};
	options.scripts.battle = script::BattleRequest{.enemy1 = 414, .partner = 613, .enemy2 = 415};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	g.pin({.battleSeed = 0x310CFF19u});
	play->setDrain(apps::HpDrain::Game, 0);  // the HP bars drain by frames: the loop passes no time
	PT_CHECK(g.step({}) && g.doubles() && g.doubles()->multi && play->active(g));
	const std::uint32_t money = g.wild().money;
	bool askedPartner = false;
	int turns = 0, frames = 0;
	std::string refused;
	for (; frames < 20000 && refused.empty() && play->active(g); ++frames) {
		const auto &screen = play->doubleScreen();
		askedPartner = askedPartner || (screen && screen->menu != apps::BattleMenu::None && screen->asking == 2);
		const bool menu = screen && screen->menu != apps::BattleMenu::None;
		turns += menu && screen->menu == apps::BattleMenu::Targets;
		auto stepped = play->step(g, menu ? press({Action::Confirm}) : input::Actions{});
		refused = stepped ? "" : stepped.error().message;
	}
	PT_CHECK(!askedPartner && turns > 0);
	PT_CHECK(refused.empty() && !play->active(g) && !g.doubles());
	PT_CHECK(g.wild().last == sim::wild::Outcome::Won && g.wild().money > money);
	PT_CHECK(g.step({}).has_value());  // the field goes on
	std::printf("battle_screen_test: the multi battle in play, %d frames, %d menus, money %u to %u%s%s\n", frames,
				turns, money, g.wild().money, refused.empty() ? "" : ", refused: ", refused.c_str());
}

// Trainer 4 (two Pokémon) from a script with the new game's options, SHIFT: after its first faints, the question,
// Switch Pokémon and the second member, which comes in free and wins.
void shiftFromScript(const rom::Image &image, const fs::Tree &tree, const render::Device &device) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	sim::battle::Battler strong{.species = 390, .level = 30, .attack = 80, .defence = 60, .speed = 70, .spAttack = 60,
								.spDefence = 60, .hp = 90, .maxHp = 90, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}};
	options.party = {strong, strong};
	options.party[1].hp = 77;
	options.scripts.options = sim::options::kNewGameWord;
	options.scripts.battle = script::BattleRequest{.enemy1 = 4};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	g.pin({.battleSeed = 0x310CFF19u});
	PT_CHECK(g.step({}) && g.battle() && g.wild().shift && play->active(g));
	play->setDrain(apps::HpDrain::Game, 0);
	bool asked = false, drawnRight = false;
	for (int frames = 0; frames < 40000 && play->active(g); ++frames) {
		const auto &screen = play->screen();
		input::Actions keys;
		if (screen && screen->menu == apps::BattleMenu::Question && !asked) {
			asked = true;
			drawnRight = drawnAsPicture(*play, device);
			PT_CHECK(g.wild().switchOffered && screen->foeHidden);
			keys = press({Action::Confirm});
		} else if (screen && screen->menu == apps::BattleMenu::Members) {
			keys = press({screen->member == 0 ? Action::Right : Action::Confirm});
		} else if (screen && screen->menu != apps::BattleMenu::None) {
			keys = press({Action::Confirm});
		}
		auto stepped = play->step(g, keys);
		if (!stepped) {
			std::printf("battle_screen_test: SHIFT step refused: %s\n", stepped.error().message.c_str());
			PT_CHECK(stepped.has_value());
			break;
		}
	}
	PT_CHECK(asked && drawnRight && !play->active(g) && g.wild().last == sim::wild::Outcome::Won);
	PT_CHECK(g.wild().fighting == 1 && g.wild().party[0].hp == 90);
	std::printf("battle_screen_test: trainer 4 under SHIFT, asked and switched to the second member\n");
}

// The battle scene (battle-view.md, Battle scene): a move's line stays 125 frames after its letters with the scene ON,
// 51 with it OFF, from the options word as the battle begins.
void sceneFromOptions(const rom::Image &image, const fs::Tree &tree) {
	std::array<std::uint32_t, 2> moveFrames{};
	for (const bool off : {false, true}) {
		apps::PlayOptions options;
		options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
		options.zone = 342;
		options.at = std::array<std::int32_t, 2>{115, 854};
		options.facing = sim::Facing::Right;
		const sim::battle::Battler strong{.species = 390, .level = 30, .attack = 80, .defence = 60, .speed = 70,
										  .spAttack = 60, .spDefence = 60, .hp = 90, .maxHp = 90, .moves = {33, 0, 0, 0},
										  .pp = {35, 0, 0, 0}};
		options.party = {strong};
		sim::options::Options chosen = sim::options::fromWord(sim::options::kNewGameWord);
		chosen.values[static_cast<std::size_t>(sim::options::Row::Scene)] = off ? sim::options::kSceneOff : 0;
		options.scripts.options = sim::options::toWord(chosen);
		options.scripts.battle = script::BattleRequest{.enemy1 = 4};
		auto made = apps::Game::create(image, options);
		auto play = apps::BattlePlay::create(image, tree);
		PT_CHECK(made.has_value() && play.has_value());
		if (!made || !play) {
			return;
		}
		apps::Game &g = **made;
		g.pin({.battleSeed = 0x310CFF19u});
		PT_CHECK(g.step({}) && g.battle());
		play->setDrain(apps::HpDrain::Game, 0);
		// The move's line with the waits its animation's sounds split it into.
		std::optional<std::uint32_t> used;
		std::size_t sounds = 0;
		for (int frames = 0; frames < 5000 && !used && play->active(g); ++frames) {
			const auto &screen = play->screen();
			const bool menu = screen && screen->menu != apps::BattleMenu::None;
			PT_CHECK(play->step(g, menu ? press({Action::Confirm}) : input::Actions{}).has_value());
			if (!play->screen()) {
				continue;
			}
			const auto &beats = play->screen()->beats;
			for (auto b = beats.begin(); b != beats.end() && !used; ++b) {
				if (b->kind != Beat::Kind::Line || b->bank != apps::kMoveUseMessages) {
					continue;
				}
				used = b->frames;
				for (++b; b != beats.end() && (b->kind == Beat::Kind::Wait || b->kind == Beat::Kind::Sound ||
											   b->kind == Beat::Kind::Cry);
					 ++b) {
					*used += b->frames;
					sounds += b->kind != Beat::Kind::Wait;
				}
				break;
			}
		}
		PT_CHECK(used.has_value());
		// The scene's animation asks for its sounds (Tackle's 1833); with the scene OFF none.
		PT_CHECK(off ? sounds == 0 : sounds > 0);
		moveFrames[off ? 1 : 0] = used.value_or(0);
	}
	const apps::Pacing pacing;
	PT_CHECK(moveFrames[1] > 0 && moveFrames[0] == moveFrames[1] + pacing.move - pacing.moveNoScene);
}

void playersGame() {
	const char *path = std::getenv("PT_ROM");
	auto image = path != nullptr ? rom::Image::load(path) : std::unexpected(rom::Error{"PT_ROM not set"});
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	PT_CHECK(device.has_value());
	if (image && device) {
		const fs::Tree tree(*image);
		// The drain is drawing only: Game and Fast leave the same game.
		const auto game = playFromGrass(*image, tree, **device, apps::HpDrain::Game);
		const auto fast = playFromGrass(*image, tree, **device, apps::HpDrain::Fast);
		PT_CHECK(!game.empty() && game == fast);
		faintThenSwitch(*image, tree, **device);
		batonPassBattle(*image, tree);
		catchFromGrass(*image, tree, **device);
		doubleFromScript(*image, tree, **device);
		multiFromScript(*image, tree);
		shiftFromScript(*image, tree, **device);
		sceneFromOptions(*image, tree);
	}
}

}  // namespace

int main() {
	doubles();
	multi();
	opening();
	moveSounds();
	menu();
	turn();
	berry();
	throwing();
	switching();
	batonPassPicks();
	question();
	playersRom();
	playersGame();
	return test::finish("battle_screen_test");
}
