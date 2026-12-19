#include "apps/card_screen.h"

#include <algorithm>
#include <string>

#include "apps/menu_draw.h"
#include "apps/pointing.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

constexpr char kArchive[] = "graphic/trainer_case.narc";
constexpr std::size_t kColors = 0, kVersionColors = 10, kNoDexColors = 6;
constexpr std::size_t kBackTiles = 28, kFaceTiles = 27, kFigureTiles = 31;
constexpr std::size_t kBackdrop = 37, kFront = 35, kBack = 36, kBoy = 40, kGirl = 41;
constexpr std::size_t kWordsNeeded = 23, kMonths = 12;
constexpr std::uint16_t kDigit0 = 0x121, kSpace = 0x1DE, kNameEnd = 0xFFFF;
// Bank 616's words (trainer-card.md, Words).
constexpr std::size_t kColon = 11, kNoTime = 12, kMoney = 14, kTime = 15, kClockTime = 16, kDate = 17, kWins = 18,
					  kLosses = 19, kNoFame = 20, kDexCount = 21, kCount = 22;
// The card colour's rows in the 256 (trainer-card.md, Colours).
constexpr std::size_t kCardFrom = 16, kCardTo = 64, kTextFrom = 240;
constexpr std::uint16_t kInk = 0xF1, kShadow = 0xF2, kSignature = 1;
constexpr std::int32_t kNarrowEdge = 136, kWideEdge = 224, kColonX = 205, kWinsX = 112, kWinsEdge = 160, kLossesX = 176;
constexpr unsigned kSignatureX = 4, kSignatureY = 14, kSignatureColumns = 24, kSignatureRows = 8;
constexpr std::int32_t kScaleOne = 0x1000, kFlipTall = 0x1080, kCentreX = 128, kCentreY = 96;
constexpr std::size_t kCaseColors = 13, kCaseTiles = 29, kCaseScreen = 38, kLidTiles = 30, kLidScreen = 39;
constexpr std::size_t kSpriteTiles = 33, kSpriteColors = 14, kBadgeColors = 16, kCells = 44, kAnimations = 46;
// The sprites' sequences and places on the lower screen (trainer-card.md, Badge case).
constexpr std::size_t kShine = 8, kBrightShine = 9, kButton = 10, kBadgeLevels = 4;
constexpr std::array<std::array<std::int32_t, 2>, 8> kBadgeAt{{{24, 40}, {80, 40}, {136, 40}, {192, 40},
															   {24, 72}, {80, 72}, {136, 72}, {192, 72}}};
constexpr std::array<std::array<std::int32_t, 2>, 8> kShineAt{{{24, 40}, {80, 40}, {136, 40}, {192, 40},
															   {24, 96}, {80, 96}, {136, 96}, {192, 96}}};
constexpr std::array<std::int32_t, 2> kButtonAt{96, 136};

struct Window {
	std::int32_t x, y;  // in tiles
};
// Windows 0-10 (trainer-card.md, Windows): 0-6 on the front, 7-10 on the back.
constexpr std::array<Window, 11> kWindows{{{2, 4}, {2, 6}, {2, 9}, {2, 12}, {2, 15}, {2, 18}, {2, 20},
											{2, 2}, {2, 7}, {2, 9}, {2, 11}}};

template <class T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

Result<std::vector<formats::Message>> bank(const fs::Tree &tree, std::uint16_t n, std::size_t glyphs, std::size_t needed) {
	auto file = tree.member("msgdata/pl_msg.narc", n);
	auto out = file ? formats::readBank(*file, glyphs) : std::unexpected(Error{file.error().message});
	if (out && out->size() < needed) {
		return std::unexpected(Error{"bank " + std::to_string(n) + ": fewer than " + std::to_string(needed) + " messages"});
	}
	return out;
}

// A layer's colour indices, -1 where it is clear.
using Plane = std::vector<std::int16_t>;
constexpr std::size_t kWidth = 256, kHeight = 192;

