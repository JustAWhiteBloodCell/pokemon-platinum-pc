#include "apps/credits_screen.h"

#include <algorithm>
#include <span>
#include <string>

#include "apps/menu_draw.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;
namespace g2d = formats::g2d;

// graphic/ending.narc's members (field-menus.md, The credits): the lower screen's backdrops (colours, tiles, screen)
// for scenes 0, 2 and 4; the pictures' screen and first tiles and colours, a girl's ten members on; the last scene's
// pictures; the text's colours.
constexpr const char *kArchive = "graphic/ending.narc";
constexpr std::array<std::array<std::size_t, 3>, 3> kBackdrops{{{18, 9, 3}, {19, 10, 4}, {20, 11, 5}}};
constexpr std::size_t kPictureScreen = 37, kPictureTiles = 38, kPictureColors = 48, kGirlPictures = 20;
constexpr std::size_t kFinalScreen = 86, kFinalTiles = 87, kFinalColors = 91, kGirlFinals = 8;
constexpr std::size_t kTextColors = 85, kStars = 17;
constexpr std::size_t kPictures = 10, kFinals = 4;
// Where scenes 1 and 3 move each picture: its layer's reference point (overlay 99's picture table).
constexpr std::array<std::array<std::int16_t, 2>, kPictures> kPictureAt{
	{{0, 0}, {-32, -48}, {-16, -30}, {-42, -2}, {-8, -20}, {-50, -16}, {-40, -34}, {-16, -1}, {-44, -15}, {-30, -30}}};
// Overlay 99's line table: an entry, its row along the scroll and whether it is centred, 6 bytes each.
constexpr rom::CodeTable kLineTable{99, 0x3F64};
constexpr std::size_t kLineBytes = 6, kLineRow = 2, kLineCentred = 4;
constexpr std::uint16_t kColorCommand = 0xFF00;

constexpr std::uint8_t kBlack = 16;  // fades and mixes count 16ths
// The credits run in passes of their main, one every kPassFrames frames from the frame kFirstPass, the second at
// kSecondPass (tools/harness/menu_credits.py; field-menus.md, The credits). Everything below counts passes.
constexpr std::uint32_t kFirstPass = 4, kSecondPass = 11, kPassFrames = 2;
// The text rises a row each pass: the scroll's row at the screen's top is the pass less kScrollBehind. The window
// hides it from row kTextRows.
constexpr std::int32_t kScrollBehind = 242, kTextRows = 168;
// Each scene's first pass: 0, 2 and 4 show a backdrop, 1 and 3 pictures, 5 the last pictures, 6 FIN.
constexpr std::uint32_t kScene1 = 1857, kScene2 = 4817, kScene3 = 6027, kScene4 = 6964, kScene5 = 8006, kScene6 = 8204;
// Fades of 16ths, each over its passes: a backdrop's in and out, a picture's in (the first of its scene faster) and out.
constexpr std::uint32_t kBackdropFade = 24, kFirstPictureFade = 24, kPictureFade = 31, kPictureLeaveFade = 30;
// Each picture's first pass, the pass its fade out starts and the next thing's first pass.
constexpr std::array<std::uint32_t, kPictures> kPictureFrom{kScene1, 2322, 2723, 3124, 3525,
															3926, 4327, kScene3, 6392, 6693};
constexpr std::array<std::uint32_t, kPictures> kPictureLeave{2260, 2661, 3062, 3463, 3864,
															 4265, 4666, 6329, 6630, 6931};
constexpr std::array<std::uint32_t, kPictures> kPictureUntil{2322, 2723, 3124, 3525, 3926,
															 4327, kScene2, 6392, 6693, kScene4};
// The backdrops of scenes 0, 2 and 4.
constexpr std::size_t kRisingBackdrop = 1, kStarsBackdrop = 2;
// The backdrops drift by these 4096ths of a pixel each pass: scenes 0 and 4 to the right, 2 up.
constexpr std::int32_t kDriftX = -0x40, kDriftY = 0x60, kDriftOne = 4096;
// Scene 5: each picture mixes into the next over kMixPasses from these; then the fade out.
constexpr std::array<std::uint32_t, kFinals - 1> kMixFrom{8036, 8081, 8126};
constexpr std::uint32_t kMixPasses = 16, kScene5Leave = 8172, kScene5LeaveFade = 31;
// Scene 4's backdrop: from pass kStarsFrom its row 1 steps through the star palettes, one every kStarPasses.
constexpr std::uint32_t kStarsFrom = 7620, kStarPasses = 4, kStarSteps = 8;
constexpr std::size_t kStarRow = 1, kRowLength = 16;
// FIN: its letters kFinSpacing apart, centred as if they were not; then its fade out from kFinLeave or a press, and
// kFinEnd passes from there the reset.
constexpr std::uint32_t kFinIn = 30, kFinLeave = 10082, kFinFade = 45, kFinEnd = 47;
// The skip (tools/harness/menu_credits_skip.py): the whole screen's black in each pass from the press on, then FIN.
constexpr std::array<std::uint8_t, 7> kSkipBlack{0, 2, 5, 7, 10, 13, kBlack};
constexpr std::int64_t kFinSpacing = 3;
constexpr std::int32_t kFinRow = 80;

