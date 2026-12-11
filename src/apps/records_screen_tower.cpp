#include "apps/records_screen_tower.h"

#include <algorithm>
#include <string>
#include <utility>

namespace pt::apps {

using rom::Error;
using rom::Result;

namespace {

constexpr const char *kTowerArchive = "graphic/btower.narc";
constexpr std::size_t kTowerColors = 4, kTowerTiles = 5, kTowerScreen = 6;
constexpr std::size_t kRoomKinds = 2, kRoomsShown = 2, kFrontierStep = 2;
// The colour row the letters are in: colour command p picks its colours 2p + 1 and 2p + 2.
constexpr std::size_t kLetterRow = 1;
// The title is in graphic/pl_font.narc's member 6 colours: 15 its letters, 2 their shadow.
constexpr std::size_t kTitleColorsMember = 6, kTitleInk = 15, kTitleShadow = 2;
// The title by room kind, the rooms' two-line names (bank 22): single 3, multi 4, double 6, link 7.
constexpr std::array<std::uint16_t, kRoomKinds> kTitles{0, 1};
constexpr std::array<std::array<std::uint16_t, kRoomsShown>, kRoomKinds> kRoomNames{{{3, 6}, {4, 7}}};
// Where the letters go (records-screen.md, The Battle Tower's record): the title centred on x 128; each room's name at
// x 8, the last and best streaks' labels at x 84, the streak's words at x 152 with the number ending at x 240.
constexpr std::int64_t kTitleCentre = 128, kTitleY = 16, kNameX = 8, kLabelX = 84, kStreakX = 152, kStreakRight = 240;
constexpr std::array<std::int64_t, kRoomsShown> kRoomY{72, 139};
constexpr std::int64_t kRecordBelow = 24, kNameLine = 16;
constexpr std::uint16_t kDigitZero = 0x121;

std::vector<std::uint16_t> numberCodes(std::uint32_t n) {
	std::vector<std::uint16_t> out;
	do {
		out.insert(out.begin(), static_cast<std::uint16_t>(kDigitZero + n % 10));
		n /= 10;
	} while (n != 0);
	return out;
}

// A message's lines, each cut into runs of one colour command's colours (0 for the letters' own), buffer 0 filled.
struct Run {
	std::uint8_t color = 0;
	std::vector<std::uint16_t> codes;
	bool value = false;  // holds buffer 0
};
std::vector<std::vector<Run>> runs(const formats::Message &message, const std::vector<std::uint16_t> &buffer0 = {}) {
	constexpr std::uint16_t kColorCommand = 0xFF00, kOwnColor = 255, kBufferGroup = 0x01;
	std::vector<std::vector<Run>> out{{Run{}}};
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.back().back().codes.push_back(t.code);
		} else if (t.kind == formats::Token::Kind::Layout) {
			out.push_back({Run{out.back().back().color, {}}});
		} else if (t.kind == formats::Token::Kind::Command && t.code >> 8 == kBufferGroup && !t.params.empty() &&
				   t.params[0] == 0) {
			out.back().back().codes.insert(out.back().back().codes.end(), buffer0.begin(), buffer0.end());
			out.back().back().value = true;
		} else if (t.kind == formats::Token::Kind::Command && t.code == kColorCommand && !t.params.empty()) {
			out.back().push_back(Run{static_cast<std::uint8_t>(t.params[0] == kOwnColor ? 0 : t.params[0]), {}});
		}
	}
	return out;
}

std::int64_t runsWidth(const formats::Font &font, const std::vector<Run> &line) {
	std::int64_t w = 0;
	for (const Run &r : line) {
		w += lettersWidth(font, r.codes);
	}
	return w;
}

// A message's lines from (x, y), kNameLine apart, each run in the letter row's colours; the run with buffer 0 ends
// at `right`.
void write(render::Picture &out, const TowerArt &art, const formats::Message &message, std::int64_t x, std::int64_t y,
		   const std::vector<std::uint16_t> &buffer0 = {}, std::int64_t right = 0) {
	for (const std::vector<Run> &line : runs(message, buffer0)) {
		std::int64_t at = x;
		for (const Run &r : line) {
			if (r.value) {
				at = right - lettersWidth(art.font, r.codes);
			}
			const std::size_t ink = kLetterRow * kRowColors + 2u * r.color + 1u;
			if (ink + 1 < art.colors.size()) {
				writeLetters(out, art.font, r.codes, at, y, art.colors[ink], art.colors[ink + 1]);
			}
			at += lettersWidth(art.font, r.codes);
		}
		y += kNameLine;
	}
}