void putIndex(Plane &plane, std::int64_t x, std::int64_t y, std::int16_t index) {
	if (x >= 0 && y >= 0 && x < static_cast<std::int64_t>(kWidth) && y < static_cast<std::int64_t>(kHeight)) {
		plane[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)] = index;
	}
}

void drawScreen(Plane &plane, const formats::g2d::Screen &screen, const formats::g2d::Tiles &tiles) {
	const unsigned columns = std::min<unsigned>(screen.width / 8, kWidth / 8);
	const unsigned rows = std::min<unsigned>(screen.height / 8, kHeight / 8);
	const unsigned row = tiles.bits == 4 ? 16 : 0;
	for (unsigned ty = 0; ty < rows; ++ty) {
		for (unsigned tx = 0; tx < columns; ++tx) {
			const formats::g2d::ScreenEntry &e = screen.at(tx, ty);
			if (e.tile >= tiles.count()) {
				continue;
			}
			for (unsigned y = 0; y < 8; ++y) {
				for (unsigned x = 0; x < 8; ++x) {
					const std::uint8_t v = tiles.pixel(e.tile, e.flipX ? 7 - x : x, e.flipY ? 7 - y : y);
					if (v != 0) {
						putIndex(plane, tx * 8 + x, ty * 8 + y, static_cast<std::int16_t>(e.palette * row + v));
					}
				}
			}
		}
	}
}

// Letters of font 0 in the text colours, from (x, y).
void writeIndexed(Plane &plane, const formats::Font &font, std::span<const std::uint16_t> codes, std::int64_t x,
				  std::int64_t y) {
	for (const std::uint16_t code : codes) {
		if (code < 1 || code > font.glyphs.size()) {
			continue;
		}
		const std::size_t g = code - 1u;
		for (int gy = 0; gy < formats::Font::cell; ++gy) {
			for (int gx = 0; gx < formats::Font::cell; ++gx) {
				const std::uint8_t v = font.glyphs[g][static_cast<std::size_t>(gy * formats::Font::cell + gx)];
				if (v == 1 || v == 2) {
					putIndex(plane, x + gx, y + gy, v == 1 ? kInk : kShadow);
				}
			}
		}
		x += g < font.widths.size() ? font.widths[g] : formats::Font::cell;
	}
}

std::vector<std::uint16_t> digits(std::uint32_t n, std::size_t width, std::uint16_t pad) {
	std::vector<std::uint16_t> out;
	do {
		out.insert(out.begin(), static_cast<std::uint16_t>(kDigit0 + n % 10));
		n /= 10;
	} while (n != 0);
	while (out.size() < width) {
		out.insert(out.begin(), pad);
	}
	return out;
}

using Buffers = std::array<std::vector<std::uint16_t>, 6>;

