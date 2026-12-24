// Messages, windows and signboards: what the engine does for each command (docs/design/script-runner.md).
// What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <algorithm>
#include <array>
#include <bit>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/score.h"
#include "script/movement.h"

namespace pt::script {

namespace {

// 58, 59: wait for the player to read on or leave the sign; the runner writes the answer.
Commands::Meaning waitSign(Command command, Until until) {
	return [command, until](Machine &m) -> Result<Flow> {
		std::optional<std::uint8_t> index;
		if (until == Until::Page) {
			auto i = m.u8();
			if (!i) {
				return std::unexpected(i.error());
			}
			index = *i;
		}
		auto answer = m.u16();
		if (!answer) {
			return std::unexpected(answer.error());
		}
		if (auto known = variable(m.state(), *answer); !known) {
			return fail(std::format("{}: {}", command, known.error().message));
		}
		if (index) {
			if (!m.state().board) {
				return fail("58: there is no signboard");
			}
			m.state().message = Message{m.context().messages, *index};
		}
		m.context().answer = *answer;
		m.context().until = until;
		return Flow::Yield;
	};
}

// 524 (script-commands/500-599.md, Command 524): no operands; shows the message of the script's bank that the talked-to
// person's event word 6 names, as 44 does.
Result<Flow> onShowTalkerMessage(Machine &m) {
	if (!m.input().talkerKind) {
		return fail("524 asks for the talked-to person, and no one was talked to here");
	}
	m.state().message = Message{m.context().messages, *m.input().talkerKind};
	m.state().windowOpen = true;
	m.context().until = Until::MessageOut;
	return Flow::Yield;
}

// The box says when the message is out (each page takes a press).
Result<Flow> onShowMessage(Machine &m) {
	auto index = m.u8();
	if (!index) {
		return std::unexpected(index.error());
	}
	m.state().message = Message{m.context().messages, *index};
	m.state().windowOpen = true;
	m.context().until = Until::MessageOut;
	return Flow::Yield;
}

// 43 (script-commands/000-099.md, Command 43): 44's message printed whole at once; the script goes on at once. The game
// is held while the glyphs load from the card, a load time the engine does not keep.
Result<Flow> onShowMessageAtOnce(Machine &m) {
	auto index = m.u8();
	if (!index) {
		return std::unexpected(index.error());
	}
	m.state().message = Message{.bank = m.context().messages, .index = *index, .atOnce = true};
	m.state().windowOpen = true;
	return Flow::Continue;
}

// 285 (script-commands/200-299.md, Command 285): two bytes, x and y, then a variable and a value, as written; opens the
// lift's floor box there for whoever draws the field, and sets the variable to kFloorBoxOpen (the box closes when it
// reads 0xFFFF). The game is held while its glyphs load; the engine goes on at once.
Result<Flow> onFloorBox(Machine &m) {
	constexpr std::uint16_t kFloorBoxOpen = 0xEEEE;
	auto x = m.u8();
	auto y = x ? m.u8() : std::unexpected(x.error());
	auto variableId = y ? m.u16() : std::unexpected(y.error());
	auto shown = variableId ? m.u16() : std::unexpected(variableId.error());
	if (!shown) {
		return std::unexpected(shown.error());
	}
	if (auto set = setVariable(m.state(), *variableId, kFloorBoxOpen); !set) {
		return std::unexpected(set.error());
	}
	m.state().floorBox = FloorBox{*x, *y, *variableId, *shown};
	return Flow::Continue;
}

// 45 (script-commands/000-099.md, Command 45): 44 with the message's number in a value, of which the low byte counts.
Result<Flow> onShowMessageBy(Machine &m) {
	auto index = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!index) {
		return std::unexpected(index.error());
	}
	m.state().message = Message{m.context().messages, static_cast<std::uint8_t>(*index)};
	m.state().windowOpen = true;
	m.context().until = Until::MessageOut;
	return Flow::Yield;
}

// 46 (script-commands/000-099.md, Command 46): 45 whose printing a press does not hurry.
Result<Flow> onShowMessageUnhurried(Machine &m) {
	auto shown = onShowMessageBy(m);
	if (shown && m.state().message) {
		m.state().message->unhurried = true;
	}
	return shown;
}

// 507 (script-commands/500-599.md, Command 507): 44 with the bank and the message's number as values, the number a
// full u16.
Result<Flow> onShowBankMessage(Machine &m) {
	auto shown = values<2>(m);
	if (!shown) {
		return std::unexpected(shown.error());
	}
	m.state().message = Message{(*shown)[0], (*shown)[1]};
	m.state().windowOpen = true;
	m.context().until = Until::MessageOut;
	return Flow::Yield;
}

// 621 (script-commands/600-699.md, Command 621): 44 with the message's number a u16 as written, printed in other
// glyphs.
Result<Flow> onShowOtherGlyphs(Machine &m) {
	auto index = m.u16();
	if (!index) {
		return std::unexpected(index.error());
	}
	m.state().message = Message{m.context().messages, *index, true};
	m.state().windowOpen = true;
	m.context().until = Until::MessageOut;
	return Flow::Yield;
}

Result<Flow> onWaitPress(Machine &m) {
	m.context().until = Until::Press;
	return Flow::Yield;
}

// 48 waits as 49 does (game-scripts.md, Command 48).
Result<Flow> onWaitKey(Machine &m) {
	m.context().until = Until::Press;
	return Flow::Yield;
}

// 50 waits as 48 does, but a direction ends it too (game-scripts.md, Command 50).
Result<Flow> onWaitKeyOrWay(Machine &m) {
	m.context().until = Until::PressOrWay;
	return Flow::Yield;
}

// 757 (script-commands/700-799.md, Command 757): a buffer (a byte), a 4-byte number, a style and a count of digits.
// Style 0 takes the number's own count and pads nothing, 1 pads with spaces, 2 with zeros, 3 pads nothing. A number
// with more digits than the count gives a text not known, and so do styles past 3.
// Buffer `n` gets `number` in `style` with `count` digits, as 757 and 640 give it; `command` names the asker.
Result<Flow> bufferPadded(Machine &m, std::uint16_t command, std::uint8_t n, std::uint32_t number, std::uint8_t style,
						  std::uint8_t count) {
	if (n >= bufferCount) {
		return fail(std::format("{}: message buffer {} is past the {} kept", command, n, bufferCount));
	}
	constexpr std::array<NumberPad, 4> kPads{NumberPad::None, NumberPad::Spaces, NumberPad::Zeros, NumberPad::None};
	if (style >= kPads.size()) {
		return fail(std::format("{} with style {}: what the game writes is not known", command, style));
	}
	std::uint8_t own = 1;
	for (std::uint32_t rest = number / 10; rest != 0; rest /= 10) {
		++own;
	}
	const std::uint8_t digits = style == 0 ? own : count;
	if (own > digits) {
		return fail(std::format("{}: {} has more than {} digits, and the game's text for it is not known", command,
								number, digits));
	}
	m.state().buffers[n] = Text::PaddedNumber;
	m.state().bufferNumbers[n] = BufferNumber{number, digits, kPads[style]};
	return Flow::Continue;
}

Result<Flow> onBufferPaddedNumber(Machine &m) {
	auto n = m.u8();
	auto value = n ? m.s32() : std::unexpected(n.error());
	auto style = value ? m.u8() : std::unexpected(value.error());
	auto count = style ? m.u8() : std::unexpected(style.error());
	if (!count) {
		return std::unexpected(count.error());
	}
	return bufferPadded(m, 757, *n, static_cast<std::uint32_t>(*value), *style, *count);
}

// 640 (script-commands/600-699.md, Command 640): 757 with a value in place of the 4-byte number.
Result<Flow> onBufferValueNumber(Machine &m) {
	auto n = m.u8();
	if (!n) {
		return std::unexpected(n.error());
	}
	auto value = values<1>(m);
	if (!value) {
		return std::unexpected(value.error());
	}
	auto style = m.u8();
	auto count = style ? m.u8() : std::unexpected(style.error());
	if (!count) {
		return std::unexpected(count.error());
	}
	return bufferPadded(m, 640, *n, (*value)[0], *style, *count);
}

// 207 (script-commands/200-299.md, Command 207): a boy's other character is entry 1, a girl's entry 0.
Result<Flow> onBufferOtherName(Machine &m) {
	auto n = m.u8();
	if (!n) {
		return std::unexpected(n.error());
	}
	if (*n >= bufferCount) {
		return std::unexpected(Error{std::format("message buffer {} is past the {} kept", *n, bufferCount)});
	}
	m.state().buffers[*n] = Text::OtherName;
	m.state().bufferValues[*n] = m.state().gender == 0 ? 1 : 0;
	return Flow::Continue;
}

// The starter `ahead` places on from the player's in the round 387, 390, 393, into the buffer the operand names as
// `kind`: 220 (script-commands/200-299.md, Command 220) names the rival's, one on, and 834 (script-commands/800-899.md,
// Command 834) the third, two on, in a colour. A value off the round counts as 393.
Commands::Meaning bufferStarter(std::size_t ahead, Text kind) {
	return [ahead, kind](Machine &m) -> Result<Flow> {
		auto n = m.u8();
		if (!n) {
			return std::unexpected(n.error());
		}
		if (*n >= bufferCount) {
			return std::unexpected(Error{std::format("message buffer {} is past the {} kept", *n, bufferCount)});
		}
		auto picked = variable(m.state(), kStarterVariable);
		if (!picked) {
			return std::unexpected(picked.error());
		}
		const auto at = std::ranges::find(kStarters, *picked);
		const std::size_t from = at != kStarters.end() ? static_cast<std::size_t>(at - kStarters.begin()) : kStarters.size() - 1;
		m.state().buffers[*n] = kind;
		m.state().bufferValues[*n] = kStarters[(from + ahead) % kStarters.size()];
		return Flow::Continue;
	};
}

// 219 (script-commands/200-299.md, Command 219): a buffer (a byte), which gets the name of the species in the starter
// variable, as it stands.
Result<Flow> onBufferPlayerStarter(Machine &m) {
	auto n = m.u8();
	auto picked = n.and_then([&](std::uint8_t) { return variable(m.state(), kStarterVariable); });
	if (!picked) {
		return std::unexpected(picked.error());
	}
	if (*n >= bufferCount) {
		return std::unexpected(Error{std::format("message buffer {} is past the {} kept", *n, bufferCount)});
	}
	m.state().buffers[*n] = Text::SpeciesName;
	m.state().bufferValues[*n] = *picked;
	return Flow::Continue;
}

Result<Flow> onCloseMessage(Machine &m) {
	m.state().message.reset();
	m.state().windowOpen = false;
	return Flow::Continue;
}

// The box's last picture stays where it was drawn, so the message is kept for whoever draws it.
Result<Flow> onDropWindow(Machine &m) {
	m.state().windowOpen = false;
	return Flow::Continue;
}

Result<Flow> onBufferMemberName(Machine &m) {
	auto n = m.u8();
	auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!n || !slot) {
		return std::unexpected(!n ? n.error() : slot.error());
	}
	if (*n >= bufferCount) {
		return fail(std::format("message buffer {} is past the {} kept", *n, bufferCount));
	}
	if (!m.input().partySpecies || *slot >= m.input().partySpecies->size()) {
		return fail(std::format("214 names party slot {}, past the party", *slot));
	}
	m.state().buffers[*n] = Text::MemberName;
	m.state().bufferValues[*n] = *slot;
	return Flow::Continue;
}

