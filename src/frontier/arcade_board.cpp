#include "frontier/arcade_board.h"

#include <algorithm>
#include <format>
#include <span>
#include <utility>

#include "frontier/engine.h"
#include "frontier/facility.h"
#include "rom/bytes.h"

namespace pt::frontier {

namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

constexpr std::uint32_t kBoardOverlay = 108, kFrontierOverlay = 104;
constexpr rom::CodeTable kScores{kBoardOverlay, 0x1B9C}, kBattleBits{kBoardOverlay, 0x1BA0},
	kStepFrames{kBoardOverlay, 0x1BAF}, kWeights{kBoardOverlay, 0x1BD0}, kSetBits{kBoardOverlay, 0x1C38};
constexpr std::size_t kStepStride = 2;

struct ItemList {
	rom::CodeTable at;
	std::size_t count;
};
// By the round: 0-2, 3-5, and 6 or more sets cleared.
constexpr std::array<ItemList, kItemRounds> kBerryLists{
	{{{kFrontierOverlay, 0x11E28}, 8}, {{kFrontierOverlay, 0x11EB2}, 20}, {{kFrontierOverlay, 0x11E58}, 10}}};
constexpr std::array<ItemList, kItemRounds> kItemLists{
	{{{kFrontierOverlay, 0x11E6C}, 11}, {{kFrontierOverlay, 0x11E98}, 13}, {{kFrontierOverlay, 0x11E82}, 11}}};
constexpr std::uint16_t kSetsPerRound = 3;

// Panels 0-8 are the foe's side's, 9-17 the player's, 18-26 change the battle or the next board, 27-31 are the rest.
constexpr std::array<std::uint8_t, kPanelClasses + 1> kClassFrom{0, 9, 18, 27, kPanels};
// The panels that also go by the streak, by the row of ArcadeTables::battleBits.
constexpr std::array<std::uint8_t, kTimedPanels> kTimed{27, 24, 25, 26, 28, 29, 31};
constexpr std::uint8_t kSetBattles = 7, kMostSetBit = 6;
constexpr std::uint16_t kMostStreak = 9999, kPercent = 100;

// The board opens for 10 frames, then in three steps of 24; its cursor then runs for at most 900 frames.
constexpr std::uint16_t kOpening = 10 + 3 * 24, kTimer = 900;

rom::Result<std::vector<std::uint16_t>> readItems(const rom::Image &image, const ItemList &list) {
	auto bytes = rom::codeAt(image, list.at, 2 * list.count);
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	std::vector<std::uint16_t> out;
	for (std::size_t k = 0; k < list.count; ++k) {
		out.push_back(rom::le16(*bytes, 2 * k));
	}
	return out;
}

bool inPool(std::uint8_t panel, const ArcadeWork &w, const ArcadeTables &t) {
	const auto set = std::min<std::uint16_t>(w.setsCleared, kMostSetBit);
	if ((t.setBits[panel] >> set & 1) == 0) {
		return false;
	}
	const auto row = std::ranges::find(kTimed, panel);
	const unsigned battle = w.streak >= kMostStreak ? kMostSetBit : w.streak % kSetBattles;
	return row == kTimed.end() || (t.battleBits[static_cast<std::size_t>(row - kTimed.begin())] >> battle & 1) != 0;
}

}  // namespace

