// Jubilife TV's draw of id numbers and its secret phrases: what the engine does for each command
// (docs/design/script-runner.md).
// What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <algorithm>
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

// 585's phrase (script-commands/500-599.md, Command 585), from the words' places in the list. A byte from each: the
// first word's place, then each word's distance on from the one before, wrapping round the list.
constexpr std::size_t kPhraseWords = 4;
// What 585 gives: kNotAPhrase for words that are not one of the player's phrases, kHadWallpaper for one whose
// wallpaper is already unlocked, else the wallpaper + 1.
constexpr std::uint16_t kNotAPhrase = 0xFF, kHadWallpaper = 0;
constexpr std::uint8_t kPhraseMark = 6, kWallpaperCount = 8, kFirstRotate = 5;
constexpr unsigned kNibble = 4, kLowNibble = 0xF, kByteBits = 8;

// The bytes as one big-endian number, rotated right by `count` bits, the last byte's low bits wrapping into the first's
// top.
template <std::size_t N> void rotateRight(std::span<std::uint8_t, N> b, unsigned count) {
	for (unsigned step = 0; step < count; ++step) {
		std::uint8_t carry = b[N - 1] & 1u;
		for (std::uint8_t &x : b) {
			const std::uint8_t low = x & 1u;
			x = static_cast<std::uint8_t>(x >> 1 | carry << (kByteBits - 1));
			carry = low;
		}
	}
}

// The wallpaper the four words unlock for `trainerId`, none if they are not one of its phrases (585).
std::optional<std::uint8_t> phraseWallpaper(std::span<const std::uint16_t, kPhraseWords> words,
											std::span<const std::uint16_t> list, std::uint16_t trainerId) {
	std::array<std::size_t, kPhraseWords> at{};
	for (std::size_t i = 0; i < kPhraseWords; ++i) {
		const auto found = std::ranges::find(list, words[i]);
		if (found == list.end()) {
			return std::nullopt;
		}
		at[i] = static_cast<std::size_t>(found - list.begin());
	}
	constexpr std::size_t kByteMax = 0xFF;
	std::array<std::uint8_t, kPhraseWords> b{};
	for (std::size_t i = 0; i < kPhraseWords; ++i) {
		const std::size_t d = i == 0 ? at[0] : (at[i] + list.size() - at[i - 1]) % list.size();
		if (d > kByteMax) {
			return std::nullopt;
		}
		b[i] = static_cast<std::uint8_t>(d);
	}
	rotateRight(std::span<std::uint8_t, kPhraseWords>(b), kFirstRotate);
	// The key is b3's high nibble in both halves (tools/harness/script_tv_phrases.py).
	const auto key = static_cast<std::uint8_t>((b[3] >> kNibble) * 0x11u);
	for (std::size_t i = 0; i < 3; ++i) {
		b[i] ^= key;
	}
	rotateRight(std::span<std::uint8_t, 3>(b.data(), 3), b[3] & kLowNibble);
	const std::uint8_t wallpaper = b[0] & kLowNibble;
	b[1] ^= b[0];
	b[2] ^= b[0];
	if (wallpaper >= kWallpaperCount || (b[1] << kByteBits | b[2]) != trainerId || b[0] >> kNibble != kPhraseMark ||
		b[3] != static_cast<std::uint8_t>((b[0] + b[1]) * b[2])) {
		return std::nullopt;
	}
	return wallpaper;
}

// Reads a variable, then four values: the words.
Result<std::pair<std::uint16_t, std::array<std::uint16_t, kPhraseWords>>> phraseOperands(Machine &m) {
	auto out = m.u16();
	auto words = out ? values<kPhraseWords>(m) : std::unexpected(out.error());
	if (!words) {
		return std::unexpected(words.error());
	}
	return std::pair{*out, *words};
}

