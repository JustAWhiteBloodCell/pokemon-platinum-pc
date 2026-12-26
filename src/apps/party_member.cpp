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

MemberMenu memberMenuOf(std::uint8_t member, const sim::battle::Battler &b, std::uint16_t zone, bool mail) {
	MemberMenu out{.member = member};
	for (const std::uint16_t move : b.moves) {
		if (const auto use = sim::partyUseOf(move); use && !b.egg) {
			out.rows.push_back({MemberItem::Move, *use, move});
		}
	}
	if (zone != kNoSwitchZone) {
		out.rows.push_back({MemberItem::Switch});
		if (!b.egg) {
			out.rows.push_back({mail ? MemberItem::Mail : MemberItem::Item});
		}
	}
	out.rows.push_back({MemberItem::Cancel});
	return out;
}

MemberMenu itemMenuOf(std::uint8_t member) {
	return {member, {{MemberItem::Give}, {MemberItem::Take}, {MemberItem::Cancel}}, 0, MemberMenuKind::Item};
}

MemberMenu mailMenuOf(std::uint8_t member) {
	return {member, {{MemberItem::Read}, {MemberItem::Take}, {MemberItem::Cancel}}, 0, MemberMenuKind::Mail};
}

rom::Result<MemberArt> readMemberArt(const fs::Tree &tree, const formats::Font &font) {
	auto file = tree.member(kBankArchive, kPartyBank);
	auto bank = file ? formats::readBank(*file, font.glyphs.size()) : std::unexpected(rom::Error{file.error().message});
	if (!bank) {
		return std::unexpected(rom::Error{"a member's menu, bank 453: " + bank.error().message});
	}
	if (bank->size() <= kTakeEntry) {
		return std::unexpected(rom::Error{"a member's menu, bank 453: " + std::to_string(bank->size()) + " entries"});
	}
	auto movesFile = tree.member(kBankArchive, script::moveNameBank);
	auto moves = movesFile ? formats::readBank(*movesFile, font.glyphs.size()) : std::unexpected(rom::Error{movesFile.error().message});
	if (!moves) {
		return std::unexpected(rom::Error{"a member's menu, bank 647: " + moves.error().message});
	}
	const auto words = [&](std::uint16_t entry) { return characters((*bank)[entry]); };
	return MemberArt{words(kSwitchEntry), words(kItemEntry), words(kGiveEntry), words(kTakeEntry), words(kContestCancelEntry),
					 words(kWhereEntry), words(kMailEntry), words(kReadEntry), (*bank)[kDoWhatEntry], (*bank)[kDoWhatItemEntry],
					 (*bank)[kDoWhatMailEntry], (*bank)[kNothingHeldEntry],
					 (*bank)[kTakenEntry], (*bank)[kNoRoomEntry], std::move(*moves)};
}

namespace {

const std::vector<std::uint16_t> &wordOf(const MemberArt &art, MemberItem item) {
	static const std::vector<std::uint16_t> kNone;
	switch (item) {
	case MemberItem::Move: return kNone;  // its name goes over the empty row, in its own colour
	case MemberItem::Switch: return art.switches;
	case MemberItem::Item: return art.item;
	case MemberItem::Mail: return art.mail;
	case MemberItem::Give: return art.give;
	case MemberItem::Read: return art.read;
	case MemberItem::Take: return art.take;
	case MemberItem::Cancel: return art.cancel;
	}
	return kNone;
}

const formats::Message &answerOf(const MemberArt &art, Taking answer) {
	return answer == Taking::NothingHeld ? art.nothingHeld : answer == Taking::NoRoom ? art.noRoom : art.taken;
}

MessageBuffers takeBuffers(const MemberTake &take) {
	MessageBuffers out;
	out[0] = take.name;
	out[1] = take.item;
	return out;
}

}  // namespace

render::Picture memberMenuPicture(const MenuArt &frame, const PartyArt &party, const MemberArt &art,
								  const MemberMenu &menu) {
	constexpr std::int64_t kTile = 8, kRow = 16, kItemX = 16;
	constexpr std::size_t kBlue = 3, kBlueShadow = 4;
	std::vector<std::vector<std::uint16_t>> rows;
	for (const MemberRow &row : menu.rows) {
		rows.push_back(wordOf(art, row.item));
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

void drawMemberQuestion(render::Picture &out, const PartyArt &party, const MemberArt &art, const MemberMenu &menu,
						const std::vector<std::uint16_t> &name) {
	constexpr std::uint32_t kColumn = 2;
	MessageBuffers buffers;
	buffers[0] = name;
	const formats::Message &question = menu.kind == MemberMenuKind::Item ? art.doWhatItem
									   : menu.kind == MemberMenuKind::Mail ? art.doWhatMail
																		   : art.doWhat;
	pasteOpaque(out, messagePicture(question, 0, party.font, party.box, buffers, {kColumn, kDoWhatColumns}),
				kMessageBoxAt[0], kMessageBoxAt[1]);
}

MemberTake startTake(const MemberArt &art, std::uint8_t member, Taking answer, std::vector<std::uint16_t> name,
					 std::vector<std::uint16_t> item, std::uint8_t each) {
	MemberTake out{member, answer, std::move(name), std::move(item), {}};
	startBagPrinting(out.print, lineBreaksOf(answerOf(art, answer), 0, takeBuffers(out)), each);
	return out;
}

bool stepTake(MemberTake &take, const input::Actions &pressed, std::uint8_t each) {
	if (!take.print.box.printed() || take.print.after < each) {
		(void)bagPrintingFrame(take.print, each);
		return false;
	}
	return input::has(pressed, input::Action::Confirm) || input::has(pressed, input::Action::Cancel);
}

void drawTake(render::Picture &out, const PartyArt &party, const MemberArt &art, const MemberTake &take) {
	pasteOpaque(out,
				messagePicture(answerOf(art, take.answer), 0, party.font, party.box, takeBuffers(take), {},
							   bagLettersShown(take.print)),
				kMessageBoxAt[0], kMessageBoxAt[1]);
}

std::int32_t PartySwitch::out() const {
	if (!frames || *frames < kOutFrom) {
		return 0;
	}
	return *frames < kInFrom ? slid(*frames - kOutFrom) : kPanelPixels - slid(*frames - kInFrom);
}

bool PartySwitch::traded() const { return frames && *frames >= kInFrom && *frames < kSwitchEnds; }

}  // namespace pt::apps
