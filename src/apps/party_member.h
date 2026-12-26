#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "apps/mail_take.h"
#include "apps/party_screen.h"
#include "apps/pocket_screen_menu.h"
#include "apps/party_screen_contest.h"
#include "sim/field.h"

// A member's menu on the party screen: ITEM's own menu and TAKE, and SWITCH, which trades two members' places
// (docs/design/field-menus.md, A member's menu, A member's item, Switching two members).
namespace pt::apps {

enum class MemberItem : std::uint8_t { Move, Switch, Item, Mail, Give, Read, Take, Cancel };
// The member's own menu; ITEM's: GIVE, TAKE and CANCEL; or MAIL's: READ, TAKE and CANCEL.
enum class MemberMenuKind : std::uint8_t { Member, Item, Mail };
struct MemberRow {
	MemberItem item = MemberItem::Cancel;
	sim::PartyUse use{};      // Move: the field move's use
	std::uint16_t move = 0;  // and its number
	bool operator==(const MemberRow &) const = default;
};
struct MemberMenu {
	std::uint8_t member = 0;
	std::vector<MemberRow> rows{};
	std::uint8_t cursor = 0;
	MemberMenuKind kind = MemberMenuKind::Member;
	bool operator==(const MemberMenu &) const = default;
};
// The game lets no member move in this zone (`likely`, the explainer's reading).
inline constexpr std::uint16_t kNoSwitchZone = 493;
// The field moves of `b` that play makes, in the order of its moves, SWITCH, ITEM and CANCEL. An egg has no moves and
// no ITEM, and a holder of Mail (`mail`) MAIL in its place.
[[nodiscard]] MemberMenu memberMenuOf(std::uint8_t member, const sim::battle::Battler &b, std::uint16_t zone, bool mail);
[[nodiscard]] MemberMenu mailMenuOf(std::uint8_t member);
[[nodiscard]] MemberMenu itemMenuOf(std::uint8_t member);

// Bank 453 (CANCEL is kContestCancelEntry): the items and SWITCH's prompt while the second member is
// picked; the questions of the menu and of ITEM's; and TAKE's answers.
inline constexpr std::uint16_t kSwitchEntry = 145, kItemEntry = 147, kGiveEntry = 160, kTakeEntry = 161,
							   kWhereEntry = 30, kDoWhatItemEntry = 38, kNothingHeldEntry = 81, kTakenEntry = 82,
							   kNoRoomEntry = 83;
struct MemberArt {
	std::vector<std::uint16_t> switches, item, give, take, cancel, where, mail, read;
	formats::Message doWhat, doWhatItem, doWhatMail, nothingHeld, taken, noRoom;
	std::vector<formats::Message> moves;  // by move, bank script::moveNameBank
};
[[nodiscard]] rom::Result<MemberArt> readMemberArt(const fs::Tree &tree, const formats::Font &font);
// The menu's window, as contestMenuPicture's but for the field moves' names in the blue of the male sign.
[[nodiscard]] render::Picture memberMenuPicture(const MenuArt &frame, const PartyArt &party, const MemberArt &art,
												const MemberMenu &menu);

// The question for `name` in the message box, its window kDoWhatColumns wide.
void drawMemberQuestion(render::Picture &out, const PartyArt &party, const MemberArt &art, const MemberMenu &menu,
						const std::vector<std::uint16_t> &name);

// TAKE's answer, printed over the party screen: A or B then goes back to the members, without a sound.
enum class Taking : std::uint8_t { NothingHeld, NoRoom, Taken };
struct MemberTake {
	std::uint8_t member = 0;
	Taking answer = Taking::NothingHeld;
	std::vector<std::uint16_t> name, item;  // the member's, buffer 0, and the item's, buffer 1
	BagPrinting print;
	bool operator==(const MemberTake &) const = default;
};
[[nodiscard]] MemberTake startTake(const MemberArt &art, std::uint8_t member, Taking answer,
								   std::vector<std::uint16_t> name, std::vector<std::uint16_t> item, std::uint8_t each);
// One frame; whether it is over.
[[nodiscard]] bool stepTake(MemberTake &take, const input::Actions &pressed, std::uint8_t each);
void drawTake(render::Picture &out, const PartyArt &party, const MemberArt &art, const MemberTake &take);

// SWITCH on member `from`: the second is being picked, then both panels slide out, change places and slide in.
struct PartySwitch {
	std::uint8_t from = 0, to = 0;         // `to` counts once `frames` does
	std::optional<std::uint32_t> frames;  // since the A on the second member
	bool operator==(const PartySwitch &) const = default;

	// How far the two panels are out, in pixels: the left column's to the left, the right one's to the right.
	[[nodiscard]] std::int32_t out() const;
	[[nodiscard]] bool traded() const;  // the panels that slide show each other's members, not yet traded in the party
};
// What these ask of play: the member whose item goes to the bag (Game::takeItem), and the two that change places
// (Game::swapMembers).
struct MemberAsks {
	std::optional<std::uint8_t> taken, mailed;  // mailed: its letter to the PC (Game::sendMail)
	std::optional<std::pair<std::uint8_t, std::uint8_t>> switched;
};
// What of these the party's drawn picture shows: the menu's member and kind, SWITCH, TAKE's answer and MAIL's.
struct MemberShown {
	std::optional<std::pair<std::uint8_t, MemberMenuKind>> menu;
	std::optional<PartySwitch> switching;
	std::optional<MemberTake> take;
	std::optional<MailTake> mailTake;
	bool operator==(const MemberShown &) const = default;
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
