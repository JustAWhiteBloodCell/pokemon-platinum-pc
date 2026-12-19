#include "apps/pocket_screen.h"

#include <algorithm>
#include <cstdlib>
#include <string>

#include "apps/menu_draw.h"
#include "apps/pointing.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

constexpr char kArchive[] = "graphic/pl_bag_gra.narc";
constexpr char kItemIcons[] = "itemtool/itemdata/item_icon.narc";
constexpr rom::CodeTable kItemIconTable{std::nullopt, 0xF0CC4};
constexpr std::uint32_t kItemIconEntry = 8;
constexpr std::size_t kColorRow = 16;  // colours in a row

template <class T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

Result<PocketArt::Sprite> sprite(const fs::Tree &tree, std::size_t cells, std::size_t tiles, std::size_t needed) {
	auto c = member<formats::g2d::Cells>(tree, cells, formats::g2d::readCells);
	auto t = member<formats::g2d::Tiles>(tree, tiles, formats::g2d::readTiles);
	if (!c || !t) {
		return std::unexpected(!c ? c.error() : t.error());
	}
	if (c->cells.size() < needed) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(cells) + ": fewer than " +
									std::to_string(needed) + " cells"});
	}
	return PocketArt::Sprite{std::move(*c), std::move(*t)};
}

Result<std::vector<formats::Message>> bank(const fs::Tree &tree, std::uint16_t n, std::size_t glyphs, std::size_t needed) {
	auto file = tree.member("msgdata/pl_msg.narc", n);
	auto out = file ? formats::readBank(*file, glyphs) : std::unexpected(Error{file.error().message});
	if (out && out->size() < needed) {
		return std::unexpected(Error{"bank " + std::to_string(n) + ": fewer than " + std::to_string(needed) + " messages"});
	}
	return out;
}

// The place fitted to a list of `length` rows: the cursor on an item or CLOSE BAG, the list shown no further than its
// end.
PocketPlace fit(PocketPlace place, std::uint16_t length) {
	const std::uint16_t last = static_cast<std::uint16_t>(length - 2);  // CLOSE BAG
	const std::uint16_t maxScroll = length > kPocketRowsShown ? static_cast<std::uint16_t>(length - kPocketRowsShown) : 0;
	place.scroll = static_cast<std::uint8_t>(std::min<std::uint16_t>(place.scroll, maxScroll));
	place.row = static_cast<std::uint8_t>(std::clamp<int>(place.row, 1, std::min<int>(kPocketRowsShown - 1, last - place.scroll)));
	return place;
}

}  // namespace

PocketScreen openPocketScreen(const PocketMemory &memory, const sim::bag::Bag &bag) {
	PocketScreen out;
	out.at.pocket = memory.pocket < kPocketCount ? memory.pocket : 0;
	for (std::size_t p = 0; p < kPocketCount; ++p) {
		out.at.places[p] = fit(memory.places[p], pocketListLength(bag[p].size()));
	}
	return out;
}

input::Actions pointedPocket(PocketScreen &screen, const sim::bag::Bag &bag, input::Actions pressed,
							 const input::Pointer &pointer) {
	using input::Action;
	using pointing::Spot;
	screen.sounds.clear();
	const auto at = pointing::pixel(pointer);
	if (!pointer.clicked || !at) {
		return pressed;
	}
	// Where the screen draws them (pocket-screen.md, The picture): the list's window at tile (14, 0), rows 16 apart;
	// pocket k's 10 x 10 icon at (7 + 11k, 91); the arrows' cells centred on (1, 96) and (99, 96).
	constexpr int kListLeft = 112, kListWidth = 136, kRowHeight = 16;
	constexpr int kIconLeft = 7, kIconStep = 11, kIconTop = 91, kIconSize = 10, kArrowHalf = 8;
	constexpr Spot kLeftArrow{1 - kArrowHalf, 96 - kArrowHalf, 2 * kArrowHalf, 2 * kArrowHalf};
	constexpr Spot kRightArrow{99 - kArrowHalf, 96 - kArrowHalf, 2 * kArrowHalf, 2 * kArrowHalf};
	const auto walk = [&](Action a, int times) {
		std::vector<std::uint16_t> heard;
		for (int k = 0; k < times; ++k) {
			(void)stepPocketScreen(screen, bag, pointing::with({}, a));
			heard.insert(heard.end(), screen.sounds.begin(), screen.sounds.end());
		}
		screen.sounds = std::move(heard);
	};
	if (kLeftArrow.has(*at) && !screen.onePocket) {
		return pointing::with(pressed, Action::Left);
	}
	if (kRightArrow.has(*at) && !screen.onePocket) {
		return pointing::with(pressed, Action::Right);
	}
	for (int k = 0; k < kPocketCount && !screen.onePocket; ++k) {
		if (Spot{kIconLeft + kIconStep * k, kIconTop, kIconSize, kIconSize}.has(*at)) {
			walk(Action::Right, (k - screen.at.pocket + kPocketCount) % kPocketCount);
			return pressed;
		}
	}
	if ((*at)[0] < kListLeft || (*at)[0] >= kListLeft + kListWidth) {
		return pressed;
	}
	const PocketPlace &place = screen.at.places[screen.at.pocket];
	const int row = (*at)[1] / kRowHeight;
	const int index = place.scroll + row;
	const int last = pocketListLength(bag[screen.at.pocket].size()) - 2;  // CLOSE BAG
	if (row >= kPocketRowsShown || index < 1 || index > last) {
		return pressed;
	}
	if (row == place.row) {
		return pointing::with(pressed, Action::Confirm);
	}
	const int from = pocketIndex(place);
	walk(index > from ? Action::Down : Action::Up, std::abs(index - from));
	return pressed;
}

