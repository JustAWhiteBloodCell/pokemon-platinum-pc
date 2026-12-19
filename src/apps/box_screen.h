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
// is its sim::boxes::Refusal's, but the release's move search, whose message was not read: it shows none.
inline constexpr std::uint16_t kBoxMessageBank = 19, kBoxLabelBank = 18;
inline constexpr std::size_t kBoxMessages = 46, kBoxLabels = 80;
// The nature names compare shows, by nature (personality mod 25).
inline constexpr std::uint16_t kNatureBank = 202;
inline constexpr std::size_t kNatureNames = 25;
inline constexpr std::uint8_t kReleaseAskMessage = 2, kPickMessage = 0, kContinueMessage = 12, kChooseBoxMessage = 19;
// The title's menu's message, and JUMP's chooser's (docs/re/boxes.md, The title).
inline constexpr std::uint8_t kTitleMessage = 7, kJumpMessage = 8;
// Move items' messages: the item (in hand, else held), no item, an egg's, "put it in the Bag?", and put there.
inline constexpr std::uint8_t kItemMessage = 25, kNoItemMessage = 28, kEggItemMessage = 34, kStowAskMessage = 26,
							  kStowedMessage = 27;

// The modes 171 opens it in (docs/re/boxes.md, Command 171).
enum class BoxMode : std::uint8_t { Deposit = 0, Withdraw = 1, Move = 2, Items = 3, Compare = 4 };

// What compare shows of a Pokémon (docs/re/boxes.md, Compare): its level, nature (personality mod 25), stats (HP,
// Attack, Defense, Sp. Atk, Sp. Def, Speed, as the page lists them) and moves.
inline constexpr std::size_t kComparedStats = 6;
struct Compared {
	std::uint8_t level = 0;
	std::uint8_t nature = 0;
	std::array<std::uint16_t, kComparedStats> stats{};
	std::array<std::uint16_t, 4> moves{};
	bool operator==(const Compared &) const = default;
};

// What a slot or a party member shows: none for an empty one.
struct Shown {
	std::uint16_t species = 0;
	std::uint8_t form = 0;
	bool egg = false;
	std::uint16_t item = 0;  // held
	Compared compared{};
	bool operator==(const Shown &) const = default;
};
struct BoxesShown {
	std::uint8_t box = 0;    // the box on screen
	std::uint16_t hand = 0;  // move items' item in hand, which play keeps while the screen is open
	std::array<std::optional<Shown>, sim::boxes::kSlotCount> slots{};
	std::vector<Shown> party;
	bool operator==(const BoxesShown &) const = default;
};

// What the screen asks of whoever runs it.
// Show: the box on screen changed (the title's L and R, JUMP, the grid's L and R), so it becomes the current box.
enum class BoxAsk : std::uint8_t { Deposit, Withdraw, Release, Place, Item, StowHand, Show };
struct BoxRequest {
	BoxAsk ask = BoxAsk::Deposit;
	std::uint16_t index = 0;  // a party member for Deposit and a release from the party; a slot otherwise
	std::uint8_t box = 0;     // Deposit's box, Show's
	bool fromParty = false;   // a release's, a place's and an item's
	std::uint16_t to = 0;     // a place's: a party member (the party's size for its end) or a slot
	bool toParty = false;
	sim::boxes::ItemAsk item = sim::boxes::ItemAsk::Take;  // an item's
	bool operator==(const BoxRequest &) const = default;
};

// The menu's entries (labels of bank 18, docs/re/boxes.md); SUMMARY, ITEM, MARK and INFO are not made, nor GIVE
// from the Bag. The title's menu: JUMP and its own CANCEL (WALLPAPER and NAME are not made).
enum class BoxEntry : std::uint8_t {
	Store, Withdraw, Release, Cancel, Move, Place, Shift, Give, Take, Switch, Bag, SetLeft, SetRight, Jump, TitleCancel
};
// Move, move items and compare's buttons: under the box, PARTY POKéMON and CLOSE; under the party, EXIT; and, in
// compare, the box's title, where compare opens.
enum class BoxButton : std::uint8_t { Party, Close, Exit, Title };
// Compare's pages: stats and moves (the conditions' graph between them is not made).
enum class ComparePage : std::uint8_t { Stats, Moves };
// What the mouse is over (controls.md, Party, bag, Pokédex, boxes, the trainer card; boxSpotAt): a place of the
// cursor (a party member, a box slot or a button, by the cursor's own numbering), a row of the menu, YES (0) or NO
// (1), or the box chooser's left part, middle or right part.
struct BoxSpot {
	enum class Kind : std::uint8_t { Cursor, MenuRow, Answer, ChooserLeft, ChooserMiddle, ChooserRight } kind;
	std::uint8_t at = 0;
};

// The Pokémon move mode holds: a party member or a slot.
struct BoxHeld {
	std::uint16_t index = 0;
	bool fromParty = false;
	bool operator==(const BoxHeld &) const = default;
};

