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
// The figures' art, in kFigureMembers' order: tiles and colours.
enum FigureArt : std::size_t { kRowanArt, kBoyArt, kGirlArt, kRivalArt };
constexpr std::array<std::array<std::uint16_t, 2>, 4> kFigureMembers{{{19, 20}, {9, 13}, {14, 18}, {21, 22}}};
// The palette rows the figures' colours go to: the girl's beside the boy's while both stand.
constexpr std::array<std::uint8_t, 4> kFigureRow{7, 7, 8, 7};
constexpr std::size_t kBackgroundRows = 16;  // the background's palette rows
// The ball's Pokémon (intro.md, The ball): where its picture's coloured part starts, the pink it is tinted toward,
// and the frames of its fall, its two hops and its tint's first step.
constexpr std::int32_t kBallPictureLeft = 23, kBallPictureTop = 16;
constexpr std::array<std::uint8_t, 3> kBallPink{28, 17, 26};
constexpr std::int32_t kFallFrom = 52, kHopFrom = 88, kSecondHop = 108, kHopsEnd = 128, kTintStep = 6;
constexpr std::int32_t kTintFirst = 13, kTintLast = 1;
// The flashes (intro.md, The ball): full at the first pair of frames and from the second's start, rising between,
// then fading; levels change every kBallTick frames.
constexpr std::int32_t kFirstFlash = 28, kFirstFlashEnd = 30, kRiseFrom = 32, kSecondFlash = 38, kFadeFrom = 42,
					   kFadeEnd = 72, kFadeCount = 40, kRiseStep = 4;
// The Pokémon's path, a tick every kBallTick frames: thrown up from (kThrowX, below kGroundY) at kThrowSpeed half
// pixels a tick, pulled back kThrowPull half pixels a tick squared, drifting left a pixel a tick to the ground at tick
// kLandTick; then two hops of kHopTicks ticks, right then left.
constexpr std::int32_t kBallTick = 2, kThrowX = 104, kGroundY = 88, kThrowSpeed = 81, kThrowBelow = 104, kThrowPull = 9,
					   kDriftTicks = 16, kLandTick = 17;
constexpr std::int32_t kHopSpeed = 27, kHopPull = 3, kHopTicks = 9, kFirstHopDx = 2, kSecondHopDx = -4;
constexpr std::int32_t kHopStartX = kThrowX - kDriftTicks, kSecondHopX = kHopStartX + kFirstHopDx * kHopTicks,
					   kRestX = kSecondHopX + kSecondHopDx * kHopTicks;
// A figure change's and the closing's levels move a step every this many frames.
constexpr std::int32_t kLevelFrames = 2;
// The frames from a change's fade out to the box going, before the closing (intro.md, Figure changes).
constexpr std::int32_t kBoxAfterFade = 34;
constexpr std::int64_t kBoxTop = 144;  // the message box's picture on the screen
// The closing's shrink, its largest step first.
constexpr std::uint16_t kBoyShrink = 42, kGirlShrink = 46;
// While both stand, each is moved from the centre by this many pixels, and one figure stands this far right of the
// centre while a list menu is open (intro.md, Pictures).
constexpr std::int32_t kBothShift = 48, kBesideMenu = 48;
// The menus' window: its picture's top left, and a list menu's width in tiles (intro.md, Menus).
constexpr std::int32_t kMenuX = 8, kInfoMenuX = 0, kMenuY = 16;
constexpr std::uint32_t kListColumns = 14, kInfoColumns = 16;
// A row's words from the window's left, past its cursor.
constexpr std::int64_t kRowLeft = 8, kRowText = kRowLeft + 12, kRowTop = 8, kRowHeight = 16;
constexpr std::uint32_t kYesNoColumns = 6;