std::optional<std::uint16_t> stepPocketScreen(PocketScreen &screen, const sim::bag::Bag &bag, const input::Actions &pressed) {
	using input::Action;
	screen.sounds.clear();
	const std::uint8_t pocket = screen.at.pocket;
	const auto &items = bag[pocket];
	const std::uint16_t length = pocketListLength(items.size());
	PocketPlace &place = screen.at.places[pocket];
	if (input::has(pressed, Action::Cancel)) {
		screen.sounds.push_back(kPocketChoiceSound);
		screen.closed = true;
		return std::nullopt;
	}
	if (input::has(pressed, Action::Confirm)) {
		screen.sounds.push_back(kPocketChoiceSound);
		const std::uint16_t index = pocketIndex(place);
		if (index >= 1 && index <= items.size()) {
			return items[index - 1].item;
		}
		screen.closed = true;
		return std::nullopt;
	}
	const bool up = input::has(pressed, Action::Up), down = input::has(pressed, Action::Down);
	if (up != down) {
		const PocketPlace before = place;
		const std::uint16_t index = pocketIndex(place);
		if (down && index + 1 <= length - 2) {
			if (place.row < kPocketRowsShown - 1 - kPocketMargin || place.scroll + kPocketRowsShown >= length) {
				++place.row;
			} else {
				++place.scroll;
			}
		} else if (up && index > 1) {
			if (place.row > kPocketMargin || place.scroll == 0) {
				--place.row;
			} else {
				--place.scroll;
			}
		}
		if (place != before) {
			screen.sounds.push_back(kPocketCursorSounds[screen.turn]);
			screen.turn = static_cast<std::uint8_t>((screen.turn + 1) % kPocketCursorSounds.size());
		}
		return std::nullopt;
	}
	const bool left = input::has(pressed, Action::Left), right = input::has(pressed, Action::Right);
	if (left != right && !screen.onePocket) {
		screen.at.pocket = static_cast<std::uint8_t>((pocket + (right ? 1 : kPocketCount - 1)) % kPocketCount);
		screen.sounds.push_back(kPocketSound);
	}
	return std::nullopt;
}

