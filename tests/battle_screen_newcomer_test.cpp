// A Pokémon that takes another's place in a single battle (docs/design/battle-view.md, Who comes in): the screen shows
// its own HP, level and name from then on, and the one before it until then.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>

#include "apps/battle_screen_parts.h"
#include "battle_screen.h"
#include "rom_fixture.h"
#include "sim/battle/constants.h"

using namespace pt;
using test::failures;

namespace pt::battle_screen_test {

namespace {

constexpr std::uint16_t kTackle = 33, kGrowl = 45, kRoar = 46, kUTurn = 369, kFirstFoe = 396, kSecondFoe = 387;
constexpr std::uint16_t kFoeFainted = 32;  // bank 368: the foe's trainer's Pokémon

sim::battle::BattleState trainers() { return battle(sim::battle::Kind::Trainer); }

// `side`'s battler is `b` now, from place `member` of its party.
sim::battle::BattleState with(sim::battle::BattleState s, std::size_t side, const sim::battle::Battler &b, std::uint8_t member) {
	s.battlers[side] = b;
	(side == 0 ? s.playerMember : s.enemyMember) = member;
	return s;
}

sim::battle::Battler second(std::uint16_t hp = 29) {
	return {.species = kSecondFoe, .types = {12, 12}, .level = 9, .hp = hp, .maxHp = 29, .moves = {kGrowl, 0, 0, 0}, .pp = {40, 0, 0, 0}};
}

bool shows(const apps::BattleScreen &s, std::size_t side, std::uint16_t species, std::uint8_t level, std::uint16_t hp) {
	const auto &b = s.shown.battlers[side];
	return b.species == species && b.level == level && b.hp == hp && s.drainHp[side] == std::uint32_t{hp} * 256;
}

apps::BattleScreen opened(const sim::battle::BattleState &state) {
	apps::BattleScreen s = apps::openBattle(state, data(), text(), {});
	s.beats.clear();
	return s;
}

std::size_t fainted(const apps::BattleScreen &s) {
	return static_cast<std::size_t>(std::ranges::count_if(s.beats, [](const Beat &b) { return b.kind == Beat::Kind::Line && b.entry == kFoeFainted; }));
}

// The first foe falls and the second comes in; then a hit that it stands.
void afterAFaint() {
	const auto d = data();
	const apps::Pacing pacing;
	apps::BattleScreen s = opened(trainers());
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .move = kTackle, .hit = true, .damage = 15}};
	const auto after = with(trainers(), 1, second(), 1);
	apps::playTurn(s, turn, after, std::nullopt, d, text(), pacing);
	PT_CHECK(fainted(s) == 1);
	while (fainted(s) == 1) {  // to the end of its line the fallen one is shown
		PT_CHECK(s.shown.battlers[1].species == kFirstFoe && s.shown.battlers[1].level == 3);
		(void)apps::stepBattleScreen(s, {}, pacing);
	}
	(void)runBeats(s, pacing);
	PT_CHECK(s.menu == apps::BattleMenu::Commands && shows(s, 1, kSecondFoe, 9, 29));

	s.menu = apps::BattleMenu::None;
	turn.actions = {{.battler = 0, .move = kTackle, .hit = true, .damage = 10}, {.battler = 1, .move = kGrowl, .hit = true}};
	auto hurt = after;
	hurt.battlers[1].hp = 19;
	apps::playTurn(s, turn, hurt, std::nullopt, d, text(), pacing);
	PT_CHECK(fainted(s) == 0 && std::ranges::any_of(s.beats, [](const Beat &b) { return b.entry == 3 * kGrowl + 2; }));
	(void)runBeats(s, pacing);
	PT_CHECK(shows(s, 1, kSecondFoe, 9, 19));
}