rom::Result<ArcadeTables> readArcadeTables(const rom::Image &image) {
	ArcadeTables out;
	struct Part {
		rom::CodeTable at;
		std::span<std::uint8_t> into;
	};
	for (const Part &p : {Part{kScores, out.scores}, Part{kBattleBits, out.battleBits}, Part{kSetBits, out.setBits}}) {
		auto bytes = rom::codeAt(image, p.at, p.into.size());
		if (!bytes) {
			return std::unexpected(rom::Error{"the Arcade's board: " + bytes.error().message});
		}
		std::ranges::copy(*bytes, p.into.begin());
	}
	auto weights = rom::codeAt(image, kWeights, kScoreRows * kPanelClasses);
	auto steps = weights ? rom::codeAt(image, kStepFrames, kStepStride * (kBoardSpeeds - 1) + 1) : weights;
	if (!steps) {
		return std::unexpected(rom::Error{"the Arcade's board: " + steps.error().message});
	}
	for (std::size_t k = 0; k < kScoreRows * kPanelClasses; ++k) {
		out.weights[k / kPanelClasses][k % kPanelClasses] = (*weights)[k];
	}
	for (std::size_t k = 0; k < kBoardSpeeds; ++k) {
		out.stepFrames[k] = (*steps)[kStepStride * k];
	}
	for (std::size_t round = 0; round < kItemRounds; ++round) {
		auto berries = readItems(image, kBerryLists[round]);
		auto items = berries ? readItems(image, kItemLists[round]) : berries;
		if (!items) {
			return std::unexpected(rom::Error{"the Arcade's items: " + items.error().message});
		}
		out.berries[round] = std::move(*berries);
		out.items[round] = std::move(*items);
	}
	return out;
}

ArcadeBoard openBoard(ArcadeWork &w, std::uint32_t &seed, const ArcadeTables &t) {
	ArcadeBoard board{.random = w.random, .opening = kOpening, .timer = kTimer};
	board.stepFrames = t.stepFrames[std::min<std::size_t>(w.speed, kBoardSpeeds - 1)];
	w.random = false;
	w.condition = 0;
	w.noEffect = false;
	w.boardDraw = fieldDraw(seed);
	board.cursor = static_cast<std::uint8_t>(fieldDraw(seed) % kBoardCells);
	std::array<std::vector<std::uint8_t>, kPanelClasses> pool;
	for (std::size_t c = 0; c < kPanelClasses; ++c) {
		for (std::uint8_t panel = kClassFrom[c]; panel < kClassFrom[c + 1]; ++panel) {
			if (inPool(panel, w, t)) {
				pool[c].push_back(panel);
			}
		}
	}
	const auto row = static_cast<std::size_t>(
		std::ranges::find_if(t.scores, [&](std::uint8_t least) { return w.score >= least; }) - t.scores.begin());
	for (std::uint8_t &cell : board.cells) {
		const std::uint16_t percent = fieldDraw(seed) % kPercent, pick = fieldDraw(seed);
		std::size_t c = 0;
		for (unsigned total = t.weights[row][0]; percent >= total && c + 1 < kPanelClasses;) {
			total += t.weights[row][++c];
		}
		std::size_t at = pool[c].empty() ? 0 : pick % pool[c].size();
		while (c + 1 < kPanelClasses && pool[c].empty()) {
			++c;  // the first panel of the next class; no draw more
		}
		cell = at < pool[c].size() ? pool[c][at] : kNoPanel;
	}
	return board;
}

bool stepBoard(ArcadeBoard &board, ArcadeWork &w, bool stop, std::uint32_t &seed) {
	if (board.opening > 0) {
		--board.opening;
		return false;
	}
	if (++board.counter >= board.stepFrames) {
		board.counter = 0;
		board.cursor = static_cast<std::uint8_t>((board.random ? fieldDraw(seed) : board.cursor + 1u) % kBoardCells);
	}
	--board.timer;
	if (!stop && board.timer > 0) {
		return false;
	}
	w.panel = board.cells[board.cursor];
	return true;
}