Result<PocketArt> readPocketArt(const fs::Tree &tree) {
	auto tiles = member<formats::g2d::Tiles>(tree, 11, formats::g2d::readTiles);
	auto colors = member<formats::g2d::Palettes>(tree, 12, formats::g2d::readPalettes);
	auto back = member<formats::g2d::Screen>(tree, 13, formats::g2d::readScreen);
	auto front = member<formats::g2d::Screen>(tree, 14, formats::g2d::readScreen);
	auto row13 = member<formats::g2d::Palettes>(tree, 22, formats::g2d::readPalettes);
	if (!tiles || !colors || !back || !front || !row13) {
		return std::unexpected(!tiles ? tiles.error() : !colors ? colors.error() : !back ? back.error() : !front ? front.error() : row13.error());
	}
	if (colors->colors.size() < 16 * 14 || row13->colors.size() < 16) {
		return std::unexpected(Error{std::string(kArchive) + ": members 12 and 22 hold too few colours"});
	}
	std::vector<std::uint16_t> all = colors->colors;
	std::copy_n(row13->colors.begin(), 16, all.begin() + 16 * 13);
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	if (!font) {
		return std::unexpected(Error{"the bag's font: " + font.error().message});
	}
	auto words = bank(tree, kBagBank, font->glyphs.size(), std::size_t{kCloseTextEntry} + 1);
	auto pockets = bank(tree, kPocketNameBank, font->glyphs.size(), kPocketCount);
	auto names = bank(tree, kItemNameBank, font->glyphs.size(), 1);
	auto descriptions = bank(tree, kItemTextBank, font->glyphs.size(), 1);
	if (!words || !pockets || !names || !descriptions) {
		return std::unexpected(Error{"the bag's words: " + (!words ? words.error() : !pockets ? pockets.error()
																: !names ? names.error() : descriptions.error()).message});
	}
	auto boy = sprite(tree, 1, 2, kPocketCount);
	auto girl = sprite(tree, 5, 6, kPocketCount);
	auto boyColors = member<formats::g2d::Palettes>(tree, 3, formats::g2d::readPalettes);
	auto girlColors = member<formats::g2d::Palettes>(tree, 7, formats::g2d::readPalettes);
	auto arrows = sprite(tree, 9, 10, 2);
	auto mark = sprite(tree, 24, 25, 1);
	auto bar = sprite(tree, 27, 28, 1);
	auto spriteColors = member<formats::g2d::Palettes>(tree, 20, formats::g2d::readPalettes);
	auto icons = member<formats::g2d::Tiles>(tree, 21, formats::g2d::readTiles);
	if (icons && icons->count() < 64) {
		icons = std::unexpected(Error{std::string(kArchive) + " member 21: fewer than 64 tiles"});
	}
	if (!icons) {
		return std::unexpected(icons.error());
	}
	auto numbersFile = tree.member("graphic/pl_font.narc", 4);
	auto numbers = numbersFile ? formats::g2d::readTiles(*numbersFile) : std::unexpected(Error{numbersFile.error().message});
	if (numbers && numbers->count() < kNumberMark + 2) {
		numbers = std::unexpected(Error{"graphic/pl_font.narc member 4: too few tiles"});
	}
	if (!numbers) {
		return std::unexpected(Error{"the bag's berry numbers: " + numbers.error().message});
	}
	auto cellsFile = tree.member(kItemIcons, 1);
	auto itemCells = cellsFile ? formats::g2d::readCells(*cellsFile) : std::unexpected(Error{cellsFile.error().message});
	if (!itemCells || itemCells->cells.empty()) {
		return std::unexpected(Error{std::string(kItemIcons) + " member 1: " + (itemCells ? std::string("no cells") : itemCells.error().message)});
	}
	const std::size_t itemCount = names->size();
	const auto code = rom::codeAt(tree.image(), kItemIconTable, itemCount * kItemIconEntry);
	if (!code) {
		return std::unexpected(Error{"the bag's item icon table: " + code.error().message});
	}
	const rom::Bytes table = *code;
	std::vector<std::array<std::uint16_t, 2>> itemIcons(itemCount);
	for (std::size_t i = 0; i < itemCount; ++i) {
		const auto word = [&](std::size_t at) {
			return static_cast<std::uint16_t>(table[i * kItemIconEntry + at] | table[i * kItemIconEntry + at + 1] << 8);
		};
		itemIcons[i] = {word(2), word(4)};
	}
	if (!boy || !girl || !boyColors || !girlColors || !arrows || !mark || !bar || !spriteColors) {
		return std::unexpected(!boy ? boy.error() : !girl ? girl.error() : !boyColors ? boyColors.error()
							   : !girlColors ? girlColors.error() : !arrows ? arrows.error() : !mark ? mark.error()
							   : !bar ? bar.error() : spriteColors.error());
	}
	return PocketArt{std::move(*tiles), std::move(all), std::move(*back), std::move(*front), std::move(*font),
					 characters((*words)[kTimesEntry]), characters((*words)[kCloseEntry]), (*words)[kCloseTextEntry], std::move(*pockets), std::move(*names),
					 std::move(*descriptions), {std::move(*boy), std::move(*girl)}, {std::move(*boyColors), std::move(*girlColors)},
					 std::move(*arrows), std::move(*mark), std::move(*bar), std::move(*spriteColors), std::move(*icons), std::move(*itemCells), std::move(itemIcons),
					 std::move(*numbers)};
}

