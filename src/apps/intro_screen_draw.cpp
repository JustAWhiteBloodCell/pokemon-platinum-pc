#include "apps/intro_screen.h"

#include <algorithm>
#include <string>
#include <utility>

#include "apps/intro_screen_parts.h"
#include "apps/menu_draw.h"
#include "assets/battle_art.h"

namespace pt::apps {

using namespace intro_parts;

namespace {

using rom::Error;

void putLayer(render::Picture &out, const formats::g2d::Screen &screen, const formats::g2d::Tiles &tiles,
			  std::span<const std::uint16_t> colors, std::int32_t dx, std::uint8_t row) {
	const unsigned columns = screen.width / kTileSize, rows = std::min(screen.height / kTileSize, kScreenHeight / kTileSize);
	for (unsigned ty = 0; ty < rows; ++ty) {
		for (unsigned tx = 0; tx < columns; ++tx) {
			const formats::g2d::ScreenEntry &e = screen.at(tx, ty);
			if (e.tile >= tiles.count()) {
				continue;
			}
			for (unsigned y = 0; y < kTileSize; ++y) {
				for (unsigned x = 0; x < kTileSize; ++x) {
					const std::uint8_t v = tiles.pixel(e.tile, e.flipX ? kTileSize - 1 - x : x, e.flipY ? kTileSize - 1 - y : y);
					const std::size_t c = std::size_t{row} * kRowColors + v;
					if (v != 0 && c < colors.size()) {
						putPixel15(out, std::int64_t{tx} * kTileSize + x + dx, std::int64_t{ty} * kTileSize + y, colors[c]);
					}
				}
			}
		}
	}
}

// A menu of rows in the menu window at the screen's top left (intro.md, Menus).
render::Picture menuOf(const IntroArt &art, std::span<const std::vector<std::uint16_t>> rows, std::uint8_t cursor,
					   std::uint32_t columns) {
	render::Picture out = menuWindow(art.menu, columns, static_cast<std::uint32_t>(2 * rows.size()));
	for (std::size_t r = 0; r < rows.size(); ++r) {
		writeLetters(out, art.font, rows[r], kRowText, kRowTop + kRowHeight * static_cast<std::int64_t>(r), art.menu.windowColors[1],
					 art.menu.windowColors[2]);
	}
	const std::uint16_t arrow = kMenuCursor;
	writeLetters(out, art.font, std::span(&arrow, 1), kRowLeft, kRowTop + kRowHeight * std::int64_t{cursor}, art.menu.windowColors[1],
				 art.menu.windowColors[2]);
	return out;
}

// A menu's look: its words from `firstWord`, its rows and width, its window's x, and whether the figure stands beside
// it (intro.md, Menus).
struct MenuLook {
	std::uint16_t firstWord = 0;
	std::uint8_t rows = 0;
	std::uint32_t columns = 0;
	std::int32_t x = 0;
	bool beside = false;
};

static_assert(intro_parts::kNoWord == kYesWord + 1);  // not apps::kNoWord (phrase_view.h)

constexpr MenuLook kNoMenu{};

// By TalkOp::Kind; the gender choice and the steps without a menu draw none.
constexpr std::array<MenuLook, 10> kMenus{
	kNoMenu,
	kNoMenu,
	MenuLook{kInfoRows, kInfoMenuRows, kInfoColumns, kInfoMenuX, true},
	kNoMenu,
	kNoMenu,
	kNoMenu,
	MenuLook{kYesWord, kYesNoRows, kYesNoColumns, kMenuX, false},
	kNoMenu,
	MenuLook{kRivalRows, kRivalMenuRows, kListColumns, kMenuX, true},
	kNoMenu,
};

static_assert(kMenus.size() == static_cast<std::size_t>(K::Done) + 1);

const MenuLook &openMenu(const IntroTalk &t) {
	return t.menuOpen && t.at < kOps.size() ? kMenus[static_cast<std::size_t>(kOps[t.at].kind)] : kNoMenu;
}

// The figures' art by Figure; Both stands the boy and the girl apart.
constexpr std::array<std::optional<FigureArt>, 6> kFigureArts{std::nullopt, kRowanArt, kBoyArt, kGirlArt, kRivalArt,
															   std::nullopt};

// Each colour channel of the picture through `change`, on 5-bit values.
template <class Change>
void eachChannel(render::Picture &out, Change change) {
	for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
		for (std::size_t c = 0; c < render::kColorChannels; ++c) {
			out.rgba[i + c] = widen5(change(narrow8(out.rgba[i + c])));
		}
	}
}

// The figures as the talk shows them, over the background.
class FigureLayer {
public:
	FigureLayer(const IntroArt &art, render::Picture &out) : art_(art), out_(out), colors_(art.colors) {}

