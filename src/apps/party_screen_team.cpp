#include "apps/party_screen_team.h"

#include <algorithm>
#include <string>

#include "apps/menu_draw.h"
#include "apps/party_screen_contest.h"
#include "apps/play_message.h"

namespace pt::apps {

namespace {

// The labels' window from the panel's place, in tiles, and the names' colours (the panel colours' row 0), as the
// contest pick's (party_screen_contest.cpp).
constexpr std::int64_t kLabelColumn = 6, kLabelRow = 4, kTile = 8;
constexpr std::size_t kInk = 15, kShadow = 14;
// A box's word: centred on a window 5 tiles wide at the box's left, a tile up from its centre, as CANCEL's.
constexpr std::int64_t kBoxWordWidth = 5 * kTile, kBoxHalfWidth = 24;
// A refusal's window: from tile column 2 to CONFIRM's box (ours: the game's is not read).
constexpr MessageWindow kRefusalWindow{2, 22};

std::uint16_t tooFewEntry(std::uint8_t size) {
	const std::size_t k = static_cast<std::size_t>(size) - kSmallestTeam;
	return size >= kSmallestTeam && k < kTooFewEntries.size() ? kTooFewEntries[k] : kTooFewOtherEntry;
}

}  // namespace

rom::Result<TeamArt> readTeamArt(const fs::Tree &tree, const formats::Font &font, std::uint8_t size) {
	auto file = tree.member(kBankArchive, kPartyBank);
	auto bank = file ? formats::readBank(*file, font.glyphs.size()) : std::unexpected(rom::Error{file.error().message});
	if (!bank) {
		return std::unexpected(rom::Error{"477's team pick, bank 453: " + bank.error().message});
	}
	const auto &b = *bank;
	const std::uint16_t last = std::max({kOtherSpeciesEntry, kTooFewEntries.back(), static_cast<std::uint16_t>(kFirstEntry + 5)});
	if (b.size() <= last) {
		return std::unexpected(rom::Error{"477's team pick, bank 453: " + std::to_string(b.size()) + " entries"});
	}
	TeamArt art{characters(b[kConfirmEntry]), characters(b[kEnterEntry]),		  characters(b[kNoEntryEntry]),
				characters(b[kSummaryEntry]), characters(b[kContestCancelEntry]), characters(b[kNotEnteredEntry]),
				characters(b[kBannedEntry]),  {},									b[tooFewEntry(size)],
				b[kSameSpeciesEntry],		  b[kSameItemEntry],					b[kOtherSpeciesEntry]};
	for (std::size_t i = 0; i < art.orders.size(); ++i) {
		art.orders[i] = characters(b[kFirstEntry + i]);
	}
	return art;
}

bool teamPickable(const sim::battle::Battler &member, const script::TeamPickAsk &ask,
				  std::span<const std::uint16_t> banned) {
	return !member.egg && member.level >= ask.levelFloor && member.level <= ask.levelCap &&
		   std::ranges::find(banned, member.species) == banned.end();
}

std::vector<TeamItem> teamItems(bool pickable, bool picked) {
	if (picked) {
		return {TeamItem::Remove, TeamItem::Summary, TeamItem::Cancel};
	}
	if (pickable) {
		return {TeamItem::Enter, TeamItem::Summary, TeamItem::Cancel};
	}
	return {TeamItem::Summary, TeamItem::Cancel};
}

std::optional<TeamItem> stepTeamMenu(TeamMenu &menu, const input::Actions &pressed, bool &moved) {
	using input::Action;
	const auto rows = static_cast<std::uint8_t>(menu.items.size());
	const std::uint8_t before = menu.cursor;
	if (rows != 0 && input::has(pressed, Action::Up)) {
		menu.cursor = static_cast<std::uint8_t>((menu.cursor + rows - 1) % rows);
	}
	if (rows != 0 && input::has(pressed, Action::Down)) {
		menu.cursor = static_cast<std::uint8_t>((menu.cursor + 1) % rows);
	}
	moved = menu.cursor != before;
	if (input::has(pressed, Action::Cancel)) {
		return TeamItem::Cancel;
	}
	if (input::has(pressed, Action::Confirm) && menu.cursor < rows) {
		return menu.items[menu.cursor];
	}
	return std::nullopt;
}

std::vector<std::vector<std::uint16_t>> teamRows(const TeamArt &art, std::span<const TeamItem> items) {
	std::vector<std::vector<std::uint16_t>> rows;
	for (const TeamItem item : items) {
		rows.push_back(item == TeamItem::Enter	   ? art.enter
					   : item == TeamItem::Remove  ? art.noEntry
					   : item == TeamItem::Summary ? art.summary
												   : art.cancel);
	}
	return rows;
}

void changeTeam(std::vector<std::uint8_t> &picks, std::uint8_t member, TeamItem item) {
	const auto at = std::ranges::find(picks, member);
	if (item == TeamItem::Enter && at == picks.end() && picks.size() < kPartyPanels.size()) {
		picks.push_back(member);
	} else if (item == TeamItem::Remove && at != picks.end()) {
		picks.erase(at);
	}
}

std::optional<TeamRefusal> refuseTeam(std::span<const sim::battle::Battler> party, std::span<const std::uint8_t> picks,
									  const script::TeamPickAsk &ask) {
	if (picks.size() < ask.size || std::ranges::any_of(picks, [&](std::uint8_t m) { return m >= party.size(); })) {
		return TeamRefusal::TooFew;
	}
	if (ask.rule == script::TeamRule::Hall) {
		const bool one = std::ranges::all_of(picks, [&](auto m) { return party[m].species == party[picks[0]].species; });
		return one ? std::nullopt : std::optional(TeamRefusal::OtherSpecies);
	}
	for (std::size_t i = 0; i < picks.size(); ++i) {
		for (std::size_t j = i + 1; j < picks.size(); ++j) {
			if (party[picks[i]].species == party[picks[j]].species) {
				return TeamRefusal::SameSpecies;
			}
		}
	}
	for (std::size_t i = 0; ask.rule == script::TeamRule::Tower && i < picks.size(); ++i) {
		for (std::size_t j = i + 1; j < picks.size(); ++j) {
			if (party[picks[i]].item != 0 && party[picks[i]].item == party[picks[j]].item) {
				return TeamRefusal::SameItem;
			}
		}
	}
	return std::nullopt;
}

void drawTeamLabels(render::Picture &out, const PartyArt &party, const TeamArt &art,
					std::span<const std::optional<PartyMemberShown>> members, std::span<const std::uint8_t> picks) {
	const std::uint16_t ink = party.colors.colors[kInk], shadow = party.colors.colors[kShadow];
	for (std::size_t n = 0; n < std::min(members.size(), kPartyPanels.size()); ++n) {
		const auto &m = members[n];
		if (!m || !m->able) {
			continue;
		}
		const auto order = std::ranges::find(picks, n);
		const std::vector<std::uint16_t> &label = order != picks.end() ? art.orders[static_cast<std::size_t>(order - picks.begin())]
												  : *m->able			? art.notEntered
																		: art.banned;
		const std::int64_t x = (kPartyPanels[n][0] + kLabelColumn) * kTile;
		const std::int64_t y = (kPartyPanels[n][1] + kLabelRow) * kTile;
		writeLetters(out, party.font, label, x, y, ink, shadow);
	}
}

void drawConfirmBox(render::Picture &out, const PartyArt &party, const TeamArt &art, bool lit) {
	drawCellAt(out, party.cancelBox.cells, lit ? 1 : 0, party.cancelBox.tiles, party.spriteColors, kConfirmBoxAt[0],
			   kConfirmBoxAt[1]);
	const std::uint16_t ink = party.colors.colors[kInk], shadow = party.colors.colors[kShadow];
	const std::int64_t width = lettersWidth(party.font, art.confirm);
	writeLetters(out, party.font, art.confirm, kConfirmBoxAt[0] - kBoxHalfWidth + (kBoxWordWidth - width) / 2,
				 kConfirmBoxAt[1] - kTile, ink, shadow);
}

void drawTeamRefusal(render::Picture &out, const PartyArt &party, const TeamArt &art, TeamRefusal refusal) {
	const formats::Message &said = refusal == TeamRefusal::TooFew		 ? art.tooFew
								   : refusal == TeamRefusal::SameSpecies ? art.sameSpecies
								   : refusal == TeamRefusal::SameItem	 ? art.sameItem
																		 : art.otherSpecies;
	pasteOpaque(out, messagePicture(said, 0, party.font, party.box, {}, kRefusalWindow), kMessageBoxAt[0],
				kMessageBoxAt[1]);
}

}  // namespace pt::apps
