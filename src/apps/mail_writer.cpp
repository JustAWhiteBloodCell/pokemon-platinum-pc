#include "apps/mail_writer.h"

#include <algorithm>
#include <utility>

#include "apps/menu_draw.h"
#include "apps/party_give.h"
#include "apps/pointing.h"

namespace pt::apps {

namespace {

using input::Action;

constexpr std::uint16_t kMoveSound = 0x5DC, kPlateSound = 0x5DD, kLeaveSound = 0x5E3;
constexpr std::uint8_t kYes = 0, kNo = 1;
constexpr int kYesNoWidth = 64;  // the YES/NO window with its frame

// The writing screen's sentences are kind 3's, and a new phrase starts on its first without words.
constexpr std::uint16_t kLetterSentences = 3;

// The fades (docs/design/mail.md, The fades): the frame of the first step from the press, two frames a step, and the
// frame on which the next picture comes, at once.
struct FadeOut {
	std::uint16_t first = 0, next = 0;
};
constexpr std::uint16_t kStepFrames = 2;
constexpr int kOutSteps = 6;	   // to the paper
constexpr int kPhraseSteps = 5;	   // the phrase screen's, three sixteenths each, the last black
constexpr int kPhraseStep = 3;
constexpr FadeOut kPartyToWriter{4, 36}, kPartyToLetter{5, 42}, kBagToPaper{8, 42}, kPhraseToPaper{7, 37};
// The paper goes black at once.
constexpr std::uint16_t kPaperBlack = 12;
constexpr std::uint16_t kPhraseFadesIn = 54;	// from the A on a plate
constexpr std::uint16_t kPhraseOpen = kPhraseFadesIn + 4 * kStepFrames;	 // the phrase screen in full light
constexpr std::uint16_t kWrittenToParty = 37, kStoppedToBag = 49, kReadToParty = 38, kCheckedToBag = 47;
constexpr std::uint16_t kStoppedToMailbox = kPaperBlack + 1;  // the mailbox's own fade goes on from the black

std::uint8_t stepsOut(std::uint16_t frame, std::uint16_t first, int steps) {
	if (frame < first) {
		return 0;
	}
	const int step = std::min((frame - first) / kStepFrames + 1, steps);
	return static_cast<std::uint8_t>(step * static_cast<int>(kBlendFull) / steps);
}

std::uint16_t backAfter(LetterEnd end, LetterFrom from) {
	switch (end) {
	case LetterEnd::Written: return kWrittenToParty;
	case LetterEnd::Read: return from == LetterFrom::Bag ? kCheckedToBag : kReadToParty;
	case LetterEnd::Stopped:
		return from == LetterFrom::Mailbox ? kStoppedToMailbox : from == LetterFrom::Bag ? kStoppedToBag : kWrittenToParty;
	}
	return kReadToParty;
}

}  // namespace

formats::MailIcon mailIconOf(const sim::battle::Battler &b, std::span<const std::uint8_t> rows) {
	// The species whose forms have icons of their own, with the first of them (form 1's); measured one by one.
	struct FormIcons {
		std::uint16_t species, first;
		std::uint8_t forms;
	};
	constexpr FormIcons kFormIcons[] = {{386, 503, 3}, {201, 507, 27}, {412, 534, 2}, {413, 536, 2}, {422, 538, 1}, {423, 539, 1}};
	// The species that keep one icon: the letter has their form apart.
	constexpr std::uint16_t kFormApart[] = {479, 487, 492};
	constexpr std::uint16_t kEggIcon = 501;
	formats::MailIcon out{.number = static_cast<std::uint16_t>(b.species + kFirstIcon)};
	if (b.egg) {
		out.number = kEggIcon;
	} else if (std::ranges::contains(kFormApart, b.species)) {
		out.form = b.form;
	} else if (b.form > 0) {
		for (const FormIcons &f : kFormIcons) {
			if (f.species == b.species && b.form <= f.forms) {
				out.number = static_cast<std::uint16_t>(f.first + b.form - 1);
			}
		}
	}
	const std::size_t row = out.number - kFirstIcon;
	out.row = row < rows.size() ? rows[row] : std::uint8_t{0};
	return out;
}

std::array<std::optional<formats::MailIcon>, formats::kMailIcons> mailIconsFrom(std::span<const sim::battle::Battler> party,
																				std::size_t member,
																				std::span<const std::uint8_t> rows) {
	std::array<std::optional<formats::MailIcon>, formats::kMailIcons> out{};
	for (std::size_t n = 0; n < out.size() && member + n < party.size(); ++n) {
		out[n] = mailIconOf(party[member + n], rows);
	}
	return out;
}

rom::Result<void> LetterScreen::open(const fs::Tree &tree, formats::Mail mail, LetterFrom from) {
	auto paper = readPaperArt(tree, mail.kind);
	auto icons = paper ? readMailIcons(tree, mail) : std::unexpected(paper.error());
	if (!icons) {
		return std::unexpected(icons.error());
	}
	paper_ = std::move(*paper);
	icons_ = std::move(*icons);
	mail_ = std::move(mail);
	phrase_.reset();
	drawn_.reset();
	state_ = State{.from = from};
	return {};
}

rom::Result<void> LetterScreen::look(const fs::Tree &tree, formats::Mail mail, LetterFrom from) {
	return open(tree, std::move(mail), from);
}

rom::Result<void> LetterScreen::write(const fs::Tree &tree, formats::Mail mail, LetterFrom from, std::size_t glyphs) {
	if (!art_) {
		auto art = readWriterArt(tree, glyphs);
		if (!art) {
			return std::unexpected(art.error());
		}
		art_ = std::move(*art);
	}
	if (auto opened = open(tree, std::move(mail), from); !opened) {
		return opened;
	}
	state_->writes = true;
	return {};
}

void LetterScreen::enter(LetterStage stage) {
	state_->stage = stage;
	state_->frames = 0;
	state_->pulse = 0;
	state_->asking = false;
}

void LetterScreen::leave(LetterEnd end) {
	state_->end = end;
	enter(LetterStage::Leaving);
}

void LetterScreen::say(WriterEntry entry, std::uint8_t each) {
	startBagPrinting(state_->print, lineBreaksOf(art_->text(entry), 0), each);
	state_->print.box.page = 0;
}

std::optional<LetterEnd> LetterScreen::step(const MailboxInput &in, const PhraseArt &phrases, const PhraseLocks &locks) {
	if (!state_) {
		return std::nullopt;
	}
	State &s = *state_;
	++s.frames;
	++s.pulse;
	switch (s.stage) {
	case LetterStage::Opening:
		if (s.frames >= (s.writes ? kPartyToWriter : s.from == LetterFrom::Bag ? kBagToPaper : kPartyToLetter).next) {
			enter(s.writes ? LetterStage::Write : LetterStage::Look);
		}
		break;
	case LetterStage::Look: {
		const input::Actions keys = pointing::goesOn(in.pressed, in.pointer);
		if (input::has(keys, Action::Confirm) || input::has(keys, Action::Cancel)) {
			in.sounds.push_back(kLeaveSound);
			leave(LetterEnd::Read);
		}
		break;
	}
	case LetterStage::Write:
		stepPlates(in, phrases, locks);
		break;
	case LetterStage::Empty:
	case LetterStage::Stop:
		stepBox(in);
		break;
	case LetterStage::ToPhrase:
		if (s.frames >= kPhraseOpen) {
			enter(LetterStage::Phrase);
		} else if (s.frames >= kPhraseFadesIn) {
			stepPhrase(*phrase_, {}, choices_);
		}
		break;
	case LetterStage::Phrase:
		stepPhraseScreen(in);
		break;
	case LetterStage::FromPhrase:
		if (s.frames >= kPhraseToPaper.next) {
			phrase_.reset();
			enter(LetterStage::Write);
		}
		break;
	case LetterStage::Leaving:
		if (s.frames >= backAfter(s.end, s.from)) {
			const LetterEnd end = s.end;
			state_.reset();
			return end;
		}
		break;
	}
	return std::nullopt;
}

void LetterScreen::stepPlates(const MailboxInput &in, const PhraseArt &phrases, const PhraseLocks &locks) {
	State &s = *state_;
	const std::size_t before = s.plate;
	const auto pixel = pointing::pixel(in.pointer);
	const input::Actions keys =
		pointing::pickRow(s.plate, pixel ? writerPlateAt(*pixel) : std::nullopt, in.pressed, in.pointer);
	const bool button = s.plate >= kConfirmPlate;
	if (input::has(keys, Action::Up)) {
		s.plate = button ? kConfirmPlate - 1 : s.plate > 0 ? s.plate - 1 : 0;
	} else if (input::has(keys, Action::Down) && !button) {
		++s.plate;
	} else if (button && (input::has(keys, Action::Left) || input::has(keys, Action::Right))) {
		s.plate = s.plate == kConfirmPlate ? kCancelPlate : kConfirmPlate;
	}
	const bool confirm = input::has(keys, Action::Confirm);
	if (input::has(keys, Action::Cancel) || (confirm && s.plate == kCancelPlate)) {
		in.sounds.push_back(kPlateSound);
		say(WriterEntry::StopGiving, in.letterFrames);
		enter(LetterStage::Stop);
	} else if (confirm && s.plate == kConfirmPlate) {
		const bool written = std::ranges::any_of(mail_.phrases, [](const formats::MailPhrase &p) { return p.kind != formats::kNoMailWord; });
		in.sounds.push_back(written ? kLeaveSound : kPlateSound);
		if (written) {
			leave(LetterEnd::Written);
		} else {
			say(WriterEntry::NothingWritten, in.letterFrames);
			enter(LetterStage::Empty);
		}
	} else if (confirm) {
		in.sounds.push_back(kPlateSound);
		formats::MailPhrase from = mail_.phrases[s.plate];
		if (from.kind >= kPhraseSentenceKinds) {
			from = formats::MailPhrase{.kind = kLetterSentences};
		}
		choices_ = phraseChoices(phrases, from.sentence, locks, from.kind);
		phrase_ = openPhrase(PhraseKind::Sentence, from.kind, {from.kind, from.sentence, from.words[0], from.words[1]}, choices_, locks);
		enter(LetterStage::ToPhrase);
	} else if (s.plate != before) {
		in.sounds.push_back(kMoveSound);
		s.pulse = 0;
	}
}

void LetterScreen::stepBox(const MailboxInput &in) {
	State &s = *state_;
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
			in.sounds.push_back(kMoveSound);
		}
		if (confirm && s.yesNo == kYes) {
			leave(LetterEnd::Stopped);
		} else if (confirm || cancel) {
			enter(LetterStage::Write);
		}
		return;
	}
	if (!s.print.box.printed() || s.print.after < kGiveYesNoAfter) {
		(void)bagPrintingFrame(s.print, in.letterFrames);
		return;
	}
	const input::Actions keys = pointing::goesOn(in.pressed, in.pointer);
	if (s.stage == LetterStage::Stop) {
		s.asking = true;
		s.yesNo = kYes;
	} else if (input::has(keys, Action::Confirm) || input::has(keys, Action::Cancel)) {
		enter(LetterStage::Write);
	}
}