// 208 (script-commands/200-299.md, Command 208): a party member's species name, the slot a value.
Result<Flow> onBufferMemberSpecies(Machine &m) {
	auto n = m.u8();
	auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!n || !slot) {
		return std::unexpected(!n ? n.error() : slot.error());
	}
	if (*n >= bufferCount) {
		return fail(std::format("message buffer {} is past the {} kept", *n, bufferCount));
	}
	if (!m.input().partySpecies || *slot >= m.input().partySpecies->size()) {
		return fail(std::format("208 names party slot {}, past the party", *slot));
	}
	m.state().buffers[*n] = Text::SpeciesName;
	m.state().bufferValues[*n] = (*m.input().partySpecies)[*slot];
	return Flow::Continue;
}

// 54, 56, 57: signboards. The field gives picture 0 the sign's own (FieldWorld::place).
Result<Flow> onShowBoard(Machine &m) {
	auto index = m.u8();
	auto style = index.and_then([&](std::uint8_t) { return m.u8(); });
	auto picture = style.and_then([&](std::uint8_t) { return m.u16(); });
	auto unused = picture.and_then([&](std::uint16_t) { return m.u16(); });
	if (!unused) {
		return std::unexpected(unused.error());
	}
	if (*style > kBoardMostStyle) {
		return fail(std::format("54: signboard style {} is not one the scripts use", *style));
	}
	m.state().board = Board{*style, *picture, boardRequest::kNone, 0, false};
	m.state().message = Message{m.context().messages, *index};
	m.context().until = Until::MessageOut;
	return Flow::Yield;
}

