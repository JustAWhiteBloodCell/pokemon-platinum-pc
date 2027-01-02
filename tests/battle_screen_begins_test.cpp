// What a move begins, costs and gives, on the battle screens (docs/design/battle-view.md, What a move begins).

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "apps/battle_screen_begins.h"
#include "battle_screen.h"
#include "rom_fixture.h"

namespace pt::battle_screen_test {

namespace {

using sim::battle::Action;
using sim::battle::Effect;

constexpr std::uint16_t kMove = 45, kWrap = 35, kFireSpin = 83, kSeed = 73, kRocks = 446;

struct Told {
	std::vector<std::uint16_t> lines, drains;
	std::vector<Beat> beats;
	bool operator==(const Told &) const = default;
};

// Battler `by`'s move `move`, of `effect`, against a wild Pokémon, which did `action`.
Told told(Effect effect, std::uint8_t by, Action action = {}, std::uint16_t move = kMove) {
	auto d = data();
	if (d.moves.size() <= move) {
		d.moves.resize(move + 1u);
	}
	d.moves[move].effect = static_cast<std::uint16_t>(std::to_underlying(effect));
	d.moves[move].power = 0;
	const auto state = battle(sim::battle::Kind::Wild);
	apps::BattleScreen s = apps::openBattle(state, d, text(), {});
	s.beats.clear();
	action.battler = by;
	action.target = by ^ 1;
	action.move = move;
	action.hit = true;
	std::array<std::uint16_t, 2> hp{state.battlers[0].hp, state.battlers[1].hp};
	const apps::Pacing pacing;
	const auto words = text();
	const auto teller = apps::battle_parts::tellerOf(s, words, pacing);
	apps::battle_parts::tellBegun(teller, action, d, hp);
	apps::battle_parts::tellSpent(teller, action, hp);
	Told out;
	for (const Beat &b : s.beats) {
		if (b.kind == Beat::Kind::Line) {
			out.lines.push_back(b.entry);
			out.beats.push_back(b);
		} else if (b.kind == Beat::Kind::Drain) {
			out.drains.push_back(b.hp);
		}
	}
	return out;
}

using Lines = std::vector<std::uint16_t>;

// Trick: the items changed places, and then who holds which, the user first; nothing of one that holds none.
void tricks() {
	constexpr std::uint16_t kBell = 218, kBerry = 158;
	const Told both = told(Effect::Trick, 0, {.swapped = {{kBell, kBerry}}});
	PT_CHECK((both.lines == Lines{510, 513, 514}) && both.beats[1].item == kBell && both.beats[2].item == kBerry && both.beats[2].side == 1);
	PT_CHECK((told(Effect::Trick, 0, {.swapped = {{0, kBerry}}}).lines == Lines{510, 514}));
	PT_CHECK((told(Effect::Trick, 0, {.swapped = {{kBell, 0}}}).lines == Lines{510, 513}));
}

// Who falls first when one hit takes both (battle-moves.md, Recoil): the user by its recoil, the target before a user that spent itself.
void fallsInOrder() {
	const auto state = battle(sim::battle::Kind::Wild);
	const auto words = text();
	const apps::Pacing pacing;
	for (const bool recoils : {true, false}) {
		apps::BattleScreen s = apps::openBattle(state, data(), text(), {});
		s.beats.clear();
		std::array<std::uint16_t, 2> hp{0, 0};
		const Action action{.battler = 0, .target = 1, .hit = true, .recoiled = static_cast<std::uint16_t>(recoils ? 1 : 0), .spent = !recoils};
		apps::battle_parts::tellFalls(apps::battle_parts::tellerOf(s, words, pacing), action, hp, true, false);
		std::vector<std::uint8_t> fell;
		for (const Beat &b : s.beats) {
			if (b.kind == Beat::Kind::Line) {
				fell.push_back(b.side);
			}
		}
		PT_CHECK((fell == (recoils ? std::vector<std::uint8_t>{0, 1} : std::vector<std::uint8_t>{1, 0})));
	}
}

// A turn of one action between the player's Pokémon and a trainer's: the lines of bank 368 it has.
Lines ofTurn(const Action &action) {
	const auto state = battle(sim::battle::Kind::Trainer);
	apps::BattleScreen s = apps::openBattle(state, data(), text(), {});
	s.beats.clear();
	sim::battle::Turn turn;
	turn.actions.push_back(action);
	apps::playTurn(s, turn, state, std::nullopt, data(), text(), {});
	Lines out;
	for (const Beat &b : s.beats) {
		if (b.kind == Beat::Kind::Line && b.bank == 368) {
			out.push_back(b.entry);
		}
	}
	return out;
}

// What a move takes of another's: a move by Snatch, after the line of whose it was, the PP by a grudge, and a holder's types.
void takes() {
	PT_CHECK(std::ranges::contains(ofTurn({.battler = 0, .target = 1, .move = 45, .hit = true, .snatchedFrom = 1}), 582));
	PT_CHECK(std::ranges::contains(ofTurn({.battler = 1, .target = 0, .move = 33, .hit = true, .damage = 5, .emptied = 33}), 570));
	const Told coloured = told(Effect::PlainDamage, 1, {.damage = 5, .recoloured = std::uint8_t{11}});
	PT_CHECK(coloured.lines == Lines{641} && coloured.beats[0].type == 12 && coloured.beats[0].side == 0);
}

void begins() {
	struct Row {
		Effect effect;
		std::uint16_t byPlayer, byWild;
	};
	const std::vector<Row> rows{
		{Effect::RainDance, 799, 799}, {Effect::Reflect, 194, 195}, {Effect::Safeguard, 198, 199}, {Effect::StealthRock, 1078, 1077},
		{Effect::Protect, 282, 283}, {Effect::Taunt, 501, 500}, {Effect::LeechSeed, 291, 290}, {Effect::Yawn, 546, 548},
		{Effect::LockOn, 379, 381}, {Effect::FutureSight, 472, 473}, {Effect::Spikes, 428, 427}, {Effect::Grudge, 565, 566},
		{Effect::Snatch, 577, 578}, {Effect::GastroAcid, 1013, 1012},
	};
	for (const Row &row : rows) {
		PT_CHECK(told(row.effect, 0).lines == Lines{row.byPlayer} && told(row.effect, 1).lines == Lines{row.byWild});
	}
	const Beat screen = told(Effect::Reflect, 0).beats.front(), barred = told(Effect::Disable, 0, {.told = 33}).beats.front();
	PT_CHECK(screen.move == kMove && screen.moveFirst);
	PT_CHECK(barred.entry == 367 && barred.side == 1 && barred.move == 33 && !barred.moveFirst);
	const Beat piled = told(Effect::Stockpile, 0, {.told = 2}).beats.front();
	PT_CHECK(piled.entry == 317 && piled.number == 2);
	PT_CHECK(told(Effect::HealBell, 0, {}, 215).lines == Lines{821} && told(Effect::HealBell, 0, {}, 312).lines == Lines{592});
	PT_CHECK(told(Effect::OneHitKnockOut, 0, {.damage = 9}).lines == Lines{775});
	PT_CHECK(told(Effect::PlainDamage, 0).lines.empty());
	const Beat cut = told(Effect::Spite, 0, {.told = 33, .cut = 4}).beats.front();
	PT_CHECK(cut.entry == 399 && cut.side == 1 && cut.move == 33 && cut.number == 4);
	PT_CHECK(told(Effect::Uproar, 1, {.uproars = true}).lines == Lines{309} && told(Effect::Uproar, 1).lines.empty());
	PT_CHECK(told(Effect::FutureSight, 0, {}, std::to_underlying(sim::battle::MoveId::DoomDesire)).lines == Lines{478});
}

// Bide's later turns and Magnitude's number, in a whole turn, and Future Sight's landing at a turn's end.
void inTurns() {
	auto d = data();
	const auto words = text();
	const auto lines = [&](const sim::battle::Turn &turn) {
		apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), d, words, {});
		s.beats.clear();
		apps::playTurn(s, turn, std::nullopt, std::nullopt, d, words, {});
		std::vector<std::pair<std::uint16_t, std::uint16_t>> out;
		for (const Beat &b : s.beats) {
			if (b.kind == Beat::Kind::Line) {
				out.emplace_back(b.bank, b.entry);
			}
		}
		return out;
	};
	const auto acts = [](const Action &action) {
		sim::battle::Turn turn;
		turn.actions.push_back(action);
		return turn;
	};
	using Said = std::vector<std::pair<std::uint16_t, std::uint16_t>>;
	constexpr std::uint16_t kBattle = 368, kUses = apps::kMoveUseMessages, kUsesMove = 3 * kMove;
	const Action waits{.battler = 1, .target = 0, .move = kMove, .hit = true, .bides = Action::Bides::Stores};
	Action frees = waits;
	frees.bides = Action::Bides::Frees;
	frees.hit = false;
	frees.outcome = sim::battle::Outcome::Fails;
	PT_CHECK((lines(acts(waits)) == Said{{kBattle, 333}}));
	PT_CHECK((lines(acts(frees)) == Said{{kBattle, 336}, {kBattle, 796}}));

