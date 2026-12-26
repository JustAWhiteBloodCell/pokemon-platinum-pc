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
#include "sim/battle/state.h"
#include "sim/medicine.h"

namespace pt::apps {

// Bank 453's labels on the panels for an item that makes a member evolve: ABLE! and UNABLE!.
inline constexpr std::uint16_t kEvolvesLabelEntry = 178, kNotEvolvesLabelEntry = 179;
// Bank 453's lines of a level: "<member> was elevated to Lv. <level>." and "<member> learned <move>!"; and the stats'
// names in its windows, in the order of kLevelStats.
inline constexpr std::uint16_t kElevatedEntry = 193, kLevelLearnedEntry = 194, kFirstStatEntry = 185;
inline constexpr std::size_t kLevelStats = 6;
// Bank 453's entries: the prompt, "It won't have any effect.", "<member>'s HP was restored by <n> points.",
// "<member> regained health.", "<member> became healthy." and the single cures' answers.
inline constexpr std::uint16_t kMedicinePromptEntry = 32, kNoEffectEntry = 105, kRestoredEntry = 64,
							   kRevivedEntry = 70, kHealthyEntry = 71;
inline constexpr std::uint16_t kPoisonCuredEntry = 65, kParalysisCuredEntry = 66, kBurnCuredEntry = 67,
							   kFreezeCuredEntry = 68, kSleepCuredEntry = 91;
// An effort value raised, buffer 1 its stat; one lowered with friendship up, one lowered alone, and friendship up alone.
// The question over a member's moves (a PP item), and PP restored.
inline constexpr std::uint16_t kWhichMoveEntry = 40, kPpRestoredEntry = 69, kPpRaisedEntry = 72;
inline constexpr std::uint16_t kTrainedEntry = 75, kLoweredFriendlierEntry = 110, kLoweredEntry = 111,
							   kFriendlierEntry = 112;
// The heal's sound, as the HP starts counting up or the cure's answer prints.
inline constexpr std::uint16_t kHealSound = 0x5EC;

struct MedicineArt {
	std::vector<std::uint16_t> prompt;
	std::vector<formats::Message> entries;  // bank 453
	std::array<std::vector<std::uint16_t>, sim::medicine::kEffortStats> stats;  // the stats' names
	std::vector<std::uint16_t> evolves, notEvolves;                             // the panels' labels
	std::array<std::vector<std::uint16_t>, kLevelStats> levelStats;             // the level's windows' rows
};
[[nodiscard]] rom::Result<MedicineArt> readMedicineArt(const fs::Tree &tree, std::size_t glyphs);

// Choosing: the party screen's cursor picks a member; Sacred Ash takes the fainted ones in order instead. Picking: the
// list of the member's moves, for a PP item. NoEffect: the refusal prints. Counting: the member's HP counts up
// to its new value. Answer: the answer prints. Once a message is done, A or B goes back to the bag.
// After a level (field-menus.md, A level) A or B goes on through its stages: Elevated: the line prints. Gains, then
// Totals: the window of what the stats gained, then of what they are. Learned: the line of a move learnt. Asking: the
// question about a fifth move has the screen (party_machine.h), until its answer.
enum class MedicineStage : std::uint8_t {
	Choosing, Picking, NoEffect, Counting, Answer, Elevated, Gains, Totals, Learned, Asking
};
// The stats as the level's windows list them: HP, Attack, Defence, Sp. Atk, Sp. Def and Speed.
using LevelStats = std::array<std::uint16_t, kLevelStats>;
struct MedicineLevel {
	std::uint8_t level = 0;  // the new one
	LevelStats before{}, after{};
	std::vector<std::vector<std::uint16_t>> learnt{};  // the names of the moves still to be told
	std::vector<std::uint16_t> move{};                 // the one the line shown tells
	std::optional<sim::battle::LearnPlace> waits{};    // the fifth move's place, to be asked about after them
	std::uint16_t asked = 0;                           // and its number
	std::optional<std::uint8_t> slot{};                // the slot the player gave it
	bool operator==(const MedicineLevel &) const = default;
};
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
	std::optional<MedicineLevel> level;                                   // from Elevated on
	BagPrinting print;
	std::vector<std::uint16_t> sounds;  // asked for by the last step
	bool operator==(const Medicine &) const = default;
};
// What play is to do for an item used on a member: its effect, on the move in `slot` for a PP item; an evolution, whose
// scene follows; a level; the answer to the fifth move at `place`, for `answer` or given up; the level's end, after which
// the member may evolve.
struct MedicineUsed {
	enum class Kind : std::uint8_t { Effect, Evolution, Level, LevelMove, LevelEnd };
	Kind kind = Kind::Effect;
	std::uint8_t member = 0;
	std::uint16_t item = 0;
	std::uint8_t slot = 0;
	sim::battle::LearnPlace place{};
	std::optional<std::uint8_t> answer{};
};
// What a step ends in: back to the bag, the item used now (play takes it from the bag and makes its effect), a move
// picked: pickForMedicine follows; or a level's fifth move to ask about, or nothing left of the level.
enum class MedicineEnd : std::uint8_t { Back, Used, Picked, Asks, LevelDone };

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
[[nodiscard]] LevelStats levelStatsOf(const sim::battle::Battler &b);
// A level's window (field-menus.md, A level; battle-view.md, A level), its frame a tile wide: a row a stat, its name from
// `names`, and right-aligned its points, after a plus when they are what it `gained`. The columns are in the window's
// picture; the party screen's are the default.
struct LevelColumns {
	std::int64_t plus = 88, right = 112;  // the plus's left edge, the digits' right one
};
[[nodiscard]] render::Picture levelWindow(const MenuArt &frame, const formats::Font &font,
										  std::span<const std::vector<std::uint16_t>> names, const LevelStats &points,
										  bool gained, std::uint16_t ink, std::uint16_t shadow, LevelColumns columns = {});
// The item gave the member picked a level: kElevatedEntry prints. `level` has all but the line's move.
void startLevel(Medicine &medicine, const MedicineArt &art, std::uint8_t member, std::vector<std::uint16_t> name,
				MedicineLevel level, std::uint8_t each);
// The level's next move told; with none, Asks for one that waits, else LevelDone.
[[nodiscard]] std::optional<MedicineEnd> nextLevelMove(Medicine &medicine, const MedicineArt &art, std::uint8_t each);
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
