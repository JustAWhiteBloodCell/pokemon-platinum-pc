#pragma once

#include <cstdint>
#include <optional>

#include "formats/item.h"
#include "sim/battle/state.h"

// Medicine used from the field bag on a party member (docs/design/field-menus.md, Medicine): what the item's party-use
// bytes (items.md, Party use) do to the member.
namespace pt::sim::medicine {

// The record's field use for medicine used on a party member (the bag opens the party screen for it).
inline constexpr std::uint8_t kPartyMedicine = 1;

// The party-use bytes the field plays: byte 0 the statuses cured, byte 1's kRevives, byte 5's kRestoresHp and byte 13
// the HP (kAllHp, kHalfHp, kQuarterHp or that many points).
inline constexpr std::uint8_t kSleepCure = 0x01, kPoisonCure = 0x02, kBurnCure = 0x04, kFreezeCure = 0x08,
							  kParalysisCure = 0x10, kConfusionCure = 0x20;
inline constexpr std::uint8_t kRevives = 0x01, kRestoresHp = 0x04;
inline constexpr std::uint8_t kAllHp = 0xFF, kHalfHp = 0xFE, kQuarterHp = 0xFD;
inline constexpr std::size_t kCures = 0, kKinds = 1, kHpKinds = 5, kHpAmount = 13;

// Whether the field plays the item: medicine whose party-use bytes only cure statuses, revive or restore HP. Other
// medicine (PP, stats, levels, friendship, Sacred Ash) is not played.
[[nodiscard]] bool played(const formats::item::Item &item);

// What the item does to `member`, or none when it would have no effect (the game's check): a cure needs the member to
// have one of its statuses (confusion is not one in the field), a revive needs it fainted, HP needs it neither fainted
// nor at full HP. An egg takes none.
struct Effect {
	std::uint16_t hp = 0;      // the HP after
	std::uint32_t status = 0;  // the status word after
};
[[nodiscard]] std::optional<Effect> effect(const battle::Battler &member, const formats::item::Item &item);

}  // namespace pt::sim::medicine
