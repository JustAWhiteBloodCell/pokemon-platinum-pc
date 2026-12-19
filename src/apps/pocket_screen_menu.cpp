#include "apps/pocket_screen_menu.h"

#include <algorithm>
#include <limits>
#include <string>
#include <tuple>

#include "apps/menu_draw.h"
#include "apps/pointing.h"
#include "apps/pocket_screen.h"

namespace pt::apps {

namespace {


// Starts printing `message` with TRASH's buffers in the box.
void startPrinting(Trash &trash, const ItemMenuArt &art, TrashStage stage, const formats::Message &message,
				   std::uint8_t each) {
	trash.stage = stage;
	startBagPrinting(trash.print, lineBreaksOf(message, 0, trashBuffers(art, trash)), each);
}

std::optional<TrashEnd> stepCounter(Trash &trash, const ItemMenuArt &art, const input::Actions &pressed,
									std::uint8_t each) {
	using input::Action;
	if (input::has(pressed, Action::Cancel)) {
		trash.sounds.push_back(kPocketChoiceSound);
		return TrashEnd::Back;
	}
	if (input::has(pressed, Action::Confirm)) {
		trash.sounds.push_back(kPocketChoiceSound);
		startPrinting(trash, art, TrashStage::Asking, art.ask, each);
		return std::nullopt;
	}
	const std::uint16_t before = trash.count, most = trash.most;
	if (input::has(pressed, Action::Up)) {
		trash.count = static_cast<std::uint16_t>(trash.count >= most ? 1 : trash.count + 1);
	} else if (input::has(pressed, Action::Down)) {
		trash.count = static_cast<std::uint16_t>(trash.count <= 1 ? most : trash.count - 1);
	} else if (input::has(pressed, Action::Left)) {
		trash.count = static_cast<std::uint16_t>(trash.count > kCountStep ? trash.count - kCountStep : 1);
	} else if (input::has(pressed, Action::Right)) {
		trash.count = static_cast<std::uint16_t>(std::min<unsigned>(trash.count + kCountStep, most));
	}
	if (trash.count != before) {
		trash.sounds.push_back(kCountSound);
	}
	return std::nullopt;
}

std::optional<TrashEnd> stepYesNo(Trash &trash, const ItemMenuArt &art, const input::Actions &pressed,
								  std::uint8_t each) {
	using input::Action;
	constexpr std::uint8_t kYes = 0, kNo = 1;
	if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
		const std::uint8_t before = trash.cursor;
		trash.cursor = input::has(pressed, Action::Up) ? kYes : kNo;
		if (trash.cursor != before) {
			trash.sounds.push_back(kPocketChoiceSound);
		}
		return std::nullopt;
	}
	const bool yes = input::has(pressed, Action::Confirm) && trash.cursor == kYes;
	if (!yes && !input::has(pressed, Action::Confirm) && !input::has(pressed, Action::Cancel)) {
		return std::nullopt;
	}
	trash.sounds.push_back(kPocketChoiceSound);
	if (!yes) {
		return TrashEnd::Back;
	}
	startPrinting(trash, art, TrashStage::Thrown, art.thrown, each);
	return std::nullopt;
}

// The counter's arrows (shop_gra.narc's cells 5, tiles 4, colours 10).
rom::Result<std::pair<PocketArt::Sprite, formats::g2d::Palettes>> readArrows(const fs::Tree &tree) {
	constexpr char kShop[] = "graphic/shop_gra.narc";
	constexpr std::size_t kCells = 5, kTiles = 4, kColors = 10;
	auto cellBytes = tree.member(kShop, kCells);
	auto cells = cellBytes ? formats::g2d::readCells(*cellBytes) : std::unexpected(rom::Error{cellBytes.error().message});
	auto tileBytes = cells ? tree.member(kShop, kTiles) : std::unexpected(cells.error());
	auto tiles = tileBytes ? formats::g2d::readTiles(*tileBytes) : std::unexpected(rom::Error{tileBytes.error().message});
	auto colorBytes = tiles ? tree.member(kShop, kColors) : std::unexpected(tiles.error());
	auto colors = colorBytes ? formats::g2d::readPalettes(*colorBytes) : std::unexpected(rom::Error{colorBytes.error().message});
	if (!colors) {
		return std::unexpected(rom::Error{std::string(kShop) + ": " + colors.error().message});
	}
	if (cells->cells.empty()) {
		return std::unexpected(rom::Error{std::string(kShop) + " member 5: no cells"});
	}
	return std::pair{PocketArt::Sprite{std::move(*cells), std::move(*tiles)}, std::move(*colors)};
}

}  // namespace

