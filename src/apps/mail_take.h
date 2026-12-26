#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "apps/party_screen.h"
#include "apps/pocket_screen_menu.h"
#include "input/controls.h"

// MAIL's TAKE on the party screen (docs/design/mail.md, Taking a letter): to the PC, or its paper to the bag.
namespace pt::apps {

// Bank 453's entries: MAIL and its menu's READ; the menu's question; TAKE's two questions and its answers.
inline constexpr std::uint16_t kMailEntry = 148, kReadEntry = 149, kDoWhatMailEntry = 39;
enum class MailTakeEntry : std::uint8_t { ToPc = 43, Sent = 46, LosesWords = 47, PcFull = 50, Taken = 51, BagFull = 83 };

struct MailTakeArt {
	std::vector<formats::Message> texts;  // bank 453
	[[nodiscard]] const formats::Message &text(MailTakeEntry entry) const { return texts.at(static_cast<std::size_t>(entry)); }
};
[[nodiscard]] rom::Result<MailTakeArt> readMailTakeArt(const fs::Tree &tree, std::size_t glyphs);

struct MailTake {
	std::uint8_t member = 0;
	MailTakeEntry entry = MailTakeEntry::ToPc;
	bool asking = false;	 // YES/NO shows
	std::uint8_t yesNo = 0;	 // YES 0, NO 1
	BagPrinting print{};
	bool operator==(const MailTake &) const = default;
};
[[nodiscard]] MailTake startMailTake(const MailTakeArt &art, std::uint8_t member, std::uint8_t each);

// What a frame ends in: over with nothing done, or YES to the letter sent to the PC or its paper put in the bag, which
// answerMailTake then answers.
enum class MailTakeEnd : std::uint8_t { Back, ToPc, ToBag };
[[nodiscard]] std::optional<MailTakeEnd> stepMailTake(MailTake &take, const MailTakeArt &art, const input::Actions &pressed,
													  const input::Pointer &pointer, std::uint8_t each,
													  std::vector<std::uint16_t> &sounds);
void answerMailTake(MailTake &take, const MailTakeArt &art, MailTakeEnd asked, bool room, std::uint8_t each);
void drawMailTake(render::Picture &out, const PartyArt &party, const ItemMenuArt &items, const MailTakeArt &art,
				  const MailTake &take);

}  // namespace pt::apps