	d.moves[kMove].effect = static_cast<std::uint16_t>(std::to_underlying(Effect::Magnitude));
	const Action quake{.battler = 0, .target = 1, .move = kMove, .hit = true, .damage = 1, .told = 7};
	PT_CHECK((lines(acts(quake)) == Said{{kUses, kUsesMove}, {kBattle, 448}}));

	sim::battle::Turn lands;
	lands.actions = {{.battler = 0, .target = 1, .move = kMove, .hit = true, .damage = 2, .foreseen = true}};
	lands.ends = {{.kind = sim::battle::Turn::EndStep::Kind::Foreseen, .battler = 1},
				  {.kind = sim::battle::Turn::EndStep::Kind::Uproar, .battler = 0, .hp = 10, .count = 0}};
	PT_CHECK((lines(lands) == Said{{kBattle, 476}, {kBattle, 314}}));
	lands.actions[0].hit = false;
	lands.ends[1].count = 2;
	PT_CHECK(lines(lands).front().second == 476 && lines(lands).size() == 3 && lines(lands).back().second == 311);
}

// Present's heal plays the script's second form; its harm, a miss and a substitute's hit the first.
void presents() {
	auto d = data();
	d.moves[kMove].effect = static_cast<std::uint16_t>(std::to_underlying(Effect::Present));
	apps::MoveSounds sounds;
	sounds.fill(std::vector<std::vector<formats::move_animation::Sound>>(kMove + 1));
	const auto second = [&](const Action &action) {
		const auto beat = apps::battle_parts::picturesFor(&sounds, {}, d, action);
		return beat && beat->entry == 1;
	};
	const Action heals{.battler = 0, .target = 1, .move = kMove, .hit = true};
	Action harms = heals, misses = heals, blocked = heals;
	harms.damage = 3;
	misses.hit = false;
	blocked.decoy = Action::Decoy::Hit;
	PT_CHECK(second(heals) && !second(harms) && !second(misses) && !second(blocked));
}

