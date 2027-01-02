// The battle screen in play (docs/design/battle-view.md, Playing): the opening, the menu's choices, a turn's beats and
// the HP drain's pace, on synthetic data; with PT_ROM, the banks it reads, and a wild battle from Route 201's grass
// played start to end through the menu, and one where the lead faints and the next member is sent in.
#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <deque>
#include <iterator>
#include <string>
#include <utility>

#include "apps/battle_screen_parts.h"
#include "battle_screen.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace pt::battle_screen_test {

using apps::Beat;
using input::Action;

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
	// Shaymin's Sky form cries as 494, any other form as its species.
	auto sky = battle(sim::battle::Kind::Wild);
	sky.battlers[1].species = 492;
	sky.battlers[1].form = 1;
	PT_CHECK(apps::openBattle(sky, data(), text(), pacing).beats[0].number == 494);
	apps::BattleScreen trainer = apps::openBattle(battle(sim::battle::Kind::Trainer), data(), text(), pacing);
	PT_CHECK(trainer.beats.size() == 4 && trainer.beats[1].entry == 979);
	// At half its HP or less a Pokémon appears with the weak cry.
	auto weak = battle(sim::battle::Kind::Wild);
	weak.battlers[1].hp = 7;
	PT_CHECK(apps::openBattle(weak, data(), text(), pacing).beats[0].entry == apps::kCryWeak);
	weak.battlers[1].hp = 8;
	PT_CHECK(apps::openBattle(weak, data(), text(), pacing).beats[0].entry == apps::kCryPlain);
}

namespace {

// A battle that ends as a run says why (battle.md, A roamer's flight and The Great Marsh's battle).
void whoLeft() {
	constexpr std::uint16_t kPlayerLeft = 781, kFoeLeft = 784, kLastBall = 850;
	const apps::Pacing pacing;
	using Turn = sim::battle::Turn;
	Turn roamer, marsh, balls, ran;
	roamer.foeFled = true;
	marsh.marsh.emplace().fled = true;
	balls.marsh.emplace().ballsOut = true;
	ran.marsh.emplace();
	for (const auto &[turn, words] :
		 {std::pair{&ran, kPlayerLeft}, {&roamer, kFoeLeft}, {&marsh, kFoeLeft}, {&balls, kLastBall}}) {
		apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), data(), text(), pacing);
		runBeats(s, pacing);
		apps::playTurn(s, *turn, std::nullopt, sim::wild::Outcome::Ran, data(), text(), pacing, nullptr);
		for (const std::uint16_t entry : {kPlayerLeft, kFoeLeft, kLastBall}) {
			PT_CHECK(std::ranges::count(s.beats, entry, &Beat::entry) == (entry == words ? 1 : 0));
		}
	}
}

// A throw of bait or mud in the Great Marsh: its line, the wild Pokémon's answer by the draw, and that it watches while
// the battle goes on (battle.md, The Great Marsh's battle).
void marshThrows() {
	using sim::battle::MarshAction;
	const apps::Pacing pacing;
	const auto wild = battle(sim::battle::Kind::Wild);
	const auto entries = [&](std::optional<MarshAction> threw, std::uint8_t pick, bool fled) {
		apps::BattleScreen s = apps::openBattle(wild, data(), text(), pacing);
		runBeats(s, pacing);
		sim::battle::Turn turn;
		turn.marsh = {.balls = 9, .pick = pick, .fled = fled, .ballsOut = false, .threw = threw};
		apps::playTurn(s, turn, fled ? std::nullopt : std::optional(wild),
					   fled ? std::optional(sim::wild::Outcome::Ran) : std::nullopt, data(), text(), pacing, nullptr);
		std::vector<std::uint16_t> out;
		for (const Beat &b : s.beats) {
			if (b.kind == Beat::Kind::Line) {
				out.push_back(b.entry);
				PT_CHECK(b.species == (out.size() == 1 && threw ? wild.battlers[1].species : 0));
			}
		}
		return out;
	};
	using Entries = std::vector<std::uint16_t>;
	PT_CHECK((entries(MarshAction::Bait, 3, false) == Entries{851, 852, 849}));
	PT_CHECK((entries(MarshAction::Bait, 0, false) == Entries{851, 853, 849}));
	PT_CHECK((entries(MarshAction::Mud, 3, false) == Entries{854, 855, 849}));
	PT_CHECK((entries(MarshAction::Mud, 0, true) == Entries{854, 856, 784}));
	PT_CHECK((entries(std::nullopt, 0, false) == Entries{849}));
}