	// A figure at `shown` sixteenths over what is under it (intro.md, Figure changes).
	void stand(std::size_t f, std::int32_t dx, std::uint8_t shown, const formats::g2d::Tiles *tiles = nullptr) {
		if (shown == 0) {
			return;
		}
		std::copy(art_.figureColors[f].begin(), art_.figureColors[f].end(),
				  colors_.begin() + static_cast<std::ptrdiff_t>(kRowColors * kFigureRow[f]));
		render::Picture layer{{kScreenWidth, kScreenHeight},
							  std::vector<std::uint8_t>(std::size_t{kScreenWidth} * kScreenHeight * render::kRgbaBytes, 0)};
		putLayer(layer, art_.figureScreen, tiles ? *tiles : art_.figures[f], colors_, dx, kFigureRow[f]);
		for (std::size_t i = 0; i < out_.rgba.size(); i += render::kRgbaBytes) {
			if (layer.rgba[i + render::kAlpha] == 0) {
				continue;
			}
			for (std::size_t c = 0; c < render::kColorChannels; ++c) {
				const unsigned five = std::min(unsigned{kChannelMask},
											   (narrow8(layer.rgba[i + c]) * shown + narrow8(out_.rgba[i + c]) * (kBlendFull - shown)) /
												   kBlendFull);
				out_.rgba[i + c] = widen5(five);
			}
		}
	}