// The next one's ball: its place and its HP box's are empty from the fall on, the row stands with the party's balls, and
// the clock's sounds, its cry and its box come where the letters put them (battle-view.md, The next Pokémon).
void nextComesOut() {
	using enum apps::RowBall;
	constexpr std::uint32_t kLetters = 100;
	auto state = with(trainers(), 1, second(), 2);
	state.enemyParty = 5;
	state.reserves = 3;
	state.reserve[0] = state.reserve[1] = state.reserve[2] = second();
	state.reserve[2].status = 1;
	state.reserveMember = {1, 3, 4};
	PT_CHECK((apps::nextRow(state) == std::array{Well, Well, Fainted, Well, Status, Empty}));
	state.enemyMember = 1;
	state.reserves = 2;
	state.reserveMember = {3, 4};
	PT_CHECK((apps::nextRow(state) == std::array{Well, Fainted, Fainted, Well, Well, Empty}));

	apps::NextFoe next{.row = apps::nextRow(state), .letters = kLetters, .empty = true};
	const auto gone = [](const apps::BattleStage &stage) { return stage.pokemon[1].hidden && !stage.hpBoxes[1] && stage.pokemon[0].size != 0 && stage.hpBoxes[0] == 0; };
	apps::OpeningArt art;
	const auto staged = [&](const apps::NextFoe &foe) {
		apps::BattleStage stage;
		apps::stageNextFoe(stage, foe, art, 4);
		return stage;
	};
	art.row.assign(27, {.width = 2, .height = 2, .rgba = std::vector<std::uint8_t>(16)});
	PT_CHECK(gone(staged(next)) && next.step().sounds.empty());
	next.frames = 0;
	std::vector<std::pair<std::uint32_t, std::uint16_t>> sounds;
	std::uint32_t cried = 0, box = 0;
	constexpr std::uint32_t kUsualAnimation = 59;
	const std::uint32_t opens = apps::kNextRowToLine + kLetters + apps::kNextLettersToOpen;
	for (std::uint32_t f = 1; f <= opens + apps::kNextOpenToMenu + kUsualAnimation; ++f) {
		const auto heard = next.step();
		for (const auto &sound : heard.sounds) {
			sounds.emplace_back(f, sound.sequence);
		}
		cried = heard.cries.empty() ? cried : f;
		const auto stage = staged(next);
		PT_CHECK(f >= opens || gone(stage));
		box = box == 0 && stage.hpBoxes[1] ? f : box;
		if (f == apps::kNextRowToLine) {  // the bar and six balls, the first last, at rest
			PT_CHECK(stage.pictures.size() == 7 && stage.pictures.back().left == 94 - 1 && stage.pictures[0].left == 32 - 1);
		}
		if (f == apps::kNextRowToLine + kLetters + 9 + 14) {
			PT_CHECK(stage.pictures.size() == 7 && stage.pictures[0].opacity == apps::kMixParts / 2);
		}
	}
	PT_CHECK((sounds == std::vector<std::pair<std::uint32_t, std::uint16_t>>{{1, 0x711}, {opens, 0x706}}));
	PT_CHECK(cried == opens + 19 && box == opens + 33);
	const auto out = staged(next);
	PT_CHECK(out.hpBoxes[1] == 0 && !out.pokemon[1].hidden && out.pictures.empty());
}

// In the battle's beats: empty from the newcomer's Enter to the ball's opening, line 972 between, then the menu.
void nextInTheBattle() {
	const auto d = data();
	const apps::Pacing pacing;
	apps::BattleScreen s = opened(trainers());
	s.trainerNames = {std::vector<std::uint16_t>{1, 2}, std::vector<std::uint16_t>{3}};
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .move = kTackle, .hit = true, .damage = 15}};
	auto after = with(trainers(), 1, second(), 1);
	after.enemyParty = 2;
	apps::playTurn(s, turn, after, std::nullopt, d, text(), pacing);
	apps::playNextFoe(s, text(), pacing);
	std::uint32_t before = 0, empty = 0;
	bool said = false;
	while (s.menu == apps::BattleMenu::None && before + empty < 5000) {
		(void)apps::stepBattleScreen(s, {}, pacing);
		const bool waits = s.nextFoe && s.nextFoe->empty;
		PT_CHECK(waits == (s.menu == apps::BattleMenu::None && s.shown.battlers[1].species == kSecondFoe));
		(waits ? empty : before) += 1;
		said = said || (waits && s.line && s.line->entry == 972 && s.line->side == apps::kFoeTrainer);
	}
	PT_CHECK(said && !s.nextFoe && empty == apps::kNextRowToLine + apps::kNextLettersToOpen + apps::kNextOpenToMenu +
									  apps::entranceWait(pacing, kSecondFoe, 1));
	PT_CHECK(shows(s, 1, kSecondFoe, 9, 29));
}

