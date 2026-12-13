#include "apps/move_learn_view.h"

#include <algorithm>
#include <string>

#include "apps/menu_draw.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;
namespace g2d = formats::g2d;

// waza_oshie_gra.narc's members (field-menus.md, The move-learning screen; the explainer named them).
constexpr const char *kArchive = "graphic/waza_oshie_gra.narc";
constexpr std::size_t kCursorAnimations = 0, kCursorCells = 1, kCursorTiles = 2, kPageAnimations = 3, kPageCells = 4,
					  kPageTiles = 5, kScrollAnimations = 6, kScrollCells = 7, kScrollTiles = 8, kSpriteColors = 9,
					  kBackTiles = 10, kBackScreen = 11, kBackColors = 12;
// pl_batt_obj.narc's icons, from ARM9's tables: the tiles' member by type (then contest kind + 18) and by category,
// their colour rows in member 74, and the cells all of them use.
constexpr const char *kIcons = "battle/graphic/pl_batt_obj.narc";
constexpr std::uint32_t kArm9Base = 0x02000000;
constexpr std::uint32_t kTypeMembers = 0x020F0AF0, kTypeRows = 0x020F0B4C, kKindMembers = 0x020F0AE4,
						kKindRows = 0x020F0AE0;
constexpr std::size_t kTypeIcons = 23, kKindIcons = 3, kIconColors = 74, kIconCells = 242;
// The screen's own sprite rows come first; the icons' rows after them.
constexpr std::size_t kOwnSpriteRows = 2;
// The texts' banks.
constexpr const char *kBanks = "msgdata/pl_msg.narc";
constexpr std::uint16_t kDescriptionBank = 646, kNameBank = 647, kContestBank = 210;
// A contest effect's description is bank 210's entry this far past its id (the explainer's reading, `likely`; equal to
// the game's pictures for Swords Dance).
constexpr std::size_t kContestDescriptionFrom = 45;
// ARM9's contest effects: 24 entries of 26 bytes, the appeal a signed byte at +4 (the explainer's reading, `likely`).
constexpr std::uint32_t kContestEffects = 0x020F568C;
constexpr std::size_t kContestEffectCount = 24, kContestEffectBytes = 26, kAppealAt = 4;
// The hearts on BG 2's contest half: heart k's 2 x 2 tiles at tile (34 + 2k, 5); an empty heart starts at tile 18 (as
// the screen file has it), a full one at 14, the lower row 32 tiles on. One full heart for each 10 of appeal.
constexpr unsigned kHeartX = 34, kHeartY = 5, kHearts = 6, kFullHeart = 14, kTileRow = 32;
constexpr int kAppealPerHeart = 10;

// Bank 645's labels and number entries.
constexpr std::size_t kCategoryLabel = 22, kPowerLabel = 23, kAccuracyLabel = 24, kPpLabel = 25, kBattleTitle = 26,
					  kAppealLabel = 27, kContestTitle = 28, kPowerEntry = 29, kAccuracyEntry = 30, kPpEntry = 31,
					  kNoValue = 33;

// The windows on BG 1, in tiles (x, y, width), lines 16 pixels apart (the explainer's reading of the window table).
struct Window {
	std::int32_t x = 0, y = 0, width = 0;
};
constexpr std::int32_t kTile = 8, kLine = 16;
constexpr Window kTitleWindow{19, 0, 11}, kCategoryWindow{1, 0, 6}, kPowerWindow{1, 2, 6}, kAccuracyWindow{1, 4, 8},
				 kPpWindow{1, 6, 3}, kAppealWindow{2, 2, 12}, kPowerValue{13, 2, 3}, kAccuracyValue{13, 4, 3},
				 kPpValue{11, 6, 5}, kDescriptionWindow{1, 8, 15}, kContestWindow{1, 9, 15}, kListWindow{21, 3, 11};
