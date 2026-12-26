#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "formats/save_parts.h"

// A Mail's letter (docs/re/saves.md, The mailbox): the same 0x38 bytes in the PC's mailbox and in the party entry of
// the Pokémon that holds it.
namespace pt::formats {

// A party entry's letter: after its stats, in the battle values.
inline constexpr std::size_t kHeldMailAt = 0x14;

inline constexpr std::size_t kMailIcons = 3, kMailPhrases = 3, kMailWords = 2;
inline constexpr std::uint16_t kNoMailWord = 0xFFFF;

// Up to three of the party's icons as the letter was written: the icon's number and its colour row.
struct MailIcon {
	std::uint16_t number = 0;
	std::uint8_t row = 0;
	std::uint8_t form = 0;  // of the species whose number does not tell it (docs/design/mail.md, A letter's bytes)
	bool operator==(const MailIcon &) const = default;
};
struct MailPhrase {
	std::uint16_t kind = kNoMailWord, sentence = 0;
	std::array<std::uint16_t, kMailWords> words{kNoMailWord, kNoMailWord};
	bool operator==(const MailPhrase &) const = default;
};
struct Mail {
	std::uint8_t kind = 0;    // the paper, 0-11
	std::uint8_t gender = 0;  // the writer's: 1 a girl
	std::vector<std::uint16_t> name{};  // the writer's, without its end mark
	std::array<std::optional<MailIcon>, kMailIcons> icons{};
	std::array<MailPhrase, kMailPhrases> phrases{};
	bool operator==(const Mail &) const = default;
};
// The letter of a record; none for a record without one.
[[nodiscard]] std::optional<Mail> mailOf(const MailRecord &record);
// A record without a mail, as the game leaves one, and the record of a letter written by `trainerId`.
[[nodiscard]] MailRecord emptyMail();
[[nodiscard]] MailRecord recordOf(const Mail &mail, std::uint32_t trainerId);

// The letter that a party member holds since play started, found by the Pokémon's personality; its held item is the
// letter's paper. An empty record: it holds none now, whatever the save that play started from has.
struct HeldMail {
	std::uint32_t personality = 0;
	MailRecord record{};
	bool operator==(const HeldMail &) const = default;
};
inline constexpr std::size_t kMostHeldMails = 6;  // the party's

}  // namespace pt::formats
