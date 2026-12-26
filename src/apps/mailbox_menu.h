#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "apps/mailbox_view.h"
#include "apps/pocket_screen_menu.h"
#include "formats/mail.h"
#include "input/controls.h"

// Command 435's mailbox in play (docs/design/mail.md).
namespace pt::apps {

class Game;

// List: the letters. Menu: what to do with one, once its question is printed. ToLetter, Letter and FromLetter: READ, from
// the fade out to the fade in. EraseIt and HoldIt: ERASE's two questions. Notice: a message until A or B. ToParty, Party,
// PartySays and FromParty: GIVE, its party screen between the fades, and what it says once a member is picked. Rewriting:
// HoldIt's YES, while the menus' own GIVE has the party screen and the new letter (mail_menus.cpp).
enum class MailboxStage : std::uint8_t {
	List, Menu, EraseIt, HoldIt, Notice, ToLetter, Letter, FromLetter, ToParty, Party, PartySays, FromParty, Rewriting
};

// What the menu asks of the game, once each: a letter erased (answerErase says what became of its paper), a letter
// given to a party member, or the screen closed.
struct EraseMail {
	std::uint8_t record = 0, papers = 1;
};
struct GiveMail {
	std::uint8_t record = 0, member = 0;
};
struct CloseMailbox {};
using MailboxAsk = std::variant<EraseMail, GiveMail, CloseMailbox>;

// What the party screen's picture shows of GIVE.
struct MailParty {
	std::uint8_t cursor = 0;
	std::uint16_t frames = 0;  // since it opened, for the icons
	bool says = false;		   // the message shows instead of the prompt
	BagPrinting print;
};

// A frame's keys and mouse, the game's text speed, and where its sounds go.
struct MailboxInput {
	const input::Actions &pressed;
	const input::Pointer &pointer;
	std::uint8_t letterFrames;
	std::vector<std::uint16_t> &sounds;
};

class MailboxMenu {
public:
	// One frame: opens the screen when the script's is, and steps it. Returns whether it had the frame. An error closes
	// the screen, and takeError gives it.
	bool step(const fs::Tree &tree, const Game &game, std::size_t glyphs, const MailboxInput &in);
	[[nodiscard]] std::optional<rom::Error> takeError();
	[[nodiscard]] std::optional<MailboxAsk> takeAsk();
	void answerErase(bool bagTook);
	// The record whose paper is being given again, and that paper; and the end of it: no `papers` for the bag, as a new
	// letter is given, or else the letter is erased as for NO.
	[[nodiscard]] std::optional<std::uint8_t> rewriting() const;
	[[nodiscard]] std::uint16_t paper() const { return paperItem_; }
	void rewriteDone(std::uint8_t papers);

	[[nodiscard]] bool open() const { return state_.has_value(); }
	[[nodiscard]] std::optional<MailboxStage> stage() const;
	// The rows, the cursor and the letter's menu's, as shown.
	[[nodiscard]] const std::vector<MailboxRow> &rows() const { return rows_; }
	[[nodiscard]] std::size_t cursor() const { return state_ ? state_->cursor : 0; }
	// The party screen's part, while it shows instead of the mailbox.
	[[nodiscard]] std::optional<MailParty> party() const;
	[[nodiscard]] const std::vector<std::uint16_t> &partyPrompt() const { return prompt_; }
	[[nodiscard]] const formats::Message &partyMessage() const { return state_ && state_->given ? given_ : refusal_; }
	// How far the picture is on its way to black, in sixteenths.
	[[nodiscard]] std::uint8_t black() const;
	// The picture, over the field where it is clear; whether it changed since the last call. None on the party screen.
	struct Look {
		const MenuArt *menu = nullptr;
		const MessageArt *text = nullptr;
		const formats::Font *font = nullptr;
		const PhraseArt *phrases = nullptr;
		const formats::g2d::Palettes *iconColors = nullptr;
		const std::vector<std::uint16_t> *yes = nullptr, *no = nullptr;
	};
	[[nodiscard]] bool changed();
	void redraw() { drawn_.reset(); }  // the texture holds another picture now
	[[nodiscard]] render::Picture picture(const Look &look) const;

private:
	struct State {
		MailboxStage stage = MailboxStage::List;
		std::size_t cursor = 0, top = 0;
		std::uint8_t menu = 0;    // the letter's menu's row
		std::uint8_t record = 0;  // the letter picked
		std::uint8_t yesNo = 0;   // YES 0, NO 1
		bool asking = false;      // EraseIt, HoldIt: YES/NO shows
		std::uint16_t frames = 0;  // since the stage began
		std::uint8_t party = 0;    // the party screen's cursor
		std::uint16_t partyFrames = 0;
		bool given = false;        // PartySays: the member holds the letter now
		bool rewrites = false;     // ToParty: for Rewriting
		MailboxEntry entry = MailboxEntry::Which;  // the text in the box
		BagPrinting print;
		bool operator==(const State &) const = default;
	};
	rom::Result<void> read(const fs::Tree &tree, std::size_t glyphs);
	void takeRows(const Game &game);
	void enter(MailboxStage stage);
	void leaveBlack();
	void say(MailboxEntry entry, std::uint16_t page, std::uint8_t each);
	void backToList();
	[[nodiscard]] MessageBuffers buffers() const;
	void stepList(const MailboxInput &in);
	void stepMenu(const Game &game, const fs::Tree &tree, const MailboxInput &in);
	void stepQuestion(const MailboxInput &in);
	void answer(bool yes, const MailboxInput &in);
	void stepParty(const Game &game, const MailboxInput &in);
	void stepFade(const MailboxInput &in);

	std::optional<MailboxArt> art_;  // read as the screen first opens
	std::vector<std::uint16_t> prompt_;
	formats::Message given_, refusal_;
	std::optional<State> state_, drawn_;
	std::vector<std::uint8_t> records_, kinds_;  // the filled ones, and their papers
	std::vector<MailboxRow> rows_, rowsDrawn_;
	std::optional<formats::Mail> mail_;  // the letter picked
	std::optional<PaperArt> paper_;
	std::array<std::optional<formats::g2d::Tiles>, formats::kMailIcons> icons_{};
	std::optional<MailboxAsk> ask_;
	std::optional<rom::Error> error_;
	std::uint16_t paperItem_ = 0;  // Rewriting's
	bool closed_ = false;  // the list has gone; the script's screen is still open
	std::uint8_t closing_ = 0;  // the frames until it is asked to close
};

}  // namespace pt::apps