void startBagPrinting(BagPrinting &printing, std::vector<bool> breaks, std::uint8_t each, bool later) {
	printing = BagPrinting{};
	printing.box.breaks = std::move(breaks);
	printing.frames = 1;
	printing.shownFrom = later ? kPageShownFrom : kTrashShownFrom;
	printing.even = later;
	const std::uint8_t first = later || each <= kTrashLead ? 0 : static_cast<std::uint8_t>(each - kTrashLead);
	for (std::uint8_t lead = first; lead > 0 && !printing.box.printed(); --lead) {
		printFrame(printing.box, each, false);
	}
}

std::uint8_t bagPrintingFrame(BagPrinting &printing, std::uint8_t each) {
	++printing.frames;
	if (!printing.box.printed()) {
		if (!printing.even) {
			printFrame(printing.box, each, false);
		} else if (printing.frames >= kPageShownFrom && (printing.frames - kPageShownFrom) % std::max<std::uint8_t>(each, 1) == 0) {
			++printing.box.letters;
		}
		return 0;
	}
	printing.after = static_cast<std::uint8_t>(std::min<unsigned>(printing.after + 1, std::numeric_limits<std::uint8_t>::max()));
	return printing.after > each ? static_cast<std::uint8_t>(printing.after - each) : 0;
}

std::size_t bagLettersShown(const BagPrinting &printing) {
	return printing.frames >= printing.shownFrom ? printing.box.letters : 0;
}

std::vector<ItemChoice> itemChoices(const formats::item::Item &record, formats::Pocket pocket, std::uint16_t item,
									std::uint16_t registered, bool riding) {
	std::vector<ItemChoice> out;
	if (pocket == formats::Pocket::berries) {
		out.push_back(ItemChoice::CheckTag);
	}
	if (record.fieldUse != 0) {
		out.push_back(pocket == formats::Pocket::mail ? ItemChoice::Check
					  : item == kPoffinCase			  ? ItemChoice::Open
					  : item == kBicycle && riding	  ? ItemChoice::Walk
													  : ItemChoice::Use);
	}
	if ((record.flags & kItemNoGive) == 0) {
		out.push_back(ItemChoice::Give);
		if (pocket != formats::Pocket::machines) {
			out.push_back(ItemChoice::Trash);
		}
	}
	if ((record.flags & kItemRegistrable) != 0) {
		out.push_back(item == registered ? ItemChoice::Deselect : ItemChoice::Register);
	}
	out.push_back(ItemChoice::Cancel);
	return out;
}

input::Actions pointedItemMenu(ItemMenu &menu, input::Actions pressed, const input::Pointer &pointer) {
	// The entries as drawItemMenu draws them: 16 apart from the frame's 8 under the window's top, which is a tile above
	// its 2n rows ending at tile row 22; the window's columns from 23 (Berries') to the picture's right edge.
	constexpr int kLeft = (kItemMenuColumn - 2) * 8, kRight = pointing::kWidth, kLine = 16;
	const auto n = static_cast<int>(menu.choices.size());
	const int top = (static_cast<int>(kItemMenuEnd) - 2 * n) * 8;
	for (int k = 0; k < n; ++k) {
		if (pointing::clickedIn({kLeft, top + kLine * k, kRight - kLeft, kLine}, pointer)) {
			menu.cursor = static_cast<std::uint8_t>(k);
			return pointing::with(pressed, input::Action::Confirm);
		}
	}
	return pressed;
}

input::Actions pointedTrash(Trash &trash, input::Actions pressed, const input::Pointer &pointer) {
	using input::Action;
	if (!pointer.clicked || !pointing::pixel(pointer)) {
		return pressed;
	}
	constexpr int kArrowHalf = 8, kLine = 16, kFrame = 8;
	const auto arrow = [&](std::array<std::int32_t, 2> at) {
		return pointing::Spot{at[0] - kArrowHalf, at[1] - kArrowHalf, 2 * kArrowHalf, 2 * kArrowHalf};
	};
	switch (trash.stage) {
	case TrashStage::Opening:
		return pressed;
	case TrashStage::Counting:
		if (pointing::clickedIn(arrow(kUpArrowAt), pointer)) {
			return pointing::with(pressed, Action::Up);
		}
		if (pointing::clickedIn(arrow(kDownArrowAt), pointer)) {
			return pointing::with(pressed, Action::Down);
		}
		return pointing::with(pressed, Action::Confirm);
	case TrashStage::Choosing: {
		constexpr int kLeft = (kTrashYesNoColumn - 1) * 8, kTop = (kTrashYesNoRow - 1) * 8 + kFrame;
		constexpr int kWidth = (kTrashYesNoWidth + 2) * 8;
		for (std::uint8_t k = 0; k < 2; ++k) {
			if (pointing::clickedIn({kLeft, kTop + kLine * k, kWidth, kLine}, pointer)) {
				trash.cursor = k;
				return pointing::with(pressed, Action::Confirm);
			}
		}
		return pressed;
	}
	case TrashStage::Asking:
	case TrashStage::Thrown:
		return pointing::with(pressed, Action::Confirm);
	}
	return pressed;
}

