#include "apps/naming_screen.h"

#include <algorithm>
#include <string>
#include <utility>

#include "apps/menu_draw.h"

namespace pt::apps {

namespace {

using rom::Error;

// Our screen's labels for BACK and OK, in the font's capitals (A is 0x12B).
constexpr std::array<std::uint16_t, 4> kBackLabel{0x12C, 0x12B, 0x12D, 0x135};
constexpr std::array<std::uint16_t, 2> kOkLabel{0x139, 0x135};
constexpr std::int32_t kCell = 16, kSlot = 12;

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

void paste(render::Picture &out, const render::Picture &in, std::int64_t x0, std::int64_t y0) {
	for (std::uint32_t y = 0; y < in.extent.height; ++y) {
		for (std::uint32_t x = 0; x < in.extent.width; ++x) {
			const std::size_t from = (std::size_t{y} * in.extent.width + x) * 4;
			const std::int64_t tx = x0 + x, ty = y0 + y;
			if (in.rgba[from + 3] == 0 || tx < 0 || ty < 0 || tx >= out.extent.width || ty >= out.extent.height) {
				continue;
			}
			const std::size_t to = (static_cast<std::size_t>(ty) * out.extent.width + static_cast<std::size_t>(tx)) * 4;
			std::copy_n(in.rgba.begin() + static_cast<std::ptrdiff_t>(from), 4, out.rgba.begin() + static_cast<std::ptrdiff_t>(to));
		}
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

rom::Result<NamingKeys> readNamingKeys(rom::Bytes arm9, std::uint32_t ramAddress) {
	NamingKeys keys{};
	for (std::size_t p = 0; p < kNamingPages; ++p) {
		for (std::size_t r = 0; r < kKeyRows; ++r) {
			const std::uint32_t at = kKeyRowAt[p][r];
			if (at < ramAddress || !rom::fits(arm9, at - ramAddress, kKeyColumns * 2)) {
				return std::unexpected(Error{"the naming screen's keys lie outside the ARM9 code"});
			}
			for (std::size_t c = 0; c < kKeyColumns; ++c) {
				keys[p][r][c] = rom::le16(arm9, at - ramAddress + 2 * c);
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
			if (s.name.size() < kNameLength) {
				s.name.push_back(keys[s.page][s.row - 1u][s.column]);
				if (s.name.size() == kNameLength) {
					putOk(s);
				}
			}
			return;
		}
		switch (kButtonRow[s.column]) {
		case NamingButton::Upper: s.page = 0; break;
		case NamingButton::Lower: s.page = 1; break;
		case NamingButton::Others: s.page = 2; break;
		case NamingButton::Back: deleteLast(s); break;
		case NamingButton::Ok: s.done = !s.name.empty(); break;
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
		return static_cast<std::uint16_t>(0x12B + (c - U'A'));
	}
	if (c >= U'a' && c <= U'z') {
		return static_cast<std::uint16_t>(0x145 + (c - U'a'));
	}
	if (c >= U'0' && c <= U'9') {
		return static_cast<std::uint16_t>(0x121 + (c - U'0'));
	}
	if (c == U' ') {
		return std::uint16_t{0x1DE};
	}
	return std::nullopt;
}

void typeNaming(NamingScreen &s, std::uint16_t code) {
	if (s.done || s.name.size() >= kNameLength) {
		return;
	}
	s.cursorShown = true;
	s.name.push_back(code);
	if (s.name.size() == kNameLength) {
		putOk(s);
	}
}

rom::Result<NamingArt> readNamingArt(const fs::Tree &tree) {
	auto menu = readMenuArt(tree);
	auto box = readMessageArt(tree);
	if (!menu || !box) {
		return std::unexpected(!menu ? menu.error() : box.error());
	}
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	if (!font) {
		return std::unexpected(Error{"the naming screen's font: " + font.error().message});
	}
	auto bankFile = tree.member("msgdata/pl_msg.narc", kNamingBank);
	auto prompts = bankFile ? formats::readBank(*bankFile, font->glyphs.size()) : std::unexpected(Error{bankFile.error().message});
	if (!prompts || prompts->size() <= kRivalPrompt) {
		return std::unexpected(Error{"bank " + std::to_string(kNamingBank) + ": " +
									 (prompts ? std::string("too few entries") : prompts.error().message)});
	}
	const rom::Image &image = tree.image();
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size()) {
		return std::unexpected(Error{"the ARM9 code lies outside the image"});
	}
	auto keys = readNamingKeys(image.bytes().subspan(arm9.romOffset, arm9.size), arm9.ramAddress);
	if (!keys) {
		return std::unexpected(keys.error());
	}
	return NamingArt{std::move(*menu), std::move(*box), std::move(*font), *keys, (*prompts)[kPlayerPrompt],
					 (*prompts)[kRivalPrompt]};
}

render::Picture namingPicture(const NamingArt &art, const NamingScreen &screen, bool rival) {
	render::Picture out{{256, 192}, std::vector<std::uint8_t>(std::size_t{256} * 192 * 4, 0)};
	for (std::size_t i = 3; i < out.rgba.size(); i += 4) {
		out.rgba[i] = 255;
	}
	const std::uint16_t ink = art.menu.windowColors[1];

	render::Picture name = menuWindow(art.menu, 12, 2);
	const std::int64_t slots = 8 + (96 - kSlot * static_cast<std::int64_t>(kNameLength)) / 2;
	for (std::size_t i = 0; i < kNameLength; ++i) {
		const std::int64_t x = slots + kSlot * static_cast<std::int64_t>(i);
		if (i < screen.name.size()) {
			centred(name, art, std::span(&screen.name[i], 1), x, kSlot, 8);
		} else {
			for (std::int64_t d = 1; d < kSlot - 1; ++d) {
				putPixel15(name, x + d, 8 + 14, ink);
			}
		}
	}
	paste(out, name, kNameWindowAt[0], kNameWindowAt[1]);

	render::Picture board = menuWindow(art.menu, 28, 12);
	const auto cellX = [](std::int64_t column) { return 8 + kCell * column; };
	for (std::uint8_t c = 0; c < kKeyColumns;) {
		const auto [first, last] = itemSpan(c);
		const std::int64_t x = cellX(first), width = kCell * (last - first + 1);
		const NamingButton item = kButtonRow[first];
		if (item == NamingButton::Back) {
			centred(board, art, kBackLabel, x, width, 8);
		} else if (item == NamingButton::Ok) {
			centred(board, art, kOkLabel, x, width, 8);
		} else if (item != NamingButton::Gap) {
			const auto page = static_cast<std::size_t>(item);
			centred(board, art, std::span(&art.keys[page][0][0], 1), x, width, 8);
			if (page == screen.page) {
				for (std::int64_t d = 2; d < width - 2; ++d) {
					putPixel15(board, x + d, 8 + 15, ink);
				}
			}
		}
		c = static_cast<std::uint8_t>(last + 1u);
	}
	for (std::size_t r = 0; r < kKeyRows; ++r) {
		for (std::size_t c = 0; c < kKeyColumns; ++c) {
			centred(board, art, std::span(&art.keys[screen.page][r][c], 1), cellX(static_cast<std::int64_t>(c)), kCell,
					8 + kCell * static_cast<std::int64_t>(r + 1));
		}
	}
	if (screen.cursorShown) {
		const auto [first, last] = screen.row == 0 ? itemSpan(screen.column) : std::pair{screen.column, screen.column};
		outline(board, cellX(first), 8 + kCell * screen.row, kCell * (last - first + 1), kCell, ink);
	}
	paste(out, board, kKeyboardAt[0], kKeyboardAt[1]);

	paste(out, messagePicture(rival ? art.rivalPrompt : art.playerPrompt, 0, art.font, art.box), 0, 144);
	return out;
}

}  // namespace pt::apps
