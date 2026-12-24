#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "apps/party_screen.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "rom/rom.h"
#include "script/state_types.h"
#include "sim/battle/state.h"

// 477's team pick for the Battle Tower (party screen mode 0x11; field-menus.md, The Tower's team pick): each panel
// shows its order in the team or whether it may enter where the HP is, A on a member asks ENTER (or NO ENTRY for a
// picked one), SUMMARY and CANCEL in the contest pick's menu, and a CONFIRM box over CANCEL's checks the team.

namespace pt::apps {

// Bank 453 (kPartyBank): CONFIRM's word, the menu's NO ENTRY, the panels' labels (not entered, banned, then the
// order from first to sixth) and the refusals: too few by the team's size, two of a species, two of an item.
inline constexpr std::uint16_t kConfirmEntry = 0, kNoEntryEntry = 0x9B, kNotEnteredEntry = 0xA7, kBannedEntry = 0xA8,
							   kFirstEntry = 0xA9, kSameSpeciesEntry = 0xB6, kSameItemEntry = 0xB7,
							   kOtherSpeciesEntry = 0xC9;
// Too few picks: the message by the team's size from 2 (0x6B, then 0x77 to 0x7A), another size's 0x1D.
inline constexpr std::array<std::uint16_t, 5> kTooFewEntries{0x6B, 0x77, 0x78, 0x79, 0x7A};
inline constexpr std::uint16_t kTooFewOtherEntry = 0x1D;
inline constexpr std::uint8_t kSmallestTeam = 2;
// A member's menu opening and the team going (the explainer's reading, `likely`); a refusal is kBuzzerSound.
inline constexpr std::uint16_t kTeamPickSound = 0x614;

struct TeamArt {
	std::vector<std::uint16_t> confirm, enter, noEntry, summary, cancel, notEntered, banned;
	std::array<std::vector<std::uint16_t>, 6> orders;
	formats::Message tooFew, sameSpecies, sameItem, otherSpecies;
};
// `size`: the team's, for the too-few message.
[[nodiscard]] rom::Result<TeamArt> readTeamArt(const fs::Tree &tree, const formats::Font &font, std::uint8_t size);

// Whether a member may be picked: not an egg, its level from the floor to the cap, its species not banned.
[[nodiscard]] bool teamPickable(const sim::battle::Battler &member, const script::TeamPickAsk &ask,
								std::span<const std::uint16_t> banned);

enum class TeamItem : std::uint8_t { Enter, Remove, Summary, Cancel };
// ENTER, SUMMARY and CANCEL for a member that may be picked; NO ENTRY first for one picked; SUMMARY and CANCEL else.
[[nodiscard]] std::vector<TeamItem> teamItems(bool pickable, bool picked);
struct TeamMenu {
	std::uint8_t member = 0;
	std::vector<TeamItem> items;
	std::uint8_t cursor = 0;
	bool operator==(const TeamMenu &) const = default;
};
// One frame of the menu: Up and Down move round the items, Confirm takes the one under the cursor, Cancel is CANCEL.
[[nodiscard]] std::optional<TeamItem> stepTeamMenu(TeamMenu &menu, const input::Actions &pressed, bool &moved);
[[nodiscard]] std::vector<std::vector<std::uint16_t>> teamRows(const TeamArt &art, std::span<const TeamItem> items);

// ENTER adds the member last; NO ENTRY takes it out and the later picks move up (a `guess`: the pick bytes' order is
// not traced).
void changeTeam(std::vector<std::uint8_t> &picks, std::uint8_t member, TeamItem item);

enum class TeamRefusal : std::uint8_t { TooFew, SameSpecies, SameItem, OtherSpecies };
// CONFIRM's checks in the game's order: the team's size, then the rule's (script::TeamRule).
[[nodiscard]] std::optional<TeamRefusal> refuseTeam(std::span<const sim::battle::Battler> party,
													std::span<const std::uint8_t> picks,
													const script::TeamPickAsk &ask);

// Each panel's label where the HP would be (PartyMemberShown::able set to hide it): its order, or whether it may
// enter, at the contest labels' place.
void drawTeamLabels(render::Picture &out, const PartyArt &party, const TeamArt &art,
					std::span<const std::optional<PartyMemberShown>> members, std::span<const std::uint8_t> picks);
// CONFIRM's box over CANCEL's, lit on the cursor, with its word.
void drawConfirmBox(render::Picture &out, const PartyArt &party, const TeamArt &art, bool lit);
// A refusal in the message box, over the prompt.
void drawTeamRefusal(render::Picture &out, const PartyArt &party, const TeamArt &art, TeamRefusal refusal);

}  // namespace pt::apps
