// Letters written, read and taken over the bag, the party screen and the mailbox (docs/design/mail.md, From the menus).

#include "apps/field_menu.h"

#include <algorithm>
#include <utility>

#include "apps/menu_draw.h"
#include "sim/mailbox.h"

namespace pt::apps {

// The writing screen for the paper that GIVE is giving, with the icons of the member and those after it.
void FieldMenus::writeLetter(const Game &game, std::uint8_t member, std::uint16_t paper) {
	const auto kind = sim::mailbox::kindOf(paper);
	if (!kind) {
		mail_.error = rom::Error{"a letter is asked for on something that is no paper"};
		return;
	}
	const LetterFrom from = give_ && give_->record ? LetterFrom::Mailbox : bagFor_ || (give_ && give_->fromMember) ? LetterFrom::Party
																											  : LetterFrom::Bag;
	formats::Mail blank{.kind = *kind, .gender = game.scripts().gender, .name = playerName_,
						.icons = mailIconsFrom(game.wild().party, member, partyArt_.iconRows)};
	if (auto opened = mail_.screen.write(*tree_, std::move(blank), from, font_.glyphs.size()); !opened) {
		mail_.error = opened.error();
	}
}

// A letter to look at: a member's, or the bare paper for the bag's CHECK.
void FieldMenus::readLetter(formats::Mail mail, LetterFrom from) {
	if (auto opened = mail_.screen.look(*tree_, std::move(mail), from); !opened) {
		mail_.error = opened.error();
	}
}

void FieldMenus::checkPaper(std::uint16_t item) {
	if (const auto kind = sim::mailbox::kindOf(item)) {
		formats::Mail bare;
		bare.kind = *kind;
		readLetter(std::move(bare), LetterFrom::Bag);
	}
}

bool FieldMenus::stepLetter(const Game &game, const input::Actions &pressed) {
	// The mailbox's second question answered with YES: the party screen, to give the paper from.
	const auto record = game.scripts().screen == script::Screen::Mailbox ? mailbox_.rewriting() : std::nullopt;
	if (record && !give_ && !readGiveParts()) {
		mailbox_.rewriteDone(1);
	} else if (record && !give_) {
		give_ = Give{};
		give_->item = mailbox_.paper();
		give_->mail = true;
		give_->record = *record;
		partyCursor_ = 0;
		partyFrames_ = 0;
	} else if (give_ && give_->record && !record) {
		give_.reset();  // a state loaded without it closes it
		partyCursor_.reset();
		mail_.screen.close();
	}
	if (!mail_.screen.open()) {
		return false;
	}
	const auto end = mail_.screen.step({pressed, pointer_, letterFrames_, sounds_}, phraseArt_, phraseLocksOf(game));
	if (!end) {
		return true;
	}
	if (*end == LetterEnd::Read) {
		memberMenu_.reset();
		return true;
	}
	if (bagFor_ && pockets_) {
		// ITEM's GIVE went straight from the bag to the paper: the party screen is next.
		give_ = Give{};
		give_->item = mail_.paper;
		give_->fromMember = give_->mail = true;
		give_->member = *std::exchange(bagFor_, std::nullopt);
		give_->name = members_.at(give_->member) ? members_[give_->member]->name : std::vector<std::uint16_t>{};
		pocketMemory_ = pockets_->at;
		pockets_.reset();
	}
	if (!give_) {
		return true;
	}
	if (*end == LetterEnd::Written && give_->member < game.wild().party.size()) {
		mail_.written = WrittenMail{give_->member, mail_.screen.mail(), give_->record};
		answerWritten(*give_, *giveArt_, *itemMenuArt_, letterFrames_);
	} else {
		constexpr std::uint8_t kStopped = 1, kStoppedAfterSwitch = 2;  // the game puts one in the bag at the switch's YES too
		endGive(give_->held == 0 ? kStopped : kStoppedAfterSwitch);
	}
	return true;
}

// GIVE is over: the bag again, the members, or the mailbox, which hears how many `papers` go to the bag.
void FieldMenus::endGive(std::uint8_t papers) {
	if (give_->record) {
		mailbox_.rewriteDone(papers);
	}
	if (!give_->fromMember) {
		partyCursor_.reset();
	}
	give_.reset();
}

// MAIL's READ and TAKE for the member of the open menu.
void FieldMenus::mailOfMember(const Game &game, std::uint8_t member, MemberItem row) {
	const auto record = sim::mailbox::letterOf(game.scripts().letters, game.wild().party.at(member));
	const auto mail = record ? formats::mailOf(*record) : std::nullopt;
	if (row == MemberItem::Read && mail) {
		readLetter(*mail, LetterFrom::Party);
		return;
	}
	memberMenu_.reset();
	if (row == MemberItem::Take && readItemMenuParts()) {
		if (!mail_.takeArt) {
			auto art = readMailTakeArt(*tree_, partyArt_.font.glyphs.size());
			if (!art) {
				mail_.error = art.error();
				return;
			}
			mail_.takeArt = std::move(*art);
		}
		mail_.take = startMailTake(*mail_.takeArt, member, letterFrames_);
	}
}

void FieldMenus::stepTakeLetter(const Game &game, const input::Actions &pressed) {
	const auto &party = game.wild().party;
	const auto end = mail_.take->member < party.size()
						 ? stepMailTake(*mail_.take, *mail_.takeArt, pressed, pointer_, letterFrames_, sounds_)
						 : std::optional(MailTakeEnd::Back);
	if (!end) {
		return;
	}
	const std::uint8_t member = mail_.take->member;
	if (*end == MailTakeEnd::Back) {
		mail_.take.reset();
		return;
	}
	bool room = false;
	if (*end == MailTakeEnd::ToPc) {
		const auto &box = game.scripts().mailbox;
		room = box && sim::mailbox::filled(*box).size() < box->size();
		memberAsks_.mailed = room ? std::optional(member) : std::nullopt;
	} else {
		room = sim::bag::room(game.wild().bag, game.itemPockets(), party[member].item, 1).value_or(false);
		memberAsks_.taken = room ? std::optional(member) : std::nullopt;
	}
	answerMailTake(*mail_.take, *mail_.takeArt, *end, room, letterFrames_);
}

// The letter's picture, and its fade to black, over what the other screens drew.
rom::Result<void> FieldMenus::letterOverlay(render::Renderer &renderer) {
	if (mail_.error) {
		return std::unexpected(*std::exchange(mail_.error, std::nullopt));
	}
	if (mail_.screen.covers()) {
		if (mail_.screen.changed() || !mail_.texture) {
			const MailboxMenu::Look look{&menu_, &text_, &font_, &phraseArt_, &partyArt_.iconColors, &yes_, &no_};
			if (auto kept = keep(renderer, mail_.texture, mail_.screen.picture(look)); !kept) {
				return kept;
			}
			mailbox_.redraw();
		}
		overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, mail_.texture.get()});
	} else {
		mail_.screen.redraw();
	}
	return mailBlack(renderer, mail_.screen.black());
}

rom::Result<void> FieldMenus::mailBlack(render::Renderer &renderer, std::uint8_t black) {
	if (black == 0) {
		return {};
	}
	if (mail_.blackDrawn != black || !mail_.black) {
		if (auto kept = keep(renderer, mail_.black, fadePicture(false, black)); !kept) {
			return kept;
		}
		mail_.blackDrawn = black;
	}
	overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, mail_.black.get()});
	return {};
}

}  // namespace pt::apps