void holds() {
	PT_CHECK(told(Effect::Trap, 0, {.holds = true}, kWrap).lines == Lines{251});
	PT_CHECK(told(Effect::Trap, 1, {.holds = true}, kWrap).lines == Lines{249});
	PT_CHECK(told(Effect::Trap, 0, {.holds = true}, kFireSpin).lines == Lines{243});
	PT_CHECK(told(Effect::Trap, 0, {}, kWrap).lines.empty());
}

void costs() {
	const std::uint16_t own = battle(sim::battle::Kind::Wild).battlers[0].hp;
	const auto less = [&](int by) { return Lines{static_cast<std::uint16_t>(own + by)}; };
	const Told recoil = told(Effect::Recoil, 0, {.damage = 9, .recoiled = 3});
	PT_CHECK(recoil.lines == Lines{279} && recoil.drains == less(-3));
	const Told drain = told(Effect::Drain, 0, {.damage = 4, .drained = 2});
	PT_CHECK(drain.lines == Lines{83} && drain.drains == less(2));
	PT_CHECK(told(Effect::Drain, 0, {.damage = 4, .recoiled = 2, .oozed = true}).lines == Lines{720});
	// Rapid Spin's user gets free, and blows away its seed and what lies on its side.
	PT_CHECK((told(Effect::RapidSpin, 0, {.blown = {{kWrap, 1}, {kSeed}}}).lines == Lines{460, 466}));
	PT_CHECK(told(Effect::RapidSpin, 1, {.blown = {{kRocks}}}).lines == Lines{467});
	const Told heal = told(Effect::Recover, 0, {.drained = 2});
	PT_CHECK(heal.lines == Lines{184} && heal.drains == less(2));
	// A Ghost's Curse has its line, another's none.
	PT_CHECK(told(Effect::Curse, 0, {.recoiled = 2}).lines == Lines{418} && told(Effect::Curse, 0).lines.empty());
	// The user falls by its own recoil.
	const Told falls = told(Effect::Recoil, 0, {.damage = 9, .recoiled = own}), blast = told(Effect::Selfdestruct, 0, {.damage = 9, .spent = true});
	PT_CHECK((falls.lines == Lines{279, 30}) && falls.drains == Lines{0} && blast.lines == Lines{30} && blast.drains == Lines{0});
}