// A message's letters, its buffer commands (group 0x01) filled from `buffers`.
std::vector<std::uint16_t> filled(const formats::Message &message, const Buffers &buffers) {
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

class Words {
  public:
	Words(const CardArt &art, Plane &plane) : art_(art), plane_(plane) {}

	void at(std::size_t window, std::span<const std::uint16_t> codes, std::int64_t x, std::int64_t line = 0) {
		writeIndexed(plane_, art_.font, codes, kWindows[window].x * 8 + x, kWindows[window].y * 8 + line * 16);
	}
	void right(std::size_t window, std::span<const std::uint16_t> codes, std::int64_t edge, std::int64_t line = 0) {
		at(window, codes, edge - lettersWidth(art_.font, codes), line);
	}
	std::vector<std::uint16_t> word(std::size_t n, const Buffers &buffers = {}) const {
		return n < art_.words.size() ? filled(art_.words[n], buffers) : std::vector<std::uint16_t>{};
	}
	void label(std::size_t window) { at(window, word(window), 0); }
	// A date as entry 17 has it: the month's name, the day, and the year after "20".
	std::vector<std::uint16_t> date(const sim::card::Date &d) const {
		Buffers b;
		b[2] = digits(d.year, 2, kDigit0);
		if (d.month >= 1 && d.month <= kMonths) {
			b[3] = characters(art_.months[d.month - 1u]);
		}
		b[4] = digits(d.day, 2, kDigit0);
		return word(kDate, b);
	}

  private:
	const CardArt &art_;
	Plane &plane_;
};

void drawFront(const CardArt &art, const CardScreen &screen, Plane &text) {
	const sim::card::Card &c = screen.card;
	drawScreen(text, c.female ? art.girl : art.boy, art.figureTiles);
	Words w(art, text);
	for (std::size_t window = 0; window <= 6; ++window) {
		if (window != 3 || c.dex) {
			w.label(window);
		}
	}
	w.right(0, digits(c.id, 5, kDigit0), kNarrowEdge);
	std::vector<std::uint16_t> name;
	for (const std::uint16_t code : c.name) {
		if (code == kNameEnd) {
			break;
		}
		name.push_back(code);
	}
	w.right(1, name, kNarrowEdge);
	Buffers money;
	money[5] = digits(c.money, 0, kSpace);
	w.right(2, w.word(kMoney, money), kNarrowEdge);
	if (c.dex) {
		Buffers count;
		count[5] = digits(c.dexCount, 3, kSpace);
		w.right(3, w.word(kDexCount, count), kNarrowEdge);
	}
	w.right(4, digits(c.score, 9, kSpace), kNarrowEdge);
	Buffers time;
	time[0] = digits(c.hours, 3, kSpace);
	time[1] = digits(c.minutes, 2, kDigit0);
	w.right(5, w.word(c.liveClock ? kClockTime : kTime, time), kWideEdge);
	if (c.liveClock && screen.colon) {
		w.at(5, w.word(kColon), kColonX);
	}
	w.right(6, w.date(c.started), kWideEdge);
}

void drawBack(const CardArt &art, const CardScreen &screen, Plane &text) {
	const sim::card::Card &c = screen.card;
	Words w(art, text);
	for (std::size_t window = 7; window <= 10; ++window) {
		w.label(window);
	}
	Buffers time;
	if (c.fame.month != 0) {
		w.right(7, w.date(c.fame), kWideEdge);
		time[0] = digits(c.fameHour, 2, kSpace);
		time[1] = digits(c.fameMinute, 2, kDigit0);
	} else {
		w.right(7, w.word(kNoFame), kWideEdge);
		time[0] = time[1] = w.word(kNoTime);
	}
	w.right(7, w.word(kTime, time), kWideEdge, 1);
	Buffers linked, trades;
	linked[5] = digits(c.linked, 6, kSpace);
	trades[5] = digits(c.trades, 6, kSpace);
	w.right(8, w.word(kCount, linked), kWideEdge);
	w.at(9, w.word(kWins), kWinsX);
	w.right(9, digits(c.wins, 4, kSpace), kWinsEdge);
	w.at(9, w.word(kLosses), kLossesX);
	w.right(9, digits(c.losses, 4, kSpace), kWideEdge);
	w.right(10, w.word(kCount, trades), kWideEdge);
	for (unsigned t = 0; t < kSignatureColumns * kSignatureRows; ++t) {
		for (unsigned y = 0; y < 8; ++y) {
			const std::uint8_t row = c.signature[t * 8 + y];
			for (unsigned x = 0; x < 8; ++x) {
				if ((row >> x & 1) != 0) {
					putIndex(text, (kSignatureX + t % kSignatureColumns) * 8 + x, (kSignatureY + t / kSignatureColumns) * 8 + y,
							 kSignature);
				}
			}
		}
	}
}

}  // namespace

