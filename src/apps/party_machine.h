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

struct MachineArt {
	formats::Message tm, hm, contained;  // bank 7
	std::vector<std::uint16_t> prompt;
	std::array<std::vector<std::uint16_t>, 3> labels;  // ABLE!, UNABLE!, LEARNED, by sim::machine::Fit
	formats::Message learned, notCompatible, known;
};
[[nodiscard]] rom::Result<MachineArt> readMachineArt(const fs::Tree &tree, std::size_t glyphs);

// Booted: the first message prints in the bag, then A or B goes on. Contained: the second, a page at a time; YES/NO
// opens after its last (Asking). Choosing: the party screen's cursor picks a member. Answer: the answer prints over
// the party screen, then A or B goes back to the bag.
enum class TeachStage : std::uint8_t { Booted, Contained, Asking, Choosing, Answer };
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
	std::vector<std::uint16_t> sounds;  // asked for by the last step
	bool operator==(const Teach &) const = default;
};
// What a step ends in: back to the bag, the party screen to open, or the move taught now (play writes it).
enum class TeachEnd : std::uint8_t { Back, Choose, Taught };

// Opens the bag's first message for `item`, whose move is `move`.
[[nodiscard]] Teach openTeach(const MachineArt &art, std::uint16_t item, std::uint16_t move, bool hidden,
							  std::vector<std::uint16_t> moveName, std::uint8_t each);
// One frame of the bag's part (Booted, Contained, Asking) or of the answer. YES opens the party screen (Choose); NO or
// B goes back. A printed page waits for A or B (kPageSound).
[[nodiscard]] std::optional<TeachEnd> stepTeach(Teach &teach, const MachineArt &art, const input::Actions &pressed,
												std::uint8_t each);
// The member at the cursor picked, its label `fit` and `free` whether it has a free move slot: plays
// kPocketChoiceSound and prints the answer. Taught when it learns the move; none, with nothing printed, for an egg
// and for a member with four moves (forgetting one is not done, O212).
[[nodiscard]] std::optional<TeachEnd> pickForTeach(Teach &teach, const MachineArt &art, std::uint8_t member,
												   sim::machine::Fit fit, bool free, std::vector<std::uint16_t> name,
												   bool egg, std::uint8_t each);
// The bag's part over the bag's picture `out`: the message in the full message box, and YES/NO as TRASH's.
void drawTeachInBag(render::Picture &out, const MachineArt &art, const ItemMenuArt &items, const formats::Font &font,
					const Teach &teach);
// The party screen's part over its picture `out`: each member's label where its HP would be, and the answer.
void drawTeachInParty(render::Picture &out, const MachineArt &art, const PartyArt &party, const Teach &teach,
					  std::span<const std::optional<sim::machine::Fit>> fits);

}  // namespace pt::apps