// The trainer's next falls to the rocks: sent out, hurt, gone and its experience told, then the one after it comes in
// (battle-moves-3.md, One that falls to the rocks).
void nextFallsToTheRocks() {
	const auto d = data();
	const apps::Pacing pacing;
	apps::BattleScreen s = opened(trainers());
	s.trainerNames = {std::vector<std::uint16_t>{1, 2}, std::vector<std::uint16_t>{3}};
	sim::battle::Battler fallen = second();
	fallen.hp = 4;
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .move = kTackle, .hit = true, .damage = 15}};
	turn.gains.resize(2);
	turn.gains[0].gain.experience = 5;
	turn.gains[1].gain.experience = 7;
	turn.fallen = {{.member = 1, .as = fallen, .gains = 1}};
	auto after = with(trainers(), 1, second(), 2);
	after.enemyParty = 3;
	apps::playTurn(s, turn, after, std::nullopt, d, text(), pacing);
	apps::playNextFoe(s, text(), pacing);
	constexpr std::uint16_t kSentOut = 972;
	std::vector<std::uint32_t> told;  // the experience, and the sent-out line as 0, in order
	const apps::Beat *last = nullptr;
	for (std::uint32_t f = 0; s.menu == apps::BattleMenu::None && f < 9000; ++f) {
		(void)apps::stepBattleScreen(s, {}, pacing);
		const apps::Beat *now = s.beats.empty() ? nullptr : &s.beats.front();
		if (now != nullptr && now != last && now->kind == apps::Beat::Kind::Line && (now->number != 0 || now->entry == kSentOut)) {
			told.push_back(now->entry == kSentOut ? 0 : now->number);
		}
		last = now;
	}
	PT_CHECK((told == std::vector<std::uint32_t>{5, 0, 7, 0}));
	PT_CHECK(s.menu == apps::BattleMenu::Commands && s.shown.battlers[1].hp == second().hp);
}