	// `figure` at `shown`; with Both, the girl at `second`.
	void draw(Figure figure, std::int32_t dx, std::uint8_t shown, std::uint8_t second) {
		if (figure == Figure::Both) {
			stand(kBoyArt, kBothShift, shown);
			stand(kGirlArt, -kBothShift, second);
		} else if (const auto f = kFigureArts[static_cast<std::size_t>(figure)]) {
			stand(*f, dx, shown);
		}
	}

private:
	const IntroArt &art_;
	render::Picture &out_;
	std::vector<std::uint16_t> colors_;
};

// The figures for the step; returns whether the message box has gone.
bool drawFigures(render::Picture &out, const IntroArt &art, const IntroTalk &t) {
	FigureLayer figures(art, out);
	const std::int32_t dx = openMenu(t).beside ? kBesideMenu : 0;
	if (t.change) {
		const Op &op = kOps[t.at];
		const std::int32_t at = t.change->frames - t.change->start;
		figures.draw(t.change->from, dx, static_cast<std::uint8_t>(kBlendFull - changeLevel(at, kChangeOut)), kBlendFull);
		figures.draw(t.figure, dx, changeLevel(at, kChangeIn + op.before), changeLevel(at, kChangeSecond + op.before));
		// Before the end, the box goes as the old figure has faded (intro.md, Figure changes).
		return t.at + 1u < kOps.size() && kOps[t.at + 1u].kind == K::Done && at >= kChangeOut + kBoxAfterFade;
	}
	if (t.closing && *t.closing >= kShrinkSteps[0]) {
		const auto step = static_cast<std::size_t>(std::ranges::count_if(kShrinkSteps, [&](std::uint16_t s) { return *t.closing >= s; }) - 1);
		const bool girl = t.figure == Figure::Girl;
		figures.stand(girl ? kGirlArt : kBoyArt, 0, kBlendFull, girl ? &art.girlShrink[step] : &art.boyShrink[step]);
		return true;
	}
	figures.draw(t.figure, dx, kBlendFull, kBlendFull);
	return t.closing.has_value();
}

// The ball's Pokémon, tinted and at `shown` sixteenths over the picture.
void drawBallPokemon(render::Picture &out, const formats::Image &p, const BallPose &pose, unsigned shown) {
	for (std::uint32_t y = 0; pose.shown && y < p.height; ++y) {
		for (std::uint32_t x = 0; x < p.width; ++x) {
			const std::size_t from = (std::size_t{y} * p.width + x) * render::kRgbaBytes;
			const std::int64_t tx = std::int64_t{pose.x} - kBallPictureLeft + x, ty = std::int64_t{pose.y} - kBallPictureTop + y;
			if (p.rgba[from + render::kAlpha] == 0 || tx < 0 || ty < 0 || tx >= out.extent.width || ty >= out.extent.height) {
				continue;
			}
			const std::size_t to =
				(static_cast<std::size_t>(ty) * out.extent.width + static_cast<std::size_t>(tx)) * render::kRgbaBytes;
			for (std::size_t c = 0; c < render::kColorChannels; ++c) {
				const unsigned five = narrow8(p.rgba[from + c]);
				const unsigned tinted = (five * (kBlendFull - pose.tint) + kBallPink[c] * pose.tint) / kBlendFull;
				const unsigned mixed =
					std::min(unsigned{kChannelMask}, (tinted * shown + narrow8(out.rgba[to + c]) * (kBlendFull - shown)) / kBlendFull);
				out.rgba[to + c] = widen5(mixed);
			}
		}
	}
}

// The ball's flash on the layers under its Pokémon, then the Pokémon.
void drawBall(render::Picture &out, const IntroArt &art, const IntroTalk &t) {
	const BallPose pose = ballPose(*t.ball);
	if (pose.white > 0) {
		// The DS's brightness up.
		eachChannel(out, [&](unsigned five) { return five + (kChannelMask - five) * pose.white / kBlendFull; });
	}
	const unsigned shown = t.leaving ? kBlendFull - changeLevel(*t.leaving - kAfterLine, kChangeOut) : kBlendFull;
	drawBallPokemon(out, art.ballPokemon, pose, shown);
}

void drawMenu(render::Picture &out, const IntroArt &art, const IntroTalk &t) {
	const MenuLook &menu = openMenu(t);
	if (menu.rows == 0) {
		return;
	}
	std::vector<std::vector<std::uint16_t>> rows;
	for (std::uint16_t r = 0; r < menu.rows; ++r) {
		rows.push_back(wordOf(art, static_cast<std::uint16_t>(menu.firstWord + r)));
	}
	pasteOpaque(out, menuOf(art, rows, t.cursor, menu.columns), menu.x, kMenuY);
}

}  // namespace

