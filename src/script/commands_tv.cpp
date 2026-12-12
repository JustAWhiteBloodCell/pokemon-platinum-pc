// Jubilife TV's draw of id numbers: what the engine does for each command (docs/design/script-runner.md).
// What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <array>
#include <format>
#include <optional>

#include "script/command_parts.h"

namespace pt::script {

namespace {

// The variable 590 reads, the day's number that 592 draws (script-commands/500-599.md, Commands 590, 591 and 593).
constexpr std::uint16_t kLotteryNumberVariable = 0x403C;
// 591's answers: where the best match is.
constexpr std::uint16_t kInParty = 0, kInBoxes = 1;

// 590 (script-commands/500-599.md, Commands 590, 591 and 593): a variable, which gets kLotteryNumberVariable's value.
Result<Flow> onLotteryNumber(Machine &m) {
	auto out = m.u16();
	auto number = out ? variable(m.state(), kLotteryNumberVariable) : std::unexpected(out.error());
	if (!number) {
		return std::unexpected(number.error());
	}
	auto set = setVariable(m.state(), *out, *number);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// How many decimal digits of `a` and `b` are equal, counted from the last and stopping at the first that differs.
std::uint16_t sameLastDigits(std::uint16_t a, std::uint16_t b) {
	constexpr std::uint16_t kDigits = 5, kBase = 10;
	std::uint16_t n = 0;
	while (n < kDigits && a % kBase == b % kBase) {
		++n;
		a = static_cast<std::uint16_t>(a / kBase);
		b = static_cast<std::uint16_t>(b / kBase);
	}
	return n;
}

// 591 (script-commands/500-599.md, Commands 590, 591 and 593): three variables, then a number (a value). The party's
// members that are not eggs, then the PC's slots that hold one that is not, are matched against the number by
// sameLastDigits; the first of the most digits in each wins, and the party's wins a tie. The variables get its slot
// (a box slot's index, box × 30 + slot), the digits and kInParty or kInBoxes; all 0 with no digit matched.
Result<Flow> onBestIdMatch(Machine &m) {
	std::array<std::uint16_t, 3> outs{};
	for (std::uint16_t &o : outs) {
		auto got = m.u16();
		if (!got) {
			return std::unexpected(got.error());
		}
		o = *got;
	}
	auto asked = values<1>(m);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	const auto &species = m.input().partySpecies;
	const auto &ids = m.input().partyTrainerIds;
	const auto &boxes = m.input().boxMembers;
	if (!species || !ids || ids->size() != species->size() || !boxes || boxes->size() != kBoxSlots) {
		return fail("591 needs the party's species and trainer ids and the PC's boxes");
	}
	const std::uint16_t number = (*asked)[0];
	std::uint16_t partySlot = 0, partyDigits = 0, boxSlot = 0, boxDigits = 0;
	for (std::size_t s = 0; s < ids->size(); ++s) {
		if (const std::uint16_t n = sameLastDigits((*ids)[s], number); (*species)[s] != 0 && n > partyDigits) {
			partySlot = static_cast<std::uint16_t>(s);
			partyDigits = n;
		}
	}
	for (std::size_t s = 0; s < boxes->size(); ++s) {
		const std::optional<BoxMember> &b = (*boxes)[s];
		if (const std::uint16_t n = b && !b->egg ? sameLastDigits(b->trainerId, number) : 0; n > boxDigits) {
			boxSlot = static_cast<std::uint16_t>(s);
			boxDigits = n;
		}
	}
	std::array<std::uint16_t, 3> answer{};
	if (partyDigits > 0 && partyDigits >= boxDigits) {
		answer = {partySlot, partyDigits, kInParty};
	} else if (boxDigits > 0) {
		answer = {boxSlot, boxDigits, kInBoxes};
	}
	for (std::size_t i = 0; i < outs.size(); ++i) {
		if (auto set = setVariable(m.state(), outs[i], answer[i]); !set) {
			return std::unexpected(set.error());
		}
	}
	return Flow::Continue;
}

// 593 (script-commands/500-599.md, Commands 590, 591 and 593): a buffer (a byte) and a box slot's index (a value);
// the buffer gets that slot's nickname. An index past the boxes or an empty slot is refused.
Result<Flow> onBufferBoxMemberName(Machine &m) {
	auto n = m.u8();
	auto index = n ? values<1>(m) : std::unexpected(n.error());
	if (!index) {
		return std::unexpected(index.error());
	}
	if (*n >= bufferCount) {
		return fail(std::format("message buffer {} is past the {} kept", *n, bufferCount));
	}
	const auto &boxes = m.input().boxMembers;
	const std::uint16_t at = (*index)[0];
	if (!boxes || at >= boxes->size() || !(*boxes)[at]) {
		return fail(std::format("593 names box slot {}, which holds no Pokémon", at));
	}
	m.state().buffers[*n] = Text::BoxMemberName;
	m.state().bufferValues[*n] = at;
	return Flow::Continue;
}

}  // namespace

void addTvCommands(Commands &c) {
	c.set(Command::LotteryNumber, onLotteryNumber);
	c.set(Command::BestIdMatch, onBestIdMatch);
	c.set(Command::BufferBoxMemberName, onBufferBoxMemberName);
}

}  // namespace pt::script
