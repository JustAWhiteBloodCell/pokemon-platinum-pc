// Pokémon given and traded, the starters and the party pick: what the engine does for each command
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

Result<Flow> onHealParty(Machine &m) {
	m.state().heal = true;
	return Flow::Continue;
}

// 180 and 181 (script-commands/100-199.md, Commands 180 and 181): the starter screen, then its pick into
// kStarterVariable.
Result<Flow> onOpenStarters(Machine &m) {
	m.state().starterScreen = true;
	m.state().starterPick.reset();
	m.context().until = Until::Starter;
	return Flow::Yield;
}

Result<Flow> onTakeStarter(Machine &m) {
	if (!m.state().starterPick) {
		return fail("181 with no starter picked: the game reads a freed block there");
	}
	auto set = setVariable(m.state(), kStarterVariable, *m.state().starterPick);
	if (!set) {
		return std::unexpected(set.error());
	}
	m.state().starterPick.reset();
	return Flow::Continue;
}

// 150 (script-commands/100-199.md, Command 150): species, level and item (values), then the variable for the result.
Result<Flow> onGivePokemon(Machine &m) {
	auto read = values<3>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 3> v = *read;
	auto target = m.u16();
	if (!target) {
		return std::unexpected(target.error());
	}
	if (auto known = variable(m.state(), *target); !known) {
		return fail(std::format("150: {}", known.error().message));
	}
	m.state().gift = Gift{v[0], static_cast<std::uint8_t>(v[1]), v[2]};
	m.state().giftAdded = false;
	m.context().answer = *target;
	m.context().until = Until::Gift;
	m.context().wait = kGiftFrames - 1;
	return Flow::Yield;
}

// 151 (script-commands/100-199.md, Command 151): an egg of a species from a place (values). A full party takes nothing
// and the script goes on; otherwise the egg is given as 150 gives a Pokémon.
Result<Flow> onGiveEgg(Machine &m) {
	auto read = values<2>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 2> v = *read;
	const auto &party = m.input().partySpecies;
	if (!party) {
		return fail("151 with no party given");
	}
	if (party->size() >= kPartySize) {
		return Flow::Continue;
	}
	m.state().gift = Gift{v[0], 0, 0, static_cast<std::uint16_t>(kSpecialPlaces + v[1])};
	m.state().giftAdded = false;
	m.context().until = Until::Egg;
	m.context().wait = kGiftFrames - 1;
	return Flow::Yield;
}

// 187 (script-commands/100-199.md, Command 187): a party member's nickname from the naming screen. A slot (a value),
// then the variable that gets kNameWritten or kNameKept once the screen has closed.
Result<Flow> onNameMember(Machine &m) {
	auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	auto out = slot ? m.u16() : std::unexpected(slot.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto &party = m.input().partySpecies;
	if (!party) {
		return fail("187 with no party given");
	}
	if (*slot >= party->size()) {
		return fail(std::format("187 names party slot {} of {}", *slot, party->size()));
	}
	m.state().naming = Naming{static_cast<std::uint8_t>(*slot)};
	m.context().until = Until::Naming;
	m.context().answer = *out;
	return Flow::Yield;
}

// 625 (script-commands/600-699.md, Command 625): the naming screen for the stone's word, then the variable that gets
// kNameWritten for a word with a letter that is not a space, or kNameKept, once the screen has closed.
Result<Flow> onNameStoneWord(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (!m.state().stoneWord) {
		return fail("625 with no save given for the stone's word");
	}
	m.state().naming = Naming{.stoneWord = true};
	m.context().until = Until::Naming;
	m.context().answer = *out;
	return Flow::Yield;
}

// 550-554, 677 and 403 (script-commands/500-599.md, Commands 550-554): an in-game trade. 550 loads a record by its
// number (a byte), 552 gives the species its trainer wants, 553 trades a party member (a value) for it, 554 lets the
// record go.
Result<Flow> onLoadTrade(Machine &m) {
	auto n = m.u8();
	if (!n) {
		return std::unexpected(n.error());
	}
	if (*n >= m.input().tradeWanted.size()) {
		return fail(std::format("550 loads trade {}, and {} records are given here", *n, m.input().tradeWanted.size()));
	}
	m.state().trade = *n;
	return Flow::Continue;
}

Result<std::uint16_t> tradeWantedAnswer(Machine &m) {
	const std::optional<std::uint8_t> trade = m.state().trade;
	if (!trade || *trade >= m.input().tradeWanted.size()) {
		return fail("552 with no trade loaded: the game reads a freed block there");
	}
	return m.input().tradeWanted[*trade];
}

Result<Flow> onMakeTrade(Machine &m) {
	auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!slot) {
		return std::unexpected(slot.error());
	}
	if (!m.state().trade) {
		return fail("553 with no trade loaded: the game reads a freed block there");
	}
	if (*slot >= kPartySize) {
		return fail(std::format("553 trades party slot {}", *slot));
	}
	TradeDemo asked;
	asked.trade = *m.state().trade;
	asked.slot = static_cast<std::uint8_t>(*slot);
	m.state().tradeDemo = std::move(asked);
	m.context().until = Until::Trade;
	return Flow::Yield;
}

