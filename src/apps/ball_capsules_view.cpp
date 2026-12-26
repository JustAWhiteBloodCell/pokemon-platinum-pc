#include <algorithm>
#include <cmath>
#include <string>

#include "apps/ball_capsules.h"
#include "apps/menu_draw.h"
#include "apps/party_screen_contest.h"
#include "sim/mart.h"

namespace pt::apps {

namespace {

namespace g2d = formats::g2d;
using rom::Error;
using rom::Result;

constexpr char kArchive[] = "application/custom_ball/data/cb_data.narc";
constexpr std::uint16_t kTextBank = 8;
constexpr std::uint16_t kFirstPrompt = 34, kAgainPrompt = 29, kAskEntry = 42, kSetEntry = 129;
constexpr std::uint16_t kSetRow = 166, kCancelRow = 152;
constexpr std::size_t kPrintFont = 1, kPlateFont = 2;

struct LayerMembers {
	std::size_t tiles, map;
};
constexpr LayerMembers kGrid{0x10C, 0x11C}, kStage{0x10D, 0x11D}, kBall{0x10B, 0x11B}, kPanel{0x10B, 0x11A};
constexpr std::size_t kUpperColors = 0x120, kLowerColors = 0x11F, kCountColors = 0x126;
struct SpriteMembers {
	std::size_t tiles, cells, colors;
};
constexpr SpriteMembers kCapsuleSet{0x10A, 0xAE, 0x11E}, kCursorSet{0x113, 0xB3, 0x123}, kBackSet{0x111, 0xB1, 0x122},
	kOnSet{0x112, 0xB2, 0x122}, kPreviewSet{0x110, 0xB0, 0x122}, kPlateSet{0x10E, 0xAF, 0x122}, kCornerSet{0x109, 0xAD, 0x122};
constexpr std::size_t kCornerTurns = 0x51, kListCells = 0xB4, kPlacedCells = 0x5D, kSealColors = 0x125;

// Places, in a screen's pixels.
constexpr std::int32_t kGridX = 40, kGridY = 27, kGridStepX = 56, kGridStepY = 53, kGridHalf = 25;
constexpr std::int32_t kIconLeft = 16, kIconDown = 12;
constexpr std::int32_t kTile = 8, kRowHeight = 16;
constexpr std::int32_t kMenuX = 160, kMenuBottom = 160;  // the menu's frame: its left, and what it stands on
constexpr std::uint32_t kMenuColumns = 9;
constexpr std::int32_t kBallRight = 56, kBallUp = 16;  // from the design's place under the grid to the editor's
constexpr std::array<std::int32_t, 2> kCellX{19, 75}, kCountRight{49, 105};
constexpr std::array<std::int32_t, 4> kCellY{22, 46, 70, 94};
constexpr std::int32_t kBoxLeft = 25;  // a count's window, from its digits' right end
constexpr std::int32_t kCountUp = 6;  // a count's top, from its cell's middle
constexpr std::int32_t kCellTouch = 8;
constexpr std::array<std::array<std::int32_t, 2>, 4> kCorners{{{136, 16}, {240, 16}, {136, 128}, {240, 128}}};
struct Button {
	std::int32_t x, y, left, top, right, bottom;
};
constexpr std::array<Button, static_cast<std::size_t>(CapsuleButton::Count)> kButtons{
	{{27, 124, 14, 114, 40, 134}, {67, 124, 54, 114, 80, 134}, {32, 171, 16, 159, 48, 183}, {104, 171, 76, 159, 132, 183},
	 {192, 171, 164, 159, 220, 183}}};
constexpr std::int32_t kPlateWordY = 165;
constexpr std::int32_t kStageX = 192, kStageY = 48;
constexpr std::size_t kInk = 1, kShadow = 2, kGrey = 13, kPaper = 15;
constexpr std::int32_t kSayTop = 160;  // the two-line window's frame
constexpr std::int32_t kSayX = 16, kSayY = 168;

template <typename T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

Result<CapsuleLayer> layerOf(const fs::Tree &tree, LayerMembers n) {
	auto tiles = member(tree, n.tiles, g2d::readTiles);
	auto map = tiles ? member(tree, n.map, g2d::readScreen) : std::unexpected(tiles.error());
	if (!map) {
		return std::unexpected(map.error());
	}
	return CapsuleLayer{std::move(*tiles), std::move(*map)};
}

Result<CapsuleSprite> spriteOf(const fs::Tree &tree, SpriteMembers n) {
	auto tiles = member(tree, n.tiles, g2d::readTiles);
	auto cells = tiles ? member(tree, n.cells, g2d::readCells) : std::unexpected(tiles.error());
	auto colors = cells ? member(tree, n.colors, g2d::readPalettes) : std::unexpected(cells.error());
	if (!colors) {
		return std::unexpected(colors.error());
	}
	return CapsuleSprite{std::move(*tiles), std::move(*cells), std::move(*colors)};
}

Result<std::vector<formats::Message>> bankOf(const fs::Tree &tree, std::uint16_t n, std::size_t glyphs, std::size_t least) {
	auto bytes = tree.member(kBankArchive, n);
	auto bank = bytes ? formats::readBank(*bytes, glyphs) : std::unexpected(Error{bytes.error().message});
	if (!bank || bank->size() < least) {
		return std::unexpected(Error{"the Ball Capsules: bank " + std::to_string(n) + " does not read"});
	}
	return bank;
}

Result<formats::Font> fontOf(const fs::Tree &tree, std::size_t n) {
	auto bytes = tree.member(kFontArchive, n);
	return bytes ? formats::readFont(*bytes) : std::unexpected(Error{bytes.error().message});
}

// Each seal's picture and name, by the ARM9 code's table.
Result<void> readSeals(const fs::Tree &tree, std::size_t glyphs, CapsuleArt &art) {
	const std::uint32_t ram = tree.image().header().arm9.ramAddress;
	constexpr std::size_t kRow = sim::mart::kSealRow;
	auto table = sim::mart::kSealTable < ram
					 ? std::unexpected(Error{"the seals' table lies before the ARM9 code"})
					 : rom::codeAt(tree.image(), {std::nullopt, sim::mart::kSealTable - ram}, kRow * sim::mart::kSealRecords);
	auto names = table ? bankOf(tree, sim::mart::kSealNames, glyphs, 1) : std::unexpected(table.error());
	if (!names) {
		return std::unexpected(names.error());
	}
	art.seals.resize(sim::mart::kSealRecords);
	art.sealNames.resize(sim::mart::kSealRecords);
	for (std::size_t id = 1; id < sim::mart::kSealRecords; ++id) {
		const std::size_t at = kRow * id;
		auto tiles = member(tree, static_cast<std::size_t>((*table)[at] | (*table)[at + 1] << 8), g2d::readTiles);
		if (!tiles) {
			return std::unexpected(tiles.error());
		}
		art.seals[id] = std::move(*tiles);
		if (const std::size_t name = (*table)[at + sim::mart::kSealNameAt]; name < names->size()) {
			art.sealNames[id] = characters((*names)[name]);
		}
	}
	return {};
}

void drawSprite(render::Picture &out, const CapsuleSprite &s, std::size_t cell, std::int32_t x, std::int32_t y) {
	drawCellAt(out, s.cells, cell, s.tiles, s.colors, x, y);
}

render::Picture clear(std::uint32_t width, std::uint32_t height) {
	return {{width, height}, std::vector<std::uint8_t>(std::size_t{width} * height * render::kRgbaBytes)};
}

void write(render::Picture &out, const CapsuleLook &look, std::span<const std::uint16_t> codes, std::int64_t x,
		   std::int64_t y) {
	const auto &colors = look.party->box.windowColors;
	writeLetters(out, look.art->font, codes, x, y, colors[kInk], colors[kShadow]);
}

// The message box with a window of two lines of tiles: the four-line box without its middle.
void drawSay(render::Picture &out, const CapsuleLook &look, std::span<const std::uint16_t> codes) {
	const render::Picture box = messagePicture({}, 0, look.party->font, look.party->box);
	constexpr std::uint32_t kTopRows = 24, kEdge = 8;
	const std::size_t row = std::size_t{box.extent.width} * render::kRgbaBytes;
	const std::span<const std::uint8_t> pixels(box.rgba);
	pasteOpaque(out, pixels.first(row * kTopRows), box.extent.width, kTopRows, 0, kSayTop);
	pasteOpaque(out, pixels.last(row * kEdge), box.extent.width, kEdge, 0, kSayTop + kTopRows);
	write(out, look, codes, kSayX, kSayY);
}

// A plate's word: this font's letters have an outline, its value 3, beside the letter and its shade.
void drawPlateWord(render::Picture &out, const formats::Font &font, std::span<const std::uint16_t> codes,
				   std::int64_t middle, const std::array<std::uint16_t, kRowColors> &colors) {
	constexpr int kCell = formats::Font::cell;
	const std::array<std::uint16_t, 4> shades{0, colors[kPaper], colors[kGrey], colors[kShadow]};
	std::int64_t x = middle - lettersWidth(font, codes) / 2;
	for (const std::uint16_t code : codes) {
		if (code < 1 || code > font.glyphs.size()) {
			continue;
		}
		const auto &glyph = font.glyphs[code - 1u];
		for (int n = 0; n < kCell * kCell; ++n) {
			if (const std::uint8_t v = glyph[static_cast<std::size_t>(n)]; v != 0) {
				putPixel15(out, x + n % kCell, kPlateWordY + n / kCell, shades[v]);
			}
		}
		x += lettersWidth(font, std::span(&code, 1));
	}
}

void drawCount(render::Picture &out, const CapsuleArt &art, std::uint8_t count, std::int32_t right, std::int32_t y) {
	const auto codes = numberCodes(count);
	if (art.countColors.size() > kShadow) {
		writeLetters(out, art.font, codes, right - lettersWidth(art.font, codes), y, art.countColors[kInk],
					 art.countColors[kShadow]);
	}
}

// A corner's mark, turned over for the right and the lower ones.
void drawCorner(render::Picture &out, const CapsuleSprite &s, std::size_t cell, std::size_t corner) {
	constexpr std::int32_t kHalf = 32;
	render::Picture mark = clear(2 * kHalf, 2 * kHalf), turned = mark;
	drawSprite(mark, s, cell, kHalf, kHalf);
	const bool right = corner % 2 == 1, lower = corner / 2 == 1;
	for (std::uint32_t y = 0; y < mark.extent.height; ++y) {
		for (std::uint32_t x = 0; x < mark.extent.width; ++x) {
			// The marks point up and right as they are stored.
			const std::uint32_t fx = right ? x : mark.extent.width - 1 - x, fy = lower ? mark.extent.height - 1 - y : y;
			const std::size_t from = std::size_t{y} * mark.extent.width + x, to = std::size_t{fy} * mark.extent.width + fx;
			std::copy_n(&mark.rgba[from * render::kRgbaBytes], render::kRgbaBytes, &turned.rgba[to * render::kRgbaBytes]);
		}
	}
	pasteOpaque(out, turned, kCorners[corner][0] - kHalf, kCorners[corner][1] - kHalf);
}

// The capsule's layer at its place in the editor; it goes round the DS's 256 x 256 map.
void drawBall(render::Picture &out, const CapsuleArt &art) {
	constexpr std::int32_t kMap = 256;
	render::Picture map = clear(kMap, kMap);
	drawLayer(map, art.ball.map, art.ball.tiles, art.lowerColors);
	for (const std::int32_t x : {kBallRight, kBallRight - kMap}) {
		for (const std::int32_t y : {-kBallUp, kMap - kBallUp}) {
			pasteOpaque(out, map, x, y);
		}
	}
}

// An empty cell shows no box for a count: the panel's own colour, from beside it.
void coverBox(render::Picture &out, std::int32_t left, std::int32_t top) {
	constexpr std::int32_t kWide = 32, kHigh = 16;
	const auto at = [](std::int32_t x, std::int32_t y) {
		return static_cast<std::size_t>(y * static_cast<std::int32_t>(kScreenWidth) + x) * render::kRgbaBytes;
	};
	std::array<std::uint8_t, render::kRgbaBytes> color{};
	std::copy_n(&out.rgba[at(left, top)], color.size(), color.begin());
	for (std::int32_t y = top; y < top + kHigh; ++y) {
		for (std::int32_t x = left; x < left + kWide; ++x) {
			std::ranges::copy(color, &out.rgba[at(x, y)]);
		}
	}
}

// The keys' arrow: ours, a black edge round white.
void drawPen(render::Picture &out, std::array<int, 2> at) {
	constexpr std::uint16_t kBlack = 0, kWhite = 0x7FFF;
	constexpr int kLength = 11;
	for (int y = 0; y < kLength; ++y) {
		for (int x = 0; x <= std::min(y, kLength - 1 - y / 3); ++x) {
			const bool edge = x == 0 || x == y || y == kLength - 1;
			putPixel15(out, at[0] + x, at[1] + y, edge ? kBlack : kWhite);
		}
	}
}

bool inside(const Button &b, std::array<int, 2> p) {
	return p[0] >= b.left && p[0] < b.right && p[1] >= b.top && p[1] < b.bottom;
}

}  // namespace

Result<CapsuleArt> readCapsuleArt(const fs::Tree &tree, std::size_t glyphs) {
	CapsuleArt art;
	std::optional<Error> bad;
	const auto take = [&](auto &to, auto read) {
		if (bad) {
			return;
		}
		if (read) {
			to = std::move(*read);
		} else {
			bad = Error{read.error().message};
		}
	};
	const auto colors = [&](std::size_t n) {
		return member(tree, n, g2d::readPalettes).transform([](g2d::Palettes p) { return std::move(p.colors); });
	};
	take(art.grid, layerOf(tree, kGrid));
	take(art.stage, layerOf(tree, kStage));
	take(art.ball, layerOf(tree, kBall));
	take(art.panel, layerOf(tree, kPanel));
	take(art.upperColors, colors(kUpperColors));
	take(art.lowerColors, colors(kLowerColors));
	take(art.countColors, colors(kCountColors));
	take(art.capsules, spriteOf(tree, kCapsuleSet));
	take(art.cursors, spriteOf(tree, kCursorSet));
	take(art.back, spriteOf(tree, kBackSet));
	take(art.on, spriteOf(tree, kOnSet));
	take(art.preview, spriteOf(tree, kPreviewSet));
	take(art.plates, spriteOf(tree, kPlateSet));
	take(art.corners, spriteOf(tree, kCornerSet));
	take(art.cornerTurns, member(tree, kCornerTurns, g2d::readAnimations));
	take(art.listCells, member(tree, kListCells, g2d::readCells));
	take(art.placedCells, member(tree, kPlacedCells, g2d::readCells));
	take(art.sealColors, member(tree, kSealColors, g2d::readPalettes));
	take(art.texts, bankOf(tree, kTextBank, glyphs, static_cast<std::size_t>(CapsuleEntry::Count)));
	take(art.font, fontOf(tree, kPrintFont));
	take(art.plateFont, fontOf(tree, kPlateFont));
	std::vector<formats::Message> party;
	take(party, bankOf(tree, kPartyBank, glyphs, kSetRow + 1u));
	if (!bad && (art.cornerTurns.sequences.empty() || art.cornerTurns.sequences.front().frames.empty())) {
		bad = Error{"the Ball Capsules: the corners' marks have no sequence"};
	}
	if (bad) {
		return std::unexpected(*bad);
	}
	art.partyFirst = characters(party[kFirstPrompt]);
	art.partyAgain = characters(party[kAgainPrompt]);
	art.set = characters(party[kSetRow]);
	art.cancel = characters(party[kCancelRow]);
	art.partyAsk = std::move(party[kAskEntry]);
	art.partySet = std::move(party[kSetEntry]);
	if (auto seals = readSeals(tree, glyphs, art); !seals) {
		return std::unexpected(seals.error());
	}
	return art;
}

std::optional<std::size_t> capsuleAt(std::array<int, 2> pixel) {
	for (std::size_t n = 0; n < formats::kBallCapsules; ++n) {
		const auto x = kGridX + kGridStepX * static_cast<int>(n % kCapsuleColumns);
		const auto y = kGridY + kGridStepY * static_cast<int>(n / kCapsuleColumns);
		if (std::abs(pixel[0] - x) < kGridHalf && std::abs(pixel[1] - y) < kGridHalf) {
			return n;
		}
	}
	return std::nullopt;
}

std::array<int, 2> capsuleMenuAt(std::size_t rows) {
	return {kMenuX, kMenuBottom - 2 * kTile - kRowHeight * static_cast<int>(rows)};
}

render::Picture capsuleGridPicture(const CapsuleLook &look, const CapsuleGrid &grid) {
	const CapsuleArt &art = *look.art;
	render::Picture out = blackScreen();
	drawLayer(out, art.grid.map, art.grid.tiles, art.upperColors);
	const auto at = [](std::size_t n) {
		return std::array{kGridX + kGridStepX * static_cast<std::int32_t>(n % kCapsuleColumns),
						  kGridY + kGridStepY * static_cast<std::int32_t>(n / kCapsuleColumns)};
	};
	for (std::size_t n = 0; n < formats::kBallCapsules; ++n) {
		drawSprite(out, art.capsules, grid.sealed[n] ? 1 : 0, at(n)[0], at(n)[1]);
	}
	for (std::size_t n = 0; n < formats::kBallCapsules; ++n) {
		if (grid.icons[n] != nullptr) {
			drawPartyIcon(out, *look.party, *grid.icons[n], 0, at(n)[0] - kIconLeft, at(n)[1] + kIconDown);
		}
	}
	if (grid.shifting) {
		drawSprite(out, art.cursors, 1, at(*grid.shifting)[0], at(*grid.shifting)[1]);
	}
	drawSprite(out, art.cursors, 0, at(grid.cursor)[0], at(grid.cursor)[1]);
	drawSay(out, look, grid.says ? characters(art.text(*grid.says)) : std::vector<std::uint16_t>{});
	if (!grid.rows.empty()) {
		const auto [x, y] = capsuleMenuAt(grid.rows.size());
		pasteOpaque(out, menuWindow(*look.menu, kMenuColumns, static_cast<std::uint32_t>(2 * grid.rows.size())), x, y);
		for (std::size_t n = 0; n < grid.rows.size(); ++n) {
			const std::int64_t top = y + kTile + kRowHeight * static_cast<std::int64_t>(n);
			write(out, look, characters(art.text(grid.rows[n])), x + 2 * kTile, top);
			if (n == grid.row) {
				write(out, look, std::array{kMenuCursor}, x + kTile, top);
			}
		}
	}
	return out;
}

std::optional<CapsuleButton> capsuleButtonAt(std::array<int, 2> pixel) {
	const auto found = std::ranges::find_if(kButtons, [&](const Button &b) { return inside(b, pixel); });
	return found == kButtons.end() ? std::nullopt : std::optional(static_cast<CapsuleButton>(found - kButtons.begin()));
}

std::optional<std::size_t> sealCellAt(std::array<int, 2> pixel) {
	for (std::size_t n = 0; n < kSealCells; ++n) {
		const int dx = pixel[0] - kCellX[n % 2], dy = pixel[1] - kCellY[n / 2];
		if (dx >= -kCellTouch && dx < kCellTouch && dy >= -kCellTouch && dy < kCellTouch) {
			return n;
		}
	}
	return std::nullopt;
}

render::Picture capsuleEditorPicture(const CapsuleLook &look, const CapsuleEditor &editor) {
	const CapsuleArt &art = *look.art;
	render::Picture out = blackScreen();
	drawBall(out, art);
	drawLayer(out, art.panel.map, art.panel.tiles, art.lowerColors);
	const auto seal = [&](std::uint8_t id, const g2d::Cells &cells, std::int32_t x, std::int32_t y) {
		if (id < art.seals.size() && art.seals[id]) {
			drawCellAt(out, cells, 0, *art.seals[id], art.sealColors, x, y);
		}
	};
	for (std::size_t n = 0; n < kSealCells; ++n) {
		if (editor.cells[n] != 0) {
			seal(editor.cells[n], art.listCells, kCellX[n % 2], kCellY[n / 2]);
			drawCount(out, art, editor.counts[n], kCountRight[n % 2], kCellY[n / 2] - kCountUp);
		} else {
			coverBox(out, kCountRight[n % 2] - kBoxLeft, kCellY[n / 2] - kCountUp);
		}
	}
	const std::size_t turn = cellAfter(art.cornerTurns.sequences.front(), editor.frames);
	for (std::size_t corner = 0; corner < kCorners.size(); ++corner) {
		drawCorner(out, art.corners, turn, corner);
	}
	const std::array<const CapsuleSprite *, kButtons.size()> sprites{&art.back, &art.on, &art.preview, &art.plates,
																	 &art.plates};
	for (std::size_t n = 0; n < kButtons.size(); ++n) {
		const bool pressed = editor.pressed && static_cast<std::size_t>(*editor.pressed) == n;
		drawSprite(out, *sprites[n], pressed ? 2 : 0, kButtons[n].x, kButtons[n].y);
	}
	for (const auto &[button, entry] : {std::pair{CapsuleButton::Confirm, CapsuleEntry::Confirm},
										std::pair{CapsuleButton::Cancel, CapsuleEntry::Cancel}}) {
		const auto codes = characters(art.text(entry));
		const auto &colors = look.party->box.windowColors;
		drawPlateWord(out, art.plateFont, codes, kButtons[static_cast<std::size_t>(button)].x, colors);
	}
	for (std::size_t n = formats::kCapsuleSeals; n-- > 0;) {
		const std::size_t at = editor.edit->front[n] * formats::kSealBytes;
		seal(editor.edit->design[at], art.placedCells, editor.edit->design[at + 1], editor.edit->design[at + 2]);
	}
	if (editor.asks) {
		constexpr std::uint32_t kHalfDark = 10;
		darken(out, kHalfDark);
		const render::Picture box = messagePicture(art.text(CapsuleEntry::QuitIt), 0, art.font, look.party->box);
		pasteOpaque(out, box, kMessageBoxAt[0], kMessageBoxAt[1]);
		const render::Picture answers = yesNoPicture(*look.menu, look.party->font, *look.yes, *look.no, *editor.asks);
		pasteOpaque(out, answers, kYesNoAt[0], kYesNoAt[1]);
	} else if (editor.says) {
		drawSay(out, look, characters(art.text(*editor.says)));
	} else if (editor.name != 0 && editor.name < art.sealNames.size()) {
		drawSay(out, look, art.sealNames[editor.name]);
	}
	if (editor.pen && !editor.asks) {
		drawPen(out, *editor.pen);
	}
	return out;
}

render::Picture capsuleStagePicture(const CapsuleLook &look, const assets::PokemonSprite *member, int size) {
	const CapsuleArt &art = *look.art;
	render::Picture out = blackScreen();
	drawLayer(out, art.stage.map, art.stage.tiles, art.upperColors);
	if (member != nullptr && size > 0) {
		constexpr int kFull = 256;
		const auto wide = static_cast<int>(member->picture.width), high = static_cast<int>(member->picture.height);
		const int half = wide / 2 * size / kFull, top = kStageY + member->height;
		const auto side = static_cast<std::uint32_t>(std::max(2 * half, 1));
		render::Picture grown = clear(side, side);
		for (int y = 0; y < 2 * half; ++y) {
			for (int x = 0; x < 2 * half; ++x) {
				const int sx = std::min(x * kFull / size, wide - 1), sy = std::min(y * kFull / size, high - 1);
				const auto from = static_cast<std::size_t>(sy * wide + sx), to = static_cast<std::size_t>(y * 2 * half + x);
				std::copy_n(&member->picture.rgba[from * render::kRgbaBytes], render::kRgbaBytes,
							&grown.rgba[to * render::kRgbaBytes]);
			}
		}
		pasteOpaque(out, grown, kStageX - half, top - half);
	}
	drawSay(out, look, characters(art.text(CapsuleEntry::Shows)));
	return out;
}

void drawCapsuleAsk(render::Picture &out, const CapsuleLook &look, std::size_t row) {
	const MessageWindow window{.column = 2, .width = kDoWhatColumns};
	pasteOpaque(out, messagePicture(look.art->partyAsk, 0, look.party->font, look.party->box, {}, window), kMessageBoxAt[0],
				kMessageBoxAt[1]);
	const std::vector<std::vector<std::uint16_t>> rows{look.art->set, look.art->cancel};
	const render::Picture menu = contestMenuPicture(*look.menu, *look.party, rows, static_cast<std::uint8_t>(row));
	pasteOpaque(out, menu, std::int64_t{kScreenWidth} - menu.extent.width, std::int64_t{kScreenHeight} - menu.extent.height);
}

void drawCapsuleSet(render::Picture &out, const CapsuleLook &look) {
	const render::Picture box = messagePicture(look.art->partySet, 0, look.party->font, look.party->box);
	pasteOpaque(out, box, kMessageBoxAt[0], kMessageBoxAt[1]);
}

}  // namespace pt::apps
