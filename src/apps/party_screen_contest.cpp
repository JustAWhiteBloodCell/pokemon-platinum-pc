#include "apps/party_screen_contest.h"

#include <string>

#include "apps/menu_draw.h"
#include "apps/play_message.h"

namespace pt::apps {

namespace {

// The labels' window from the panel's place, in tiles, and the names' colours (the panel colours' row 0).
constexpr std::int64_t kLabelColumn = 6, kLabelRow = 4, kTile = 8;
constexpr std::size_t kInk = 15, kShadow = 14, kMenuInk = 1, kMenuShadow = 2;
// The menu's items from the window's left, past the cursor's arrow; each item two rows of tiles.
constexpr std::int64_t kItemX = 8, kItemRows = 2;

}  // namespace

rom::Result<ContestArt> readContestArt(const fs::Tree &tree, const formats::Font &font) {
	auto file = tree.member(kBankArchive, kPartyBank);
	auto bank = file ? formats::readBank(*file, font.glyphs.size()) : std::unexpected(rom::Error{file.error().message});
	if (!bank) {
		return std::unexpected(rom::Error{"404's screen, bank 453: " + bank.error().message});
	}
	if (bank->size() <= kUnableEntry) {
		return std::unexpected(rom::Error{"404's screen, bank 453: " + std::to_string(bank->size()) + " entries"});
	}
	const auto &b = *bank;
	return ContestArt{characters(b[kAbleEntry]), characters(b[kUnableEntry]), characters(b[kEnterEntry]),
					  characters(b[kSummaryEntry]), characters(b[kContestCancelEntry]), characters(b[kStoreEntry]),
					  b[kDoWhatEntry]};
}

std::vector<ContestItem> contestItems(bool able) {
	if (able) {
		return {ContestItem::Enter, ContestItem::Summary, ContestItem::Cancel};
	}
	return {ContestItem::Summary, ContestItem::Cancel};
}

std::optional<ContestItem> stepContestMenu(ContestMenu &menu, const input::Actions &pressed, bool &moved) {
	using input::Action;
	const std::vector<ContestItem> items = contestItems(menu.able);
	const auto rows = static_cast<std::uint8_t>(items.size());
	const std::uint8_t before = menu.cursor;
	if (input::has(pressed, Action::Up)) {
		menu.cursor = static_cast<std::uint8_t>((menu.cursor + rows - 1) % rows);
	}
	if (input::has(pressed, Action::Down)) {
		menu.cursor = static_cast<std::uint8_t>((menu.cursor + 1) % rows);
	}
	moved = menu.cursor != before;
	if (input::has(pressed, Action::Cancel)) {
		return ContestItem::Cancel;
	}
	if (input::has(pressed, Action::Confirm)) {
		return items[menu.cursor];
	}
	return std::nullopt;
}

std::vector<std::vector<std::uint16_t>> contestRows(const ContestArt &art, bool able, bool dayCare) {
	std::vector<std::vector<std::uint16_t>> rows;
	for (const ContestItem item : contestItems(able)) {
		rows.push_back(item == ContestItem::Enter	  ? (dayCare ? art.store : art.enter)
					   : item == ContestItem::Summary ? art.summary
													  : art.cancel);
	}
	return rows;
}

render::Picture contestMenuPicture(const MenuArt &frame, const PartyArt &party,
								   std::span<const std::vector<std::uint16_t>> rows, std::uint8_t cursor) {
	render::Picture out = menuWindow(frame, kContestMenuColumns, static_cast<std::uint32_t>(kItemRows * rows.size()));
	const std::uint16_t ink = party.colors.colors[kMenuInk], shadow = party.colors.colors[kMenuShadow];
	for (std::size_t r = 0; r < rows.size(); ++r) {
		const std::int64_t y = kTile + kItemRows * kTile * static_cast<std::int64_t>(r);
		writeLetters(out, party.font, rows[r], kTile + kItemX, y, ink, shadow);
	}
	const std::uint16_t arrow = kMenuCursor;
	const std::int64_t y = kTile + kItemRows * kTile * std::int64_t{cursor};
	writeLetters(out, party.font, std::span(&arrow, 1), kTile, y, ink, shadow);
	return out;
}

void drawContestLabels(render::Picture &out, const PartyArt &party, const ContestArt &art,
					   std::span<const std::optional<PartyMemberShown>> members) {
	const std::uint16_t ink = party.colors.colors[kInk], shadow = party.colors.colors[kShadow];
	for (std::size_t n = 0; n < std::min(members.size(), kPartyPanels.size()); ++n) {
		const auto &m = members[n];
		if (!m || !m->able) {
			continue;
		}
		const std::int64_t x = (kPartyPanels[n][0] + kLabelColumn) * kTile;
		const std::int64_t y = (kPartyPanels[n][1] + kLabelRow) * kTile;
		writeLetters(out, party.font, *m->able ? art.able : art.unable, x, y, ink, shadow);
	}
}

void drawContestQuestion(render::Picture &out, const PartyArt &party, const ContestArt &art,
						 const std::vector<std::uint16_t> &name) {
	MessageBuffers buffers;
	buffers[0] = name;
	pasteOpaque(out, messagePicture(art.doWhat, 0, party.font, party.box, buffers, {2, kDoWhatColumns}),
				kMessageBoxAt[0], kMessageBoxAt[1]);
}

}  // namespace pt::apps