// Fly (battle-view.md, Two-turn moves): its first turn has its sounds and one line of its own, no "used" line and no
// miss, and its user is gone until the strike, which plays the second form's sounds; on both sides, and in a double.
void twoTurnMoves() {
	using Sound = formats::move_animation::Sound;
	using SK = formats::move_animation::SoundKind;
	using Kind = apps::Beat::Kind;
	constexpr std::uint16_t kFly = 19, kLeaving = 2064, kStriking = 1827, kFlewUp = 223;
	sim::battle::Data d = data();
	d.moves[kFly] = {.effect = raw(sim::battle::Effect::Fly), .kind = 0, .power = 90, .type = 0, .accuracy = 95, .pp = 15};
	apps::MoveSounds sounds;
	for (std::size_t row = 0; row < sounds.size(); ++row) {
		sounds[row].resize(kFly + 1);
		sounds[row][kFly] = {Sound{0, SK::Sequence, row < apps::kSecondForm ? kLeaving : kStriking}};
	}
	const apps::Pacing pacing;
	const auto count = [](const auto &beats, Kind kind) { return std::ranges::count(beats, kind, &apps::Beat::kind); };
	const auto asks = [](const auto &beats, std::uint16_t number) {
		return std::ranges::any_of(beats, [&](const apps::Beat &b) { return b.kind == Kind::Sound && b.number == number; });
	};
	for (const std::uint8_t user : {std::uint8_t{0}, std::uint8_t{1}}) {
		const std::uint8_t foe = user ^ 1;
		auto up = battle(sim::battle::Kind::Wild);
		up.battlers[user].moves = {kFly, 0, 0, 0};
		up.battlers[user].condition |= sim::battle::kChargeLock;
		up.battlers[user].moveEffects |= sim::battle::kInAir;
		apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), d, text(), pacing);
		s.beats.clear();
		sim::battle::Turn turn;
		turn.actions = {{.battler = user, .target = user, .move = kFly}};
		apps::playTurn(s, turn, up, std::nullopt, d, text(), pacing, &sounds);
		PT_CHECK(asks(s.beats, kLeaving) && !asks(s.beats, kStriking) && count(s.beats, Kind::Line) == 1);
		PT_CHECK(s.beats.back().kind == Kind::Line && s.beats.back().entry == kFlewUp + user);
		// Its pictures first, and the line once they are over.
		PT_CHECK(s.beats.front().kind == Kind::Pictures && s.beats.front().entry == 0 && s.beats[s.beats.size() - 3].kind == Kind::PicturesEnd &&
				 s.beats[s.beats.size() - 2].kind == Kind::Away);
		(void)runBeats(s, pacing);
		PT_CHECK(s.away[user] && !s.away[foe]);
		s.menu = apps::BattleMenu::None;
		s.beats.clear();
		turn.actions = {{.battler = user, .target = foe, .move = kFly, .hit = true, .damage = 1}};
		apps::playTurn(s, turn, battle(sim::battle::Kind::Wild), std::nullopt, d, text(), pacing, &sounds);
		PT_CHECK(asks(s.beats, kStriking) && !asks(s.beats, kLeaving) && s.beats.front().bank != 368);
		(void)runBeats(s, pacing);
		PT_CHECK(!s.away[user]);
		// Brought back without its strike, it is shown at the turn's end.
		s.away[user] = true;
		s.beats.clear();
		apps::playTurn(s, {}, battle(sim::battle::Kind::Wild), std::nullopt, d, text(), pacing, &sounds);
		PT_CHECK(count(s.beats, Kind::Away) == 1 && s.beats.back().number == 0);
	}
	auto four = battle(sim::battle::Kind::Trainer);
	four.count = 4;
	four.battlers[2] = four.battlers[0];
	four.battlers[3] = four.battlers[1];
	apps::DoubleScreen pair = apps::openDouble(four, d);
	pair.beats.clear();
	sim::battle::Turn turn;
	turn.actions = {{.battler = 3, .target = 3, .move = kFly}};
	four.battlers[3].moves = {kFly, 0, 0, 0};
	four.battlers[3].condition |= sim::battle::kChargeLock;
	four.battlers[3].moveEffects |= sim::battle::kInAir;
	apps::playDoubleTurn(pair, turn, four, d, text(), pacing, &sounds);
	PT_CHECK(asks(pair.beats, kLeaving) && count(pair.beats, Kind::Line) == 1 && count(pair.beats, Kind::Away) == 1);
}

}  // namespace