// 55: a board with no message, posted as request 1 (game-scripts.md, Signboards).
Result<Flow> onBuildBoard(Machine &m) {
	auto style = m.u8();
	auto picture = style.and_then([&](std::uint8_t) { return m.u16(); });
	if (!picture) {
		return std::unexpected(picture.error());
	}
	if (*style > kBuiltBoardMostStyle) {
		return fail(std::format("55: signboard style {} is not one the scripts use", *style));
	}
	m.state().board = Board{*style, *picture, boardRequest::kBuild, 0, false};
	return Flow::Continue;
}

Result<Flow> onBoardRequest(Machine &m) {
	auto request = m.u8();
	if (!request) {
		return std::unexpected(request.error());
	}
	if (!m.state().board) {
		return fail("56: there is no signboard");
	}
	if (*request == boardRequest::kRemove) {
		m.state().board.reset();
		m.state().message.reset();
	} else if (*request == boardRequest::kClose || *request == boardRequest::kOpen) {
		m.state().board->request = *request;
		m.state().board->frames = 0;
	} else {
		return fail(std::format("56: signboard request {} has no known meaning", *request));
	}
	return Flow::Continue;
}

Result<Flow> onWaitBoard(Machine &m) {
	if (!m.state().board || m.state().board->request == boardRequest::kNone) {
		return Flow::Continue;
	}
	m.context().until = Until::Board;
	m.context().answer = m.state().board->request;  // what is served decides when the script goes on
	return Flow::Yield;
}