// The player's switch: the fighter is washed with its ball's colour, shrinks away, its HP box leaves; the next one's ball
// opens and it grows, cries and has its box (battle-view.md, The player's switch).
void playersSwitch() {
	using Part = apps::OwnSwitch::Part;
	constexpr std::uint32_t kLetters = 40, kSound = kLetters + 9, kOpens = kLetters + 76;
	apps::OpeningArt art;
	art.ball[0].assign(apps::kBallCells, {.width = 2, .height = 2, .rgba = std::vector<std::uint8_t>(16)});
	art.colors[4] = 0x7C1F;
	const auto at = [&](Part part, std::uint32_t frames) {
		apps::BattleStage stage;
		apps::stageOwnSwitch(stage, {.part = part, .backLetters = kLetters, .outLetters = kLetters, .frames = frames}, art, 4);
		return stage;
	};
	const auto stands = at(Part::GoesBack, kSound);
	PT_CHECK(!stands.pokemon[0].hidden && stands.pokemon[0].tint.amount == 0 && stands.hpBoxes[0] == 0 && stands.pictures.empty());
	const auto washed = at(Part::GoesBack, kSound + 34);
	PT_CHECK(washed.pokemon[0].tint.amount == apps::kMixParts && washed.pokemon[0].tint.color == 0x7C1F &&
			 washed.pokemon[0].size == apps::kFullPokemonSize && washed.pictures.size() == 1);
	PT_CHECK(at(Part::GoesBack, kSound + 38).pokemon[0].size == 224 && !at(Part::GoesBack, kSound + 51).pokemon[0].hidden &&
			 at(Part::GoesBack, kSound + 52).pokemon[0].hidden);
	PT_CHECK(at(Part::GoesBack, kSound + 77).hpBoxes[0] == 0 && at(Part::GoesBack, kSound + 78).hpBoxes[0] == 24 &&
			 at(Part::GoesBack, kSound + 86).hpBoxes[0] == 120 && !at(Part::GoesBack, kSound + 88).hpBoxes[0]);
	const auto empty = at(Part::ComesOut, 1);
	PT_CHECK(empty.pokemon[0].hidden && !empty.hpBoxes[0] && empty.pictures.empty() && !empty.pokemon[1].hidden && empty.hpBoxes[1] == 0);
	PT_CHECK(at(Part::ComesOut, kOpens - 1).pictures.size() == 1 && at(Part::ComesOut, kOpens + 2).pictures.empty());
	PT_CHECK(at(Part::ComesOut, kOpens + 4).pokemon[0].hidden && at(Part::ComesOut, kOpens + 7).pokemon[0].size == 32);
	PT_CHECK(at(Part::ComesOut, kOpens + 21).pokemon[0].size == apps::kFullPokemonSize);
	PT_CHECK(!at(Part::ComesOut, kOpens + 14).hpBoxes[0] && at(Part::ComesOut, kOpens + 15).hpBoxes[0] == 112 &&
			 at(Part::ComesOut, kOpens + 25).hpBoxes[0] == 0);
	apps::OwnSwitch own{.backLetters = kLetters, .outLetters = kLetters};
	PT_CHECK(own.step().sounds.empty() && own.frames == 0);
	std::vector<std::uint32_t> heard;
	for (const Part part : {Part::GoesBack, Part::ComesOut}) {
		own.start(part);
		for (std::uint32_t f = 1; f <= kLetters + apps::kOutLettersToTurn; ++f) {
			const auto now = own.step();
			heard.insert(heard.end(), now.sounds.size() + now.cries.size(), f);
		}
	}
	PT_CHECK((heard == std::vector<std::uint32_t>{kSound, kOpens, kOpens + 21}));

	// The line by the foe's HP left: the edges of each.
	const auto lineAt = [](std::uint16_t hp) { return apps::sendingLine({.hp = hp, .maxHp = 1000}); };
	PT_CHECK(lineAt(1000) == 979 && lineAt(775) == 979 && lineAt(774) == 980 && lineAt(550) == 980 && lineAt(549) == 981 &&
			 lineAt(325) == 981 && lineAt(324) == 983 && lineAt(100) == 983 && lineAt(99) == 982 && lineAt(0) == 979);
	// And the one that calls back, by what the foe has lost of the HP remembered; a saved battle gives the same.
	const auto backAt = [](std::uint16_t hp) {
		auto state = trainers();
		state.foeHpSeen = 1000;
		state.battlers[1].hp = hp;
		state.battlers[1].maxHp = 2000;
		const auto again = sim::battle::load(sim::battle::save(state));
		PT_CHECK(again && apps::callingLine(*again) == apps::callingLine(state));
		return apps::callingLine(state);
	};
	PT_CHECK(backAt(1000) == 984 && backAt(991) == 984 && backAt(990) == 985 && backAt(751) == 985 && backAt(750) == 988 &&
			 backAt(501) == 988 && backAt(500) == 986 && backAt(251) == 986 && backAt(250) == 987);
	PT_CHECK(backAt(1009) == 984 && backAt(1010) == 987 && backAt(2000) == 987);
}

// The trainer switches: the newcomer takes the player's hit.
void theTrainerSwitches() {
	const apps::Pacing pacing;
	auto before = trainers();
	before.reserves = 1;
	before.reserve[0] = second();
	before.reserveMember[0] = 1;
	apps::BattleScreen s = opened(before);
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .move = kTackle, .hit = true, .damage = 20}};
	turn.enemySwitched = 1;
	apps::playTurn(s, turn, with(before, 1, second(9), 1), std::nullopt, data(), text(), pacing);
	PT_CHECK(fainted(s) == 0);
	bool full = false;
	while (!s.beats.empty()) {
		(void)apps::stepBattleScreen(s, {}, pacing);
		full = full || shows(s, 1, kSecondFoe, 9, 29);
	}
	PT_CHECK(full && shows(s, 1, kSecondFoe, 9, 9));

	// The newcomer falls to that hit and the third comes in.
	apps::BattleScreen third = opened(before);
	turn.actions[0].damage = 29;
	auto last = second(12);
	last.level = 5;
	apps::playTurn(third, turn, with(before, 1, last, 2), std::nullopt, data(), text(), pacing);
	PT_CHECK(fainted(third) == 1);
	(void)runBeats(third, pacing);
	PT_CHECK(shows(third, 1, kSecondFoe, 5, 12));
}

