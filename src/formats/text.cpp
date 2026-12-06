#include "formats/text.h"

#include <format>

namespace pt::formats {
namespace {

using rom::fits;
using rom::le16;
using rom::le32;

constexpr std::uint16_t endCode = 0xFFFF;
constexpr std::uint16_t commandCode = 0xFFFE;
constexpr std::uint16_t packedCode = 0xF100;
constexpr std::uint16_t packedEnd = 0x1FF;
constexpr std::uint32_t tableKey = 0x2FD;
constexpr std::uint32_t messageKey = 0x91BD3;
constexpr std::uint32_t messageStep = 0x493D;

std::unexpected<Error> fail(std::string message) { return std::unexpected(Error{std::move(message)}); }

bool isLayout(std::uint16_t code) {
	return code == text::newline || code == text::pageWait || code == text::scrollWait;
}

Result<void> addCharacter(Message &message, std::uint32_t code, std::size_t glyphCount) {
	if (code == 0 || code > glyphCount)
		return fail(std::format("text: character code {:#x} has no glyph (the font has {})", code, glyphCount));
	message.tokens.push_back({Token::Kind::Character, static_cast<std::uint16_t>(code), {}});
	return {};
}

// Codes 9 bits at a time from the low 15 bits of each word.
Result<void> unpack(Message &message, const std::vector<std::uint16_t> &words, std::size_t glyphCount) {
	std::uint32_t acc = 0;
	int bits = 0;
	for (std::uint16_t w : words) {
		if ((w >> 15) != 0)
			return fail("text: packed word with its top bit set");
		acc |= std::uint32_t{w} << bits;
		bits += 15;
		while (bits >= 9) {
			std::uint32_t code = acc & 0x1FF;
			acc >>= 9;
			bits -= 9;
			if (code == packedEnd) {
				if (acc != (1u << bits) - 1)
					return fail("text: bits after the packed end are not all ones");
				return {};
			}
			if (auto r = addCharacter(message, code, glyphCount); !r)
				return r;
		}
	}
	if (acc != 0 && acc != (1u << bits) - 1)
		return fail("text: leftover packed bits are neither all zero nor all ones");
	return {};
}

Result<Message> parse(const std::vector<std::uint16_t> &words, std::size_t glyphCount) {
	if (words.empty() || words.back() != endCode)
		return fail("text: message does not end with FFFF");
	std::size_t end = words.size() - 1;
	Message message;
	for (std::size_t i = 0; i < end;) {
		std::uint16_t w = words[i];
		if (w == endCode)
			return fail("text: FFFF inside a message");
		if (w == commandCode) {
			if (end - i < 3 || end - i - 3 < words[i + 2])
				return fail("text: a command runs past its message");
			std::size_t count = words[i + 2];
			Token token{Token::Kind::Command, words[i + 1], {}};
			token.params.assign(words.begin() + static_cast<std::ptrdiff_t>(i + 3),
			                    words.begin() + static_cast<std::ptrdiff_t>(i + 3 + count));
			for (std::uint16_t p : token.params)
				if (p == endCode)
					return fail("text: FFFF inside a message");
			i += 3 + count;
			message.tokens.push_back(std::move(token));
		} else if (w == packedCode) {
			if (i != 0)
				return fail("text: packed run not at the start of a message");
			std::vector<std::uint16_t> rest(words.begin() + 1, words.end() - 1);
			for (std::uint16_t r : rest)
				if (r == endCode)
					return fail("text: FFFF inside a message");
			message.packed = true;
			if (auto r = unpack(message, rest, glyphCount); !r)
				return std::unexpected(r.error());
			i = end;
		} else if (isLayout(w)) {
			message.tokens.push_back({Token::Kind::Layout, w, {}});
			++i;
		} else {
			if (auto r = addCharacter(message, w, glyphCount); !r)
				return std::unexpected(r.error());
			++i;
		}
	}
	return message;
}

}  // namespace

Result<std::vector<Message>> readBank(Bytes bank, std::size_t glyphCount) {
	if (!fits(bank, 0, 4))
		return fail("text: bank shorter than its header");
	std::size_t count = le16(bank, 0);
	std::uint32_t seed = le16(bank, 2);
	if (!fits(bank, 4, 8 * count))
		return fail(std::format("text: a table of {} messages does not fit", count));
	std::vector<Message> messages;
	messages.reserve(count);
	std::size_t position = 4 + 8 * count;
	for (std::size_t i = 0; i < count; ++i) {
		std::uint32_t key = seed * tableKey * static_cast<std::uint32_t>(i + 1) & 0xFFFF;
		key |= key << 16;
		std::uint32_t offset = le32(bank, 4 + 8 * i) ^ key;
		std::uint32_t length = le32(bank, 8 + 8 * i) ^ key;
		if (offset != position)
			return fail(std::format("text: message {} starts at {:#x}, not where the one before ends", i, offset));
		if (length > bank.size() / 2 || !fits(bank, offset, 2 * std::size_t{length}))
			return fail(std::format("text: message {} runs past the bank", i));
		std::vector<std::uint16_t> words(length);
		std::uint32_t wordKey = messageKey * static_cast<std::uint32_t>(i + 1) & 0xFFFF;
		for (std::size_t k = 0; k < length; ++k) {
			words[k] = static_cast<std::uint16_t>(le16(bank, offset + 2 * k) ^ wordKey);
			wordKey = (wordKey + messageStep) & 0xFFFF;
		}
		auto message = parse(words, glyphCount);
		if (!message)
			return fail(std::format("message {}: {}", i, message.error().message));
		messages.push_back(std::move(*message));
		position = offset + 2 * std::size_t{length};
	}
	if (position != bank.size())
		return fail(std::format("text: messages end at {:#x}, the bank at {:#x}", position, bank.size()));
	return messages;
}

Result<Font> readFont(Bytes data) {
	constexpr std::size_t headerSize = 16;
	constexpr std::size_t glyphSize = 64;
	if (!fits(data, 0, headerSize))
		return fail("font: shorter than its header");
	std::uint32_t header = le32(data, 0);
	std::uint32_t widths = le32(data, 4);
	std::uint32_t count = le32(data, 8);
	if (header != headerSize || data[12] != 16 || data[13] != 16 || data[14] != 2 || data[15] != 2)
		return fail("font: not a 16 x 16 font of 2 x 2 tiles");
	if (count > data.size() / glyphSize || widths != headerSize + glyphSize * count ||
	    data.size() != std::size_t{widths} + count)
		return fail("font: glyphs and widths do not fill the data");
	Font font;
	font.glyphs.resize(count);
	for (std::size_t g = 0; g < count; ++g) {
		std::size_t base = headerSize + glyphSize * g;
		for (std::size_t tile = 0; tile < 4; ++tile)
			for (std::size_t row = 0; row < 8; ++row) {
				std::uint16_t word = le16(data, base + 16 * tile + 2 * row);
				for (std::size_t k = 0; k < 8; ++k) {
					std::size_t x = 8 * (tile % 2) + k;
					std::size_t y = 8 * (tile / 2) + row;
					font.glyphs[g][Font::cell * y + x] = static_cast<std::uint8_t>(word >> (14 - 2 * k) & 3);
				}
			}
	}
	font.widths.assign(data.begin() + static_cast<std::ptrdiff_t>(widths), data.end());
	return font;
}

}  // namespace pt::formats
