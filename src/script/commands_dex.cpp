// The Pokédex's count and rating, commands 289 and 291: what the engine does for each (docs/design/script-runner.md).
// What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <array>
#include <format>

#include "script/command_parts.h"

namespace pt::script {

namespace {

// A rating: counts up to `upTo` get message `message` of bank 383.
struct Rating {
	std::uint16_t upTo, message;
};
// 291's mode 0, by the regional seen count; at kRegionalComplete and past, kCompleteMessage or, with
// kRegionalCompleteFlag set, kCompleteFlagMessage (script-commands/200-299.md, Commands 289 and 291).
constexpr std::array<Rating, 12> kRegionalRatings{{{15, 6},
												   {30, 7},
												   {45, 8},
												   {60, 9},
												   {80, 10},
												   {100, 11},
												   {120, 12},
												   {140, 13},
												   {160, 14},
												   {180, 15},
												   {200, 16},
												   {209, 17}}};
constexpr std::uint16_t kCompleteMessage = 5, kCompleteFlagMessage = 4;
constexpr std::uint16_t kRegionalCompleteFlag = 0x9BA;
// 291's other modes, by the rated caught count. Two ranges give one message for the boy and the next for the girl; the
// last range takes every count past 481.
struct NationalRating {
	std::uint16_t upTo, message;
	bool byGender;
};
constexpr std::array<NationalRating, 19> kNationalRatings{{{39, 22, false},
														   {59, 23, false},
														   {89, 24, false},
														   {119, 25, false},
														   {149, 26, false},
														   {189, 27, false},
														   {229, 28, false},
														   {269, 29, false},
														   {309, 30, false},
														   {349, 31, false},
														   {379, 32, false},
														   {409, 33, false},
														   {429, 34, true},
														   {449, 36, false},
														   {459, 37, false},
														   {469, 38, false},
														   {475, 39, false},
														   {481, 40, false},
														   {0xFFFF, 41, true}}};
constexpr std::uint8_t kRegionalMode = 0;

Result<std::uint16_t> caughtAnswer(Machine &m) {
	if (!m.input().caught) {
		return fail("289 asks for the Pokédex, and none is given here");
	}
	return *m.input().caught;
}

Result<std::uint16_t> regionalRating(Machine &m) {
	if (!m.input().regionalSeen) {
		return fail("291 asks for the Pokédex, and none is given here");
	}
	const std::uint16_t seen = *m.input().regionalSeen;
	for (const Rating &r : kRegionalRatings) {
		if (seen <= r.upTo) {
			return r.message;
		}
	}
	auto bridge = flag(m.state(), kRegionalCompleteFlag);
	if (!bridge) {
		return std::unexpected(bridge.error());
	}
	return *bridge ? kCompleteFlagMessage : kCompleteMessage;
}

Result<std::uint16_t> nationalRating(Machine &m) {
	if (!m.input().ratedCaught) {
		return fail("291 asks for the Pokédex, and none is given here");
	}
	const std::uint16_t caught = *m.input().ratedCaught;
	for (const NationalRating &r : kNationalRatings) {
		if (caught <= r.upTo) {
			return static_cast<std::uint16_t>(r.message + (r.byGender ? m.state().gender : 0));
		}
	}
	return fail(std::format("291: no rating for {} caught", caught));
}

// 291 (script-commands/200-299.md, Commands 289 and 291): a mode (a raw byte), then a variable, which gets the
// rating's message number; mode 0 rates the regional seen count, any other the national caught count.
Result<Flow> onDexRating(Machine &m) {
	auto mode = m.u8();
	auto out = mode.and_then([&](std::uint8_t) { return m.u16(); });
	if (!out) {
		return std::unexpected(out.error());
	}
	auto rating = *mode == kRegionalMode ? regionalRating(m) : nationalRating(m);
	if (!rating) {
		return std::unexpected(rating.error());
	}
	auto set = setVariable(m.state(), *out, *rating);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 489 (script-commands/400-499.md, Command 489): a variable, which gets 1 when the Pokédex has kAllCaught species
// caught and seen, the rating's left-out species not counted, else 0.
Result<Flow> onDexAllCaught(Machine &m) {
	constexpr std::uint16_t kAllCaught = 482;
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (!m.input().ratedCaught) {
		return fail("489 asks for the Pokédex, and none is given here");
	}
	auto set = setVariable(m.state(), *out, *m.input().ratedCaught >= kAllCaught ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 548 (script-commands/500-599.md, Command 548): a party slot and a move (values). The move-learning screen opens on
// that member with the move, and the script waits until it closes (Game::closeMoveLearn).
Result<Flow> onTeachMove(Machine &m) {
	auto asked = values<2>(m);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	const auto [slot, move] = *asked;
	if (move == 0 || move == kRelearnMoves) {
		return fail(std::format("548: move {:#x} for party member {}", move, slot));
	}
	m.state().screen = Screen::MoveLearn;
	m.state().screenWords = {slot, move};
	m.state().screenFrames = 0;
	m.context().until = Until::Screen;
	return Flow::Yield;
}

// 543 (script-commands/500-599.md, Commands 543, 545 and 547): a variable, then a party slot (a value); the variable
// gets 1 when that member has a move to relearn, else 0. Goes on at once.
Result<Flow> onCanRelearn(Machine &m) {
	auto out = m.u16();
	auto slot = out ? m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); })
				   : std::unexpected(out.error());
	if (!slot) {
		return std::unexpected(slot.error());
	}
	const auto &relearns = m.input().partyRelearns;
	if (!relearns) {
		return fail("543 asks for the party, and no party is given here");
	}
	if (*slot >= relearns->size()) {
		return fail(std::format("543 asks for party slot {}, past the {} in the party", *slot, relearns->size()));
	}
	auto set = setVariable(m.state(), *out, (*relearns)[*slot] != 0 ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 545 (script-commands/500-599.md, Commands 543, 545 and 547): a party slot (a value). The move-learning screen opens on
// that member with the moves it can relearn, and the script waits until it closes (Game::closeMoveLearn); 547 then
// reads it as 549 does.
Result<Flow> onRelearnMove(Machine &m) {
	auto slot = values<1>(m);
	if (!slot) {
		return std::unexpected(slot.error());
	}
	m.state().screen = Screen::MoveLearn;
	m.state().screenWords = {(*slot)[0], kRelearnMoves};
	m.state().screenFrames = 0;
	m.context().until = Until::Screen;
	return Flow::Yield;
}

// 549: a variable, which gets 0 when 548's move was learnt, else kMoveNotLearnt.
Result<Flow> onMoveTaught(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const bool learnt = m.state().screenWords[1] == kMoveLearnt;
	auto set = setVariable(m.state(), *out, learnt ? kMoveLearnt : kMoveNotLearnt);
	if (!set) {
		return std::unexpected(set.error());
	}
	m.state().screenWords = {};
	return Flow::Continue;
}

}  // namespace

void addDexCommands(Commands &c) {
	c.set(Command::DexAllCaught, onDexAllCaught);
	c.set(Command::CaughtCount, given(Command::CaughtCount, caughtAnswer));
	c.set(Command::DexRating, onDexRating);
	c.set(Command::TeachMove, onTeachMove);
	c.set(Command::MoveTaught, onMoveTaught);
	c.set(Command::CanRelearn, onCanRelearn);
	c.set(Command::RelearnMove, onRelearnMove);
	c.set(Command::RelearnTaught, onMoveTaught);
}

}  // namespace pt::script
