#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "input/controls.h"
#include "sim/boxes.h"

// Command 171's box screen (docs/design/boxes.md, The screen): the party or a box, a menu on a pick, the box chooser,
// the app's messages and "Continue Box operations?". The screen changes no Pokémon: it asks, and whoever runs it does
// the deposit, withdrawal or release and answers with the refusal, if any, and the boxes as they are after.
namespace pt::apps {

// The app's message bank and the messages it shows by their number in it (docs/re/boxes.md, The app); a refusal's
// is its sim::boxes::Refusal, but the release's move search's, which is a guess. "Continue Box operations?", which B
// asks, is 11 or 12 (`confirmed` as the text B shows; which number was not read).
inline constexpr std::uint16_t kBoxMessageBank = 19, kBoxLabelBank = 18;
inline constexpr std::uint8_t kReleaseAskMessage = 2, kOnlyMoveMessage = 3, kPickMessage = 7, kChooseBoxMessage = 19,
							  kContinueMessage = 12;

// The modes 171 opens it in (docs/re/boxes.md, Command 171); only these two are made.
enum class BoxMode : std::uint8_t { Deposit = 0, Withdraw = 1 };

// What a slot or a party member shows: none for an empty one.
struct Shown {
	std::uint16_t species = 0;
	std::uint8_t form = 0;
	bool egg = false;
	bool operator==(const Shown &) const = default;
};
struct BoxesShown {
	std::uint8_t box = 0;  // the box on screen
	std::array<std::optional<Shown>, sim::boxes::kSlotCount> slots{};
	std::vector<Shown> party;
	bool operator==(const BoxesShown &) const = default;
};

// What the screen asks of whoever runs it.
enum class BoxAsk : std::uint8_t { Deposit, Withdraw, Release };
struct BoxRequest {
	BoxAsk ask = BoxAsk::Deposit;
	std::uint16_t index = 0;  // a party member for Deposit and a release from the party; a slot otherwise
	std::uint8_t box = 0;     // Deposit's box
	bool fromParty = false;   // a release's
	bool operator==(const BoxRequest &) const = default;
};

// The menu's entries (labels of bank 18, docs/re/boxes.md); SUMMARY and MARK are not made.
enum class BoxEntry : std::uint8_t { Store, Withdraw, Release, Cancel };

class BoxScreen {
public:
	BoxScreen(BoxMode mode, BoxesShown shown);
	// One frame: the arrows move the cursor (the party's two columns, the box's six), L and R change the box,
	// Confirm opens the menu or picks, Cancel backs out or asks to continue.
	void step(const input::Actions &pressed);
	// The request, once, after a pick asked for it; then the screen waits for answer().
	[[nodiscard]] std::optional<BoxRequest> request();
	// The request's outcome: refused, the refusal's message is shown; done, `now` is shown.
	void answer(std::optional<sim::boxes::Refusal> refused, BoxesShown now);

	[[nodiscard]] BoxMode mode() const { return mode_; }
	[[nodiscard]] const BoxesShown &shown() const { return shown_; }
	[[nodiscard]] std::uint8_t cursor() const { return cursor_; }  // a party slot or a slot of the box on screen
	[[nodiscard]] bool inParty() const { return mode_ == BoxMode::Deposit; }
	// The menu while open, and its cursor.
	[[nodiscard]] const std::vector<BoxEntry> &menu() const { return menu_; }
	[[nodiscard]] std::uint8_t menuCursor() const { return menuCursor_; }
	// The box chooser's box while it is open.
	[[nodiscard]] std::optional<std::uint8_t> choosing() const { return choosing_; }
	// The message shown, if any, and YES/NO's cursor while a question is open (0 YES).
	[[nodiscard]] std::optional<std::uint8_t> message() const { return message_; }
	[[nodiscard]] std::optional<std::uint8_t> answerCursor() const { return answerCursor_; }
	[[nodiscard]] bool ended() const { return ended_; }

private:
	enum class Question : std::uint8_t { Continue, Release };
	struct Entry {
		BoxEntry entry;
		void (BoxScreen::*pick)();
	};
	void moveCursor(const input::Actions &pressed);
	void openMenu();
	void store();
	void withdraw();
	void release();
	void cancel();
	void stepMenu(const input::Actions &pressed);
	void stepChooser(const input::Actions &pressed);
	void stepAsking(const input::Actions &pressed);
	void ask(std::uint8_t message, Question q);
	[[nodiscard]] bool picked() const;  // whether the cursor is on a Pokémon
	[[nodiscard]] std::vector<Entry> entries() const;

	BoxMode mode_;
	BoxesShown shown_;
	std::uint8_t cursor_ = 0;
	std::vector<BoxEntry> menu_;
	std::uint8_t menuCursor_ = 0;
	std::optional<std::uint8_t> choosing_, message_, answerCursor_;
	Question question_ = Question::Continue;
	std::optional<BoxRequest> request_;
	bool waiting_ = false, ended_ = false;
};

}  // namespace pt::apps
