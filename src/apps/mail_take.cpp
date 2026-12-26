#include "apps/mail_take.h"

#include <utility>

#include "apps/menu_draw.h"
#include "apps/party_give.h"
#include "apps/pointing.h"

namespace pt::apps {

namespace {

constexpr std::uint16_t kPartyTexts = 453;
constexpr std::uint8_t kYes = 0, kNo = 1;
// The YES/NO window with its frame, as GIVE's.
constexpr int kTile = 8, kYesNoX = (kTrashYesNoColumn - 1) * kTile, kYesNoY = (kTrashYesNoRow - 1) * kTile,
			  kYesNoWidth = (kTrashYesNoWidth + 2) * kTile;

void say(MailTake &take, const MailTakeArt &art, MailTakeEntry entry, std::uint8_t each) {
	take.entry = entry;
	take.asking = false;
	take.yesNo = kYes;
	startBagPrinting(take.print, lineBreaksOf(art.text(entry), 0), each);
}

bool asks(MailTakeEntry entry) { return entry == MailTakeEntry::ToPc || entry == MailTakeEntry::LosesWords; }

}  // namespace

rom::Result<MailTakeArt> readMailTakeArt(const fs::Tree &tree, std::size_t glyphs) {
	auto bytes = tree.member(kBankArchive, kPartyTexts);
	auto texts = bytes ? formats::readBank(*bytes, glyphs) : std::unexpected(rom::Error{bytes.error().message});
	if (!texts || texts->size() <= kReadEntry) {
		return std::unexpected(rom::Error{"MAIL on the party screen: bank 453 does not read"});
	}
	return MailTakeArt{std::move(*texts)};
}

MailTake startMailTake(const MailTakeArt &art, std::uint8_t member, std::uint8_t each) {
	MailTake out{.member = member};
	say(out, art, MailTakeEntry::ToPc, each);
	return out;
}

std::optional<MailTakeEnd> stepMailTake(MailTake &take, const MailTakeArt &art, const input::Actions &pressed,
										const input::Pointer &pointer, std::uint8_t each,
										std::vector<std::uint16_t> &sounds) {
	using input::Action;
	if (!take.asking) {
		const std::uint8_t wait = asks(take.entry) ? kGiveYesNoAfter : each;
		if (!take.print.box.printed() || take.print.after < wait) {
			(void)bagPrintingFrame(take.print, each);
			return std::nullopt;
		}
		if (asks(take.entry)) {
			take.asking = true;
			return std::nullopt;
		}
		const input::Actions keys = pointing::goesOn(pressed, pointer);
		return input::has(keys, Action::Confirm) || input::has(keys, Action::Cancel) ? std::optional(MailTakeEnd::Back)
																					  : std::nullopt;
	}
	const std::uint8_t before = take.yesNo;
	const auto row = pointing::rowAt(pointer, kYesNoX, kYesNoY, kYesNoWidth, 2);
	const input::Actions keys = pointing::pickRow(take.yesNo, row, pressed, pointer);
	if (input::has(keys, Action::Up)) {
		take.yesNo = kYes;
	} else if (input::has(keys, Action::Down)) {
		take.yesNo = kNo;
	}
	const bool confirm = input::has(keys, Action::Confirm), cancel = input::has(keys, Action::Cancel);
	if (take.yesNo != before || confirm || cancel) {
		sounds.push_back(kPocketChoiceSound);
	}
	if (!confirm && !cancel) {
		return std::nullopt;
	}
	const bool toPc = take.entry == MailTakeEntry::ToPc;
	if (confirm && take.yesNo == kYes) {
		return toPc ? MailTakeEnd::ToPc : MailTakeEnd::ToBag;
	}
	if (toPc) {
		say(take, art, MailTakeEntry::LosesWords, each);
		return std::nullopt;
	}
	return MailTakeEnd::Back;
}

void answerMailTake(MailTake &take, const MailTakeArt &art, MailTakeEnd asked, bool room, std::uint8_t each) {
	const bool toPc = asked == MailTakeEnd::ToPc;
	say(take, art,
		toPc ? (room ? MailTakeEntry::Sent : MailTakeEntry::PcFull) : room ? MailTakeEntry::Taken : MailTakeEntry::BagFull, each);
}

void drawMailTake(render::Picture &out, const PartyArt &party, const ItemMenuArt &items, const MailTakeArt &art,
				  const MailTake &take) {
	pasteOpaque(out, messagePicture(art.text(take.entry), 0, party.font, party.box, {}, {}, bagLettersShown(take.print)),
				kMessageBoxAt[0], kMessageBoxAt[1]);
	if (take.asking) {
		pasteOpaque(out, yesNoPicture(items.window, party.font, items.yes, items.no, take.yesNo, kTrashYesNoWidth), kYesNoX, kYesNoY);
	}
}

}  // namespace pt::apps