constexpr std::int32_t kListTextX = 2;
// The text colours, member 12's row 15: the labels' letters 15 and shadow 14, the values' 1 and 2.
constexpr std::size_t kTextRow = 15;
constexpr std::size_t kLabelInk = 15, kLabelShadow = 14, kValueInk = 1, kValueShadow = 2;
// The sprites' centres: the page arrows, the scroll arrows, the cursor and type icons by row, the category icon.
constexpr std::int32_t kLeftArrowX = 146, kRightArrowX = 246, kArrowY = 8, kScrollX = 196, kScrollUpY = 20,
					   kScrollDownY = 140, kCursorX = 196, kRowsY = 32, kTypeX = 152, kCategoryX = 116, kCategoryY = 8;
// The cursor's colour row in member 9: browsing, then once a move or CANCEL is picked (tools/harness/menu_move_learn.py's
// pictures).
constexpr std::size_t kBrowsingRow = 0, kPickedRow = 1;
// The arrows' animations tick every other frame, counted from this many frames before 548.
constexpr std::uint32_t kSpriteTickFrames = 2;
constexpr std::uint32_t kSpritePhase = 11;
// The YES/NO window: tile (23, 13), 7 wide; its picture starts a tile up and left for the frame.
constexpr std::int32_t kYesNoX = 23 * kTile - kTile, kYesNoY = 13 * kTile - kTile;
constexpr std::uint32_t kYesNoColumns = 7;
// The power and accuracy shown as dashes at or below these.
constexpr std::uint16_t kNoPower = 1;
constexpr std::uint8_t kNoAccuracy = 0;
constexpr std::size_t kValueDigits = 3;