std::uint32_t passOf(std::uint32_t frame) {
	return frame < kFirstPass ? 0 : frame < kSecondPass ? 1 : 2 + (frame - kSecondPass) / kPassFrames;
}

constexpr std::int32_t kWidth = 256, kHeight = 192, kTextX = 32;

template <typename T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(bytes.error());
	if (!out) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

// The fade from `from` 16ths to `to` over [start, start + frames).
std::uint8_t fade(std::uint32_t at, std::uint32_t start, std::uint32_t frames, std::uint8_t from, std::uint8_t to) {
	if (at < start) {
		return from;
	}
	if (at >= start + frames) {
		return to;
	}
	const auto step = static_cast<std::int32_t>((at - start) * kBlack / frames);
	return static_cast<std::uint8_t>(from < to ? from + step : from - step);
}

std::vector<std::pair<std::uint8_t, std::vector<std::uint16_t>>> runsOf(const formats::Message &message) {
	std::vector<std::pair<std::uint8_t, std::vector<std::uint16_t>>> out{{0, {}}};
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.back().second.push_back(t.code);
		} else if (t.kind == formats::Token::Kind::Command && t.code == kColorCommand && !t.params.empty()) {
			out.push_back({static_cast<std::uint8_t>(t.params[0]), {}});
		}
	}
	return out;
}

std::int32_t widthOf(const formats::Font &font, const CreditsLine &line) {
	std::int64_t w = 0;
	for (const auto &[color, codes] : line.runs) {
		w += lettersWidth(font, codes);
	}
	return static_cast<std::int32_t>(w);
}

// `level` 16ths of the way to black.
void darken(render::Picture &out, std::uint8_t level) {
	if (level == 0) {
		return;
	}
	for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
		for (std::size_t c = 0; c < 3; ++c) {
			const unsigned v = narrow8(out.rgba[i + c]);  // the console darkens 5-bit channels
			out.rgba[i + c] = widen5(v - v * level / kBlack);
		}
	}
}

// A 256-colour picture's pixels through the shared screen, the layer's (0, 0) at the screen's (-x, -y).
void drawPicture(render::Picture &out, const g2d::Screen &screen, const CreditsPicture &picture) {
	constexpr std::int32_t kTile = 8;
	for (std::int32_t sy = 0; sy < kHeight; ++sy) {
		for (std::int32_t sx = 0; sx < kWidth; ++sx) {
			const std::int32_t lx = sx + picture.x, ly = sy + picture.y;
			if (lx < 0 || ly < 0 || lx >= static_cast<std::int32_t>(screen.width) ||
				ly >= static_cast<std::int32_t>(screen.height)) {
				continue;
			}
			const g2d::ScreenEntry &e = screen.at(static_cast<unsigned>(lx / kTile), static_cast<unsigned>(ly / kTile));
			if (e.tile >= picture.tiles.count()) {
				continue;
			}
			const auto x = static_cast<unsigned>(lx % kTile), y = static_cast<unsigned>(ly % kTile);
			const std::uint8_t v = picture.tiles.pixel(e.tile, e.flipX ? kTile - 1 - x : x, e.flipY ? kTile - 1 - y : y);
			if (v != 0 && v < picture.colors.colors.size()) {
				putPixel15(out, sx, sy, picture.colors.colors[v]);
			}
		}
	}
}