class BoxScreen {
public:
	BoxScreen(BoxMode mode, BoxesShown shown);
	// One frame: the arrows move the cursor (the party's two columns, the box's six, move mode's buttons), L and R
	// change the box, Confirm opens the menu, picks or presses a button, Cancel puts back what is held, backs out or
	// asks to continue. In compare, Menu (the DS's touch panel, docs/design/pc.md) shows the panel and turns its
	// page, then hides it.
	void step(const input::Actions &pressed);
	// The mouse, as presses for the next step (controls.md): moving over a place, a menu row or YES/NO puts the
	// cursor there; a click there also presses Confirm. The chooser's parts press Left, Confirm and Right; a click on
	// a message waiting alone presses Confirm. `spot`: what the pointer is over, from boxSpotAt.
	[[nodiscard]] input::Actions pointed(input::Actions pressed, const std::optional<BoxSpot> &spot,
										 const input::Pointer &pointer);
	// The request, once, after a pick asked for it; then the screen waits for answer().
	[[nodiscard]] std::optional<BoxRequest> request();
	// The request's outcome: refused, the refusal's message is shown; done, `now` is shown.
	void answer(std::optional<sim::boxes::Refusal> refused, BoxesShown now);

	[[nodiscard]] BoxMode mode() const { return mode_; }
	[[nodiscard]] const BoxesShown &shown() const { return shown_; }
	[[nodiscard]] std::uint8_t cursor() const { return cursor_; }  // a party slot or a slot of the box on screen
	[[nodiscard]] bool inParty() const { return inParty_; }
	// The button the cursor is on, if any, and what move mode holds.
	[[nodiscard]] std::optional<BoxButton> button() const;
	[[nodiscard]] std::optional<BoxHeld> held() const { return held_; }
	// The menu while open, and its cursor.
	[[nodiscard]] const std::vector<BoxEntry> &menu() const { return menu_; }
	[[nodiscard]] std::uint8_t menuCursor() const { return menuCursor_; }
	// The box chooser's box while it is open: deposit's, or JUMP's (jumping()).
	[[nodiscard]] std::optional<std::uint8_t> choosing() const { return choosing_; }
	[[nodiscard]] bool jumping() const { return jumping_; }
	// The message shown, if any, and YES/NO's cursor while a question is open (0 YES).
	[[nodiscard]] std::optional<std::uint8_t> message() const { return message_; }
	[[nodiscard]] std::optional<std::uint8_t> answerCursor() const { return answerCursor_; }
	[[nodiscard]] bool ended() const { return ended_; }
	// Compare's two sides (left, right), the side the cursor's Pokémon fills, and the panel's page while it is shown.
	[[nodiscard]] const std::array<std::optional<Shown>, 2> &compared() const { return compared_; }
	[[nodiscard]] std::uint8_t side() const { return side_; }
	[[nodiscard]] std::optional<ComparePage> page() const { return page_; }

private:
	enum class Question : std::uint8_t { Continue, Release, Stow, StowHand };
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
	void hold();
	void place();
	void press(BoxButton b);
	void leave();  // CLOSE or B on the grid: put away the hand's item, else ask to continue
	void take();
	void give();
	void swap();
	void stow();
	void askItem(sim::boxes::ItemAsk a);
	void jump();                      // the title's JUMP: the chooser, from the box shown
	void showBox(std::uint8_t box);  // the box on screen changes, and play is asked to make it current
	void set();     // compare's SET: the side turns, and the new side takes the cursor's Pokémon
	void follow();  // compare: the side takes the cursor's Pokémon, if any
	[[nodiscard]] bool buttons() const { return mode_ >= BoxMode::Move; }
	[[nodiscard]] const Shown *pokemon() const;  // the cursor's Pokémon, if any
	void moveOnButtons(const input::Actions &pressed);
	void stepMenu(const input::Actions &pressed);
	void stepChooser(const input::Actions &pressed);
	void stepAsking(const input::Actions &pressed);
	void ask(std::uint8_t message, Question q);
	[[nodiscard]] bool picked() const;  // whether the cursor is on a Pokémon
	[[nodiscard]] std::uint16_t index() const;  // the cursor's party member or slot
	[[nodiscard]] std::vector<Entry> entries() const;

	BoxMode mode_;
	BoxesShown shown_;
	bool inParty_;
	std::uint8_t cursor_ = 0;
	std::optional<BoxHeld> held_;
	std::vector<BoxEntry> menu_;
	std::uint8_t menuCursor_ = 0;
	std::optional<std::uint8_t> choosing_, message_, answerCursor_;
	Question question_ = Question::Continue;
	std::optional<BoxRequest> request_, asked_;
	bool waiting_ = false, ended_ = false, jumping_ = false;
	std::array<std::optional<Shown>, 2> compared_{};
	std::uint8_t side_ = 0;
	std::optional<ComparePage> page_;
};

}  // namespace pt::apps
