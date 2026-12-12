#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>

#include "formats/species.h"
#include "rom/rom.h"
#include "script/state.h"
#include "sim/battle/state.h"

// A Pokémon's form and what it changes (saves.md, Forms): the personal record a species and form read, and the
// recalculation of stats and ability when the form changes.
namespace pt::sim::form {

// The personal member (pl_personal.narc) a species in a form reads, as the game maps it in code (saves.md, Forms;
// `likely`): Deoxys forms 1-3 are 496-498, Wormadam 1-2 499-500, Giratina 1 501, Shaymin 1 502, Rotom 1-5 503-507;
// form 0, another species or a form past the species' last is the species itself.
[[nodiscard]] std::uint16_t personalMember(std::uint16_t species, std::uint8_t form);

// The records of the forms' own members (496-507), by member.
using Records = std::map<std::uint16_t, formats::SpeciesRecord>;
// Read from the ROM's pl_personal.narc; items in the records must be below the item archive's count.
[[nodiscard]] rom::Result<Records> readRecords(const rom::Image &image);

// The record `b` reads in `form`: one of `forms` past the species, else `species`'s own. None if neither has it.
[[nodiscard]] const formats::SpeciesRecord *recordOf(std::uint16_t species, std::uint8_t form,
													 std::span<const formats::SpeciesRecord> speciesRecords,
													 const Records &forms);

// `b` takes `form` as the game's recalculation does (saves.md, Forms): types and the ability from the form's record
// (battle::abilityOf), stats from its base stats; the HP keeps the damage taken (HP + the new maximum - the old),
// a fainted Pokémon stays at 0, Shedinja at 1, and a sum of 0 leaves the HP as it was.
void setForm(battle::Battler &b, std::uint8_t form, const formats::SpeciesRecord &record);

// Giratina's form by 808's rule (script-commands/800-899.md, Command 808): by its item, Origin (1) with the Griseous
// Orb, else Altered (0); or Origin whatever it holds.
inline constexpr std::uint8_t kAltered = 0, kOrigin = 1;
[[nodiscard]] std::uint8_t giratinaForm(const battle::Battler &b, script::GiratinaForms rule);

// Every Giratina of `party` that is not an egg takes its form by `rule` (setForm). False if a record is missing.
[[nodiscard]] bool setGiratinaForms(std::span<battle::Battler> party, script::GiratinaForms rule,
									std::span<const formats::SpeciesRecord> speciesRecords, const Records &forms);

// Rotom's form moves by form (script-commands/700-799.md, Commands 771, 772 and 773): none, Overheat, Hydro Pump,
// Blizzard, Air Slash and Leaf Storm; and the move a Rotom left with none gets, Thunder Shock.
inline constexpr std::array<std::uint16_t, script::kRotomForms> kRotomMoves{0, 315, 56, 59, 403, 437};
inline constexpr std::uint16_t kRotomLastMove = 84;

// `b` takes 772's form (setForm): each move slot holding a form move gets the new form's, or with form 0 loses it and
// the moves after move up; with none, the first empty slot gets it, else `change.moveSlot`; a first slot left empty
// gets kRotomLastMove. A new move has its full PP from `movePp` (by move id; 0 past its end).
void setRotomForm(battle::Battler &b, const script::RotomForm &change, const formats::SpeciesRecord &record,
				  const std::function<std::uint8_t(std::uint16_t)> &movePp);
}  // namespace pt::sim::form