Result<CardArt> readCardArt(const fs::Tree &tree) {
	CardArt art;
	auto colors = member<formats::g2d::Palettes>(tree, kColors, formats::g2d::readPalettes);
	auto version = member<formats::g2d::Palettes>(tree, kVersionColors, formats::g2d::readPalettes);
	if (!colors || !version) {
		return std::unexpected(!colors ? colors.error() : version.error());
	}
	art.colors = std::move(colors->colors);
	art.versionColors = std::move(version->colors);
	for (std::size_t i = 0; i < art.cardColors.size(); ++i) {
		auto card = member<formats::g2d::Palettes>(tree, i, formats::g2d::readPalettes);
		if (!card) {
			return std::unexpected(card.error());
		}
		art.cardColors[i] = std::move(card->colors);
		if (art.cardColors[i].size() < 256) {
			return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(i) + ": fewer than 256 colours"});
		}
	}
	if (art.colors.size() < 256 || art.versionColors.size() < 16) {
		return std::unexpected(Error{std::string(kArchive) + ": too few colours for the card"});
	}
	auto backTiles = member<formats::g2d::Tiles>(tree, kBackTiles, formats::g2d::readTiles);
	auto faceTiles = member<formats::g2d::Tiles>(tree, kFaceTiles, formats::g2d::readTiles);
	auto figureTiles = member<formats::g2d::Tiles>(tree, kFigureTiles, formats::g2d::readTiles);
	if (!backTiles || !faceTiles || !figureTiles) {
		return std::unexpected(!backTiles ? backTiles.error() : !faceTiles ? faceTiles.error() : figureTiles.error());
	}
	art.backTiles = std::move(*backTiles);
	art.faceTiles = std::move(*faceTiles);
	art.figureTiles = std::move(*figureTiles);
	std::array<formats::g2d::Screen *, 5> screens{&art.backdrop, &art.front, &art.back, &art.boy, &art.girl};
	std::array<std::size_t, 5> numbers{kBackdrop, kFront, kBack, kBoy, kGirl};
	for (std::size_t i = 0; i < screens.size(); ++i) {
		auto s = member<formats::g2d::Screen>(tree, numbers[i], formats::g2d::readScreen);
		if (!s) {
			return std::unexpected(s.error());
		}
		*screens[i] = std::move(*s);
	}
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	if (!font) {
		return std::unexpected(Error{"the card's font: " + font.error().message});
	}
	art.font = std::move(*font);
	auto words = bank(tree, kCardWordsBank, art.font.glyphs.size(), kWordsNeeded);
	auto months = bank(tree, kMonthsBank, art.font.glyphs.size(), kMonths);
	if (!words || !months) {
		return std::unexpected(Error{"the card's words: " + (!words ? words.error() : months.error()).message});
	}
	art.words = std::move(*words);
	art.months = std::move(*months);
	auto caseColors = member<formats::g2d::Palettes>(tree, kCaseColors, formats::g2d::readPalettes);
	auto caseTiles = member<formats::g2d::Tiles>(tree, kCaseTiles, formats::g2d::readTiles);
	auto lidTiles = member<formats::g2d::Tiles>(tree, kLidTiles, formats::g2d::readTiles);
	auto spriteTiles = member<formats::g2d::Tiles>(tree, kSpriteTiles, formats::g2d::readTiles);
	auto caseScreen = member<formats::g2d::Screen>(tree, kCaseScreen, formats::g2d::readScreen);
	auto lidScreen = member<formats::g2d::Screen>(tree, kLidScreen, formats::g2d::readScreen);
	auto spriteColors = member<formats::g2d::Palettes>(tree, kSpriteColors, formats::g2d::readPalettes);
	auto cells = member<formats::g2d::Cells>(tree, kCells, formats::g2d::readCells);
	auto animations = member<formats::g2d::Animations>(tree, kAnimations, formats::g2d::readAnimations);
	if (!caseColors || !caseTiles || !lidTiles || !spriteTiles || !caseScreen || !lidScreen || !spriteColors || !cells ||
		!animations) {
		return std::unexpected(!caseColors ? caseColors.error() : !caseTiles ? caseTiles.error() : !lidTiles ? lidTiles.error()
							   : !spriteTiles ? spriteTiles.error() : !caseScreen ? caseScreen.error()
							   : !lidScreen ? lidScreen.error() : !spriteColors ? spriteColors.error()
							   : !cells ? cells.error() : animations.error());
	}
	if (caseColors->colors.size() < 256 || spriteColors->colors.size() < 16 * (kShine + 1) ||
		animations->sequences.size() <= kButton || cells->cells.size() < kBadgeAt.size()) {
		return std::unexpected(Error{std::string(kArchive) + ": too few colours, cells or animations for the badge case"});
	}
	art.caseColors = std::move(caseColors->colors);
	art.caseTiles = std::move(*caseTiles);
	art.lidTiles = std::move(*lidTiles);
	art.spriteTiles = std::move(*spriteTiles);
	art.caseScreen = std::move(*caseScreen);
	art.lidScreen = std::move(*lidScreen);
	art.spriteColors = std::move(*spriteColors);
	art.cells = std::move(*cells);
	art.animations = std::move(*animations);
	for (std::size_t i = 0; i < art.badgeColors.size(); ++i) {
		auto badge = member<formats::g2d::Palettes>(tree, kBadgeColors + i, formats::g2d::readPalettes);
		if (!badge || badge->colors.size() < 16 * kBadgeLevels) {
			return std::unexpected(badge ? Error{std::string(kArchive) + " member " + std::to_string(kBadgeColors + i) +
												 ": fewer than 4 rows of colours"}
										 : badge.error());
		}
		art.badgeColors[i] = std::move(badge->colors);
	}
	return art;
}

