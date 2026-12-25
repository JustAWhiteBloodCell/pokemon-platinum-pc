#pragma once

// What play's screens remember between openings, outside the game's state, as the game itself keeps some of it only while
// it runs (docs/design/time-machine.md, The moments kept). A moment holds it beside its state, so that the inputs after
// the moment do the same again.

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "apps/battle_screen.h"
#include "apps/field_menu.h"
#include "apps/pocket_screen.h"
#include "apps/poketch_view.h"

namespace pt::apps {

struct PlayMemory {
	FieldEntry entry = FieldEntry::Pokemon;  // the field menu's, chosen last
	PocketMemory bag, shop, battleBag;
	std::optional<BattleCursors> battle;  // in a battle, at its choice
	PanelMemory panel;

	[[nodiscard]] std::vector<std::uint8_t> save() const;
	[[nodiscard]] static rom::Result<PlayMemory> load(std::span<const std::uint8_t> bytes);
	bool operator==(const PlayMemory &) const = default;
};

}  // namespace pt::apps