// A move's line split where its animation's sounds come, from its letters being out and 10 frames on; a cry is the
// attacker's, and a cry wait stands for 28 frames. Its pictures start first, and the hit waits for their end.
// With the scene OFF the line is whole and silent.
void moveSounds() {
	using Sound = formats::move_animation::Sound;
	using SK = formats::move_animation::SoundKind;
	using Kind = apps::Beat::Kind;
	apps::MoveSounds sounds;
	sounds[0].resize(34);
	sounds[0][33] = {Sound{0, SK::Sequence, 1833, 0, 117, 0}, Sound{6, SK::Cry, 0, 9, 117, 100}, Sound{6, SK::CryWait},
					 Sound{6, SK::Sequence, 1790}};
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .move = 33, .hit = true, .damage = 1}};
	const apps::Pacing pacing;
	apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), data(), text(), pacing);
	s.beats.clear();
	apps::playTurn(s, turn, battle(sim::battle::Kind::Wild), std::nullopt, data(), text(), pacing, &sounds);
	const std::vector<apps::Beat> b(s.beats.begin(), s.beats.end());
	PT_CHECK(b.size() >= 11);
	if (b.size() < 11) {
		return;
	}
	const std::uint32_t lead = b[0].frames, total = lead + b[2].frames + b[4].frames + b[6].frames + b[8].frames;
	PT_CHECK(b[0].kind == Kind::Line && b[0].out == lead && b[1].kind == Kind::Pictures && b[1].number == 33 && b[1].side == 0);
	PT_CHECK(b[2].kind == Kind::Wait && b[2].frames == 10);
	PT_CHECK(b[3].kind == Kind::Sound && b[3].number == 1833 && b[3].pan == 117);
	PT_CHECK(b[4].kind == Kind::Wait && b[4].frames == 6 && b[5].kind == Kind::Cry && b[5].number == 387 && b[5].entry == 9);
	PT_CHECK(b[6].kind == Kind::Wait && b[6].frames == 28 && b[7].kind == Kind::Sound && b[7].number == 1790);
	PT_CHECK(b[8].kind == Kind::Wait && total == lead + pacing.move && b[9].kind == Kind::PicturesEnd);
	PT_CHECK(b[10].kind == Kind::Sound);  // the hit
	// Two at one time have no wait between them, a stop is asked for, and a sweep goes with its sound.
	const formats::move_animation::Sweep sweep{117, 4, 6};
	sounds[0][33] = {Sound{0, SK::Sequence, 1911, 0, -117, 0, sweep}, Sound{0, SK::Sequence, 1833}, Sound{8, SK::Stop, 1911}};
	s.beats.clear();
	apps::playTurn(s, turn, battle(sim::battle::Kind::Wild), std::nullopt, data(), text(), pacing, &sounds);
	PT_CHECK(s.beats.size() > 7 && s.beats[3].kind == Kind::Sound && s.beats[3].sweep == sweep && s.beats[4].kind == Kind::Sound &&
			 s.beats[5].frames == 8 && s.beats[6].kind == Kind::Stop && s.beats[6].number == 1911);
	std::vector<std::uint16_t> stopped;
	for (int frame = 0; frame < 600 && stopped.empty() && !s.beats.empty(); ++frame) {
		(void)apps::stepBattleScreen(s, {}, pacing);
		stopped = s.stopped;
	}
	PT_CHECK(stopped == std::vector<std::uint16_t>{1911});
	apps::Pacing off;
	off.move = off.moveNoScene;
	// A miss has no animation: its line, then the miss's.
	turn.actions = {{.battler = 0, .move = 33, .hit = false}};
	s.beats.clear();
	apps::playTurn(s, turn, battle(sim::battle::Kind::Wild), std::nullopt, data(), text(), pacing, &sounds);
	PT_CHECK(s.beats.size() == 2 && s.beats[0].kind == Kind::Line && s.beats[1].entry == 12);
	apps::BattleScreen quiet = apps::openBattle(battle(sim::battle::Kind::Wild), data(), text(), off);
	quiet.beats.clear();
	apps::playTurn(quiet, turn, battle(sim::battle::Kind::Wild), std::nullopt, data(), text(), off, &sounds);
	PT_CHECK(quiet.beats.size() == 2 && quiet.beats[0].frames == quiet.beats[0].out);
	// With the scene OFF a hit's line stays moveNoScene after its letters, a status move's (Growl) statusNoScene.
	const auto usedFrames = [&](std::uint16_t move, const apps::Pacing &p) {
		sim::battle::Turn used;
		used.actions = {{.battler = 0, .move = move, .hit = true}};
		quiet.beats.clear();
		apps::playTurn(quiet, used, battle(sim::battle::Kind::Wild), std::nullopt, data(), text(), p, &sounds);
		return quiet.beats.empty() ? 0u : quiet.beats[0].frames;
	};
	apps::Pacing longer = off;
	longer.statusNoScene += 10;
	PT_CHECK(usedFrames(45, longer) == usedFrames(45, off) + 10 && usedFrames(33, longer) == usedFrames(33, off));
	longer = off;
	longer.moveNoScene = longer.move = off.moveNoScene + 10;
	PT_CHECK(usedFrames(33, longer) == usedFrames(33, off) + 10 && usedFrames(45, longer) == usedFrames(45, off));
}

