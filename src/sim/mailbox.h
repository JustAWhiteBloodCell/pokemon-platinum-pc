#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "formats/mail.h"
#include "formats/save.h"
#include "rom/rom.h"
#include "sim/bag.h"
#include "sim/battle/state.h"

// The PC's mailbox (docs/design/mail.md): what ERASE and GIVE do to its records, the bag and the party.
namespace pt::sim::mailbox {

// A record without a mail, as the game leaves one.
[[nodiscard]] formats::MailRecord emptyRecord();
[[nodiscard]] formats::Mailbox emptyBox();
// A save's mailbox as play starts from it: a record of zeros alone, which a save made from a new game can have here, is
// no letter (a letter's name has its end mark), and starts empty.
[[nodiscard]] formats::Mailbox startBox(const formats::Mailbox &saved);
// The item that a mail of `kind` is written on: the twelve kinds are the Mail pocket's items in order.
inline constexpr std::uint16_t kFirstPaper = 137;
[[nodiscard]] constexpr std::uint16_t paperOf(std::uint8_t kind) { return static_cast<std::uint16_t>(kFirstPaper + kind); }
// The kind of paper an item is; none for another item.
[[nodiscard]] constexpr std::optional<std::uint8_t> kindOf(std::uint16_t item) {
	return item >= kFirstPaper && item < kFirstPaper + formats::mailKinds
			   ? std::optional(static_cast<std::uint8_t>(item - kFirstPaper))
			   : std::nullopt;
}

// The records that hold a mail, in their order.
[[nodiscard]] std::vector<std::uint8_t> filled(const formats::Mailbox &box);

// ERASE, then NO: the record is emptied and one of its paper goes into the bag. Without room for it the paper is lost.
// Returns whether the bag took it. Refused, with nothing changed, for a record without a mail. `papers` is how many go in:
// two where a new letter is stopped after its member's item was to be switched, as in the game (docs/design/mail.md).
[[nodiscard]] rom::Result<bool> toBag(formats::Mailbox &box, std::size_t record, bag::Bag &bag,
									  std::span<const std::uint8_t> pockets, std::uint8_t papers = 1);

// GIVE: the member holds the letter and its paper, and the record is emptied; the bag is not touched. Refused, with
// nothing changed, for a record without a mail, an egg, a member with an item, or none there.
[[nodiscard]] rom::Result<void> give(formats::Mailbox &box, std::size_t record, std::span<battle::Battler> party,
									 std::size_t member, std::vector<formats::HeldMail> &letters);

// The member's held item has changed by another way than give: the letter it held is gone, also the one in the save that
// play started from.
void letterGone(std::vector<formats::HeldMail> &letters, std::span<const battle::Battler> party, std::size_t member);
// The member holds `letter` from now on.
void hold(std::vector<formats::HeldMail> &letters, std::span<const battle::Battler> party, std::size_t member,
		  const formats::MailRecord &letter);
// The letter `holder` holds: one without words for a paper that has none. None for a holder of no paper.
[[nodiscard]] std::optional<formats::MailRecord> letterOf(std::span<const formats::HeldMail> letters,
														  const battle::Battler &holder);
// TAKE, sent to the PC: the letter goes to the first free record, and the member holds nothing. False, with nothing
// changed, for a full mailbox; refused for a member without a letter.
[[nodiscard]] rom::Result<bool> toBox(formats::Mailbox &box, std::span<battle::Battler> party, std::size_t member,
									  std::vector<formats::HeldMail> &letters);
// The letters that a save's party holds.
[[nodiscard]] std::vector<formats::HeldMail> startLetters(std::span<const formats::PartyMember> party);
// What a save holds of `letter` for a holder of `item`: the letter while its paper is held, else the empty record.
[[nodiscard]] formats::MailRecord heldRecord(const formats::HeldMail &letter, std::uint16_t item);

}  // namespace pt::sim::mailbox
