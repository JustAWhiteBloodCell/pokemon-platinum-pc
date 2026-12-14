#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "formats/item.h"
#include "formats/species.h"
#include "sim/battle/state.h"

// A TM or HM used from the field bag on a party member (docs/design/field-menus.md, TMs and HMs): which members can
// learn its move, and the move written into a free slot.
namespace pt::sim::machine {

inline constexpr std::size_t kMoveSlots = 4;
// The machine table's last kHiddenMachines are the HMs' moves (items 420-427).
inline constexpr std::size_t kHiddenMachines = 8;
// A move taught raises the member's friendship by its band (field-menus.md, TMs and HMs).
inline constexpr std::array<int, 3> kTaughtFriendship{1, 1, 0};

using Table = std::array<std::uint16_t, formats::item::machineCount>;  // the move of each machine (wild::World)

// The party screen's label for a member: it can learn the machine's move, cannot, or knows it already.
enum class Fit : std::uint8_t { Able, NotAble, Learned };

// The machine's place in the table (item - first machine), or none for an item that is not a TM or HM.
[[nodiscard]] std::optional<std::size_t> index(std::uint16_t item);
// Whether `move` is an HM's: teaching it does not use the machine up. The game tests the move, not the item.
[[nodiscard]] bool hidden(const Table &table, std::uint16_t move);
// `member`'s label for the machine at `machine` teaching `move`, by its species' record (the bit set at +0x1C,
// species.md): an egg cannot learn; a member that knows the move has it already.
[[nodiscard]] Fit fit(const battle::Battler &member, const formats::SpeciesRecord &species, std::size_t machine,
					  std::uint16_t move);
// The first of `member`'s move slots that holds none, or none when it knows four moves.
[[nodiscard]] std::optional<std::uint8_t> freeSlot(const battle::Battler &member);
// `move` written into `member`'s `slot` with `pp`, its base PP.
void teach(battle::Battler &member, std::uint8_t slot, std::uint16_t move, std::uint8_t pp);

}  // namespace pt::sim::machine
