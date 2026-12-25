#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "apps/party_screen.h"
#include "apps/party_screen_contest.h"
#include "sim/field.h"

// A member's menu on the party screen and SWITCH, which trades two members' places (docs/design/field-menus.md, A
// member's menu, Switching two members).
namespace pt::apps {

enum class MemberItem : std::uint8_t { Move, Switch, Cancel };
struct MemberRow {
	MemberItem item = MemberItem::Cancel;
	sim::PartyUse use{};      // Move: the field move's use
	std::uint16_t move = 0;  // and its number
	bool operator==(const MemberRow &) const = default;
};
struct MemberMenu {
	std::uint8_t member = 0;
	std::vector<MemberRow> rows;
	std::uint8_t cursor = 0;
	bool operator==(const MemberMenu &) const = default;
};
// The game lets no member move in this zone (`likely`, the explainer's reading).
inline constexpr std::uint16_t kNoSwitchZone = 493;
// The field moves of `b` that play makes, in the order of its moves, SWITCH and CANCEL. An egg has no moves to use.
[[nodiscard]] MemberMenu memberMenuOf(std::uint8_t member, const sim::battle::Battler &b, std::uint16_t zone);

// Bank 453 (CANCEL is kContestCancelEntry): SWITCH and the prompt while the second member is picked.
inline constexpr std::uint16_t kSwitchEntry = 145, kWhereEntry = 30;
struct MemberArt {
	std::vector<std::uint16_t> switches, cancel, where;
	std::vector<formats::Message> moves;  // by move, bank script::moveNameBank
};
[[nodiscard]] rom::Result<MemberArt> readMemberArt(const fs::Tree &tree, const formats::Font &font);
// The menu's window, as contestMenuPicture's but for the field moves' names in the blue of the male sign.
[[nodiscard]] render::Picture memberMenuPicture(const MenuArt &frame, const PartyArt &party, const MemberArt &art,
												const MemberMenu &menu);

// SWITCH on member `from`: the second is being picked, then both panels slide out, change places and slide in.
struct PartySwitch {
	std::uint8_t from = 0, to = 0;         // `to` counts once `frames` does
	std::optional<std::uint32_t> frames;  // since the A on the second member
	bool operator==(const PartySwitch &) const = default;

	// How far the two panels are out, in pixels: the left column's to the left, the right one's to the right.
	[[nodiscard]] std::int32_t out() const;
	[[nodiscard]] bool traded() const;  // the panels that slide show each other's members, not yet traded in the party
};
// Two frames of a slide's sound (sequence kSlideSound), and the frame on which the members change places in the party.
inline constexpr std::uint16_t kSlideSound = 0x6A0;
inline constexpr std::array<std::uint32_t, 2> kSlideSounds{2, 38};
inline constexpr std::uint32_t kSwitchEnds = 71;
// The frame from which the panels have no frames round them, the one with the cursor again and the one with the first
// prompt.
inline constexpr std::uint32_t kFramesGo = 3, kSwitchDone = 73;
inline constexpr std::uint32_t kPromptBack = 72;

}  // namespace pt::apps