// The low HP alarm's bar: 9 of its 48 pixels and fewer, down to 1 HP (tools/harness/audio_low_hp.py).
void lowHp() {
	apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), data(), text(), {});
	const auto at = [&s](std::uint32_t hp) {
		s.shown.battlers[0].maxHp = 245;
		s.drainHp[0] = hp * 256;
		return apps::lowHp(s);
	};
	PT_CHECK(!at(245) && !at(52) && at(51) && at(1) && !at(0));
	s.won = true;
	PT_CHECK(!at(51));

	apps::DoubleScreen d;
	d.shown.battlers[0].maxHp = d.shown.battlers[1].maxHp = d.shown.battlers[2].maxHp = 245;
	d.drainHp = {245 * 256, 256, 245 * 256, 0};
	PT_CHECK(!apps::lowHp(d));
	d.drainHp[2] = 256;
	PT_CHECK(apps::lowHp(d));
}

// view_battle_letters.py's frames: the second letter a frame sooner than the others, and the first after a line break.
void letters() {
	formats::Message message = text().battle[0];
	message.tokens.clear();
	const formats::Token letter{.kind = formats::Token::Kind::Character, .code = 1, .params = {}};
	const formats::Token lineBreak{.kind = formats::Token::Kind::Layout, .code = formats::text::newline, .params = {}};
	message.tokens = {letter, letter, letter, lineBreak, letter, letter};
	const auto shownAt = [&](std::uint8_t each) {
		std::vector<std::uint32_t> out;
		for (std::uint32_t f = 1; f < 100; ++f) {
			const std::size_t shown = apps::battle_parts::lettersAfter(message, 0, {}, each, f);
			while (out.size() < shown) {
				out.push_back(f);
			}
		}
		return out;
	};
	using Frames = std::vector<std::uint32_t>;
	PT_CHECK((shownAt(4) == Frames{1, 4, 8, 12, 15, 19}));
	PT_CHECK((shownAt(8) == Frames{1, 8, 16, 24, 31, 39}));
	PT_CHECK((shownAt(1) == Frames{1, 1, 2, 3, 3, 4}));
	PT_CHECK(apps::battle_parts::lettersAfter(message, 0, {}, 4, 0) == 0);
	// A line prints for its beat's frames; whole once the beat is over, and with a menu up.
	apps::BattleScreen screen;
	PT_CHECK(!apps::battle_parts::printingFor(screen));
	screen.beats = {{.kind = apps::Beat::Kind::Line, .frames = 3, .out = 3}, {.kind = apps::Beat::Kind::Wait, .frames = 5}};
	apps::Pacing slow;
	slow.letter = 8;
	(void)apps::stepBattleScreen(screen, {}, slow);
	PT_CHECK(apps::battle_parts::printingFor(screen) == 1u && screen.letterFrames == 8);
	(void)apps::stepBattleScreen(screen, {}, slow);
	PT_CHECK(apps::battle_parts::printingFor(screen) == 2u);
	(void)apps::stepBattleScreen(screen, {}, slow);
	(void)apps::stepBattleScreen(screen, {}, slow);
	PT_CHECK(screen.line && !apps::battle_parts::printingFor(screen));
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
	for (int k = 0; k < 6; ++k) {  // RUN from a trainer is the game's line each time, never a choice
		PT_CHECK(!apps::stepBattleScreen(t, press({Action::Confirm}), pacing) && t.beats.size() == 1 && t.beats[0].entry == 793);
		(void)runBeats(t, pacing);
		PT_CHECK(t.menu == apps::BattleMenu::Commands);
	}

	// A Frontier facility's battle (frontier_tower_menu.py): Bag shows 593 and the menu comes back; Run asks, No and
	// Cancel play nothing, Yes sends the Run.
	apps::BattleScreen tower = apps::openBattle(battle(sim::battle::Kind::Trainer), data(), text(), pacing);
	tower.facility = true;
	(void)runBeats(tower, pacing);
	tower.command = 1;
	PT_CHECK(!apps::stepBattleScreen(tower, press({Action::Confirm}), pacing) && tower.menu == apps::BattleMenu::None &&
			 tower.beats.size() == 1 && tower.beats[0].entry == 593);
	(void)runBeats(tower, pacing);
	PT_CHECK(tower.menu == apps::BattleMenu::Commands);
	tower.command = 3;
	for (const bool cancel : {false, true}) {
		PT_CHECK(!apps::stepBattleScreen(tower, press({Action::Confirm}), pacing) && tower.beats.empty() &&
				 tower.menu == apps::BattleMenu::Forfeit && tower.answerCursor == 0);
		if (!cancel) {
			PT_CHECK(!apps::stepBattleScreen(tower, press({Action::Down}), pacing) && tower.answerCursor == 1);
		}
		PT_CHECK(!apps::stepBattleScreen(tower, press({cancel ? Action::Cancel : Action::Confirm}), pacing) &&
				 tower.menu == apps::BattleMenu::Commands);
	}
	(void)apps::stepBattleScreen(tower, press({Action::Confirm}), pacing);
	const auto forfeit = apps::stepBattleScreen(tower, press({Action::Confirm}), pacing);
	PT_CHECK(forfeit && forfeit->kind == sim::wild::Choice::Kind::Run && tower.menu == apps::BattleMenu::None);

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

// An item from the pockets (battle-view.md, The bag): the member it is for, the fighter and a fallen one too, then the
// move for one that gives a move PP; Cancel goes back a step.
void itemUse() {
	const apps::Pacing pacing;
	apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), data(), text(), pacing);
	(void)runBeats(s, pacing);
	s.party.assign(2, s.shown.battlers[0]);
	s.party[1].hp = 0;
	s.party[1].moves = {33, 45, 0, 0};
	const auto open = [&](bool asksMove) {
		s.itemUse = apps::ItemUse{.item = 38, .asksMove = asksMove, .looks = std::vector<apps::FighterLooks>(2)};
		s.menu = apps::BattleMenu::Members;
		s.member = 0;
	};
	const auto key = [&](Action a) { return apps::stepBattleScreen(s, press({a}), pacing); };
	open(false);
	auto used = key(Action::Confirm);
	PT_CHECK(used && used->kind == sim::wild::Choice::Kind::Item && used->item == 38 && used->member == 0);
	PT_CHECK(!s.itemUse && s.menu == apps::BattleMenu::None);

	open(true);
	PT_CHECK(!key(Action::Right) && !key(Action::Confirm) && s.menu == apps::BattleMenu::Moves && s.member == 1);
	PT_CHECK(!key(Action::Down) && !key(Action::Confirm));  // no move there
	PT_CHECK(!key(Action::Up) && !key(Action::Right));
	used = key(Action::Confirm);
	PT_CHECK(used && used->member == 1 && used->slot == 1 && used->item == 38);

	open(true);
	PT_CHECK(!key(Action::Confirm) && !key(Action::Cancel) && s.menu == apps::BattleMenu::Members && s.itemUse);
	PT_CHECK(!key(Action::Cancel) && s.menu == apps::BattleMenu::Pockets && !s.itemUse);
}

