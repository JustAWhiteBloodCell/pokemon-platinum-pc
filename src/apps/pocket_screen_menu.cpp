#include "apps/pocket_screen_menu.h"

#include <algorithm>
#include <string>

#include "apps/menu_draw.h"
#include "apps/pocket_screen.h"

namespace pt::apps {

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
	ItemMenuArt out{std::move(*window), {}, {}, std::move(*box), std::move(*records)};
	std::copy_n(bagColors.begin() + kRow * kRowSize, kRowSize, out.window.windowColors.begin());
	for (std::size_t i = 0; i < kItemChoiceLabels.size(); ++i) {
		if (kItemChoiceLabels[i] >= words->size()) {
			return std::unexpected(rom::Error{"the item menu: bank 7 has no entry " + std::to_string(kItemChoiceLabels[i])});
		}
		out.labels[i] = characters((*words)[kItemChoiceLabels[i]]);
	}
	if (kSelectedEntry >= words->size()) {
		return std::unexpected(rom::Error{"the item menu: bank 7 has no entry 42"});
	}
	out.selected = (*words)[kSelectedEntry];
	return out;
}

void drawBagMessage(render::Picture &out, const ItemMenuArt &art, const formats::Font &font, const formats::Message &message,
					formats::Pocket pocket, const std::vector<std::uint16_t> &buffer0) {
	MessageBuffers buffers;
	buffers[0] = buffer0;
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

}  // namespace pt::apps
