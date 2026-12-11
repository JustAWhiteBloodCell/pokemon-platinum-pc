#include "apps/records_screen.h"

#include <algorithm>
#include <string>
#include <utility>

#include "apps/menu_draw.h"

namespace pt::apps {

using rom::Error;
using rom::Result;

namespace {

// The windows, in tiles (records-screen.md, Layout): the menu's and a page's at (4, 1), 24 wide, the menu two rows a
// line and a page 12 rows; their pictures start a tile up and left, at the frame.
constexpr std::uint32_t kWindowColumn = 4, kWindowRow = 1, kWindowColumns = 24, kPageRows = 12, kTile = 8;
constexpr std::int64_t kWindowX = kWindowColumn * kTile, kWindowY = kWindowRow * kTile;
// In the window: the letters 8 pixels in, lines 16 apart, a page's values ending at 184.
constexpr std::int64_t kTextX = 8, kLineHeight = 16, kValueRight = 184;
// ranking.narc's cells: the cursor, its centre at x 126 and 16 below its line's top; the delete hint's bar, and its
// words in a window at tile (8, 14).
constexpr std::size_t kCursorCell = 0, kHintCell = 2;
constexpr std::int32_t kCursorX = 126, kCursorBelow = 16, kHintX = 74, kHintY = 120;
constexpr std::int64_t kHintTextX = 8 * kTile, kHintTextY = 14 * kTile;
constexpr const char *kRankingArchive = "graphic/ranking.narc";
constexpr std::size_t kRankingColors = 0, kRankingTiles = 1, kRankingCells = 2;
// The game's records each own record reads (records-screen.md, Values): won battles over battles for the average,
// Pokémon defeated, caught, eggs hatched, fished, contest wins (two records), their entries (two more), ribbons.
constexpr std::size_t kTowerRecords = 5, kFrontierStep = 2;
constexpr std::size_t kStreakWins = 0x1D, kStreakBattles = 0xF, kDefeated = 0x29, kCaught = 9, kHatched = 0xB,
					  kFished = 0xA, kContestWins = 0x5C, kContestWinsLink = 0x5D, kContests = 0x5A,
					  kContestsLink = 0x5B, kRibbons = 0x5E;
constexpr std::size_t kAverage = 5, kDefeatedRow = 6, kCaughtRow = 7, kHatchedRow = 8, kFishedRow = 9, kWinsRow = 10,
					  kPercentRow = 11, kRibbonsRow = 12;
constexpr std::uint32_t kPercent = 100;
constexpr std::uint16_t kDigitZero = 0x121;
constexpr std::uint16_t kFirstRank = 1;

void paste(render::Picture &out, const render::Picture &in, std::int64_t x0, std::int64_t y0) {
	pasteOpaque(out, in, x0, y0);
}

std::vector<std::uint16_t> numberCodes(std::uint32_t n) {
	std::vector<std::uint16_t> out;
	do {
		out.insert(out.begin(), static_cast<std::uint16_t>(kDigitZero + n % 10));
		n /= 10;
	} while (n != 0);
	return out;
}

// A one-line entry's letters, its buffer commands (group 0x01) filled from `buffers`.
std::vector<std::uint16_t> lineCodes(const formats::Message &message, const MessageBuffers &buffers) {
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.push_back(t.code);
		} else if (t.kind == formats::Token::Kind::Command && t.code >> 8 == 0x01 && !t.params.empty() &&
				   t.params[0] < buffers.size()) {
			out.insert(out.end(), buffers[t.params[0]].begin(), buffers[t.params[0]].end());
		}
	}
	return out;
}

std::vector<std::uint16_t> nameCodes(const std::array<std::uint16_t, 8> &name) {
	constexpr std::uint16_t kEnd = 0xFFFF;
	std::vector<std::uint16_t> out;
	for (const std::uint16_t c : name) {
		if (c == kEnd) {
			break;
		}
		out.push_back(c);
	}
	return out;
}

std::uint32_t recordOf(std::span<const std::uint32_t> records, std::size_t id) {
	return id < records.size() ? records[id] : 0;
}

template <typename T>
Result<T> rankingMember(const fs::Tree &tree, std::size_t n, Result<T> (*read)(std::span<const std::uint8_t>)) {
	auto bytes = tree.member(kRankingArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::string(kRankingArchive) + " member " + std::to_string(n) + ": " +
									out.error().message});
	}
	return out;
}

}  // namespace

RecordsScreen openRecords(std::uint16_t operand) {
	return RecordsScreen{kRecordsLists[operand % kRecordsLists.size()], 0, std::nullopt};
}