// A backdrop's whole layer, with scene 4's star palette `stars` as its colour row 1.
render::Picture backdropLayer(const CreditsArt &art, std::size_t backdrop, std::uint8_t stars) {
	const CreditsBackdrop &back = art.backdrops[backdrop];
	std::vector<std::uint16_t> colors = back.colors.colors;
	const std::size_t from = std::size_t{stars} * kRowLength;
	if (backdrop == kStarsBackdrop && colors.size() >= (kStarRow + 1) * kRowLength &&
		art.stars.colors.size() >= from + kRowLength) {
		std::copy_n(art.stars.colors.begin() + static_cast<std::ptrdiff_t>(from), kRowLength,
					colors.begin() + static_cast<std::ptrdiff_t>(kStarRow * kRowLength));
	}
	render::Picture whole{{back.screen.width, back.screen.height},
						  std::vector<std::uint8_t>(std::size_t{back.screen.width} * back.screen.height * render::kRgbaBytes)};
	drawLayer(whole, back.screen, back.tiles, colors);
	// Clear pixels show the black beneath, so the layer is kept opaque and copied in runs.
	for (std::size_t i = render::kAlpha; i < whole.rgba.size(); i += render::kRgbaBytes) {
		whole.rgba[i] = render::kOpaque;
	}
	return whole;
}

// A backdrop's whole layer scrolled by `scroll`, wrapping around.
void drawBackdrop(render::Picture &out, const render::Picture &whole, std::array<std::int32_t, 2> scroll) {
	const auto w = static_cast<std::int32_t>(whole.extent.width), h = static_cast<std::int32_t>(whole.extent.height);
	if (w == 0 || h == 0) {
		return;
	}
	// Each row in runs up to the layer's right edge, where it wraps.
	for (std::int32_t sy = 0; sy < kHeight; ++sy) {
		const std::int32_t ly = ((sy + scroll[1]) % h + h) % h;
		for (std::int32_t sx = 0; sx < kWidth;) {
			const std::int32_t lx = ((sx + scroll[0]) % w + w) % w;
			const std::int32_t run = std::min(kWidth - sx, w - lx);
			const std::size_t from = (static_cast<std::size_t>(ly) * whole.extent.width + static_cast<std::size_t>(lx)) *
									 render::kRgbaBytes;
			const std::size_t to = (static_cast<std::size_t>(sy) * kWidth + static_cast<std::size_t>(sx)) * render::kRgbaBytes;
			std::copy_n(whole.rgba.begin() + static_cast<std::ptrdiff_t>(from), static_cast<std::size_t>(run) * render::kRgbaBytes,
						out.rgba.begin() + static_cast<std::ptrdiff_t>(to));
			sx += run;
		}
	}
}

}  // namespace

Result<CreditsArt> readCreditsArt(const fs::Tree &tree, bool girl, std::size_t glyphCount) {
	CreditsArt art;
	for (std::size_t n = 0; n < kBackdrops.size(); ++n) {
		auto colors = member<g2d::Palettes>(tree, kBackdrops[n][0], g2d::readPalettes);
		auto tiles = colors ? member<g2d::Tiles>(tree, kBackdrops[n][1], g2d::readTiles) : std::unexpected(colors.error());
		auto screen = tiles ? member<g2d::Screen>(tree, kBackdrops[n][2], g2d::readScreen) : std::unexpected(tiles.error());
		if (!screen) {
			return std::unexpected(screen.error());
		}
		art.backdrops[n] = {std::move(*tiles), std::move(*screen), std::move(*colors)};
	}
	auto pictureScreen = member<g2d::Screen>(tree, kPictureScreen, g2d::readScreen);
	auto finalScreen = pictureScreen ? member<g2d::Screen>(tree, kFinalScreen, g2d::readScreen)
									 : std::unexpected(pictureScreen.error());
	auto text = finalScreen ? member<g2d::Palettes>(tree, kTextColors, g2d::readPalettes)
							: std::unexpected(finalScreen.error());
	auto stars = text ? member<g2d::Palettes>(tree, kStars, g2d::readPalettes) : std::unexpected(text.error());
	if (!stars) {
		return std::unexpected(stars.error());
	}
	art.stars = std::move(*stars);
	art.pictureScreen = std::move(*pictureScreen);
	art.finalScreen = std::move(*finalScreen);
	art.text = std::move(*text);
	const auto picture = [&](std::size_t tiles, std::size_t colors, std::array<std::int16_t, 2> at) -> Result<CreditsPicture> {
		auto t = member<g2d::Tiles>(tree, tiles, g2d::readTiles);
		auto c = t ? member<g2d::Palettes>(tree, colors, g2d::readPalettes) : std::unexpected(t.error());
		if (!c) {
			return std::unexpected(c.error());
		}
		return CreditsPicture{std::move(*t), std::move(*c), at[0], at[1]};
	};
	const std::size_t girlPictures = girl ? kGirlPictures : 0, girlFinals = girl ? kGirlFinals : 0;
	for (std::size_t n = 0; n < kPictures; ++n) {
		auto p = picture(kPictureTiles + girlPictures + n, kPictureColors + girlPictures + n, kPictureAt[n]);
		if (!p) {
			return std::unexpected(p.error());
		}
		art.pictures.push_back(std::move(*p));
	}
	for (std::size_t n = 0; n < kFinals; ++n) {
		auto p = picture(kFinalTiles + girlFinals + n, kFinalColors + girlFinals + n, {0, 0});
		if (!p) {
			return std::unexpected(p.error());
		}
		art.finals.push_back(std::move(*p));
	}
	auto bankFile = tree.member("msgdata/pl_msg.narc", kCreditsBank);
	auto bank = bankFile ? formats::readBank(*bankFile, glyphCount) : std::unexpected(bankFile.error());
	if (!bank || bank->empty()) {
		return std::unexpected(Error{"the credits' bank " + std::to_string(kCreditsBank) + ": " +
									 (bank ? std::string("no entries") : bank.error().message)});
	}
	auto table = rom::codeAt(tree.image(), kLineTable, kLineBytes * bank->size());
	if (!table) {
		return std::unexpected(Error{"the credits' line table: " + table.error().message});
	}
	for (std::size_t n = 0; n + 1 < bank->size(); ++n) {
		const std::uint16_t entry = rom::le16(*table, n * kLineBytes);
		if (entry >= bank->size()) {
			return std::unexpected(Error{"the credits' line table: entry " + std::to_string(entry) + " past the bank"});
		}
		art.lines.push_back({runsOf((*bank)[entry]), static_cast<std::int16_t>(rom::le16(*table, n * kLineBytes + kLineRow)),
							 rom::le16(*table, n * kLineBytes + kLineCentred) != 0});
	}
	art.fin = characters(bank->back());
	return art;
}

