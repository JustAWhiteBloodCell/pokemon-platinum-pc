// Why a battler does not move, on the battle screens (docs/design/battle-view.md, Halts).

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>
#include <vector>

#include "apps/battle_screen_halts.h"
#include "battle_screen.h"
#include "rom_fixture.h"
#include "sim/battle/turn.h"

namespace pt::battle_screen_test {

namespace {

using sim::battle::Halt;
using Kind = Halt::Kind;

constexpr std::uint16_t kTackle = 33, kUsed = 3 * kTackle;
constexpr std::uint16_t kFell = 30, kHurtItself = 797;

struct Shown {
	std::vector<std::uint16_t> lines, sounds;
	std::uint32_t frames = 0;
};

template <typename Beats>
Shown shownOf(const Beats &beats) {
	Shown out;
	for (const Beat &b : beats) {
		out.frames += b.frames;
		if (b.kind == Beat::Kind::Line) {
			out.lines.push_back(b.entry);
		} else if (b.kind == Beat::Kind::Sound) {
			out.sounds.push_back(static_cast<std::uint16_t>(b.number));
		}
	}
	return out;
}

Shown told(const std::vector<Halt> &halts, bool scene = true) {
	apps::Pacing pacing;
	if (!scene) {
		pacing.move = pacing.moveNoScene;
	}
	const auto d = data();
	const auto state = battle(sim::battle::Kind::Wild);
	apps::BattleScreen s = apps::openBattle(state, d, text(), pacing);
	s.beats.clear();
	sim::battle::Turn turn;
	turn.halts = halts;
	auto after = state;
	after.battlers[0].hp = halts.empty() || halts[0].kind != Kind::HurtsItself ? state.battlers[0].hp : halts[0].hp;
	apps::playTurn(s, turn, after, std::nullopt, d, text(), pacing);
	return shownOf(s.beats);
}

// Each cause has its line, by the battler's form, and its status's sound; with the battle scene off the line alone.
void causes() {
	struct Row {
		Kind kind;
		std::uint16_t line;
		std::uint16_t sound;
		std::size_t count;
	};
	const std::vector<Row> rows{
		{Kind::Frozen, 111, 2052, 2}, {Kind::Thaws, 114, 0, 0}, {Kind::Melts, 117, 0, 0}, {Kind::Loafs, 832, 0, 0},
		{Kind::Recharges, 360, 0, 0}, {Kind::Flinches, 181, 0, 0}, {Kind::Sleeps, 299, 2013, 1}, {Kind::Wakes, 302, 0, 0},
		{Kind::Disabled, 609, 0, 0}, {Kind::Taunted, 613, 0, 0}, {Kind::Dazed, 150, 2001, 4}, {Kind::ClearsUp, 153, 0, 0},
		{Kind::Paralysed, 130, 1970, 1}, {Kind::HeldByLove, 172, 0, 0},
	};
	for (const Row &row : rows) {
		for (const std::uint8_t b : {std::uint8_t{0}, std::uint8_t{1}}) {
			const Halt halt{.kind = row.kind, .battler = b, .move = kTackle};
			const Shown on = told({halt}), off = told({halt}, false);
			PT_CHECK(on.lines == std::vector{static_cast<std::uint16_t>(row.line + b)} && off.lines == on.lines);
			PT_CHECK(on.sounds == std::vector(row.count, row.sound) && off.sounds.empty());
		}
	}
	// In love: by whose line it is and with whom.
	PT_CHECK(told({{.kind = Kind::InLove, .battler = 0, .other = 1}}).lines == std::vector<std::uint16_t>{166});
	PT_CHECK(told({{.kind = Kind::InLove, .battler = 1, .other = 0}}).lines == std::vector<std::uint16_t>{168});
	// Its ability ends what Mold Breaker let land.
	PT_CHECK(told({{.kind = Kind::Soothed, .battler = 1, .cured = sim::battle::kParalysed}}).lines == std::vector<std::uint16_t>{741});
	// Frozen: 179 frames from its letters being out to the next step, as the game's.
	const Shown frozen = told({{.kind = Kind::Frozen}}), thawed = told({{.kind = Kind::Thaws}});
	PT_CHECK(frozen.frames - thawed.frames == 179 - 45);
}

// A hit on itself drains its bar, and one that leaves nothing fells it.
void itself() {
	const Halt dazed{.kind = Kind::Dazed};
	Halt hurt{.kind = Kind::HurtsItself, .hp = 5};
	PT_CHECK((told({hurt}).lines == std::vector<std::uint16_t>{kHurtItself}));
	hurt.hp = 0;
	const Shown fell = told({hurt});
	PT_CHECK((fell.lines == std::vector<std::uint16_t>{kHurtItself, kFell}));
	PT_CHECK((told({dazed}).lines == std::vector<std::uint16_t>{150}));
}

// In a double battle each halt stands at its place among the actions; a hit's thaw comes after the hit.
void inADouble() {
	const apps::Pacing pacing;
	const auto d = data();
	const auto one = battle(sim::battle::Kind::Trainer);
	auto state = one;
	state.count = sim::battle::kDoubleCount;
	state.battlers = {one.battlers[0], one.battlers[1], one.battlers[0], one.battlers[1]};
	apps::DoubleScreen s = apps::openDouble(state, d);
	s.beats.clear();
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .target = 3, .move = kTackle, .hit = true, .damage = 1, .thawed = true},
					{.battler = 2, .target = 1, .move = kTackle, .hit = false}};
	turn.halts = {{.kind = Kind::Wakes, .battler = 0, .before = 0}, {.kind = Kind::Paralysed, .battler = 1, .before = 1},
				  {.kind = Kind::Flinches, .battler = 3, .before = 2}};
	apps::playDoubleTurn(s, turn, state, d, text(), pacing);
	PT_CHECK((shownOf(s.beats).lines == std::vector<std::uint16_t>{302, kUsed, 116, 132, kUsed, 12, 183}));
}

