#include "apps/mailbox_view.h"

#include <algorithm>
#include <span>
#include <string>
#include <utility>

#include "apps/menu_draw.h"
#include "apps/phrase_view_parts.h"

namespace pt::apps {

namespace {

constexpr char kPapers[] = "graphic/mail_gra.narc", kArrows[] = "graphic/fld_comact.narc";
constexpr char kIcons[] = "poketool/icongra/pl_poke_icon.narc";
constexpr std::int64_t kTile = 8;

// The windows, in tiles: the title and a letter's menu at (1, 1), the list at (19, 1).
constexpr std::uint32_t kTitleColumns = 9, kTitleRows = 2, kListColumns = 12, kListRowTiles = 16;
constexpr std::uint32_t kMenuColumns = 14, kMenuRowTiles = 8;
constexpr std::int64_t kListLeft = 19 * kTile, kMenuLeft = kTile, kWindowTop = kTile;
// Their text: rows 17 pixels apart, the list's first 6 under its window's top; the cursor at the window's left.
constexpr std::int64_t kRowPitch = 17, kListTextY = 6, kTextX = 10, kTitleX = 2, kCursorX = 1;
// A name's letters and shadow in the window's colours.
struct Ink {
	std::size_t letter = 1, shadow = 2;
};
constexpr Ink kPlainInk{}, kBoyInk{7, 8}, kGirlInk{3, 4};
// The arrows' middles.
constexpr std::int32_t kArrowX = 200, kUpArrowY = 10, kDownArrowY = 138;

// A letter's places: its phrases 40 pixels apart, two lines of 16 each; the writer's name; the icons from the right.
constexpr std::int64_t kPhraseX = 24, kPhraseY = 24, kPhrasePitch = 40, kLine = 16, kNameX = 168, kNameY = 162;
constexpr std::int64_t kIconX = 112, kIconY = 144, kIconPitch = 40;
constexpr std::uint32_t kIconTiles = 4;  // an icon is 4 x 4 tiles
// The letter's text is in colours 1 and 2 of its paper's second palette row.
constexpr std::size_t kPaperInk = kRowColors + 1, kPaperShadow = kRowColors + 2;
// While a letter is written its text has the fourth row's.
constexpr std::size_t kWriterInk = 3 * kRowColors + 1, kWriterShadow = 3 * kRowColors + 2;

template <typename T>
rom::Result<T> member(const fs::Tree &tree, const char *archive, std::size_t n, rom::Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(archive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(rom::Error{bytes.error().message});
	if (!out) {
		return std::unexpected(rom::Error{std::string(archive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

render::Picture clearScreen() {
	return {{kScreenWidth, kScreenHeight}, std::vector<std::uint8_t>(std::size_t{kScreenWidth} * kScreenHeight * 4, 0)};
}

void write(render::Picture &out, const MenuArt &menu, const formats::Font &font, std::span<const std::uint16_t> codes,
		   std::int64_t x, std::int64_t y, Ink ink = kPlainInk) {
	writeLetters(out, font, codes, x, y, menu.windowColors[ink.letter], menu.windowColors[ink.shadow]);
}

std::optional<std::size_t> rowIn(std::array<int, 2> pixel, std::int64_t left, std::int64_t width, std::int64_t top,
								 std::size_t rows) {
	if (pixel[0] < left || pixel[0] >= left + width || pixel[1] < top) {
		return std::nullopt;
	}
	const auto row = static_cast<std::size_t>((pixel[1] - top) / kRowPitch);
	return row < rows ? std::optional(row) : std::nullopt;
}

}  // namespace

rom::Result<MailboxArt> readMailboxArt(const fs::Tree &tree, std::size_t glyphs) {
	MailboxArt out;
	auto bytes = tree.member(kBankArchive, kMailboxBank);
	auto texts = bytes ? formats::readBank(*bytes, glyphs) : std::unexpected(rom::Error{bytes.error().message});
	if (!texts) {
		return std::unexpected(rom::Error{"the mailbox's texts: " + texts.error().message});
	}
	if (texts->size() < static_cast<std::size_t>(MailboxEntry::Count)) {
		return std::unexpected(rom::Error{"the mailbox's texts: too few"});
	}
	out.texts = std::move(*texts);
	auto colors = member<formats::g2d::Palettes>(tree, kArrows, 0, formats::g2d::readPalettes);
	auto tiles = colors ? member<formats::g2d::Tiles>(tree, kArrows, 1, formats::g2d::readTiles)
						: std::unexpected(colors.error());
	auto cells = tiles ? member<formats::g2d::Cells>(tree, kArrows, 2, formats::g2d::readCells)
					   : std::unexpected(tiles.error());
	if (!cells) {
		return std::unexpected(cells.error());
	}
	if (cells->cells.size() < 2) {
		return std::unexpected(rom::Error{"the mailbox's arrows: too few cells"});
	}
	out.arrowColors = std::move(*colors);
	out.arrowTiles = std::move(*tiles);
	out.arrowCells = std::move(*cells);
	return out;
}

std::size_t mailboxTop(std::size_t top, std::size_t cursor, std::size_t count) {
	const std::size_t last = count > kMailboxRows ? count - kMailboxRows : 0;
	if (cursor < top + kMailboxMargin) {
		top = cursor > kMailboxMargin ? cursor - kMailboxMargin : 0;
	} else if (cursor + kMailboxMargin + 1 > top + kMailboxRows) {
		top = cursor + kMailboxMargin + 1 - kMailboxRows;
	}
	return std::min(top, last);
}

std::optional<std::size_t> mailboxRowAt(std::array<int, 2> pixel, std::size_t top, std::size_t count) {
	const std::size_t shown = std::min(kMailboxRows, count - std::min(top, count));
	const auto row = rowIn(pixel, kListLeft, kListColumns * kTile, kWindowTop + kListTextY, shown);
	return row ? std::optional(*row + top) : std::nullopt;
}

std::optional<std::size_t> mailMenuRowAt(std::array<int, 2> pixel) {
	return rowIn(pixel, kMenuLeft, kMenuColumns * kTile, kWindowTop, kMailMenuRows);
}

render::Picture mailboxListPicture(const MailboxArt &art, const MenuArt &menu, const formats::Font &font,
								   const std::vector<MailboxRow> &rows, std::size_t cursor, std::size_t top) {
	render::Picture out = clearScreen();
	pasteOpaque(out, menuWindow(menu, kTitleColumns, kTitleRows), 0, 0);
	write(out, menu, font, characters(art.text(MailboxEntry::Title)), kMenuLeft + kTitleX, kWindowTop);
	pasteOpaque(out, menuWindow(menu, kListColumns, kListRowTiles), kListLeft - kTile, 0);
	const std::size_t count = rows.size() + 1;  // CANCEL
	for (std::size_t row = 0; row < kMailboxRows && top + row < count; ++row) {
		const std::size_t n = top + row;
		const std::int64_t y = kWindowTop + kListTextY + static_cast<std::int64_t>(row) * kRowPitch;
		if (n < rows.size()) {
			write(out, menu, font, rows[n].name, kListLeft + kTextX, y, rows[n].girl ? kGirlInk : kBoyInk);
		} else {
			write(out, menu, font, characters(art.text(MailboxEntry::Cancel)), kListLeft + kTextX, y);
		}
		if (n == cursor) {
			write(out, menu, font, std::array{kMenuCursor}, kListLeft + kCursorX, y);
		}
	}
	if (top > 0) {
		drawCellAt(out, art.arrowCells, 0, art.arrowTiles, art.arrowColors, kArrowX, kUpArrowY);
	}
	if (top + kMailboxRows < count) {
		drawCellAt(out, art.arrowCells, 1, art.arrowTiles, art.arrowColors, kArrowX, kDownArrowY);
	}
	return out;
}

render::Picture mailMenuPicture(const MailboxArt &art, const MenuArt &menu, const formats::Font &font,
								std::size_t cursor) {
	render::Picture out = clearScreen();
	pasteOpaque(out, menuWindow(menu, kMenuColumns, kMenuRowTiles), 0, 0);
	constexpr std::array kRows{MailboxEntry::Read, MailboxEntry::Erase, MailboxEntry::Give, MailboxEntry::Cancel};
	static_assert(kRows.size() == kMailMenuRows);
	for (std::size_t row = 0; row < kRows.size(); ++row) {
		const std::int64_t y = kWindowTop + static_cast<std::int64_t>(row) * kRowPitch;
		write(out, menu, font, characters(art.text(kRows[row])), kMenuLeft + kTextX, y);
		if (row == cursor) {
			write(out, menu, font, std::array{kMenuCursor}, kMenuLeft + kCursorX, y);
		}
	}
	return out;
}

rom::Result<PaperArt> readPaperArt(const fs::Tree &tree, std::uint8_t kind) {
	if (kind >= formats::mailKinds) {
		return std::unexpected(rom::Error{"no paper is of kind " + std::to_string(kind)});
	}
	auto colors = member<formats::g2d::Palettes>(tree, kPapers, kind, formats::g2d::readPalettes);
	auto tiles = colors ? member<formats::g2d::Tiles>(tree, kPapers, formats::mailKinds + kind, formats::g2d::readTiles)
						: std::unexpected(colors.error());
	auto screen = tiles ? member<formats::g2d::Screen>(tree, kPapers, 2 * formats::mailKinds + kind, formats::g2d::readScreen)
						: std::unexpected(tiles.error());
	if (!screen) {
		return std::unexpected(screen.error());
	}
	if (colors->colors.size() <= kWriterShadow) {
		return std::unexpected(rom::Error{"a paper's colours are too few"});
	}
	return PaperArt{std::move(*tiles), std::move(*screen), std::move(*colors)};
}

rom::Result<std::array<std::optional<formats::g2d::Tiles>, formats::kMailIcons>> readMailIcons(const fs::Tree &tree,
																							   const formats::Mail &mail) {
	constexpr std::uint16_t kLastIcon = 0x222, kUnknownIcon = 7;
	std::array<std::optional<formats::g2d::Tiles>, formats::kMailIcons> out{};
	for (std::size_t n = 0; n < out.size(); ++n) {
		if (!mail.icons[n]) {
			continue;
		}
		const std::uint16_t number = mail.icons[n]->number;
		const auto shown = number > kLastIcon ? kUnknownIcon : number;
		auto tiles = member<formats::g2d::Tiles>(tree, kIcons, shown, formats::g2d::readTiles);
		if (!tiles) {
			return std::unexpected(tiles.error());
		}
		out[n] = std::move(*tiles);
	}
	return out;
}

namespace {

// A phrase from (kPhraseX, y): its sentence with its words where the slots stand, in the letter's colours.
void writePhrase(render::Picture &out, const PhraseArt &art, const formats::Font &font, const formats::MailPhrase &phrase,
				 std::int64_t y, std::uint16_t ink, std::uint16_t shadow) {
	if (phrase.kind >= art.sentences.size() || phrase.sentence >= art.sentences[phrase.kind].size()) {
		return;  // no phrase
	}
	std::int64_t x = kPhraseX;
	for (const formats::Token &t : art.sentences[phrase.kind][phrase.sentence].tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			const std::uint16_t code = t.code;
			x = writeLetters(out, font, std::span(&code, 1), x, y, ink, shadow);
		} else if (t.kind == formats::Token::Kind::Layout && t.code == formats::text::newline) {
			x = kPhraseX;
			y += kLine;
		} else if (t.kind == formats::Token::Kind::Command && t.code == phrase_parts::kSlotCommand && !t.params.empty()) {
			const std::size_t slot = t.params[0];
			const formats::Message *word = slot < phrase.words.size() ? phraseWordText(art, phrase.words[slot]) : nullptr;
			if (word != nullptr) {
				x = writeLetters(out, font, characters(*word), x, y, ink, shadow);
			}
		}
	}
}

void drawIcon(render::Picture &out, const formats::g2d::Tiles &tiles, std::span<const std::uint16_t> colors,
			  std::int64_t left, std::int64_t top) {
	for (std::uint32_t n = 0; n < kIconTiles * kIconTiles && n < tiles.count(); ++n) {
		for (std::uint32_t y = 0; y < kTileSize; ++y) {
			for (std::uint32_t x = 0; x < kTileSize; ++x) {
				const std::uint8_t c = tiles.pixel(n, x, y);
				if (c != 0 && c < colors.size()) {
					putPixel15(out, left + n % kIconTiles * kTileSize + x, top + n / kIconTiles * kTileSize + y, colors[c]);
				}
			}
		}
	}
}

}  // namespace

render::Picture letterPicture(const LetterLook &look, const formats::Mail &mail) {
	render::Picture out = blackScreen();
	const std::vector<std::uint16_t> &colors = look.paper->colors.colors;
	drawLayer(out, look.paper->screen, look.paper->tiles, colors);
	const std::uint16_t ink = colors[kPaperInk], shadow = colors[kPaperShadow];
	for (std::size_t n = 0; n < mail.phrases.size(); ++n) {
		writePhrase(out, *look.phrases, *look.font, mail.phrases[n], kPhraseY + static_cast<std::int64_t>(n) * kPhrasePitch, ink,
					shadow);
	}
	writeLetters(out, *look.font, mail.name, kNameX, kNameY, ink, shadow);
	for (std::size_t n = 0; n < mail.icons.size(); ++n) {
		const std::size_t row = mail.icons[n] ? mail.icons[n]->row * kRowColors : 0;
		if (mail.icons[n] && (*look.icons)[n] && row + kRowColors <= look.iconColors->colors.size()) {
			drawIcon(out, *(*look.icons)[n], std::span(look.iconColors->colors).subspan(row, kRowColors),
					 kIconX - static_cast<std::int64_t>(n) * kIconPitch, kIconY);
		}
	}
	return out;
}

rom::Result<WriterArt> readWriterArt(const fs::Tree &tree, std::size_t glyphs) {
	constexpr std::size_t kPlates = 36;
	auto bytes = tree.member(kBankArchive, kWriterBank);
	auto texts = bytes ? formats::readBank(*bytes, glyphs) : std::unexpected(rom::Error{bytes.error().message});
	if (!texts || texts->size() < static_cast<std::size_t>(WriterEntry::Count)) {
		return std::unexpected(rom::Error{"the letter writer's texts do not read"});
	}
	auto plates = member<formats::g2d::Screen>(tree, kPapers, kPlates, formats::g2d::readScreen);
	if (!plates) {
		return std::unexpected(plates.error());
	}
	return WriterArt{std::move(*plates), std::move(*texts)};
}

namespace {

// The plates in pixels, by their number, and the buttons' words' top.
constexpr std::int64_t kPlateX = 3 * kTile, kPlateWidth = 26 * kTile, kPlateHeight = 4 * kTile;
constexpr std::int64_t kButtonY = 156, kButtonWidth = 8 * kTile, kButtonHeight = 28, kConfirmX = 21 * kTile, kButtonTextY = 162;
constexpr std::size_t kFirstPlateColor = 2;  // the plates' colours follow it, by their number

std::array<std::int64_t, 4> plateAt(std::size_t plate) {
	if (plate < formats::kMailPhrases) {
		return {kPlateX, kPhraseY + static_cast<std::int64_t>(plate) * kPhrasePitch, kPlateWidth, kPlateHeight};
	}
	return {plate == kConfirmPlate ? kConfirmX : kPlateX, kButtonY, kButtonWidth, kButtonHeight};
}

}  // namespace

std::optional<std::size_t> writerPlateAt(std::array<int, 2> pixel) {
	for (std::size_t n = 0; n < kWriterPlates; ++n) {
		const auto [x, y, width, height] = plateAt(n);
		if (pixel[0] >= x && pixel[0] < x + width && pixel[1] >= y && pixel[1] < y + height) {
			return n;
		}
	}
	return std::nullopt;
}

render::Picture writerPicture(const LetterLook &look, const WriterArt &art, const formats::Mail &mail, std::size_t chosen,
							  std::uint8_t level) {
	// The DS adds all of a plate to a quarter of the paper under it, each 5-bit channel cut at its most.
	constexpr unsigned kPaperShare = 4;
	const std::vector<std::uint16_t> &colors = look.paper->colors.colors;
	const formats::g2d::Tiles &tiles = look.paper->tiles;
	render::Picture out = blackScreen();
	drawLayer(out, look.paper->screen, tiles, colors);
	const std::uint32_t rows = std::min<std::uint32_t>(art.plates.height, kScreenHeight),
						columns = std::min<std::uint32_t>(art.plates.width, kScreenWidth);
	for (std::uint32_t y = 0; y < rows; ++y) {
		for (std::uint32_t x = 0; x < columns; ++x) {
			const formats::g2d::ScreenEntry &e = art.plates.at(x / kTileSize, y / kTileSize);
			const unsigned px = x % kTileSize, py = y % kTileSize;
			const std::uint8_t v = tiles.pixel(e.tile, e.flipX ? kTileSize - 1 - px : px, e.flipY ? kTileSize - 1 - py : py);
			if (v < kFirstPlateColor || v >= kFirstPlateColor + kWriterPlates) {
				continue;
			}
			const unsigned plate = v - kFirstPlateColor == chosen ? level : kPlateRest;
			const std::size_t at = (std::size_t{y} * kScreenWidth + x) * 4;
			for (std::size_t c = 0; c < 3; ++c) {
				const unsigned under = narrow8(out.rgba[at + c]) * kPaperShare / kBlendFull;
				out.rgba[at + c] = widen5(std::min<unsigned>(plate + under, kChannelMask));
			}
		}
	}
	const std::uint16_t ink = colors[kWriterInk], shadow = colors[kWriterShadow];
	for (std::size_t n = 0; n < mail.phrases.size(); ++n) {
		writePhrase(out, *look.phrases, *look.font, mail.phrases[n], kPhraseY + static_cast<std::int64_t>(n) * kPhrasePitch, ink,
					shadow);
	}
	for (const auto &[plate, entry] : {std::pair(kConfirmPlate, WriterEntry::Confirm), std::pair(kCancelPlate, WriterEntry::Cancel)}) {
		const std::vector<std::uint16_t> word = characters(art.text(entry));
		const std::int64_t x = plateAt(plate)[0] + (kButtonWidth - lettersWidth(*look.font, word)) / 2;
		writeLetters(out, *look.font, word, x, kButtonTextY, ink, shadow);
	}
	return out;
}

}  // namespace pt::apps