void LetterScreen::stepPhraseScreen(const MailboxInput &in) {
	stepPhrase(*phrase_, pointedPhrase(*phrase_, choices_, in.pressed, in.pointer), choices_);
	in.sounds.insert(in.sounds.end(), phrase_->sounds.begin(), phrase_->sounds.end());
	if (phrase_->end == PhraseEnd::Open) {
		return;
	}
	if (phrase_->end == PhraseEnd::Confirmed) {
		const auto chosen = phraseOf(choices_, phrase_->view);
		mail_.phrases[state_->plate] = {chosen[0], chosen[1], {chosen[2], chosen[3]}};
	}
	enter(LetterStage::FromPhrase);
}

bool LetterScreen::covers() const {
	return state_ && state_->stage != LetterStage::Opening;
}

std::uint8_t LetterScreen::black() const {
	if (!state_) {
		return 0;
	}
	const std::uint16_t frames = state_->frames;
	constexpr auto kBlack = std::uint8_t{kBlendFull};
	switch (state_->stage) {
	case LetterStage::Opening:
		return stepsOut(frames, (state_->writes ? kPartyToWriter : state_->from == LetterFrom::Bag ? kBagToPaper : kPartyToLetter).first,
						kOutSteps);
	case LetterStage::ToPhrase:
		if (frames < kPaperBlack) {
			return 0;
		}
		return frames < kPhraseFadesIn
				   ? kBlack
				   : static_cast<std::uint8_t>(kPhraseStep * (kPhraseSteps - 1 - (frames - kPhraseFadesIn) / kStepFrames));
	case LetterStage::FromPhrase: {
		if (frames < kPhraseToPaper.first) {
			return 0;
		}
		const int step = (frames - kPhraseToPaper.first) / kStepFrames + 1;
		return step >= kPhraseSteps ? kBlack : static_cast<std::uint8_t>(kPhraseStep * step);
	}
	case LetterStage::Leaving:
		return frames < kPaperBlack ? std::uint8_t{0} : kBlack;
	default:
		return 0;
	}
}