// The lines after an info menu row: control info, adventure info (intro.md, Talk).
constexpr std::array<std::uint16_t, 3> kControlLines{6, 7, 8};
constexpr std::array<std::uint16_t, 1> kAdventureLines{9};
constexpr std::uint16_t kInfoRows = 31, kYesWord = 34, kNoWord = 35, kRivalRows = 36;
// The menus' rows: info's last is "none"; the rival menu's first is a new name, then the given names.
constexpr std::uint8_t kInfoMenuRows = 3, kInfoNone = 2, kYesNoRows = 2, kRivalMenuRows = 5;
constexpr std::uint16_t kInfoQuestion = 1;  // the line the info menu asks under
// The steps a NO goes back to: the boy and the girl shown, and the rival shown.
constexpr std::uint8_t kGenderStep = 10, kRivalStep = 22;

constexpr std::array kOps{
	Op{.kind = K::Say, .entry = 0},
	Op{.kind = K::Show, .figure = Figure::Rowan},
	Op{.kind = K::Say, .entry = kInfoQuestion},
	Op{.kind = K::InfoMenu},
	Op{.kind = K::Say, .entry = 16},
	Op{.kind = K::Say, .entry = 17},
	Op{.kind = K::Ball},
	Op{.kind = K::Say, .entry = 19},
	Op{.kind = K::Leave},
	Op{.kind = K::Say, .entry = 20},
	Op{.kind = K::Show, .figure = Figure::Both, .after = kBothLater},
	Op{.kind = K::Say, .entry = 21},
	Op{.kind = K::Gender},
	Op{.kind = K::Say, .entry = 22, .byGender = true},
	Op{.kind = K::YesNo, .back = kGenderStep},
	Op{.kind = K::Say, .entry = 24},
	Op{.kind = K::NamePlayer},
	Op{.kind = K::Say, .entry = 25, .byGender = true},
	Op{.kind = K::YesNo, .back = kGenderStep, .clearName = true},
	Op{.kind = K::Show, .figure = Figure::Rowan},
	Op{.kind = K::Say, .entry = 27},
	Op{.kind = K::Show, .figure = Figure::Rival},
	Op{.kind = K::Say, .entry = 28},
	Op{.kind = K::RivalMenu},
	Op{.kind = K::Say, .entry = 29},
	Op{.kind = K::YesNo, .back = kRivalStep},
	Op{.kind = K::Show, .figure = Figure::Rowan, .after = 63},
	Op{.kind = K::Say, .entry = 30},
	Op{.kind = K::Show, .figure = Figure::Boy, .byGender = true, .before = 62, .after = 59},
	Op{.kind = K::Done},
};
static_assert(kOps[kGenderStep].figure == Figure::Both && kOps[kRivalStep].kind == K::Say);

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
	if ((f >= kFirstFlash && f < kFirstFlashEnd) || (f >= kSecondFlash && f < kFadeFrom)) {
		pose.white = kBlendFull;
	} else if (f >= kRiseFrom && f < kSecondFlash) {
		pose.white = static_cast<std::uint8_t>(kRiseStep * ((f - kRiseFrom) / kBallTick + 1));
	} else if (f >= kFadeFrom && f < kFadeEnd) {
		pose.white = static_cast<std::uint8_t>(std::int32_t{kBlendFull} - (f - kFadeCount) / kBallTick);
	}
	if (f < kFallFrom) {
		return pose;
	}
	pose.shown = true;
	pose.tint = static_cast<std::uint8_t>(std::max(kTintLast, kTintFirst - (f - kFallFrom) / kTintStep));
	const auto hop = [](std::int32_t k) { return kHopSpeed * k - kHopPull * k * k; };
	if (f < kHopFrom) {
		const std::int32_t t = (f - kFallFrom) / kBallTick, v = kThrowSpeed * t - kThrowBelow - kThrowPull * t * t / 2;
		pose.x = kThrowX - std::min(t, kDriftTicks);
		pose.y = t >= kLandTick ? kGroundY : kGroundY - (v >> 1);
	} else if (f < kSecondHop) {
		const std::int32_t k = (f - kHopFrom) / kBallTick;
		pose.x = kHopStartX + kFirstHopDx * std::min(k + 1, kHopTicks);
		pose.y = kGroundY - hop(k);
	} else if (f < kHopsEnd) {
		const std::int32_t k = (f - kSecondHop) / kBallTick;
		pose.x = kSecondHopX + kSecondHopDx * std::min(k + 1, kHopTicks);
		pose.y = kGroundY - hop(k);
	} else {
		pose.x = kRestX;
		pose.y = kGroundY;
	}
	return pose;
}