std::optional<ItemChoice> stepItemMenu(ItemMenu &menu, const input::Actions &pressed) {
	using input::Action;
	menu.sounds.clear();
	if (input::has(pressed, Action::Cancel)) {
		menu.sounds.push_back(kPocketChoiceSound);
		return ItemChoice::Cancel;
	}
	if (input::has(pressed, Action::Confirm)) {
		menu.sounds.push_back(kPocketChoiceSound);
		return menu.choices.at(menu.cursor);
	}
	const bool up = input::has(pressed, Action::Up), down = input::has(pressed, Action::Down);
	if (up != down) {
		const auto rows = static_cast<std::uint8_t>(menu.choices.size());
		const std::uint8_t before = menu.cursor;
		if (rows >= kItemMenuWrapsFrom) {
			menu.cursor = static_cast<std::uint8_t>((menu.cursor + (down ? 1 : rows - 1)) % rows);
		} else if (down ? menu.cursor + 1 < rows : menu.cursor > 0) {
			menu.cursor = static_cast<std::uint8_t>(down ? menu.cursor + 1 : menu.cursor - 1);
		}
		if (menu.cursor != before) {
			menu.sounds.push_back(kPocketChoiceSound);
		}
	}
	return std::nullopt;
}

rom::Result<std::vector<formats::item::Item>> readItemRecords(const fs::Tree &tree) {
	const rom::Image &image = tree.image();
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size()) {
		return std::unexpected(rom::Error{"the item records: the ARM9 code lies outside the ROM"});
	}
	auto archive = tree.archive("itemtool/itemdata/pl_item_data.narc");
	auto table = archive ? formats::item::readTable(image.bytes().subspan(arm9.romOffset, arm9.size), archive->size())
						 : std::unexpected(archive.error());
	if (!table) {
		return std::unexpected(rom::Error{"the item records: " + table.error().message});
	}
	std::vector<formats::item::Item> out;
	for (const std::uint16_t member : *table) {
		auto bytes = archive->member(member);
		auto record = bytes ? formats::item::readItem(*bytes) : std::unexpected(bytes.error());
		if (!record) {
			return std::unexpected(rom::Error{"item record " + std::to_string(member) + ": " + record.error().message});
		}
		out.push_back(*record);
	}
	return out;
}

