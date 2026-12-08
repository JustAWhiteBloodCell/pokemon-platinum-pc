// USE on medicine from the field bag: the party screen in its item mode (field-menus.md, Medicine).
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "apps/play.h"
#include "apps/pocket_screen_menu.h"
#include "formats/item.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "sim/medicine.h"

namespace pt::apps {

// Bank 453's entries: the prompt, "It won't have any effect.", "<member>'s HP was restored by <n> points.",
// "<member> regained health.", "<member> became healthy." and the single cures' answers.
inline constexpr std::uint16_t kMedicinePromptEntry = 32, kNoEffectEntry = 105, kRestoredEntry = 64,
							   kRevivedEntry = 70, kHealthyEntry = 71;
inline constexpr std::uint16_t kPoisonCuredEntry = 65, kParalysisCuredEntry = 66, kBurnCuredEntry = 67,
							   kFreezeCuredEntry = 68, kSleepCuredEntry = 91;
// The heal's sound, as the HP starts counting up or the cure's answer prints.
inline constexpr std::uint16_t kHealSound = 0x5EC;

struct MedicineArt {
	std::vector<std::uint16_t> prompt;
	std::vector<formats::Message> entries;  // bank 453
};
[[nodiscard]] rom::Result<MedicineArt> readMedicineArt(const fs::Tree &tree, std::size_t glyphs);

// Choosing: the party screen's cursor picks a member. NoEffect: the refusal prints. Counting: the member's HP counts up
// to its new value. Answer: the answer prints. Once a message is done, A or B goes back to the bag.
enum class MedicineStage : std::uint8_t { Choosing, NoEffect, Counting, Answer };
struct Medicine {
	std::uint16_t item = 0;
	MedicineStage stage = MedicineStage::Choosing;
	std::uint8_t member = 0;
	std::vector<std::uint16_t> name;  // the member's, buffer 0
	std::uint16_t from = 0, to = 0;   // the HP before and after
	bool counts = false;              // the item restores HP: its answer waits for the count
	std::uint16_t entry = 0;          // the answer
	std::uint16_t frames = 0;         // since the pick (frame 1)
	BagPrinting print;
	std::vector<std::uint16_t> sounds;  // asked for by the last step
	bool operator==(const Medicine &) const = default;
};
// What a step ends in: back to the bag, or the item used now (play takes it from the bag and makes its effect).
enum class MedicineEnd : std::uint8_t { Back, Used };

// The timing (field-menus.md, Medicine), in frames from the pick (frame 1): the item is used on kMedicineUsedAt. An
// item that restores HP plays kHealSound on kCountFrom, and the HP shown rises a point then and every kCountEvery
// frames after; its answer starts printing with the last point (with the first when none is restored). A cure's
// answer starts printing on kCureAnswerAt, and its sound plays on kCureSoundAt.
inline constexpr std::uint16_t kMedicineUsedAt = 3, kCountFrom = 5, kCountEvery = 2, kCureAnswerAt = 4,
							   kCureSoundAt = 6;

// The member at the cursor picked: plays kPocketChoiceSound, and prints kNoEffectEntry when `effect` is none.
void pickForMedicine(Medicine &medicine, const MedicineArt &art, const formats::item::Item &record, std::uint8_t member,
					 const sim::battle::Battler &before, const std::optional<sim::medicine::Effect> &effect,
					 std::vector<std::uint16_t> name, std::uint8_t each);
// One frame after the pick.
[[nodiscard]] std::optional<MedicineEnd> stepMedicine(Medicine &medicine, const MedicineArt &art,
													  const input::Actions &pressed, std::uint8_t each);
// The HP the member's panel shows.
[[nodiscard]] std::uint16_t medicineHpShown(const Medicine &medicine);
// The buffers of the answer: the member's name, and the points restored.
[[nodiscard]] MessageBuffers medicineBuffers(const Medicine &medicine);
// The message over the party screen's picture `out`, in the field's message box.
void drawMedicine(render::Picture &out, const MedicineArt &art, const formats::Font &font, const MessageArt &box,
				  const Medicine &medicine);

}  // namespace pt::apps
