// USE on medicine from the field bag: the party screen in its item mode (field-menus.md, Medicine).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "apps/party_screen.h"
#include "apps/play.h"
#include "apps/pocket_screen_menu.h"
#include "formats/item.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "sim/medicine.h"

namespace pt::apps {

// Bank 453's labels on the panels for an item that makes a member evolve: ABLE! and UNABLE!.
inline constexpr std::uint16_t kEvolvesLabelEntry = 178, kNotEvolvesLabelEntry = 179;
// Bank 453's entries: the prompt, "It won't have any effect.", "<member>'s HP was restored by <n> points.",
// "<member> regained health.", "<member> became healthy." and the single cures' answers.
inline constexpr std::uint16_t kMedicinePromptEntry = 32, kNoEffectEntry = 105, kRestoredEntry = 64,
							   kRevivedEntry = 70, kHealthyEntry = 71;
inline constexpr std::uint16_t kPoisonCuredEntry = 65, kParalysisCuredEntry = 66, kBurnCuredEntry = 67,
							   kFreezeCuredEntry = 68, kSleepCuredEntry = 91;
// An effort value raised, buffer 1 its stat; one lowered with friendship up, one lowered alone, and friendship up alone.
// The question over a member's moves (a PP item), and PP restored.
inline constexpr std::uint16_t kWhichMoveEntry = 40, kPpRestoredEntry = 69;
inline constexpr std::uint16_t kTrainedEntry = 75, kLoweredFriendlierEntry = 110, kLoweredEntry = 111,
							   kFriendlierEntry = 112;
// The heal's sound, as the HP starts counting up or the cure's answer prints.
inline constexpr std::uint16_t kHealSound = 0x5EC;

struct MedicineArt {
	std::vector<std::uint16_t> prompt;
	std::vector<formats::Message> entries;  // bank 453
	std::array<std::vector<std::uint16_t>, sim::medicine::kEffortStats> stats;  // the stats' names
	std::vector<std::uint16_t> evolves, notEvolves;                             // the panels' labels
};
[[nodiscard]] rom::Result<MedicineArt> readMedicineArt(const fs::Tree &tree, std::size_t glyphs);

// Choosing: the party screen's cursor picks a member; Sacred Ash takes the fainted ones in order instead. Picking: the
// list of the member's moves, for a PP item. NoEffect: the refusal prints. Counting: the member's HP counts up
// to its new value. Answer: the answer prints. Once a message is done, A or B goes back to the bag.
enum class MedicineStage : std::uint8_t { Choosing, Picking, NoEffect, Counting, Answer };
struct Medicine {
	std::uint16_t item = 0;
	MedicineStage stage = MedicineStage::Choosing;
	std::uint8_t member = 0;
	std::vector<std::uint16_t> name;  // the member's, buffer 0
	std::uint16_t from = 0, to = 0;   // the HP before and after
	bool counts = false;              // the item restores HP: its answer waits for the count
	std::uint16_t entry = 0;          // the answer
	std::uint16_t soundAt = 0;        // the frame kHealSound plays on, 0 for none
	std::vector<std::uint16_t> stat;  // the raised stat's name, buffer 1
	std::uint16_t frames = 0;         // since the pick (frame 1)
	std::uint16_t usedAt = 0, answerAt = 0;  // the frames the item is used and the answer starts, but after a count
	std::array<std::vector<std::uint16_t>, sim::medicine::kMoves> moves;  // Picking: the names
	std::uint8_t row = 0;                                                 // Picking: the cursor, then the slot picked
	std::uint8_t next = 0;                                                // Sacred Ash: the next member to look at
	BagPrinting print;
	std::vector<std::uint16_t> sounds;  // asked for by the last step
	bool operator==(const Medicine &) const = default;
};
// An item used on a member, and the slot of the move a PP item was used on.
struct MedicineUsed {
	std::uint8_t member = 0;
	std::uint16_t item = 0;
	std::uint8_t slot = 0;
	bool evolves = false;  // the item makes the member evolve: the scene follows, then the bag
};
// What a step ends in: back to the bag, the item used now (play takes it from the bag and makes its effect), or a
// move picked: pickForMedicine follows.
enum class MedicineEnd : std::uint8_t { Back, Used, Picked };

// The timing (field-menus.md, Medicine), in frames from the pick (frame 1): the item is used on kMedicineUsedAt. An
// item that restores HP plays kHealSound on kCountFrom, and the HP shown rises a point then and every kCountEvery
// frames after; its answer starts printing with the last point (with the first when none is restored). A cure's
// answer starts printing on kCureAnswerAt, and its sound plays on kCureSoundAt; so for an effort value, its sound on
// kTrainedSoundAt, and none for a lowered one.
inline constexpr std::uint16_t kMedicineUsedAt = 3, kCountFrom = 5, kCountEvery = 2, kCureAnswerAt = 4,
							   kCureSoundAt = 6, kTrainedSoundAt = 7;
// After a move is picked everything comes on the next frame. Sacred Ash's next member begins as if picked a frame ago.
inline constexpr std::uint16_t kMovePickedAt = 2, kAshFrames = 2;

// The member at the cursor picked: plays kPocketChoiceSound, and prints kNoEffectEntry when `effect` is none.
void pickForMedicine(Medicine &medicine, const MedicineArt &art, const formats::item::Item &record, std::uint8_t member,
					 const sim::battle::Battler &before, const std::optional<sim::medicine::Effect> &effect,
					 std::vector<std::uint16_t> name, std::uint8_t each);
// A PP item's member picked: plays kPocketChoiceSound and asks which of its moves, `moves` their names.
void askMove(Medicine &medicine, const MedicineArt &art, std::uint8_t member, std::vector<std::uint16_t> name,
			 std::array<std::vector<std::uint16_t>, sim::medicine::kMoves> moves, std::uint8_t each);
// One frame after the pick.
[[nodiscard]] std::optional<MedicineEnd> stepMedicine(Medicine &medicine, const MedicineArt &art,
													  const input::Actions &pressed, std::uint8_t each);
// The HP the member's panel shows while an item's effect is told; none when it shows its own.
[[nodiscard]] std::optional<std::uint16_t> medicineHpShown(const Medicine &medicine);
// The buffers of the answer: the member's name, and the points restored.
[[nodiscard]] MessageBuffers medicineBuffers(const Medicine &medicine);
// The message over the party screen's picture `out`, in the field's message box, and for an item that makes a member
// evolve ABLE! or UNABLE! on each panel, by `members`' `able`.
// While a move is picked, the list of moves too, in `frame`'s window at the screen's top right.
void drawMedicine(render::Picture &out, const MedicineArt &art, const PartyArt &party, const MenuArt &frame,
				  const Medicine &medicine, std::span<const std::optional<PartyMemberShown>> members = {});

}  // namespace pt::apps