Result<Flow> onEndTrade(Machine &m) {
	m.state().trade.reset();
	return Flow::Continue;
}

// 677 opens the party screen to pick a member; 403 gives the pick, or kNoPartyPick. 401 opens the same screen without
// 677's check on the member picked, which the engine does not make either (script-commands/400-499.md, Command 401).
Result<Flow> onOpenPartyPick(Machine &m) {
	m.state().partyScreen = true;
	m.state().partyPick.reset();
	m.context().until = Until::PartyPick;
	return Flow::Yield;
}

// 404 (script-commands/400-499.md, Commands 404 and 405): the cursor's slot, the rank, the category and a switch, all
// values; with the switch non-zero no rank is needed. Opens the party screen as 677 does, with the contest's terms.
Result<Flow> onOpenContestPick(Machine &m) {
	std::array<std::uint16_t, 4> operands{};
	for (std::uint16_t &operand : operands) {
		auto read = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!read) {
			return std::unexpected(read.error());
		}
		operand = *read;
	}
	const auto [cursor, rank, category, anyRank] = operands;
	// The game keeps each as a byte of the screen's block.
	m.state().contestPick = ContestPick{static_cast<std::uint8_t>(cursor), static_cast<std::uint8_t>(category),
										static_cast<std::uint8_t>(anyRank != 0 ? 0 : rank)};
	return onOpenPartyPick(m);
}

// 405: two variables, the slot picked (kNoPartyPick for none) and 1 when the member was picked to see its summary,
// else 0.
Result<Flow> onContestPick(Machine &m) {
	auto slotOut = m.u16();
	auto summaryOut = slotOut.and_then([&](std::uint16_t) { return m.u16(); });
	if (!summaryOut) {
		return std::unexpected(summaryOut.error());
	}
	if (!m.state().contestPick || !m.state().partyPick) {
		return fail("405 with no screen of 404 closed before it");
	}
	for (const auto &[out, answer] : {std::pair{*slotOut, std::uint16_t{*m.state().partyPick}}, std::pair{*summaryOut, std::uint16_t{m.state().contestPick->summary}}}) {
		if (auto set = setVariable(m.state(), out, answer); !set) {
			return std::unexpected(set.error());
		}
	}
	m.state().contestPick.reset();
	return Flow::Continue;
}

// 656 (script-commands/600-699.md, Commands 656 and 657): the cursor's slot (a value); opens the party screen to pick
// a member for the Day Care.
Result<Flow> onOpenDayCarePick(Machine &m) {
	auto cursor = values<1>(m);
	if (!cursor) {
		return std::unexpected(cursor.error());
	}
	ContestPick pick;
	pick.cursor = static_cast<std::uint8_t>((*cursor)[0]);
	pick.dayCare = true;
	m.state().contestPick = pick;
	return onOpenPartyPick(m);
}