// The pointer at DS-screen pixel (x, y) of the battle's picture.
input::Pointer at(float x, float y, bool clicked) {
	return {std::array<float, 2>{x / 256.0f, y / 192.0f}, true, clicked, false};
}

// controls.md, The PC interface: the mouse points and clicks, and a move key picks a move from the commands.
void pointing() {
	const apps::Pacing pacing;
	apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), data(), text(), pacing);
	(void)runBeats(s, pacing);
	// Over Run (the second row's second entry): the cursor goes there, and nothing is chosen.
	PT_CHECK(!apps::stepBattleScreen(s, {}, pacing, {}, at(210, 175, false)) && s.command == 3);
	// Still, the mouse leaves the cursor to the keys.
	input::Pointer still = at(210, 175, false);
	still.moved = false;
	(void)apps::stepBattleScreen(s, press({Action::Left}), pacing, {}, still);
	PT_CHECK(s.command == 2);
	// Off the entries, a click is nothing.
	PT_CHECK(!apps::stepBattleScreen(s, {}, pacing, {}, at(10, 10, true)) && s.menu == apps::BattleMenu::Commands);
	// A click on Fight opens the moves; one on the first move chooses it.
	PT_CHECK(!apps::stepBattleScreen(s, {}, pacing, {}, at(160, 160, true)) && s.menu == apps::BattleMenu::Moves);
	auto clicked = apps::stepBattleScreen(s, {}, pacing, {}, at(20, 160, true));
	PT_CHECK(clicked && clicked->kind == sim::wild::Choice::Kind::Move && clicked->slot == 0);

	apps::BattleScreen ball = apps::openBattle(battle(sim::battle::Kind::Wild), data(), text(), pacing);
	(void)runBeats(ball, pacing);
	// Move 2 has no PP and move 4 is empty: the keys do nothing. Move 1 from the commands chooses it at once.
	PT_CHECK(!apps::stepBattleScreen(ball, press({Action::Move2}), pacing) && ball.menu == apps::BattleMenu::Commands);
	PT_CHECK(!apps::stepBattleScreen(ball, press({Action::Move4}), pacing) && ball.menu == apps::BattleMenu::Commands);
	auto keyed = apps::stepBattleScreen(ball, press({Action::Move1}), pacing);
	PT_CHECK(keyed && keyed->kind == sim::wild::Choice::Kind::Move && keyed->slot == 0);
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
	for (std::uint32_t ball = 0; ball < pacing.move; ++ball) {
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
	PT_CHECK(end.size() == 9 && end[1].number == 1788 && end[2].hp == 0 && end[4].entry == 780 &&
			 end[5].kind == Beat::Kind::Cry && end[5].entry == apps::kCryFaint && end[5].side == 1 &&
			 end[6].kind == Beat::Kind::Wait && end[6].frames == pacing.faint && end[7].entry == 31 && w.ending);
	// The victory's music, once that line is closed (tools/harness/audio_victory.py).
	PT_CHECK(end[8].kind == Beat::Kind::Victory && !w.won);
	(void)runBeats(w, pacing);
	PT_CHECK(w.done && w.won);
	// A catch's comes as its line does.
	apps::BattleScreen ball = apps::openBattle(water, d, text(), pacing);
	ball.beats.clear();
	apps::BattleText named = text();
	named.items.resize(5);
	sim::battle::Turn thrown;
	thrown.thrown = {.ball = 4, .shakes = 3, .caught = true};
	apps::playTurn(ball, thrown, std::nullopt, sim::wild::Outcome::Caught, d, named, pacing);
	PT_CHECK(ball.beats.size() > 2 && ball.beats[ball.beats.size() - 2].kind == Beat::Kind::Victory && ball.beats.back().entry == 867);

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
	PT_CHECK(!x.beats.empty() && x.beats.front().kind == Beat::Kind::Victory);
	const std::vector<Beat> gains(x.beats.begin() + (x.beats.empty() ? 0 : 1), x.beats.end());
	PT_CHECK(gains.size() == 5 && gains[0].entry == 1 && gains[0].number == 100 && gains[1].kind == Beat::Kind::Exp &&
			 gains[1].number == 490 && gains[2].kind == Beat::Kind::Level && gains[3].entry == 3 && gains[3].number == 7 &&
			 gains[4].kind == Beat::Kind::Exp && gains[4].number == 500);
	(void)runBeats(x, pacing);
	PT_CHECK(x.done && x.exp == 500 && x.shown.battlers[0].level == 7);
	apps::BattleScreen y = apps::openBattle(grower, g, text(), pacing);
	y.beats.clear();
	y.traded = true;
	apps::playTurn(y, won, std::nullopt, sim::wild::Outcome::Won, g, text(), pacing);
	PT_CHECK(y.beats.size() > 1 && y.beats[1].entry == 2);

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

namespace {

// A line of `letters` letters, then after a wait for a new box one of one letter when `more`.
formats::Message said(std::size_t letters, bool more) {
	using Kind = formats::Token::Kind;
	formats::Message m;
	m.tokens.assign(letters, {Kind::Character, 0x12B, {}});
	if (more) {
		m.tokens.push_back({Kind::Layout, formats::text::pageWait, {}});
		m.tokens.push_back({Kind::Character, 0x12B, {}});
	}
	return m;
}

// Each of a trainer's kinds as its own number.
std::optional<std::uint16_t> everyKind(apps::TrainerSays kind) { return std::to_underlying(kind); }

sim::battle::Turn hits(std::initializer_list<std::uint8_t> by) {
	sim::battle::Turn turn;
	for (const std::uint8_t battler : by) {
		turn.actions.push_back({.battler = battler, .move = 33, .hit = true, .damage = 1});
	}
	return turn;
}

// With the player's ROM: trainer 246 speaks as the last of three comes in, and once beaten, before the prize.
void trainerInPlay(const rom::Image &image, const fs::Tree &tree) {
	constexpr std::uint16_t kTrainer = 246;
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.party = {{.species = 387, .level = 100, .attack = 900, .defence = 900, .speed = 900, .spAttack = 900,
					  .spDefence = 900, .hp = 900, .maxHp = 900, .moves = {75, 0, 0, 0}, .pp = {25, 0, 0, 0}}};
	options.scripts.battle = script::BattleRequest{.enemy1 = kTrainer};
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
	std::vector<std::pair<std::uint16_t, std::uint16_t>> lines;
	std::string refused;
	for (int frames = 0; frames < 30000 && play->active(g) && refused.empty(); ++frames) {
		const auto &screen = play->screen();
		const bool menu = screen && screen->menu != apps::BattleMenu::None;
		if (auto stepped = play->step(g, menu ? press({Action::Confirm}) : input::Actions{}); !stepped) {
			refused = stepped.error().message;
		}
		if (play->screen() && play->screen()->line) {
			const std::pair line{play->screen()->line->bank, play->screen()->line->entry};
			if (lines.empty() || lines.back() != line) {
				lines.push_back(line);
			}
		}
	}
	if (!refused.empty()) {
		std::printf("battle_screen_test: trainer %u refused: %s\n", unsigned{kTrainer}, refused.c_str());
	}
	const auto entry = [&](apps::TrainerSays kind) {
		return std::pair{apps::kTrainerLines, g.trainerLine(kTrainer, std::to_underlying(kind)).value_or(0)};
	};
	std::vector<std::pair<std::uint16_t, std::uint16_t>> spoken;
	std::ranges::copy_if(lines, std::back_inserter(spoken), [](const auto &l) { return l.first == apps::kTrainerLines; });
	PT_CHECK(refused.empty() && !play->active(g) && g.wild().last == sim::wild::Outcome::Won);
	PT_CHECK(spoken == (std::vector{entry(apps::TrainerSays::Last), entry(apps::TrainerSays::Beaten)}));
	PT_CHECK(lines.size() > 3 && lines.back().second == 33 && lines[lines.size() - 3].second == 839);
}

}  // namespace

// When a trainer speaks before a turn (battle-view.md, Trainers' lines), as tools/harness/view_battle_lines.py shows.
void trainersWords() {
	using Kinds = std::vector<std::optional<std::uint16_t>>;
	auto state = battle(sim::battle::Kind::Trainer);
	state.battlers[1].hp = state.battlers[1].maxHp = 15;
	state.reserves = 1;
	// One hit by either side is told of once a battle, two before the menu are not; a new foe counts from none.
	for (const auto &[by, kind] : {std::pair{hits({0}), Kinds{13}}, {hits({1}), Kinds{13}}, {hits({0, 1}), Kinds{std::nullopt}}}) {
		apps::TrainerLines lines;
		PT_CHECK(!lines.due(state, everyKind));
		lines.played(by, false);
		PT_CHECK(lines.due(state, everyKind) == kind[0] && !lines.due(state, everyKind));
		lines.played(hits({0}), true);
		PT_CHECK(!lines.due(state, everyKind));
		lines.played(hits({0}), false);
		PT_CHECK(lines.due(state, everyKind) == (kind[0] ? std::nullopt : std::optional<std::uint16_t>(13)));
	}
	auto multi = hits({0});
	multi.actions[0].strikes = 2;
	apps::TrainerLines twice;
	twice.played(multi, false);
	PT_CHECK(!twice.due(state, everyKind));
	// One line a pass, in the order of the kinds; half is rounded down.
	apps::TrainerLines order;
	state.battlers[1].hp = 8;
	order.played(hits({0}), false);
	PT_CHECK(order.due(state, everyKind) == 13 && !order.due(state, everyKind));
	state.battlers[1].hp = 7;
	PT_CHECK(order.due(state, everyKind) == 14 && !order.due(state, everyKind));
	// The last Pokémon: a kind the trainer has no line of leaves the pass to the next one.
	apps::TrainerLines last;
	state.reserves = 0;
	const auto leader = [](apps::TrainerSays kind) { return kind >= apps::TrainerSays::Last ? everyKind(kind) : std::nullopt; };
	PT_CHECK(last.due(state, leader) == 15 && last.due(state, leader) == 16 && !last.due(state, leader));
	PT_CHECK(!apps::TrainerLines{}.due(battle(sim::battle::Kind::Wild), everyKind));

	// The beats: in, the pages, out; the experience before the victory's music, then who is beaten, their words, the prize.
	const apps::Pacing pacing;
	const auto d = data();
	apps::BattleText t = text();
	t.trainerLines = {said(3, true)};
	apps::BattleScreen s = apps::openBattle(state, d, t, pacing);
	s.beats.clear();
	apps::sayTrainer(s, 0, false, t, pacing);
	PT_CHECK(s.beats.size() == 4 && s.beats[1].frames == 12 + 104 && s.beats[2].page == 1 && s.beats[2].frames == 4 + 54);
	(void)apps::stepBattleScreen(s, {}, pacing);
	PT_CHECK(s.trainerOff == pacing.trainerSlide - 1);
	for (std::uint32_t k = 1; k < pacing.trainerSlide; ++k) {
		(void)apps::stepBattleScreen(s, {}, pacing);
	}
	PT_CHECK(s.trainerOff == 0u && !s.line);
	(void)runBeats(s, pacing);
	PT_CHECK(!s.trainerOff && s.menu == apps::BattleMenu::Commands);
	apps::BattleScreen won = apps::openBattle(state, d, t, pacing);
	won.beats.clear();
	sim::battle::Turn turn;
	turn.gain.emplace();
	turn.gain->experience = 9;
	apps::playTurn(won, turn, std::nullopt, sim::wild::Outcome::Won, d, t, pacing);
	PT_CHECK(won.beats.front().kind == Beat::Kind::Line && won.beats.back().kind == Beat::Kind::Victory);
	won.beats.clear();
	apps::playBeaten(won, 500, 0, t, pacing);
	PT_CHECK(won.beats.size() == 5 && won.beats[0].entry == 839 && won.beats[4].entry == 33 && won.beats[4].number == 500);
	(void)runBeats(won, pacing);
	PT_CHECK(won.done && won.trainerOff == 0u);

	// After a double battle a lone trainer says two lines; of two trainers the first slides out before the second.
	using K = Beat::Kind;
	const auto beatsOf = [&](std::uint16_t second, const std::array<std::vector<std::uint16_t>, 2> &entries) {
		apps::DoubleScreen both = apps::openDouble(state, d);
		both.trainerNames[0] = {std::vector<std::uint16_t>{0x12B}, {0x12B}};
		both.trainerNames[1] = second != 0 ? both.trainerNames[0] : both.trainerNames[1];
		apps::playBeaten(both, 500, entries, t, pacing);
		std::vector<std::pair<K, std::uint16_t>> kinds;
		for (const Beat &b : both.beats) {
			kinds.emplace_back(b.kind, static_cast<std::uint16_t>(b.kind == K::Trainer ? 2 * b.side + b.number : b.entry));
		}
		return kinds;
	};
	t.trainerLines = {said(3, false), said(5, false)};
	PT_CHECK(beatsOf(0, {{{0, 1}, {}}}) == (std::vector<std::pair<K, std::uint16_t>>{
												{K::Line, 839}, {K::Trainer, 1}, {K::Line, 0}, {K::Line, 1}, {K::Line, 33}}));
	PT_CHECK(beatsOf(2, {{{0}, {1}}}) == (std::vector<std::pair<K, std::uint16_t>>{
											  {K::Line, 953}, {K::Trainer, 1}, {K::Line, 0}, {K::Trainer, 0}, {K::Trainer, 3},
											  {K::Line, 1}, {K::Line, 33}}));

	const char *path = std::getenv("PT_ROM");
	if (auto image = path != nullptr ? rom::Image::load(path) : std::unexpected(rom::Error{"PT_ROM not set"})) {
		trainerInPlay(*image, fs::Tree(*image));
	}
}

// A battler with no HP left stands until 18 frames before its fainted line, sinks 8 rows every second frame behind its
// feet, and its box goes just after the line begins (battle-view.md, Playing).
void fainting() {
	using apps::battle_parts::Leaving, apps::battle_parts::leavingOf;
	constexpr std::uint16_t kWildFainted = 31;
	constexpr std::uint32_t kWait = 106;
	const Beat wait{.kind = Beat::Kind::Wait, .frames = kWait};
	const Beat line{.bank = apps::kBattleMessages, .entry = kWildFainted, .side = 1, .frames = 100};
	const std::deque<Beat> before{Beat{.kind = Beat::Kind::Drain, .side = 1}, wait, line}, falling{wait, line}, said{line};
	PT_CHECK(leavingOf(before, 0, 1) == (Leaving{0, false}) && leavingOf(falling, 0, 1) == (Leaving{0, false}));
	PT_CHECK(leavingOf(falling, kWait - 18, 1).sunk == 0 && leavingOf(falling, kWait - 16, 1).sunk == 8);
	PT_CHECK(leavingOf(falling, kWait - 8, 1) == (Leaving{40, false}) && leavingOf(said, 7, 1) == (Leaving{80, false}));
	PT_CHECK(leavingOf(said, 8, 1) == Leaving{} && leavingOf({}, 0, 1) == Leaving{} && leavingOf(falling, 0, 0) == Leaving{});

	formats::Image picture{1, 4, std::vector<std::uint8_t>(16)};  // two rows drawn, over an empty one
	picture.rgba[4] = 10;
	picture.rgba[8] = 20;
	picture.rgba[7] = picture.rgba[11] = 255;
	const formats::Image sunk = apps::battle_parts::sunkPicture(picture, 1);
	PT_CHECK(sunk.rgba[8] == 10 && sunk.rgba[11] == 255 && sunk.rgba[7] == 0 && sunk.rgba[15] == 0);
	PT_CHECK(apps::battle_parts::sunkPicture(picture, 0).rgba == picture.rgba);
	PT_CHECK(apps::battle_parts::sunkPicture(picture, 80).rgba == std::vector<std::uint8_t>(16));
	PT_CHECK(apps::battle_parts::sunkPicture({}, 8).rgba.empty());
}

}  // namespace pt::battle_screen_test

int main() {
	using namespace battle_screen_test;
	doubles();
	multi();
	rowsOfTwo();
	comersInADouble();
	bothInADouble();
	switchInADouble();
	trainersSwitchInADouble();
	openingInADouble();
	bagInADouble();
	openingOfAPair();
	passesInADouble();
	opening();
	moveSounds();
	twoTurnMoves();
	whoLeft();
	marshThrows();
	lowHp();
	trainersWords();
	menu();
	letters();
	itemUse();
	pointing();
	turn();
	fainting();
	berry();
	throwing();
	callers();
	switching();
	batonPassPicks();
	question();
	newcomers();
	turnsEnd();
	stages();
	halts();
	heldLines();
	statuses();
	begun();
	arrivals();
	aids();
	heldLetters();
	playersRom();
	playersGame();
	formsInPlay();
	openingParts();
	cryDelays();
	ballColors();
	thrownBall();
	openingInPlay();
	return test::finish("battle_screen_test");
}
