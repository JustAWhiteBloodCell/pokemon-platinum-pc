// Moves known, the Pokétch, the Pokédex, the shoes and badges: what the engine does for each command
// (docs/design/script-runner.md).

#include <algorithm>
#include <array>
#include <bit>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/movement.h"
#include "script/score.h"

namespace pt::script {

namespace {

// 154, 214 and 197 (script-commands/100-199.md, Commands 154, 214 and 197).
Result<Flow> onMemberWithMove(Machine &m) {
	auto target = m.u16();
	auto move = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!target || !move) {
		return std::unexpected(!target ? target.error() : move.error());
	}
	if (!m.input().partySpecies || !m.input().partyMoves ||
		m.input().partyMoves->size() != m.input().partySpecies->size()) {
		return fail("154 asks for the party's moves, and none are given here");
	}
	std::uint16_t slot = kNoMember;
	for (std::size_t i = 0; i < m.input().partyMoves->size() && slot == kNoMember; ++i) {
		if ((*m.input().partySpecies)[i] != 0 && std::ranges::contains((*m.input().partyMoves)[i], *move)) {
			slot = static_cast<std::uint16_t>(i);
		}
	}
	auto set = setVariable(m.state(), *target, slot);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 767 (script-commands/700-799.md, Command 767): a party slot (a value) and a variable, which gets the member's Hidden
// Power type from the low bit of each IV, or kNoHiddenPower for the species that cannot learn it. An egg is not refused.
Result<Flow> onHiddenPowerType(Machine &m) {
	constexpr std::array<std::uint16_t, 16> kCannotLearn{10, 11, 13, 14, 129, 132, 202, 235, 265, 266, 268, 360, 374,
														  401, 412, 415};
	constexpr std::uint16_t kNoHiddenPower = 0xFFFF;
	constexpr unsigned kIvBits = 5, kStats = 6, kLowBitsAll = 63, kTypeSpan = 15, kSkippedType = 9;
	auto slot = values<1>(m);
	auto out = slot.and_then([&](std::array<std::uint16_t, 1>) { return m.u16(); });
	if (!out) {
		return std::unexpected(out.error());
	}
	if (!m.input().memberGenes) {
		return fail("767 asks for the party, and no party is given here");
	}
	const auto genes = m.input().memberGenes((*slot)[0]);
	if (!genes) {
		return fail(std::format("767 asks for party slot {}, past the party", (*slot)[0]));
	}
	std::uint16_t type = kNoHiddenPower;
	if (std::ranges::find(kCannotLearn, genes->species) == kCannotLearn.end()) {
		unsigned low = 0;
		for (unsigned stat = 0; stat < kStats; ++stat) {
			low |= (genes->ivs >> (kIvBits * stat) & 1) << stat;
		}
		type = static_cast<std::uint16_t>(low * kTypeSpan / kLowBitsAll + 1);
		if (type >= kSkippedType) {
			++type;
		}
	}
	auto set = setVariable(m.state(), *out, type);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 153 (script-commands/100-199.md, Command 153): a variable, a move and a party slot (values); the variable gets 1 when
// the member knows the move and is not an egg, else 0.
Result<Flow> onMemberKnowsMove(Machine &m) {
	auto target = m.u16();
	auto asked = target.and_then([&](std::uint16_t) { return values<2>(m); });
	if (!asked) {
		return std::unexpected(asked.error());
	}
	const auto [move, slot] = *asked;
	const auto &species = m.input().partySpecies;
	const auto &moves = m.input().partyMoves;
	if (!species || !moves || moves->size() != species->size()) {
		return fail("153 asks for the party's moves, and none are given here");
	}
	if (slot >= moves->size()) {
		return fail(std::format("153 asks party slot {}, past the party of {}", slot, moves->size()));
	}
	const bool knows = (*species)[slot] != 0 && std::ranges::contains((*moves)[slot], move);
	auto set = setVariable(m.state(), *target, knows ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 733 (script-commands/700-799.md, Command 733): a variable and a species (a value); the variable gets the first party
// slot whose member is that species and not an egg, else kNoSpeciesSlot.
Result<Flow> onMemberOfSpecies(Machine &m) {
	constexpr std::uint16_t kNoSpeciesSlot = 0xFF;
	auto target = m.u16();
	auto asked = target.and_then([&](std::uint16_t) { return values<1>(m); });
	if (!asked) {
		return std::unexpected(asked.error());
	}
	const auto &species = m.input().partySpecies;
	if (!species) {
		return fail("733 asks for the party's species, and none are given here");
	}
	const auto found = std::ranges::find(*species, (*asked)[0]);
	const auto slot = (*asked)[0] != 0 && found != species->end()
						  ? static_cast<std::uint16_t>(found - species->begin())
						  : kNoSpeciesSlot;
	auto set = setVariable(m.state(), *target, slot);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 715 (script-commands/700-799.md, Command 715): a variable and a species (a value). For a species, the variable gets
// how many members are that species, eggs not counted; for 0, it gets 1 when two members share a species, else 0.
Result<Flow> onSpeciesCount(Machine &m) {
	auto target = m.u16();
	auto asked = target.and_then([&](std::uint16_t) { return values<1>(m); });
	if (!asked) {
		return std::unexpected(asked.error());
	}
	const auto &species = m.input().partySpecies;
	if (!species) {
		return fail("715 asks for the party's species, and none are given here");
	}
	const std::uint16_t wanted = (*asked)[0];
	std::uint16_t answer = 0;
	if (wanted != 0) {
		answer = static_cast<std::uint16_t>(std::ranges::count(*species, wanted));
	} else {
		for (std::size_t i = 0; i < species->size() && answer == 0; ++i) {
			const std::uint16_t s = (*species)[i];
			answer = s != 0 && std::ranges::count(*species, s) > 1 ? 1 : 0;
		}
	}
	auto set = setVariable(m.state(), *target, answer);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 305-308 (script-commands/300-399.md, Commands 305-308).
Result<Flow> onGiveWatch(Machine &m) {
	if ((m.state().watch & kWatchGiven) != 0) {
		return fail("305 with the Pokétch given already, which held the game's script past 240 frames");
	}
	m.state().watch |= kWatchGiven;
	m.context().until = Until::Frames;
	m.context().wait = kWatchFrames - 1;
	return Flow::Yield;
}

Result<Flow> onAddWatchApp(Machine &m) {
	auto app = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!app) {
		return std::unexpected(app.error());
	}
	if (*app >= kWatchAppCount) {
		return fail(std::format("307 adds Pokétch app {}, past the {} the game keeps", *app, kWatchAppCount));
	}
	m.state().watchApps |= 1u << *app;
	if (*app == kWatchAppMarked) {
		m.state().watch |= kWatchAppMarkedBit;
	}
	return Flow::Continue;
}

// 345 and 346 (script-commands/300-399.md, Commands 345 and 346).
// 343 and 344 (script-commands/300-399.md, Commands 343 and 344): the Pokédex given, a byte of save section 7.
Result<Flow> onGiveDex(Machine &m) {
	m.state().dexGiven = true;
	return Flow::Continue;
}

// 556 (script-commands/500-599.md, Command 556): the Pokédex's gender page given, a byte of save section 7; goes on at
// once.
Result<Flow> onGiveDexGenders(Machine &m) {
	m.state().dexGenders = true;
	return Flow::Continue;
}

// 555 (script-commands/500-599.md, Command 555): the Pokédex's other languages' entries given, the next byte; goes on
// at once.
Result<Flow> onGiveDexLanguages(Machine &m) {
	m.state().dexLanguages = true;
	return Flow::Continue;
}

Result<Flow> onGiveShoes(Machine &m) {
	m.state().runningShoes = true;
	return Flow::Continue;
}

Result<std::uint16_t> hasBadgeAnswer(Machine &m) {
	auto operand = m.u16();
	auto badge = operand.and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!badge) {
		return std::unexpected(badge.error());
	}
	if (*badge >= kBadges) {
		return fail(std::format("347: there is no badge {}", *badge));
	}
	if (!m.input().badges) {
		return fail("347 asks for the badges, and no save is given here");
	}
	return static_cast<std::uint16_t>(((*m.input().badges | m.state().badgesGiven) >> *badge) & 1);
}

// 348 (script-commands/300-399.md, Command 348): a badge, a value. Badges 8 and more were not seen to change anything.
Result<Flow> onGiveBadge(Machine &m) {
	auto badge = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!badge) {
		return std::unexpected(badge.error());
	}
	if (*badge >= kBadges) {
		return fail(std::format("348: there is no badge {}", *badge));
	}
	m.state().badgesGiven = static_cast<std::uint8_t>(m.state().badgesGiven | 1u << *badge);
	return Flow::Continue;
}

// 349 (script-commands/300-399.md, Command 349): the badges held, 0-8, with those 348 gave.
Result<std::uint16_t> badgeCountAnswer(Machine &m) {
	if (!m.input().badges) {
		return fail("349 asks for the badges, and no save is given here");
	}
	return static_cast<std::uint16_t>(std::popcount(static_cast<std::uint8_t>(*m.input().badges | m.state().badgesGiven)));
}

}  // namespace

void addKeyCommands(Commands &c) {
	c.set(Command::MemberKnowsMove, onMemberKnowsMove);
	c.set(Command::HiddenPowerType, onHiddenPowerType);
	c.set(Command::MemberOfSpecies, onMemberOfSpecies);
	c.set(Command::SpeciesCount, onSpeciesCount);
	c.set(Command::HasBadge, given(Command::HasBadge, hasBadgeAnswer));
	c.set(Command::GiveBadge, onGiveBadge);
	c.set(Command::BadgeCount, given(Command::BadgeCount, badgeCountAnswer));
	c.set(Command::MemberWithMove, onMemberWithMove);
	c.set(Command::GiveWatch, onGiveWatch);
	c.set(Command::AddWatchApp, onAddWatchApp);
	c.set(Command::GiveDex, onGiveDex);
	c.set(Command::GiveDexGenders, onGiveDexGenders);
	c.set(Command::GiveDexLanguages, onGiveDexLanguages);
	c.set(Command::GiveShoes, onGiveShoes);
}

}  // namespace pt::script