rom::Result<ItemMenuArt> readItemMenuArt(const fs::Tree &tree, std::span<const std::uint16_t> bagColors,
										 std::size_t glyphs) {
	constexpr std::size_t kRow = 3, kRowSize = 16;
	if (bagColors.size() < (kRow + 1) * kRowSize) {
		return std::unexpected(rom::Error{"the item menu: the bag's colours have no row 3"});
	}
	auto window = readMenuArt(tree);
	auto box = window ? readMessageArt(tree) : std::unexpected(window.error());
	auto file = box ? tree.member("msgdata/pl_msg.narc", kBagBank) : std::unexpected(box.error());
	auto words = file ? formats::readBank(*file, glyphs) : std::unexpected(rom::Error{file.error().message});
	auto records = words ? readItemRecords(tree) : std::unexpected(words.error());
	if (!records) {
		return std::unexpected(rom::Error{"the item menu: " + records.error().message});
	}
	ItemMenuArt out;
	out.window = std::move(*window);
	out.box = std::move(*box);
	out.records = std::move(*records);
	std::copy_n(bagColors.begin() + kRow * kRowSize, kRowSize, out.window.windowColors.begin());
	for (std::size_t i = 0; i < kItemChoiceLabels.size(); ++i) {
		if (kItemChoiceLabels[i] >= words->size()) {
			return std::unexpected(rom::Error{"the item menu: bank 7 has no entry " + std::to_string(kItemChoiceLabels[i])});
		}
		out.labels[i] = characters((*words)[kItemChoiceLabels[i]]);
	}
	if (std::max(kSelectedEntry, kAskEntry) >= words->size()) {
		return std::unexpected(rom::Error{"the item menu: bank 7 has too few entries"});
	}
	constexpr std::uint16_t kCounterSignEntry = 84;
	out.selected = (*words)[kSelectedEntry];
	out.times = characters((*words)[kCounterSignEntry]);
	out.howMany = (*words)[kHowManyEntry];
	out.ask = (*words)[kAskEntry];
	out.thrown = (*words)[kThrownEntry];
	for (const auto &[bank, names] : {std::pair{kItemNameBank, &out.names}, std::pair{kItemPluralBank, &out.plurals}}) {
		auto bytes = tree.member("msgdata/pl_msg.narc", bank);
		auto read = bytes ? formats::readBank(*bytes, glyphs) : std::unexpected(rom::Error{bytes.error().message});
		if (!read) {
			return std::unexpected(rom::Error{"the item menu: bank " + std::to_string(bank) + ": " + read.error().message});
		}
		for (const formats::Message &m : *read) {
			names->push_back(characters(m));
		}
	}
	auto yesNo = tree.member("msgdata/pl_msg.narc", kYesNoBank);
	auto yesNoWords = yesNo ? formats::readBank(*yesNo, glyphs) : std::unexpected(rom::Error{yesNo.error().message});
	if (!yesNoWords || yesNoWords->size() <= kNoEntry) {
		return std::unexpected(rom::Error{"the item menu: YES and NO: " +
										  (yesNoWords ? std::string("too few entries") : yesNoWords.error().message)});
	}
	out.yes = characters((*yesNoWords)[kYesEntry]);
	out.no = characters((*yesNoWords)[kNoEntry]);
	auto arrows = readArrows(tree);
	if (!arrows) {
		return std::unexpected(rom::Error{"the item menu: " + arrows.error().message});
	}
	std::tie(out.arrows, out.arrowColors) = std::move(*arrows);
	return out;
}

Trash openTrash(const ItemMenuArt &art, std::uint16_t item, std::uint16_t most, std::uint8_t each) {
	Trash out{item, 1, most, TrashStage::Opening, {}, 1, 0, {}};
	if (most <= 1) {
		startPrinting(out, art, TrashStage::Asking, art.ask, each);
	}
	return out;
}

MessageBuffers trashBuffers(const ItemMenuArt &art, const Trash &trash) {
	MessageBuffers out;
	const auto &names = trash.count == 1 ? art.names : art.plurals;
	if (trash.item < names.size()) {
		out[0] = names[trash.item];
	}
	for (const char d : std::to_string(trash.count)) {
		out[1].push_back(static_cast<std::uint16_t>(kFirstDigit + (d - '0')));
	}
	return out;
}

std::optional<TrashEnd> stepTrash(Trash &trash, const ItemMenuArt &art, const input::Actions &pressed,
								  std::uint8_t each) {
	using input::Action;
	trash.sounds.clear();
	switch (trash.stage) {
	case TrashStage::Opening:
		if (++trash.frames == kTrashCounterAt) {
			trash.stage = TrashStage::Counting;
			trash.frames = 0;
		}
		return std::nullopt;
	case TrashStage::Counting:
		++trash.frames;
		return stepCounter(trash, art, pressed, each);
	case TrashStage::Asking:
		if (bagPrintingFrame(trash.print, each) >= kTrashYesNoAfter) {
			trash.stage = TrashStage::Choosing;
		}
		return std::nullopt;
	case TrashStage::Choosing:
		return stepYesNo(trash, art, pressed, each);
	case TrashStage::Thrown: {
		const bool thrown = trash.print.after > each + kTrashThrowAfter - 1;
		if (!thrown) {
			return bagPrintingFrame(trash.print, each) == kTrashThrowAfter ? std::optional(TrashEnd::Throw) : std::nullopt;
		}
		return input::has(pressed, Action::Confirm) || input::has(pressed, Action::Cancel) ? std::optional(TrashEnd::Back)
																						   : std::nullopt;
	}
	}
	return std::nullopt;
}