rom::Result<IntroArt> readIntroArt(const fs::Tree &tree) {
	IntroArt art;
	const auto member = [&](std::uint16_t n) { return tree.member(kIntroArchive, n); };
	auto tiles = member(kBackgroundTiles);
	auto backTiles = tiles ? formats::g2d::readTiles(*tiles) : std::unexpected(formats::g2d::Error{tiles.error().message});
	auto screenFile = member(kBackgroundScreen);
	auto back = screenFile ? formats::g2d::readScreen(*screenFile) : std::unexpected(formats::g2d::Error{screenFile.error().message});
	auto figureFile = member(kFigureScreen);
	auto figure = figureFile ? formats::g2d::readScreen(*figureFile) : std::unexpected(formats::g2d::Error{figureFile.error().message});
	auto colorFile = member(kBackgroundColors);
	auto colors = colorFile ? formats::g2d::readPalettes(*colorFile) : std::unexpected(formats::g2d::Error{colorFile.error().message});
	if (!backTiles || !back || !figure || !colors) {
		return std::unexpected(Error{std::string(kIntroArchive) + ": " +
									 (!backTiles ? backTiles.error().message : !back ? back.error().message
									  : !figure ? figure.error().message : colors.error().message)});
	}
	art.backgroundTiles = std::move(*backTiles);
	art.background = std::move(*back);
	art.figureScreen = std::move(*figure);
	art.colors = std::move(colors->colors);
	art.colors.resize(kBackgroundRows * kRowColors);
	for (std::size_t f = 0; f < kFigureMembers.size(); ++f) {
		auto t = member(kFigureMembers[f][0]);
		auto ft = t ? formats::g2d::readTiles(*t) : std::unexpected(formats::g2d::Error{t.error().message});
		auto p = member(kFigureMembers[f][1]);
		auto fp = p ? formats::g2d::readPalettes(*p) : std::unexpected(formats::g2d::Error{p.error().message});
		if (!ft || !fp || fp->colors.size() < kRowColors) {
			return std::unexpected(Error{std::string(kIntroArchive) + ": a figure: " +
										 (!ft ? ft.error().message : fp ? std::string("too few colours") : fp.error().message)});
		}
		art.figures[f] = std::move(*ft);
		std::copy_n(fp->colors.begin(), kRowColors, art.figureColors[f].begin());
	}
	for (std::uint16_t k = 0; k < art.boyShrink.size(); ++k) {
		for (auto [first, steps] : {std::pair{kBoyShrink, &art.boyShrink}, std::pair{kGirlShrink, &art.girlShrink}}) {
			auto t = member(static_cast<std::uint16_t>(first + k));
			auto st = t ? formats::g2d::readTiles(*t) : std::unexpected(formats::g2d::Error{t.error().message});
			if (!st) {
				return std::unexpected(Error{std::string(kIntroArchive) + ": the shrink: " + st.error().message});
			}
			(*steps)[k] = std::move(*st);
		}
	}
	auto pokemon = assets::pokemonSprite(tree, {kBallSpecies});
	if (!pokemon) {
		return std::unexpected(Error{"the ball's Pokémon: " + pokemon.error().message});
	}
	art.ballPokemon = std::move(pokemon->picture);
	auto fontFile = tree.member(kFontArchive, kMessageFont);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	auto bankFile = tree.member(kBankArchive, kTalkBank);
	auto talk = font && bankFile ? formats::readBank(*bankFile, font->glyphs.size())
								 : std::unexpected(Error{!font ? font.error().message : bankFile.error().message});
	if (!talk || talk->size() < kRivalRows + kRivalMenuRows) {
		return std::unexpected(Error{"bank " + std::to_string(kTalkBank) + ": " +
									 (talk ? std::string("too few entries") : talk.error().message)});
	}
	auto box = readMessageArt(tree);
	auto menu = readMenuArt(tree);
	auto naming = readNamingArt(tree);
	if (!box || !menu || !naming) {
		return std::unexpected(!box ? box.error() : !menu ? menu.error() : naming.error());
	}
	art.font = std::move(*font);
	art.talk = std::move(*talk);
	art.box = std::move(*box);
	art.menu = std::move(*menu);
	art.naming = std::move(*naming);
	return art;
}

render::Picture talkPicture(const IntroArt &art, const IntroTalk &t) {
	if (t.naming) {
		return namingPicture(art.naming, t.namingScreen, *t.naming ? art.naming.rivalPrompt : art.naming.playerPrompt);
	}
	render::Picture out = blackScreen();
	if (t.lit) {
		putLayer(out, art.background, art.backgroundTiles, art.colors, 0, 0);
	}
	bool boxGone = drawFigures(out, art, t);
	if (t.ball) {
		// The box empties after the ball's press, and as its Pokémon leaves.
		boxGone |= (*t.ball >= kBallBox && *t.ball < kBallSettled) || (t.leaving && *t.leaving > kAfterLine);
	}
	if (t.line && *t.line < art.talk.size() && !t.fading && !boxGone) {
		pasteOpaque(out, messagePicture(art.talk[*t.line], t.page, art.font, art.box, buffersOf(t), {}, t.letters), 0, kBoxTop);
	}
	if (t.ball) {
		drawBall(out, art, t);
	}
	if (const std::uint8_t level = talkBrightness(t); level < kBlendFull) {
		// The DS's master brightness toward black.
		eachChannel(out, [&](unsigned five) { return five - five * (kBlendFull - level) / kBlendFull; });
	}
	drawMenu(out, art, t);
	return out;
}

}  // namespace pt::apps
