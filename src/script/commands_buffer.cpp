// Buffers of names, numbers, looks and trendy words: what the engine does for each command
// (docs/design/script-runner.md).
// What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <algorithm>
#include <array>
#include <bit>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/phrase_words.h"
#include "script/score.h"
#include "script/movement.h"

namespace pt::script {

namespace {

// 205 and 206: a buffer, a byte, gets the player's or the rival's name.
Commands::Meaning bufferName(Text text) {
	return [text](Machine &m) -> Result<Flow> {
		auto n = m.u8();
		if (!n) {
			return std::unexpected(n.error());
		}
		if (*n >= bufferCount) {
			return std::unexpected(Error{std::format("message buffer {} is past the {} kept", *n, bufferCount)});
		}
		m.state().buffers[*n] = text;
		return Flow::Continue;
	};
}

// 626 (script-commands/600-699.md, Command 626): a buffer, a byte, gets the stone's word, empty if none was given.
Result<Flow> onBufferStoneWord(Machine &m) {
	if (!m.state().stoneWord) {
		return fail("626 with no save given for the stone's word");
	}
	return bufferName(Text::StoneWordText)(m);
}

// 209-211, 213 and 828 (script-commands/200-299.md, Commands 209 and 828, Command 210, Command 211, Command 213): a
// buffer (a byte, never a variable) and an item, a pocket or a number (a value).
Commands::Meaning bufferValue(Text text) {
	return [text](Machine &m) -> Result<Flow> {
		auto n = m.u8();
		if (!n) {
			return std::unexpected(n.error());
		}
		auto item = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!item) {
			return std::unexpected(item.error());
		}
		if (*n >= bufferCount) {
			return std::unexpected(Error{std::format("message buffer {} is past the {} kept", *n, bufferCount)});
		}
		m.state().buffers[*n] = text;
		m.state().bufferValues[*n] = *item;
		return Flow::Continue;
	};
}

// 218 and 833 (script-commands/200-299.md, Command 218; 800-899.md, Command 833): as 220's buffer of a species's name,
// then a u16 and a byte the game reads and passes over.
Result<Flow> onBufferSpeciesWith(Machine &m) {
	auto filled = bufferValue(Text::SpeciesName)(m);
	auto passed = filled.and_then([&](Flow) { return m.u16(); }).and_then([&](std::uint16_t) { return m.u8(); });
	if (!passed) {
		return std::unexpected(passed.error());
	}
	return *filled;
}

// The trendy words learned (save section 34 + 4), or a failure naming `command` where no save gives them.
Result<std::uint32_t> trendyWordsHeld(Machine &m, std::uint16_t command) {
	if (!m.state().trendyWords) {
		return fail(std::format("{} asks for the trendy words learned, and no save gives them", command));
	}
	return *m.state().trendyWords;
}

// 637 (script-commands/600-699.md, Commands 637 and 639): a variable, then a buffer (a value). With every trendy word
// learned the variable gets kNoTrendyWord; else one draw from the field generator, modulo the words not learned,
// picks the one of that rank from bit 0 up, which is learned, its number goes in the variable and its name in the
// buffer.
Result<Flow> onTeachTrendyWord(Machine &m) {
	constexpr std::uint16_t kNoTrendyWord = 0xFFFF;
	constexpr std::uint32_t kAllWords = 0xFFFFFFFF;
	constexpr std::uint8_t kWords = 32;
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto n = values<1>(m);
	if (!n) {
		return std::unexpected(n.error());
	}
	auto learned = trendyWordsHeld(m, 637);
	if (!learned) {
		return std::unexpected(learned.error());
	}
	if ((*n)[0] >= bufferCount) {
		return fail(std::format("637: message buffer {} is past the {} kept", (*n)[0], bufferCount));
	}
	if (*learned == kAllWords) {
		auto set = setVariable(m.state(), *out, kNoTrendyWord);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	}
	auto draw = fieldDraw(m, "637");
	if (!draw) {
		return std::unexpected(draw.error());
	}
	auto rank = static_cast<int>(*draw % static_cast<unsigned>(std::popcount(~*learned)));
	std::uint8_t word = 0;
	for (; word < kWords; ++word) {
		if ((*learned >> word & 1) == 0 && rank-- == 0) {
			break;
		}
	}
	m.state().trendyWords = *learned | 1u << word;
	m.state().buffers[(*n)[0]] = Text::TrendyWord;
	m.state().bufferValues[(*n)[0]] = word;
	auto set = setVariable(m.state(), *out, word);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 639 (script-commands/600-699.md, Commands 637 and 639): a variable, which gets 1 when every trendy word is learned,
// else 0.
Result<Flow> onAllTrendyWords(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto learned = trendyWordsHeld(m, 639);
	if (!learned) {
		return std::unexpected(learned.error());
	}
	auto set = setVariable(m.state(), *out, ~*learned == 0 ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 627 (script-commands/600-699.md, Command 627): 609's operands, a backdrop's name; the script goes on at the next
// frame.
Result<Flow> onBufferBackdrop(Machine &m) {
	auto filled = bufferValue(Text::BackdropName)(m);
	if (!filled) {
		return filled;
	}
	m.context().until = Until::Frames;
	return Flow::Yield;
}

// 839 (script-commands/800-899.md, Commands 839 and 835): a buffer (a byte) and a floor (a byte, 0-5), whose name the
// buffer names: floor 0 (the basement) is kBasementEntry of the floors' bank, floors 1-5 the entries from
// kFirstFloorEntry.
Result<Flow> onBufferFloor(Machine &m) {
	constexpr std::uint8_t kFloors = 6;
	constexpr std::uint16_t kBasementEntry = 121, kFirstFloorEntry = 116;
	auto n = m.u8();
	auto floor = n.and_then([&](std::uint8_t) { return m.u8(); });
	if (!floor) {
		return std::unexpected(floor.error());
	}
	if (*n >= bufferCount || *floor >= kFloors) {
		return fail(std::format("839: floor {} into buffer {}", *floor, *n));
	}
	m.state().buffers[*n] = Text::FloorName;
	m.state().bufferValues[*n] = *floor == 0 ? kBasementEntry : static_cast<std::uint16_t>(kFirstFloorEntry + *floor - 1);
	return Flow::Continue;
}

// 830, 223, 224, 225 and 829 (script-commands/800-899.md, Command 830 and Command 829; 200-299.md, Commands 223-225): a
// buffer (a byte)
// and an entry (a value) of the bank that `kind` names.
Commands::Meaning bankBuffer(Command command, Text kind) {
	return [command, kind](Machine &m) -> Result<Flow> {
		auto n = m.u8();
		auto entry = n.and_then([&](std::uint8_t) { return values<1>(m); });
		if (!entry) {
			return std::unexpected(entry.error());
		}
		if (*n >= bufferCount) {
			return fail(std::format("{}: entry {} into buffer {}", command, (*entry)[0], *n));
		}
		m.state().buffers[*n] = kind;
		m.state().bufferValues[*n] = (*entry)[0];
		return Flow::Continue;
	};
}

// 765 (script-commands/700-799.md, Command 765): a buffer (a byte) and an entry of bank 624 (a value); the game gives
// nothing past the bank's kBank624Entries, which the engine refuses.
Result<Flow> onBufferBank624(Machine &m) {
	auto n = m.u8();
	auto entry = n.and_then([&](std::uint8_t) { return values<1>(m); });
	if (!entry) {
		return std::unexpected(entry.error());
	}
	if (*n >= bufferCount || (*entry)[0] >= kBank624Entries) {
		return fail(std::format("765: entry {} of bank 624 into buffer {}", (*entry)[0], *n));
	}
	m.state().buffers[*n] = Text::Bank624Entry;
	m.state().bufferValues[*n] = (*entry)[0];
	return Flow::Continue;
}

// 755 (script-commands/700-799.md, Command 755): a buffer (a byte) and a trainer (a value), whose name the buffer gets.
Result<Flow> onBufferTrainerName(Machine &m) {
	auto n = m.u8();
	auto trainer = n.and_then([&](std::uint8_t) { return values<1>(m); });
	if (!trainer) {
		return std::unexpected(trainer.error());
	}
	if (*n >= bufferCount || (*trainer)[0] >= kTrainerNames) {
		return fail(std::format("755: trainer {} into buffer {}", (*trainer)[0], *n));
	}
	m.state().buffers[*n] = Text::TrainerName;
	m.state().bufferValues[*n] = (*trainer)[0];
	return Flow::Continue;
}

// 379 (script-commands/300-399.md, Command 379): a buffer (a byte), a berry's item and a count (values). The buffer gets
// the berry's name, the same for any count; the engine refuses an item that is no berry, where the game reads past the
// bank.
Result<Flow> onBufferBerryName(Machine &m) {
	constexpr std::uint16_t kFirstBerryItem = 149, kBerryNames = 64;
	auto n = m.u8();
	auto asked = n.and_then([&](std::uint8_t) { return values<2>(m); });
	if (!asked) {
		return std::unexpected(asked.error());
	}
	const std::uint16_t item = (*asked)[0];
	if (*n >= bufferCount || item < kFirstBerryItem || item >= kFirstBerryItem + kBerryNames) {
		return fail(std::format("379: item {} into buffer {}", item, *n));
	}
	m.state().buffers[*n] = Text::BerryName;
	m.state().bufferValues[*n] = static_cast<std::uint16_t>(item - kFirstBerryItem);
	return Flow::Continue;
}

// 581 (script-commands/500-599.md, Command 581): a buffer and a phrase word (values, the buffer too).
Result<Flow> onBufferPhraseWord(Machine &m) {
	auto asked = values<2>(m);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	const auto [n, word] = *asked;
	if (n >= bufferCount || (word != kNoPhraseWord && !phraseWordEntry(word))) {
		return fail(std::format("581: phrase word {} into buffer {}", word, n));
	}
	m.state().buffers[n] = Text::PhraseWord;
	m.state().bufferValues[n] = word;
	return Flow::Continue;
}

// 691 and 837 (script-commands/600-699.md, Command 691): as bankBuffer, with the entry one below the value; 0 has no
// entry before it.
Commands::Meaning bankBufferBelow(Command command, Text kind) {
	return [command, kind](Machine &m) -> Result<Flow> {
		auto n = m.u8();
		auto entry = n.and_then([&](std::uint8_t) { return values<1>(m); });
		if (!entry) {
			return std::unexpected(entry.error());
		}
		if (*n >= bufferCount || (*entry)[0] == 0) {
			return fail(std::format("{}: entry {} - 1 into buffer {}", command, (*entry)[0], *n));
		}
		m.state().buffers[*n] = kind;
		m.state().bufferValues[*n] = static_cast<std::uint16_t>((*entry)[0] - 1);
		return Flow::Continue;
	};
}

// 217, 340-342, 668, 836 and 838 (script-commands/200-299.md, Commands 217 and 340-342): the person who changes the
// player's look. A buffer is a byte, never a variable.
Result<std::uint8_t> bufferNumber(Machine &m) {
	auto n = m.u8();
	if (!n) {
		return std::unexpected(n.error());
	}
	if (*n >= bufferCount) {
		return std::unexpected(Error{std::format("message buffer {} is past the {} kept", *n, bufferCount)});
	}
	return *n;
}

Result<Flow> onBufferLook(Machine &m) {
	auto n = bufferNumber(m);
	if (!n) {
		return std::unexpected(n.error());
	}
	const auto &looks = m.input().looks;
	const auto look = std::ranges::find(looks, m.state().look, &Look::id);
	if (look == looks.end()) {
		return fail(std::format("217: look {} is not one of the gender's looks", m.state().look));
	}
	m.state().buffers[*n] = Text::ClassWithArticle;
	m.state().bufferValues[*n] = look->trainerClass;
	return Flow::Continue;
}

Result<std::array<Look, kLookRows>> offered(Machine &m, Command command) {
	if (!m.input().offeredLooks) {
		return fail(std::format("{} asks for the looks offered, and no code is given here", static_cast<int>(command)));
	}
	return *m.input().offeredLooks;
}

Result<Flow> onBufferLooks(Machine &m) {
	auto looks = offered(m, Command::BufferLooks);
	if (!looks) {
		return std::unexpected(looks.error());
	}
	for (std::size_t row = 0; row < kLookRows; ++row) {
		m.state().buffers[row] = Text::ClassWithArticle;
		m.state().bufferValues[row] = (*looks)[row].trainerClass;
	}
	return Flow::Continue;
}

// 341 and 668: a row (a value) and a variable out, which gets the row's class or its look.
Commands::Meaning lookOfRow(Command command, bool classOut) {
	return [command, classOut](Machine &m) -> Result<Flow> {
		auto row = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		auto out = m.u16();
		if (!row || !out) {
			return std::unexpected(!row ? row.error() : out.error());
		}
		auto looks = offered(m, command);
		if (!looks) {
			return std::unexpected(looks.error());
		}
		if (*row >= kLookRows) {
			return fail(std::format("{} with row {}: there are {}", static_cast<int>(command), *row, kLookRows));
		}
		const Look &look = (*looks)[*row];
		auto set = setVariable(m.state(), *out, classOut ? look.trainerClass : look.id);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	};
}

Result<Flow> onSetLook(Machine &m) {
	auto look = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!look) {
		return std::unexpected(look.error());
	}
	m.state().look = static_cast<std::uint8_t>(*look);  // the game keeps a byte
	return Flow::Continue;
}

Result<Flow> onClearBuffer(Machine &m) {
	auto n = bufferNumber(m);
	if (!n) {
		return std::unexpected(n.error());
	}
	m.state().buffers[*n] = Text::None;
	m.state().bufferValues[*n] = 0;
	return Flow::Continue;
}

Result<Flow> onGetGender(Machine &m) {
	auto id = m.u16();
	if (!id) {
		return std::unexpected(id.error());
	}
	auto set = setVariable(m.state(), *id, m.state().gender);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

}  // namespace

void addBufferCommands(Commands &c) {
	c.set(Command::TeachTrendyWord, onTeachTrendyWord);
	c.set(Command::AllTrendyWords, onAllTrendyWords);
	c.set(Command::BufferPlayerName, bufferName(Text::PlayerName));
	c.set(Command::BufferStoneWord, onBufferStoneWord);
	c.set(Command::BufferRivalName, bufferName(Text::RivalName));
	c.set(Command::BufferItem, bufferValue(Text::ItemName));
	c.set(Command::BufferMoveName, bufferValue(Text::MoveName));
	c.set(Command::BufferSpeciesWith, onBufferSpeciesWith);
	c.set(Command::BufferSpeciesWithToo, onBufferSpeciesWith);
	c.set(Command::BufferLook, onBufferLook);
	c.set(Command::BufferLooks, onBufferLooks);
	c.set(Command::LookClass, lookOfRow(Command::LookClass, true));
	c.set(Command::LookId, lookOfRow(Command::LookId, false));
	c.set(Command::SetLook, onSetLook);
	c.set(Command::BufferClass, bufferValue(Text::ClassWithArticle));
	c.set(Command::BufferAccessory, bufferValue(Text::AccessoryName));
	c.set(Command::BufferBackdrop, onBufferBackdrop);
	c.set(Command::ClearBuffer, onClearBuffer);
	c.set(Command::BufferItemWithArticle, bufferValue(Text::ItemWithArticle));
	c.set(Command::BufferMachineMove, bufferValue(Text::MachineMove));
	c.set(Command::BufferPocket, bufferValue(Text::PocketName));
	c.set(Command::BufferNumber, bufferValue(Text::Number));
	c.set(Command::GetGender, onGetGender);
	c.set(Command::BufferAppName, bufferValue(Text::AppName));
	c.set(Command::BufferFloor, onBufferFloor);
	c.set(Command::BufferGoodsWithArticle, bankBuffer(Command::BufferGoodsWithArticle, Text::GoodsWithArticle));
	c.set(Command::BufferGoodsName, bankBuffer(Command::BufferGoodsName, Text::GoodsName));
	c.set(Command::BufferTrapName, bankBuffer(Command::BufferTrapName, Text::TrapName));
	c.set(Command::BufferBank202, bankBuffer(Command::BufferBank202, Text::Bank202Entry));
	c.set(Command::BufferPlaceName, bankBuffer(Command::BufferPlaceName, Text::PlaceName));
	c.set(Command::BufferRibbonName, bankBuffer(Command::BufferRibbonName, Text::RibbonName));
	c.set(Command::BufferPhraseWord, onBufferPhraseWord);
	c.set(Command::BufferBank624, onBufferBank624);
	c.set(Command::BufferTrainerName, onBufferTrainerName);
	c.set(Command::BufferBank12, bankBufferBelow(Command::BufferBank12, Text::Bank12Entry));
	c.set(Command::BufferBank13, bankBufferBelow(Command::BufferBank13, Text::Bank13Entry));
	c.set(Command::BufferTreasureName, bankBuffer(Command::BufferTreasureName, Text::TreasureName));
	c.set(Command::BufferItemPlural, bankBuffer(Command::BufferItemPlural, Text::ItemPlural));
	c.set(Command::BufferBerryName, onBufferBerryName);
	c.set(Command::BufferAccessoryWithArticle, bufferValue(Text::AccessoryWithArticle));
}

}  // namespace pt::script
