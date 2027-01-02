#include "formats/move_animation.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>

namespace pt::formats::move_animation {

namespace {

constexpr std::size_t kWord = 4;
constexpr std::uint32_t kMaxCommands = 65536;
constexpr std::size_t kDepth = 3;  // loops and calls each

enum Command : std::uint32_t {
	kWait = 0, kTaskWait = 1, kLoop = 2, kLoopEnd = 3, kEnd = 4, kPlay = 5, kCall = 10, kReturn = 11, kByForm = 13, kIfEqual = 14,
	kJump = 15, kPlayPanned = 22, kPlaySwept = 24, kPlayAgain = 25, kPlayLater = 26, kStop = 44, kList = 45, kBlock = 55, kIfKind = 64, kCry = 65,
	kCryWait = 66, kSwitch = 70, kIfTrue = 71, kIfSame = 72, kLongList = 78, kOtherTaskWait = 20, kPictureEnd = 53,
};
constexpr std::uint32_t kCommandCount = 85;
constexpr std::uint32_t kOfAttacker = 0;  // 64's first word: whose side it asks for, the target's if not
constexpr std::uint8_t kNotReached = 0xFF;  // a command that does not move on, which no script may reach
// Operand words after each command word (move-animations.md, Commands); 45 and 78 add a count of their own.
constexpr std::array<std::uint8_t, kCommandCount> kOperands{
	1, 0, 1, 0, 0, 1, kNotReached, kNotReached, 2, kNotReached, 1, 0, 2, 2, 2, 1, 2, 2, 2, 0, 0,  // 0-20
	1, 2, 1, 5, 4, 3, kNotReached, kNotReached, 0, 3, 2, 1, 1, 3, 5, 5,                            // 21-36
	kNotReached, kNotReached, kNotReached, kNotReached, kNotReached, kNotReached, kNotReached,    // 37-43
	1, 2, 3, 4, 8, 6, 0, 2, 2, 1, kNotReached, 0, 0, 1, 4, 0, 1, 1, 2, 2, 3,                       // 44-64
	3, 1, 0, 1, 1, 5, 1, 1, 8, 2, 3, 2, 2, 9, 8, 1, 2, 3, 1, 0,                                    // 65-84
};
// The scripts run once every 2 frames (move-animations.md, Time and sound).
constexpr std::uint32_t kFramesATick = 2, kMaxTicks = 65536;
constexpr std::size_t kListCount = 2, kLongListCount = 9;  // the operand that holds 45's and 78's own count

// Measured in the game (tools/harness/audio_move_waits.py): the waits of these moves that a sound follows, for an attacker on either side.
struct Held {
	std::size_t move = 0;
	PictureWait wait{};
};
constexpr std::array<Held, 6> kHeld{
	{{184, {11, 26}}, {207, {30, 22}}, {232, {30, 75}}, {259, {58, 40}}, {269, {98, 123}}, {288, {11, 26}}}};

struct Walk {
	Bytes script;
	std::size_t words = 0;
	bool foe = false;  // the attacker is on the foe's side
	bool atPartner = false;	 // and its target is beside it
	Form form = Form::First;
	std::span<const PictureWait> waits{};
	std::size_t at = 0;  // in words
	std::uint32_t frame = 0;
	std::array<std::size_t, kDepth> calls{};
	std::size_t callDepth = 0;
	struct Loop {
		std::size_t start = 0;
		std::uint32_t left = 0;
	};
	std::array<Loop, kDepth> loops{};
	std::size_t loopDepth = 0;

