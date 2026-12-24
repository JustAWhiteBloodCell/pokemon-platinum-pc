// The Battle Tower's field command 477: what the engine does for each case it plays (docs/design/script-runner.md).
// What each case does, with its evidence, is in script-commands/400-499.md (Command 477).

#include <algorithm>
#include <array>
#include <bit>
#include <format>
#include <utility>
#include <vector>

#include "script/command_parts.h"
#include "script/tower.h"
#include "script/tower_records.h"
#include "script/tower_team.h"

namespace pt::script {

namespace {

// The ARM9's list at 0x020F05BE: the species 511 names and the Frontier bars (477 1).
constexpr std::array<std::uint16_t, kOwnSpeciesWords> kLegends{150, 151, 249, 250, 251, 382, 383, 384, 385,
															   386, 483, 484, 487, 489, 490, 491, 492, 493};

// Flag 0x966: set with the return point case 5 writes, cleared by case 6.
constexpr std::uint16_t kTowerReturnFlag = 0x966;
// The challenge record (save section 23 + 0x8E0): its first byte's bits, and where the rest is.
constexpr std::uint8_t kSavedBit = 0x02, kModeShift = 2, kModeBits = 7, kPartnerShift = 5, kPartnerBits = 7;
constexpr std::size_t kRecordBattle = 2, kRecordSlots = 8, kRecordTrainers = 0xC, kRecordRandom = 0x28;
// The modes 475 plays: 5 has no counter and 6 (Wi-Fi, `guess`) keeps its streak in a record past the hundred.
constexpr std::uint8_t kNoCounterMode = 5, kWifiMode = 6;
constexpr std::uint8_t kPartnerMode = 2;

// 474: the work block is forgotten (the game stops on a link error if one was there).
Result<Flow> onForgetTower(Machine &m) {
	m.state().tower.reset();
	return Flow::Continue;
}

// 475 (value A, value B): a work block for a new challenge in mode B (A 0), or for the one the challenge record keeps
// (A 1); either way the record is marked not saved, and the block gets the player's gender and, when a streak runs in
// the mode, the streak and the mode's counter (tools/harness/script_tower_work.py).
Result<Flow> onMakeTower(Machine &m) {
	auto v = values<2>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	const auto [resume, given] = *v;
	ScriptState &s = m.state();
	std::array<std::uint8_t, kChallengeBytes> &record = s.frontierChallenge;
	TowerWork w;
	if (resume == 0) {
		w.mode = static_cast<std::uint8_t>(given);
		record = {};
		record[0] = static_cast<std::uint8_t>((given & kModeBits) << kModeShift);
	} else {
		w.mode = static_cast<std::uint8_t>(record[0] >> kModeShift & kModeBits);
		w.battle = record[kRecordBattle];
		w.won = static_cast<std::uint8_t>(w.battle - 1);
		std::copy_n(record.begin() + kRecordSlots, kTowerSlots, w.slots.begin());
		for (std::size_t i = 0; i < kTowerTrainers; ++i) {
			w.trainers[i] = rom::le16(record, kRecordTrainers + 2 * i);
		}
		w.random = rom::le32(record, kRecordRandom);
		if (w.mode == kPartnerMode) {
			w.flags = static_cast<std::uint8_t>((record[0] >> kPartnerShift & kPartnerBits) << kPartnerShift);
		}
	}
	if (resume == 0 && given > kWifiMode) {
		return fail(std::format("475: no mode {}", given));
	}
	if (w.mode == kWifiMode) {
		return fail("475: the Wi-Fi mode is not played");
	}
	w.partySize = towerPartySize(w.mode);
	if (resume == 0) {
		w.trainers.fill(kNoTowerTrainer);
	}
	record[0] = static_cast<std::uint8_t>(record[0] & ~kSavedBit);
	w.gender = s.gender;
	if (w.mode != kNoCounterMode) {
		auto points = towerPointsOf(s, m.input(), "475");
		if (!points) {
			return std::unexpected(points.error());
		}
		if (streakRuns(*points, w.mode)) {
			auto streak = frontierRecordOf(s, m.input(), static_cast<std::uint8_t>(2 * w.mode + 1), "475");
			if (!streak) {
				return std::unexpected(streak.error());
			}
			w.streak = *streak;
			w.setsPlayed = setsPlayedOf(*points, w.mode);
		}
	}
	s.tower = w;
	return Flow::Continue;
}

// 479 (variable R): the streak gifts (record 0, the single best streak, at 20, 50 and 100 wins). R gets 1, 2 or 3 for
// the first gift due and not given, with its flag set, when the Underground store has room; 4 when it has none, with
// that gift's "no room" flag set; else 0.
Result<Flow> onStreakGift(Machine &m) {
	struct Gift {
		std::uint16_t wins;
		unsigned given, noRoom;
		std::uint16_t answer;
	};
	constexpr std::array<Gift, 3> kGifts{{{20, 0xD, 0xE, 1}, {50, 0, 2, 2}, {100, 1, 3, 3}}};
	constexpr std::uint16_t kNoRoom = 4, kNone = 0;
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto points = towerPointsOf(m.state(), m.input(), "479");
	auto best = points ? frontierRecordOf(m.state(), m.input(), 0, "479") : std::unexpected(points.error());
	if (!best) {
		return std::unexpected(best.error());
	}
	const std::uint16_t streak = *best;
	std::uint16_t flags = rom::le16(*points, kPointsFlags);
	const auto has = [&](unsigned bit) { return (flags >> bit & 1) != 0; };
	std::uint16_t answer = kNone;
	if (streak >= kGifts[0].wins && !std::ranges::all_of(kGifts, [&](const Gift &g) { return has(g.given); })) {
		auto room = storeHasRoom(m, Command::StreakGift);
		if (!room) {
			return std::unexpected(room.error());
		}
		for (const Gift &g : kGifts) {
			if (streak < g.wins) {
				break;
			}
			if (!has(g.given)) {
				flags = static_cast<std::uint16_t>(flags | 1u << (*room ? g.given : g.noRoom));
				answer = *room ? g.answer : kNoRoom;
				auto kept = towerPointsToWrite(m.state(), m.input(), "479");
				if (!kept) {
					return std::unexpected(kept.error());
				}
				(**kept)[kPointsFlags] = static_cast<std::uint8_t>(flags);
				(**kept)[kPointsFlags + 1] = static_cast<std::uint8_t>(flags >> 8);
				break;
			}
		}
	}
	auto set = setVariable(m.state(), *out, answer);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 511 (byte A, value V, u16, byte): message A + n of the script's bank, with its own words: V as a number, then the
// names of the n species of kLegends the Pokédex has seen, in that order. The u16 and byte go with each name as the
// game's forms of it (`guess`), which the engine does not keep. The script waits for the message, as after 44.
Result<Flow> onSeenLegendsMessage(Machine &m) {
	auto first = m.u8();
	auto number = first ? m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); })
						: std::unexpected(first.error());
	auto passed = number ? m.u16().and_then([&](std::uint16_t) { return m.u8(); }) : std::unexpected(number.error());
	if (!passed) {
		return std::unexpected(passed.error());
	}
	const auto &seen = m.input().dexSeen;
	if (!seen) {
		return fail("511 asks for the Pokédex, and none is given here");
	}
	OwnWords words{*number, {}};
	for (const std::uint16_t species : kLegends) {
		const std::size_t bit = species - 1u;
		if (((*seen)[bit / 8] >> (bit % 8) & 1) != 0) {
			words.species.push_back(species);
		}
	}
	const auto index = static_cast<std::uint16_t>(*first + words.species.size());
	m.state().message = Message{.bank = m.context().messages, .index = index, .ownWords = std::move(words)};
	m.state().windowOpen = true;
	m.context().until = Until::MessageOut;
	return Flow::Yield;
}

