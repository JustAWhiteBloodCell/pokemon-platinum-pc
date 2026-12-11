#include "apps/records_screen_frontier.h"

#include <algorithm>
#include <string>
#include <utility>

namespace pt::apps {

using rom::Error;
using rom::Result;

namespace {

constexpr const char *kFrontierArchive = "resource/eng/frontier_graphic/frontier_bg.narc";
constexpr std::size_t kFrontierScreen = 0x7B, kFrontierTiles = 0x7C, kFrontierColors = 0xAA;
// The letters: graphic/pl_font.narc member 6's colours 1 and 2.
constexpr std::size_t kLetterColorsMember = 6, kInk = 1, kShadow = 2;
constexpr std::uint16_t kDigitZero = 0x121, kSpeciesBank = 412;

// Bank 16's entries (records-screen.md, The Battle Frontier's record).
constexpr std::uint16_t kTitles = 21, kRulesTitles = 26, kLastLabel = 29, kBestLabel = 31, kPartnerTrainer = 32,
						kPartnerFriend = 33, kLevel50 = 34, kOpenLevel = 35, kTradesHeading = 36, kPointsHeading = 37,
						kStreakWords = 38, kSpeciesRecord = 39, kNumber = 40, kPoints = 41, kClearedWords = 43;
constexpr std::uint8_t kLastRules = 2, kBothPartners = 3;

// Where the letters go, in pixels: the title's line, its right end; a row's label, its words, the first number's right
// end and the second's.
constexpr std::int16_t kTitleY = 16, kTitleX = 24, kTitleRight = 232, kLabelX = 16, kWordsX = 84, kNumberRight = 172,
					   kSecondRight = 240, kArcadeWordsX = 74, kArcadeRight = 181;
constexpr std::int16_t kFirstRow = 56, kRowStep = 24, kPairStep = 16, kSecondPart = 64;

// One run of letters: an entry, where it starts (or ends, if `right`), and the number or species in buffer 0.
struct Line {
	std::uint16_t entry = 0;
	std::int16_t x = 0, y = 0;
	bool right = false;
	std::int8_t number = -1;  // which of the page's numbers, or none
	bool species = false;
};
using Lines = std::vector<Line>;

// A row: its label, its words and numbers, from number `n` on.
void row(Lines &out, std::uint16_t label, std::int16_t y, std::uint16_t words, std::int16_t wordsX,
		 std::int16_t right, std::int8_t n) {
	out.push_back({label, kLabelX, y});
	out.push_back({words, wordsX, y});
	out.push_back({kNumber, right, y, true, n});
}

// Each facility's lines (one handler a kind).
Lines towerLines(const FrontierPage &page) {
	Lines out;
	if (page.rules < kLastRules) {
		row(out, kLastLabel, kFirstRow, kStreakWords, kWordsX, kNumberRight, 0);
		row(out, kBestLabel, kFirstRow + kRowStep, kStreakWords, kWordsX, kNumberRight, 1);
		return out;
	}
	for (std::int16_t part = 0; part < 2; ++part) {
		const std::int16_t y = static_cast<std::int16_t>(kFirstRow + part * kSecondPart);
		const auto n = static_cast<std::int8_t>(2 * part);
		out.push_back({part == 0 ? kPartnerTrainer : kPartnerFriend, kLabelX, y});
		row(out, kLastLabel, static_cast<std::int16_t>(y + kRowStep), kStreakWords, kWordsX, kNumberRight, n);
		row(out, kBestLabel, static_cast<std::int16_t>(y + kRowStep + kPairStep), kStreakWords, kWordsX, kNumberRight,
			static_cast<std::int8_t>(n + 1));
	}
	return out;
}

Lines factoryLines(const FrontierPage &) {
	Lines out;
	out.push_back({kTradesHeading, kSecondRight, kFirstRow, true});
	for (std::int16_t level = 0; level < 2; ++level) {
		const std::int16_t y = static_cast<std::int16_t>(kFirstRow + level * kSecondPart);
		const auto n = static_cast<std::int8_t>(4 * level);
		out.push_back({level == 0 ? kLevel50 : kOpenLevel, kLabelX, y});
		for (std::int16_t r = 0; r < 2; ++r) {
			const auto ry = static_cast<std::int16_t>(y + kRowStep + r * kPairStep);
			row(out, r == 0 ? kLastLabel : kBestLabel, ry, kStreakWords, kWordsX, kNumberRight,
				static_cast<std::int8_t>(n + 2 * r));
			out.push_back({kNumber, kSecondRight, ry, true, static_cast<std::int8_t>(n + 2 * r + 1)});
		}
	}
	return out;
}

Lines castleLines(const FrontierPage &) {
	Lines out;
	out.push_back({kPointsHeading, kSecondRight, kFirstRow, true});
	for (std::int16_t r = 0; r < 2; ++r) {
		const auto y = static_cast<std::int16_t>(kFirstRow + kRowStep * (r + 1));
		row(out, r == 0 ? kLastLabel : kBestLabel, y, kStreakWords, kWordsX, kNumberRight,
			static_cast<std::int8_t>(2 * r));
		out.push_back({kPoints, kSecondRight, y, true, static_cast<std::int8_t>(2 * r + 1)});
	}
	return out;
}

Lines hallLines(const FrontierPage &) {
	Lines out;
	out.push_back({kSpeciesRecord, kLabelX, kFirstRow, false, -1, true});
	row(out, kLastLabel, kFirstRow + kRowStep, kStreakWords, kWordsX, kNumberRight, 0);
	row(out, kBestLabel, kFirstRow + 2 * kRowStep, kStreakWords, kWordsX, kNumberRight, 1);
	return out;
}

Lines arcadeLines(const FrontierPage &page) {
	constexpr std::int16_t kArcadeRow = 64;
	const std::int16_t first = page.arcadeWindows ? kArcadeRow : kFirstRow;
	Lines out;
	row(out, kLastLabel, first, kClearedWords, kArcadeWordsX, kArcadeRight, 0);
	row(out, kBestLabel, static_cast<std::int16_t>(first + kRowStep), kClearedWords, kArcadeWordsX, kArcadeRight, 1);
	return out;
}

using LinesOf = Lines (*)(const FrontierPage &);
constexpr std::array<LinesOf, 5> kLinesByFacility{towerLines, factoryLines, castleLines, hallLines, arcadeLines};

Lines linesOf(const FrontierPage &page) { return kLinesByFacility[static_cast<std::size_t>(page.facility)](page); }

std::vector<std::uint16_t> numberCodes(std::uint32_t n) {
	std::vector<std::uint16_t> out;
	do {
		out.insert(out.begin(), static_cast<std::uint16_t>(kDigitZero + n % 10));
		n /= 10;
	} while (n != 0);
	return out;
}

// An entry's letters, buffer 0 filled.
std::vector<std::uint16_t> codesOf(const formats::Message &message, const std::vector<std::uint16_t> &buffer0) {
	constexpr std::uint16_t kBufferGroup = 0x01;
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.push_back(t.code);
		} else if (t.kind == formats::Token::Kind::Command && t.code >> 8 == kBufferGroup) {
			out.insert(out.end(), buffer0.begin(), buffer0.end());
		}
	}
	return out;
}