	std::optional<std::uint32_t> word(std::size_t i) const {
		return i < words ? std::optional(rom::le32(script, i * kWord)) : std::nullopt;
	}
	std::int32_t signedWord(std::size_t i) const { return static_cast<std::int32_t>(*word(i)); }
	// The place a relative offset at word `i` names: counted in words from that word.
	std::optional<std::size_t> target(std::size_t i) const {
		const std::int64_t to = static_cast<std::int64_t>(i) + signedWord(i);
		return to >= 0 && static_cast<std::size_t>(to) < words ? std::optional(static_cast<std::size_t>(to)) : std::nullopt;
	}
};

Error at(const Walk &w, const std::string &what) {
	return Error{"move animation: word " + std::to_string(w.at) + ": " + what};
}

// The operand words of the command at w.at, or none for one outside the table.
std::optional<std::size_t> operandsOf(const Walk &w, std::uint32_t command) {
	if (command >= kCommandCount || kOperands[command] == kNotReached) {
		return std::nullopt;
	}
	const std::size_t own = command == kList ? kListCount : command == kLongList ? kLongListCount : 0;
	if (own == 0) {
		return kOperands[command];
	}
	const auto count = w.word(w.at + own);
	return count && *count < w.words ? std::optional(kOperands[command] + std::size_t{*count}) : std::nullopt;
}

// A side's pan: the script's is for an attacker on the player's side, turned for the foe's.
std::int32_t panOf(const Walk &w, std::size_t i, bool foe) {
	return foe ? -w.signedWord(i) : w.signedWord(i);
}

// A sound's delay or count, from a script that may hold anything.
std::uint32_t ticks(const Walk &w, std::size_t i) { return std::min(*w.word(i), kMaxTicks); }

void hear(const Walk &w, std::uint32_t command, bool foe, std::vector<Sound> &out) {
	const std::size_t a = w.at + 1;
	constexpr std::uint32_t kMostRepeats = 256;
	const auto number = [&](std::size_t i) { return static_cast<std::uint16_t>(*w.word(i)); };
	if (command == kPlay) {
		out.push_back({w.frame, SoundKind::Sequence, number(a), 0, 0, 0});
	} else if (command == kPlayPanned) {
		out.push_back({w.frame, SoundKind::Sequence, number(a), 0, panOf(w, a + 1, foe), 0});
	} else if (command == kPlaySwept) {
		const Sweep sweep{static_cast<std::int16_t>(std::clamp(panOf(w, a + 2, foe), -127, 127)),
						  static_cast<std::uint16_t>(ticks(w, a + 3)),
						  static_cast<std::uint16_t>(std::min(kFramesATick * (ticks(w, a + 4) + 1), std::uint32_t{0xFFFF}))};
		out.push_back({w.frame, SoundKind::Sequence, number(a), 0, panOf(w, a + 1, foe), 0, sweep});
	} else if (command == kPlayAgain) {
		for (std::uint32_t k = 0; k < std::min(ticks(w, a + 3), kMostRepeats); ++k) {
			out.push_back({w.frame + kFramesATick * (1 + k * (ticks(w, a + 2) + 1)), SoundKind::Sequence, number(a), 0,
						   panOf(w, a + 1, foe), 0});
		}
	} else if (command == kPlayLater) {
		out.push_back({w.frame + kFramesATick * (ticks(w, a + 2) + 1), SoundKind::Sequence, number(a), 0,
					   panOf(w, a + 1, foe), 0});
	} else if (command == kStop) {
		out.push_back({w.frame, SoundKind::Stop, number(a), 0, 0, 0});
	} else if (command == kCry) {
		out.push_back({w.frame, SoundKind::Cry, 0, static_cast<std::uint8_t>(*w.word(a)), panOf(w, a + 1, foe),
					   static_cast<std::uint8_t>(*w.word(a + 2))});
	} else if (command == kCryWait) {
		out.push_back({w.frame, SoundKind::CryWait, 0, 0, 0, 0});
	}
}

// Moves w.at past the command, following the flow commands; false at the script's end; an error for a bad target.
Result<bool> advance(Walk &w, std::uint32_t command, std::size_t operands) {
	const std::size_t a = w.at + 1, after = a + operands;
	const auto jump = [&](std::size_t i) -> Result<bool> {
		const auto to = w.target(i);
		if (!to) {
			return std::unexpected(at(w, "a jump outside the script"));
		}
		w.at = *to;
		return true;
	};
	switch (command) {
	case kEnd:
		return false;
	case kWait:
		w.frame += kFramesATick * (ticks(w, a) + 2);
		break;
	case kTaskWait:
	case kOtherTaskWait:
	case kPictureEnd:
		if (const auto held = std::ranges::find(w.waits, w.at, &PictureWait::word); held != w.waits.end()) {
			w.frame += held->frames;
		}
		break;
	case kLoop:
		if (w.loopDepth == kDepth) {
			return std::unexpected(at(w, "loops nested more than 3 deep"));
		}
		w.loops[w.loopDepth++] = {after, *w.word(a)};
		break;
	case kLoopEnd:
		if (w.loopDepth > 0 && w.loops[w.loopDepth - 1].left > 1) {
			--w.loops[w.loopDepth - 1].left;
			w.at = w.loops[w.loopDepth - 1].start;
			return true;
		}
		w.loopDepth -= w.loopDepth > 0;
		break;
	case kCall:
		if (w.callDepth == kDepth) {
			return std::unexpected(at(w, "calls nested more than 3 deep"));
		}
		w.calls[w.callDepth++] = after;
		return jump(a);
	case kReturn:
		if (w.callDepth == 0) {
			return false;
		}
		w.at = w.calls[--w.callDepth];
		return true;
	case kJump:
	case kSwitch:
		return jump(a);
	case kIfKind: {
		const bool theirs = (*w.word(a) == kOfAttacker) == w.foe;  // the target is on the other side
		return jump(theirs ? a + 2 : a + 1);
	}
	case kIfSame:
		if (w.atPartner) {
			return jump(a);
		}
		break;
	case kByForm:
		return jump(w.form == Form::Second ? a + 1 : a);
	default:
		break;
	}
	w.at = after;
	return true;
}

}  // namespace

std::span<const PictureWait> pictureWaitsOf(std::size_t move) {
	const auto held = std::ranges::find(kHeld, move, &Held::move);
	return held == kHeld.end() ? std::span<const PictureWait>{} : std::span(&held->wait, 1);
}

namespace {

// Goes through a script from its first word to its end, `each` taking the command at w.at and its operand count.
Result<void> follow(Walk &w, auto &&each) {
	if (w.script.size() % kWord != 0) {
		return std::unexpected(Error{"move animation: " + std::to_string(w.script.size()) + " bytes, not whole words"});
	}
	for (std::uint32_t n = 0; n < kMaxCommands; ++n) {
		const auto command = w.word(w.at);
		if (!command) {
			return std::unexpected(at(w, "past the script's end"));
		}
		if (*command == kBlock) {
			const auto count = w.word(w.at + 1);
			if (!count || *count >= w.words - w.at - 1) {
				return std::unexpected(at(w, "an argument block past the end"));
			}
			each(*command, 1 + *count);
			w.at += 2 + *count;
			continue;
		}
		const auto operands = operandsOf(w, *command);
		if (!operands) {
			return std::unexpected(at(w, "command " + std::to_string(*command) + ", not in the table"));
		}
		if (w.at + *operands >= w.words) {
			return std::unexpected(at(w, "operands past the script's end"));
		}
		each(*command, *operands);
		auto more = advance(w, *command, *operands);
		if (!more) {
			return std::unexpected(more.error());
		}
		if (!*more) {
			return {};
		}
	}
	return std::unexpected(Error{"move animation: no end after 65536 commands"});
}

}  // namespace

Result<std::vector<Sound>> soundsOf(Bytes script, bool foe, Form form, std::span<const PictureWait> waits) {
	Walk w{.script = script, .words = script.size() / kWord, .foe = foe, .form = form, .waits = waits};
	std::vector<Sound> out;
	const auto whole = follow(w, [&](std::uint32_t command, std::size_t) { hear(w, command, foe, out); });
	if (!whole) {
		return std::unexpected(whole.error());
	}
	std::ranges::stable_sort(out, {}, &Sound::frame);
	return out;
}

Result<std::vector<Step>> stepsOf(Bytes script, Form form, bool foe, bool atPartner) {
	Walk w{.script = script, .words = script.size() / kWord, .foe = foe, .atPartner = atPartner, .form = form};
	std::vector<Step> out;
	const auto whole = follow(w, [&](std::uint32_t command, std::size_t operands) {
		Step step{command, {}, static_cast<std::uint16_t>(w.at)};
		for (std::size_t k = 1; k <= operands; ++k) {
			step.operands.push_back(w.signedWord(w.at + k));
		}
		out.push_back(std::move(step));
	});
	if (!whole) {
		return std::unexpected(whole.error());
	}
	return out;
}

}  // namespace pt::formats::move_animation