// A berry that cures says what went, the sounds of eating it first; one line for a status and confusion at once.
void eaten() {
	const auto line = [](std::uint32_t cured, bool calmed, std::uint8_t b = 0) {
		const Shown shown = told({{.kind = Kind::Eats, .battler = b, .item = 1, .cured = cured, .calmed = calmed}});
		PT_CHECK(shown.lines.size() == 1 && (shown.sounds == std::vector<std::uint16_t>{2026, 2026, 1807}));
		return shown.lines.at(0);
	};
	using namespace sim::battle;
	PT_CHECK(line(kParalysed, false) == 875 && line(kPoisoned, false) == 878 && line(kBurned, false) == 881);
	PT_CHECK(line(kFreezeBit, false) == 884 && line(3, false) == 887 && line(0, true) == 890 && line(kPoisoned, true) == 896);
	PT_CHECK(line(kFreezeBit, false, 1) == 885 && told({{.kind = Kind::Eats, .item = 1, .calmed = true}}, false).sounds.empty());
}

// Heal Block's bar names the move after Heal Block itself.
void healBlocked() {
	PT_CHECK((told({{.kind = Kind::HealBlocked, .battler = 1, .move = kTackle}}).lines == std::vector<std::uint16_t>{1058}));
}

constexpr std::uint16_t kGrowl = 45, kRecover = 105, kHealBlock = 377, kBand = 2;

// The game's state after `bar` landed on battler 0, who knows Tackle and Recover, and has used Recover.
sim::battle::BattleState barredState(sim::battle::MoveBar bar, sim::battle::BattleState s) {
	using sim::battle::MoveBar;
	s.battlers[0].moves = {kRecover, kTackle, 0, 0};
	s.battlers[0].pp = {10, 35, 0, 0};
	s.used[0] = kRecover;
	switch (bar) {
	case MoveBar::Disabled: s.disabled[0] = kRecover; break;
	case MoveBar::Tormented: s.battlers[0].condition = sim::battle::kTormented; break;
	case MoveBar::Taunted: s.taunted[0] = 2; break;
	case MoveBar::Imprisoned: s.battlers[1].moves[0] = kRecover; s.battlers[1].moveEffects = sim::battle::kImprisoning; break;
	case MoveBar::HealBlocked: s.battlers[0].moveEffects = sim::battle::kHealBlocked; break;
	case MoveBar::Choice: s.battlers[0].item = kBand; s.chosen[0] = kTackle; break;
	case MoveBar::Spent: s.battlers[0].pp[0] = 0; break;
	}
	return s;
}