void drawBagMessage(render::Picture &out, const ItemMenuArt &art, const formats::Font &font, const formats::Message &message,
					formats::Pocket pocket, const std::vector<std::uint16_t> &buffer0,
					const std::vector<std::uint16_t> &buffer1) {
	MessageBuffers buffers;
	buffers[0] = buffer0;
	buffers[1] = buffer1;
	MessageWindow window = kSelectedWindow;
	window.width -= pocket == formats::Pocket::berries ? 1 : 0;
	pasteOpaque(out, messagePicture(message, 0, font, art.box, buffers, window), kMessageBoxAt[0], kMessageBoxAt[1]);
}

void drawItemMenu(render::Picture &out, const ItemMenuArt &art, const formats::Font &font, const ItemMenu &menu,
				  formats::Pocket pocket, const std::vector<std::uint16_t> &itemName) {
	const bool berries = pocket == formats::Pocket::berries;
	drawBagMessage(out, art, font, art.selected, pocket, itemName);

	const auto rows = static_cast<std::uint32_t>(2 * menu.choices.size());
	const std::uint32_t column = kItemMenuColumn - (berries ? 1 : 0), width = kItemMenuWidth + (berries ? 1 : 0);
	render::Picture window = menuWindow(art.window, width, rows);
	constexpr std::int64_t kFrame = 8, kLine = 16;
	const std::uint16_t ink = art.window.windowColors[1], shadow = art.window.windowColors[2];
	for (std::size_t i = 0; i < menu.choices.size(); ++i) {
		const std::int64_t y = kFrame + kLine * static_cast<std::int64_t>(i);
		writeLetters(window, font, art.labels[static_cast<std::size_t>(menu.choices[i])], kFrame + kItemMenuTextX, y, ink,
					 shadow);
	}
	const std::array<std::uint16_t, 1> cursor{kMenuCursor};
	writeLetters(window, font, cursor, kFrame, kFrame + kLine * menu.cursor, ink, shadow);
	pasteOpaque(out, window, std::int64_t{column - 1} * 8, std::int64_t{kItemMenuEnd - rows - 1} * 8);
}

void drawTrash(render::Picture &out, const ItemMenuArt &art, const formats::Font &font, const Trash &trash,
			   formats::Pocket pocket) {
	const MessageBuffers buffers = trashBuffers(art, trash);
	const std::vector<std::uint16_t> name = trash.item < art.names.size() ? art.names[trash.item]
																			 : std::vector<std::uint16_t>{};
	if (trash.stage == TrashStage::Opening) {
		if (trash.frames + 1 >= kTrashCounterAt) {
			drawBagMessage(out, art, font, art.howMany, pocket, name);
		}
		return;
	}
	if (trash.stage != TrashStage::Counting) {
		const formats::Message &message = trash.stage == TrashStage::Thrown ? art.thrown : art.ask;
		pasteOpaque(out, messagePicture(message, 0, font, art.box, buffers, {}, bagLettersShown(trash.print)), kMessageBoxAt[0],
					kMessageBoxAt[1]);
		if (trash.stage == TrashStage::Choosing) {
			pasteOpaque(out, yesNoPicture(art.window, font, art.yes, art.no, trash.cursor, kTrashYesNoWidth),
						std::int64_t{kTrashYesNoColumn - 1} * 8, std::int64_t{kTrashYesNoRow - 1} * 8);
		}
		return;
	}
	drawBagMessage(out, art, font, art.howMany, pocket, name);
	render::Picture counter = menuWindow(art.window, kCounterWidth, kCounterHeight);
	std::vector<std::uint16_t> codes = art.times;
	std::string digits = std::to_string(trash.count);
	digits.insert(0, kCountDigits > digits.size() ? kCountDigits - digits.size() : 0, '0');
	for (const char d : digits) {
		codes.push_back(static_cast<std::uint16_t>(kFirstDigit + (d - '0')));
	}
	constexpr std::int64_t kFrame = 8;
	writeLetters(counter, font, codes, kFrame + kCounterTextX, kFrame + kCounterTextY, art.window.windowColors[1],
				 art.window.windowColors[2]);
	pasteOpaque(out, counter, std::int64_t{kCounterColumn - 1} * 8, std::int64_t{kCounterRow - 1} * 8);
	const std::int32_t bob = kArrowBob[(trash.frames / kArrowBobFrames) % kArrowBob.size()];
	drawCellAt(out, art.arrows.cells, 0, art.arrows.tiles, art.arrowColors, kUpArrowAt[0], kUpArrowAt[1] - bob);
	drawCellAt(out, art.arrows.cells, art.arrows.cells.cells.size() - 1, art.arrows.tiles, art.arrowColors,
			   kDownArrowAt[0], kDownArrowAt[1] + bob);
}

}  // namespace pt::apps