template <typename T>
Result<T> member(const fs::Tree &tree, const char *archive, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(archive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(bytes.error());
	if (!out) {
		return std::unexpected(Error{std::string(archive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

Result<LearnSprite> sprite(const fs::Tree &tree, std::size_t tiles, std::size_t cells, std::size_t animations) {
	auto t = member<g2d::Tiles>(tree, kArchive, tiles, g2d::readTiles);
	auto c = t ? member<g2d::Cells>(tree, kArchive, cells, g2d::readCells) : std::unexpected(t.error());
	auto a = c ? member<g2d::Animations>(tree, kArchive, animations, g2d::readAnimations) : std::unexpected(c.error());
	if (!a) {
		return std::unexpected(a.error());
	}
	return LearnSprite{std::move(*t), std::move(*c), std::move(*a)};
}

Result<std::vector<std::uint32_t>> words32(const rom::Image &image, std::uint32_t at, std::size_t count) {
	auto bytes = rom::codeAt(image, rom::CodeTable{std::nullopt, at - kArm9Base}, count * sizeof(std::uint32_t));
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	std::vector<std::uint32_t> out(count);
	for (std::size_t i = 0; i < count; ++i) {
		const auto *p = bytes->data() + i * sizeof(std::uint32_t);
		out[i] = std::uint32_t{p[0]} | std::uint32_t{p[1]} << 8 | std::uint32_t{p[2]} << 16 | std::uint32_t{p[3]} << 24;
	}
	return out;
}

Result<std::vector<LearnIcon>> icons(const rom::Image &image, const fs::Tree &tree, std::uint32_t members,
									 std::uint32_t rows, std::size_t count) {
	auto which = words32(image, members, count);
	auto row = which ? rom::codeAt(image, rom::CodeTable{std::nullopt, rows - kArm9Base}, count)
					 : std::unexpected(which.error());
	if (!row) {
		return std::unexpected(Error{"the icons' tables: " + row.error().message});
	}
	std::vector<LearnIcon> out;
	for (std::size_t i = 0; i < count; ++i) {
		auto tiles = member<g2d::Tiles>(tree, kIcons, (*which)[i], g2d::readTiles);
		if (!tiles) {
			return std::unexpected(tiles.error());
		}
		out.push_back({std::move(*tiles), (*row)[i]});
	}
	return out;
}

Result<std::vector<formats::Message>> bank(const fs::Tree &tree, std::uint16_t n, std::size_t glyphs) {
	auto file = tree.member(kBanks, n);
	auto out = file ? formats::readBank(*file, glyphs) : std::unexpected(file.error());
	if (!out) {
		return std::unexpected(Error{"bank " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

// A message's letters with its buffer commands filled from `buffers`; other commands are dropped.
std::vector<std::uint16_t> filled(const formats::Message &m, const MessageBuffers &buffers) {
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : m.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.push_back(t.code);
		} else if (t.kind == formats::Token::Kind::Command && t.code >> 8 == 0x01 && !t.params.empty() &&
				   t.params[0] < buffers.size()) {
			const auto &b = buffers[t.params[0]];
			out.insert(out.end(), b.begin(), std::ranges::find(b, 0xFFFF));
		}
	}
	return out;
}

// `n` in `digits` places, spaces before it.
std::vector<std::uint16_t> padded(std::uint32_t n, std::size_t digits) {
	std::vector<std::uint16_t> out = numberCodes(n);
	out.insert(out.begin(), digits > out.size() ? digits - out.size() : 0, formats::text::space);
	return out;
}

// The animation's element (its cell and its step from the sprite's place) `frame` frames into a looping sequence.
g2d::Element elementAt(const g2d::Animations &a, std::size_t sequence, std::uint32_t frame) {
	if (sequence >= a.sequences.size() || a.sequences[sequence].frames.empty()) {
		return {};
	}
	const auto &frames = a.sequences[sequence].frames;
	std::uint32_t total = 0;
	for (const g2d::Frame &f : frames) {
		total += std::max<std::uint16_t>(f.duration, 1);
	}
	std::uint32_t at = frame % total;
	for (const g2d::Frame &f : frames) {
		const std::uint32_t d = std::max<std::uint16_t>(f.duration, 1);
		if (at < d) {
			return f.element;
		}
		at -= d;
	}
	return frames.back().element;
}

// A sprite's animation drawn at (x, y), `frame` frames after its start.
void drawSprite(render::Picture &out, const LearnSprite &s, const g2d::Palettes &colors, std::size_t sequence,
				std::uint32_t frame, std::int32_t x, std::int32_t y) {
	const g2d::Element e = elementAt(s.animations, sequence, frame);
	drawCellAt(out, s.cells, e.cell, s.tiles, colors, x + e.x, y + e.y);
}

// An icon's cell in its colour row: the cells name row 0, the icon's row is kOwnSpriteRows + its table's.
void drawIcon(render::Picture &out, const MoveLearnArt &art, const LearnIcon &icon, std::int32_t x, std::int32_t y) {
	const std::size_t from = (kOwnSpriteRows + icon.row) * kRowColors;
	g2d::Palettes row;
	row.colors.assign(art.spriteColors.colors.begin() + static_cast<std::ptrdiff_t>(std::min(from, art.spriteColors.colors.size())),
					  art.spriteColors.colors.end());
	drawCellAt(out, art.iconCells, 0, icon.tiles, row, x, y);
}

struct Ink {
	std::uint16_t letters = 0, shadow = 0;
};

// `codes` in window `w` at line `line`, at its left, centred or at its right.
enum class Align : std::uint8_t { Left, Centre };
void write(render::Picture &out, const formats::Font &font, std::span<const std::uint16_t> codes, Window w, Ink ink,
		   Align align = Align::Left, std::int32_t line = 0) {
	std::int64_t x = w.x * kTile;
	if (align == Align::Centre) {
		x += (w.width * kTile - lettersWidth(font, codes)) / 2;
	}
	writeLetters(out, font, codes, x, w.y * kTile + line * kLine, ink.letters, ink.shadow);
}

// A message's lines, one per line break, in a window.
void writeLines(render::Picture &out, const formats::Font &font, const std::vector<std::uint16_t> &codes, Window w,
				Ink ink) {
	std::vector<std::uint16_t> line;
	std::int32_t n = 0;
	for (const std::uint16_t c : codes) {
		if (c == formats::text::newline) {
			write(out, font, line, w, ink, Align::Left, n++);
			line.clear();
		} else {
			line.push_back(c);
		}
	}
	write(out, font, line, w, ink, Align::Left, n);
}

// The message's characters with line breaks kept.
std::vector<std::uint16_t> withBreaks(const formats::Message &m) {
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : m.tokens) {
		if (t.kind == formats::Token::Kind::Character ||
			(t.kind == formats::Token::Kind::Layout && t.code == formats::text::newline)) {
			out.push_back(t.code);
		}
	}
	return out;
}

void drawBattlePage(render::Picture &out, const MoveLearnLook &look, const formats::move::Move &m, std::uint16_t id,
					Ink label, Ink value) {
	const MoveLearnArt &art = *look.art;
	const formats::Font &font = *look.font;
	const auto text = [&](std::size_t n) { return characters(art.labels.at(n)); };
	write(out, font, text(kCategoryLabel), kCategoryWindow, label);
	write(out, font, text(kPowerLabel), kPowerWindow, label);
	write(out, font, text(kAccuracyLabel), kAccuracyWindow, label);
	write(out, font, text(kPpLabel), kPpWindow, value);
	MessageBuffers b;
	b[0] = padded(m.power, kValueDigits);
	write(out, font, m.power <= kNoPower ? text(kNoValue) : filled(art.labels.at(kPowerEntry), b), kPowerValue, value,
		  Align::Centre);
	b[0] = padded(m.accuracy, kValueDigits);
	write(out, font, m.accuracy == kNoAccuracy ? text(kNoValue) : filled(art.labels.at(kAccuracyEntry), b),
		  kAccuracyValue, value, Align::Centre);
	b[0] = numberCodes(m.pp);
	write(out, font, filled(art.labels.at(kPpEntry), b), kPpValue, value, Align::Centre);
	if (id < art.descriptions.size()) {
		writeLines(out, font, withBreaks(art.descriptions[id]), kDescriptionWindow, value);
	}
	if (m.kind < art.kindIcons.size()) {
		drawIcon(out, art, art.kindIcons[m.kind], kCategoryX, kCategoryY);
	}
}

}  // namespace

Result<MoveLearnArt> readMoveLearnArt(const rom::Image &image, const fs::Tree &tree, std::size_t glyphs) {
	MoveLearnArt art;
	auto backTiles = member<g2d::Tiles>(tree, kArchive, kBackTiles, g2d::readTiles);
	auto back = backTiles ? member<g2d::Screen>(tree, kArchive, kBackScreen, g2d::readScreen)
						  : std::unexpected(backTiles.error());
	auto backColors = back ? member<g2d::Palettes>(tree, kArchive, kBackColors, g2d::readPalettes)
						   : std::unexpected(back.error());
	auto own = backColors ? member<g2d::Palettes>(tree, kArchive, kSpriteColors, g2d::readPalettes)
						  : std::unexpected(backColors.error());
	auto iconColors = own ? member<g2d::Palettes>(tree, kIcons, kIconColors, g2d::readPalettes)
						  : std::unexpected(own.error());
	auto iconCells = iconColors ? member<g2d::Cells>(tree, kIcons, kIconCells, g2d::readCells)
								: std::unexpected(iconColors.error());
	auto cursor = iconCells ? sprite(tree, kCursorTiles, kCursorCells, kCursorAnimations)
							: std::unexpected(iconCells.error());
	auto pages = cursor ? sprite(tree, kPageTiles, kPageCells, kPageAnimations) : std::unexpected(cursor.error());
	auto scrolls = pages ? sprite(tree, kScrollTiles, kScrollCells, kScrollAnimations) : std::unexpected(pages.error());
	auto types = scrolls ? icons(image, tree, kTypeMembers, kTypeRows, kTypeIcons) : std::unexpected(scrolls.error());
	auto kinds = types ? icons(image, tree, kKindMembers, kKindRows, kKindIcons) : std::unexpected(types.error());
	auto labels = kinds ? bank(tree, kMoveLearnBank, glyphs) : std::unexpected(kinds.error());
	auto descriptions = labels ? bank(tree, kDescriptionBank, glyphs) : std::unexpected(labels.error());
	auto names = descriptions ? bank(tree, kNameBank, glyphs) : std::unexpected(descriptions.error());
	auto contest = names ? bank(tree, kContestBank, glyphs) : std::unexpected(names.error());
	if (!contest) {
		return std::unexpected(Error{"the move-learning screen: " + contest.error().message});
	}
	auto effects = rom::codeAt(image, rom::CodeTable{std::nullopt, kContestEffects - kArm9Base},
							   kContestEffectCount * kContestEffectBytes);
	if (!effects) {
		return std::unexpected(Error{"the move-learning screen, the contest effects: " + effects.error().message});
	}
	for (std::size_t i = 0; i < kContestEffectCount; ++i) {
		art.appeals.push_back(static_cast<std::int8_t>((*effects)[i * kContestEffectBytes + kAppealAt]));
	}
	if (labels->size() <= kNoValue) {
		return std::unexpected(Error{"the move-learning screen: bank 645 has too few entries"});
	}
	art.backTiles = std::move(*backTiles);
	art.back = std::move(*back);
	art.backColors = std::move(*backColors);
	art.spriteColors = std::move(*own);
	art.spriteColors.colors.resize(kOwnSpriteRows * kRowColors);
	art.spriteColors.colors.insert(art.spriteColors.colors.end(), iconColors->colors.begin(), iconColors->colors.end());
	art.iconCells = std::move(*iconCells);
	art.cursor = std::move(*cursor);
	art.pageArrows = std::move(*pages);
	art.scrollArrows = std::move(*scrolls);
	art.typeIcons = std::move(*types);
	std::ranges::move(*kinds, art.kindIcons.begin());
	art.labels = std::move(*labels);
	art.descriptions = std::move(*descriptions);
	art.names = std::move(*names);
	art.contestDescriptions = std::move(*contest);
	return art;
}

render::Picture moveLearnPicture(const MoveLearnLook &look, const MoveLearnScreen &screen) {
	const MoveLearnArt &art = *look.art;
	render::Picture out = blackScreen();
	const bool contest = screen.page() == MoveLearnPage::Contest;
	const std::optional<std::uint16_t> shown = screen.moveShown();
	const formats::move::Move *move =
		shown && look.moves && *shown < look.moves->size() ? &(*look.moves)[*shown] : nullptr;
	if (contest && move && move->contestEffect < art.appeals.size()) {
		// The full hearts take the palette row the screen file has at their cells.
		g2d::Screen back = art.back;
		const int full = std::clamp(art.appeals[move->contestEffect] / kAppealPerHeart, 0, static_cast<int>(kHearts));
		for (unsigned k = 0; k < static_cast<unsigned>(full); ++k) {
			for (unsigned t = 0; t < 4; ++t) {
				const unsigned x = kHeartX + 2 * k + t % 2, y = kHeartY + t / 2;
				const auto at = static_cast<std::size_t>(&back.at(x, y) - back.entries.data());
				back.entries[at] = {static_cast<std::uint16_t>(kFullHeart + t % 2 + kTileRow * (t / 2)), false, false,
									back.entries[at].palette};
			}
		}
		drawLayer(out, back, art.backTiles, art.backColors.colors, kScreenWidth);
	} else {
		drawLayer(out, art.back, art.backTiles, art.backColors.colors, contest ? kScreenWidth : 0);
	}
	const auto color = [&](std::size_t n) {
		const std::size_t c = kTextRow * kRowColors + n;
		return c < art.backColors.colors.size() ? art.backColors.colors[c] : std::uint16_t{0};
	};
	const Ink label{color(kLabelInk), color(kLabelShadow)}, value{color(kValueInk), color(kValueShadow)};
	if (look.font) {
		const formats::Font &font = *look.font;
		write(out, font, characters(art.labels.at(contest ? kContestTitle : kBattleTitle)), kTitleWindow, label,
			  Align::Centre);
		if (move) {
			const formats::move::Move &m = *move;
			if (contest) {
				write(out, font, characters(art.labels.at(kAppealLabel)), kAppealWindow, label, Align::Centre);
				const std::size_t entry = m.contestEffect + kContestDescriptionFrom;
				if (m.contestEffect < art.appeals.size() && entry < art.contestDescriptions.size()) {
					writeLines(out, font, withBreaks(art.contestDescriptions[entry]), kContestWindow, value);
				}
			} else {
				drawBattlePage(out, look, m, *shown, label, value);
			}
		}
		// The list: the rows in view, CANCEL last, each with its type or contest kind icon.
		const auto &moves = screen.moves();
		for (std::size_t i = 0; i < kMoveLearnRows; ++i) {
			const std::size_t row = screen.scroll() + i;
			const std::int32_t y = static_cast<std::int32_t>(kListWindow.y * kTile + kLine * static_cast<std::int32_t>(i));
			const Window w = kListWindow;
			if (row < moves.size()) {
				const std::uint16_t id = moves[row];
				if (id < art.names.size()) {
					writeLetters(out, font, characters(art.names[id]), w.x * kTile + kListTextX, y, value.letters,
								 value.shadow);
				}
				if (look.moves && id < look.moves->size()) {
					const formats::move::Move &m = (*look.moves)[id];
					const std::size_t icon = contest ? formats::move::typeCount + m.contestKind : m.type;
					if (icon < art.typeIcons.size()) {
						drawIcon(out, art, art.typeIcons[icon], kTypeX, kRowsY + kLine * static_cast<std::int32_t>(i));
					}
				}
			} else if (row == moves.size()) {
				writeLetters(out, font, characters(art.labels.at(kMoveLearnCancelEntry)), w.x * kTile + kListTextX, y,
							 value.letters, value.shadow);
			}
		}
	}
	// The sprites in the screen's colour rows: the arrows move all along; once a move or CANCEL is picked the scroll
	// arrows go and the cursor takes the second row.
	const bool browsing = screen.spritesBrowsing();
	const auto rowOf = [&](std::size_t r) {
		g2d::Palettes p;
		const auto at = [&](std::size_t n) {
			return art.spriteColors.colors.begin() +
				   static_cast<std::ptrdiff_t>(std::min(n * kRowColors, art.spriteColors.colors.size()));
		};
		p.colors.assign(at(r), at(r + 1));
		return p;
	};
	const g2d::Palettes arrows = rowOf(kBrowsingRow), cursor = rowOf(browsing ? kBrowsingRow : kPickedRow);
	const std::uint32_t t = (screen.frame() + kSpritePhase) / kSpriteTickFrames;
	drawSprite(out, art.pageArrows, arrows, 0, t, kLeftArrowX, kArrowY);
	drawSprite(out, art.pageArrows, arrows, 1, t, kRightArrowX, kArrowY);
	const std::size_t rows = screen.moves().size() + 1;
	if (browsing && screen.scroll() > 0) {
		drawSprite(out, art.scrollArrows, arrows, 0, t, kScrollX, kScrollUpY);
	}
	if (browsing && screen.scroll() + kMoveLearnRows < rows) {
		drawSprite(out, art.scrollArrows, arrows, 1, t, kScrollX, kScrollDownY);
	}
	const auto cursorRow = static_cast<std::int32_t>(screen.row() - screen.scroll());
	drawSprite(out, art.cursor, cursor, 0, 0, kCursorX, kRowsY + kLine * cursorRow);
	// The message box, whole for the prompt, and YES/NO.
	if (look.message && look.text) {
		const std::size_t letters = screen.whole() ? std::numeric_limits<std::size_t>::max() : screen.box().letters;
		render::Picture box =
			messagePicture(screen.text(), screen.box().page, *look.message, *look.text, screen.buffers(), {}, letters);
		pasteOpaque(out, box, kMessageBoxAt[0], kMessageBoxAt[1]);
	}
	// YES/NO's window and words take the message box's colours (palette 14; tools/harness/menu_move_learn.py's pictures).
	if (screen.answerCursor() && look.font && look.menu && look.text) {
		MenuArt menu = *look.menu;
		menu.windowColors = look.text->windowColors;
		pasteOpaque(out, yesNoPicture(menu, *look.font, look.yes, look.no, *screen.answerCursor(), kYesNoColumns),
					kYesNoX, kYesNoY);
	}
	// The fade darkens each colour in 16ths, on 5 bits.
	const std::uint8_t black = screen.black();
	for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
		for (std::size_t c = 0; c < render::kColorChannels; ++c) {
			const unsigned v = narrow8(out.rgba[i + c]);
			out.rgba[i + c] = widen5(v - (v * black) / kBlendFull);
		}
	}
	return out;
}

}  // namespace pt::apps