template <typename T>
Result<T> towerMember(const fs::Tree &tree, std::size_t n, Result<T> (*read)(std::span<const std::uint8_t>)) {
	auto bytes = tree.member(kTowerArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(
			Error{std::string(kTowerArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

}  // namespace

TowerStreaks towerStreaks(const TowerPage &page, std::span<const std::uint16_t> frontier) {
	TowerStreaks out;
	for (std::size_t i = 0; i < kRoomsShown; ++i) {
		const std::size_t room = std::size_t{page.rooms % kRoomKinds} * kRoomsShown + i;
		const std::size_t best = room * kFrontierStep;
		out.best[i] = best < frontier.size() ? frontier[best] : 0;
		out.previous[i] = best + 1 < frontier.size() ? frontier[best + 1] : 0;
	}
	return out;
}

Result<TowerArt> readTowerArt(const fs::Tree &tree) {
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	auto file = font ? tree.member("msgdata/pl_msg.narc", kTowerBank) : std::unexpected(font.error());
	auto lines = file ? formats::readBank(*file, font->glyphs.size()) : std::unexpected(Error{file.error().message});
	if (lines && lines->size() <= kTowerStreak) {
		lines = std::unexpected(Error{"bank 22 is short"});
	}
	auto colors = lines ? towerMember<formats::g2d::Palettes>(tree, kTowerColors, formats::g2d::readPalettes)
						: std::unexpected(lines.error());
	if (colors && colors->colors.size() < (kLetterRow + 1) * kRowColors) {
		colors = std::unexpected(Error{std::string(kTowerArchive) + ": too few colours"});
	}
	auto tiles = colors ? towerMember<formats::g2d::Tiles>(tree, kTowerTiles, formats::g2d::readTiles)
						: std::unexpected(colors.error());
	auto single = tiles ? towerMember<formats::g2d::Screen>(tree, kTowerScreen, formats::g2d::readScreen)
						: std::unexpected(tiles.error());
	auto titleFile = single ? tree.member("graphic/pl_font.narc", kTitleColorsMember) : std::unexpected(single.error());
	auto titleColors = titleFile ? formats::g2d::readPalettes(*titleFile) : std::unexpected(titleFile.error());
	if (titleColors && titleColors->colors.size() <= kTitleInk) {
		titleColors = std::unexpected(Error{"graphic/pl_font.narc member 6: too few colours"});
	}
	if (!titleColors) {
		return std::unexpected(Error{"the Battle Tower's record: " + titleColors.error().message});
	}
	return TowerArt{std::move(*font),
					std::move(*lines),
					std::move(*tiles),
					std::move(colors->colors),
					std::move(titleColors->colors),
					std::move(*single)};
}

render::Picture towerPicture(const TowerArt &art, const TowerPage &page, const TowerStreaks &streaks) {
	render::Picture out{{256, 192}, std::vector<std::uint8_t>(std::size_t{256} * 192 * render::kRgbaBytes, 0)};
	const std::size_t kind = page.rooms % kRoomKinds;
	for (std::int64_t y = 0; y < 192; ++y) {
		for (std::int64_t x = 0; x < 256; ++x) {
			putPixel15(out, x, y, art.colors[0]);  // the backdrop
		}
	}
	drawLayer(out, art.screen, art.tiles, art.colors);
	const formats::Message &title = art.lines[kTitles[kind]];
	std::int64_t titleWidth = 0;
	for (const std::vector<Run> &line : runs(title)) {
		titleWidth = std::max(titleWidth, runsWidth(art.font, line));
	}
	for (const std::vector<Run> &line : runs(title)) {
		std::int64_t x = (2 * kTitleCentre - titleWidth) / 2;  // an odd width a pixel left
		for (const Run &r : line) {
			writeLetters(out, art.font, r.codes, x, kTitleY, art.titleColors[kTitleInk], art.titleColors[kTitleShadow]);
			x += lettersWidth(art.font, r.codes);
		}
	}
	for (std::size_t i = 0; i < kRoomsShown; ++i) {
		const std::int64_t y = kRoomY[i];
		write(out, art, art.lines[kRoomNames[kind][i]], kNameX, y);
		write(out, art, art.lines[kTowerPrevious], kLabelX, y);
		write(out, art, art.lines[kTowerRecord], kLabelX, y + kRecordBelow);
		write(out, art, art.lines[kTowerStreak], kStreakX, y, numberCodes(streaks.previous[i]), kStreakRight);
		write(out, art, art.lines[kTowerStreak], kStreakX, y + kRecordBelow, numberCodes(streaks.best[i]),
			  kStreakRight);
	}
	return out;
}

Result<TowerRecordPlay> TowerRecordPlay::create(const fs::Tree &tree) {
	auto art = readTowerArt(tree);
	if (!art) {
		return std::unexpected(art.error());
	}
	return TowerRecordPlay(std::move(*art));
}

bool TowerRecordPlay::step(Game &game, const input::Actions &pressed) {
	sounds_.clear();
	const auto &asked = game.scripts().towerRecord;
	if (!asked || asked->a != 0 || game.battle()) {
		page_.reset();
		return false;
	}
	if (!page_) {
		page_ = TowerPage{asked->b};
		if (texture_) {
			leaving_.push_back(std::move(texture_));
		}
		return true;
	}
	if (input::has(pressed, input::Action::Confirm) || input::has(pressed, input::Action::Cancel)) {
		sounds_.push_back(kTowerSound);
		game.closeTowerRecord();
		page_.reset();
	}
	return true;
}

Result<std::span<const PlayDrawing::Overlay>> TowerRecordPlay::overlays(render::Renderer &renderer, const Game &game) {
	overlays_.clear();
	if (!page_) {
		return std::span<const PlayDrawing::Overlay>(overlays_);
	}
	if (!texture_) {
		auto made = renderer.makeTexture(towerPicture(art_, *page_, towerStreaks(*page_, game.frontier())),
										 {render::Filter::Nearest, true});
		if (!made) {
			return std::unexpected(Error{"the Battle Tower's record: " + made.error().message});
		}
		texture_ = std::make_shared<const render::Texture>(std::move(*made));
	}
	overlays_.push_back({{0, 0}, {256, 192}, texture_.get()});
	return std::span<const PlayDrawing::Overlay>(overlays_);
}

void TowerRecordPlay::pictureEnded() { gone_ = std::exchange(leaving_, {}); }

void TowerRecordPlay::forget() {
	texture_.reset();
	leaving_.clear();
	gone_.clear();
	overlays_.clear();
}

}  // namespace pt::apps