// A hit a substitute takes says so and drains no HP; one that ends it then says that too.
// A substitute's doll through a turn's beats: it stands from Substitute's end, steps aside for its owner's next move, and the
// battle after the turn has the last word.
void dolls() {
	using Kind = Beat::Kind;
	using apps::Doll;
	const auto pictures = [](std::uint8_t by, std::uint32_t move) { return Beat{.kind = Kind::Pictures, .side = by, .number = move}; };
	const Beat end{.kind = Kind::PicturesEnd};
	const auto told = [](const std::deque<Beat> &beats) {
		std::vector<std::pair<Kind, std::uint32_t>> out;
		for (const Beat &b : beats) {
			if (b.kind != Kind::Wait && b.kind != Kind::Sound) {
				out.emplace_back(b.kind, b.number);
			}
		}
		return out;
	};
	using Seen = std::vector<std::pair<Kind, std::uint32_t>>;
	const auto stands = std::to_underlying(Doll::Stands), aside = std::to_underlying(Doll::Aside), none = std::to_underlying(Doll::None);
	auto after = std::optional(battle(sim::battle::Kind::Wild));
	after->battlers[1].condition |= sim::battle::kSubstitute;
	std::array<Doll, 2> before{};
	const Beat held{.kind = Kind::Wait, .frames = 100};	 // after the last sound
	std::deque<Beat> beats{pictures(1, 164), held, end, pictures(1, 33), held, end, pictures(0, 33), held, end};
	apps::battle_parts::playDolls(beats, before, after);
	PT_CHECK(told(beats) == (Seen{{Kind::Pictures, 164}, {Kind::PicturesEnd, 0}, {Kind::Doll, stands}, {Kind::Scene, 16}, {Kind::Doll, aside}, {Kind::Scene, 15},
								  {Kind::Pictures, 33}, {Kind::PicturesEnd, 0}, {Kind::Scene, 16}, {Kind::Doll, stands}, {Kind::Scene, 15},
								  {Kind::Pictures, 33}, {Kind::PicturesEnd, 0}}));
	// Its owner's move alone goes on soon after its last command, with no hold.
	PT_CHECK(std::ranges::count_if(beats, [](const Beat &b) { return b.kind == Kind::Wait && b.frames == 100; }) == 2);
	PT_CHECK(std::ranges::count_if(beats, [](const Beat &b) { return b.kind == Kind::PicturesEnd && b.entry == 4; }) == 1);
	// Without the scene it stands at the turn's end; and the one that leaves the field by its move has none come back.
	beats.clear();
	apps::battle_parts::playDolls(beats, before, after);
	PT_CHECK(told(beats) == (Seen{{Kind::Doll, stands}}));
	before[1] = Doll::Stands;
	beats = {pictures(1, 19), end, {.kind = Kind::Away, .side = 1, .number = 1}};
	apps::battle_parts::playDolls(beats, before, after);
	PT_CHECK(told(beats) == (Seen{{Kind::Scene, 16}, {Kind::Doll, aside}, {Kind::Scene, 15}, {Kind::Pictures, 19}, {Kind::PicturesEnd, 0}, {Kind::Away, 1}}));
	// It breaks: the battler is out of sight from the fade's end until it slides in. A newcomer has none.
	after->battlers[1].condition = 0;
	beats.clear();
	apps::battle_parts::fadeDoll(beats, 1, 36);
	apps::battle_parts::playDolls(beats, before, after);
	PT_CHECK(told(beats) == (Seen{{Kind::Scene, 26}, {Kind::Away, 1}, {Kind::Doll, none}, {Kind::Away, 0}, {Kind::Scene, 15}}));
	beats = {{.kind = Kind::Enter, .side = 1}};
	apps::battle_parts::playDolls(beats, before, after);
	PT_CHECK(beats.size() == 1);
	beats.clear();
	apps::battle_parts::playDolls(beats, before, std::nullopt);
	PT_CHECK(beats.empty());
}