// 585 (script-commands/500-599.md, Command 585): a variable, then four words (values). The variable gets kNotAPhrase
// unless the words are one of the player's phrases (phraseWallpaper), kHadWallpaper where its wallpaper is unlocked
// already, else the wallpaper + 1, and the wallpaper is unlocked.
Result<Flow> onWallpaperPhrase(Machine &m) {
	auto asked = phraseOperands(m);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	const auto &list = m.input().phraseWordList;
	const auto &id = m.input().trainerId;
	std::optional<std::uint8_t> &unlocked = m.state().phraseWallpapers;
	if (!list || list->empty() || !id || !unlocked) {
		return fail("585 needs the phrase words' list, the trainer id and the save's wallpapers");
	}
	const auto wallpaper = phraseWallpaper(asked->second, *list, *id);
	std::uint16_t answer = kNotAPhrase;
	if (wallpaper && (unsigned{*unlocked} >> *wallpaper & 1u) != 0) {
		answer = kHadWallpaper;
	} else if (wallpaper) {
		*unlocked = static_cast<std::uint8_t>(*unlocked | 1u << *wallpaper);
		answer = static_cast<std::uint16_t>(*wallpaper + 1);
	}
	auto set = setVariable(m.state(), asked->first, answer);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 580 (script-commands/500-599.md, Command 580): a value, read and dropped, then three variables R, A and B. A and B
// get kNoWord and R 0; opens the screen of two words and waits until phraseWordsChosen closes it.
Result<Flow> onPhraseWords(Machine &m) {
	constexpr std::uint16_t kNoWord = 0xFFFF;
	auto dropped = values<1>(m);
	std::array<std::uint16_t, 3> outs{};
	for (std::uint16_t &o : outs) {
		auto got = dropped ? m.u16() : std::unexpected(dropped.error());
		if (!got) {
			return std::unexpected(got.error());
		}
		o = *got;
	}
	for (const auto &[out, v] : {std::pair{outs[0], std::uint16_t{0}}, {outs[1], kNoWord}, {outs[2], kNoWord}}) {
		if (auto set = setVariable(m.state(), out, v); !set) {
			return std::unexpected(set.error());
		}
	}
	m.state().screenFrames = 0;
	m.state().screen = Screen::PhraseWords;
	m.state().screenVariable = outs[0];
	m.state().screenWords = {outs[1], outs[2]};
	m.context().until = Until::Screen;
	return Flow::Yield;
}

// 579 (script-commands/500-599.md, Command 579): 580 with one word: a value, read and dropped, then variables R and A.
// A gets kNoWord; the game writes R as the screen closes (0 for a cancel), and since the script waits until then the
// engine writes R's 0 as the screen opens.
Result<Flow> onPhraseWord(Machine &m) {
	constexpr std::uint16_t kNoWord = 0xFFFF;
	auto dropped = values<1>(m);
	auto out = dropped.and_then([&](auto) { return m.u16(); });
	auto word = out.and_then([&](std::uint16_t) { return m.u16(); });
	if (!word) {
		return std::unexpected(word.error());
	}
	if (auto set = setVariable(m.state(), *out, 0).and_then([&] { return setVariable(m.state(), *word, kNoWord); });
		!set) {
		return std::unexpected(set.error());
	}
	m.state().screenFrames = 0;
	m.state().screen = Screen::PhraseWord;
	m.state().screenVariable = *out;
	m.state().screenWords = {*word, 0};
	m.context().until = Until::Screen;
	return Flow::Yield;
}

// 682 (script-commands/600-699.md, Command 682): a variable, then four words (values). The variable gets 1 when each
// word is one of Input::fixedPhrase's for its slot, else 0.
Result<Flow> onFixedPhrase(Machine &m) {
	auto asked = phraseOperands(m);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	const auto &phrase = m.input().fixedPhrase;
	if (!phrase) {
		return fail("682 needs the fixed phrase's words");
	}
	bool same = true;
	for (std::size_t i = 0; i < kPhraseWords; ++i) {
		same = same && std::ranges::contains((*phrase)[i], asked->second[i]);
	}
	auto set = setVariable(m.state(), asked->first, same ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 684 (script-commands/600-699.md, Command 684): no operands; sets ScriptState::giftPhrase.
Result<Flow> onSetGiftPhrase(Machine &m) {
	m.state().giftPhrase = true;
	return Flow::Continue;
}

}  // namespace

void addTvCommands(Commands &c) {
	c.set(Command::PhraseWords, onPhraseWords);
	c.set(Command::PhraseWord, onPhraseWord);
	c.set(Command::WallpaperPhrase, onWallpaperPhrase);
	c.set(Command::FixedPhrase, onFixedPhrase);
	c.set(Command::SetGiftPhrase, onSetGiftPhrase);
	c.set(Command::LotteryNumber, onLotteryNumber);
	c.set(Command::BestIdMatch, onBestIdMatch);
	c.set(Command::BufferBoxMemberName, onBufferBoxMemberName);
}

}  // namespace pt::script