Result<ItemIcon> readItemIcon(const fs::Tree &tree, const PocketArt &art, std::optional<std::uint16_t> item) {
	if (item && *item >= art.itemIcons.size()) {
		return std::unexpected(Error{"the bag: no icon for item " + std::to_string(*item)});
	}
	const std::array<std::uint16_t, 2> members = item ? art.itemIcons[*item] : kCloseIcon;
	auto tilesFile = tree.member(kItemIcons, members[0]);
	auto tiles = tilesFile ? formats::g2d::readTiles(*tilesFile) : std::unexpected(Error{tilesFile.error().message});
	auto colorsFile = tree.member(kItemIcons, members[1]);
	auto colors = colorsFile ? formats::g2d::readPalettes(*colorsFile) : std::unexpected(Error{colorsFile.error().message});
	if (!tiles || !colors) {
		return std::unexpected(Error{std::string(kItemIcons) + " members " + std::to_string(members[0]) + " and " +
									std::to_string(members[1]) + ": " + (!tiles ? tiles.error() : colors.error()).message});
	}
	return ItemIcon{std::move(*tiles), std::move(*colors)};
}

namespace {

// One 8 x 8 tile of the numbers' sheet at (x, y), its values 1 and 2 in `ink` and `shadow`.
void drawNumberTile(render::Picture &out, const formats::g2d::Tiles &tiles, std::size_t tile, std::int64_t x,
					std::int64_t y, std::uint16_t ink, std::uint16_t shadow) {
	for (unsigned ty = 0; ty < kTileSize; ++ty) {
		for (unsigned tx = 0; tx < kTileSize; ++tx) {
			const std::uint8_t v = tiles.pixel(tile, tx, ty);
			if (v == 1 || v == 2) {
				putPixel15(out, x + tx, y + ty, v == 1 ? ink : shadow);
			}
		}
	}
}

}  // namespace

void drawBerryNumber(render::Picture &out, const PocketArt &art, unsigned number, std::int64_t x, std::int64_t y,
					 std::uint16_t ink, std::uint16_t shadow) {
	constexpr unsigned kBase = 10;
	const std::int64_t top = y + kBerryNumberDrop;
	drawNumberTile(out, art.numbers, kNumberMark, x, top, ink, shadow);
	drawNumberTile(out, art.numbers, kNumberMark + 1, x + kTileSize, top, ink, shadow);
	drawNumberTile(out, art.numbers, number / kBase % kBase, x + kBerryDigitsX, top, ink, shadow);
	drawNumberTile(out, art.numbers, number % kBase, x + kBerryDigitsX + kTileSize, top, ink, shadow);
}

std::optional<std::uint16_t> shownItem(const sim::bag::Bag &bag, const PocketScreen &screen) {
	const std::uint8_t pocket = screen.at.pocket < kPocketCount ? screen.at.pocket : 0;
	const std::uint16_t index = pocketIndex(screen.at.places[pocket]);
	if (index >= 1 && index <= bag[pocket].size()) {
		return bag[pocket][index - 1].item;
	}
	return std::nullopt;
}