void decoys() {
	auto d = data();
	const auto state = battle(sim::battle::Kind::Wild);
	const auto words = text();
	const apps::Pacing pacing;
	const auto lines = [&](std::uint8_t by, Action::Decoy decoy, std::uint32_t factor = 100) {
		apps::BattleScreen s = apps::openBattle(state, d, words, {});
		s.beats.clear();
		std::array<std::uint16_t, 2> hp{state.battlers[0].hp, state.battlers[1].hp};
		const auto before = hp;
		apps::battle_parts::tellHit(apps::battle_parts::tellerOf(s, words, pacing),
									{.battler = by, .target = static_cast<std::uint8_t>(by ^ 1), .hit = true, .decoy = decoy}, factor, hp, [] {});
		Lines out;
		for (const Beat &b : s.beats) {
			PT_CHECK(b.kind != Beat::Kind::Drain);
			if (b.kind == Beat::Kind::Line) {
				out.push_back(b.entry);
			}
		}
		PT_CHECK(hp == before);
		return out;
	};
	PT_CHECK(lines(1, Action::Decoy::Hit) == Lines{354} && lines(0, Action::Decoy::Hit) == Lines{355});
	PT_CHECK((lines(0, Action::Decoy::Gone) == Lines{355, 358} && lines(1, Action::Decoy::Hit, 200) == Lines{354, 780}));
}

// Rough Skin's and Aftermath's cost, told of the holder and the mover; true at the mover's last HP.
void touches() {
	auto d = data();
	const auto state = battle(sim::battle::Kind::Trainer);
	const auto words = text();
	const apps::Pacing pacing;
	const auto cost = [&](std::uint8_t mover, sim::battle::Ability ability, std::uint16_t left) {
		apps::BattleScreen s = apps::openBattle(state, d, words, {});
		s.beats.clear();
		std::array<std::uint16_t, 2> hp{state.battlers[0].hp, state.battlers[1].hp};
		sim::battle::Turn turn;
		turn.touchLosses.push_back({.action = 1, .battler = mover, .by = static_cast<std::uint8_t>(mover ^ 1),
									.ability = std::to_underlying(ability), .hp = left});
		const auto teller = apps::battle_parts::tellerOf(s, words, pacing);
		PT_CHECK(!apps::battle_parts::tellTouchLosses(teller, turn, 0, hp) && s.beats.empty());
		PT_CHECK(apps::battle_parts::tellTouchLosses(teller, turn, 1, hp) == (left == 0));
		PT_CHECK(s.beats.size() == 2 && s.beats[0].kind == Beat::Kind::Drain && s.beats[0].side == mover && s.beats[0].hp == left);
		PT_CHECK(hp[mover] == left && s.beats[1].ability == std::to_underlying(ability) && s.beats[1].other == mover);
		return s.beats[1].entry;
	};
	PT_CHECK(cost(0, sim::battle::Ability::RoughSkin, 5) == 677 && cost(1, sim::battle::Ability::RoughSkin, 5) == 674);
	PT_CHECK(cost(0, sim::battle::Ability::Aftermath, 0) == 1104 && cost(1, sim::battle::Ability::Aftermath, 5) == 1101);
}

}  // namespace

void begun() {
	tricks();
	fallsInOrder();
	begins();
	takes();
	holds();
	presents();
	costs();
	decoys();
	dolls();
	touches();
	inTurns();
}

}  // namespace pt::battle_screen_test