RecordsStep stepRecords(RecordsScreen &screen, const input::Actions &pressed) {
	RecordsStep out;
	const auto press = [&](input::Action a) { return input::has(pressed, a); };
	if (screen.page) {
		if (press(input::Action::Confirm) || press(input::Action::Cancel)) {
			screen.page.reset();
			out.sounds.push_back(kRecordsSound);
		}
		return out;
	}
	if (press(input::Action::Up) && screen.cursor > 0) {
		--screen.cursor;
		out.sounds.push_back(kRecordsSound);
	} else if (press(input::Action::Down) && screen.cursor < screen.list.count) {
		++screen.cursor;
		out.sounds.push_back(kRecordsSound);
	} else if (press(input::Action::Cancel) || (press(input::Action::Confirm) && screen.cursor == screen.list.count)) {
		out.closed = true;
		out.sounds.push_back(kRecordsSound);
	} else if (press(input::Action::Confirm)) {
		screen.page = static_cast<std::uint8_t>(screen.list.first + screen.cursor);
		out.sounds.push_back(kRecordsSound);
	}
	return out;
}

std::uint32_t ownRecord(std::size_t record, std::span<const std::uint16_t> frontier,
						std::span<const std::uint32_t> records) {
	std::uint64_t value = 0;
	if (record < kTowerRecords) {
		value = record * kFrontierStep < frontier.size() ? frontier[record * kFrontierStep] : 0;
	} else {
		switch (record) {
		case kAverage: {
			const std::uint32_t battles = recordOf(records, kStreakBattles);
			value = battles == 0 ? 0 : recordOf(records, kStreakWins) / battles;
			break;
		}
		case kDefeatedRow:
			value = recordOf(records, kDefeated);
			break;
		case kCaughtRow:
			value = recordOf(records, kCaught);
			break;
		case kHatchedRow:
			value = recordOf(records, kHatched);
			break;
		case kFishedRow:
			value = recordOf(records, kFished);
			break;
		case kWinsRow:
			value = std::uint64_t{recordOf(records, kContestWins)} + recordOf(records, kContestWinsLink);
			break;
		case kPercentRow: {
			const std::uint64_t entered = std::uint64_t{recordOf(records, kContests)} + recordOf(records, kContestsLink);
			const std::uint64_t won = std::uint64_t{recordOf(records, kContestWins)} + recordOf(records, kContestWinsLink);
			value = entered == 0 ? 0 : won * kPercent / entered;
			break;
		}
		case kRibbonsRow:
			value = recordOf(records, kRibbons);
			break;
		default:
			return 0;
		}
	}
	return static_cast<std::uint32_t>(std::min<std::uint64_t>(value, kRecordFormats[record].cap));
}

Result<RecordsArt> readRecordsArt(const fs::Tree &tree) {
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	auto menu = font ? readMenuArt(tree) : std::unexpected(font.error());
	auto box = menu ? readMessageArt(tree) : std::unexpected(menu.error());
	if (!box) {
		return std::unexpected(Error{"the records screen: " + box.error().message});
	}
	auto file = tree.member("msgdata/pl_msg.narc", kRecordsBank);
	auto lines = file ? formats::readBank(*file, font->glyphs.size()) : std::unexpected(Error{file.error().message});
	if (lines && lines->size() <= kRecordsDeleteHint) {
		lines = std::unexpected(Error{"bank 532 is short"});
	}
	auto colors = lines ? rankingMember<formats::g2d::Palettes>(tree, kRankingColors, formats::g2d::readPalettes)
						: std::unexpected(lines.error());
	auto tiles = colors ? rankingMember<formats::g2d::Tiles>(tree, kRankingTiles, formats::g2d::readTiles)
						: std::unexpected(colors.error());
	auto cells = tiles ? rankingMember<formats::g2d::Cells>(tree, kRankingCells, formats::g2d::readCells)
					   : std::unexpected(tiles.error());
	if (cells && cells->cells.size() <= kHintCell) {
		cells = std::unexpected(Error{std::string(kRankingArchive) + ": too few cells"});
	}
	if (!cells) {
		return std::unexpected(Error{"the records screen: " + cells.error().message});
	}
	return RecordsArt{std::move(*font), std::move(*menu),  std::move(*box),   std::move(*lines),
					  std::move(*cells), std::move(*tiles), std::move(*colors)};
}