void CreditsScreen::step(const input::Actions &pressed) {
	++frame_;
	const std::uint32_t pass = passOf(frame_);
	if (clearedBefore_ && !skip_ && pass < kScene6 && input::has(pressed, input::Action::Menu)) {
		skip_ = pass;
	}
	const bool shown = pass >= finFrom() + kFinIn;
	if (!leave_ && shown && (input::has(pressed, input::Action::Confirm) || input::has(pressed, input::Action::Menu))) {
		leave_ = pass;
	}
	if (!leave_ && pass >= kFinLeave) {
		leave_ = kFinLeave;
	}
}

bool CreditsScreen::ended() const { return leave_ && passOf(frame_) >= *leave_ + kFinEnd; }

std::uint32_t CreditsScreen::finFrom() const { return skip_ ? std::min(*skip_ + static_cast<std::uint32_t>(kSkipBlack.size()), kScene6) : kScene6; }

CreditsShot CreditsScreen::shot() const {
	const std::uint32_t at = passOf(frame_);
	CreditsShot shot;
	if (at < kScene5) {
		shot.textAt = static_cast<std::int32_t>(at) - kScrollBehind;
	}
	if (at >= finFrom()) {
		shot.textAt.reset();
		shot.fin = true;
		shot.allBlack = leave_ ? fade(at, *leave_, kFinFade, 0, kBlack) : fade(at, finFrom(), kFinIn, kBlack, 0);
		return shot;
	}
	shot.allBlack = skip_ ? kSkipBlack[at - *skip_] : 0;
	if (at >= kScene5) {
		std::size_t n = 0;
		while (n < kMixFrom.size() && at >= kMixFrom[n] + kMixPasses) {
			++n;
		}
		shot.final = n;
		if (n < kMixFrom.size() && at >= kMixFrom[n]) {
			shot.mix = static_cast<std::uint8_t>((at - kMixFrom[n]) * kBlack / kMixPasses);
		}
		shot.black = at >= kScene5Leave ? fade(at, kScene5Leave, kScene5LeaveFade, 0, kBlack)
										: fade(at, kScene5, kBackdropFade, kBlack, 0);
		return shot;
	}
	for (std::size_t n = 0; n < kPictures; ++n) {
		if (at >= kPictureFrom[n] && at < kPictureUntil[n]) {
			shot.picture = n;
			const bool first = kPictureFrom[n] == kScene1 || kPictureFrom[n] == kScene3;
			shot.black = at >= kPictureLeave[n]
							 ? fade(at, kPictureLeave[n], kPictureLeaveFade, 0, kBlack)
							 : fade(at, kPictureFrom[n], first ? kFirstPictureFade : kPictureFade, kBlack, 0);
			return shot;
		}
	}
	// The backdrop scenes 0, 2 and 4, each fading in after its first pass and out before the next scene's.
	const std::uint32_t start = at >= kScene4 ? kScene4 : at >= kScene2 ? kScene2 : 0;
	const std::uint32_t end = at >= kScene4 ? kScene5 : at >= kScene2 ? kScene3 : kScene1;
	shot.backdrop = at >= kScene4 ? kStarsBackdrop : at >= kScene2 ? kRisingBackdrop : 0;
	const auto drift = static_cast<std::int32_t>(at - start);
	if (at >= kStarsFrom) {
		shot.stars = static_cast<std::uint8_t>(std::min((at - kStarsFrom) / kStarPasses, kStarSteps - 1));
	}
	if (shot.backdrop == kRisingBackdrop) {
		shot.scroll[1] = drift * kDriftY / kDriftOne;
	} else {
		shot.scroll[0] = drift * kDriftX / kDriftOne;
	}
	shot.black = at + kBackdropFade + 1 >= end ? fade(at, end - kBackdropFade - 1, kBackdropFade, 0, kBlack)
											   : fade(at, start + 1, kBackdropFade, kBlack, 0);
	return shot;
}