// 657: two variables, the slot picked (kNoPartyPick for none) and 1 when the member was picked to see its summary.
Result<Flow> onDayCarePick(Machine &m) {
	if (m.state().contestPick && !m.state().contestPick->dayCare) {
		return fail("657 after 404's screen");
	}
	return onContestPick(m);
}

// 406 (script-commands/400-499.md, Commands 406 and 407): a value, the party slot whose summary is shown first. The
// game waits until the summary screen closes; with no screen drawn it closes at once (O215).
Result<Flow> onOpenSummary(Machine &m) {
	auto slot = values<1>(m);
	if (!slot) {
		return std::unexpected(slot.error());
	}
	if ((*slot)[0] >= kPartySize) {
		return fail(std::format("406: no party slot {}", (*slot)[0]));
	}
	m.state().summaryShown = static_cast<std::uint8_t>((*slot)[0]);
	return Flow::Continue;
}

// 407: a variable, which gets the member on screen when the summary closed.
Result<Flow> onSummaryShown(Machine &m) {
	auto target = m.u16();
	if (!target) {
		return std::unexpected(target.error());
	}
	if (!m.state().summaryShown) {
		return fail("407 with no summary shown");
	}
	const std::uint8_t member = *std::exchange(m.state().summaryShown, std::nullopt);
	if (auto set = setVariable(m.state(), *target, member); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

Result<std::uint16_t> partyPickAnswer(Machine &m) {
	if (!m.state().partyPick) {
		return fail("403 with no party screen closed before it");
	}
	return *m.state().partyPick;
}

// 222 (script-commands/200-299.md, Command 222): the variable gets kStarterVariable's value.
Result<Flow> onReadStarter(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto species = variable(m.state(), kStarterVariable);
	if (!species) {
		return std::unexpected(species.error());
	}
	auto set = setVariable(m.state(), *out, *species);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 411 (script-commands/400-499.md, Command 411): a variable, then the slot left out (a value; 6 or more leaves none
// out).
Result<Flow> onCountFitBut(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto left = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!left) {
		return std::unexpected(left.error());
	}
	const auto fit = m.input().fitSlots;
	if (!fit) {
		return fail("411 needs the party");
	}
	std::uint16_t count = 0;
	for (std::uint16_t i = 0; i < kPartySlots; ++i) {
		if (i != *left && (*fit >> i & 1) != 0) {
			++count;
		}
	}
	if (auto set = setVariable(m.state(), *out, count); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

}  // namespace

void addGiftCommands(Commands &c) {
	c.set(Command::HealParty, onHealParty);
	c.set(Command::OpenStarters, onOpenStarters);
	c.set(Command::TakeStarter, onTakeStarter);
	c.set(Command::GivePokemon, onGivePokemon);
	c.set(Command::GiveEgg, onGiveEgg);
	c.set(Command::NameMember, onNameMember);
	c.set(Command::NameStoneWord, onNameStoneWord);
	c.set(Command::ReadStarter, onReadStarter);
	c.set(Command::CountFitBut, onCountFitBut);
	c.set(Command::LoadTrade, onLoadTrade);
	c.set(Command::TradeWanted, given(Command::TradeWanted, tradeWantedAnswer));
	c.set(Command::MakeTrade, onMakeTrade);
	c.set(Command::EndTrade, onEndTrade);
	c.set(Command::OpenPartyPick, onOpenPartyPick);
	c.set(Command::OpenPlainPick, onOpenPartyPick);
	c.set(Command::OpenContestPick, onOpenContestPick);
	c.set(Command::ContestPick, onContestPick);
	c.set(Command::OpenDayCarePick, onOpenDayCarePick);
	c.set(Command::DayCarePick, onDayCarePick);
	c.set(Command::OpenSummary, onOpenSummary);
	c.set(Command::SummaryShown, onSummaryShown);
	c.set(Command::PartyPick, given(Command::PartyPick, partyPickAnswer));
}

}  // namespace pt::script