render::Picture recordsPicture(const RecordsArt &art, const RecordsScreen &screen, const RecordsShown &shown) {
	render::Picture out{{256, 192}, std::vector<std::uint8_t>(std::size_t{256} * 192 * render::kRgbaBytes, 0)};
	const std::uint16_t ink = art.menu.windowColors[1], shadow = art.menu.windowColors[2];
	const auto entry = [&](std::size_t n) -> const formats::Message & { return art.lines[n]; };
	const std::uint16_t told = screen.page ? static_cast<std::uint16_t>(kRecordsDescriptions + *screen.page)
										   : kRecordsQuestion;
	if (screen.page) {
		paste(out, menuWindow(art.menu, kWindowColumns, kPageRows), kWindowX - kTile, kWindowY - kTile);
		// The player's own line; the saved board's lines are not read (O138).
		const std::size_t record = *screen.page;
		MessageBuffers line;
		line[0] = numberCodes(kFirstRank);
		line[1] = nameCodes(shown.name);
		writeLetters(out, art.font, lineCodes(entry(kRecordsLine), line), kWindowX + kTextX, kWindowY, ink, shadow);
		MessageBuffers value;
		value[0] = numberCodes(shown.values[record]);
		const auto codes = lineCodes(entry(kRecordFormats[record].entry), value);
		writeLetters(out, art.font, codes, kWindowX + kValueRight - lettersWidth(art.font, codes), kWindowY, ink,
					 shadow);
		drawCellAt(out, art.cells, kHintCell, art.tiles, art.colors, kHintX, kHintY);
		writeLetters(out, art.font, characters(entry(kRecordsDeleteHint)), kHintTextX, kHintTextY, ink, shadow);
	} else {
		const std::uint32_t rows = 2u * (screen.list.count + 1u);
		paste(out, menuWindow(art.menu, kWindowColumns, rows), kWindowX - kTile, kWindowY - kTile);
		for (std::uint8_t i = 0; i <= screen.list.count; ++i) {
			const std::size_t n = i == screen.list.count ? kRecordsExit : std::size_t{screen.list.first} + i;
			writeLetters(out, art.font, characters(entry(n)), kWindowX + kTextX, kWindowY + kLineHeight * i, ink,
						 shadow);
		}
		drawCellAt(out, art.cells, kCursorCell, art.tiles, art.colors, kCursorX,
				   static_cast<std::int32_t>(kLineHeight * screen.cursor + kCursorBelow));
	}
	paste(out, messagePicture(entry(told), 0, art.font, art.box), kMessageBoxAt[0], kMessageBoxAt[1]);
	return out;
}

Result<RecordsPlay> RecordsPlay::create(const fs::Tree &tree) {
	auto art = readRecordsArt(tree);
	if (!art) {
		return std::unexpected(art.error());
	}
	return RecordsPlay(std::move(*art));
}

bool RecordsPlay::step(Game &game, const input::Actions &pressed) {
	sounds_.clear();
	if (!game.scripts().recordsScreen || game.battle()) {
		screen_.reset();
		return false;
	}
	if (!screen_) {
		screen_ = openRecords(*game.scripts().recordsScreen);
		drawn_ = false;
		return true;
	}
	const RecordsScreen before = *screen_;
	RecordsStep stepped = stepRecords(*screen_, pressed);
	sounds_ = std::move(stepped.sounds);
	if (stepped.closed) {
		game.closeRecords();
		screen_.reset();
	} else if (screen_->cursor != before.cursor || screen_->page != before.page) {
		drawn_ = false;
	}
	return true;
}

Result<std::span<const PlayDrawing::Overlay>> RecordsPlay::overlays(render::Renderer &renderer, const Game &game) {
	overlays_.clear();
	if (!screen_) {
		return std::span<const PlayDrawing::Overlay>(overlays_);
	}
	if (!drawn_ || !texture_) {
		RecordsShown shown;
		shown.name = game.playerName();
		for (std::size_t r = 0; r < kRecordKinds; ++r) {
			shown.values[r] = ownRecord(r, game.frontier(), game.scripts().records);
		}
		auto made = renderer.makeTexture(recordsPicture(art_, *screen_, shown), {render::Filter::Nearest, true});
		if (!made) {
			return std::unexpected(Error{"the records screen's picture: " + made.error().message});
		}
		if (texture_) {
			leaving_.push_back(std::move(texture_));
		}
		texture_ = std::make_shared<const render::Texture>(std::move(*made));
		drawn_ = true;
	}
	overlays_.push_back({{0, 0}, {256, 192}, texture_.get()});
	return std::span<const PlayDrawing::Overlay>(overlays_);
}

void RecordsPlay::pictureEnded() { gone_ = std::exchange(leaving_, {}); }

void RecordsPlay::forget() {
	texture_.reset();
	drawn_ = false;
	leaving_.clear();
	gone_.clear();
	overlays_.clear();
}

}  // namespace pt::apps