// Roar by either side: who is sent out is shown with its own HP, and the player's EXP bar and moves are its own.
void roared() {
	const apps::Pacing pacing;
	auto d = data();
	d.moves[kRoar].effect = std::to_underlying(sim::battle::Effect::Roar);
	apps::BattleScreen s = opened(trainers());
	sim::battle::Turn turn;
	turn.actions = {{.battler = 1, .move = kTackle, .hit = true, .damage = 3}, {.battler = 0, .target = 1, .move = kRoar, .hit = true}};
	turn.forcedIn = 1;
	auto after = with(trainers(), 1, second(), 1);
	after.battlers[0].hp = 20;
	apps::playTurn(s, turn, after, std::nullopt, d, text(), pacing);
	s.away[1] = true;  // driven off
	(void)runBeats(s, pacing);
	PT_CHECK(!s.away[1] && shows(s, 1, kSecondFoe, 9, 29) && shows(s, 0, 387, 6, 20));

	// Its animation leaves the target out of sight.
	std::deque<Beat> beats{{.kind = Beat::Kind::PicturesEnd}};
	apps::battle_parts::playDrivenOff(beats, d, turn.actions[0]);
	PT_CHECK(beats.size() == 1);
	PT_CHECK(!apps::battle_parts::goneBy(d, turn.actions[0]));
	apps::battle_parts::playDrivenOff(beats, d, turn.actions[1]);
	PT_CHECK(beats.size() == 2 && beats.back().kind == Beat::Kind::Away && beats.back().side == 1 && beats.back().number != 0);
	// Baton Pass's its user.
	d.moves[kRoar].effect = std::to_underlying(sim::battle::Effect::BatonPass);
	PT_CHECK(apps::battle_parts::goneBy(d, turn.actions[1]) == std::uint8_t{0});
	d.moves[kRoar].effect = std::to_underlying(sim::battle::Effect::Roar);

	apps::BattleScreen mine = opened(trainers());
	turn.actions = {{.battler = 0, .move = kTackle, .hit = true, .damage = 4}, {.battler = 1, .target = 0, .move = kRoar, .hit = true}};
	turn.forcedIn.reset();
	turn.playerForcedIn = 2;
	auto in = second(17);
	in.experience = 730;
	after = with(trainers(), 0, in, 2);
	after.battlers[1].hp = 11;
	apps::playTurn(mine, turn, after, std::nullopt, d, text(), pacing);
	mine.enteringLooks = apps::fighterLooks(in, d, false);
	PT_CHECK(shows(mine, 0, 387, 6, 23));
	(void)runBeats(mine, pacing);
	PT_CHECK(shows(mine, 0, kSecondFoe, 9, 17) && shows(mine, 1, kFirstFoe, 3, 11));
	PT_CHECK(mine.exp == 730 && mine.maxPp[0] == 40);
}

// A foe's U-turn, then the player's hit on the one that came in.
void turnedBack() {
	const apps::Pacing pacing;
	auto d = data();
	d.moves[kUTurn].effect = std::to_underlying(sim::battle::Effect::UTurn);
	auto before = trainers();
	before.reserves = 1;
	before.reserve[0] = second();
	before.reserveMember[0] = 1;
	apps::BattleScreen s = opened(before);
	sim::battle::Turn turn;
	turn.actions = {{.battler = 1, .target = 0, .move = kUTurn, .hit = true, .damage = 3}, {.battler = 0, .move = kTackle, .hit = true, .damage = 20}};
	turn.forcedIn = 1;
	auto after = with(before, 1, second(9), 1);
	after.battlers[0].hp = 20;
	apps::playTurn(s, turn, after, std::nullopt, d, text(), pacing);
	PT_CHECK(fainted(s) == 0);
	const auto in = std::ranges::find(s.beats, Beat::Kind::Enter, &Beat::kind);
	const auto drain = std::ranges::find_if(s.beats, [](const Beat &b) { return b.kind == Beat::Kind::Drain && b.side == 1; });
	PT_CHECK(in < drain && drain != s.beats.end() && drain->hp == 9);
	(void)runBeats(s, pacing);
	PT_CHECK(shows(s, 1, kSecondFoe, 9, 9) && shows(s, 0, 387, 6, 20));
}

// HP lost to something the screen does not draw yet, as poison: at the turn's end the bar is right.
void settled() {
	const apps::Pacing pacing;
	apps::BattleScreen s = opened(trainers());
	auto after = trainers();
	after.battlers[0].hp = 21;
	apps::playTurn(s, {}, after, std::nullopt, data(), text(), pacing);
	(void)runBeats(s, pacing);
	PT_CHECK(shows(s, 0, 387, 6, 21) && shows(s, 1, kFirstFoe, 3, 15));
}

