// The Battle Castle's Frontier commands (docs/re/frontier-castle.md): the ones the engine plays, on the scene's work
// block (State::castle). 154 and 157 close at once, as their screens have no view (O247), and 162 and 163, the link's
// packets, are refused.

#include <algorithm>
#include <array>
#include <format>

#include "frontier/castle.h"
#include "frontier/commands.h"
#include "frontier/facility.h"

namespace pt::frontier {

namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

constexpr std::uint16_t kShowPoints = 80, kHidePoints = 81, kMake = 151, kNewSet = 152, kFree = 153, kResult = 161,
						kTakeBack = 155, kBattle = 156, kFoeParty = 158, kNextFoe = 159, kCases = 160, kPoints = 166,
						kSpend = 167, kFoeLine = 169, kLinkRecord = 200, kLinkShare = 201, kOwnScreen = 154,
						kFoeScreen = 157;
constexpr std::uint16_t kMost = 9999, kMostSets = 8, kSetBattles = 7;
constexpr std::array<std::uint16_t, 2> kLeaders{313, 314};  // Darach

Result<CastleWork *> work(Machine &m) {
	if (!m.state().castle) {
		return fail(std::format("{}: there is no Castle work block (151 makes it)", m.command()));
	}
	return &*m.state().castle;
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

// 151 (v resume, v mode, v slot × 3, h V): the work block for a new challenge, or for the one the save keeps; V is the
// game's and is not written.
Result<Flow> onMake(Machine &m) {
	auto o = values<5>(m);
	auto v = o ? m.u16() : std::unexpected(o.error());
	if (!v) {
		return std::unexpected(v.error());
	}
	const auto [resume, mode, a, b, c] = *o;
	if (resume != 0) {
		auto kept = resumeCastle(m.field(), m.input());
		if (!kept) {
			return std::unexpected(kept.error());
		}
		m.state().castle = *kept;
		return Flow::Continue;
	}
	constexpr std::uint16_t kSlots = 6;
	if (mode >= kCastleModes || a >= kSlots || b >= kSlots || c >= kSlots) {
		return fail(std::format("151: mode {} and slots {}, {}, {}", mode, a, b, c));
	}
	const std::array<std::uint8_t, kCastleTeam> slots{static_cast<std::uint8_t>(a), static_cast<std::uint8_t>(b),
													  static_cast<std::uint8_t>(c)};
	auto made = newCastle(m.field(), m.input(), static_cast<std::uint8_t>(mode), slots);
	if (!made) {
		return std::unexpected(made.error());
	}
	m.state().castle = *made;
	return Flow::Continue;
}

// 152 (v resume): with 0, the set's trainers and first foe, drawn with the field generator; else the set as kept. A
// resume does not note the copies' PP, so its first win pays as if none was used, as the game's.
Result<Flow> onNewSet(Machine &m) {
	auto resume = m.value();
	if (!resume) {
		return std::unexpected(resume.error());
	}
	auto w = work(m);
	auto seed = w ? fieldSeedOf(m) : std::unexpected(w.error());
	if (!seed) {
		return std::unexpected(seed.error());
	}
	if (*resume != 0) {
		auto kept = resumeCastleSet(**w, m.field(), **seed, *m.input()->towerSets);
		return kept ? Result<Flow>(Flow::Continue) : std::unexpected(kept.error());
	}
	if (auto drawn = newCastleSet(**w, **seed, *m.input()->towerSets); !drawn) {
		return std::unexpected(drawn.error());
	}
	notePp(**w);
	return Flow::Continue;
}

Result<Flow> onFree(Machine &m) {
	if (auto w = work(m); !w) {
		return std::unexpected(w.error());
	}
	m.state().castle.reset();
	return Flow::Continue;
}

// 158: the foe party at level 50 from the foe's records, which the work block keeps as they are.
Result<Flow> onFoeParty(Machine &m) {
	if (auto w = work(m); !w) {
		return std::unexpected(w.error());
	}
	return Flow::Continue;
}

// 156: the battle, in the single mode: the three copies as they are against the foe's three at their levels. The script
// waits until it is over (State::battle).
Result<Flow> onBattle(Machine &m) {
	constexpr std::uint8_t kLevel = 50, kLevelChange = 5;
	auto found = work(m);
	if (!found) {
		return std::unexpected(found.error());
	}
	const CastleWork &w = **found;
	if (w.mode != 0) {
		return fail(std::format("156 in mode {} (a double or multi battle) is not played", w.mode));
	}
	if (w.battle >= w.trainers.size()) {
		return fail(std::format("156 at battle {}", w.battle));
	}
	FacilityBattle battle{.members = {w.slots.begin(), w.slots.end()},
						  .foes = {w.foeMons.begin(), w.foeMons.end()},
						  .aiFlags = facilityAi(w.setsCleared, std::ranges::contains(kLeaders, w.trainers[w.battle])),
						  .copies = {w.party.begin(), w.party.end()},
						  .foeLevels = {}};
	for (const FoeLevel level : w.looks.level) {
		battle.foeLevels.push_back(level == FoeLevel::Raised	? kLevel + kLevelChange
								   : level == FoeLevel::Lowered ? kLevel - kLevelChange
																: kLevel);
	}
	m.state().battle = std::move(battle);
	m.state().battleResult.reset();
	m.state().fought.clear();
	m.context().until = Until::Battle;
	return Flow::Yield;
}

// 155: the copies as the battle left them, and its result.
Result<Flow> onTakeBack(Machine &m) {
	auto w = work(m);
	if (!w) {
		return std::unexpected(w.error());
	}
	if (!m.state().battleResult || m.state().fought.size() != kCastleTeam) {
		return fail("155 with no Castle battle over");
	}
	std::ranges::copy(m.state().fought, (*w)->party.begin());
	(*w)->won = *m.state().battleResult == BattleResult::Won;
	m.state().fought.clear();
	return Flow::Continue;
}

// 169 (b K): the opening line of foe trainer K (0, or 1 with a partner), entry 3 x the trainer of bank 614.
Result<Flow> onFoeLine(Machine &m) {
	auto k = m.u8();
	auto w = k ? work(m) : std::unexpected(k.error());
	if (!w) {
		return std::unexpected(w.error());
	}
	const std::size_t at = (*w)->battle + kSetBattles * std::size_t{*k};
	if (*k > 1 || at >= (*w)->trainers.size()) {
		return fail(std::format("169: foe {} at battle {}", *k, (*w)->battle));
	}
	m.state().boxOpen = true;
	m.state().text = BoxText{static_cast<std::uint16_t>(kLinesPerTrainer * (*w)->trainers[at]), Printing::AtSpeed,
							 kTrainerLines};
	return Flow::Yield;
}

Result<Flow> onNextFoe(Machine &m) {
	auto w = work(m);
	auto seed = w ? fieldSeedOf(m) : std::unexpected(w.error());
	if (!seed) {
		return std::unexpected(seed.error());
	}
	if (auto drawn = nextCastleFoe(**w, **seed, *m.input()->towerSets); !drawn) {
		return std::unexpected(drawn.error());
	}
	return Flow::Continue;
}

// 161 (h V): V := 1 when the last battle was won, else 0.
Result<Flow> onResult(Machine &m) {
	auto w = work(m);
	auto out = w ? m.variable() : std::unexpected(w.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	**out = (*w)->won ? 1 : 0;
	return Flow::Continue;
}

// 166 (v mode, h V): V := the mode's CP.
Result<Flow> onPoints(Machine &m) {
	auto mode = m.value();
	auto out = mode ? m.variable() : std::unexpected(mode.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	auto points = *mode < kCastleModes ? castleRecord(m.field(), m.input(), static_cast<std::uint8_t>(*mode),
													   CastleRecord::Points)
									   : fail(std::format("166: mode {}", *mode));
	if (!points) {
		return std::unexpected(points.error());
	}
	**out = *points;
	return Flow::Continue;
}

// 167 (v mode, v amount): the CP spent, without a check (the script checks with 166 first).
Result<Flow> onSpend(Machine &m) {
	auto o = values<2>(m);
	if (!o) {
		return std::unexpected(o.error());
	}
	const auto [mode, amount] = *o;
	if (mode >= kCastleModes) {
		return fail(std::format("167: mode {}", mode));
	}
	if (auto spent = spendCastlePoints(m.field(), m.input(), static_cast<std::uint8_t>(mode), amount); !spent) {
		return std::unexpected(spent.error());
	}
	return Flow::Continue;
}

// 80 and 81: the window of the player's CP shows, and goes; the game faults on a second window or on none.
Result<Flow> onShowPoints(Machine &m) {
	if (m.state().pointsShown == (m.command() == kShowPoints)) {
		return fail(std::format("{}: the CP window is {}", m.command(), m.state().pointsShown ? "shown" : "not shown"));
	}
	m.state().pointsShown = m.command() == kShowPoints;
	return Flow::Continue;
}

// 154 and 157: the player's and the foe's screens. No view of them is made (O247), so each closes at once with nothing
// bought (castle_screens.h has their rules).
Result<Flow> onScreen(Machine &m) {
	auto w = work(m);
	return w ? Result<Flow>(Flow::Yield) : std::unexpected(w.error());
}

// 200 (v facility): the link partner's record in the save; with no link nothing is written.
// 201 (v on): the link's sharing mode; with no link nothing happens.
Result<Flow> onLinkShare(Machine &m) {
	if (auto on = m.value(); !on) {
		return std::unexpected(on.error());
	}
	return Flow::Continue;
}

// 160's cases (b case, b A, b B, h V), one handler each (frontier-castle.md, 160's cases); a case with none is
// refused as it runs.
struct CaseArgs {
	Machine &m;
	CastleWork &w;
	std::uint8_t a, b;
	std::uint16_t &out;
};
using CaseHandler = Result<void> (*)(CaseArgs &);

Result<void> nothing(CaseArgs &) {
	return {};
}
Result<void> setMode(CaseArgs &c) {
	if (c.a >= kCastleModes) {
		return fail(std::format("160 2: mode {}", c.a));
	}
	c.w.mode = c.a;
	return {};
}
Result<void> cursor(CaseArgs &c) {
	constexpr std::uint8_t kCursorWords = 6;
	if (c.a >= kCursorWords) {
		return fail(std::format("160 3: word {}", c.a));
	}
	c.out = 0;  // the screens' cursor, which no screen has written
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
Result<void> nextBattle(CaseArgs &c) {
	c.out = ++c.w.battle;
	return c.w.battle < kCastleTrainers ? Result<void>{} : fail("160 14: past the set's trainers");
}
Result<void> foeSpecies(CaseArgs &c) {
	if (c.a >= kCastleTeam) {
		return fail(std::format("160 15: foe {}", c.a));
	}
	c.out = c.w.foeMons[c.a].species;
	return {};
}
Result<void> foeMove(CaseArgs &c) {
	if (c.a >= kCastleTeam || c.b >= script::kTowerMoves) {
		return fail(std::format("160 16: foe {} move {}", c.a, c.b));
	}
	c.out = c.w.foeMons[c.a].moves[c.b];
	return {};
}
Result<void> mode(CaseArgs &c) {
	c.out = c.w.mode;
	return {};
}
Result<void> setsCleared(CaseArgs &c) {
	c.out = c.w.setsCleared;
	return {};
}
Result<void> foeLook(CaseArgs &c) {
	const std::size_t at = c.w.battle + kSetBattles * std::size_t{c.a};
	const script::Input *in = c.m.input();
	if (at >= c.w.trainers.size() || !in || !in->towerSets || !in->classLooks ||
		c.w.trainers[at] >= in->towerSets->trainers.size()) {
		return fail(std::format("160 20 {} needs the trainers and the classes' looks", c.a));
	}
	c.out = script::classLook(*in->classLooks, in->towerSets->trainers[c.w.trainers[at]].trainerClass);
	return {};
}
Result<void> streakLost(CaseArgs &c) {
	constexpr std::uint16_t kFirstRank = 1;
	for (const CastleRecord r : {CastleRecord::HealRank, CastleRecord::RentRank, CastleRecord::InfoRank}) {
		(void)setCastleRecord(c.m.field(), c.w.mode, r, kFirstRank);
	}
	return storeCastle(c.m.field(), c.m.input(), c.w);
}
Result<void> setCleared(CaseArgs &c) {
	c.w.setWon = true;
	c.w.setsCleared = std::min<std::uint16_t>(static_cast<std::uint16_t>(c.w.setsCleared + 1), kMostSets);
	c.w.battle = 0;
	return storeCastle(c.m.field(), c.m.input(), c.w);
}
Result<void> battle(CaseArgs &c) {
	c.out = c.w.battle;
	return {};
}
Result<void> fainted(CaseArgs &c) {
	c.out = c.w.fainted ? 1 : 0;
	return {};
}
Result<void> award(CaseArgs &c) {
	auto points = awardCastlePoints(c.m.field(), c.m.input(), c.w);
	if (!points) {
		return std::unexpected(points.error());
	}
	c.out = *points;
	return {};
}
Result<void> afterBattle(CaseArgs &c) {
	afterCastleBattle(c.w);
	return {};
}
// The set's battle points, by the sets cleared before it (frontier-castle.md, 160's cases; `likely`); 20 for
// Darach's sets.
Result<void> setPoints(CaseArgs &c) {
	constexpr std::array<std::uint16_t, 8> kSetPoints{0, 3, 3, 4, 4, 5, 5, 7};
	constexpr std::uint16_t kPointsPast = 7, kLeaderPoints = 20, kSilver = 21, kGold = 49;
	c.out = c.w.setsCleared < kSetPoints.size() ? kSetPoints[c.w.setsCleared] : kPointsPast;
	if (c.w.mode == 0 && (c.w.streak == kSilver || c.w.streak == kGold)) {
		c.out = kLeaderPoints;
	}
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

// 7: Rest's end, a restart of the game.
Result<void> restart(CaseArgs &c) {
	c.m.field().screen = script::Screen::Reset;
	c.m.context().until = Until::Never;
	return {};
}
Result<void> kept(CaseArgs &c) {
	c.out = castleKept(c.m.field()) ? 1 : 0;
	return {};
}
Result<void> keep(CaseArgs &c) {
	keepCastle(c.m.field(), c.w);
	return {};
}
// 34 and 35: whether the player pays for both, and whether the mode has a link partner.
Result<void> noPartner(CaseArgs &c) {
	c.out = 0;
	return {};
}
Result<void> visited(CaseArgs &c) {
	const script::Input *in = c.m.input();
	std::uint8_t &now = c.m.field().frontierClears.castleVisited;
	c.out = now != 0 || (in != nullptr && in->castleVisited) ? 1 : 0;
	now = 1;
	return {};
}

struct Case {
	std::uint8_t id;
	CaseHandler handler;
};
// 31 clears the link's bytes, 36 draws an ornament of the room and 37 loads the trainers' names: nothing reads them
// here.
constexpr std::array<Case, 35> kCastleCases{{{0, nothing},      {1, nothing},      {2, setMode},     {3, cursor},
											 {4, streak},       {5, raiseStreak},  {6, nothing},     {7, restart},
											 {8, nothing},      {9, kept},         {10, keep},       {11, nothing},
											 {12, nothing},     {13, nothing},     {14, nextBattle}, {15, foeSpecies},
											 {16, foeMove},     {17, mode},        {19, setsCleared}, {20, foeLook},
											 {21, streakLost},  {22, setCleared},  {23, battle},     {25, fainted},
											 {27, award},       {28, afterBattle}, {31, nothing},    {34, noPartner},
											 {35, noPartner},   {36, nothing},     {37, nothing},    {38, setPoints},
											 {39, visited},     {40, leaderNext},  {43, announced}}};

Result<Flow> onCases(Machine &m) {
	auto which = m.u8();
	auto a = which ? m.u8() : std::unexpected(which.error());
	auto b = a ? m.u8() : std::unexpected(a.error());
	auto out = b ? m.variable() : std::unexpected(b.error());
	auto w = out ? work(m) : std::unexpected(out.error());
	if (!w) {
		return std::unexpected(w.error());
	}
	const auto found = std::ranges::find(kCastleCases, *which, &Case::id);
	if (found == kCastleCases.end()) {
		return fail(std::format("160 {}: not played yet", *which));
	}
	CaseArgs args{m, **w, *a, *b, **out};
	if (auto done = found->handler(args); !done) {
		return std::unexpected(done.error());
	}
	return m.context().until == Until::Never ? Flow::Yield : Flow::Continue;
}

}  // namespace

void addCastle(Commands &c) {
	c.set(kShowPoints, onShowPoints);
	c.set(kHidePoints, onShowPoints);
	c.set(kMake, onMake);
	c.set(kNewSet, onNewSet);
	c.set(kFree, onFree);
	c.set(kFoeParty, onFoeParty);
	c.set(kNextFoe, onNextFoe);
	c.set(kBattle, onBattle);
	c.set(kTakeBack, onTakeBack);
	c.set(kFoeLine, onFoeLine);
	c.set(kCases, onCases);
	c.set(kResult, onResult);
	c.set(kPoints, onPoints);
	c.set(kSpend, onSpend);
	c.set(kOwnScreen, onScreen);
	c.set(kFoeScreen, onScreen);
	c.set(kLinkRecord, onLinkShare);
	c.set(kLinkShare, onLinkShare);
}

}  // namespace pt::frontier
