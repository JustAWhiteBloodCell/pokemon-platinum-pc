#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "apps/mail_take.h"
#include "apps/mailbox_menu.h"
#include "apps/mailbox_view.h"
#include "apps/phrase_screen.h"
#include "formats/mail.h"
#include "sim/battle/state.h"

// A letter over the menus: written, for a Pokémon that is given its paper, or looked at (docs/design/mail.md, Writing a
// letter, and Reading one from the menus).
namespace pt::apps {

// How the screen was left: a letter looked at, a letter written, or the writing stopped.
enum class LetterEnd : std::uint8_t { Read, Written, Stopped };
// Who opened it: the fades' times differ.
enum class LetterFrom : std::uint8_t { Party, Bag, Mailbox };

// Opening and Leaving: the fades to and from the screen that opened it. Look: a letter to look at. Write: the plates.
// Empty: the message for a letter without words. Stop: the question whether to stop. ToPhrase, Phrase and FromPhrase:
// the phrase screen for a plate, between its fades.
enum class LetterStage : std::uint8_t { Opening, Look, Write, Empty, Stop, ToPhrase, Phrase, FromPhrase, Leaving };

// The icon the game gives a letter for a party member: the icon's number, its colour row in `rows` (by number less
// kFirstIcon), and the form where the number does not tell it.
inline constexpr std::uint16_t kFirstIcon = 7;
[[nodiscard]] formats::MailIcon mailIconOf(const sim::battle::Battler &b, std::span<const std::uint8_t> rows);
// The letter's icons for `member`: its own and those of the members after it.
[[nodiscard]] std::array<std::optional<formats::MailIcon>, formats::kMailIcons> mailIconsFrom(
	std::span<const sim::battle::Battler> party, std::size_t member, std::span<const std::uint8_t> rows);

class LetterScreen {
public:
	// Opens it to look at `mail`, or to write on it. Refused where the ROM's art does not read.
	[[nodiscard]] rom::Result<void> look(const fs::Tree &tree, formats::Mail mail, LetterFrom from);
	[[nodiscard]] rom::Result<void> write(const fs::Tree &tree, formats::Mail mail, LetterFrom from, std::size_t glyphs);
	void close() { state_.reset(); }

	// One frame, on the last of which it closes and says how it was left.
	[[nodiscard]] std::optional<LetterEnd> step(const MailboxInput &in, const PhraseArt &phrases, const PhraseLocks &locks);

	[[nodiscard]] bool open() const { return state_.has_value(); }
	[[nodiscard]] std::optional<LetterStage> stage() const { return state_ ? std::optional(state_->stage) : std::nullopt; }
	[[nodiscard]] std::size_t plate() const { return state_ ? state_->plate : 0; }
	[[nodiscard]] const std::optional<PhraseScreen> &phrase() const { return phrase_; }
	// The letter as it stands, also after the screen has closed.
	[[nodiscard]] const formats::Mail &mail() const { return mail_; }
	// Whether its picture hides the screen that opened it, and how far that is on its way to black, in sixteenths.
	[[nodiscard]] bool covers() const;
	[[nodiscard]] std::uint8_t black() const;
	// Whether the picture changed since the last call, and the picture.
	[[nodiscard]] bool changed();
	void redraw() { drawn_.reset(); }  // the texture holds another picture now
	[[nodiscard]] render::Picture picture(const MailboxMenu::Look &look) const;

private:
	struct State {
		LetterStage stage = LetterStage::Opening;
		LetterFrom from = LetterFrom::Party;
		bool writes = false;
		LetterEnd end = LetterEnd::Read;
		std::size_t plate = 0;
		std::uint16_t frames = 0;  // since the stage began
		std::uint16_t pulse = 0;   // since the chosen plate began to shine
		bool asking = false;	   // Stop: YES/NO shows
		std::uint8_t yesNo = 0;
		BagPrinting print{};
	};
	// What a drawn picture shows.
	struct Shown {
		formats::Mail mail;
		std::size_t plate = 0;
		std::uint8_t level = 0;
		std::optional<WriterEntry> box;
		std::size_t letters = 0;
		std::optional<std::uint8_t> yesNo;
		std::optional<PhraseView> phrase;
		bool operator==(const Shown &) const = default;
	};
	[[nodiscard]] rom::Result<void> open(const fs::Tree &tree, formats::Mail mail, LetterFrom from);
	[[nodiscard]] Shown shown() const;
	[[nodiscard]] std::uint8_t plateLevel() const;
	void enter(LetterStage stage);
	void say(WriterEntry entry, std::uint8_t each);
	void leave(LetterEnd end);
	void stepPlates(const MailboxInput &in, const PhraseArt &phrases, const PhraseLocks &locks);
	void stepBox(const MailboxInput &in);
	void stepPhraseScreen(const MailboxInput &in);

	std::optional<State> state_;
	std::optional<Shown> drawn_;
	formats::Mail mail_;
	std::optional<PaperArt> paper_;
	std::optional<WriterArt> art_;  // read as a letter is first written
	std::array<std::optional<formats::g2d::Tiles>, formats::kMailIcons> icons_{};
	PhraseChoices choices_;
	std::optional<PhraseScreen> phrase_;
};

// What the menus keep of letters (mail_menus.cpp): the screen; the paper of one written straight from the bag; a letter
// written, until the caller gives it (Game::writeMail); TAKE's questions, their art read as it first asks; and the
// pictures, which the mailbox draws in too.
struct LetterMenus {
	LetterScreen screen;
	std::uint16_t paper = 0;
	std::optional<WrittenMail> written;
	std::optional<rom::Error> error;
	std::optional<MailTakeArt> takeArt;
	std::optional<MailTake> take;
	std::shared_ptr<const render::Texture> texture, black;
	std::uint8_t blackDrawn = 0;
	[[nodiscard]] std::optional<WrittenMail> takeWritten() { return std::exchange(written, {}); }
};

}  // namespace pt::apps
