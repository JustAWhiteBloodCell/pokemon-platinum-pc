#include "apps/party_member.h"

#include <algorithm>
#include <string>
#include <utility>

#include "apps/menu_draw.h"
#include "apps/party_screen_contest.h"
#include "script/state_requests.h"

namespace pt::apps {

namespace {

// The slides (field-menus.md, Switching two members): a step every second frame.
constexpr std::uint32_t kOutFrom = 7, kInFrom = 41, kStepFrames = 2;
constexpr std::int32_t kStepPixels = 8, kPanelPixels = 128;

std::int32_t slid(std::uint32_t frames) {
	return std::min(kPanelPixels, kStepPixels * static_cast<std::int32_t>(frames / kStepFrames + 1));
}

}  // namespace

MemberMenu memberMenuOf(std::uint8_t member, const sim::battle::Battler &b, std::uint16_t zone) {
	MemberMenu out{member, {}, 0};
	for (const std::uint16_t move : b.moves) {
		if (const auto use = sim::partyUseOf(move); use && !b.egg) {
			out.rows.push_back({MemberItem::Move, *use, move});
		}
	}
	if (zone != kNoSwitchZone) {
		out.rows.push_back({MemberItem::Switch});
	}
	out.rows.push_back({MemberItem::Cancel});
	return out;
}

rom::Result<MemberArt> readMemberArt(const fs::Tree &tree, const formats::Font &font) {
	auto file = tree.member(kBankArchive, kPartyBank);
	auto bank = file ? formats::readBank(*file, font.glyphs.size()) : std::unexpected(rom::Error{file.error().message});
	if (!bank) {
		return std::unexpected(rom::Error{"a member's menu, bank 453: " + bank.error().message});
	}
	if (bank->size() <= kContestCancelEntry) {
		return std::unexpected(rom::Error{"a member's menu, bank 453: " + std::to_string(bank->size()) + " entries"});
	}
	auto movesFile = tree.member(kBankArchive, script::moveNameBank);
	auto moves = movesFile ? formats::readBank(*movesFile, font.glyphs.size()) : std::unexpected(rom::Error{movesFile.error().message});
	if (!moves) {
		return std::unexpected(rom::Error{"a member's menu, bank 647: " + moves.error().message});
	}
	return MemberArt{characters((*bank)[kSwitchEntry]), characters((*bank)[kContestCancelEntry]), characters((*bank)[kWhereEntry]), std::move(*moves)};
}

render::Picture memberMenuPicture(const MenuArt &frame, const PartyArt &party, const MemberArt &art,
								  const MemberMenu &menu) {
	constexpr std::int64_t kTile = 8, kRow = 16, kItemX = 16;
	constexpr std::size_t kBlue = 3, kBlueShadow = 4;
	std::vector<std::vector<std::uint16_t>> rows;
	for (const MemberRow &row : menu.rows) {
		// A field move's name goes over its empty row, in its own colour.
		rows.push_back(row.item == MemberItem::Switch	? art.switches
					   : row.item == MemberItem::Cancel ? art.cancel
														: std::vector<std::uint16_t>{});
	}
	render::Picture out = contestMenuPicture(frame, party, rows, menu.cursor);
	for (std::size_t r = 0; r < menu.rows.size(); ++r) {
		if (menu.rows[r].item == MemberItem::Move && menu.rows[r].move < art.moves.size()) {
			writeLetters(out, party.font, characters(art.moves[menu.rows[r].move]), kItemX, kTile + kRow * static_cast<std::int64_t>(r),
						 party.colors.colors[kBlue], party.colors.colors[kBlueShadow]);
		}
	}
	return out;
}

std::int32_t PartySwitch::out() const {
	if (!frames || *frames < kOutFrom) {
		return 0;
	}
	return *frames < kInFrom ? slid(*frames - kOutFrom) : kPanelPixels - slid(*frames - kInFrom);
}

bool PartySwitch::traded() const { return frames && *frames >= kInFrom && *frames < kSwitchEnds; }

}  // namespace pt::apps
