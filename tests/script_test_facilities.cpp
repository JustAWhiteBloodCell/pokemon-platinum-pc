// The Battle Hall's, Castle's and Arcade's counters on scripts built here (script_test.cpp runs them;
// tools/harness/script_frontier_counters.py).

#include <initializer_list>
#include <memory>
#include <utility>

#include "script_test_parts.h"

namespace {

using script::TeamPickAsk, script::TeamRule;

constexpr std::uint16_t kHall = 716, kHallPicked = 720, kCastle = 722, kCastlePicked = 724, kArcade = 729,
						kArcadePicked = 731, kList = 734, kRewards = 804, kWins = 806, kLeader = 810;
constexpr std::uint16_t kOut = 0x4050, kUntouched = 0x7777;

// One command and its operands, then the end.
Blob scriptOf(std::initializer_list<std::uint16_t> ops) {
	Builder b(1);
	b.entry(0);
	for (const std::uint16_t op : ops) {
		b.u16(op);
	}
	b.op(cmd::end);
	return b.done();
}

script::ScriptState untouched() {
	script::ScriptState s;
	for (std::uint16_t i = 0; i < 3; ++i) {
		PT_CHECK(script::setVariable(s, static_cast<std::uint16_t>(kOut + i), kUntouched));
	}
	return s;
}

// The first variable after `ops` ran whole in one step; none when the script stopped or waits.
std::optional<int> answer(std::initializer_list<std::uint16_t> ops, const script::Input &in,
						  script::ScriptState s = untouched()) {
	const auto commands = script::Commands::engine();
	const Blob file = scriptOf(ops);
	if (!script::start(s, one(file), {0, 0, 0}) || !script::step(s, commands, one(file), in) || !s.contexts.empty()) {
		return std::nullopt;
	}
	return script::variable(s, kOut).value_or(0);
}

constexpr std::array<std::uint16_t, 1> kBarred{150};

void mayEnter() {
	using Party = std::vector<std::pair<std::uint16_t, std::uint8_t>>;
	const auto can = [](std::uint16_t command, std::uint16_t v, const Party &party) {
		script::Input in;
		in.frontierBanned = kBarred;
		in.partySpecies.emplace();
		in.partyLevels.emplace();
		for (const auto &[species, level] : party) {
			in.partySpecies->push_back(species);
			in.partyLevels->push_back(level);
		}
		return answer({command, 0, v, kOut}, in);
	};
	const Party three{{387, 30}, {390, 30}, {393, 30}}, same{{387, 30}, {387, 31}}, low{{387, 30}, {387, 29}};
	PT_CHECK(can(kHall, 1, three) == 1 && can(kHall, 2, three) == 0 && can(kHall, 3, three) == 1);
	PT_CHECK(can(kHall, 1, same) == 1 && can(kHall, 2, same) == 1 && can(kHall, 3, same) == 0);
	PT_CHECK(can(kHall, 1, low) == 1 && can(kHall, 2, low) == 0);
	PT_CHECK(can(kHall, 1, {{387, 29}}) == 0 && can(kHall, 1, {{150, 50}, {0, 0}}) == 0);
	for (const std::uint16_t command : {kCastle, kArcade}) {
		PT_CHECK(can(command, 2, three) == 1 && can(command, 3, three) == 1 && can(command, 4, three) == 0);
		PT_CHECK(can(command, 2, same) == 0 && can(command, 2, {{150, 50}, {387, 5}}) == 0);
		// A value past the sizes asks for a team of 4.
		const Party four{{387, 5}, {390, 5}, {393, 5}, {396, 5}};
		PT_CHECK(can(command, 0, three) == 0 && can(command, 0, four) == 1 && can(command, 1, four) == 1);
		PT_CHECK(can(command, 4, four) == 1 && can(command, 5, four) == 0);
		PT_CHECK(!answer({command, 0, 3, kOut}, {}));
	}
}

void streaks() {
	script::Input in;
	in.hallBits = 0b001;
	in.castleBits = 0b010;
	in.arcadeBits = 0b100;
	in.frontierRecords.emplace();
	for (std::size_t id = 0; id < in.frontierRecords->size(); ++id) {
		(*in.frontierRecords)[id] = static_cast<std::uint16_t>(1000 + id);
	}
	for (std::uint16_t kind = 0; kind < 3; ++kind) {
		PT_CHECK(answer({kHall, 1, kind, kOut}, in) == (kind == 0 ? 1 : 0));
		PT_CHECK(answer({kCastle, 1, kind, kOut}, in) == (kind == 1 ? 1 : 0));
		PT_CHECK(answer({kArcade, 1, kind, kOut}, in) == (kind == 2 ? 1 : 0));
		PT_CHECK(answer({kHall, 2, kind, kOut}, in) == 1000 + 0x24 + 12 * kind);
		// Mode 3 clears what 721, 725 and 732 clear, and a streak won in this play too.
		for (const auto &[counter, clear] : {std::pair{kHall, 721}, std::pair{kCastle, 725}, std::pair{kArcade, 732}}) {
			const auto commands = script::Commands::engine();
			const auto cleared = [&](const Blob &file) {
				script::ScriptState s = untouched();
				s.frontierClears.castleSet = s.frontierClears.arcadeSet = 0b111;
				PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
				PT_CHECK(s.contexts.empty() && script::variable(s, kOut) == kUntouched);
				return s;
			};
			const auto byMode = cleared(scriptOf({counter, 3, kind, kOut}));
			PT_CHECK(byMode == cleared(scriptOf({static_cast<std::uint16_t>(clear), kind})));
			PT_CHECK(counter == kHall || answer({counter, 1, kind, kOut}, in, byMode) == 0);
		}
	}
	PT_CHECK(!answer({kCastle, 2, 0, kOut}, in) && !answer({kArcade, 2, 0, kOut}, in) && !answer({kHall, 5, 0, kOut}, in));
	PT_CHECK(!answer({kHall, 1, 3, kOut}, in) && !answer({kHall, 3, 3, kOut}, in) && !answer({kHall, 1, 0, kOut}, {}));
	// 810: exactly 50, and the streak as this play left it.
	const auto leader = [&](std::uint16_t streak) {
		(*in.frontierRecords)[0x23] = streak;
		return answer({kLeader, kOut}, in);
	};
	PT_CHECK(leader(50) == 1 && leader(49) == 0 && leader(51) == 0 && !answer({kLeader, kOut}, {}));
}

void picks() {
	const auto commands = script::Commands::engine();
	struct Case {
		std::uint16_t open, kind, read;
		TeamPickAsk ask;
		std::vector<std::uint8_t> team;
		std::vector<std::uint16_t> out;
	};
	const TeamPickAsk hall{1, 100, 30, TeamRule::Hall}, pair{2, 100, 30, TeamRule::Hall};
	const TeamPickAsk three{3, 100, 0, TeamRule::Facility}, two{2, 100, 0, TeamRule::Facility};
	const std::vector<Case> cases{{kHall, 0, kHallPicked, hall, {1}, {1, 0, kUntouched}},
								  {kHall, 1, kHallPicked, pair, {0, 2}, {0, 2, kUntouched}},
								  {kHall, 2, kHallPicked, hall, {}, {0xFF, kUntouched, kUntouched}},
								  {kCastle, 0, kCastlePicked, three, {0, 1, 4}, {0, 1, 4}},
								  {kCastle, 1, kCastlePicked, three, {}, {0xFF, kUntouched, kUntouched}},
								  {kCastle, 2, kCastlePicked, two, {1, 4}, {1, 4, 0}},
								  {kArcade, 0, kArcadePicked, three, {4, 0, 1}, {4, 0, 1}},
								  {kArcade, 3, kArcadePicked, two, {1, 4}, {1, 4, 0}}};
	for (const Case &k : cases) {
		Builder b(1);
		b.entry(0);
		b.u16(k.open).u16(4).u16(k.kind).u16(0x8004).u16(k.read).u16(kOut).u16(kOut + 1);
		if (k.read != kHallPicked) {
			b.u16(kOut + 2);
		}
		b.op(cmd::end);
		const Blob file = b.done();
		script::ScriptState s = untouched();
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK(s.teamPickScreen == k.ask && script::load(script::save(s)) == s);
		PT_CHECK(script::step(s, commands, one(file)) && s.teamPickScreen);
		PT_CHECK(script::teamPicked(s, k.team.empty() ? std::nullopt : std::optional(k.team)));
		PT_CHECK(script::step(s, commands, one(file)) && s.contexts.empty() && !s.teamPick);
		for (std::uint16_t i = 0; i < k.out.size(); ++i) {
			PT_CHECK(script::variable(s, static_cast<std::uint16_t>(kOut + i)) == k.out[i]);
		}
	}
	PT_CHECK(!answer({kHallPicked, kOut, kOut + 1}, {}));
}

// The extra save data with `cells` (kind, species, wins).
struct Extra {
	std::unique_ptr<script::HallCells> cells = std::make_unique<script::HallCells>();
	script::Input in;
	Extra(std::initializer_list<std::array<std::uint16_t, 3>> wins) {
		for (const auto &[kind, species, count] : wins) {
			(*cells)[kind][species] = count;
		}
		in.extraSaveMade = true;
		in.hallCells = cells.get();
	}
};

void wins() {
	const Extra some{{0, 0, 3}, {1, 0, 50}, {2, 0, 700}, {0, 492, 2000}, {0, 493, 9}};
	PT_CHECK(answer({kWins, kOut}, some.in) == 2003);
	const Extra many{{0, 1, 9999}, {0, 2, 9999}};
	PT_CHECK(answer({kWins, kOut}, many.in) == 10000);
	script::Input none = many.in;
	none.extraSaveMade = false;
	PT_CHECK(answer({kWins, kOut}, none) == 0 && !answer({kWins, kOut}, {}));
}

void speciesList() {
	const auto commands = script::Commands::engine();
	const std::array<std::vector<std::uint16_t>, 2> lists{std::vector<std::uint16_t>{460, 63, 359, 142},
														   std::vector<std::uint16_t>{1, 493}};
	const Extra extra{{1, 63, 1}, {1, 142, 7}, {1, 493, 1}, {0, 460, 1}, {1, 62, 1}};
	script::Input in = extra.in;
	in.nameGroups = lists;
	const auto shown = [&](std::uint16_t kind, std::uint16_t group, const script::Input &input) {
		const Blob file = scriptOf({kList, kind, group, kOut, kOut + 1, kOut + 2});
		script::ScriptState s;
		std::vector<std::uint16_t> rows;
		if (script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), input) && s.menu) {
			PT_CHECK(s.menu->shown && s.menu->list && s.menu->speciesNames && script::load(script::save(s)) == s);
			PT_CHECK(script::variable(s, kOut) == script::kMenuAsking);
			for (const script::MenuOption &o : s.menu->options) {
				rows.push_back(o.value);
			}
		}
		return rows;
	};
	using Rows = std::vector<std::uint16_t>;
	PT_CHECK((shown(1, 0, in) == Rows{63, 142, script::kMenuCancelled}));
	PT_CHECK((shown(0, 0, in) == Rows{460, script::kMenuCancelled}));
	PT_CHECK((shown(1, 1, in) == Rows{493, script::kMenuCancelled}));
	PT_CHECK(shown(3, 0, in).empty() && shown(0, 2, in).empty());
	script::Input none = in;
	none.extraSaveMade = false;
	PT_CHECK((shown(1, 0, none) == Rows{script::kMenuCancelled}));
	// Down and A pick the second row, and the place is written back.
	const Blob file = scriptOf({kList, 1, 0, kOut, kOut + 1, kOut + 2});
	script::ScriptState s;
	PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
	const auto run = [&](std::uint16_t pressed, int frames) {
		script::Input now = in;
		now.pressed = pressed;
		for (int f = 0; f < frames; ++f) {
			PT_CHECK(script::step(s, commands, one(file), now));
			now.pressed = 0;
		}
	};
	run(0, script::kMenuDeaf);
	run(script::pad::down, 1);
	run(script::pad::a, script::kMenuAfter + 2);
	PT_CHECK(s.contexts.empty() && script::variable(s, kOut) == 142);
	PT_CHECK(script::variable(s, kOut + 1) == 0 && script::variable(s, kOut + 2) == 1);
}