Result<Flow> onOpenWindow(Machine &m) {
	m.state().windowOpen = true;
	return Flow::Continue;
}

// A missing line is refused: the game's wait then is not explained (O45).
Result<Flow> onTrainerLine(Machine &m) {
	auto ops = pair(m);
	if (!ops) {
		return std::unexpected(ops.error());
	}
	auto trainer = value(m.state(), ops->first);
	auto kind = value(m.state(), ops->second);
	if (!trainer || !kind) {
		return std::unexpected(!trainer ? trainer.error() : kind.error());
	}
	if (!m.input().trainerText) {
		return fail("230 asks for a trainer's line, and no trainer messages are given here");
	}
	const auto entry = m.input().trainerText(*trainer, *kind);
	if (!entry) {
		return fail(std::format("230: trainer {}, kind {}: the trainer has no line of that kind", *trainer, *kind));
	}
	m.state().message = Message{kTrainerBank, *entry};
	m.state().windowOpen = true;
	m.context().until = Until::MessageOut;
	return Flow::Yield;
}

}  // namespace

std::uint8_t boardUnder(const Board &board) {
	constexpr unsigned kUpdateFrames = 2, kUpdatePixels = 16;
	const unsigned moved = std::min<unsigned>((board.frames + 1u) / kUpdateFrames * kUpdatePixels, kBoardUnder);
	switch (board.request) {
	case boardRequest::kOpen:
		return static_cast<std::uint8_t>(board.up ? 0 : kBoardUnder - moved);
	case boardRequest::kClose:
		return static_cast<std::uint8_t>(board.up ? moved : kBoardUnder);
	default:
		return board.up ? 0 : kBoardUnder;
	}
}

void addTextCommands(Commands &c) {
	c.set(Command::BufferValueNumber, onBufferValueNumber);
	c.set(Command::ShowMessage, onShowMessage);
	c.set(Command::ContestMessage, onShowMessage);  // 47: 44 off-link
	c.set(Command::ShowTalkerMessage, onShowTalkerMessage);
	c.set(Command::ShowMessageAtOnce, onShowMessageAtOnce);
	c.set(Command::FloorBox, onFloorBox);
	c.set(Command::ShowMessageBy, onShowMessageBy);
	c.set(Command::ShowMessageUnhurried, onShowMessageUnhurried);
	c.set(Command::ShowOtherGlyphs, onShowOtherGlyphs);
	c.set(Command::WaitPress, onWaitPress);
	c.set(Command::WaitKey, onWaitKey);
	c.set(Command::WaitKeyOrWay, onWaitKeyOrWay);
	c.set(Command::BufferOtherName, onBufferOtherName);
	c.set(Command::BufferRivalStarter, bufferStarter(1, Text::SpeciesName));
	c.set(Command::BufferPlayerStarter, onBufferPlayerStarter);
	c.set(Command::BufferThirdStarter, bufferStarter(2, Text::ColouredSpeciesName));
	c.set(Command::BufferPaddedNumber, onBufferPaddedNumber);
	c.set(Command::CloseMessage, onCloseMessage);
	c.set(Command::DropWindow, onDropWindow);
	c.set(Command::BufferMemberName, onBufferMemberName);
	c.set(Command::BufferMemberSpecies, onBufferMemberSpecies);
	c.set(Command::ShowBankMessage, onShowBankMessage);
	c.set(Command::ShowBoard, onShowBoard);
	c.set(Command::BuildBoard, onBuildBoard);
	c.set(Command::BoardRequest, onBoardRequest);
	c.set(Command::WaitBoard, onWaitBoard);
	c.set(Command::BoardPage, waitSign(Command::BoardPage, Until::Page));
	c.set(Command::LeaveSign, waitSign(Command::LeaveSign, Until::Leave));
	c.set(Command::OpenWindow, onOpenWindow);
	c.set(Command::TrainerLine, onTrainerLine);
}

}  // namespace pt::script
