// USE on a TM or HM from the field bag: the bag's questions, then the party screen in its teaching mode
// (field-menus.md, TMs and HMs).
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "apps/party_screen.h"
#include "apps/play.h"
#include "apps/pocket_screen_menu.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "sim/machine.h"

namespace pt::apps {

// Bank 7's entries: "<move> booted up" for a TM and an HM, then "It contained <move>." with "Teach <move> to a
// Pokémon?" on its second page.
inline constexpr std::uint16_t kTmBootedEntry = 58, kHmBootedEntry = 59, kContainedEntry = 60;
// Bank 453's entries: the prompt, the panels' labels (by sim::machine::Fit) and the answers: learned, not compatible
// (two pages) and already known.
inline constexpr std::uint16_t kTeachPromptEntry = 33, kAbleLabelEntry = 175, kLearnedEntry = 61,
							   kNotCompatibleEntry = 62, kKnownEntry = 63;
// A member with four moves (bag-tm-forget): "forget a move?" (two pages, then YES/NO), "Stop trying to teach?" (YES/NO),
// "did not learn", "Which move should be forgotten?" over the move list, and "1, 2 and... Poof!" (three pages).
inline constexpr std::uint16_t kForgetEntry = 52, kStopEntry = 55, kNotLearnedEntry = 58, kWhichEntry = 59,
							   kForgotEntry = 60;
// Bank 455's (the summary's) "HM moves can't be forgotten now."
inline constexpr std::uint16_t kSummaryBank = 455, kHmKeptEntry = 156;
// The move list: the member's four moves and the new one, last; its cursor's sound and A's and B's.
inline constexpr std::size_t kForgetRows = 5, kNewMoveRow = 4;
inline constexpr std::uint16_t kForgetCursorSound = 0x5DC, kForgetPickSound = 0x5DD;

struct MachineArt {
	formats::Message tm, hm, contained;  // bank 7
	std::vector<std::uint16_t> prompt;
	std::array<std::vector<std::uint16_t>, 3> labels;  // ABLE!, UNABLE!, LEARNED, by sim::machine::Fit
	formats::Message learned, notCompatible, known;
	formats::Message forget, stop, notLearned, which, forgot, hmKept;
};
[[nodiscard]] rom::Result<MachineArt> readMachineArt(const fs::Tree &tree, std::size_t glyphs);

// Booted: the first message prints in the bag, then A or B goes on. Contained: the second, a page at a time; YES/NO
// opens after its last (Asking). Choosing: the party screen's cursor picks a member. Forget and Stop: their question,
// a page at a time, then YES/NO (`asking`). Picking: the move list. Forgot: "Poof!", a page at a time; A or B on its
// last writes the move. Answer: the answer prints over the party screen, then A or B goes back to the bag.
enum class TeachStage : std::uint8_t { Booted, Contained, Asking, Choosing, Forget, Stop, Picking, Forgot, Answer };
struct Teach {
	std::uint16_t item = 0, move = 0;
	bool hidden = false;  // an HM's move
	std::vector<std::uint16_t> moveName;
	TeachStage stage = TeachStage::Booted;
	BagPrinting print;
	std::uint8_t cursor = 0;  // YES 0, NO 1
	std::uint8_t member = 0;
	std::vector<std::uint16_t> name;  // the member's
	std::uint16_t answer = 0;         // the answer's entry
	bool asking = false;              // Forget and Stop: YES/NO is open
	std::array<std::vector<std::uint16_t>, sim::machine::kMoveSlots> knownNames;  // the member's moves'
	std::array<bool, sim::machine::kMoveSlots> knownHidden{};                     // which of them are HMs' moves
	std::uint8_t row = 0;    // Picking: the list's cursor
	bool hmKept = false;     // Picking: the refusal shows until A or B
	std::uint8_t slot = 0;   // the slot the move goes in
	std::vector<std::uint16_t> sounds;  // asked for by the last step
	bool operator==(const Teach &) const = default;
};
// A move taught: play writes it (Game::teachMachine).
struct Taught {
	std::uint8_t member = 0, slot = 0;
	std::uint16_t item = 0;
};
// What a step ends in: back to the bag, the party screen to open, or the move taught now (play writes it).
enum class TeachEnd : std::uint8_t { Back, Choose, Taught };

// Opens the bag's first message for `item`, whose move is `move`.
[[nodiscard]] Teach openTeach(const MachineArt &art, std::uint16_t item, std::uint16_t move, bool hidden,
							  std::vector<std::uint16_t> moveName, std::uint8_t each);
// One frame after the bag's USE, but for Choosing. Asking: YES opens the party screen (Choose); NO or B goes back. A
// printed page waits for A or B (kPageSound). Forget: YES opens the move list, NO asks Stop; Stop: YES prints
// kNotLearnedEntry, NO asks Forget again. Picking: Up and Down move the cursor, not round (kForgetCursorSound); A
// (kForgetPickSound) on the new move asks Stop, on an HM's move shows kHmKeptEntry, on another goes to Forgot; B
// asks Stop. Forgot: A or B after its last page ends Taught, the move to go in `slot`, and prints kLearnedEntry.
[[nodiscard]] std::optional<TeachEnd> stepTeach(Teach &teach, const MachineArt &art, const input::Actions &pressed,
												std::uint8_t each);
// The member picked from the party screen, as the bag's teaching needs it.
struct TeachPick {
	std::uint8_t member = 0;
	sim::machine::Fit fit = sim::machine::Fit::NotAble;
	std::optional<std::uint8_t> free;  // its first free move slot
	bool egg = false;
	std::vector<std::uint16_t> name;
	std::array<std::vector<std::uint16_t>, sim::machine::kMoveSlots> knownNames;
	std::array<bool, sim::machine::kMoveSlots> knownHidden{};
};
// The member at the cursor picked: plays kPocketChoiceSound and prints the answer, or with four moves the question
// whether to forget one. Taught when it learns the move into its free slot; none, with nothing printed, for an egg.
[[nodiscard]] std::optional<TeachEnd> pickForTeach(Teach &teach, const MachineArt &art, TeachPick pick,
												   std::uint8_t each);
// The bag's part over the bag's picture `out`: the message in the full message box, and YES/NO as TRASH's.
void drawTeachInBag(render::Picture &out, const MachineArt &art, const ItemMenuArt &items, const formats::Font &font,
					const Teach &teach);
// The party screen's part over its picture `out`: each member's label where its HP would be, the message and YES/NO
// (`items`'), and in Picking the move list in `frame`'s window at the screen's top right (the summary screen's move
// page that the game opens is not drawn).
void drawTeachInParty(render::Picture &out, const MachineArt &art, const PartyArt &party, const ItemMenuArt &items,
					  const MenuArt &frame, const Teach &teach, std::span<const std::optional<sim::machine::Fit>> fits);

}  // namespace pt::apps
