#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "apps/menu_window.h"
#include "apps/phrase_view.h"
#include "apps/play_message.h"
#include "formats/g2d.h"
#include "formats/mail.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "render/types.h"
#include "rom/rom.h"

// The mailbox's windows and a letter, drawn (docs/design/mail.md, The pictures).
namespace pt::apps {

// Bank 408 of msgdata/pl_msg.narc.
inline constexpr std::uint16_t kMailboxBank = 408;
enum class MailboxEntry : std::uint8_t {
	Title, Read, Erase, Give, Cancel, Which = 6, EraseIt, HoldIt, InBag, BagFull, Stopped, Count
};

struct MailboxArt {
	std::vector<formats::Message> texts;  // bank 408
	// graphic/fld_comact.narc: the list's scroll arrows, up and down.
	formats::g2d::Tiles arrowTiles;
	formats::g2d::Cells arrowCells;
	formats::g2d::Palettes arrowColors;
	[[nodiscard]] const formats::Message &text(MailboxEntry entry) const { return texts.at(static_cast<std::size_t>(entry)); }
};
[[nodiscard]] rom::Result<MailboxArt> readMailboxArt(const fs::Tree &tree, std::size_t glyphs);

// The list: the writers' names, blue for a boy and red for a girl, and CANCEL, seven rows at a time.
inline constexpr std::size_t kMailboxRows = 7, kMailboxMargin = 2;
struct MailboxRow {
	std::vector<std::uint16_t> name;
	bool girl = false;
	bool operator==(const MailboxRow &) const = default;
};
// The list's top row once the cursor is at `cursor` of `count` rows, from `top` before.
[[nodiscard]] std::size_t mailboxTop(std::size_t top, std::size_t cursor, std::size_t count);
// The row of the list, or of a letter's menu, under a pixel; none off them.
[[nodiscard]] std::optional<std::size_t> mailboxRowAt(std::array<int, 2> pixel, std::size_t top, std::size_t count);
inline constexpr std::size_t kMailMenuRows = 4;
[[nodiscard]] std::optional<std::size_t> mailMenuRowAt(std::array<int, 2> pixel);

// The title and the list, and a letter's menu, as windows over the field: clear outside them, one screen in size.
[[nodiscard]] render::Picture mailboxListPicture(const MailboxArt &art, const MenuArt &menu, const formats::Font &font,
												 const std::vector<MailboxRow> &rows, std::size_t cursor, std::size_t top);
[[nodiscard]] render::Picture mailMenuPicture(const MailboxArt &art, const MenuArt &menu, const formats::Font &font,
											  std::size_t cursor);

// A paper: graphic/mail_gra.narc members kind (colours), 12 + kind (tiles) and 24 + kind (the screen).
struct PaperArt {
	formats::g2d::Tiles tiles;
	formats::g2d::Screen screen;
	formats::g2d::Palettes colors;
};
[[nodiscard]] rom::Result<PaperArt> readPaperArt(const fs::Tree &tree, std::uint8_t kind);
// The letter's icons' tiles (pl_poke_icon's member by the icon's number); a number past the archive shows number 7,
// as in the game.
[[nodiscard]] rom::Result<std::array<std::optional<formats::g2d::Tiles>, formats::kMailIcons>> readMailIcons(
	const fs::Tree &tree, const formats::Mail &mail);

struct LetterLook {
	const PaperArt *paper = nullptr;
	const PhraseArt *phrases = nullptr;  // the sentences and the words
	const std::array<std::optional<formats::g2d::Tiles>, formats::kMailIcons> *icons = nullptr;
	const formats::g2d::Palettes *iconColors = nullptr;
	const formats::Font *font = nullptr;
};
[[nodiscard]] render::Picture letterPicture(const LetterLook &look, const formats::Mail &mail);

// The writing screen (docs/design/mail.md, Writing a letter): a plate for each phrase, and CONFIRM's and CANCEL's.
inline constexpr std::size_t kWriterPlates = formats::kMailPhrases + 2, kConfirmPlate = formats::kMailPhrases,
							 kCancelPlate = kConfirmPlate + 1;
// mail_gra.narc member 36: the plates' screen, over any paper's tiles; and bank 409's texts.
inline constexpr std::uint16_t kWriterBank = 409;
enum class WriterEntry : std::uint8_t { Confirm, Cancel, NothingWritten, StopGiving, Count };
struct WriterArt {
	formats::g2d::Screen plates;
	std::vector<formats::Message> texts;
	[[nodiscard]] const formats::Message &text(WriterEntry entry) const { return texts.at(static_cast<std::size_t>(entry)); }
};
[[nodiscard]] rom::Result<WriterArt> readWriterArt(const fs::Tree &tree, std::size_t glyphs);
// The plate under a pixel; none off them.
[[nodiscard]] std::optional<std::size_t> writerPlateAt(std::array<int, 2> pixel);
// A plate's grey: at rest, and at its brightest under the cursor.
inline constexpr std::uint8_t kPlateRest = 16, kPlateBright = 28;
// The paper with its plates over it, `chosen` in `level`'s grey and the others at rest, and the phrases written.
[[nodiscard]] render::Picture writerPicture(const LetterLook &look, const WriterArt &art, const formats::Mail &mail,
											std::size_t chosen, std::uint8_t level);

}  // namespace pt::apps