// 804 on a table of three rows: P from 0x4051, R in 0x4050.
void rewards() {
	const auto commands = script::Commands::engine();
	constexpr std::array<script::HallReward, 3> kRows{{{10, 1}, {30, 3}, {50, 5}}};
	const std::vector<std::uint32_t> caps(script::kRecordCount, 999999);
	struct Case {
		std::uint16_t wins, paid, answer, paidAfter;
		std::array<std::uint32_t, 4> told;
	};
	constexpr std::array<Case, 10> kCases{{{0, 0, 0, 0, {0, 10, 10, 0}},
										  {9, 0, 2, 0, {9, 10, 10, 0}},
										  {10, 0, 1, 1, {10, 10, 30, 1}},
										  {10, 1, 2, 1, {10, 10, 30, 0}},
										  {30, 2, 2, 2, {30, 10, 50, 0}},
										  {30, 0, 1, 2, {30, 30, 50, 4}},
										  {60, 0, 1, 3, {60, 50, 50, 9}},
										  {60, 2, 1, 3, {60, 50, 50, 5}},
										  {60, 3, 3, 3, {60, 0, 0, 0}},
										  {0, 3, 0, 3, {0, 10, 50, 0}}}};
	Builder b(1);
	b.entry(0);
	b.op(kRewards).u8(1).u8(2).u8(3).u8(4).u16(kOut + 1).u16(kOut).op(cmd::end);
	const Blob file = b.done();
	const auto ran = [&](script::ScriptState &s, const script::Input &in) {
		return script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in) && s.contexts.empty();
	};
	for (const Case &k : kCases) {
		Extra extra{{0, 5, k.wins}, {1, 5, 100}};
		extra.in.hallRewards = kRows;
		extra.in.recordCaps = caps;
		extra.in.battlePoints = 100;
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, kOut + 1, k.paid) && ran(s, extra.in));
		PT_CHECK(script::variable(s, kOut) == k.answer && script::variable(s, kOut + 1) == k.paidAfter);
		PT_CHECK(s.pointsNow.value_or(100) == 100 + k.told[3] && s.records[0x44] == k.told[3]);
		for (std::size_t i = 0; i < (k.answer == 3 ? 1 : k.told.size()); ++i) {
			PT_CHECK(s.buffers[i + 1] == script::Text::PaddedNumber && s.bufferNumbers[i + 1].value == k.told[i]);
		}
		PT_CHECK(script::load(script::save(s)) == s);
		// With the extra save data not made: 0, and nothing else.
		extra.in.extraSaveMade = false;
		script::ScriptState none;
		PT_CHECK(ran(none, extra.in) && script::variable(none, kOut) == 0 && none.buffers[1] == script::Text::None);
	}
}

}  // namespace

void facilities() {
	mayEnter();
	streaks();
	picks();
	wins();
	speciesList();
	rewards();
}
