// What held items say on the battle screens (docs/design/battle-view.md, Held items).

#include <array>
#include <cstdint>
#include <vector>

#include "apps/battle_screen_held.h"
#include "battle_screen.h"
#include "rom_fixture.h"
#include "sim/battle/turn.h"

namespace pt::battle_screen_test {

namespace {

using sim::battle::HeldNote;
using Kind = HeldNote::Kind;
using Numbers = std::vector<std::uint16_t>;

constexpr std::uint16_t kItem = 1, kTackle = 33;
constexpr std::uint16_t kFell = 30;

struct Shown {
	Numbers lines, sounds, drains;
	std::vector<Beat> beats;
};

Shown shownOf(const std::deque<Beat> &beats) {
	Shown out;
	for (const Beat &b : beats) {
		out.beats.push_back(b);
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

Shown told(HeldNote note, bool scene = true) {
	apps::Pacing pacing;
	pacing.move = scene ? pacing.move : pacing.moveNoScene;
	const auto words = text();
	apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), data(), words, pacing);
	s.beats.clear();
	note.item = kItem;
	std::array<std::uint16_t, 2> hp{9, 9};
	apps::battle_parts::tellHeld(apps::battle_parts::tellerOf(s, words, pacing), note, hp);
	return shownOf(s.beats);
}

// Each kind has its line, by the holder's form, after the sounds of an item used and its bar.
void kinds() {
	const Numbers used{2026, 2026, 1807};
	struct Row {
		HeldNote note;
		Numbers lines, more{}, drains{};
	};
	const std::array rows{
		Row{{.kind = Kind::GoesFirst}, {}},
		Row{{.kind = Kind::HangsOn}, {912}},
		Row{{.kind = Kind::HangsOn, .battler = 1}, {913}},
		Row{{.kind = Kind::Weakens, .battler = 1, .what = kTackle}, {1131}},
		Row{{.kind = Kind::Heals, .hp = 10}, {908}, {}, {10}},
		Row{{.kind = Kind::Hurts, .hp = 4}, {1132}, {}, {4}},
		Row{{.kind = Kind::Poisons}, {1168}, {1979, 1979, 1979}},
		Row{{.kind = Kind::Burns, .battler = 1}, {1172}, {2010}},
		Row{{.kind = Kind::Raises, .what = sim::battle::Attack, .amount = 1}, {756}, {2059}},
		Row{{.kind = Kind::Raises, .battler = 1, .what = sim::battle::Attack, .amount = 2}, {760}, {2059}},
		Row{{.kind = Kind::Restores}, {905}},
		Row{{.kind = Kind::Pumps}, {597}},
		Row{{.kind = Kind::Refills, .what = kTackle}, {902}},
		Row{{.kind = Kind::Feeds, .hp = 11}, {899}, {}, {11}},
		Row{{.kind = Kind::Hastens, .battler = 1}, {1255}},
		Row{{.kind = Kind::Charges}, {1251}},
		Row{{.kind = Kind::Aims}, {1157}},
		Row{{.kind = Kind::Frees, .battler = 1}, {894}},
		Row{{.kind = Kind::Stings, .hp = 4, .other = 1}, {1161}, {}, {4}},
		Row{{.kind = Kind::Stings, .battler = 1, .hp = 4, .other = 0}, {1163}, {}, {4}},
		Row{{.kind = Kind::Endears, .other = 1}, {1151}},
		Row{{.kind = Kind::Endears, .battler = 1, .other = 0}, {1153}},
		Row{{.kind = Kind::Feeds, .hp = 11, .what = 3}, {899, 594}, {}, {11}},
		Row{{.kind = Kind::Feeds, .hp = 11, .what = 3, .amount = 1}, {899, 594, 156}, {2001, 2001, 2001, 2001}, {11}},
	};
	for (const Row &row : rows) {
		const Shown shown = told(row.note);
		Numbers sounds = used;
		sounds.insert(sounds.end(), row.more.begin(), row.more.end());
		PT_CHECK(shown.lines == row.lines && shown.sounds == sounds && shown.drains == row.drains);
		PT_CHECK(told(row.note, false).lines == row.lines);
	}
	PT_CHECK(told({.kind = Kind::Heals, .hp = 10}, false).sounds.empty());
	// Life Orb's cost has no line and no animation; a holder that falls says so.
	const Shown cost = told({.kind = Kind::Costs, .hp = 4});
	PT_CHECK(cost.lines.empty() && cost.sounds.empty() && cost.drains == Numbers{4});
	PT_CHECK((told({.kind = Kind::Hurts, .hp = 0}).lines == Numbers{1132, kFell}));
}

// A run that Run Away or a Smoke Ball made sure of names it, the ability before the item.
void slips() {
	struct Row {
		std::uint8_t ability;
		sim::battle::HoldEffect frees;
		std::uint16_t line;
	};
	constexpr auto away = std::to_underlying(sim::battle::Ability::RunAway);
	using enum sim::battle::HoldEffect;
	for (const Row &row : {Row{0, None, 781}, Row{0, SmokeBall, 782}, Row{away, None, 783}, Row{away, SmokeBall, 783}, Row{0, ShedShell, 781}}) {
		auto state = battle(sim::battle::Kind::Wild);
		state.battlers[0].ability = row.ability;
		state.battlers[0].item = kItem;
		apps::BattleScreen s = apps::openBattle(state, data(), text(), {});
		s.beats.clear();
		s.bars.frees = row.frees;
		sim::battle::Turn turn;
		turn.ran = true;
		apps::playTurn(s, turn, std::nullopt, sim::wild::Outcome::Ran, data(), text(), {});
		PT_CHECK(shownOf(s.beats).lines == Numbers{row.line});
	}
}

// What fills the lines' places.
void names() {
	const auto lineOf = [](const HeldNote &note) {
		for (const Beat &b : told(note).beats) {
			if (b.kind == Beat::Kind::Line) {
				return b;
			}
		}
		return Beat{};
	};
	const Beat weakens = lineOf({.kind = Kind::Weakens, .battler = 1, .what = kTackle});
	PT_CHECK(weakens.item == kItem && weakens.move == kTackle && weakens.moveFirst);
	const Beat refills = lineOf({.kind = Kind::Refills, .what = kTackle});
	PT_CHECK(refills.item == kItem && refills.otherMove == kTackle && !refills.moveFirst);
	PT_CHECK(lineOf({.kind = Kind::Raises, .what = sim::battle::Speed, .amount = 1}).stat == sim::battle::Speed);
	PT_CHECK(told({.kind = Kind::Charges, .what = 1}).sounds.empty());  // its user is away
	// An item and a move with no battler: the item is first.
	auto words = text();
	words.items.resize(2);
	// Two battlers and an item: the other's name and the item, the item first for who falls in love.
	const std::vector<std::uint16_t> other{9};
	for (const bool love : {false, true}) {
		const Beat both = lineOf({.kind = love ? Kind::Endears : Kind::Stings, .hp = 4, .other = 1});
		apps::MessageBuffers named;
		apps::battle_parts::laterBuffers(named, both, words, [&](std::uint8_t b) { return b == 1 ? other : std::vector<std::uint16_t>{}; });
		PT_CHECK(named[love ? 2 : 1] == other && named[love ? 1 : 2] == apps::battle_parts::itemName(words, kItem));
	}
	words.movesInLines.resize(kTackle + 1u);
	apps::MessageBuffers buffers;
	buffers[0] = {7};
	buffers[1] = apps::battle_parts::secondBuffer(weakens, words);
	apps::battle_parts::laterBuffers(buffers, weakens, words, [](std::uint8_t) { return std::vector<std::uint16_t>{}; });
	PT_CHECK(buffers[0] == apps::battle_parts::itemName(words, kItem));
}

// A turn in which the foe's item acts within the hit: a berry tells before the bar moves, a Focus item after it. What is
// told after an action comes after it.
void inATurn() {
	const auto shown = [](const std::vector<HeldNote> &struck, const std::vector<HeldNote> &after) {
		const apps::Pacing pacing;
		const auto d = data();
		const auto state = battle(sim::battle::Kind::Wild);
		apps::BattleScreen s = apps::openBattle(state, d, text(), pacing);
		s.beats.clear();
		sim::battle::Turn turn;
		const std::uint16_t damage = static_cast<std::uint16_t>(state.battlers[1].hp - 1);
		turn.actions = {{.battler = 0, .target = 1, .move = kTackle, .hit = true, .damage = damage}};
		for (const HeldNote &n : struck) {
			turn.halts.push_back({.kind = sim::battle::Halt::Kind::Item, .battler = n.battler, .before = 0, .held = n});
		}
		for (const HeldNote &n : after) {
			turn.halts.push_back({.kind = sim::battle::Halt::Kind::Item, .battler = n.battler, .before = 1, .held = n});
		}
		auto end = state;
		end.battlers[1].hp = 1;
		apps::playTurn(s, turn, end, std::nullopt, d, text(), pacing);
		Numbers out;  // the lines, and 1 for a bar
		for (const Beat &b : s.beats) {
			if (b.kind == Beat::Kind::Line) {
				out.push_back(b.entry);
			} else if (b.kind == Beat::Kind::Drain) {
				out.push_back(1);
			}
		}
		return out;
	};
	const HeldNote weakens{.kind = Kind::Weakens, .battler = 1, .item = kItem, .what = kTackle};
	const HeldNote hangs{.kind = Kind::HangsOn, .battler = 1, .item = kItem}, pumps{.kind = Kind::Pumps, .battler = 1, .item = kItem};
	PT_CHECK((shown({weakens}, {}) == Numbers{3 * kTackle, 1131, 1}));
	PT_CHECK((shown({hangs}, {pumps}) == Numbers{3 * kTackle, 1, 913, 598}));
}

// What Knock Off, Bug Bite and Pluck say of the target's item.
void takenLines() {
	const auto entryOf = [](sim::battle::Action action, bool knocked) {
		const auto words = text();
		const apps::Pacing pacing;
		apps::BattleScreen s = apps::openBattle(battle(sim::battle::Kind::Wild), data(), words, pacing);
		s.beats.clear();
		apps::battle_parts::tellTaken(apps::battle_parts::tellerOf(s, words, pacing), action, knocked);
		return shownOf(s.beats).lines;
	};
	using Action = sim::battle::Action;
	const Action mine{.battler = 0, .target = 1, .taken = Action::Taken{.item = kItem}};
	const Action theirs{.battler = 1, .target = 0, .taken = Action::Taken{.item = kItem}};
	const Action kept{.battler = 0, .target = 1, .taken = Action::Taken{.item = kItem, .kept = true}};
	PT_CHECK(entryOf(mine, true) == Numbers{553} && entryOf(theirs, true) == Numbers{555});
	PT_CHECK(entryOf(mine, false) == Numbers{1141} && entryOf(theirs, false) == Numbers{1142});
	PT_CHECK(entryOf(kept, true) == Numbers{715} && entryOf(kept, false) == Numbers{715});
}

}  // namespace

void heldLines() {
	kinds();
	slips();
	names();
	inATurn();
	takenLines();
}

}  // namespace pt::battle_screen_test