// 3 frames after the cursor comes a plate gets lighter by 1 every second frame, darker again the same way, and rests for
// the round's last 6.
std::uint8_t LetterScreen::plateLevel() const {
	constexpr int kFrom = 3, kRound = 52, kUp = kPlateBright - kPlateRest;
	const State &s = *state_;
	if (s.stage != LetterStage::Write || s.pulse < kFrom) {
		return kPlateRest;
	}
	const int step = (s.pulse - kFrom) % kRound / 2 + 1;
	return static_cast<std::uint8_t>(kPlateRest + std::max(step <= kUp ? step : 2 * kUp - step, 0));
}

LetterScreen::Shown LetterScreen::shown() const {
	const State &s = *state_;
	Shown out{mail_, s.plate, plateLevel(), {}, 0, {}, {}};
	if (s.stage == LetterStage::Empty || s.stage == LetterStage::Stop) {
		out.box = s.stage == LetterStage::Stop ? WriterEntry::StopGiving : WriterEntry::NothingWritten;
		out.letters = bagLettersShown(s.print);
		if (s.asking) {
			out.yesNo = s.yesNo;
		}
	}
	const bool phrase = s.stage == LetterStage::Phrase || s.stage == LetterStage::FromPhrase ||
						(s.stage == LetterStage::ToPhrase && s.frames >= kPaperBlack);
	if (phrase && phrase_) {
		out.phrase = phrase_->view;
	}
	return out;
}

bool LetterScreen::changed() {
	Shown now = shown();
	if (drawn_ == now) {
		return false;
	}
	drawn_ = std::move(now);
	return true;
}

render::Picture LetterScreen::picture(const MailboxMenu::Look &look) const {
	const Shown now = shown();
	if (now.phrase) {
		return phraseTop(*look.phrases, *now.phrase);
	}
	const LetterLook letter{&*paper_, look.phrases, &icons_, look.iconColors, look.font};
	if (!state_->writes) {
		return letterPicture(letter, mail_);
	}
	render::Picture out = writerPicture(letter, *art_, mail_, now.plate, now.level);
	if (now.box) {
		const render::Picture box = messagePicture(art_->text(*now.box), 0, *look.font, *look.text, {}, {}, now.letters);
		pasteOpaque(out, box, kMessageBoxAt[0], kMessageBoxAt[1]);
	}
	if (now.yesNo) {
		pasteOpaque(out, yesNoPicture(*look.menu, *look.font, *look.yes, *look.no, *now.yesNo), kYesNoAt[0], kYesNoAt[1]);
	}
	return out;
}

}  // namespace pt::apps