template <typename T>
Result<T> frontierMember(const fs::Tree &tree, std::size_t n, Result<T> (*read)(std::span<const std::uint8_t>)) {
	auto bytes = tree.member(kFrontierArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(
			Error{std::string(kFrontierArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

}  // namespace

std::optional<FrontierPage> frontierPage(std::uint8_t a, std::uint8_t b, std::uint16_t c) {
	// B: 1 the Tower, 2 and 3 the Factory, 4 the Castle, 5 the Hall, and any other the Arcade.
	constexpr std::uint8_t kArcade = 6;
	constexpr std::array<Facility, 6> kByB{Facility::Arcade, Facility::Tower,  Facility::Factory,
										   Facility::Factory, Facility::Castle, Facility::Hall};
	const Facility f = b < kByB.size() ? kByB[b] : Facility::Arcade;
	if (a > kBothPartners || (a == kBothPartners && f != Facility::Tower)) {
		return std::nullopt;
	}
	return FrontierPage{f, a, b == kArcade, c};
}

namespace {

// Each facility's numbers, in the order its lines draw them, from the u16 records by id (records-screen.md, The
// Battle Frontier's record): one handler a kind.
using Records = std::span<const std::uint16_t>;
std::uint32_t recordAt(Records frontier, std::size_t id) { return id < frontier.size() ? frontier[id] : 0; }

// A pair of rules' records: the best at 2r, the last at 2r + 1; A 2 and 3 show rule A, then rule 3.
std::vector<std::uint32_t> towerNumbers(const FrontierPage &page, Records frontier) {
	std::vector<std::uint32_t> out;
	for (const std::size_t rules : page.rules < kLastRules ? std::vector<std::size_t>{page.rules}
															: std::vector<std::size_t>{page.rules, kBothPartners}) {
		out.push_back(recordAt(frontier, 2 * rules + 1));
		out.push_back(recordAt(frontier, 2 * rules));
	}
	return out;
}

// From 0x0A + 8A + 4 × the level: the best streak, the last, the best trades, the last.
std::vector<std::uint32_t> factoryNumbers(const FrontierPage &page, Records frontier) {
	constexpr std::size_t kFirst = 0x0A, kPerRules = 8, kPerLevel = 4;
	std::vector<std::uint32_t> out;
	for (std::size_t level = 0; level < 2; ++level) {
		const std::size_t base = kFirst + kPerRules * page.rules + kPerLevel * level;
		for (const std::size_t at : {std::size_t{1}, std::size_t{3}, std::size_t{0}, std::size_t{2}}) {
			out.push_back(recordAt(frontier, base + at));
		}
	}
	return out;
}

// From 0x46 + 8A: the best streak, the last, the last points; the best points at + 4.
std::vector<std::uint32_t> castleNumbers(const FrontierPage &page, Records frontier) {
	constexpr std::size_t kFirst = 0x46, kPerRules = 8;
	const std::size_t base = kFirst + kPerRules * page.rules;
	return {recordAt(frontier, base + 1), recordAt(frontier, base + 2), recordAt(frontier, base),
			recordAt(frontier, base + 4)};
}

// From 0x23 + 12A: the last streak, and at + 1 the species it was with, which must be C's for the streak to show. The
// best streak of C's species is in another save block, not read (O140).
std::vector<std::uint32_t> hallNumbers(const FrontierPage &page, Records frontier) {
	constexpr std::size_t kFirst = 0x23, kPerRules = 12;
	const std::size_t base = kFirst + kPerRules * page.rules;
	return {recordAt(frontier, base + 1) == page.species ? recordAt(frontier, base) : 0, 0};
}

// From 0x5E + 2A: the best games cleared, the last.
std::vector<std::uint32_t> arcadeNumbers(const FrontierPage &page, Records frontier) {
	constexpr std::size_t kFirst = 0x5E, kPerRules = 2;
	const std::size_t base = kFirst + kPerRules * page.rules;
	return {recordAt(frontier, base + 1), recordAt(frontier, base)};
}

using NumbersOf = std::vector<std::uint32_t> (*)(const FrontierPage &, Records);
constexpr std::array<NumbersOf, 5> kNumbersByFacility{towerNumbers, factoryNumbers, castleNumbers, hallNumbers,
													 arcadeNumbers};

}  // namespace

FrontierShown frontierShown(const FrontierPage &page, std::span<const std::uint16_t> frontier) {
	return {kNumbersByFacility[static_cast<std::size_t>(page.facility)](page, frontier), page.species};
}

std::size_t frontierNumbers(const FrontierPage &page) {
	std::size_t n = 0;
	for (const Line &l : linesOf(page)) {
		n = std::max(n, static_cast<std::size_t>(l.number + 1));
	}
	return n;
}

Result<FrontierArt> readFrontierArt(const fs::Tree &tree) {
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	auto file = font ? tree.member("msgdata/pl_msg.narc", kFrontierBank) : std::unexpected(font.error());
	auto lines = file ? formats::readBank(*file, font->glyphs.size()) : std::unexpected(Error{file.error().message});
	if (lines && lines->size() <= kClearedWords) {
		lines = std::unexpected(Error{"bank 16 is short"});
	}
	auto names = lines ? tree.member("msgdata/pl_msg.narc", kSpeciesBank) : std::unexpected(lines.error());
	auto species = names ? formats::readBank(*names, font->glyphs.size()) : std::unexpected(Error{names.error().message});
	auto colors = species ? frontierMember<formats::g2d::Palettes>(tree, kFrontierColors, formats::g2d::readPalettes)
						  : std::unexpected(species.error());
	if (colors && colors->colors.empty()) {
		colors = std::unexpected(Error{std::string(kFrontierArchive) + ": no colours"});
	}
	auto tiles = colors ? frontierMember<formats::g2d::Tiles>(tree, kFrontierTiles, formats::g2d::readTiles)
						: std::unexpected(colors.error());
	auto screen = tiles ? frontierMember<formats::g2d::Screen>(tree, kFrontierScreen, formats::g2d::readScreen)
						: std::unexpected(tiles.error());
	auto letterFile = screen ? tree.member("graphic/pl_font.narc", kLetterColorsMember) : std::unexpected(screen.error());
	auto letters = letterFile ? formats::g2d::readPalettes(*letterFile) : std::unexpected(letterFile.error());
	if (letters && letters->colors.size() <= kShadow) {
		letters = std::unexpected(Error{"graphic/pl_font.narc member 6: too few colours"});
	}
	if (!letters) {
		return std::unexpected(Error{"the Battle Frontier's record: " + letters.error().message});
	}
	return FrontierArt{std::move(*font),   std::move(*lines),         std::move(*species),        std::move(*tiles),
					   std::move(*screen), std::move(colors->colors), std::move(letters->colors)};
}

render::Picture frontierPicture(const FrontierArt &art, const FrontierPage &page, const FrontierShown &shown) {
	render::Picture out{{256, 192}, std::vector<std::uint8_t>(std::size_t{256} * 192 * render::kRgbaBytes, 0)};
	for (std::int64_t y = 0; y < 192; ++y) {
		for (std::int64_t x = 0; x < 256; ++x) {
			putPixel15(out, x, y, art.colors[0]);  // the backdrop
		}
	}
	drawLayer(out, art.screen, art.tiles, art.colors);
	const std::uint16_t ink = art.letterColors[kInk], shadow = art.letterColors[kShadow];
	const auto draw = [&](const Line &l) {
		std::vector<std::uint16_t> buffer;
		if (l.species) {
			buffer = l.species && shown.species < art.species.size() ? characters(art.species[shown.species])
																	 : std::vector<std::uint16_t>{};
		} else if (l.number >= 0) {
			const auto n = static_cast<std::size_t>(l.number);
			buffer = numberCodes(n < shown.numbers.size() ? shown.numbers[n] : 0);
		}
		const auto codes = codesOf(art.lines[l.entry], buffer);
		const std::int64_t x = l.right ? l.x - lettersWidth(art.font, codes) : l.x;
		writeLetters(out, art.font, codes, x, l.y, ink, shadow);
	};
	draw({static_cast<std::uint16_t>(kTitles + static_cast<std::uint16_t>(page.facility)), kTitleX, kTitleY});
	draw({static_cast<std::uint16_t>(kRulesTitles + std::min(page.rules, kLastRules)), kTitleRight, kTitleY, true});
	for (const Line &l : linesOf(page)) {
		draw(l);
	}
	return out;
}

Result<FrontierRecordPlay> FrontierRecordPlay::create(const fs::Tree &tree) {
	auto art = readFrontierArt(tree);
	if (!art) {
		return std::unexpected(art.error());
	}
	return FrontierRecordPlay(std::move(*art));
}

bool FrontierRecordPlay::step(Game &game, const input::Actions &pressed) {
	sounds_.clear();
	const auto &asked = game.scripts().frontierRecord;
	const std::optional<FrontierPage> page =
		asked ? frontierPage(asked->rules, asked->facility, asked->third) : std::nullopt;
	if (asked && !page) {
		game.closeFrontierRecord();  // a page the game leaves unexplained (O140)
	}
	if (!page || game.battle()) {
		page_.reset();
		return false;
	}
	if (!page_) {
		page_ = page;
		if (texture_) {
			leaving_.push_back(std::move(texture_));
		}
		return true;
	}
	if (input::has(pressed, input::Action::Confirm) || input::has(pressed, input::Action::Cancel)) {
		sounds_.push_back(kFrontierSound);
		game.closeFrontierRecord();
		page_.reset();
	}
	return true;
}

Result<std::span<const PlayDrawing::Overlay>> FrontierRecordPlay::overlays(render::Renderer &renderer,
																			const Game &game) {
	overlays_.clear();
	if (!page_) {
		return std::span<const PlayDrawing::Overlay>(overlays_);
	}
	if (!texture_) {
		auto made = renderer.makeTexture(frontierPicture(art_, *page_, frontierShown(*page_, game.frontier())),
										 {render::Filter::Nearest, true});
		if (!made) {
			return std::unexpected(Error{"the Battle Frontier's record: " + made.error().message});
		}
		texture_ = std::make_shared<const render::Texture>(std::move(*made));
	}
	overlays_.push_back({{0, 0}, {256, 192}, texture_.get()});
	return std::span<const PlayDrawing::Overlay>(overlays_);
}

void FrontierRecordPlay::pictureEnded() { gone_ = std::exchange(leaving_, {}); }

void FrontierRecordPlay::forget() {
	texture_.reset();
	leaving_.clear();
	gone_.clear();
	overlays_.clear();
}

}  // namespace pt::apps