// 483 (variables A, B): A and B get the downloaded record's bytes + 0x103 and + 0x102 (`guess`: a rank and a room).
Result<Flow> onTowerRoom(Machine &m) {
	auto a = m.u16();
	auto b = a ? m.u16() : std::unexpected(a.error());
	if (!b) {
		return std::unexpected(b.error());
	}
	if (!m.input().towerRoom) {
		return fail("483 needs the save's downloaded Tower record");
	}
	auto set = setVariable(m.state(), *a, (*m.input().towerRoom)[0]);
	set = set ? setVariable(m.state(), *b, (*m.input().towerRoom)[1]) : set;
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 750 (value P, variables T, S, M): T gets the sum of party member P's six IVs, M the highest, and S that stat's
// message (the game's table at overlay 5 0x02200C84); a later stat as high replaces it when a field draw is even.
Result<Flow> onJudgeGenes(Machine &m) {
	constexpr unsigned kIvBits = 5, kIvMask = 31;
	constexpr std::array<std::uint16_t, 6> kStatMessages{122, 123, 124, 127, 125, 126};  // HP, Atk, Def, Spe, SpA, SpD
	auto slot = values<1>(m);
	auto total = slot ? m.u16() : std::unexpected(slot.error());
	auto stat = total ? m.u16() : std::unexpected(total.error());
	auto best = stat ? m.u16() : std::unexpected(stat.error());
	if (!best) {
		return std::unexpected(best.error());
	}
	if (!m.input().memberGenes) {
		return fail("750 asks for the party, and no party is given here");
	}
	const auto genes = m.input().memberGenes((*slot)[0]);
	if (!genes) {
		return fail(std::format("750 asks for party slot {}, past the party", (*slot)[0]));
	}
	unsigned sum = 0, top = 0;
	std::size_t at = 0;
	for (std::size_t i = 0; i < kStatMessages.size(); ++i) {
		const unsigned iv = genes->ivs >> (kIvBits * i) & kIvMask;
		sum += iv;
		if (i == 0 || iv > top) {
			top = iv;
			at = i;
		} else if (iv == top) {
			auto draw = fieldDraw(m, "750");
			if (!draw) {
				return std::unexpected(draw.error());
			}
			at = *draw % 2 == 0 ? i : at;
		}
	}
	auto set = setVariable(m.state(), *total, static_cast<std::uint16_t>(sum));
	set = set ? setVariable(m.state(), *stat, kStatMessages[at]) : set;
	set = set ? setVariable(m.state(), *best, static_cast<std::uint16_t>(top)) : set;
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 816: the linked players this DS has not met are kept as met (`guess`); with no link nothing changes, and the
// script goes on in the next frame.
Result<Flow> onMeetLinked(Machine &) {
	return Flow::Yield;
}

// 477 57: the generator from the points record's day seed S. With no streak running in the mode, S steps once and is
// kept, and the generator is S stepped; with one, S stays, and the generator is S stepped once and then 24 times per
// set played. R gets the state / 0xFFFF (tools/harness/script_tower_set.py).
Result<std::uint16_t> seedTower(Machine &m, TowerWork &w) {
	constexpr unsigned kStepsPerSet = 24;
	constexpr std::uint32_t kDrawDivisor = 0xFFFF;
	auto points = towerPointsToWrite(m.state(), m.input(), "477 57");
	if (!points) {
		return std::unexpected(points.error());
	}
	TowerPoints &p = **points;
	const std::uint32_t seed = rom::le32(p, kPointsDaySeed);
	if (!streakRuns(p, w.mode)) {
		const std::uint32_t next = towerDayStep(seed);
		for (std::size_t i = 0; i < 4; ++i) {
			p[kPointsDaySeed + i] = static_cast<std::uint8_t>(next >> (8 * i));
		}
		w.random = towerRandomStep(next);
	} else {
		w.random = towerRandomStep(seed);
		for (unsigned i = 0; i < kStepsPerSet * unsigned{w.setsPlayed}; ++i) {
			w.random = towerRandomStep(w.random);
		}
	}
	return static_cast<std::uint16_t>(w.random / kDrawDivisor);
}

// 477 52, in modes 0 and 1: battle b of set s (the sets played, at most 7) gets Palmer at the last battle of sets 2
// and 6, any of 200-299 from set 7, else one of the set's range; a trainer already in the list draws again
// (tools/harness/script_tower_set.py; the ranges are the game's tables, frontier-tower.txt).
Result<void> drawTowerTrainers(TowerWork &w) {
	struct Range {
		std::uint16_t low, high;
	};
	constexpr std::array<Range, 7> kOtherBattles{{{0, 99}, {80, 119}, {100, 139}, {120, 159}, {140, 179}, {160, 199},
												  {180, 219}}};
	constexpr std::array<Range, 7> kLastBattles{{{100, 119}, {120, 139}, {140, 159}, {160, 179}, {180, 199},
												 {200, 219}, {220, 239}}};
	constexpr std::uint16_t kSilverPalmer = 305, kGoldPalmer = 306, kSilverSet = 2, kGoldSet = 6, kTopSet = 7,
							kTopFirst = 200, kTopCount = 100;
	constexpr std::uint8_t kSingle = 0, kDouble = 1;
	constexpr std::size_t kSetBattles = 7, kLast = kSetBattles - 1;
	if (w.mode != kSingle && w.mode != kDouble) {
		return fail(std::format("477 52 in mode {} (two trainers a battle) is not played", w.mode));
	}
	const auto set = std::min<std::uint16_t>(w.setsPlayed, kTopSet);
	for (std::size_t b = 0; b < kSetBattles; ++b) {
		std::uint16_t trainer = 0;
		do {
			if (b == kLast && (set == kSilverSet || set == kGoldSet)) {
				trainer = set == kSilverSet ? kSilverPalmer : kGoldPalmer;
			} else if (set >= kTopSet) {
				trainer = static_cast<std::uint16_t>(kTopFirst + towerDraw(w.random) % kTopCount);
			} else {
				const Range r = (b == kLast ? kLastBattles : kOtherBattles)[set];
				trainer = static_cast<std::uint16_t>(r.low + towerDraw(w.random) % (r.high - r.low + 1));
			}
		} while (std::find(w.trainers.begin(), w.trainers.begin() + static_cast<std::ptrdiff_t>(b), trainer) !=
				 w.trainers.begin() + static_cast<std::ptrdiff_t>(b));
		w.trainers[b] = trainer;
	}
	return {};
}

// 476: the work block is freed.
Result<Flow> onFreeTower(Machine &m) {
	m.state().tower.reset();
	return Flow::Continue;
}

// 477 31: the team picked at 30 into W (+ 0x2A slots, + 0x2E species, + 0x36 items); false when the screen was left.
// The picks are dropped either way.
bool takeTeam(Machine &m, TowerWork &w) {
	std::optional<std::vector<std::uint8_t>> picks = std::move(m.state().teamPick);
	m.state().teamPick.reset();
	const auto &species = m.input().partyHeldSpecies;
	const auto &items = m.input().partyHeldItems;
	if (!picks || picks->size() != w.partySize || !species || !items) {
		return false;
	}
	for (std::size_t i = 0; i < picks->size(); ++i) {
		const std::uint8_t slot = (*picks)[i];
		w.slots[i] = slot;
		w.species[i] = slot < species->size() ? (*species)[slot] : 0;
		w.items[i] = slot < items->size() ? (*items)[slot] : 0;
	}
	return true;
}

// 477 32: 1 when two picked members share a species, else 2 when two hold the same item (none not counted), else 0.
std::uint16_t checkTeam(const TowerWork &w) {
	constexpr std::uint16_t kSameSpecies = 1, kSameItem = 2;
	const std::size_t n = std::min<std::size_t>(w.partySize, kTowerSlots);
	for (std::size_t i = 0; i < n; ++i) {
		for (std::size_t j = i + 1; j < n; ++j) {
			if (w.species[i] == w.species[j]) {
				return kSameSpecies;
			}
		}
	}
	for (std::size_t i = 0; i < n; ++i) {
		for (std::size_t j = i + 1; j < n; ++j) {
			if (w.items[i] != 0 && w.items[i] == w.items[j]) {
				return kSameItem;
			}
		}
	}
	return 0;
}

// 477 (raw u16 S, value V, variable R): case S of the Tower's command on the work block 475 makes. Case 100 gives 1
// when there is none; the cases the game leaves empty give 0 (the game's link-error check does nothing outside a
// link); a case that needs the work block fails without one.
// 477 48 and 49: ribbon `field` to each team member (W + 0x2A) without it; true when one got it. The game's record of a
// 15th to 40th ribbon is not kept, as 561's.
Result<bool> giveTeamRibbon(Machine &m, const TowerWork &w, std::uint16_t field) {
	const auto &party = m.input().partyRibbons;
	const auto bit = ribbonBit(field);
	if (!party || !bit) {
		return fail(std::format("477's ribbon {} needs the party's ribbons", field));
	}
	bool any = false;
	for (std::size_t i = 0; i < std::min<std::size_t>(w.partySize, kTowerSlots); ++i) {
		const std::uint8_t slot = w.slots[i];
		if (slot >= party->size()) {
			return fail(std::format("477's ribbon: team slot {} is past the party", slot));
		}
		const RibbonGiven given{slot, field};
		const bool held = ((*party)[slot][bit->run] >> bit->bit & 1) != 0 ||
						  std::ranges::find(m.state().ribbonsGiven, given) != m.state().ribbonsGiven.end();
		if (!held) {
			m.state().ribbonsGiven.push_back(given);
			any = true;
		}
	}
	return any;
}

// The ribbon 48 or 49 gives the team, or none (tools/harness/script_tower_ribbons.py): 48 in mode 0 the print's
// (field 0x1A for a print of 1, 0x1B for 2); 49 with W + 0x10 bit 4 in modes 1-4 field 0x1B + mode.
Result<std::optional<std::uint16_t>> towerRibbon(TowerCase c, const TowerWork &w) {
	constexpr std::uint16_t kPrintRibbons = 0x19, kStreakRibbons = 0x1B;
	constexpr std::uint8_t kPrintShift = 1, kPrintBits = 3, kStreakBit = 0x10, kFirstStreakMode = 1, kLastStreakMode = 4;
	if (c == TowerCase::PrintRibbon) {
		const unsigned print = w.flags >> kPrintShift & kPrintBits;
		if (w.mode != 0 || print == 0 || print > 2) {
			return std::nullopt;
		}
		return static_cast<std::uint16_t>(kPrintRibbons + print);
	}
	if ((w.flags & kStreakBit) == 0 || w.mode > kLastStreakMode) {
		return std::nullopt;
	}
	if (w.mode < kFirstStreakMode) {
		return fail("477 49 in mode 0 reads a field the game never sets");
	}
	return static_cast<std::uint16_t>(kStreakRibbons + w.mode);
}

// 477 1: whether `n` party members may make a team (tools/harness/script_tower_party.py). Eggs and the barred species
// may not enter, and a member with the species and item of an earlier one is dropped; then some `n` of the rest must
// have different species and different held items, none not counted. The game looks for teams of 2, 3 and 4 only.
Result<bool> partyMakesTeam(Machine &m, std::uint8_t n) {
	constexpr std::uint8_t kSmallest = 2, kLargest = 4;
	const auto &species = m.input().partySpecies;
	const auto &items = m.input().partyHeldItems;
	if (!species || !items || species->size() != items->size()) {
		return fail("477 1 needs the party's species and items");
	}
	std::vector<std::pair<std::uint16_t, std::uint16_t>> able;
	for (std::size_t i = 0; i < species->size(); ++i) {
		const std::pair member{(*species)[i], (*items)[i]};
		if (member.first != 0 && !std::ranges::contains(kLegends, member.first) && !std::ranges::contains(able, member)) {
			able.push_back(member);
		}
	}
	if (n < kSmallest || n > kLargest || able.size() < n) {
		return false;
	}
	// Every choice of n of them, as a bit mask, until one has no species and no item twice.
	for (unsigned mask = 0; mask < 1u << able.size(); ++mask) {
		if (std::popcount(mask) != n) {
			continue;
		}
		std::vector<std::uint16_t> seenSpecies, seenItems;
		bool fine = true;
		for (std::size_t i = 0; i < able.size() && fine; ++i) {
			if ((mask >> i & 1) == 0) {
				continue;
			}
			const auto [s, item] = able[i];
			fine = !std::ranges::contains(seenSpecies, s) && (item == 0 || !std::ranges::contains(seenItems, item));
			seenSpecies.push_back(s);
			seenItems.push_back(item);
		}
		if (fine) {
			return true;
		}
	}
	return false;
}

Result<Flow> onTower(Machine &m) {
	auto which = m.u16();
	auto given = which ? values<1>(m) : std::unexpected(which.error());
	auto out = given ? m.u16() : std::unexpected(given.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto setOut = [&](std::uint16_t v) -> Result<Flow> {
		auto set = setVariable(m.state(), *out, v);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	};
	const auto value = (*given)[0];
	std::optional<TowerWork> &tower = m.state().tower;
	switch (static_cast<TowerCase>(*which)) {
	case TowerCase::NoBlock:
		return setOut(tower ? 0 : 1);
	case TowerCase::SaveReturn: {
		if (!m.input().zone || !m.input().playerAt) {
			return fail("477 5 needs the zone and the player's tile");
		}
		m.state().returnPoint = ReturnPoint{*m.input().zone, kNoReturnWarp, (*m.input().playerAt)[0],
											(*m.input().playerAt)[1], 0};
		auto set = setFlag(m.state(), kTowerReturnFlag, true);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	}
	case TowerCase::ClearReturn: {
		auto set = setFlag(m.state(), kTowerReturnFlag, false);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	}
	case TowerCase::Reset:
		// The game resets (tools/harness/script_tower_reset.py): the script never goes on, and play goes to the title.
		m.state().screenFrames = 0;
		m.state().screen = Screen::Reset;
		m.context().until = Until::Screen;
		return Flow::Yield;
	case TowerCase::PartyMakesTeam: {
		if (value == 0 && !tower) {
			return fail("477 1 0 asks for the team's size, and there is no work block");
		}
		const auto n = value == 0 ? tower->partySize : static_cast<std::uint8_t>(std::min<unsigned>(value, 0xFF));
		auto makes = partyMakesTeam(m, n);
		return makes ? setOut(*makes ? 1 : 0) : std::unexpected(makes.error());
	}
	case TowerCase::ClearChallenge:
		m.state().frontierChallenge.fill(0);
		return Flow::Continue;
	case TowerCase::ChallengeSaved:
		return setOut(m.state().frontierChallenge[0] >> 1 & 1);
	case TowerCase::RankLoss: {
		auto down = loseTowerRank(m.state(), m.input(), "477 9");
		return down ? setOut(*down) : std::unexpected(down.error());
	}
	case TowerCase::Rank:
	case TowerCase::Flag5: {
		constexpr unsigned kFlag5 = 5;
		auto points = towerPointsOf(m.state(), m.input(), std::format("477 {}", *which));
		if (!points) {
			return std::unexpected(points.error());
		}
		return setOut(static_cast<TowerCase>(*which) == TowerCase::Rank ? (*points)[kPointsRank]
																		 : rom::le16(*points, kPointsFlags) >> kFlag5 & 1);
	}
	case TowerCase::SetFlag5: {
		constexpr std::uint8_t kFlag5Bit = 0x20;
		auto points = towerPointsToWrite(m.state(), m.input(), "477 11");
		if (!points) {
			return std::unexpected(points.error());
		}
		std::uint8_t &low = (**points)[kPointsFlags];
		low = static_cast<std::uint8_t>(value == 0 ? low & ~kFlag5Bit : low | kFlag5Bit);
		return Flow::Continue;
	}
	case TowerCase::WifiRecords:
		// The game opens its Wi-Fi app only when the save holds Wi-Fi data; the engine has no Wi-Fi.
		return setOut(1);
	case TowerCase::Stored:
		if (!m.input().towerStored) {
			return fail("477 15 needs the save's downloaded Tower record");
		}
		return setOut(*m.input().towerStored);
	case TowerCase::Unsaved: {
		auto mode = forfeitTowerSet(m.state(), m.input(), "477 14");
		return mode ? setOut(*mode) : std::unexpected(mode.error());
	}
	default:
		break;
	}
	if (towerCaseEmpty(*which)) {
		// Files 371 and 372 give variable 0. The game then writes its 0 to address 0, which breaks it in the harness
		// (script-commands/400-499.md, Command 477); the engine only goes on.
		return *out == 0 ? Result<Flow>(Flow::Continue) : setOut(0);
	}
	if (!tower) {
		return fail(std::format("477 case {:#x} needs the Tower's work block, which 475 makes", *which));
	}
	constexpr std::uint8_t kPrintShift = 1, kPrintBits = 3, kPartnerKeep = 0x1F;
	switch (static_cast<TowerCase>(*which)) {
	case TowerCase::Mode:
		return setOut(tower->mode);
	case TowerCase::Print:
		return setOut(tower->flags >> kPrintShift & kPrintBits);
	case TowerCase::SetPartner:
		tower->flags = static_cast<std::uint8_t>((tower->flags & kPartnerKeep) | (value & kPartnerBits) << kPartnerShift);
		return Flow::Continue;
	case TowerCase::Partner:
		return setOut(tower->flags >> kPartnerShift & kPartnerBits);
	case TowerCase::PickTeam: {
		constexpr std::uint8_t kLevelCap = 100;
		if (tower->partySize == 0 || tower->partySize > kTowerSlots) {
			return fail(std::format("477 30: a team of {}", tower->partySize));
		}
		m.state().teamPickScreen = TeamPickAsk{tower->partySize, kLevelCap};
		m.state().teamPick.reset();
		m.context().until = Until::TeamPick;
		return Flow::Yield;
	}
	case TowerCase::TakeTeam:
		return takeTeam(m, *tower) ? setOut(1) : setOut(0);
	case TowerCase::CheckTeam:
		return setOut(checkTeam(*tower));
	case TowerCase::PrintRibbon:
	case TowerCase::StreakRibbon: {
		auto field = towerRibbon(static_cast<TowerCase>(*which), *tower);
		if (!field) {
			return std::unexpected(field.error());
		}
		if (!*field) {
			return setOut(0);
		}
		auto any = giveTeamRibbon(m, *tower, **field);
		return any ? setOut(*any ? 1 : 0) : std::unexpected(any.error());
	}
	case TowerCase::Looks: {
		// The female look (0x61) for a player of gender 1, else 0; the partner's look from the table in mode 2. The
		// link friend's look (W + 0x12) is not kept: outside a link it is 0.
		constexpr std::uint16_t kFemaleLook = 0x61;
		constexpr std::uint8_t kPartnerWanted = 2, kPartnerLook = 1;
		const auto partner = static_cast<std::uint8_t>(tower->flags >> kPartnerShift & kPartnerBits);
		if (value == kPartnerWanted) {
			return setOut(partner);
		}
		if (value != kPartnerLook) {
			return setOut(tower->gender != 0 ? kFemaleLook : 0);
		}
		if (tower->mode != kPartnerMode) {
			return setOut(0);
		}
		const auto &looks = m.input().towerPartnerLooks;
		if (!looks || partner >= kTowerGivenPartners) {
			return fail(std::format("477 55 1 needs partner {}'s look", partner));
		}
		return setOut((*looks)[partner]);
	}
	case TowerCase::Partners: {
		// The five partners' teams in turn, the player's species and items taken (tools/harness/script_tower_partners.py).
		if (!m.input().towerSets) {
			return fail("477 56 needs the Tower's trainers and sets");
		}
		for (std::size_t i = 0; i < kTowerPartnerChoices; ++i) {
			auto team = buildTowerTeam(tower->random, *m.input().towerSets, static_cast<std::uint16_t>(kFirstTowerPartner + i),
									   tower->partySize, tower->species, tower->items, "477 56");
			if (!team) {
				return std::unexpected(team.error());
			}
			tower->partners[i] = *team;
		}
		return Flow::Continue;
	}
	case TowerCase::RankUp: {
		auto up = winTowerRank(m.state(), m.input(), *tower, "477 54");
		return up ? setOut(*up) : std::unexpected(up.error());
	}
	case TowerCase::Slot:
		if (value >= kTowerSlots) {
			return fail(std::format("477 53: no party slot {}", value));
		}
		return setOut(tower->slots[value]);
	case TowerCase::ClearLink:
		return Flow::Continue;
	case TowerCase::SetOver:
		return setOut(towerSetOver(tower->flags, tower->battle) ? 1 : 0);
	case TowerCase::SetLost:
	case TowerCase::SetWon: {
		auto ended = endTowerSet(m.state(), m.input(), *tower, static_cast<TowerCase>(*which) == TowerCase::SetWon,
								 std::format("477 {}", *which));
		return ended ? Result<Flow>(Flow::Continue) : std::unexpected(ended.error());
	}
	case TowerCase::KeepChallenge:
		keepTowerChallenge(m.state(), *tower);
		return Flow::Continue;
	case TowerCase::FoeLook:
		if (!m.input().classLooks || value >= tower->foes.size()) {
			return fail(std::format("477 41 {} needs the classes' looks and a foe 0 or 1", value));
		}
		return setOut(classLook(*m.input().classLooks, tower->foes[value].trainerClass));
	case TowerCase::Seed: {
		auto r = seedTower(m, *tower);
		return r ? setOut(*r) : std::unexpected(r.error());
	}
	case TowerCase::Trainers: {
		auto made = drawTowerTrainers(*tower);
		return made ? Result<Flow>(Flow::Continue) : std::unexpected(made.error());
	}
	default:
		break;
	}
	return fail(std::format("477 case {:#x} needs the Tower's work block, which is not made", *which));
}

}  // namespace

// 478 (values X and Y, variables S and I): member Y of partner X's team (477 56): S its species, I its first move
// (tools/harness/script_tower_partners.py). With no work block it fails.
Result<Flow> onTowerPartnerMember(Machine &m) {
	auto given = values<2>(m);
	auto s = given ? m.u16() : std::unexpected(given.error());
	auto i = s ? m.u16() : std::unexpected(s.error());
	if (!i) {
		return std::unexpected(i.error());
	}
	const auto [x, y] = *given;
	if (!m.state().tower || x >= kTowerPartnerChoices || y >= kTowerTeam) {
		return fail(std::format("478 asks for partner {}'s member {}", x, y));
	}
	const TowerFoeMon &member = m.state().tower->partners[x].team[y];
	auto set = setVariable(m.state(), *s, member.species);
	set = set ? setVariable(m.state(), *i, member.moves[0]) : set;
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 510 (byte X): foe X's intro, message 3 × its trainer of bank 613, waited out as 44's (the explainer's reading; the
// entry the game builds holds that number, tools/harness/script_tower_partners.py). A link or Wi-Fi foe's phrase is
// not played. With no work block nothing happens.
Result<Flow> onTowerIntro(Machine &m) {
	constexpr std::uint16_t kTowerIntros = 613, kMessagesATrainer = 3;
	auto x = m.u8();
	if (!x) {
		return std::unexpected(x.error());
	}
	if (!m.state().tower) {
		return Flow::Continue;
	}
	if (*x >= kTowerFoes || m.state().tower->foes[*x].trainer == kNoTowerTrainer) {
		return fail(std::format("510: no foe {}", *x));
	}
	const auto index = static_cast<std::uint16_t>(kMessagesATrainer * m.state().tower->foes[*x].trainer);
	m.state().message = Message{.bank = kTowerIntros, .index = index};
	m.state().windowOpen = true;
	m.context().until = Until::MessageOut;
	return Flow::Yield;
}

void addTowerCommands(Commands &c) {
	c.set(Command::Tower, onTower);
	c.set(Command::ForgetTower, onForgetTower);
	c.set(Command::MakeTower, onMakeTower);
	c.set(Command::FreeTower, onFreeTower);
	c.set(Command::TowerRoom, onTowerRoom);
	c.set(Command::StreakGift, onStreakGift);
	c.set(Command::SeenLegendsMessage, onSeenLegendsMessage);
	c.set(Command::TowerPartnerMember, onTowerPartnerMember);
	c.set(Command::TowerIntro, onTowerIntro);
	c.set(Command::JudgeGenes, onJudgeGenes);
	c.set(Command::MeetLinked, onMeetLinked);
}

}  // namespace pt::script