std::uint8_t changeLevel(std::int32_t at, std::int32_t from) {
	return at < from ? std::uint8_t{0}
					 : static_cast<std::uint8_t>(std::min(std::int32_t{kBlendFull}, (at - from) / kLevelFrames + 1));
}

std::uint8_t talkBrightness(const IntroTalk &t) {
	if (t.closing) {
		if (*t.closing < kCloseDark) {
			return kBlendFull;
		}
		const std::size_t k = std::min<std::size_t>(static_cast<std::size_t>(*t.closing - kCloseDark) / kLevelFrames,
													kCloseLevels.size() - 1);
		return static_cast<std::uint8_t>(kBlendFull - kCloseLevels[k]);
	}
	if (!t.fading) {
		return kBlendFull;
	}
	return *t.fading < kFadeDelay ? 0
								  : static_cast<std::uint8_t>(std::min(int{kBlendFull}, (*t.fading - kFadeDelay) / kFadeStep));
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
		// A line's first letter shows kLetterFrames - 1 frames after its page begins (beginPage).
		if (at >= (line ? end - (kLetterFrames - 1) : end)) {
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
		if (++*t.leaving >= kAfterLine + kLeaveLine - (kLetterFrames - 1)) {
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
					t.line = kInfoQuestion;
					t.page = static_cast<std::uint16_t>(pagesOf(art.talk[kInfoQuestion]) - 1);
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
		moveCursor(t, pressed, kInfoMenuRows);
		if (confirm) {
			t.sounds.push_back(kSelectSound);
			t.menuOpen = false;
			if (t.cursor == kInfoNone) {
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
		moveCursor(t, pressed, kYesNoRows);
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
		moveCursor(t, pressed, kRivalMenuRows);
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
		return namingPicture(art.naming, t.namingScreen, *t.naming);
	}
	render::Picture out = blackScreen();
	std::vector<std::uint16_t> colors = art.colors;
	if (t.lit) {
		putLayer(out, art.background, art.backgroundTiles, colors, 0, 0);
	}
	// A figure at `shown` sixteenths over what is under it (intro.md, Figure changes).
	const auto stand = [&](std::size_t f, std::int32_t dx, std::uint8_t shown, const formats::g2d::Tiles *tiles = nullptr) {
		if (shown == 0) {
			return;
		}
		std::copy(art.figureColors[f].begin(), art.figureColors[f].end(),
				  colors.begin() + static_cast<std::ptrdiff_t>(kRowColors * kFigureRow[f]));
		render::Picture layer{{kScreenWidth, kScreenHeight},
							  std::vector<std::uint8_t>(std::size_t{kScreenWidth} * kScreenHeight * render::kRgbaBytes, 0)};
		putLayer(layer, art.figureScreen, tiles ? *tiles : art.figures[f], colors, dx, kFigureRow[f]);
		for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
			if (layer.rgba[i + render::kAlpha] == 0) {
				continue;
			}
			for (std::size_t c = 0; c < render::kColorChannels; ++c) {
				const unsigned five = std::min(unsigned{kChannelMask},
											   (narrow8(layer.rgba[i + c]) * shown + narrow8(out.rgba[i + c]) * (kBlendFull - shown)) /
												   kBlendFull);
				out.rgba[i + c] = widen5(five);
			}
		}
	};
	const bool list = t.menuOpen && t.at < kOps.size() && (kOps[t.at].kind == K::InfoMenu || kOps[t.at].kind == K::RivalMenu);
	const std::int32_t dx = list ? kBesideMenu : 0;
	const auto draw = [&](Figure figure, std::uint8_t shown, std::uint8_t second) {
		switch (figure) {
		case Figure::Rowan: stand(kRowanArt, dx, shown); break;
		case Figure::Boy: stand(kBoyArt, dx, shown); break;
		case Figure::Girl: stand(kGirlArt, dx, shown); break;
		case Figure::Rival: stand(kRivalArt, dx, shown); break;
		case Figure::Both:
			stand(kBoyArt, kBothShift, shown);
			stand(kGirlArt, -kBothShift, second);
			break;
		case Figure::None: break;
		}
	};
	bool boxGone = false;
	if (t.change) {
		const Op &op = kOps[t.at];
		const std::int32_t at = t.change->frames - t.change->start;
		draw(t.change->from, static_cast<std::uint8_t>(kBlendFull - changeLevel(at, kChangeOut)), kBlendFull);
		draw(t.figure, changeLevel(at, kChangeIn + op.before), changeLevel(at, kChangeSecond + op.before));
		// Before the end, the box goes as the old figure has faded (intro.md, Figure changes).
		boxGone = t.at + 1u < kOps.size() && kOps[t.at + 1u].kind == K::Done && at >= kChangeOut + kBoxAfterFade;
	} else if (t.closing && *t.closing >= kShrinkSteps[0]) {
		const auto step = static_cast<std::size_t>(std::ranges::count_if(kShrinkSteps, [&](std::uint16_t s) { return *t.closing >= s; }) - 1);
		const bool girl = t.figure == Figure::Girl;
		stand(girl ? kGirlArt : kBoyArt, 0, kBlendFull, girl ? &art.girlShrink[step] : &art.boyShrink[step]);
		boxGone = true;
	} else {
		draw(t.figure, kBlendFull, kBlendFull);
		boxGone = t.closing.has_value();
	}
	if (t.ball) {
		// The box empties after the ball's press, and as its Pokémon leaves.
		boxGone |= (*t.ball >= kBallBox && *t.ball < kBallSettled) || (t.leaving && *t.leaving > kAfterLine);
	}
	if (t.line && *t.line < art.talk.size() && !t.fading && !boxGone) {
		pasteOpaque(out, messagePicture(art.talk[*t.line], t.page, art.font, art.box, buffersOf(t), {}, t.letters), 0, kBoxTop);
	}
	if (t.ball) {
		const BallPose pose = ballPose(*t.ball);
		if (pose.white > 0) {
			// The DS's brightness up on the layers under the Pokémon.
			for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
				for (std::size_t c = 0; c < render::kColorChannels; ++c) {
					const unsigned five = narrow8(out.rgba[i + c]), up = five + (kChannelMask - five) * pose.white / kBlendFull;
					out.rgba[i + c] = widen5(up);
				}
			}
		}
		const unsigned shown = t.leaving ? kBlendFull - changeLevel(*t.leaving - kAfterLine, kChangeOut) : kBlendFull;
		const formats::Image &p = art.ballPokemon;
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
	if (const std::uint8_t level = talkBrightness(t); level < kBlendFull) {
		// The DS's master brightness toward black, on 5-bit colours.
		for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
			for (std::size_t c = 0; c < render::kColorChannels; ++c) {
				const unsigned five = narrow8(out.rgba[i + c]), dark = five - five * (kBlendFull - level) / kBlendFull;
				out.rgba[i + c] = widen5(dark);
			}
		}
	}
	if (t.menuOpen && t.at < kOps.size()) {
		const K kind = kOps[t.at].kind;
		std::vector<std::vector<std::uint16_t>> rows;
		std::uint32_t columns = kYesNoColumns;
		if (kind == K::InfoMenu) {
			for (std::uint16_t r = 0; r < kInfoMenuRows; ++r) {
				rows.push_back(wordOf(art, static_cast<std::uint16_t>(kInfoRows + r)));
			}
			columns = kInfoColumns;
		} else if (kind == K::YesNo) {
			rows = {wordOf(art, kYesWord), wordOf(art, kNoWord)};
		} else if (kind == K::RivalMenu) {
			for (std::uint16_t r = 0; r < kRivalMenuRows; ++r) {
				rows.push_back(wordOf(art, static_cast<std::uint16_t>(kRivalRows + r)));
			}
			columns = kListColumns;
		}
		if (!rows.empty()) {
			pasteOpaque(out, menuOf(art, rows, t.cursor, columns), kind == K::InfoMenu ? kInfoMenuX : kMenuX, kMenuY);
		}
	}
	return out;
}

}  // namespace pt::apps