CardScreen openCardScreen(const sim::card::Card &card) {
	CardScreen screen{card};
	screen.clock = kCardClockStart;
	screen.frames = kCardShineStart;
	return screen;
}

std::int32_t cardFlipScale(std::uint8_t flip) {
	constexpr std::int32_t kTurned = 0x24;
	constexpr std::uint8_t kHold = 7;
	if (flip == 0 || flip > kCardFlipTicks) {
		return kScaleOne;
	}
	std::int32_t scale = kFlipTall;
	if (flip < kCardTurnTick) {
		for (std::uint8_t f = 1; f < flip; ++f) {
			scale -= 32 << (f - 1);
		}
		return scale;
	}
	scale = kTurned;
	for (std::uint8_t f = kCardTurnTick + kHold; f <= flip; ++f) {
		scale += 2048 >> (f - kCardTurnTick - kHold);
	}
	return std::min(scale, kScaleOne);
}

input::Actions pointedCard(const CardScreen &screen, input::Actions pressed, const input::Pointer &pointer) {
	using input::Action;
	using pointing::Spot;
	// The bands are our own; the button's spot holds the place a harness tap pressed it (trainer-card.md, The lid).
	constexpr int kBand = 24;
	constexpr Spot kFoot{0, pointing::kHeight - kBand, pointing::kWidth, kBand}, kTop{0, 0, pointing::kWidth, kBand};
	constexpr Spot kCardSpot{0, kBand, pointing::kWidth, pointing::kHeight - kBand};
	constexpr Spot kButtonSpot{kButtonAt[0], kButtonAt[1], 80, 48};
	if (!screen.showCase) {
		if (pointing::clickedIn(kFoot, pointer)) {
			return pointing::with(pressed, Action::Down);
		}
		if (pointing::clickedIn(kCardSpot, pointer)) {
			return pointing::with(pressed, Action::Confirm);
		}
		return pressed;
	}
	if (pointing::clickedIn(kTop, pointer)) {
		return pointing::with(pressed, Action::Up);
	}
	if (pointing::clickedIn(kButtonSpot, pointer)) {
		return pointing::with(pressed, Action::Confirm);
	}
	return pressed;
}

