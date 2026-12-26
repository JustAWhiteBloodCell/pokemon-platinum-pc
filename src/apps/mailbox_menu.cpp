#include "apps/mailbox_menu.h"

#include <algorithm>
#include <string>
#include <utility>

#include "apps/field_menu.h"
#include "apps/menu_draw.h"
#include "apps/party_give.h"
#include "apps/party_screen.h"
#include "apps/play.h"
#include "apps/pointing.h"
#include "sim/mailbox.h"

namespace pt::apps {

namespace {

using input::Action;

// The party screen's words for GIVE: the letter given, and a member that holds an item.
constexpr std::uint16_t kTransferredEntry = 127, kHoldsItemEntry = 128;
constexpr std::uint16_t kListSound = 0x5DC, kLeaveLetterSound = 0x5E3;
constexpr std::uint8_t kCloseFrames = 5;  // from the press that leaves the list until the script goes on
constexpr std::uint8_t kYes = 0, kNo = 1;
constexpr std::uint8_t kMenuRead = 0, kMenuErase = 1, kMenuGive = 2;
constexpr int kYesNoWidth = 64;  // the YES/NO window with its frame

// The fades around the letter and the party screen: six steps of two frames, and the black between them.
constexpr std::uint16_t kFadeFrames = 12, kStepFrames = 2, kSteps = 6;
constexpr std::uint16_t kBlackBeforeLetter = 37, kBlackAfterLetter = 101;
// From A on the letter until the black, which comes at once.
constexpr std::uint16_t kLetterLeaves = 13;

std::uint8_t outLevel(std::uint16_t frame) {
	const auto step = std::min<std::uint16_t>(static_cast<std::uint16_t>(frame / kStepFrames + 1), kSteps);
	return static_cast<std::uint8_t>(step * kBlendFull / kSteps);
}

}  // namespace

rom::Result<void> MailboxMenu::read(const fs::Tree &tree, std::size_t glyphs) {
	if (art_) {
		return {};
	}
	auto art = readMailboxArt(tree, glyphs);
	if (!art) {
		return std::unexpected(art.error());
	}
	auto bytes = tree.member(kBankArchive, kPartyBank);
	auto party = bytes ? formats::readBank(*bytes, glyphs) : std::unexpected(rom::Error{bytes.error().message});
	if (!party || party->size() <= std::max(kHoldsItemEntry, kGivePromptEntry)) {
		return std::unexpected(rom::Error{"the mailbox: the party screen's texts do not read"});
	}
	prompt_ = characters((*party)[kGivePromptEntry]);
	given_ = (*party)[kTransferredEntry];
	refusal_ = (*party)[kHoldsItemEntry];
	art_ = std::move(*art);
	return {};
}

std::optional<rom::Error> MailboxMenu::takeError() { return std::exchange(error_, std::nullopt); }
std::optional<MailboxAsk> MailboxMenu::takeAsk() { return std::exchange(ask_, std::nullopt); }

std::optional<MailboxStage> MailboxMenu::stage() const {
	return state_ ? std::optional(state_->stage) : std::nullopt;
}

void MailboxMenu::takeRows(const Game &game) {
	rows_.clear();
	records_.clear();
	kinds_.clear();
	const auto &box = game.scripts().mailbox;
	if (!box) {
		return;
	}
	for (const std::uint8_t record : sim::mailbox::filled(*box)) {
		if (const auto mail = formats::mailOf((*box)[record])) {
			records_.push_back(record);
			kinds_.push_back(mail->kind);
			rows_.push_back({mail->name, mail->gender != 0});
		}
	}
}

void MailboxMenu::enter(MailboxStage stage) {
	state_->stage = stage;
	state_->frames = 0;
	state_->asking = false;
}

MessageBuffers MailboxMenu::buffers() const {
	MessageBuffers out{};
	if (mail_) {
		out[0] = mail_->name;
	}
	return out;
}

void MailboxMenu::say(MailboxEntry entry, std::uint16_t page, std::uint8_t each) {
	state_->entry = entry;
	startBagPrinting(state_->print, lineBreaksOf(art_->text(entry), page, buffers()), each, page > 0);
	state_->print.box.page = page;
}

// The list again; its cursor and scroll stay inside it after a letter has gone.
void MailboxMenu::backToList() {
	enter(MailboxStage::List);
	state_->given = false;
	state_->cursor = std::min(state_->cursor, rows_.size());
	state_->top = mailboxTop(state_->top, state_->cursor, rows_.size() + 1);
	mail_.reset();
	paper_.reset();
}

void MailboxMenu::answerErase(bool bagTook) {
	if (state_) {
		say(bagTook ? MailboxEntry::InBag : MailboxEntry::BagFull, 0, 1);
		if (state_->stage != MailboxStage::FromParty) {
			enter(MailboxStage::Notice);
		}
	}
}

std::optional<std::uint8_t> MailboxMenu::rewriting() const {
	return stage() == MailboxStage::Rewriting ? std::optional(state_->record) : std::nullopt;
}

// Back from the party screen, or from the paper, which are black by now.
void MailboxMenu::leaveBlack() {
	enter(MailboxStage::FromParty);
	state_->frames = kLetterLeaves;
}

void MailboxMenu::rewriteDone(std::uint8_t papers) {
	if (!rewriting()) {
		return;
	}
	if (papers == 0) {
		mail_.reset();
	} else {
		ask_ = EraseMail{state_->record, papers};
	}
	leaveBlack();
}

bool MailboxMenu::step(const fs::Tree &tree, const Game &game, std::size_t glyphs, const MailboxInput &in) {
	if (game.scripts().screen != script::Screen::Mailbox) {
		state_.reset();  // a state loaded without 435's screen closes it
		closed_ = false;
		return false;
	}
	if (closed_) {
		if (closing_ > 0 && --closing_ == 0) {
			ask_ = CloseMailbox{};
		}
		return true;
	}
	if (!state_) {
		if (auto ready = read(tree, glyphs); !ready) {
			error_ = ready.error();
			closed_ = true;
			closing_ = 1;
			return true;
		}
		state_.emplace();
	}
	takeRows(game);
	// The letter picked is gone in a state loaded since: the list again.
	const bool about = state_->stage != MailboxStage::List && state_->stage != MailboxStage::Notice &&
					   state_->stage != MailboxStage::FromParty && !state_->given &&
					   state_->stage != MailboxStage::Rewriting;
	if ((about && !std::ranges::contains(records_, state_->record)) || state_->cursor > rows_.size()) {
		backToList();
	}
	++state_->frames;
	switch (state_->stage) {
	case MailboxStage::List:
		stepList(in);
		break;
	case MailboxStage::Menu:
		stepMenu(game, tree, in);
		break;
	case MailboxStage::EraseIt:
	case MailboxStage::HoldIt:
	case MailboxStage::Notice:
		stepQuestion(in);
		break;
	case MailboxStage::Party:
	case MailboxStage::PartySays:
		stepParty(game, in);
		break;
	case MailboxStage::ToLetter:
	case MailboxStage::Letter:
	case MailboxStage::FromLetter:
	case MailboxStage::ToParty:
	case MailboxStage::FromParty:
		stepFade(in);
		break;
	case MailboxStage::Rewriting:
		return false;  // the menus' GIVE has the frame
	}
	return true;
}

void MailboxMenu::stepList(const MailboxInput &in) {
	State &s = *state_;
	const std::size_t count = rows_.size() + 1, before = s.cursor;
	const auto pixel = pointing::pixel(in.pointer);
	const auto row = pixel ? mailboxRowAt(*pixel, s.top, count) : std::nullopt;
	const input::Actions keys = pointing::pickRow(s.cursor, row, in.pressed, in.pointer);
	if (input::has(keys, Action::Up) && s.cursor > 0) {
		--s.cursor;
	} else if (input::has(keys, Action::Down) && s.cursor + 1 < count) {
		++s.cursor;
	}
	// The mouse picks among the rows shown: only the keys scroll the list.
	if (!row || !(in.pointer.moved || in.pointer.clicked)) {
		s.top = mailboxTop(s.top, s.cursor, count);
	}
	const bool confirm = input::has(keys, Action::Confirm);
	const bool leaves = input::has(keys, Action::Cancel) || (confirm && s.cursor == rows_.size());
	if (s.cursor != before || confirm || leaves) {
		in.sounds.push_back(kListSound);
	}
	if (leaves) {
		closed_ = true;
		closing_ = kCloseFrames;
		state_.reset();
	} else if (confirm) {
		s.record = records_[s.cursor];
		s.menu = 0;
		mail_ = formats::Mail{.kind = kinds_[s.cursor], .name = rows_[s.cursor].name};
		say(MailboxEntry::Which, 0, in.letterFrames);
		enter(MailboxStage::Menu);
	}
}

void MailboxMenu::stepMenu(const Game &game, const fs::Tree &tree, const MailboxInput &in) {
	State &s = *state_;
	if (!s.print.box.printed()) {
		(void)bagPrintingFrame(s.print, in.letterFrames);
		return;  // no key works until the question is out
	}
	const std::uint8_t before = s.menu;
	const auto pixel = pointing::pixel(in.pointer);
	const auto row = pixel ? mailMenuRowAt(*pixel) : std::nullopt;
	const input::Actions keys = pointing::pickRow(s.menu, row, in.pressed, in.pointer);
	if (input::has(keys, Action::Up) && s.menu > 0) {
		--s.menu;
	} else if (input::has(keys, Action::Down) && s.menu + 1 < static_cast<int>(kMailMenuRows)) {
		++s.menu;
	}
	const bool confirm = input::has(keys, Action::Confirm), cancel = input::has(keys, Action::Cancel);
	if (s.menu != before || confirm || cancel) {
		in.sounds.push_back(kListSound);
	}
	if (cancel) {
		backToList();
	} else if (confirm && s.menu == kMenuRead) {
		mail_ = formats::mailOf((*game.scripts().mailbox)[s.record]);
		auto paper = readPaperArt(tree, mail_->kind);
		auto icons = paper ? readMailIcons(tree, *mail_) : std::unexpected(paper.error());
		if (!icons) {
			error_ = icons.error();
			backToList();
			return;
		}
		paper_ = std::move(*paper);
		icons_ = std::move(*icons);
		enter(MailboxStage::ToLetter);
	} else if (confirm && s.menu == kMenuErase) {
		say(MailboxEntry::EraseIt, 0, in.letterFrames);
		enter(MailboxStage::EraseIt);
	} else if (confirm && s.menu == kMenuGive) {
		s.party = 0;
		s.partyFrames = 0;
		s.rewrites = false;
		enter(MailboxStage::ToParty);
	} else if (confirm) {
		backToList();
	}
}

// ERASE's questions, a page at a time, with YES/NO after the last; and the notices, which A or B closes.
void MailboxMenu::stepQuestion(const MailboxInput &in) {
	State &s = *state_;
	const bool notice = s.stage == MailboxStage::Notice;
	if (s.asking) {
		const std::uint8_t before = s.yesNo;
		const auto row = pointing::rowAt(in.pointer, kYesNoAt[0], kYesNoAt[1], kYesNoWidth, 2);
		const input::Actions keys = pointing::pickRow(s.yesNo, row, in.pressed, in.pointer);
		if (input::has(keys, Action::Up)) {
			s.yesNo = kYes;
		} else if (input::has(keys, Action::Down)) {
			s.yesNo = kNo;
		}
		const bool confirm = input::has(keys, Action::Confirm), cancel = input::has(keys, Action::Cancel);
		if (s.yesNo != before || confirm || cancel) {
			in.sounds.push_back(kListSound);
		}
		if (confirm || cancel) {
			answer(confirm && s.yesNo == kYes, in);
		}
		return;
	}
	const input::Actions keys = pointing::goesOn(in.pressed, in.pointer);
	const bool pressed = input::has(keys, Action::Confirm) || input::has(keys, Action::Cancel);
	const std::uint16_t page = s.print.box.page;
	if (page + 1 < pagesOf(art_->text(s.entry))) {
		if (!s.print.box.printed()) {
			(void)bagPrintingFrame(s.print, in.letterFrames);
		} else if (pressed) {
			in.sounds.push_back(kPageSound);
			say(s.entry, static_cast<std::uint16_t>(page + 1), in.letterFrames);
		} else {
			stepArrow(s.print.box, true);
		}
		return;
	}
	const bool out = s.print.box.printed() && s.print.after >= kGiveYesNoAfter;
	if (!out) {
		(void)bagPrintingFrame(s.print, in.letterFrames);
	} else if (!notice) {
		s.asking = true;
		s.yesNo = kYes;
	} else if (pressed) {
		backToList();
	}
}

void MailboxMenu::answer(bool yes, const MailboxInput &in) {
	if (state_->stage == MailboxStage::EraseIt && yes) {
		say(MailboxEntry::HoldIt, 0, in.letterFrames);
		enter(MailboxStage::HoldIt);
	} else if (state_->stage == MailboxStage::EraseIt) {
		backToList();
	} else if (yes) {
		paperItem_ = sim::mailbox::paperOf(mail_->kind);
		state_->rewrites = true;
		enter(MailboxStage::ToParty);
	} else {
		ask_ = EraseMail{state_->record};
	}
}

void MailboxMenu::stepParty(const Game &game, const MailboxInput &in) {
	State &s = *state_;
	const auto &party = game.wild().party;
	++s.partyFrames;
	if (s.stage == MailboxStage::PartySays) {
		const input::Actions keys = pointing::goesOn(in.pressed, in.pointer);
		if (!s.print.box.printed()) {
			(void)bagPrintingFrame(s.print, in.letterFrames);
		} else if (input::has(keys, Action::Confirm) || input::has(keys, Action::Cancel)) {
			if (!s.given) {
				say(MailboxEntry::Stopped, 0, in.letterFrames);
			}
			enter(MailboxStage::FromParty);
		}
		return;
	}
	const std::size_t members = std::min<std::size_t>(party.size(), 6);
	const auto stops = static_cast<std::uint8_t>(members + 1);
	const std::uint8_t before = s.party;
	const input::Actions keys = pointedParty(s.party, members, in.pressed, in.pointer);
	if (input::has(keys, Action::Up) || input::has(keys, Action::Left)) {
		s.party = static_cast<std::uint8_t>((s.party + stops - 1) % stops);
	} else if (input::has(keys, Action::Down) || input::has(keys, Action::Right)) {
		s.party = static_cast<std::uint8_t>((s.party + 1) % stops);
	}
	const bool confirm = input::has(keys, Action::Confirm);
	const bool back = input::has(keys, Action::Cancel) || (confirm && s.party == members);
	const bool egg = confirm && !back && party[s.party].egg;
	if (s.party != before || confirm || back) {
		in.sounds.push_back(egg ? kBuzzerSound : kListSound);
	}
	if (back) {
		say(MailboxEntry::Stopped, 0, in.letterFrames);
		enter(MailboxStage::FromParty);
	} else if (confirm && !egg) {
		s.given = party[s.party].item == 0;
		startBagPrinting(s.print, lineBreaksOf(partyMessage(), 0), in.letterFrames);
		s.print.box.page = 0;
		if (s.given) {
			ask_ = GiveMail{s.record, s.party};
			mail_.reset();
		}
		enter(MailboxStage::PartySays);
	}
}

void MailboxMenu::stepFade(const MailboxInput &in) {
	State &s = *state_;
	switch (s.stage) {
	case MailboxStage::ToLetter:
	case MailboxStage::ToParty:
		if (s.frames >= kFadeFrames + kBlackBeforeLetter) {
			enter(s.stage == MailboxStage::ToLetter ? MailboxStage::Letter
				  : s.rewrites						? MailboxStage::Rewriting
													: MailboxStage::Party);
		}
		return;
	case MailboxStage::Letter: {
		const input::Actions keys = pointing::goesOn(in.pressed, in.pointer);
		if (input::has(keys, Action::Confirm) || input::has(keys, Action::Cancel)) {
			in.sounds.push_back(kLeaveLetterSound);
			enter(MailboxStage::FromLetter);
		}
		return;
	}
	case MailboxStage::FromLetter:
	case MailboxStage::FromParty:
		if (s.frames >= kLetterLeaves + kBlackAfterLetter + kFadeFrames) {
			// A letter not given is still picked: the game says so before the list.
			if (s.stage == MailboxStage::FromParty && mail_) {
				enter(MailboxStage::Notice);
			} else {
				backToList();
			}
		}
		return;
	default:
		return;
	}
}

std::uint8_t MailboxMenu::black() const {
	if (!state_) {
		return 0;
	}
	const std::uint16_t frames = state_->frames;
	switch (state_->stage) {
	case MailboxStage::Rewriting:
		return kBlendFull;  // until the menus' party screen shows
	case MailboxStage::ToLetter:
	case MailboxStage::ToParty:
		return frames < kStepFrames ? std::uint8_t{0} : outLevel(static_cast<std::uint16_t>(frames - kStepFrames));
	case MailboxStage::FromLetter:
	case MailboxStage::FromParty: {
		if (frames < kLetterLeaves) {
			return 0;
		}
		const int in = frames - kLetterLeaves - kBlackAfterLetter;
		return in < 0 ? std::uint8_t{kBlendFull}
					  : static_cast<std::uint8_t>(kBlendFull - outLevel(static_cast<std::uint16_t>(in)));
	}
	default:
		return 0;
	}
}

std::optional<MailParty> MailboxMenu::party() const {
	if (!state_) {
		return std::nullopt;
	}
	const bool shown = state_->stage == MailboxStage::Party || state_->stage == MailboxStage::PartySays ||
					   (state_->stage == MailboxStage::FromParty && state_->frames < kLetterLeaves);
	if (!shown) {
		return std::nullopt;
	}
	return MailParty{state_->party, state_->partyFrames, state_->stage != MailboxStage::Party, state_->print};
}

bool MailboxMenu::changed() {
	State now = *state_;
	now.frames = black();  // the frames alone change no picture, nor the arrow's within one of its pictures
	if (const auto arrow = arrowOf(now.print.box)) {
		now.print.box.arrow = static_cast<std::uint8_t>(*arrow + 1);
	}
	if (drawn_ == now && rowsDrawn_ == rows_) {
		return false;
	}
	drawn_ = now;
	rowsDrawn_ = rows_;
	return true;
}

render::Picture MailboxMenu::picture(const Look &look) const {
	const State &s = *state_;
	const bool letterShown = s.stage == MailboxStage::Letter ||
							 (s.stage == MailboxStage::FromLetter && s.frames < kLetterLeaves);
	render::Picture out;
	if (letterShown && mail_ && paper_) {
		return letterPicture({&*paper_, look.phrases, &icons_, look.iconColors, look.font}, *mail_);
	}
	const bool list = s.stage == MailboxStage::List || s.stage == MailboxStage::FromLetter ||
					  (s.stage == MailboxStage::FromParty && !mail_);
	out = list ? mailboxListPicture(*art_, *look.menu, *look.font, rows_, s.cursor, s.top)
			   : mailMenuPicture(*art_, *look.menu, *look.font, s.menu);
	if (!list) {
		const render::Picture box = messagePicture(art_->text(s.entry), s.print.box.page, *look.font, *look.text,
												   buffers(), {}, bagLettersShown(s.print), 0,
												   arrowOf(s.print.box));
		pasteOpaque(out, box, kMessageBoxAt[0], kMessageBoxAt[1]);
	}
	if (s.asking) {
		pasteOpaque(out, yesNoPicture(*look.menu, *look.font, *look.yes, *look.no, s.yesNo), kYesNoAt[0], kYesNoAt[1]);
	}
	return out;
}

// The mailbox's windows over the field, the letter or GIVE's party screen, then the fade.
rom::Result<void> FieldMenus::mailboxOverlay(render::Renderer &renderer) {
	const auto whole = [&](const std::shared_ptr<const render::Texture> &texture) {
		overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, texture.get()});
	};
	if (const auto party = mailbox_.party()) {
		// Its icons move: drawn each frame.
		std::array<const PartyIcon *, 6> icons{};
		std::array<std::uint8_t, 6> frames{};
		for (std::size_t n = 0; n < members_.size() && n < icons.size(); ++n) {
			if (members_[n]) {
				icons[n] = iconOf(members_[n]->species);
				frames[n] = partyIconFrame(*members_[n], party->frames);
			}
		}
		render::Picture shown = partyPicture(partyArt_, members_, party->cursor, icons, frames,
											 &mailbox_.partyPrompt(), party->says);
		if (party->says) {
			const render::Picture box = messagePicture(mailbox_.partyMessage(), 0, partyArt_.font, partyArt_.box, {}, {},
													   bagLettersShown(party->print));
			pasteOpaque(shown, box, kMessageBoxAt[0], kMessageBoxAt[1]);
		}
		if (auto kept = keep(renderer, mail_.texture, shown); !kept) {
			return kept;
		}
		mailbox_.redraw();
		mail_.screen.redraw();
	} else if (mailbox_.changed() || !mail_.texture) {
		const MailboxMenu::Look look{&menu_, &text_, &font_, &phraseArt_, &partyArt_.iconColors, &yes_, &no_};
		if (auto kept = keep(renderer, mail_.texture, mailbox_.picture(look)); !kept) {
			return kept;
		}
		mail_.screen.redraw();
	}
	whole(mail_.texture);
	return mailBlack(renderer, mailbox_.black());
}

}  // namespace pt::apps
