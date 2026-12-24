// The Battle Frontier's records and stars: what the engine does for each command (docs/design/script-runner.md).
// What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <algorithm>
#include <array>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/movement.h"

namespace pt::script {

namespace {

// 484 (script-commands/400-499.md, Command 484): `Input::frontierByte`, whole.
Result<Flow> onReadFrontierByte(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto byte = m.input().frontierByte;
	if (!byte) {
		return fail("484 needs the byte at save section 23 + 0xBDB ");
	}
	if (auto set = setVariable(m.state(), *out, *byte); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

namespace {
// The A that 709, 721, 725 and 732 take: 0-2; with 3 the game never goes on (script-commands/700-799.md, Commands 709
// and 721).
constexpr std::uint16_t kFrontierLevels = 3;
// The Factory's records: from 0x0A + 8A + 4B, the last streak at + 1 and the trades at + 3 (records-screen.md, The
// Battle Frontier's record); the Hall's last streak at 0x23 + 12A.
constexpr std::uint16_t kFactoryFirst = 0x0A, kFactoryPerLevel = 8, kFactoryPerMode = 4, kFactoryStreak = 1,
						kFactoryTrades = 3, kHallFirst = 0x23, kHallPerLevel = 12, kFactoryModes = 2;
// The Castle's records from 0x46 + 8A: the last streak at + 1 and points at + 2 made 0, + 5 to + 7 made 1; the
// Arcade's last streak at 0x5E + 2A + 1 (script-commands/700-799.md, Commands 725 and 732).
constexpr std::uint16_t kCastleFirst = 0x46, kCastlePerLevel = 8, kArcadeFirst = 0x5E, kArcadePerLevel = 2,
						kArcadeStreak = 1;
constexpr std::array<std::uint16_t, 2> kCastleZeroed{1, 2};
constexpr std::array<std::uint16_t, 3> kCastleOnes{5, 6, 7};

// Record `id` made 0, or 1 with `one`, whatever the save held.
void writeRecord(FrontierClears &clears, std::uint16_t id, bool one = false) {
	const auto bit = static_cast<std::uint8_t>(1 << id % 8);
	auto &set = one ? clears.ones : clears.records;
	auto &other = one ? clears.records : clears.ones;
	set[id / 8] = static_cast<std::uint8_t>(set[id / 8] | bit);
	other[id / 8] = static_cast<std::uint8_t>(other[id / 8] & ~bit);
	clears.values[id].reset();
}
void clearRecord(FrontierClears &clears, std::uint16_t id) { writeRecord(clears, id); }

// 725's and 732's one operand, A (a value).
Result<std::uint16_t> frontierLevel(Machine &m, std::uint16_t command) {
	auto level = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (level && *level >= kFrontierLevels) {
		return fail(std::format("{} {}: the game goes on only with A 0-2", command, *level));
	}
	return level;
}
}

// 709 A B (script-commands/700-799.md, Command 709): the Factory's last streak and trades for A and B, and its bit A +
// 4B.
Result<Flow> onClearFactoryStreak(Machine &m) {
	auto level = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!level) {
		return std::unexpected(level.error());
	}
	auto mode = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!mode) {
		return std::unexpected(mode.error());
	}
	if (*level >= kFrontierLevels || *mode >= kFactoryModes) {
		return fail(std::format("709 {} {}: the game goes on only with A 0-2 and B 0 or 1", *level, *mode));
	}
	FrontierClears &clears = m.state().frontierClears;
	const auto first = static_cast<std::uint16_t>(kFactoryFirst + kFactoryPerLevel * *level + kFactoryPerMode * *mode);
	clearRecord(clears, static_cast<std::uint16_t>(first + kFactoryStreak));
	clearRecord(clears, static_cast<std::uint16_t>(first + kFactoryTrades));
	clears.factory = static_cast<std::uint8_t>(clears.factory | 1 << (*level + kFactoryPerMode * *mode));
	return Flow::Continue;
}

// 721 A (script-commands/700-799.md, Command 721): the Hall's last streak for A, and its bit A.
Result<Flow> onClearHallStreak(Machine &m) {
	auto level = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!level) {
		return std::unexpected(level.error());
	}
	if (*level >= kFrontierLevels) {
		return fail(std::format("721 {}: the game goes on only with A 0-2", *level));
	}
	clearHallStreak(m.state().frontierClears, *level);
	return Flow::Continue;
}

namespace {
// 480's answer from the Tower's best streak and the bits of section 23 + 0x95C (script-commands/400-499.md, Command
// 480): three tiers of streak, each with a bit that ends the tier and a bit that picks the second answer.
struct StreakTier {
	std::uint16_t from;  // the streak the tier starts at
	std::uint8_t done, second;  // its bits of the marks
	std::uint16_t answer;  // with `second` set, answer + 3
};
constexpr std::array<StreakTier, 3> kStreakTiers{{{20, 13, 14, 1}, {50, 0, 2, 2}, {100, 1, 3, 3}}};
constexpr std::uint16_t kSecondAnswer = 3, kNoTier = 0;

std::uint16_t towerTier(std::uint16_t best, std::uint16_t marks) {
	const auto set = [&](std::uint8_t bit) { return (marks >> bit & 1) != 0; };
	if (std::ranges::all_of(kStreakTiers, [&](const StreakTier &t) { return set(t.done); })) {
		return kNoTier;
	}
	for (const StreakTier &t : kStreakTiers) {
		if (best < t.from) {
			return kNoTier;
		}
		if (!set(t.done)) {
			return static_cast<std::uint16_t>(t.answer + (set(t.second) ? kSecondAnswer : 0));
		}
	}
	return kNoTier;
}
}

// 480 (script-commands/400-499.md, Command 480): `towerTier` of `Input::towerBest` and `Input::frontierMarks`.
Result<Flow> onRankTowerStreak(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto best = m.input().towerBest, marks = m.input().frontierMarks;
	if (!best || !marks) {
		return fail("480 needs save section 23's u16 at + 0 and + 0x95C");
	}
	if (auto set = setVariable(m.state(), *out, towerTier(*best, *marks)); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 725 A (script-commands/700-799.md, Commands 725 and 732): the Castle's records for A, and its bit A.
Result<Flow> onClearCastleStreak(Machine &m) {
	constexpr std::uint16_t kCommand = 725;
	auto level = frontierLevel(m, kCommand);
	if (!level) {
		return std::unexpected(level.error());
	}
	clearCastleStreak(m.state().frontierClears, *level);
	return Flow::Continue;
}

// 732 A (script-commands/700-799.md, Commands 725 and 732): the Arcade's last streak for A, and its bit A.
Result<Flow> onClearArcadeStreak(Machine &m) {
	constexpr std::uint16_t kCommand = 732;
	auto level = frontierLevel(m, kCommand);
	if (!level) {
		return std::unexpected(level.error());
	}
	clearArcadeStreak(m.state().frontierClears, *level);
	return Flow::Continue;
}

// 702 (script-commands/700-799.md, Command 702): the flag counts here, the rest from `Input::savedStars`.
Result<Flow> onCountStars(Machine &m) {
	constexpr std::uint16_t kFirstAnyFlag = 0x968, kLastAnyFlag = 0x96C, kSavedMost = 3;
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto saved = m.input().savedStars;
	if (!saved || *saved > kSavedMost) {
		return fail("702 needs the Pokédex and save sections 12 and 23, and they are not given here");
	}
	std::uint16_t count = *saved;
	auto own = flag(m.state(), kFameFlag);
	if (!own) {
		return std::unexpected(own.error());
	}
	if (*own) {
		++count;
	}
	for (std::uint16_t n = kFirstAnyFlag; n <= kLastAnyFlag; ++n) {
		auto set = flag(m.state(), n);
		if (!set) {
			return std::unexpected(set.error());
		}
		if (*set) {
			++count;
			break;
		}
	}
	if (auto set = setVariable(m.state(), *out, count); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

}  // namespace

// 708 K (script-commands/700-799.md, Command 708): the Battle Frontier engine runs scene K, and the script waits until
// it is over (frontier-scripts.md, The engine). Whoever runs the engine starts the scene's first script.
Result<Flow> onStartFrontier(Machine &m) {
	auto scene = m.u8();
	if (!scene) {
		return std::unexpected(scene.error());
	}
	if (!m.input().frontierScene) {
		return fail("708 needs the Battle Frontier's scene table");
	}
	const auto row = m.input().frontierScene(*scene);
	if (!row) {
		return fail(std::format("708: no Battle Frontier scene {}", *scene));
	}
	frontier::State f;
	f.scene = *scene;
	f.file = row->file;
	f.messages = row->messages;
	m.state().frontier = std::move(f);
	m.context().until = Until::Frontier;
	return Flow::Yield;
}

void clearHallStreak(FrontierClears &clears, std::uint16_t kind) {
	clearRecord(clears, static_cast<std::uint16_t>(kHallFirst + kHallPerLevel * kind));
	clears.hall = static_cast<std::uint8_t>(clears.hall | 1 << kind);
}

void clearCastleStreak(FrontierClears &clears, std::uint16_t kind) {
	const auto first = static_cast<std::uint16_t>(kCastleFirst + kCastlePerLevel * kind);
	for (const std::uint16_t at : kCastleZeroed) {
		writeRecord(clears, static_cast<std::uint16_t>(first + at));
	}
	for (const std::uint16_t at : kCastleOnes) {
		writeRecord(clears, static_cast<std::uint16_t>(first + at), true);
	}
	clears.castle = static_cast<std::uint8_t>(clears.castle | 1 << kind);
	clears.castleSet = static_cast<std::uint8_t>(clears.castleSet & ~(1 << kind));
}

void clearArcadeStreak(FrontierClears &clears, std::uint16_t kind) {
	writeRecord(clears, static_cast<std::uint16_t>(kArcadeFirst + kArcadePerLevel * kind + kArcadeStreak));
	clears.arcade = static_cast<std::uint8_t>(clears.arcade | 1 << kind);
	clears.arcadeSet = static_cast<std::uint8_t>(clears.arcadeSet & ~(1 << kind));
}

void addFrontierCommands(Commands &c) {
	c.set(Command::StartFrontier, onStartFrontier);
	c.set(Command::CountStars, onCountStars);
	c.set(Command::ReadFrontierByte, onReadFrontierByte);
	c.set(Command::RankTowerStreak, onRankTowerStreak);
	c.set(Command::ClearFactoryStreak, onClearFactoryStreak);
	c.set(Command::ClearHallStreak, onClearHallStreak);
	c.set(Command::ClearCastleStreak, onClearCastleStreak);
	c.set(Command::ClearArcadeStreak, onClearArcadeStreak);
}

}  // namespace pt::script
