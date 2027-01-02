#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "formats/move.h"
#include "formats/species.h"
#include "formats/trainer.h"
#include "sim/battle/state.h"

// The ROM data a battle reads, and how the engine sorts move records (docs/design/battle-engine.md).
namespace pt::sim::battle {

struct PlayOn;  // play_on.h

// What Pickup and Honey Gather find, by rows of kFindLevels levels (battle.md, Items found after a battle).
inline constexpr unsigned kFindLevels = 10;
inline constexpr std::size_t kFindRows = 10, kCommonFinds = 9, kRareFinds = 2;
struct Finds {
	std::array<std::uint8_t, kCommonFinds> chances{};  // a draw below the first that is above it finds that column's item
	std::array<std::uint16_t, kFindRows - 1 + kCommonFinds> common{};  // items by row + column
	std::array<std::uint16_t, kFindRows - 1 + kRareFinds> rare{};      // the same for the draws from the last chance up
	std::array<std::uint8_t, kFindRows> honey{};                       // Honey Gather's chance in a hundred
};

// The ROM's data a battle reads: move records by id and the type table (moves.md).
struct Data {
	std::vector<formats::move::Move> moves;
	formats::move::TypeTable types;
	std::vector<formats::SpeciesRecord> species;                // by species id; 0 is none
	std::vector<std::vector<formats::LearnedMove>> learnsets;  // the same
	std::vector<formats::trainer::Trainer> trainers;               // by trainer number
	std::vector<std::vector<formats::trainer::Member>> parties;    // the same
	std::vector<std::uint8_t> classGenders;  // by trainer class: 1 female (trainers.md, Building a trainer's Pokémon)
	std::vector<formats::ExperienceTable> growth;  // by growth rate (species.md, Experience tables)
	std::array<std::uint8_t, 9> lossRates{};       // by badge count (battle.md, Losing)
	std::vector<std::uint8_t> prizeRates;          // by trainer class (battle.md, Prize money)
	// by species, in hectograms (pokedex.md; battle-moves.md, Low Kick and Grass Knot)
	std::vector<std::uint32_t> weights;
	// the moves Metronome never calls (battle-moves.md, Metronome)
	std::vector<std::uint16_t> uncallable;
	// by battle terrain up to kCamouflageTerrains - 1: the type Camouflage gives (battle-moves.md, Camouflage)
	std::array<std::uint8_t, kCamouflageTerrains> camouflage{};
	// By item: its hold effect and parameter, bytes 2 and 3 of its record (items.md; battle-moves.md, Held
	// items).
	std::vector<std::array<std::uint8_t, 2>> holds;
	// By item: Natural Gift's power and type with it, bytes 7 and 8 bits 0-4 of its record; power 0 for an item that
	// is not a berry (items.md; battle-moves.md, Natural Gift).
	std::vector<std::array<std::uint8_t, 2>> gifts;
	// By item: its 18 party-use bytes, all 0 for an item not used on a party member (items.md, Party use; battle.md,
	// The trainer's items).
	std::vector<std::array<std::uint8_t, 18>> partyUse;
	Finds finds;
	// Play goes on where a rule is not measured (play_on.h); none: such a turn is refused.
	std::shared_ptr<const PlayOn> playOn;
};

// The tables readData takes from the game's code, by their offset there (battle.md, Prize money; Losing; trainers.md,
// Trainer records): the prize rate of each trainer class and the money a loss costs per badge count, in the type
// table's overlay; the trainer classes' genders in the ARM9 code, one byte a class.
inline constexpr std::uint32_t kPrizeRatesOffset = 0x359E0;
inline constexpr std::uint32_t kLossRatesOffset = 0x33424;
inline constexpr std::uint32_t kClassGendersOffset = 0xF0714;
// Metronome's list of moves it never calls, in the type table's overlay: halfwords to kListEnd, kListGap between its
// parts (battle-moves.md, Metronome).
inline constexpr std::uint32_t kUncallableOffset = 0x33B1C;
inline constexpr std::uint16_t kListEnd = 0xFFFF, kListGap = 0xFFFE;
// Camouflage's type by battle terrain, one byte each, in the type table's overlay (battle-moves.md, Camouflage).
inline constexpr std::uint32_t kCamouflageOffset = 0x33980;
// Finds' tables, one after the other but for a gap, in the type table's overlay (battle.md, Items found after a battle).
inline constexpr std::uint32_t kRareFindsOffset = 0x33450, kCommonFindsOffset = 0x3352C, kFindChancesOffset = 0x33968,
							   kHoneyChancesOffset = 0x33974;
inline constexpr std::size_t kUncallableMost = 64;  // more entries than this before the end mark is a damaged list

// Metronome's list from the overlay's bytes at `at`; refused: no end mark within kUncallableMost entries or the code.
[[nodiscard]] Result<std::vector<std::uint16_t>> readUncallable(rom::Bytes overlay, std::size_t at);

// What members find after a battle, from the overlay's bytes; refused: a table outside them.
[[nodiscard]] Result<Finds> readFinds(rom::Bytes overlay);

// Every move record and the type table, from the player's ROM.
[[nodiscard]] Result<Data> readData(const rom::Image &image);

// The move effects the turn plays: plain damage (effect 0, a power, not a status move), and the stat-stage moves
// (statChange). statLowering is Growl and Leer's kind (18, 19), the stat moves every AI flag scores.
[[nodiscard]] bool damaging(const formats::move::Move &move);

[[nodiscard]] bool statLowering(const formats::move::Move &move);

// A damaging move with a chance to lower one of the target's stages (battle-moves-2.md, Stat drops by chance).
[[nodiscard]] bool lowersByChance(const formats::move::Move &move);

// A move whose effect only changes one stage (battle.md, Stat-stage moves): which stage, by how much, and whose.
struct StatChange {
	Stage stage = Attack;
	std::int8_t amount = 0;
	bool self = false;  // the user's own stage, else the target's
	Stage also = Hp;    // a second stage changed by the same amount (Calm Mind), or Hp for none
};

[[nodiscard]] std::optional<StatChange> statChange(const formats::move::Move &move);

// The status battler `b` keeps as it leaves the battle or the battle ends (battle.md, Abilities): none with
// Natural Cure, else its own without Toxic's counter (battle-moves.md, Toxic).
[[nodiscard]] std::uint32_t statusKept(const Battler &b);
// Whether the engine plays `b`'s ability as it stands, in a double battle if `doubles` (battle.md,
// Abilities).
[[nodiscard]] bool abilityPlayed(const Battler &b, bool doubles);
// Whether `ability`, when it acts in a double battle, is measured: Pressure is not, and refuses the turn it acts in
// (battle.md, Abilities).
[[nodiscard]] bool abilityActsInDoubles(std::uint8_t ability);
// Whether Last Resort works for `b`, which has used `used` moves (battle-moves.md, Last Resort): two moves
// or more known, counted to the first empty slot, and at least all but one as many used.
[[nodiscard]] bool lastResortReady(const Battler &b, std::size_t used);
// The moves in a used-move record (battle-moves.md, Last Resort).
[[nodiscard]] std::size_t usedCount(const std::array<std::uint16_t, 4> &usedMoves);
// Adds move `id` to a used-move record unless it is Last Resort, already there, or the record is full.
void noteUsed(std::array<std::uint16_t, 4> &usedMoves, std::uint16_t id, const formats::move::Move &m);

// Whether `one` and `other` are of opposite genders, from their personalities and species (battle-moves.md,
// Captivate); false when either is genderless or its species is not in the data.
[[nodiscard]] bool attracted(const Battler &one, const Battler &other, const Data &data);
// A battler's gender (formats::kMale, kFemale or kGenderless) from its personality and species; genderless
// when its species is not in the data.
[[nodiscard]] std::uint8_t genderOf(const Battler &b, const Data &data);
// The attacker's and the defender's genders, as the damage formula reads them for Rivalry.
using Genders = std::array<std::uint8_t, 2>;
[[nodiscard]] Genders gendersOf(const Battler &attacker, const Battler &defender, const Data &data);

// The slot a battler that is not asked must use: in Bide's turns the first holding a move of effect 26, and with the
// recharge mark the first holding a move of effect 80 (battle-moves.md, Bide; Recharge).
[[nodiscard]] std::optional<std::uint8_t> lockedSlot(const Battler &battler, const Data &data);
// Whether the battler is in the air between Bounce's or Fly's turns (battle-moves.md, Bounce).
[[nodiscard]] bool airborne(const Battler &battler, const Data &data);
// Whether `battler` is underground between Dig's two turns (battle-moves.md, Dig).
[[nodiscard]] bool underground(const Battler &battler, const Data &data);
// Whether `battler` is under water between Dive's two turns (battle-moves-2.md, Dive).
[[nodiscard]] bool underwater(const Battler &battler, const Data &data);
// Ends a battler's hiding with no strike: its lock and its mark go.
void comeBack(Battler &battler);
// Whether `battler` is gone between Shadow Force's two turns (battle-moves-2.md, Shadow Force).
[[nodiscard]] bool vanished(const Battler &battler, const Data &data);

// The move in `data` with id `id`. Refused: 0 or an id past the data's.
[[nodiscard]] Result<const formats::move::Move *> moveOf(const Data &data, std::uint16_t id);
// Whether Heal Block keeps the battler from using `move` (battle-moves-2.md, Heal Block).
[[nodiscard]] bool healBarred(const Battler &battler, std::uint16_t move);
// Whether `battler` has a move in `slot` with PP left that Heal Block does not bar.
[[nodiscard]] bool usable(const Battler &battler, std::size_t slot);
// Whether `battler` has no usable move, so that it struggles (battle-moves.md, Struggle).
[[nodiscard]] bool struggles(const Battler &battler);
// Whether a move that another move called holds the battler, which then uses it whatever it knows.
[[nodiscard]] bool heldByCalled(const Battler &battler);
// The move of a choice's slot: the called one that holds the battler, Struggle for `kStruggleSlot`. A state's own number,
// which the data may not have.
[[nodiscard]] std::uint16_t moveIn(const Battler &battler, std::uint8_t slot);

// `item`'s hold effect; None for no item or one the data does not have.
[[nodiscard]] HoldEffect holdOf(std::uint16_t item, const Data &data);
// Whether the engine plays `item` held in battle: none, or one of the hold effects it plays (battle-moves.md,
// Held items).
[[nodiscard]] bool holdPlayed(std::uint16_t item, const Data &data);

// Whether the battler is a Ghost type, whose Curse is the cursing one (battle-moves.md, Curse).
[[nodiscard]] bool ghostly(const Battler &b);

// Whether the move, chosen by `b`, is aimed at `b` itself as it is chosen: Curse by a battler that is not a Ghost
// (battle-moves.md, Curse).
[[nodiscard]] bool selfAimed(const Battler &b, const formats::move::Move &m);

// Whether a held item does nothing in battle: none held, or hold effect 0 (battle-moves.md, Held items).
[[nodiscard]] bool holdInert(std::uint16_t item, const Data &data);

}  // namespace pt::sim::battle
