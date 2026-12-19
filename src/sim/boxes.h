#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <variant>
#include <vector>

#include "rom/rom.h"
#include "sim/battle/state.h"

// The PC's boxes (docs/design/boxes.md): what each of the 540 slots holds, and the box app's rules for depositing,
// withdrawing, moving and releasing a Pokémon (docs/re/boxes.md).
namespace pt::sim::boxes {

using rom::Result;
using battle::Battler;

inline constexpr std::size_t kBoxCount = 18, kBoxSlots = 30, kSlotCount = kBoxCount * kBoxSlots;
inline constexpr std::size_t kPartyLimit = 6;

// A slot holding the save's entry from its slot `slot`, not yet taken out in play: its bytes stay the save's.
struct Saved {
	std::uint16_t slot = 0;
	bool operator==(const Saved &) const = default;
};
// A slot: empty, the save's entry, or a Pokémon put there in play.
using Slot = std::variant<std::monostate, Saved, Battler>;

struct Boxes {
	std::uint8_t current = 0;  // the box shown first (saves.md, Boxes)
	std::array<Slot, kSlotCount> slots{};
	bool operator==(const Boxes &) const = default;
};

[[nodiscard]] inline bool filled(const Slot &s) { return !std::holds_alternative<std::monostate>(s); }
// The first empty slot of `box`, if any.
[[nodiscard]] std::optional<std::uint16_t> firstEmpty(const Boxes &boxes, std::uint8_t box);
// The first empty slot from the current box on, wrapping after the last; the current box is not changed (command
// 597's store). None when all are full.
[[nodiscard]] std::optional<std::uint16_t> firstEmptyFrom(const Boxes &boxes);

// Why the box app refuses, as its own message number (docs/re/boxes.md, The rules).
enum class Refusal : std::uint8_t {
	PartyFull = 5,   // a withdrawal with six in the party
	LastAble = 6,    // the party's last able member
	BoxFull = 0xD,   // a deposit into a full box
	Mail = 0x1E,     // a Pokémon holding Mail, deposited or released
	Egg = 0x1F,      // an egg released
	// Move items (docs/re/boxes.md, Move items):
	BagFull = 14,           // the Bag's pocket takes no more of the item
	HeldMail = 24,          // Mail taken, switched or put away
	EggItem = 34,           // an egg's item
	OrbNotGiratina = 45,    // the Griseous Orb given to another species than Giratina
	OnlyMove = 0xFF  // a release that takes away the last Pokémon knowing Surf, Rock Climb or Waterfall (a guess)
};

// What the rules ask of the data, from whoever holds it:
// - `mail`: whether an item is Mail;
// - `box`: a Pokémon as a box holds it: its PP at their most, a Sky Forme Shaymin as Land Forme with its stats again,
//   and, as the box form keeps neither, full HP and no status;
// - `open`: the save's entry in a slot as a Pokémon, as withdrawn;
// - `stow`: one of an item into the Bag, false when its pocket takes no more;
// - `formed`: the Pokémon's form again after its item changed (Giratina's by the Griseous Orb).
struct Data {
	std::function<bool(std::uint16_t item)> mail;
	std::function<Result<Battler>(const Battler &)> box;
	std::function<Result<Battler>(Saved)> open;
	std::function<Result<bool>(std::uint16_t item)> stow;
	std::function<Result<void>(Battler &)> formed;
};
// The moves a release looks for in the others (docs/re/boxes.md, Release): Surf, Rock Climb, Waterfall.
inline constexpr std::array<std::uint16_t, 3> kKeptMoves{57, 431, 127};

// Whether taking `member` out of the party leaves it without an able member: fewer than two able, and the member able.
[[nodiscard]] bool lastAble(std::span<const Battler> party, std::size_t member);

// Party member `member` into the first empty slot of `box`: refused for the last able member, Mail, or a full box.
// Returns the refusal, if any; refused, nothing changes. A member past the party is an error.
[[nodiscard]] Result<std::optional<Refusal>> deposit(std::vector<Battler> &party, Boxes &boxes, std::size_t member,
													 std::uint8_t box, const Data &data);
// Slot `slot` into the party's end: refused with six in the party. An empty slot is an error.
[[nodiscard]] Result<std::optional<Refusal>> withdraw(std::vector<Battler> &party, Boxes &boxes, std::uint16_t slot,
													  const Data &data);
// Slot `from` to slot `to`, swapping what they hold. A slot past the boxes is an error.
[[nodiscard]] Result<void> move(Boxes &boxes, std::uint16_t from, std::uint16_t to);
// The box shown becomes the current box: the title's L and R and its menu's JUMP (tools/harness/box_title.py); a box
// past the last is an error.
[[nodiscard]] Result<void> show(Boxes &boxes, std::uint8_t box);

// Where a Pokémon to release is: a party member or a slot.
struct Member {
	std::size_t index = 0;
};
using Place = std::variant<Member, std::uint16_t>;
// The Pokémon at `place` released: refused for an egg, Mail, the party's last able member, or (a guess) the last
// Pokémon in the party and the boxes knowing Surf, Rock Climb or Waterfall that it knows.
[[nodiscard]] Result<std::optional<Refusal>> release(std::vector<Battler> &party, Boxes &boxes, Place place,
													 const Data &data);

// Move mode (docs/re/boxes.md, Move): the Pokémon at `from` put at `to`, swapping with what is there; a member past
// the party's last is its end. Refused when the party member leaving for a box holds Mail or is the party's last able
// member (unless an able one comes back in its place), or when a Pokémon joins a full party. `from` holding none, or
// `to` past the party's end or the boxes, is an error.
[[nodiscard]] Result<std::optional<Refusal>> place(std::vector<Battler> &party, Boxes &boxes, Place from, Place to,
												   const Data &data);

// Move items (docs/re/boxes.md, Move items): what the item menu does to the Pokémon at `place` and the item in hand
// (0 for none), which the app keeps until it closes.
// - Take: its item into the hand; refused for Mail.
// - Give: the hand's item to it, the hand left empty; refused for the Griseous Orb on another species than Giratina.
// - Switch: its item and the hand's change places; refused for Mail held, then as Give.
// - Stow: the hand's item, else its own, into the Bag; refused for Mail, then for a full pocket.
// Every one is refused for an egg. Refused, nothing changes. Take with none held, Give with none in hand or one held,
// Switch with either missing, or no Pokémon at `place`, is an error.
inline constexpr std::uint16_t kGiratina = 487, kGriseousOrb = 112;
enum class ItemAsk : std::uint8_t { Take, Give, Switch, Stow };
[[nodiscard]] Result<std::optional<Refusal>> moveItem(std::vector<Battler> &party, Boxes &boxes, Place place,
													  ItemAsk ask, std::uint16_t &hand, const Data &data);
// The hand's item into the Bag as the app closes: refused for a full pocket. An empty hand is an error.
[[nodiscard]] Result<std::optional<Refusal>> stowHand(std::uint16_t &hand, const Data &data);

}  // namespace pt::sim::boxes