// A double battle: a foe Roar brought in and HP no beat took are the battle's once the turn's beats are done.
void inADouble() {
	const auto d = data();
	const apps::Pacing pacing;
	auto before = trainers();
	before.count = 4;
	before.battlers[2] = before.battlers[0];
	before.battlers[3] = before.battlers[1];
	apps::DoubleScreen s = apps::openDouble(before, d);
	s.beats.clear();
	s.menu = apps::BattleMenu::None;
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .move = kTackle, .hit = true, .damage = 4}};
	turn.forcedIn = 1;
	auto after = before;
	after.battlers[1] = second();
	after.battlers[2].hp = 20;
	apps::playDoubleTurn(s, turn, after, d, text(), pacing);
	PT_CHECK(s.shown.battlers[1].species == kFirstFoe && s.shown.battlers[1].level == 3);
	for (int frames = 0; frames < 10000 && !s.beats.empty(); ++frames) {
		(void)apps::stepDoubleScreen(s, {}, d, pacing);
	}
	for (std::size_t b = 0; b < 4; ++b) {
		const auto &is = after.battlers[b], &shown = s.shown.battlers[b];
		PT_CHECK(shown.species == is.species && shown.level == is.level && shown.hp == is.hp && s.drainHp[b] == std::uint32_t{is.hp} * 256);
	}
}

// A double battle, foe 1's U-turn and then a hit on who came in for it, and foe 3's Roar at the player's second: each
// newcomer has its place from its move on, and the lines after it name it.
void inTheTurnOfADouble() {
	auto d = data();
	d.moves.resize(std::max<std::size_t>(d.moves.size(), kUTurn + 1u));
	d.moves[kUTurn].effect = std::to_underlying(sim::battle::Effect::UTurn);
	d.moves[kRoar].effect = std::to_underlying(sim::battle::Effect::Roar);
	const apps::Pacing pacing;
	auto before = trainers();
	before.count = 4;
	before.battlers[2] = before.battlers[0];
	before.battlers[3] = before.battlers[1];
	before.reserves = 1;
	before.reserve[0] = second();
	before.reserveMember[0] = 1;
	before.playerReserves = 1;
	before.playerBench[0] = second();
	before.playerBench[0].hp = 12;
	before.playerBenchMember[0] = 2;
	apps::DoubleScreen s = apps::openDouble(before, d);
	s.beats.clear();
	s.menu = apps::BattleMenu::None;
	sim::battle::Turn turn;
	turn.actions = {{.battler = 1, .target = 0, .move = kUTurn, .hit = true, .damage = 3},
					{.battler = 0, .target = 1, .move = kTackle, .hit = true, .damage = 5},
					{.battler = 3, .target = 2, .move = kRoar, .hit = true}};
	turn.actions[0].brought = 1;
	turn.actions[2].brought = 2;
	turn.forcedIn = 1;
	turn.playerForcedIn = 2;
	auto after = before;
	after.battlers[0].hp = static_cast<std::uint16_t>(before.battlers[0].hp - 3);
	after.battlers[1] = second();
	after.battlers[1].hp = static_cast<std::uint16_t>(second().hp - 5);
	after.battlers[2] = before.playerBench[0];
	apps::playDoubleTurn(s, turn, after, d, text(), pacing);
	PT_CHECK(std::ranges::count(s.beats, Beat::Kind::Enter, &Beat::kind) == 2 && std::ranges::count(s.beats, Beat::Kind::SendIn, &Beat::kind) == 0);
	PT_CHECK(s.shown.battlers[1].species == kFirstFoe && s.shown.battlers[2].species == before.battlers[2].species);
	const auto drained = [&](std::uint8_t b) {
		while (!s.beats.empty() && !(s.beats.front().kind == Beat::Kind::Drain && s.beats.front().side == b)) {
			(void)apps::stepDoubleScreen(s, {}, d, pacing);
		}
		return !s.beats.empty();
	};
	PT_CHECK(drained(0) && s.shown.battlers[1].species == kFirstFoe);
	PT_CHECK(drained(1) && s.shown.battlers[1].species == kSecondFoe && s.shown.battlers[1].hp == second().hp &&
			 s.shown.battlers[2].hp == before.battlers[2].hp);
	for (int frames = 0; frames < 10000 && !s.beats.empty(); ++frames) {
		(void)apps::stepDoubleScreen(s, {}, d, pacing);
	}
	for (std::size_t b = 0; b < 4; ++b) {
		PT_CHECK(s.shown.battlers[b].species == after.battlers[b].species && s.shown.battlers[b].hp == after.battlers[b].hp);
	}
}