void stepCardScreen(CardScreen &screen, const input::Actions &pressed) {
	using input::Action;
	++screen.frames;
	const bool still = screen.flip == 0 && screen.lidMoving == 0;
	if (still && input::has(pressed, screen.showCase ? Action::Up : Action::Down)) {
		screen.showCase = !screen.showCase;
		screen.confirm = screen.tap = false;
	} else if (screen.showCase) {
		screen.tap = screen.tap || input::has(pressed, Action::Confirm);
	} else {
		screen.confirm = screen.confirm || input::has(pressed, Action::Confirm);
	}
	screen.cancel = screen.cancel || input::has(pressed, Action::Cancel);
	if (screen.lidMoving != 0) {
		++screen.lidClock;
		if (screen.lidClock >= kCardLidFirst && (screen.lidClock - kCardLidFirst) % 2 == 0) {
			screen.lid = static_cast<std::uint8_t>(screen.lid + screen.lidMoving);
			if (screen.lid == 0 || screen.lid == kCardLidSteps) {
				screen.lidMoving = 0;
			}
		}
	}
	screen.odd = !screen.odd;
	if (!screen.odd) {
		return;
	}
	screen.clock = static_cast<std::uint8_t>((screen.clock + 1) % kCardClockPeriod);
	screen.colon = screen.clock == kCardColonOn || (screen.colon && screen.clock != 0);
	if (screen.flip != 0) {
		if (++screen.flip == kCardTurnTick) {
			screen.back = !screen.back;
		}
		if (screen.flip > kCardFlipTicks) {
			screen.flip = 0;
		}
		screen.confirm = screen.cancel = screen.tap = false;
		return;
	}
	if (screen.lidMoving != 0) {
		screen.confirm = screen.cancel = screen.tap = false;
		return;
	}
	if (screen.tap) {
		screen.lidMoving = screen.lid == 0 ? 1 : -1;
		screen.lidClock = 0;
	} else if (screen.confirm) {
		screen.flip = 1;
	} else if (screen.cancel) {
		screen.closed = true;
	}
	screen.confirm = screen.cancel = screen.tap = false;
}

render::Picture cardPicture(const CardArt &art, const CardScreen &screen) {
	std::vector<std::uint16_t> colors = art.colors;
	const auto &card = art.cardColors[screen.card.dex ? std::min<std::size_t>(screen.card.stars, 5) : kNoDexColors];
	std::copy(card.begin() + kCardFrom, card.begin() + kCardTo, colors.begin() + kCardFrom);
	std::copy(card.begin() + kTextFrom, card.begin() + 256, colors.begin() + kTextFrom);
	std::copy_n(art.versionColors.begin(), 16, colors.begin());

	Plane backdrop(kWidth * kHeight, -1), face(kWidth * kHeight, -1), text(kWidth * kHeight, -1);
	drawScreen(backdrop, art.backdrop, art.backTiles);
	drawScreen(face, screen.back ? art.back : art.front, art.faceTiles);
	if (screen.back) {
		drawBack(art, screen, text);
	} else {
		drawFront(art, screen, text);
	}
	const std::int32_t wide = cardFlipScale(screen.flip), tall = screen.flip != 0 ? kFlipTall : kScaleOne;
	render::Picture out{{kWidth, kHeight}, std::vector<std::uint8_t>(kWidth * kHeight * 4)};
	for (std::size_t y = 0; y < kHeight; ++y) {
		for (std::size_t x = 0; x < kWidth; ++x) {
			std::int16_t index = backdrop[y * kWidth + x];
			if (wide > 0) {
				const std::int64_t sx = kCentreX + (static_cast<std::int64_t>(x) - kCentreX) * kScaleOne / wide;
				const std::int64_t sy = kCentreY + (static_cast<std::int64_t>(y) - kCentreY) * kScaleOne / tall;
				if (sx >= 0 && sy >= 0 && sx < static_cast<std::int64_t>(kWidth) && sy < static_cast<std::int64_t>(kHeight)) {
					const std::size_t at = static_cast<std::size_t>(sy) * kWidth + static_cast<std::size_t>(sx);
					index = text[at] >= 0 ? text[at] : face[at] >= 0 ? face[at] : index;
				}
			}
			putPixel15(out, static_cast<std::int64_t>(x), static_cast<std::int64_t>(y), colors[index >= 0 ? static_cast<std::size_t>(index) : 0]);
		}
	}
	return out;
}

