#pragma once

#include <array>
#include <cstdint>

#include "formats/item.h"
#include "sim/battle/data.h"
#include "sim/battle/state.h"

// The bag's medicine and battle items used on a member in a battle (docs/re/battle.md, Healing items): what each part
// of the item's party-use bytes (items.md, Party use) does, as it is chosen and before the turn's draws.
namespace pt::sim::battle_medicine {

// The member the item is used on: its party entry, and the battle with its battler while it is out (else none).
struct Patient {
	battle::Battler &entry;
	battle::BattleState *battle = nullptr;
	std::uint8_t battler = 0;
	std::uint8_t moveSlot = 0;  // for an item that gives one move PP
	std::uint8_t place = 0;     // where the battle is, for the friendship of a member met there
};

// Whether the battle plays every part of the item's bytes.
[[nodiscard]] bool played(const formats::item::Item &item);
// Whether it asks for a move of the member.
[[nodiscard]] bool asksMove(const formats::item::Item &item);

// Whether it is for the battler that is out, as the battle pocket's are: no member is asked for.
[[nodiscard]] bool forFighter(const formats::item::Item &item);

// Does all of the item's parts that can act, in the game's order, and says whether any did. When none did, nothing has
// changed: the item stays in the bag and no turn is taken.
[[nodiscard]] bool use(Patient &patient, const formats::item::Item &item, const battle::Data &data);

}  // namespace pt::sim::battle_medicine
