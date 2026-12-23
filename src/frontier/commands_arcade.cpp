// The Battle Arcade's Frontier commands (docs/re/frontier-arcade.md): the ones the engine plays, on the scene's work
// block (State::arcade). 187 and 188 (the battle), 195 and 197 (the board and its panel), 196 (the foe's opening
// line), 193, 194 and 200 (the link) are not played yet.

#include <algorithm>
#include <array>
#include <format>

#include "frontier/arcade.h"
#include "frontier/commands.h"
#include "frontier/facility.h"
#include "script/command_parts.h"

namespace pt::frontier {

namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

constexpr std::uint16_t kHeal = 57, kAddRecord = 73, kStopSound = 86, kItemWord = 121, kMake = 184, kNewSet = 185,
						kFree = 186, kFoeParty = 189, kNextFoe = 190, kCases = 191, kResult = 192, kItemMark = 198;
constexpr std::uint16_t kMost = 9999, kMostSets = 8, kSetBattles = 7;
constexpr std::uint8_t kSides = 2;

Result<ArcadeWork *> work(Machine &m) {
	if (!m.state().arcade) {
		return fail(std::format("{}: there is no Arcade work block (184 makes it)", m.command()));
	}
	return &*m.state().arcade;
}

template <std::size_t N>
Result<std::array<std::uint16_t, N>> values(Machine &m) {
	std::array<std::uint16_t, N> out{};
	for (std::uint16_t &v : out) {
		auto read = m.value();
		if (!read) {
			return std::unexpected(read.error());
		}
		v = *read;
	}
	return out;
}

// 57: the real party healed (HP, PP and status), as the field's 334 heals it; the Arcade's copies are not.
Result<Flow> onHeal(Machine &m) {
	m.field().heal = true;
	return Flow::Continue;
}

// 73 (h record, x amount): game record `record` gains the amount, up to its cap.
Result<Flow> onAddRecord(Machine &m) {
	auto id = m.u16();
	auto amount = id ? m.value() : std::unexpected(id.error());
	if (!amount) {
		return std::unexpected(amount.error());
	}
	if (m.input() == nullptr) {
		return fail("73 needs the game records");
	}
	if (auto added = script::addToRecord(m.field(), *m.input(), "73", *id, *amount); !added) {
		return std::unexpected(Error{added.error().message});
	}
	return Flow::Continue;
}

// 86 (x sound): the sound stops at once, asked of whoever plays it as the field's 74 asks.
Result<Flow> onStopSound(Machine &m) {
	auto sound = m.value();
	if (!sound) {
		return std::unexpected(sound.error());
	}
	m.field().soundsStopped.push_back(*sound);
	return Flow::Continue;
}

// 121 (b slot, x item): the item's name in word slot `slot`.
Result<Flow> onItemWord(Machine &m) {
	auto slot = m.u8();
	auto item = slot ? m.value() : std::unexpected(slot.error());
	if (!item) {
		return std::unexpected(item.error());
	}
	if (*slot >= kWordSlots) {
		return fail(std::format("121: word slot {}", *slot));
	}
	m.state().words[*slot] = Word{WordKind::ItemName, *item, 0, 0};
	return Flow::Continue;
}

// 184 (x resume, x mode, x slot × 3, h V): the work block for a new challenge; V is the game's and is not written.
Result<Flow> onMake(Machine &m) {
	auto o = values<5>(m);
	auto v = o ? m.u16() : std::unexpected(o.error());
	if (!v) {
		return std::unexpected(v.error());
	}
	const auto [resume, mode, a, b, c] = *o;
	if (resume != 0) {
		return fail("184: a resumed Arcade challenge is not made");
	}
	constexpr std::uint16_t kSlots = 6;
	if (mode >= kArcadeModes || a >= kSlots || b >= kSlots || c >= kSlots) {
		return fail(std::format("184: mode {} and slots {}, {}, {}", mode, a, b, c));
	}
	const std::array<std::uint8_t, kArcadeTeam> slots{static_cast<std::uint8_t>(a), static_cast<std::uint8_t>(b),
													  static_cast<std::uint8_t>(c)};
	auto made = newArcade(m.field(), m.input(), static_cast<std::uint8_t>(mode), slots);
	if (!made) {
		return std::unexpected(made.error());
	}
	m.state().arcade = *made;
	return Flow::Continue;
}

// 185 (x resume): with 0, the set's trainers, first foe and board speed, drawn with the field generator.
Result<Flow> onNewSet(Machine &m) {
	auto resume = m.value();
	if (!resume) {
		return std::unexpected(resume.error());
	}
	if (*resume != 0) {
		return fail("185: an Arcade set rebuilt from the save is not made");
	}
	auto w = work(m);
	auto seed = w ? fieldSeedOf(m) : std::unexpected(w.error());
	if (!seed) {
		return std::unexpected(seed.error());
	}
	if (auto drawn = newArcadeSet(**w, **seed, *m.input()->towerSets); !drawn) {
		return std::unexpected(drawn.error());
	}
	return Flow::Continue;
}

Result<Flow> onFree(Machine &m) {
	if (auto w = work(m); !w) {
		return std::unexpected(w.error());
	}
	m.state().arcade.reset();
	return Flow::Continue;
}

// 189: the foe party at level 50 with no held item from the foe's records, which the work block keeps as they are.
Result<Flow> onFoeParty(Machine &m) {
	if (auto w = work(m); !w) {
		return std::unexpected(w.error());
	}
	return Flow::Continue;
}

Result<Flow> onNextFoe(Machine &m) {
	auto w = work(m);
	auto seed = w ? fieldSeedOf(m) : std::unexpected(w.error());
	if (!seed) {
		return std::unexpected(seed.error());
	}
	if (auto drawn = nextArcadeFoe(**w, **seed, *m.input()->towerSets); !drawn) {
		return std::unexpected(drawn.error());
	}
	return Flow::Continue;
}

// 192 (h V): V := 1 when the last battle was won, else 0.
Result<Flow> onResult(Machine &m) {
	auto w = work(m);
	auto out = w ? m.variable() : std::unexpected(w.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	**out = (*w)->won ? 1 : 0;
	return Flow::Continue;
}

// 198 (x side, x member, x on): a member's held-item mark shows or goes; a picture only, which the scene does not
// draw yet.
Result<Flow> onItemMark(Machine &m) {
	auto o = values<3>(m);
	if (!o) {
		return std::unexpected(o.error());
	}
	const auto [side, member, on] = *o;
	if (side >= kSides || member >= kArcadeTeam || on > 1) {
		return fail(std::format("198: side {}, member {}, {}", side, member, on));
	}
	return Flow::Continue;
}

// 191's cases (b case, x A, x B, h V), one handler each (frontier-arcade.md, 191's cases); a case with none is
// refused as it runs.
struct CaseArgs {
	Machine &m;
	ArcadeWork &w;
	std::uint16_t a, b;
	std::uint16_t &out;
};
using CaseHandler = Result<void> (*)(CaseArgs &);

// The cases that only change the scene's pictures (icons, marks, palettes, an effect), which it does not draw yet.
Result<void> picture(CaseArgs &) {
	return {};
}
Result<void> streak(CaseArgs &c) {
	c.out = c.w.streak;
	return {};
}
Result<void> raiseStreak(CaseArgs &c) {
	c.w.streak = std::min<std::uint16_t>(static_cast<std::uint16_t>(c.w.streak + 1), kMost);
	return {};
}
Result<void> panelPoints(CaseArgs &c) {
	constexpr std::uint8_t kOnePointPanel = 28;
	constexpr std::uint16_t kOne = 1, kThree = 3;
	c.out = c.w.panel == kOnePointPanel ? kOne : kThree;
	return {};
}
Result<void> nextBattle(CaseArgs &c) {
	c.out = ++c.w.battle;
	return c.w.battle <= kSetBattles ? Result<void>{} : fail("191 14: past the set's battles");
}
Result<void> firstItem(CaseArgs &c) {
	// The foe's three hold nothing until a panel gives them an item, and no panel is played yet.
	c.out = c.a == 0 ? c.w.party[0].item : 0;
	return {};
}
Result<void> panel(CaseArgs &c) {
	c.out = c.w.panel;
	return {};
}
Result<void> mode(CaseArgs &c) {
	c.out = c.w.mode;
	return {};
}
Result<void> foeLook(CaseArgs &c) {
	const std::size_t at = c.w.battle + kSetBattles * std::size_t{c.a};
	const script::Input *in = c.m.input();
	if (at >= c.w.trainers.size() || !in || !in->towerSets || !in->classLooks ||
		c.w.trainers[at] >= in->towerSets->trainers.size()) {
		return fail(std::format("191 20 {} needs the trainers and the classes' looks", c.a));
	}
	c.out = script::classLook(*in->classLooks, in->towerSets->trainers[c.w.trainers[at]].trainerClass);
	return {};
}
Result<void> lost(CaseArgs &c) {
	return storeArcade(c.m.field(), c.m.input(), c.w);
}
Result<void> setCleared(CaseArgs &c) {
	c.w.setWon = true;
	c.w.setsCleared = std::min<std::uint16_t>(static_cast<std::uint16_t>(c.w.setsCleared + 1), kMostSets);
	c.w.battle = 0;
	return storeArcade(c.m.field(), c.m.input(), c.w);
}
Result<void> battle(CaseArgs &c) {
	c.out = c.w.battle;
	return {};
}
Result<void> linked(CaseArgs &c) {
	c.out = 0;  // the modes with a partner are not made
	return {};
}
Result<void> setPoints(CaseArgs &c) {
	c.out = arcadeSetPoints(c.w);
	return {};
}
Result<void> noEffect(CaseArgs &c) {
	c.out = c.w.noEffect ? 1 : 0;
	return {};
}
Result<void> leaderNext(CaseArgs &c) {
	constexpr unsigned kSilver = 21, kGold = 49;
	const unsigned next = c.w.streak + 1u;
	c.out = c.w.mode != 0 ? 0 : next == kSilver ? 1 : next == kGold ? 2 : 0;
	return {};
}
Result<void> announced(CaseArgs &c) {
	c.out = c.w.announced ? 1 : 0;
	c.w.announced = true;
	return {};
}

struct Case {
	std::uint8_t id;
	CaseHandler handler;
};
constexpr std::array<Case, 33> kArcadeCases{{
	{4, streak},       {5, raiseStreak},  {11, picture},  {12, panelPoints}, {14, nextBattle}, {15, firstItem},
	{16, panel},       {17, mode},        {20, foeLook},  {21, lost},        {22, setCleared}, {23, battle},
	{25, picture},     {28, linked},      {29, picture},  {30, picture},     {31, picture},    {32, picture},
	{33, picture},     {34, picture},     {35, picture},  {36, picture},     {37, picture},    {39, picture},
	{41, picture},     {42, picture},     {43, picture},  {44, picture},     {45, setPoints},  {46, picture},
	{47, noEffect},    {48, leaderNext},  {51, announced},
}};

Result<Flow> onCases(Machine &m) {
	auto which = m.u8();
	auto a = which ? m.value() : std::unexpected(which.error());
	auto b = a ? m.value() : std::unexpected(a.error());
	auto out = b ? m.variable() : std::unexpected(b.error());
	auto w = out ? work(m) : std::unexpected(out.error());
	if (!w) {
		return std::unexpected(w.error());
	}
	const auto found = std::ranges::find(kArcadeCases, *which, &Case::id);
	if (found == kArcadeCases.end()) {
		return fail(std::format("191 {}: not played yet", *which));
	}
	CaseArgs args{m, **w, *a, *b, **out};
	if (auto done = found->handler(args); !done) {
		return std::unexpected(done.error());
	}
	return Flow::Continue;
}

}  // namespace

void addArcade(Commands &c) {
	c.set(kHeal, onHeal);
	c.set(kAddRecord, onAddRecord);
	c.set(kStopSound, onStopSound);
	c.set(kItemWord, onItemWord);
	c.set(kMake, onMake);
	c.set(kNewSet, onNewSet);
	c.set(kFree, onFree);
	c.set(kFoeParty, onFoeParty);
	c.set(kNextFoe, onNextFoe);
	c.set(kCases, onCases);
	c.set(kResult, onResult);
	c.set(kItemMark, onItemMark);
}

}  // namespace pt::frontier