// battle-view.md, A barred move: the menu answers a pick with the bar's line, takes no turn and opens the moves again, by the
// cursor and by the move's key; the other move is taken.
void barredPicks() {
	using sim::battle::MoveBar;
	using apps::BattleMenu;
	const apps::Pacing pacing;
	auto d = data();
	d.moves[kRecover] = {.kind = 2, .power = 0, .type = 0, .accuracy = 0, .pp = 10};
	d.holds.resize(kBand + 1u);
	d.holds[kBand] = {static_cast<std::uint8_t>(sim::battle::HoldEffect::ChoiceBand), 0};
	constexpr std::array<std::uint16_t, 7> kLines{609, 612, 613, 616, 1057, 911, 823};
	for (std::size_t k = 0; k < kLines.size(); ++k) {
		const auto state = barredState(static_cast<MoveBar>(k), battle(sim::battle::Kind::Wild));
		for (const bool byKey : {false, true}) {
			apps::BattleScreen s = apps::openBattle(state, d, text(), pacing);
			(void)runBeats(s, pacing);
			s.bars = sim::battle::moveBars(state, 0, d);
			const auto step = [&](Action key) { return apps::stepBattleScreen(s, press({key}), pacing); };
			PT_CHECK(byKey || (!step(Action::Confirm) && s.menu == BattleMenu::Moves));
			PT_CHECK(!step(byKey ? Action::Move1 : Action::Confirm) && s.menu == BattleMenu::None);
			PT_CHECK(s.beats.size() == 1 && s.beats[0].entry == kLines[k]);
			const bool chosen = kLines[k] == 911;  // it names the move it allows
			PT_CHECK(s.beats[0].moveFirst == chosen && s.beats[0].item == (chosen ? kBand : 0));
			PT_CHECK(s.beats[0].move == (k == 4 ? kHealBlock : chosen ? kTackle : kRecover) && s.beats[0].otherMove == (k == 4 ? kRecover : 0));
			(void)runBeats(s, pacing);
			PT_CHECK(s.menu == BattleMenu::Moves && s.move == 0);
			const auto taken = step(Action::Move2);
			PT_CHECK(taken && taken->slot == 1 && s.menu == BattleMenu::None);
		}
	}
	// The first of two bars speaks; with both moves barred Fight says that none is left, and asks for none.
	auto both = barredState(MoveBar::Disabled, barredState(MoveBar::Taunted, battle(sim::battle::Kind::Wild)));
	PT_CHECK(sim::battle::moveBars(both, 0, d).of[0] == MoveBar::Disabled && !sim::battle::moveBars(both, 0, d).none);
	both.battlers[0].moves[1] = kGrowl;
	for (const Action key : {Action::Confirm, Action::Move2}) {
		apps::BattleScreen s = apps::openBattle(both, d, text(), pacing);
		(void)runBeats(s, pacing);
		s.bars = sim::battle::moveBars(both, 0, d);
		PT_CHECK(apps::stepBattleScreen(s, press({key}), pacing).has_value() && s.beats.size() == 1 && s.beats[0].entry == 608);
	}
	// Encore: Fight plays its slot and opens no menu.
	auto held = barredState(MoveBar::Spent, battle(sim::battle::Kind::Wild));
	held.encored[0] = 3;
	held.encoreSlot[0] = 1;
	for (const Action key : {Action::Confirm, Action::Move1}) {
		apps::BattleScreen s = apps::openBattle(held, d, text(), pacing);
		(void)runBeats(s, pacing);
		s.bars = sim::battle::moveBars(held, 0, d);
		const auto taken = apps::stepBattleScreen(s, press({key}), pacing);
		PT_CHECK(taken && taken->slot == 1 && s.beats.empty());
	}
}