namespace {

constexpr std::uint8_t kSideKinds = 9;  // the kinds of panel each side has, in the same order

// What a panel of a side can change: the foe's three or the player's.
struct Target {
	std::array<std::uint16_t, kArcadeTeam> species{};
	std::array<std::uint8_t, kArcadeTeam> abilities{};
	std::array<std::uint32_t *, kArcadeTeam> status{};
	std::array<std::uint16_t *, kArcadeTeam> item{};
	bool *cut = nullptr;     // the HP
	bool *raised = nullptr;  // the level
};

using Immune = bool (*)(const std::array<std::uint8_t, 2> &types, std::uint8_t ability);
constexpr std::uint8_t kPoisonType = 3, kGround = 4, kSteel = 8, kFire = 10, kIce = 15;
constexpr std::uint8_t kLimber = 7, kInsomnia = 15, kImmunity = 17, kMagmaArmor = 40, kWaterVeil = 41,
					   kVitalSpirit = 72;

bool either(const std::array<std::uint8_t, 2> &types, std::uint8_t type) {
	return types[0] == type || types[1] == type;
}

struct StatusPanel {
	std::uint8_t kind;  // from the side's first panel
	std::uint32_t status;
	bool everyone;      // or one member, from the board's draw on
	Immune immune;
};
constexpr std::uint8_t kCutKind = 0, kSleepKind = 4, kBerryKind = 6, kItemKind = 7, kRaiseKind = 8;
constexpr std::uint32_t kPoison = 0x08, kBurn = 0x10, kFreeze = 0x20, kParalysis = 0x40;
constexpr std::uint32_t kLeastSleep = 2, kSleepBits = 3;
constexpr std::array<StatusPanel, 5> kStatusPanels{{
	{1, kPoison, true,
	 [](const auto &t, std::uint8_t a) { return either(t, kPoisonType) || either(t, kSteel) || a == kImmunity; }},
	// Ground, as the game tests, not Electric.
	{2, kParalysis, true, [](const auto &t, std::uint8_t a) { return either(t, kGround) || a == kLimber; }},
	{3, kBurn, true, [](const auto &t, std::uint8_t a) { return either(t, kFire) || a == kWaterVeil; }},
	{kSleepKind, 0, false, [](const auto &, std::uint8_t a) { return a == kInsomnia || a == kVitalSpirit; }},
	{5, kFreeze, false, [](const auto &t, std::uint8_t a) { return either(t, kIce) || a == kMagmaArmor; }},
}};

Result<void> giveStatus(ArcadeWork &w, const Target &side, const StatusPanel &p, std::uint32_t &seed,
						const script::Input &input) {
	bool any = false;
	for (std::size_t k = 0; k < kArcadeTeam; ++k) {
		const std::size_t member = p.everyone ? k : (w.boardDraw + k) % kArcadeTeam;
		if (side.species[member] >= input.speciesTypes.size()) {
			return fail(std::format("197: species {} has no types given", side.species[member]));
		}
		if (p.immune(input.speciesTypes[side.species[member]], side.abilities[member])) {
			continue;
		}
		any = true;
		*side.status[member] = p.kind == kSleepKind ? (fieldDraw(seed) & kSleepBits) + kLeastSleep : p.status;
		if (!p.everyone) {
			break;
		}
	}
	w.noEffect = !any;
	return {};
}

Result<void> applyToSide(ArcadeWork &w, const Target &side, std::uint8_t kind, std::uint32_t &seed,
						 const ArcadeTables &tables, const script::Input &input) {
	if (const auto p = std::ranges::find(kStatusPanels, kind, &StatusPanel::kind); p != kStatusPanels.end()) {
		return giveStatus(w, side, *p, seed, input);
	}
	if (kind == kCutKind) {
		*side.cut = true;
	} else if (kind == kRaiseKind) {
		*side.raised = true;
	} else {
		const auto &lists = kind == kBerryKind ? tables.berries : tables.items;
		const auto &list = lists[std::min<std::size_t>(w.setsCleared / kSetsPerRound, kItemRounds - 1)];
		if (list.empty()) {
			return fail("197 needs the panels' items");
		}
		for (std::uint16_t *item : side.item) {
			*item = list[w.boardDraw % list.size()];
		}
	}
	return {};
}

Result<Target> foeSide(ArcadeWork &w, const script::Input &input) {
	Target out{.cut = &w.foeSide.cut, .raised = &w.foeSide.raised};
	for (std::size_t k = 0; k < kArcadeTeam; ++k) {
		const script::TowerFoeMon &mon = w.foeMons[k];
		if (mon.species >= input.speciesAbilities.size()) {
			return fail(std::format("197: species {} has no abilities given", mon.species));
		}
		const auto &two = input.speciesAbilities[mon.species];
		out.species[k] = mon.species;
		out.abilities[k] = two[1] != 0 && (mon.personality & 1) != 0 ? two[1] : two[0];
		out.status[k] = &w.foeSide.status[k];
		out.item[k] = &w.foeSide.items[k];
	}
	return out;
}

Target playerSide(ArcadeWork &w) {
	Target out{.cut = &w.playerCut, .raised = &w.playerRaised};
	for (std::size_t k = 0; k < kArcadeTeam; ++k) {
		script::FacilityMember &p = w.party[k];
		out.species[k] = p.species;
		out.abilities[k] = p.ability;
		out.status[k] = &p.status;
		out.item[k] = &p.item;
	}
	return out;
}

}  // namespace

