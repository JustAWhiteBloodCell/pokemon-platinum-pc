#include "script/command_parts.h"

// The Day Care's commands (script-commands/400-499.md, The Day Care): reads of its two slots from what the runner is
// given, and the leaving, taking back and refusing that whoever keeps the party does.
namespace pt::script {
namespace {

// 446's messages by compatibility (sim::day_care::compatibilityMessage, kept here as the runner has no sim).
constexpr std::uint8_t kSameSpeciesOtherTrainer = 70, kFairly = 50, kNotMuch = 20;
// Game record 0x28 counts the Pokémon left (the explainer's reading, `likely`).
constexpr std::uint16_t kLeftRecord = 0x28;
// The message words the commands fill.
constexpr std::size_t kFirstWord = 0, kSecondWord = 1, kThirdWord = 2;

using Slots = std::array<std::optional<DayCareMember>, kDayCareSlots>;

Result<const Slots *> slots(Machine &m, Command command) {
	if (!m.input().dayCare) {
		return fail(std::format("{} asks for the Day Care, and no save gives it here", command));
	}
	return &*m.input().dayCare;
}

Result<std::size_t> slotOf(std::uint16_t n, Command command) {
	if (n >= kDayCareSlots) {
		return fail(std::format("{}: no Day Care slot {}", command, n));
	}
	return std::size_t{n};
}

void word(Machine &m, std::size_t at, Text text, std::uint16_t value) {
	m.state().buffers[at] = text;
	m.state().bufferValues[at] = value;
}

// Asks whoever keeps the party, and waits for the next frame, when it has been done.
Flow ask(Machine &m, DayCareAction action, std::uint16_t index, std::uint16_t variable = 0) {
	m.state().dayCareAsk = DayCareAsk{action, index, variable};
	m.context().until = Until::Frames;
	m.context().wait = 0;
	return Flow::Yield;
}

// 365: no operands. Word 0 is slot 0's nickname, word 2 its trainer's name and word 1 slot 1's nickname, each only
// for a filled slot.
Result<Flow> onNames(Machine &m) {
	auto d = slots(m, Command::DayCareNames);
	if (!d) {
		return std::unexpected(d.error());
	}
	if ((**d)[0]) {
		word(m, kFirstWord, Text::DayCareName, 0);
		word(m, kThirdWord, Text::DayCareTrainer, 0);
	}
	if ((**d)[1]) {
		word(m, kSecondWord, Text::DayCareName, 1);
	}
	return Flow::Continue;
}

// 366: a variable gets 1 with an egg waiting, else 0 with both slots empty, else the Pokémon left + 1.
Result<std::uint16_t> countAnswer(Machine &m) {
	auto d = slots(m, Command::DayCareEgg);
	if (!d) {
		return std::unexpected(d.error());
	}
	if (!m.input().eggWaiting) {
		return fail("366 asks for the Day Care's egg, and no save gives it here");
	}
	if (*m.input().eggWaiting) {
		return 1;
	}
	const auto left = static_cast<std::uint16_t>(std::ranges::count_if(**d, [](const auto &s) { return s.has_value(); }));
	return static_cast<std::uint16_t>(left == 0 ? 0 : left + 1);
}

// 412: a variable gets the party members that can fight with the Pokémon in the PC's boxes.
Result<std::uint16_t> fightersAnswer(Machine &m) {
	if (!m.input().fighters || !m.input().filledBoxSlots) {
		return fail("412 asks for the party and the boxes, and no save gives them here");
	}
	return static_cast<std::uint16_t>(*m.input().fighters + *m.input().filledBoxSlots);
}

// 446: a variable gets the message for how well the two get on: 70 → 0, 50 → 1, 20 → 2, else 3 (0 for others).
Result<std::uint16_t> compatibilityAnswer(Machine &m) {
	if (!m.input().dayCareCompatibility) {
		return fail("446 asks for the Day Care, and no save gives it here");
	}
	switch (*m.input().dayCareCompatibility) {
	case kSameSpeciesOtherTrainer: return 0;
	case kFairly: return 1;
	case kNotMuch: return 2;
	case 0: return 3;
	default: return 0;
	}
}

// 430 and 426: a variable and a slot (a value). 430: an empty slot gives 0; else word 0 is the nickname, word 1 the
// levels gained, and the variable gets them. 426: word 0 the nickname, word 1 the price, (levels + 1) × 100, which the
// variable gets; an empty slot counts no levels.
Commands::Meaning levelsOrPrice(Command command) {
	return [command](Machine &m) -> Result<Flow> {
		auto target = m.u16();
		auto n = target ? values<1>(m) : std::unexpected(target.error());
		auto slot = n ? slotOf((*n)[0], command) : std::unexpected(n.error());
		auto d = slot ? slots(m, command) : std::unexpected(slot.error());
		if (!d) {
			return std::unexpected(d.error());
		}
		const std::optional<DayCareMember> &member = (**d)[*slot];
		constexpr std::uint16_t kPricePerLevel = 100;
		std::uint16_t answer = 0;
		if (command == Command::DayCarePrice) {
			answer = static_cast<std::uint16_t>(((member ? member->levelsGained : 0) + 1u) * kPricePerLevel);
		} else if (member) {
			answer = member->levelsGained;
		}
		if (command == Command::DayCarePrice || member) {
			word(m, kFirstWord, Text::DayCareName, static_cast<std::uint16_t>(*slot));
			word(m, kSecondWord, Text::Number, answer);
		}
		auto set = setVariable(m.state(), *target, answer);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	};
}

// 431: an operand read and dropped, a party slot (a value) and a variable: word 0 gets the member's nickname, its
// letters copied, and the variable its species, an egg's too.
Result<Flow> onMemberSpecies(Machine &m) {
	auto ignored = m.u16();
	auto v = ignored ? values<1>(m) : std::unexpected(ignored.error());
	auto target = v ? m.u16() : std::unexpected(v.error());
	if (!target) {
		return std::unexpected(target.error());
	}
	const auto &species = m.input().partyHeldSpecies;
	if (!species || (*v)[0] >= species->size()) {
		return fail(std::format("431: no party member {}", (*v)[0]));
	}
	const auto &names = m.input().partyNames;
	if (!names || (*v)[0] >= names->size() || (*names)[(*v)[0]].size() > kMostLetters) {
		return fail(std::format("431: no name of party member {}", (*v)[0]));
	}
	word(m, kFirstWord, Text::Letters, 0);
	m.state().bufferLetters[kFirstWord] = (*names)[(*v)[0]];
	auto set = setVariable(m.state(), *target, (*species)[(*v)[0]]);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 444: four values, each cut to a byte: word a gets slot d's nickname and word b its level with what it gained. Word c
// gets a gender sign in the game, which is not shown here (O213).
Result<Flow> onWords(Machine &m) {
	auto v = values<4>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	const auto a = static_cast<std::uint8_t>((*v)[0]), b = static_cast<std::uint8_t>((*v)[1]),
			   c = static_cast<std::uint8_t>((*v)[2]), n = static_cast<std::uint8_t>((*v)[3]);
	auto slot = slotOf(n, Command::DayCareWords);
	auto d = slot ? slots(m, Command::DayCareWords) : std::unexpected(slot.error());
	if (!d) {
		return std::unexpected(d.error());
	}
	if (a >= bufferCount || b >= bufferCount || c >= bufferCount) {
		return fail(std::format("444: message words {}, {} and {} are past the {} kept", a, b, c, bufferCount));
	}
	const std::optional<DayCareMember> &member = (**d)[*slot];
	word(m, a, Text::DayCareName, n);
	word(m, b, Text::Number, member ? member->level : 0);
	word(m, c, Text::None, 0);
	return Flow::Continue;
}

// 432: a party slot (a value): the member is left in the Day Care, and game record 0x28 counts one.
Result<Flow> onLeave(Machine &m) {
	auto v = values<1>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	if (auto counted = addToRecord(m, std::to_underlying(Command::DayCareLeave), kLeftRecord, 1); !counted) {
		return std::unexpected(counted.error());
	}
	return ask(m, DayCareAction::Leave, (*v)[0]);
}

// 420: a variable and a slot (a value): the slot's Pokémon comes back, and the variable gets its species.
Result<Flow> onTakeBack(Machine &m) {
	auto target = m.u16();
	auto n = target ? values<1>(m) : std::unexpected(target.error());
	auto slot = n ? slotOf((*n)[0], Command::DayCareTakeBack) : std::unexpected(n.error());
	if (!slot) {
		return std::unexpected(slot.error());
	}
	if (auto known = variable(m.state(), *target); !known) {
		return fail(std::format("420: {}", known.error().message));
	}
	return ask(m, DayCareAction::TakeBack, static_cast<std::uint16_t>(*slot), *target);
}

// 798: a party slot (a value) and a variable, which gets 0 first; slot 0xFF does nothing more. A member holding the
// Griseous Orb gives it to the bag, or with no room the variable gets 0xFF and nothing changes; then the member is
// asked back to form 0 (play, a frame later than the game).
Result<Flow> onReturnOrb(Machine &m) {
	constexpr std::uint16_t kNoSlot = 0xFF, kGriseousOrb = 112, kNoRoom = 0xFF;
	auto v = values<1>(m);
	auto target = v ? m.u16() : std::unexpected(v.error());
	if (!target) {
		return std::unexpected(target.error());
	}
	if (auto set = setVariable(m.state(), *target, 0); !set) {
		return std::unexpected(set.error());
	}
	const std::uint16_t slot = (*v)[0];
	if (slot == kNoSlot) {
		return Flow::Continue;
	}
	const auto &held = m.input().partyHeldItems;
	if (!held || slot >= held->size()) {
		return fail(std::format("798: no party member {} given here", slot));
	}
	if ((*held)[slot] == kGriseousOrb) {
		if (!m.input().itemRoom) {
			return fail("798 asks for the bag, and no bag is given here");
		}
		auto fits = m.input().itemRoom(kGriseousOrb, 1, m.state().items);
		if (!fits) {
			return fail(std::format("798: {}", fits.error().message));
		}
		if (!*fits) {
			return setVariable(m.state(), *target, kNoRoom).transform([] { return Flow::Continue; });
		}
		m.state().items.push_back({kGriseousOrb, 1, false});
	}
	return ask(m, DayCareAction::ReturnOrb, slot);
}

// 421: a variable, which is read and not written; 422 and 423: no operands, nothing done.
Result<Flow> onVariableUnused(Machine &m) {
	auto target = m.u16();
	if (!target) {
		return std::unexpected(target.error());
	}
	if (auto known = variable(m.state(), *target); !known) {
		return fail(std::format("421: {}", known.error().message));
	}
	return Flow::Continue;
}

}  // namespace

void addDayCareCommands(Commands &c) {
	c.set(Command::DayCareNames, onNames);
	c.set(Command::DayCareEgg, given(Command::DayCareEgg, countAnswer));
	c.set(Command::DayCareFighters, given(Command::DayCareFighters, fightersAnswer));
	c.set(Command::DayCareCompatibility, given(Command::DayCareCompatibility, compatibilityAnswer));
	c.set(Command::DayCareLevels, levelsOrPrice(Command::DayCareLevels));
	c.set(Command::DayCarePrice, levelsOrPrice(Command::DayCarePrice));
	c.set(Command::DayCareMemberSpecies, onMemberSpecies);
	c.set(Command::DayCareWords, onWords);
	c.set(Command::DayCareLeave, onLeave);
	c.set(Command::DayCareTakeBack, onTakeBack);
	c.set(Command::DayCareRefuse, [](Machine &m) -> Result<Flow> { return ask(m, DayCareAction::Refuse, 0); });
	c.set(Command::DayCareGiveEgg, [](Machine &m) -> Result<Flow> { return ask(m, DayCareAction::GiveEgg, 0); });
	c.set(Command::DayCareVariable, onVariableUnused);
	c.set(Command::ReturnOrb, onReturnOrb);
	c.set(Command::DayCareNothing, [](Machine &) -> Result<Flow> { return Flow::Continue; });
	c.set(Command::DayCareNothingToo, [](Machine &) -> Result<Flow> { return Flow::Continue; });
}

}  // namespace pt::script
