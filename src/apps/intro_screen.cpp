#include "apps/intro_screen.h"

#include <algorithm>
#include <string>
#include <utility>

#include "apps/menu_draw.h"
#include "assets/battle_art.h"

namespace pt::apps {

namespace {

using rom::Error;
using Op = TalkOp;
using K = TalkOp::Kind;

// demo/intro/intro.narc's members (intro.md, Pictures).
constexpr std::uint16_t kBackgroundTiles = 0, kBackgroundScreen = 4, kBackgroundColors = 3, kFigureScreen = 23;
constexpr std::array<std::array<std::uint16_t, 2>, 4> kFigureMembers{{{19, 20}, {9, 13}, {14, 18}, {21, 22}}};
// The palette rows the figures' colours go to: the girl's beside the boy's while both stand.
constexpr std::array<std::uint8_t, 4> kFigureRow{7, 7, 8, 7};
// The ball's Pokémon (intro.md, The ball): where its picture's coloured part starts, the pink it is tinted toward,
// and the frames of its fall, its two hops and its tint's first step.
constexpr std::int32_t kBallPictureLeft = 23, kBallPictureTop = 16;
constexpr std::array<std::uint8_t, 3> kBallPink{28, 17, 26};
constexpr std::int32_t kFallFrom = 52, kHopFrom = 88, kSecondHop = 108, kHopsEnd = 128, kTintStep = 6;
// The closing's shrink, its largest step first.
constexpr std::uint16_t kBoyShrink = 42, kGirlShrink = 46;
// While both stand, each is moved from the centre by this many pixels, and one figure stands this far right of the
// centre while a list menu is open (intro.md, Pictures).
constexpr std::int32_t kBothShift = 48, kBesideMenu = 48;
// The menus' window: its picture's top left, and a list menu's width in tiles (intro.md, Menus).
constexpr std::int32_t kMenuX = 8, kInfoMenuX = 0, kMenuY = 16;
constexpr std::uint32_t kListColumns = 14, kInfoColumns = 16;
// A row's words from the window's left, past its cursor.
constexpr std::int64_t kRowText = 8 + 12;

// The lines after an info menu row: control info, adventure info (intro.md, Talk).
constexpr std::array<std::uint16_t, 3> kControlLines{6, 7, 8};
constexpr std::array<std::uint16_t, 1> kAdventureLines{9};
constexpr std::uint16_t kInfoRows = 31, kYesWord = 34, kNoWord = 35, kRivalRows = 36;

constexpr std::array kOps{
	Op{K::Say, 0},
	Op{K::Show, 0, Figure::Rowan},
	Op{K::Say, 1},
	Op{K::InfoMenu},
	Op{K::Say, 16},
	Op{K::Say, 17},
	Op{K::Ball},
	Op{K::Say, 19},
	Op{K::Leave},
	Op{K::Say, 20},
	Op{K::Show, 0, Figure::Both, false, 0, false, 0, kBothLater},  // 10
	Op{K::Say, 21},
	Op{K::Gender},
	Op{K::Say, 22, Figure::None, true},
	Op{K::YesNo, 0, Figure::None, false, 10},
	Op{K::Say, 24},
	Op{K::NamePlayer},
	Op{K::Say, 25, Figure::None, true},
	Op{K::YesNo, 0, Figure::None, false, 10, true},
	Op{K::Show, 0, Figure::Rowan},
	Op{K::Say, 27},
	Op{K::Show, 0, Figure::Rival},
	Op{K::Say, 28},  // 22
	Op{K::RivalMenu},
	Op{K::Say, 29},
	Op{K::YesNo, 0, Figure::None, false, 22},
	Op{K::Show, 0, Figure::Rowan, false, 0, false, 0, 63},
	Op{K::Say, 30},
	Op{K::Show, 0, Figure::Boy, true, 0, false, 62, 59},
	Op{K::Done},
};

constexpr std::uint16_t kLastLine = 30;  // its last press fades the music (intro.md, Sound)

bool pressedOf(input::Actions pressed, input::Action a) { return input::has(pressed, a); }

std::vector<std::uint16_t> wordOf(const IntroArt &art, std::uint16_t entry) {
	return entry < art.talk.size() ? characters(art.talk[entry]) : std::vector<std::uint16_t>{};
}

// A page starts printing: its first letter comes kLetterFrames - 1 frames later.
void beginPage(IntroTalk &t, std::uint16_t page) {
	t.page = page;
	t.letters = 0;
	t.tick = 1;
}

MessageBuffers buffersOf(const IntroTalk &t) {
	MessageBuffers buffers;
	buffers[0] = t.player;
	buffers[1] = t.rival;
	return buffers;
}

std::vector<bool> pageBreaks(const IntroTalk &t, const IntroArt &art) {
	return t.line && *t.line < art.talk.size() ? lineBreaksOf(art.talk[*t.line], t.page, buffersOf(t)) : std::vector<bool>{};
}

std::size_t pageLetters(const IntroTalk &t, const IntroArt &art) { return pageBreaks(t, art).size(); }

// The next step: starts a Show's figure change (Rowan's first coming at once), and the line of a Say.
void enter(IntroTalk &t, std::uint8_t at) {
	const bool fromMenu = t.menuOpen;
	t.at = at;
	t.cursor = 0;
	t.menuOpen = false;
	while (t.at < kOps.size() && kOps[t.at].kind == K::Show) {
		const Op &op = kOps[t.at];
		const Figure to = op.byGender && t.girl ? Figure::Girl : op.figure;
		if (t.lit) {
			t.change = IntroTalk::Change{t.figure, 0, fromMenu ? kAfterMenu : kAfterLine};
			t.figure = to;
			if (fromMenu) {
				t.line.reset();  // the menu's box goes with the menu
			}
			return;
		}
		t.figure = to;
		t.fading = 0;
		t.lit = true;
		++t.at;
	}
	if (t.at >= kOps.size()) {
		t.done = true;
		return;
	}
	const Op &op = kOps[t.at];
	switch (op.kind) {
	case K::Say:
		t.line = static_cast<std::uint16_t>(op.entry + (op.byGender && t.girl ? 1 : 0));
		beginPage(t, 0);
		break;
	case K::InfoMenu:
	case K::YesNo:
	case K::RivalMenu:
	case K::Gender:
		t.menuOpen = true;
		break;
	case K::NamePlayer:
		t.naming = false;
		t.namingScreen = {};
		break;
	case K::Done:
		t.done = true;
		break;
	case K::Leave:
		t.leaving = 0;
		break;
	case K::Ball:
	case K::Show:
		break;
	}
}

void next(IntroTalk &t) { enter(t, static_cast<std::uint8_t>(t.at + 1)); }

void moveCursor(IntroTalk &t, input::Actions pressed, std::uint8_t rows) {
	if (pressedOf(pressed, input::Action::Up)) {
		t.cursor = static_cast<std::uint8_t>((t.cursor + rows - 1) % rows);
		t.sounds.push_back(kSelectSound);
	} else if (pressedOf(pressed, input::Action::Down)) {
		t.cursor = static_cast<std::uint8_t>((t.cursor + 1) % rows);
		t.sounds.push_back(kSelectSound);
	}
}

// A press that ends a page: its sound, and the music's start after line 0 or its fade after line 30.
void pagePressed(IntroTalk &t, bool last) {
	t.sounds.push_back(kSelectSound);
	if (last && t.line == 0) {
		t.musicIn = kMusicAfter;
	} else if (last && t.line == kLastLine) {
		t.fadeIn = kFadeAfter;
	}
}

// One frame of the music's waits.
void countMusic(IntroTalk &t) {
	for (auto [wait, flag] : {std::pair{&t.musicIn, &t.musicStarts}, std::pair{&t.fadeIn, &t.musicFades}}) {
		if (*wait && --**wait == 0) {
			wait->reset();
			*flag = true;
		}
	}
}

void putLayer(render::Picture &out, const formats::g2d::Screen &screen, const formats::g2d::Tiles &tiles,
			  std::span<const std::uint16_t> colors, std::int32_t dx, std::uint8_t row) {
	const unsigned columns = screen.width / 8, rows = std::min<unsigned>(screen.height / 8, 24);
	for (unsigned ty = 0; ty < rows; ++ty) {
		for (unsigned tx = 0; tx < columns; ++tx) {
			const formats::g2d::ScreenEntry &e = screen.at(tx, ty);
			if (e.tile >= tiles.count()) {
				continue;
			}
			for (unsigned y = 0; y < 8; ++y) {
				for (unsigned x = 0; x < 8; ++x) {
					const std::uint8_t v = tiles.pixel(e.tile, e.flipX ? 7 - x : x, e.flipY ? 7 - y : y);
					const std::size_t c = std::size_t{row} * 16 + v;
					if (v != 0 && c < colors.size()) {
						putPixel15(out, std::int64_t{tx} * 8 + x + dx, std::int64_t{ty} * 8 + y, colors[c]);
					}
				}
			}
		}
	}
}

void paste(render::Picture &out, const render::Picture &in, std::int64_t x0, std::int64_t y0) {
	for (std::uint32_t y = 0; y < in.extent.height; ++y) {
		for (std::uint32_t x = 0; x < in.extent.width; ++x) {
			const std::size_t from = (std::size_t{y} * in.extent.width + x) * 4;
			const std::int64_t tx = x0 + x, ty = y0 + y;
			if (in.rgba[from + 3] == 0 || tx < 0 || ty < 0 || tx >= out.extent.width || ty >= out.extent.height) {
				continue;
			}
			const std::size_t to = (static_cast<std::size_t>(ty) * out.extent.width + static_cast<std::size_t>(tx)) * 4;
			std::copy_n(in.rgba.begin() + static_cast<std::ptrdiff_t>(from), 4, out.rgba.begin() + static_cast<std::ptrdiff_t>(to));
		}
	}
}

// A menu of rows in the menu window at the screen's top left (intro.md, Menus).
render::Picture menuOf(const IntroArt &art, std::span<const std::vector<std::uint16_t>> rows, std::uint8_t cursor,
					   std::uint32_t columns) {
	render::Picture out = menuWindow(art.menu, columns, static_cast<std::uint32_t>(2 * rows.size()));
	for (std::size_t r = 0; r < rows.size(); ++r) {
		writeLetters(out, art.font, rows[r], kRowText, 8 + 16 * static_cast<std::int64_t>(r), art.menu.windowColors[1],
					 art.menu.windowColors[2]);
	}
	const std::uint16_t arrow = kMenuCursor;
	writeLetters(out, art.font, std::span(&arrow, 1), 8, 8 + 16 * std::int64_t{cursor}, art.menu.windowColors[1],
				 art.menu.windowColors[2]);
	return out;
}

}  // namespace

std::span<const TalkOp> talkOps() { return kOps; }

IntroTalk startTalk() {
	IntroTalk t;
	enter(t, 0);
	t.letters = 1;  // the first line's first letter shows with the box
	t.tick = 0;
	return t;
}

bool talkBusy(const IntroTalk &t, const IntroArt &art) {
	return !t.done && !t.naming &&
		   (t.fading || t.change || t.closing || t.leaving || (t.ball && *t.ball < kBallSettled) ||
			t.letters < pageLetters(t, art));
}

BallPose ballPose(std::uint16_t frames) {
	const std::int32_t f = frames;
	BallPose pose;
	// The flashes whiten every layer but the Pokémon's: two frames full, then up in 4 steps, then down in 16.
	if (f == 28 || f == 29 || (f >= 38 && f <= 41)) {
		pose.white = 16;
	} else if (f >= 32 && f <= 37) {
		pose.white = static_cast<std::uint8_t>(4 * ((f - 32) / 2 + 1));
	} else if (f >= 42 && f < 72) {
		pose.white = static_cast<std::uint8_t>(16 - (f - 40) / 2);
	}
	if (f < kFallFrom) {
		return pose;
	}
	pose.shown = true;
	pose.tint = static_cast<std::uint8_t>(std::max(1, 13 - (f - kFallFrom) / kTintStep));
	const auto hop = [](std::int32_t k) { return 27 * k - 3 * k * k; };
	if (f < kHopFrom) {
		// Thrown up from below and falling back, a tick every 2 frames.
		const std::int32_t t = (f - kFallFrom) / 2, v = 81 * t - 104 - 9 * t * t / 2;
		pose.x = 104 - std::min(t, 16);
		pose.y = t >= 17 ? 88 : 88 - (v >> 1);
	} else if (f < kSecondHop) {
		const std::int32_t k = (f - kHopFrom) / 2;
		pose.x = 88 + 2 * std::min(k + 1, 9);
		pose.y = 88 - hop(k);
	} else if (f < kHopsEnd) {
		const std::int32_t k = (f - kSecondHop) / 2;
		pose.x = 106 - 4 * std::min(k + 1, 9);
		pose.y = 88 - hop(k);
	} else {
		pose.x = 70;
		pose.y = 88;
	}
	return pose;
}

std::uint8_t changeLevel(std::int32_t at, std::int32_t from) {
	return at < from ? std::uint8_t{0} : static_cast<std::uint8_t>(std::min(16, (at - from) / 2 + 1));
}

std::uint8_t talkBrightness(const IntroTalk &t) {
	if (t.closing) {
		if (*t.closing < kCloseDark) {
			return 16;
		}
		const std::size_t k = std::min<std::size_t>(static_cast<std::size_t>(*t.closing - kCloseDark) / 2, kCloseLevels.size() - 1);
		return static_cast<std::uint8_t>(16 - kCloseLevels[k]);
	}
	if (!t.fading) {
		return 16;
	}
	return *t.fading < kFadeDelay ? 0 : static_cast<std::uint8_t>(std::min(16, (*t.fading - kFadeDelay) / kFadeStep));
}

void stepTalk(IntroTalk &t, input::Actions pressed, const IntroArt &art, input::Actions held) {
	using input::Action;
	t.sounds.clear();
	t.musicStarts = t.musicFades = false;
	t.cry.reset();
	if (t.done) {
		return;
	}
	countMusic(t);
	const bool holding = pressedOf(held, Action::Confirm), heldBefore = std::exchange(t.held, holding);
	if (t.fading) {
		if (++*t.fading >= kFadeFrames) {
			t.fading.reset();
		}
		return;
	}
	if (t.change) {
		const Op &op = kOps[t.at];
		const std::int32_t at = ++t.change->frames - t.change->start;
		const std::int32_t end = kChangeLine + op.before + op.after;
		const bool line = t.at + 1u < kOps.size() && kOps[t.at + 1u].kind == K::Say;
		// A line's first letter shows 3 frames after its page begins (beginPage).
		if (at >= (line ? end - 3 : end)) {
			t.change.reset();
			if (t.at + 1u < kOps.size() && kOps[t.at + 1u].kind == K::Done) {
				t.closing = 0;
			} else {
				enter(t, static_cast<std::uint8_t>(t.at + 1));
			}
		}
		return;
	}
	if (t.ball && *t.ball < kBallSettled) {
		++*t.ball;
		if (*t.ball == kBallSoundFrame) {
			t.sounds.push_back(kBallSound);
		} else if (*t.ball == kBallCryFrame) {
			t.cry = kBallSpecies;
		}
		if (*t.ball == kBallSettled) {
			enter(t, static_cast<std::uint8_t>(t.at + 1));
		}
		return;
	}
	if (t.leaving) {
		if (++*t.leaving >= kAfterLine + kLeaveLine - 3) {
			t.leaving.reset();
			t.ball.reset();
			enter(t, static_cast<std::uint8_t>(t.at + 1));
		}
		return;
	}
	if (t.closing) {
		if (++*t.closing >= kCloseEnd) {
			t.closing.reset();
			enter(t, static_cast<std::uint8_t>(t.at + 1));
		}
		return;
	}
	if (talkBusy(t, art)) {
		// Printing: presses wait for the page; a hold of two frames or more prints a letter each frame.
		if (++t.tick >= kLetterFrames || (holding && heldBefore)) {
			// After a line break, as after a new page, the next letter comes a frame sooner.
			const std::vector<bool> breaks = pageBreaks(t, art);
			t.tick = t.letters < breaks.size() && breaks[t.letters] ? 1 : 0;
			++t.letters;
		}
		return;
	}
	if (t.naming) {
		stepNaming(t.namingScreen, pressed, art.naming.keys);
		if (t.namingScreen.done) {
			(*t.naming ? t.rival : t.player) = t.namingScreen.name;
			t.naming.reset();
			next(t);
		}
		return;
	}
	const bool confirm = pressedOf(pressed, Action::Confirm), cancel = pressedOf(pressed, Action::Cancel);
	if (!t.pages.empty()) {
		// An info branch's lines, then the menu again.
		if (confirm) {
			const std::uint16_t pages = t.line && *t.line < art.talk.size() ? pagesOf(art.talk[*t.line]) : 1;
			pagePressed(t, false);
			if (t.page + 1 < pages) {
				beginPage(t, static_cast<std::uint16_t>(t.page + 1));
			} else {
				t.pages.erase(t.pages.begin());
				if (t.pages.empty()) {
					t.line = 1;
					t.page = static_cast<std::uint16_t>(pagesOf(art.talk[1]) - 1);
					t.letters = pageLetters(t, art);
					t.menuOpen = true;
				} else {
					t.line = t.pages.front();
					beginPage(t, 0);
				}
			}
		}
		return;
	}
	const Op &op = kOps[t.at];
	switch (op.kind) {
	case K::Say:
		if (confirm) {
			const std::uint16_t pages = t.line && *t.line < art.talk.size() ? pagesOf(art.talk[*t.line]) : 1;
			pagePressed(t, t.page + 1 >= pages);
			if (t.page + 1 < pages) {
				beginPage(t, static_cast<std::uint16_t>(t.page + 1));
			} else {
				next(t);  // the box keeps the last page, whole, under a menu
			}
		}
		break;
	case K::InfoMenu:
		moveCursor(t, pressed, 3);
		if (confirm) {
			t.sounds.push_back(kSelectSound);
			t.menuOpen = false;
			if (t.cursor == 2) {
				next(t);
			} else {
				const std::span<const std::uint16_t> lines = t.cursor == 0 ? std::span<const std::uint16_t>(kControlLines)
																		   : std::span<const std::uint16_t>(kAdventureLines);
				t.pages.assign(lines.begin(), lines.end());
				t.line = t.pages.front();
				beginPage(t, 0);
			}
		}
		break;
	case K::Ball:
		if (confirm) {
			t.ball = 0;
		}
		break;
	case K::Gender:
		if (pressedOf(pressed, Action::Left) || pressedOf(pressed, Action::Right)) {
			t.girl = !t.girl;
			t.sounds.push_back(kSelectSound);
		}
		if (confirm) {
			t.figure = t.girl ? Figure::Girl : Figure::Boy;
			next(t);
		}
		break;
	case K::YesNo:
		moveCursor(t, pressed, 2);
		if (confirm || cancel) {
			t.sounds.push_back(kSelectSound);
			if (confirm && t.cursor == 0) {
				next(t);
			} else {
				if (op.clearName) {
					t.player.clear();
				}
				enter(t, op.back);
			}
		}
		break;
	case K::RivalMenu:
		moveCursor(t, pressed, 5);
		if (confirm) {
			t.sounds.push_back(kSelectSound);
			if (t.cursor == 0) {
				t.menuOpen = false;
				t.naming = true;
				t.namingScreen = {};
			} else {
				t.rival = wordOf(art, static_cast<std::uint16_t>(kRivalRows + t.cursor));
				next(t);
			}
		}
		break;
	case K::NamePlayer:
	case K::Show:
	case K::Leave:
	case K::Done:
		break;
	}
}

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
	art.colors.resize(16 * 16);
	for (std::size_t f = 0; f < kFigureMembers.size(); ++f) {
		auto t = member(kFigureMembers[f][0]);
		auto ft = t ? formats::g2d::readTiles(*t) : std::unexpected(formats::g2d::Error{t.error().message});
		auto p = member(kFigureMembers[f][1]);
		auto fp = p ? formats::g2d::readPalettes(*p) : std::unexpected(formats::g2d::Error{p.error().message});
		if (!ft || !fp || fp->colors.size() < 16) {
			return std::unexpected(Error{std::string(kIntroArchive) + ": a figure: " +
										 (!ft ? ft.error().message : fp ? std::string("too few colours") : fp.error().message)});
		}
		art.figures[f] = std::move(*ft);
		std::copy_n(fp->colors.begin(), 16, art.figureColors[f].begin());
	}
	for (std::uint16_t k = 0; k < 4; ++k) {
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
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	auto bankFile = tree.member("msgdata/pl_msg.narc", kTalkBank);
	auto talk = font && bankFile ? formats::readBank(*bankFile, font->glyphs.size())
								 : std::unexpected(Error{!font ? font.error().message : bankFile.error().message});
	if (!talk || talk->size() <= kRivalRows + 4) {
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
		return namingPicture(art.naming, t.namingScreen, *t.naming);
	}
	render::Picture out{{256, 192}, std::vector<std::uint8_t>(std::size_t{256} * 192 * 4, 0)};
	for (std::size_t i = 3; i < out.rgba.size(); i += 4) {
		out.rgba[i] = 255;
	}
	std::vector<std::uint16_t> colors = art.colors;
	if (t.lit) {
		putLayer(out, art.background, art.backgroundTiles, colors, 0, 0);
	}
	// A figure at `shown` sixteenths over what is under it (intro.md, Figure changes).
	const auto stand = [&](std::size_t f, std::int32_t dx, std::uint8_t shown, const formats::g2d::Tiles *tiles = nullptr) {
		if (shown == 0) {
			return;
		}
		std::copy(art.figureColors[f].begin(), art.figureColors[f].end(), colors.begin() + 16 * kFigureRow[f]);
		render::Picture layer{{256, 192}, std::vector<std::uint8_t>(std::size_t{256} * 192 * 4, 0)};
		putLayer(layer, art.figureScreen, tiles ? *tiles : art.figures[f], colors, dx, kFigureRow[f]);
		for (std::size_t i = 0; i < out.rgba.size(); i += 4) {
			if (layer.rgba[i + 3] == 0) {
				continue;
			}
			for (std::size_t c = 0; c < 3; ++c) {
				const unsigned five = std::min(31u, (layer.rgba[i + c] / 8u * shown + out.rgba[i + c] / 8u * (16u - shown)) / 16u);
				out.rgba[i + c] = static_cast<std::uint8_t>(five << 3 | five >> 2);
			}
		}
	};
	const bool list = t.menuOpen && t.at < kOps.size() && (kOps[t.at].kind == K::InfoMenu || kOps[t.at].kind == K::RivalMenu);
	const std::int32_t dx = list ? kBesideMenu : 0;
	const auto draw = [&](Figure figure, std::uint8_t shown, std::uint8_t second) {
		switch (figure) {
		case Figure::Rowan: stand(0, dx, shown); break;
		case Figure::Boy: stand(1, dx, shown); break;
		case Figure::Girl: stand(2, dx, shown); break;
		case Figure::Rival: stand(3, dx, shown); break;
		case Figure::Both:
			stand(1, kBothShift, shown);
			stand(2, -kBothShift, second);
			break;
		case Figure::None: break;
		}
	};
	bool boxGone = false;
	if (t.change) {
		const Op &op = kOps[t.at];
		const std::int32_t at = t.change->frames - t.change->start;
		draw(t.change->from, static_cast<std::uint8_t>(16 - changeLevel(at, kChangeOut)), 16);
		draw(t.figure, changeLevel(at, kChangeIn + op.before), changeLevel(at, kChangeSecond + op.before));
		// Before the end, the box goes as the old figure has faded (intro.md, Figure changes).
		boxGone = t.at + 1u < kOps.size() && kOps[t.at + 1u].kind == K::Done && at >= kChangeOut + 34;
	} else if (t.closing && *t.closing >= kShrinkSteps[0]) {
		const auto step = static_cast<std::size_t>(std::ranges::count_if(kShrinkSteps, [&](std::uint16_t s) { return *t.closing >= s; }) - 1);
		const bool girl = t.figure == Figure::Girl;
		stand(girl ? 2 : 1, 0, 16, girl ? &art.girlShrink[step] : &art.boyShrink[step]);
		boxGone = true;
	} else {
		draw(t.figure, 16, 16);
		boxGone = t.closing.has_value();
	}
	if (t.ball) {
		// The box empties after the ball's press, and as its Pokémon leaves.
		boxGone |= (*t.ball >= kBallBox && *t.ball < kBallSettled) || (t.leaving && *t.leaving > kAfterLine);
	}
	if (t.line && *t.line < art.talk.size() && !t.fading && !boxGone) {
		paste(out, messagePicture(art.talk[*t.line], t.page, art.font, art.box, buffersOf(t), {}, t.letters), 0, 144);
	}
	if (t.ball) {
		const BallPose pose = ballPose(*t.ball);
		if (pose.white > 0) {
			// The DS's brightness up on the layers under the Pokémon.
			for (std::size_t i = 0; i < out.rgba.size(); i += 4) {
				for (std::size_t c = 0; c < 3; ++c) {
					const unsigned five = out.rgba[i + c] >> 3u, up = five + ((31u - five) * pose.white >> 4u);
					out.rgba[i + c] = static_cast<std::uint8_t>(up << 3 | up >> 2);
				}
			}
		}
		const unsigned shown = t.leaving ? 16u - changeLevel(*t.leaving - kAfterLine, kChangeOut) : 16u;
		const formats::Image &p = art.ballPokemon;
		for (std::uint32_t y = 0; pose.shown && y < p.height; ++y) {
			for (std::uint32_t x = 0; x < p.width; ++x) {
				const std::size_t from = (std::size_t{y} * p.width + x) * 4;
				const std::int64_t tx = std::int64_t{pose.x} - kBallPictureLeft + x, ty = std::int64_t{pose.y} - kBallPictureTop + y;
				if (p.rgba[from + 3] == 0 || tx < 0 || ty < 0 || tx >= out.extent.width || ty >= out.extent.height) {
					continue;
				}
				const std::size_t to = (static_cast<std::size_t>(ty) * out.extent.width + static_cast<std::size_t>(tx)) * 4;
				for (std::size_t c = 0; c < 3; ++c) {
					const unsigned five = p.rgba[from + c] >> 3u;
					const unsigned tinted = (five * (16u - pose.tint) + kBallPink[c] * pose.tint) >> 4u;
					const unsigned mixed = std::min(31u, (tinted * shown + (out.rgba[to + c] >> 3u) * (16u - shown)) / 16u);
					out.rgba[to + c] = static_cast<std::uint8_t>(mixed << 3 | mixed >> 2);
				}
			}
		}
	}
	if (const std::uint8_t level = talkBrightness(t); level < 16) {
		// The DS's master brightness toward black, on 5-bit colours.
		for (std::size_t i = 0; i < out.rgba.size(); i += 4) {
			for (std::size_t c = 0; c < 3; ++c) {
				const unsigned five = out.rgba[i + c] >> 3u, dark = five - (five * (16u - level) >> 4u);
				out.rgba[i + c] = static_cast<std::uint8_t>(dark << 3 | dark >> 2);
			}
		}
	}
	if (t.menuOpen && t.at < kOps.size()) {
		const K kind = kOps[t.at].kind;
		std::vector<std::vector<std::uint16_t>> rows;
		std::uint32_t columns = 6;
		if (kind == K::InfoMenu) {
			for (std::uint16_t r = 0; r < 3; ++r) {
				rows.push_back(wordOf(art, static_cast<std::uint16_t>(kInfoRows + r)));
			}
			columns = kInfoColumns;
		} else if (kind == K::YesNo) {
			rows = {wordOf(art, kYesWord), wordOf(art, kNoWord)};
		} else if (kind == K::RivalMenu) {
			for (std::uint16_t r = 0; r < 5; ++r) {
				rows.push_back(wordOf(art, static_cast<std::uint16_t>(kRivalRows + r)));
			}
			columns = kListColumns;
		}
		if (!rows.empty()) {
			paste(out, menuOf(art, rows, t.cursor, columns), kind == K::InfoMenu ? kInfoMenuX : kMenuX, kMenuY);
		}
	}
	return out;
}

}  // namespace pt::apps
