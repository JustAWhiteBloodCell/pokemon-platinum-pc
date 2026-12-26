// GIVE from the field bag: the party screen in its give mode (field-menus.md, Giving an item).
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "apps/play.h"
#include "apps/pocket_screen_menu.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"

namespace pt::apps {

// Bank 453's entries: the prompt, "<member> was given the <item> to hold.", "<member> is already holding <an item>."
// with "Would you like to switch the two items?" on its second page, and "The <item> was taken and replaced with the
// <item>.". Bank 393 names an item with its article.
inline constexpr std::uint16_t kGivePromptEntry = 31, kGivenEntry = 118, kHoldingEntry = 78, kSwitchedEntry = 84;
// "Must remove Mail before the Pokémon is allowed to hold an item.", for a member holding Mail.
inline constexpr std::uint16_t kMailHeldEntry = 77;
// An egg cannot hold an item: the buzzer, and the prompt stays.
inline constexpr std::uint16_t kBuzzerSound = 0x5F2;
inline constexpr std::uint16_t kItemArticleBank = 393;

struct GiveArt {
	std::vector<std::uint16_t> prompt;
	formats::Message given, holding, switched, mailHeld;
	std::vector<std::vector<std::uint16_t>> articles;  // by item
};
[[nodiscard]] rom::Result<GiveArt> readGiveArt(const fs::Tree &tree, std::size_t glyphs);

// Choosing: the party screen's cursor picks a member. Given, Switched and MailHeld: the message prints, then A or B
// goes back. Holding: the question prints, a page at a time. Switching: YES/NO.
enum class GiveStage : std::uint8_t { Choosing, Given, Holding, Switching, Switched, MailHeld };
struct Give {
	std::uint16_t item = 0;
	GiveStage stage = GiveStage::Choosing;
	std::uint8_t member = 0;
	std::uint16_t held = 0;            // the member's item when it was picked
	std::vector<std::uint16_t> name;   // the member's, buffer 0
	BagPrinting print;
	std::uint8_t cursor = 0;            // YES 0, NO 1
	bool fromMember = false;            // ITEM's GIVE: it ends on the party screen
	bool mail = false;                  // a paper: its letter is written first (docs/design/mail.md)
	std::optional<std::uint8_t> record;  // the mailbox's record whose paper it is; none: from the bag
	std::vector<std::uint16_t> sounds;  // asked for by the last step
	bool operator==(const Give &) const = default;
};
// YES/NO opens kGiveYesNoAfter frames after the question is done (L after its last letter).
inline constexpr std::uint8_t kGiveYesNoAfter = 3;
// What a step ends in: back to the bag, or the item given to the member now (play takes it from the bag and puts the
// member's old item back), or a letter to write before that.
enum class GiveEnd : std::uint8_t { Back, Given, Write };

// The member at the cursor picked, holding `held` (`mail`: Mail): plays kPocketChoiceSound and prints the answer (the
// item is given), the question when it holds an item, or kMailHeldEntry when it holds Mail.
[[nodiscard]] std::optional<GiveEnd> pickForGive(Give &give, const GiveArt &art, const ItemMenuArt &items,
												 std::uint8_t member, std::uint16_t held, bool mail,
												 std::vector<std::uint16_t> name, std::uint8_t each);
// The letter is written and given: the answer prints.
void answerWritten(Give &give, const GiveArt &art, const ItemMenuArt &items, std::uint8_t each);
// The buffers of the stage's message.
[[nodiscard]] MessageBuffers giveBuffers(const GiveArt &art, const ItemMenuArt &items, const Give &give);
// One frame after the pick. Holding: a printed page waits for A or B (kPageSound), the last opens YES/NO. Switching:
// Up and Down move the cursor, not round; YES gives the item and prints the answer; NO or B goes back. Given and
// Switched: A or B goes back once the answer is done, without a sound.
[[nodiscard]] std::optional<GiveEnd> stepGive(Give &give, const GiveArt &art, const ItemMenuArt &items,
											  const input::Actions &pressed, std::uint8_t each);

// The message over the party screen's picture `out`: the field's message box, and YES/NO as TRASH's.
void drawGive(render::Picture &out, const GiveArt &art, const ItemMenuArt &items, const formats::Font &font,
			  const MessageArt &box, const Give &give);

}  // namespace pt::apps
