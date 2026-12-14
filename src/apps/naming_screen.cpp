#include "apps/naming_screen.h"

#include <algorithm>
#include <string>
#include <utility>

#include "apps/menu_draw.h"

namespace pt::apps {

namespace {

using rom::Error;

// The font's codes of the first capital, small letter and digit, and of a space.
constexpr std::uint16_t kCapitalA = 0x12B, kSmallA = 0x145, kDigit0 = 0x121, kSpace = formats::text::space;
constexpr std::uint16_t capital(char c) { return static_cast<std::uint16_t>(kCapitalA + (c - 'A')); }
// Our screen's labels for BACK and OK.
constexpr std::array<std::uint16_t, 4> kBackLabel{capital('B'), capital('A'), capital('C'), capital('K')};
constexpr std::array<std::uint16_t, 2> kOkLabel{capital('O'), capital('K')};
constexpr std::int32_t kCell = 16, kSlot = 12;
// The windows' insides in tiles, one tile in from their frames' top left.
constexpr std::uint32_t kNameColumns = 12, kNameRows = 2, kBoardColumns = 28, kBoardRows = 12;
constexpr std::int64_t kInside = kTileSize;
constexpr std::uint32_t kWindowFrameTiles = 2;  // menuWindow's frame: a tile on each side
// 187's fades (script-commands/100-199.md, Command 187): from 187's frame, black until kFadeInFirst, then a sixteenth
// lighter every kFadeStepFrames; after OK, the prompt a sixteenth darker every kFadeStepFrames from kPromptFadeFirst,
// then the rest from kRestFadeFirst.
constexpr std::uint32_t kFadeInFirst = 25, kFadeStepFrames = 2, kPromptFadeFirst = 3, kRestFadeFirst = 37;
constexpr std::uint8_t kBlack = 16;
// The rows under a name's empty slot and under the page's button, from a letter's top; the page mark's inset.
constexpr std::int64_t kSlotLine = 14, kPageLine = 15, kPageMarkInset = 2;
constexpr std::int64_t kBoxTop = 144;  // the message box's picture on the screen

bool pressedOf(input::Actions pressed, input::Action action) { return input::has(pressed, action); }

// The first and last columns of the item at `column` on the button row.
std::pair<std::uint8_t, std::uint8_t> itemSpan(std::uint8_t column) {
	std::uint8_t first = column, last = column;
	while (first > 0 && kButtonRow[first - 1u] == kButtonRow[column]) {
		--first;
	}
	while (last + 1u < kKeyColumns && kButtonRow[last + 1u] == kButtonRow[column]) {
		++last;
	}
	return {first, last};
}

// Right lands on the next item's first column, Left on the previous item's last; the gap is passed over.
void moveOnButtons(NamingScreen &s, bool right) {
	auto [first, last] = itemSpan(s.column);
	std::uint8_t c = right ? static_cast<std::uint8_t>((last + 1u) % kKeyColumns)
						   : static_cast<std::uint8_t>((first + kKeyColumns - 1u) % kKeyColumns);
	if (kButtonRow[c] == NamingButton::Gap) {
		const auto gap = itemSpan(c);
		c = right ? static_cast<std::uint8_t>((gap.second + 1u) % kKeyColumns)
				  : static_cast<std::uint8_t>((gap.first + kKeyColumns - 1u) % kKeyColumns);
	}
	if (right) {
		s.column = itemSpan(c).first;
	} else {
		s.column = itemSpan(c).second;
	}
}

// Up and Down keep the column and wrap over the six rows; under the gap they pass the button row.
void moveVertically(NamingScreen &s, bool down) {
	constexpr std::uint8_t rows = kKeyRows + 1;
	s.row = static_cast<std::uint8_t>((s.row + (down ? 1u : rows - 1u)) % rows);
	if (s.row == 0 && kButtonRow[s.column] == NamingButton::Gap) {
		s.row = static_cast<std::uint8_t>((s.row + (down ? 1u : rows - 1u)) % rows);
	}
}

void putOk(NamingScreen &s) {
	s.row = 0;
	s.column = kKeyColumns - 1;
}

void deleteLast(NamingScreen &s) {
	if (!s.name.empty()) {
		s.name.pop_back();
	}
}

void outline(render::Picture &out, std::int64_t x, std::int64_t y, std::int64_t w, std::int64_t h, std::uint16_t color) {
	for (std::int64_t i = 0; i < w; ++i) {
		putPixel15(out, x + i, y, color);
		putPixel15(out, x + i, y + h - 1, color);
	}
	for (std::int64_t i = 0; i < h; ++i) {
		putPixel15(out, x, y + i, color);
		putPixel15(out, x + w - 1, y + i, color);
	}
}

// Letters centred in a span of `width` pixels from x.
void centred(render::Picture &out, const NamingArt &art, std::span<const std::uint16_t> codes, std::int64_t x,
			 std::int64_t width, std::int64_t y) {
	const std::int64_t w = lettersWidth(art.font, codes);
	writeLetters(out, art.font, codes, x + (width - w) / 2, y, art.menu.windowColors[1], art.menu.windowColors[2]);
}

}  // namespace

rom::Result<NamingKeys> readNamingKeys(rom::Bytes arm9) {
	NamingKeys keys{};
	for (std::size_t p = 0; p < kNamingPages; ++p) {
		for (std::size_t r = 0; r < kKeyRows; ++r) {
			const std::uint32_t at = kKeyRowAt[p][r];
			if (!rom::fits(arm9, at, kKeyColumns * sizeof(std::uint16_t))) {
				return std::unexpected(Error{"the naming screen's keys lie outside the ARM9 code"});
			}
			for (std::size_t c = 0; c < kKeyColumns; ++c) {
				keys[p][r][c] = rom::le16(arm9, at + sizeof(std::uint16_t) * c);
			}
		}
	}
	return keys;
}

void stepNaming(NamingScreen &s, input::Actions pressed, const NamingKeys &keys) {
	using input::Action;
	if (s.done) {
		return;
	}
	constexpr std::array game{Action::Up, Action::Down, Action::Left, Action::Right, Action::Confirm, Action::Cancel,
							  Action::Menu, Action::Item};
	if (!s.cursorShown) {
		s.cursorShown = std::ranges::any_of(game, [&](Action a) { return pressedOf(pressed, a); });
		return;
	}
	if (pressedOf(pressed, Action::Up) || pressedOf(pressed, Action::Down)) {
		moveVertically(s, pressedOf(pressed, Action::Down));
	} else if (pressedOf(pressed, Action::Left) || pressedOf(pressed, Action::Right)) {
		if (s.row == 0) {
			moveOnButtons(s, pressedOf(pressed, Action::Right));
		} else {
			s.column = static_cast<std::uint8_t>((s.column + (pressedOf(pressed, Action::Right) ? 1u : kKeyColumns - 1u)) %
												 kKeyColumns);
		}
	} else if (pressedOf(pressed, Action::Confirm)) {
		if (s.row > 0) {
			if (s.name.size() < s.length) {
				s.name.push_back(keys[s.page][s.row - 1u][s.column]);
				if (s.name.size() == s.length) {
					putOk(s);
				}
			}
			return;
		}
		switch (kButtonRow[s.column]) {
		case NamingButton::Upper:
		case NamingButton::Lower:
		case NamingButton::Others: s.page = static_cast<std::uint8_t>(kButtonRow[s.column]); break;
		case NamingButton::Back: deleteLast(s); break;
		case NamingButton::Ok: s.done = !s.name.empty() || s.emptyKeeps; break;
		case NamingButton::Gap: break;
		}
	} else if (pressedOf(pressed, Action::Cancel)) {
		deleteLast(s);
	} else if (pressedOf(pressed, Action::Menu)) {
		putOk(s);
	} else if (pressedOf(pressed, Action::Item)) {
		s.page = static_cast<std::uint8_t>((s.page + 1u) % kNamingPages);
	}
}

std::optional<std::uint16_t> typedCode(char32_t c) {
	if (c >= U'A' && c <= U'Z') {
		return static_cast<std::uint16_t>(kCapitalA + (c - U'A'));
	}
	if (c >= U'a' && c <= U'z') {
		return static_cast<std::uint16_t>(kSmallA + (c - U'a'));
	}
	if (c >= U'0' && c <= U'9') {
		return static_cast<std::uint16_t>(kDigit0 + (c - U'0'));
	}
	if (c == U' ') {
		return kSpace;
	}
	return std::nullopt;
}

void typeNaming(NamingScreen &s, std::uint16_t code) {
	if (s.done || s.name.size() >= s.length) {
		return;
	}
	s.cursorShown = true;
	s.name.push_back(code);
	if (s.name.size() == s.length) {
		putOk(s);
	}
}

rom::Result<NamingArt> readNamingArt(const fs::Tree &tree) {
	auto menu = readMenuArt(tree);
	auto box = readMessageArt(tree);
	if (!menu || !box) {
		return std::unexpected(!menu ? menu.error() : box.error());
	}
	auto fontFile = tree.member(kFontArchive, kMessageFont);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	if (!font) {
		return std::unexpected(Error{"the naming screen's font: " + font.error().message});
	}
	auto bankFile = tree.member(kBankArchive, kNamingBank);
	auto prompts = bankFile ? formats::readBank(*bankFile, font->glyphs.size()) : std::unexpected(Error{bankFile.error().message});
	if (!prompts || prompts->size() <= std::max({kRivalPrompt, kPokemonPrompt, kStonePrompt})) {
		return std::unexpected(Error{"bank " + std::to_string(kNamingBank) + ": " +
									 (prompts ? std::string("too few entries") : prompts.error().message)});
	}
	const rom::Image &image = tree.image();
	auto arm9 = rom::codeAt(image, {std::nullopt, 0}, image.header().arm9.size);
	if (!arm9) {
		return std::unexpected(arm9.error());
	}
	auto keys = readNamingKeys(*arm9);
	if (!keys) {
		return std::unexpected(keys.error());
	}
	return NamingArt{std::move(*menu), std::move(*box), std::move(*font), *keys, (*prompts)[kPlayerPrompt],
					 (*prompts)[kRivalPrompt], (*prompts)[kPokemonPrompt], (*prompts)[kStonePrompt]};
}

NamingWindow namingNameWindow(std::size_t length) {
	const std::int64_t tile = kTileSize;
	const std::int64_t columns =
		std::max<std::int64_t>(kNameColumns, (kSlot * static_cast<std::int64_t>(length) + tile - 1) / tile);
	const std::int64_t frame = kWindowFrameTiles, rows = kNameRows, shown = kNameColumns;
	return {static_cast<std::int32_t>(kNameWindowAt[0] - (columns - shown) * tile / 2),
			static_cast<std::int32_t>((columns + frame) * tile), static_cast<std::int32_t>((rows + frame) * tile)};
}

std::uint8_t namingFadeIn(std::uint32_t frames) {
	if (frames < kFadeInFirst) {
		return kBlack;
	}
	const std::uint32_t steps = (frames - kFadeInFirst) / kFadeStepFrames + 1;
	return static_cast<std::uint8_t>(steps >= kBlack ? 0 : kBlack - steps);
}

NamingFadeOut namingFadeOut(std::uint32_t framesAfterOk) {
	const auto level = [&](std::uint32_t first) {
		return static_cast<std::uint8_t>(
			framesAfterOk < first ? 0 : std::min<std::uint32_t>(kBlack, (framesAfterOk - first) / kFadeStepFrames + 1));
	};
	return {level(kPromptFadeFirst), level(kRestFadeFirst)};
}

void darkenRows(render::Picture &out, std::uint8_t level, std::int64_t top, std::int64_t bottom) {
	const std::int64_t width = out.extent.width, height = out.extent.height;
	for (std::int64_t y = std::max<std::int64_t>(top, 0); level != 0 && y < std::min(bottom, height); ++y) {
		for (std::int64_t x = 0; x < width; ++x) {
			const std::size_t i = static_cast<std::size_t>(y * width + x) * render::kRgbaBytes;
			for (std::size_t c = 0; c < render::kColorChannels; ++c) {
				const unsigned five = narrow8(out.rgba[i + c]);
				out.rgba[i + c] = widen5(five - five * level / kBlack);
			}
		}
	}
}

render::Picture namingPicture(const NamingArt &art, const NamingScreen &screen, const formats::Message &prompt,
							  const MessageBuffers &buffers) {
	render::Picture out = blackScreen();
	const std::uint16_t ink = art.menu.windowColors[1];

	const auto length = static_cast<std::int64_t>(screen.length);
	const auto columns = static_cast<std::uint32_t>(
		std::max<std::int64_t>(kNameColumns, (kSlot * length + kTileSize - 1) / kTileSize));
	render::Picture name = menuWindow(art.menu, columns, kNameRows);
	const std::int64_t slots = kInside + (std::int64_t{columns} * kTileSize - kSlot * length) / 2;
	for (std::size_t i = 0; i < screen.length; ++i) {
		const std::int64_t x = slots + kSlot * static_cast<std::int64_t>(i);
		if (i < screen.name.size()) {
			centred(name, art, std::span(&screen.name[i], 1), x, kSlot, kInside);
		} else {
			for (std::int64_t d = 1; d < kSlot - 1; ++d) {
				putPixel15(name, x + d, kInside + kSlotLine, ink);
			}
		}
	}
	pasteOpaque(out, name, kNameWindowAt[0] - static_cast<std::int32_t>((columns - kNameColumns) * kTileSize / 2),
				kNameWindowAt[1]);

	render::Picture board = menuWindow(art.menu, kBoardColumns, kBoardRows);
	const auto cellX = [](std::int64_t column) { return kInside + kCell * column; };
	for (std::uint8_t c = 0; c < kKeyColumns;) {
		const auto [first, last] = itemSpan(c);
		const std::int64_t x = cellX(first), width = kCell * (last - first + 1);
		const NamingButton item = kButtonRow[first];
		if (item == NamingButton::Back) {
			centred(board, art, kBackLabel, x, width, kInside);
		} else if (item == NamingButton::Ok) {
			centred(board, art, kOkLabel, x, width, kInside);
		} else if (item != NamingButton::Gap) {
			const auto page = static_cast<std::size_t>(item);
			centred(board, art, std::span(&art.keys[page][0][0], 1), x, width, kInside);
			if (page == screen.page) {
				for (std::int64_t d = kPageMarkInset; d < width - kPageMarkInset; ++d) {
					putPixel15(board, x + d, kInside + kPageLine, ink);
				}
			}
		}
		c = static_cast<std::uint8_t>(last + 1u);
	}
	for (std::size_t r = 0; r < kKeyRows; ++r) {
		for (std::size_t c = 0; c < kKeyColumns; ++c) {
			centred(board, art, std::span(&art.keys[screen.page][r][c], 1), cellX(static_cast<std::int64_t>(c)), kCell,
					kInside + kCell * static_cast<std::int64_t>(r + 1));
		}
	}
	if (screen.cursorShown) {
		const auto [first, last] = screen.row == 0 ? itemSpan(screen.column) : std::pair{screen.column, screen.column};
		outline(board, cellX(first), kInside + kCell * screen.row, kCell * (last - first + 1), kCell, ink);
	}
	pasteOpaque(out, board, kKeyboardAt[0], kKeyboardAt[1]);

	pasteOpaque(out, messagePicture(prompt, 0, art.font, art.box, buffers), 0, kBoxTop);
	return out;
}

}  // namespace pt::apps