std::int32_t cardLidScale(std::uint8_t step) {
	std::int32_t scale = kScaleOne;
	for (std::uint8_t k = 1; k <= std::min(step, kCardLidSteps); ++k) {
		scale -= k <= 5 ? 0x80 : k <= 10 ? 0x100 : 0x200;
	}
	return scale;
}

std::uint8_t badgeLevel(std::uint32_t polish) {
	return polish < 100 ? 0 : polish < 140 ? 1 : polish < 170 ? 2 : polish < 190 ? 3 : 4;
}

render::Picture badgeCasePicture(const CardArt &art, const CardScreen &screen) {
	std::vector<std::uint16_t> colors = art.caseColors;
	std::copy_n(art.versionColors.begin(), 16, colors.begin());
	Plane caseLayer(kWidth * kHeight, -1), lid(kWidth * kHeight, -1);
	drawScreen(caseLayer, art.caseScreen, art.caseTiles);
	drawScreen(lid, art.lidScreen, art.lidTiles);
	render::Picture out{{kWidth, kHeight}, std::vector<std::uint8_t>(kWidth * kHeight * 4)};
	for (std::size_t y = 0; y < kHeight; ++y) {
		for (std::size_t x = 0; x < kWidth; ++x) {
			const std::int16_t index = caseLayer[y * kWidth + x];
			putPixel15(out, static_cast<std::int64_t>(x), static_cast<std::int64_t>(y),
					   colors[index >= 0 ? static_cast<std::size_t>(index) : 0]);
		}
	}
	// The badges lie under the lid, which hides them while it is shut.
	formats::g2d::Palettes sprites = art.spriteColors;
	const auto cellOf = [&](std::size_t sequence) {
		const formats::g2d::Sequence &q = art.animations.sequences[sequence];
		if (q.frames.empty()) {
			return std::size_t{0};
		}
		std::uint32_t total = 0;
		for (const formats::g2d::Frame &f : q.frames) {
			total += std::max<std::uint32_t>(f.duration, 1);
		}
		std::uint32_t t = screen.frames % total;
		for (const formats::g2d::Frame &f : q.frames) {
			const std::uint32_t d = std::max<std::uint32_t>(f.duration, 1);
			if (t < d) {
				return std::size_t{f.element.cell};
			}
			t -= d;
		}
		return std::size_t{q.frames.back().element.cell};
	};
	for (std::size_t i = 0; i < kBadgeAt.size(); ++i) {
		if ((screen.card.badges[i] & 1) == 0) {
			continue;
		}
		const std::uint8_t level = badgeLevel(screen.card.badges[i] >> 1);
		const std::size_t row = level < kBadgeLevels ? kBadgeLevels - 1 - level : 0;
		std::copy_n(art.badgeColors[i].begin() + static_cast<std::ptrdiff_t>(16 * row), 16,
					sprites.colors.begin() + static_cast<std::ptrdiff_t>(16 * i));
		drawCellAt(out, art.cells, cellOf(i), art.spriteTiles, sprites, kBadgeAt[i][0], kBadgeAt[i][1]);
		if (level >= 3) {
			drawCellAt(out, art.cells, cellOf(level == 3 ? kShine : kBrightShine), art.spriteTiles, sprites,
					   kShineAt[i][0], kShineAt[i][1]);
		}
	}
	// The lid is squeezed about its top edge: the hardware's step down the lid per line, 8.8 fixed point.
	const std::int64_t step = std::int64_t{256} * kScaleOne / cardLidScale(screen.lid);
	for (std::size_t y = 0; y < kHeight; ++y) {
		const std::int64_t sy = static_cast<std::int64_t>(y) * step >> 8;
		if (sy >= static_cast<std::int64_t>(kHeight)) {
			break;
		}
		for (std::size_t x = 0; x < kWidth; ++x) {
			const std::int16_t index = lid[static_cast<std::size_t>(sy) * kWidth + x];
			if (index >= 0) {
				putPixel15(out, static_cast<std::int64_t>(x), static_cast<std::int64_t>(y), colors[static_cast<std::size_t>(index)]);
			}
		}
	}
	return out;
}

}  // namespace pt::apps
