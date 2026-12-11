#pragma once

// Command 437's records screen over the field (docs/design/records-screen.md): a menu of records, and a record's page
// of names and values, with the message box below.

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "apps/field_menu.h"
#include "apps/menu_window.h"
#include "apps/play.h"
#include "input/controls.h"

namespace pt::apps {

// Bank 532 of msgdata/pl_msg.narc (records-screen.md, Text): the records' names from entry 0, the way out, a page's
// line (rank and name, buffers 0 and 1), the values' formats (buffer 0), the menu's question, the records'
// descriptions from entry 23, and the delete hint.
inline constexpr std::uint16_t kRecordsBank = 532, kRecordsExit = 13, kRecordsLine = 14, kRecordsQuestion = 22,
							   kRecordsDescriptions = 23, kRecordsDeleteHint = 36;
inline constexpr std::size_t kRecordKinds = 13;
// The menus by 437's operand modulo 3: how many records and the first (ARM9 0x020E5CD0).
struct RecordsList {
	std::uint8_t count = 0, first = 0;
};
inline constexpr std::array<RecordsList, 3> kRecordsLists{{{6, 0}, {4, 6}, {3, 10}}};
// Each record's value: its cap, and the entry that formats it (ARM9 0x020F0254).
struct RecordFormat {
	std::uint32_t cap = 0;
	std::uint16_t entry = 0;
};
inline constexpr std::array<RecordFormat, kRecordKinds> kRecordFormats{{{9999, 15},
																		{9999, 15},
																		{9999, 15},
																		{9999, 15},
																		{9999, 15},
																		{7, 16},
																		{999999, 19},
																		{999999, 19},
																		{999999, 18},
																		{999999, 19},
																		{9999, 21},
																		{100, 20},
																		{65535, 17}}};

// The screen: the menu with its cursor (count is the way out), or a record's page.
struct RecordsScreen {
	RecordsList list;
	std::uint8_t cursor = 0;
	std::optional<std::uint8_t> page;  // the record shown, from 0 to 12
};
[[nodiscard]] RecordsScreen openRecords(std::uint16_t operand);

// One frame of presses: up and down move the cursor without wrapping; A on a record opens its page and on the way out
// closes, B closes; on a page A or B goes back to the menu. Each of these plays kRecordsSound. Returns whether it
// closed.
inline constexpr std::uint16_t kRecordsSound = 0x5DC;
struct RecordsStep {
	bool closed = false;
	std::vector<std::uint16_t> sounds;
};
[[nodiscard]] RecordsStep stepRecords(RecordsScreen &screen, const input::Actions &pressed);

// The player's own value of record `record` (records-screen.md, Values): the Battle Tower's best streaks from the
// frontier's u16s 0, 2, 4, 6 and 8, then the game's records, capped by kRecordFormats.
[[nodiscard]] std::uint32_t ownRecord(std::size_t record, const std::array<std::uint16_t, 10> &frontier,
									  std::span<const std::uint32_t> records);

// The art: the menu window's, the message box's, the font, bank 532 and graphic/ranking.narc's cursor (cell 0) and
// delete hint (cell 2), tiles member 1, colours member 0.
struct RecordsArt {
	formats::Font font;
	MenuArt menu;
	MessageArt box;
	std::vector<formats::Message> lines;
	formats::g2d::Cells cells;
	formats::g2d::Tiles tiles;
	formats::g2d::Palettes colors;
};
[[nodiscard]] rom::Result<RecordsArt> readRecordsArt(const fs::Tree &tree);

// What a page shows of the player: their name and the values.
struct RecordsShown {
	std::array<std::uint16_t, 8> name{};
	std::array<std::uint32_t, kRecordKinds> values{};
};
// The screen over the field, clear where the field shows.
[[nodiscard]] render::Picture recordsPicture(const RecordsArt &art, const RecordsScreen &screen,
											 const RecordsShown &shown);

// The screen in play: opens while ScriptState::recordsScreen is set, closes it when done.
class RecordsPlay {
public:
	[[nodiscard]] static rom::Result<RecordsPlay> create(const fs::Tree &tree);
	// One frame of presses: whether the screen has it, the field then waiting.
	[[nodiscard]] bool step(Game &game, const input::Actions &pressed);
	[[nodiscard]] bool open() const { return screen_.has_value(); }
	[[nodiscard]] rom::Result<std::span<const PlayDrawing::Overlay>> overlays(render::Renderer &renderer,
																			   const Game &game);
	[[nodiscard]] const std::vector<std::uint16_t> &sounds() const { return sounds_; }
	void pictureEnded();
	void forget();

private:
	explicit RecordsPlay(RecordsArt art) : art_(std::move(art)) {}

	RecordsArt art_;
	std::optional<RecordsScreen> screen_;
	std::vector<std::uint16_t> sounds_;
	bool drawn_ = false;
	std::shared_ptr<const render::Texture> texture_;
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
	std::vector<PlayDrawing::Overlay> overlays_;
};

}  // namespace pt::apps