// The picture last drawn, into PT_BATTLE_PICTURES when that is set.
void keep(apps::BattlePlay &play, const render::Device &device, const std::string &name) {
	const char *folder = std::getenv("PT_BATTLE_PICTURES");
	auto renderer = render::Renderer::create(device, render::Settings::accurate());
	if (folder == nullptr || !renderer || !play.scene(*renderer)) {
		return;
	}
	const render::Picture &picture = play.drawn();
	if (std::FILE *f = std::fopen((std::string(folder) + "/" + name + ".ppm").c_str(), "wb")) {
		std::fprintf(f, "P6 %u %u 255\n", picture.extent.width, picture.extent.height);
		for (std::size_t i = 0; i < picture.rgba.size(); i += render::kRgbaBytes) {
			std::fwrite(&picture.rgba[i], 1, 3, f);
		}
		std::fclose(f);
	}
	play.forget();
}

}  // namespace

bool shownAsInGame(const apps::BattlePlay &play, const apps::Game &game) {
	if (!play.screen() || play.screen()->menu != apps::BattleMenu::Commands || !game.battle()) {
		return true;
	}
	bool same = true;
	for (std::size_t side = 0; side < 2; ++side) {
		const auto &b = game.battle()->battlers[side];
		same = same && shows(*play.screen(), side, b.species, b.level, b.hp);
	}
	return same;
}

void newcomers() {
	afterAFaint();
	nextComesOut();
	nextInTheBattle();
	nextFallsToTheRocks();
	playersSwitch();
	theTrainerSwitches();
	roared();
	turnedBack();
	settled();
	inADouble();
	inTheTurnOfADouble();
}

// Trainer 247's two Pokémon, each felled in several hits.
void newcomerInPlay(const rom::Image &image, const fs::Tree &tree, const render::Device &device) {
	constexpr std::uint16_t kTrainer = 247;
	constexpr int kMostFrames = 40000;
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.party = {{.species = 387, .level = 20, .attack = 20, .defence = 200, .speed = 90, .spAttack = 20, .spDefence = 200,
					  .hp = 300, .maxHp = 300, .moves = {kTackle, 0, 0, 0}, .pp = {35, 0, 0, 0}}};
	options.scripts.battle = script::BattleRequest{.enemy1 = kTrainer};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	g.pin({.battleSeed = 0x310CFF19u});
	PT_CHECK(g.step({}) && g.battle() && play->active(g));
	play->setDrain(apps::HpDrain::Game, 0);
	int turns = 0, wrong = 0, lines = 0, standing = 0;
	std::optional<std::uint16_t> last;
	for (int frames = 0; frames < kMostFrames && play->active(g); ++frames) {
		const auto &screen = play->screen();
		const bool asks = screen && screen->menu != apps::BattleMenu::None;
		if (asks && screen->menu == apps::BattleMenu::Commands) {
			const auto &foe = g.battle()->battlers[1];
			wrong += shownAsInGame(*play, g) ? 0 : 1;
			standing += g.wild().enemyMember == 1 && foe.hp < foe.maxHp ? 1 : 0;
			keep(*play, device, "turn" + std::to_string(turns++) + "-menu");
		}
		if (!play->step(g, asks ? press({Action::Confirm}) : input::Actions{})) {
			PT_CHECK(false);
			break;
		}
		const std::optional<std::uint16_t> line = play->screen() && play->screen()->line
													  ? std::optional(play->screen()->line->entry)
													  : std::nullopt;
		if (line != last && line == kFoeFainted) {
			++lines;
			keep(*play, device, "turn" + std::to_string(turns) + "-fainted");
		}
		last = line;
	}
	std::printf("battle_screen_test: trainer %u: %d turns, %d menus with a wrong HP, name or level, %d \"fainted\" lines, "
				"%d turns with the second one hurt\n", kTrainer, turns, wrong, lines, standing);
	PT_CHECK(g.wild().last == sim::wild::Outcome::Won && wrong == 0 && lines == 2 && standing > 0);
}

}  // namespace pt::battle_screen_test