// The same in a double battle, for the second battler: it is asked again, and the first's choice stays.
void barredInADouble() {
	using sim::battle::MoveBar;
	using apps::BattleMenu;
	const apps::Pacing pacing;
	auto d = data();
	d.moves[kRecover] = {.kind = 2, .power = 0, .type = 0, .accuracy = 0, .pp = 10};
	const auto one = battle(sim::battle::Kind::Trainer);
	auto state = one;
	state.count = sim::battle::kDoubleCount;
	state.battlers = {one.battlers[0], one.battlers[1], one.battlers[0], one.battlers[1]};
	state.battlers[2].moves = {kRecover, kTackle, 0, 0};
	state.battlers[2].pp = {10, 35, 0, 0};
	state.disabled[2] = kRecover;
	const auto step = [&](apps::DoubleScreen &s, std::initializer_list<Action> keys) {
		s.bars = sim::battle::moveBars(state, s.asking, d);  // as BattlePlay does each frame
		return apps::stepDoubleScreen(s, press(keys), d, pacing);
	};
	apps::DoubleScreen s = apps::openDouble(state, d);
	PT_CHECK(!step(s, {}) && !step(s, {Action::Move1}) && !step(s, {Action::Confirm}) && s.asking == 2);
	for (const Action key : {Action::Move1, Action::Confirm}) {
		PT_CHECK(!step(s, {key}) && s.menu == BattleMenu::None && s.beats.size() == 1 && s.beats[0].entry == 609 && s.beats[0].side == 2);
		for (int frames = 0; frames < 1000 && s.menu == BattleMenu::None; ++frames) {
			(void)step(s, {});
		}
		PT_CHECK(s.menu == BattleMenu::Moves && s.asking == 2);
	}
	PT_CHECK(!step(s, {Action::Move2}) && s.menu == BattleMenu::Targets);
	const auto taken = step(s, {Action::Confirm});
	PT_CHECK(taken && (*taken)[0].slot == 0 && (*taken)[1].slot == 1);

	// Encore holds the move and whom it was aimed at; a battler with no move left is asked for none.
	state.encored[2] = 3;
	state.encoreSlot[2] = 1;
	state.aimedAt[2] = 1;
	state.battlers[0].pp = {0, 0, 0, 0};
	apps::DoubleScreen h = apps::openDouble(state, d);
	PT_CHECK(!step(h, {}) && !step(h, {Action::Confirm}) && h.asking == 2 && h.beats.size() == 1 && h.beats[0].entry == 608);
	PT_CHECK(!step(h, {Action::Cancel}) && h.asking == 0 && h.beats.empty());
	PT_CHECK(!step(h, {Action::Confirm}) && h.asking == 2);
	const auto both = step(h, {Action::Confirm});
	PT_CHECK(both && (*both)[1] == (sim::battle::Choice{1, 1}) && h.beats.size() == 1);
}

}  // namespace

// Walks right into the grass until its battle shows. The people nearby draw from the field's generator too, so it is
// pinned at every update.
void walkToBattle(apps::Game &g, const apps::BattlePlay &play) {
	for (int frames = 0; frames < 60 && !play.active(g); ++frames) {
		g.pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
		PT_CHECK(g.step({.dx = 1}));
	}
}

// A battle from the grass with no PP for the first move, or for any: the menu refuses the pick and opens again, and the battle takes
// Struggle for one with none left (battle-view.md, A barred move).
void withoutPp(const rom::Image &image, const fs::Tree &tree, std::uint8_t growls) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	options.party = {{.species = 387, .level = 6, .attack = 14, .defence = 13, .speed = 9, .spAttack = 11, .spDefence = 13,
					  .hp = 23, .maxHp = 23, .moves = {33, 45, 0, 0}, .pp = {0, growls, 0, 0}}};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	walkToBattle(g, *play);
	constexpr std::uint16_t kNoPp = 823, kNoneLeft = 608;
	std::vector<std::uint16_t> lines;
	bool reopened = false;
	// Until the turn has been played: the wild one has used a move, or a battler has fallen.
	for (int frames = 0; frames < 4000 && g.battle() && g.battle()->used[1] == 0; ++frames) {
		const bool refused = std::ranges::find(lines, kNoPp) != lines.end();
		const bool asking = play->screen() && play->screen()->menu != apps::BattleMenu::None;
		reopened = reopened || (asking && refused && play->screen()->menu == apps::BattleMenu::Moves);
		PT_CHECK(play->step(g, !asking ? input::Actions{} : press({refused ? Action::Move2 : Action::Confirm})));
		if (play->screen() && play->screen()->line && (lines.empty() || lines.back() != play->screen()->line->entry)) {
			lines.push_back(play->screen()->line->entry);
		}
	}
	for (int frames = 0; frames < 30 && play->screen(); ++frames) {
		PT_CHECK(play->step(g, {}));
		if (play->screen()->line && lines.back() != play->screen()->line->entry) {
			lines.push_back(play->screen()->line->entry);
		}
	}
	PT_CHECK(std::ranges::count(lines, growls > 0 ? kNoPp : kNoneLeft) == 1 && reopened == (growls > 0));
}

void halts() {
	barredPicks();
	barredInADouble();
	healBlocked();
	eaten();
	causes();
	itself();
	inADouble();
}

}  // namespace pt::battle_screen_test