Result<void> applyPanel(ArcadeWork &w, std::uint32_t &seed, const ArcadeTables &tables, const script::Input &input) {
	constexpr std::uint8_t kFirstCondition = 18, kFaster = 24, kSlower = 25, kRandom = 26;
	constexpr std::array<BattleCondition, 6> kConditions{BattleCondition::Sun,  BattleCondition::Rain,
														 BattleCondition::Sand, BattleCondition::Hail,
														 BattleCondition::Fog,  BattleCondition::TrickRoom};
	if (w.panel >= kPanels) {
		return fail(std::format("197 with panel {}", w.panel));
	}
	if (w.panel < kSideKinds) {
		auto side = foeSide(w, input);
		return side ? applyToSide(w, *side, w.panel, seed, tables, input) : std::unexpected(side.error());
	}
	if (w.panel < kFirstCondition) {
		const Target side = playerSide(w);
		return applyToSide(w, side, static_cast<std::uint8_t>(w.panel - kSideKinds), seed, tables, input);
	}
	if (w.panel < kFaster) {
		w.condition = static_cast<std::uint16_t>(kConditions[w.panel - kFirstCondition]);
	} else if (w.panel == kFaster) {
		w.speed = std::min<std::uint8_t>(static_cast<std::uint8_t>(w.speed + 1), kBoardSpeeds - 1);
	} else if (w.panel == kSlower) {
		w.speed = w.speed == 0 ? std::uint8_t{0} : static_cast<std::uint8_t>(w.speed - 1);
	} else if (w.panel == kRandom) {
		w.random = true;
	}
	return {};  // 27 is 188's, 28, 29 and 31 the script's, and 30 does nothing
}

void takeArcadeBattle(ArcadeWork &w, const FacilityFought &fought, bool won) {
	constexpr std::array<std::uint8_t, kArcadeTeam + 1> kByFainted{6, 4, 2, 0}, kByStatus{8, 6, 4, 0};
	struct TurnStep {
		std::uint32_t below;
		std::uint8_t score;
	};
	constexpr std::array<TurnStep, 4> kByTurns{{{3, 10}, {5, 6}, {7, 4}, {9, 2}}};
	const auto fainted = std::ranges::count(fought.party, 0, &script::FacilityMember::hp);
	const auto ill = std::ranges::count_if(fought.party, [](const auto &p) { return p.status != 0; });
	const auto step = std::ranges::find_if(kByTurns, [&](const TurnStep &t) { return fought.turns < t.below; });
	const auto of = [](const auto &table, std::ptrdiff_t n) {
		return table[std::min(static_cast<std::size_t>(n), table.size() - 1)];
	};
	w.score = static_cast<std::uint8_t>(of(kByFainted, fainted) + of(kByStatus, ill) +
										(step == kByTurns.end() ? 0 : step->score));
	w.won = won;
	const bool swapped = w.panel == kSwapPanel;
	for (std::size_t k = 0; k < kArcadeTeam; ++k) {
		script::FacilityMember &p = w.party[k];
		if (swapped) {
			p.item = k < fought.foeItems.size() ? fought.foeItems[k] : p.item;
		} else if (k < fought.party.size()) {
			p.item = fought.party[k].item;
		}
		p.hp = p.maxHp;
		p.pp = p.maxPp;
		p.status = 0;
	}
	w.playerRaised = w.playerCut = false;
}

}  // namespace pt::frontier