const render::Picture &CreditsLayers::of(const CreditsArt &art, std::size_t backdrop, std::uint8_t stars) {
	// Only scene 4's backdrop changes with the stars.
	const std::uint8_t key = backdrop == kStarsBackdrop ? stars : 0;
	auto found = drawn_.find({backdrop, key});
	if (found == drawn_.end()) {
		found = drawn_.emplace(std::pair{backdrop, key}, backdropLayer(art, backdrop, key)).first;
	}
	return found->second;
}

render::Picture creditsPicture(const CreditsArt &art, const formats::Font &font, const CreditsShot &shot,
							   CreditsLayers *layers) {
	render::Picture out = blackScreen();
	const auto &text = art.text.colors;
	const auto ink = [&](std::uint8_t color, std::uint8_t which) {
		const std::size_t c = 2u * color + which;
		return c < text.size() ? text[c] : std::uint16_t{0};
	};
	if (shot.fin) {
		std::int64_t x = (kWidth - lettersWidth(font, art.fin)) / 2;
		for (const std::uint16_t letter : art.fin) {
			x = writeLetters(out, font, std::span(&letter, 1), x, kFinRow, ink(0, 1), ink(0, 2)) + kFinSpacing;
		}
		darken(out, shot.allBlack);
		return out;
	}
	if (shot.backdrop && *shot.backdrop < art.backdrops.size()) {
		if (layers != nullptr) {
			drawBackdrop(out, layers->of(art, *shot.backdrop, shot.stars), shot.scroll);
		} else {
			drawBackdrop(out, backdropLayer(art, *shot.backdrop, shot.stars), shot.scroll);
		}
	} else if (shot.picture && *shot.picture < art.pictures.size()) {
		drawPicture(out, art.pictureScreen, art.pictures[*shot.picture]);
	} else if (shot.final && *shot.final < art.finals.size()) {
		drawPicture(out, art.finalScreen, art.finals[*shot.final]);
		if (shot.mix != 0 && *shot.final + 1 < art.finals.size()) {
			render::Picture next = blackScreen();
			drawPicture(next, art.finalScreen, art.finals[*shot.final + 1]);
			// The console mixes 5-bit channels and drops the remainder.
			for (std::size_t i = 0; i < out.rgba.size(); ++i) {
				const unsigned mixed = narrow8(out.rgba[i]) * (kBlack - shot.mix) + narrow8(next.rgba[i]) * shot.mix;
				out.rgba[i] = widen5(mixed / kBlack);
			}
		}
	}
	darken(out, shot.black);
	if (!shot.textAt) {
		darken(out, shot.allBlack);
		return out;
	}
	render::Picture letters{{kWidth, kHeight}, std::vector<std::uint8_t>(std::size_t{kWidth} * kHeight * render::kRgbaBytes)};
	for (const CreditsLine &line : art.lines) {
		const std::int32_t row = line.y - *shot.textAt;
		if (row <= -formats::Font::cell || row >= kTextRows) {
			continue;
		}
		std::int64_t x = line.centred ? (kWidth - widthOf(font, line)) / 2 : kTextX;
		for (const auto &[color, codes] : line.runs) {
			x = writeLetters(letters, font, codes, x, row, ink(color, 1), ink(color, 2));
		}
	}
	pasteOpaque(out, letters.rgba, kWidth, kTextRows, 0, 0);  // the rows above the window
	darken(out, shot.allBlack);
	return out;
}

}  // namespace pt::apps
