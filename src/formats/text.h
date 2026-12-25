#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "rom/rom.h"

// Message banks and the font that draws them (docs/re/text.md). Text stays in the game's own codes: code c draws
// glyph c - 1. Nothing here maps codes to Unicode.
namespace pt::formats {

using rom::Bytes;
using rom::Error;
using rom::Result;

struct Token {
	enum class Kind : std::uint8_t {
		Character,  // `code` is a character code
		Layout,     // `code` is a line break (0xE000) or a wait (0x25BC new box, 0x25BD scroll)
		Command,    // `code` is the command id, `params` its parameters
	};
	Kind kind = Kind::Character;
	std::uint16_t code = 0;
	std::vector<std::uint16_t> params;
};

struct Message {
	std::vector<Token> tokens;
	bool packed = false;  // stored 9 bits a character (text.md, Packed messages)
};

namespace text {
inline constexpr std::uint16_t newline = 0xE000;
inline constexpr std::uint16_t pageWait = 0x25BC;
inline constexpr std::uint16_t scrollWait = 0x25BD;
inline constexpr std::uint16_t space = 0x1DE;  // the space character (text.md)
inline constexpr std::uint16_t letterSize = 0xFF01, tallLetters = 200;  // a command and its number
}  // namespace text

// Reads a bank of `pl_msg.narc` or `msg.narc`. Every character code must be 1 to `glyphCount`.
Result<std::vector<Message>> readBank(Bytes bank, std::size_t glyphCount);

struct Font {
	static constexpr int cell = 16;
	// Per glyph: 16 rows of 16 pixel values 0-3; 1 is the letter, 2 its shadow, 0 and 3 background.
	std::vector<std::array<std::uint8_t, cell * cell>> glyphs;
	std::vector<std::uint8_t> widths;  // advance in pixels, per glyph
};

Result<Font> readFont(Bytes data);

}  // namespace pt::formats