render::Picture pocketPicture(const PocketArt &art, const sim::bag::Bag &bag, const PocketScreen &screen, const ItemIcon *icon,
							  bool female, bool chosen) {
	render::Picture out{{256, 192}, std::vector<std::uint8_t>(std::size_t{256} * 192 * 4)};
	const auto backdrop = rgbaOf15(art.colors[0]);
	for (std::size_t i = 0; i < out.rgba.size(); i += 4) {
		std::ranges::copy(backdrop, out.rgba.begin() + static_cast<std::ptrdiff_t>(i));
	}
	drawLayer(out, art.back, art.tiles, art.colors);
	const auto color = [&](std::size_t row, std::size_t n) { return art.colors[row * 16 + n]; };
	const std::uint8_t pocket = screen.at.pocket < kPocketCount ? screen.at.pocket : 0;
	const auto &items = bag[pocket];
	const PocketPlace &place = screen.at.places[pocket];
	const std::int64_t wx = 14 * 8, wy = 0;
	for (std::uint8_t r = 0; r < kPocketRowsShown; ++r) {
		const std::size_t index = std::size_t{place.scroll} + r;
		const std::int64_t y = wy + 16 * r;
		if (index >= 1 && index <= items.size()) {
			const formats::ItemSlot &slot = items[index - 1];
			std::int64_t nameX = wx;
			if (pocket == static_cast<std::uint8_t>(formats::Pocket::berries) && slot.item > kBerryNumberBase) {
				drawBerryNumber(out, art, slot.item - kBerryNumberBase, wx, y, color(3, 1), color(3, 2));
				nameX += kBerryNameShift;
			}
			if (slot.item < art.names.size()) {
				writeLetters(out, art.font, characters(art.names[slot.item]), nameX, y, color(3, 1), color(3, 2));
			}
			if (pocket != static_cast<std::uint8_t>(formats::Pocket::key)) {  // key items show no count
				writeLetters(out, art.font, art.times, wx + 109, y, color(3, 1), color(3, 2));
				std::vector<std::uint16_t> codes;
				for (const char d : std::to_string(slot.count)) {
					codes.push_back(static_cast<std::uint16_t>(0x121 + (d - '0')));
				}
				writeLetters(out, art.font, codes, wx + 134 - lettersWidth(art.font, codes), y, color(3, 1), color(3, 2));
			}
		} else if (index == items.size() + 1) {
			writeLetters(out, art.font, art.close, wx, y, color(3, 1), color(3, 2));
		}
	}
	drawLayer(out, art.front, art.tiles, art.colors);
	const auto iconX = [&](std::uint8_t k) { return screen.onePocket ? kOnePocketIconX : std::int64_t{7} + 11 * k; };
	for (std::uint8_t k = 0; k < kPocketCount; ++k) {
		if (screen.onePocket && k != pocket) {
			continue;
		}
		const unsigned sx = 32u * k + (k == pocket ? 16u : 0u);
		for (unsigned y = 0; y < 10; ++y) {
			for (unsigned x = 0; x < 10; ++x) {
				const unsigned px = sx + x;
				const std::uint8_t v = art.icons.pixel((y / 8) * 32 + px / 8, px % 8, y % 8);
				if (v != 0) {
					putPixel15(out, iconX(k) + x, std::int64_t{91} + y, color(13, v));
				}
			}
		}
	}
	const std::vector<std::uint16_t> name = characters(art.pockets[pocket]);
	writeLetters(out, art.font, name, 50 - lettersWidth(art.font, name) / 2, 106, color(3, 1), color(3, 2));
	const std::uint16_t index = pocketIndex(place);
	const formats::Message *text = index == items.size() + 1 ? &art.closeText : nullptr;
	if (index >= 1 && index <= items.size() && items[index - 1].item < art.descriptions.size()) {
		text = &art.descriptions[items[index - 1].item];
	}
	if (text != nullptr && !chosen) {
		std::int64_t line = 0;
		std::vector<std::uint16_t> codes;
		const auto flush = [&] {
			writeLetters(out, art.font, codes, 40, 144 + 16 * line, 0x7FFF, 0x0000);
			codes.clear();
			++line;
		};
		for (const formats::Token &t : text->tokens) {
			if (t.kind == formats::Token::Kind::Character) {
				codes.push_back(t.code);
			} else if (t.kind == formats::Token::Kind::Layout && t.code == formats::text::newline) {
				flush();
			}
		}
		flush();
	}
	const PocketArt::Sprite &bagSprite = art.bags[female ? 1 : 0];
	drawCellAt(out, bagSprite.cells, kBagCells[pocket], bagSprite.tiles, art.bagColors[female ? 1 : 0], 48, 50);
	// While an item is chosen the bar and the mark take the colour row after their own.
	formats::g2d::Palettes marked = art.spriteColors;
	if (chosen && marked.colors.size() > kColorRow) {
		marked.colors.erase(marked.colors.begin(), marked.colors.begin() + kColorRow);
	}
	drawCellAt(out, art.bar.cells, 0, art.bar.tiles, marked, 177, 16 * place.row + 8);
	if (!screen.onePocket) {
		drawCellAt(out, art.arrows.cells, 1, art.arrows.tiles, art.spriteColors, 1, 96);
		drawCellAt(out, art.arrows.cells, 0, art.arrows.tiles, art.spriteColors, 99, 96);
	}
	drawCellAt(out, art.mark.cells, 0, art.mark.tiles, marked, static_cast<std::int32_t>(iconX(pocket) + 6), 97);
	if (icon != nullptr) {
		drawCellAt(out, art.itemCells, 0, icon->tiles, icon->colors, 22, 172);
	}
	return out;
}

}  // namespace pt::apps
