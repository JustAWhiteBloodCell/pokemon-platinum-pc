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

// What a step does as it begins, one handler per kind in TalkOp::Kind's order (Show steps are taken before).
void beginNothing(IntroTalk &, const Op &) {}
void beginSay(IntroTalk &t, const Op &op) {
	t.line = static_cast<std::uint16_t>(op.entry + (op.byGender && t.girl ? 1 : 0));
	beginPage(t, 0);
}
void beginMenu(IntroTalk &t, const Op &) { t.menuOpen = true; }
void beginLeave(IntroTalk &t, const Op &) { t.leaving = 0; }
void beginNaming(IntroTalk &t, const Op &) {
	t.naming = false;
	t.namingScreen = {};
}
void beginDone(IntroTalk &t, const Op &) { t.done = true; }
constexpr std::array<void (*)(IntroTalk &, const Op &), 10> kEnters{
	beginNothing, beginSay, beginMenu, beginNothing, beginLeave, beginMenu, beginMenu, beginNaming, beginMenu, beginDone};
static_assert(kEnters.size() == static_cast<std::size_t>(K::Done) + 1);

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
	kEnters[static_cast<std::size_t>(kOps[t.at].kind)](t, kOps[t.at]);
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

namespace {

// What runs before the step's own input, in order; each returns whether it took the frame.
bool runFade(IntroTalk &t) {
	if (!t.fading) {
		return false;
	}
	if (++*t.fading >= kFadeFrames) {
		t.fading.reset();
	}
	return true;
}

bool runChange(IntroTalk &t) {
	if (!t.change) {
		return false;
	}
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
			next(t);
		}
	}
	return true;
}

bool runBall(IntroTalk &t) {
	if (!t.ball || *t.ball >= kBallSettled) {
		return false;
	}
	++*t.ball;
	if (*t.ball == kBallSoundFrame) {
		t.sounds.push_back(kBallSound);
	} else if (*t.ball == kBallCryFrame) {
		t.cry = kBallSpecies;
	}
	if (*t.ball == kBallSettled) {
		next(t);
	}
	return true;
}

bool runLeave(IntroTalk &t) {
	if (!t.leaving) {
		return false;
	}
	if (++*t.leaving >= kAfterLine + kLeaveLine - (kLetterFrames - 1)) {
		t.leaving.reset();
		t.ball.reset();
		next(t);
	}
	return true;
}

bool runClosing(IntroTalk &t) {
	if (!t.closing) {
		return false;
	}
	if (++*t.closing >= kCloseEnd) {
		t.closing.reset();
		next(t);
	}
	return true;
}

// Printing: presses wait for the page; a hold of two frames or more prints a letter each frame.
bool runPrinting(IntroTalk &t, const IntroArt &art, bool holding, bool heldBefore) {
	if (!talkBusy(t, art)) {
		return false;
	}
	if (++t.tick >= kLetterFrames || (holding && heldBefore)) {
		// After a line break, as after a new page, the next letter comes a frame sooner.
		const std::vector<bool> breaks = pageBreaks(t, art);
		t.tick = t.letters < breaks.size() && breaks[t.letters] ? 1 : 0;
		++t.letters;
	}
	return true;
}

bool runNaming(IntroTalk &t, input::Actions pressed, const IntroArt &art) {
	if (!t.naming) {
		return false;
	}
	stepNaming(t.namingScreen, pressed, art.naming.keys);
	if (t.namingScreen.done) {
		(*t.naming ? t.rival : t.player) = t.namingScreen.name;
		t.naming.reset();
		next(t);
	}
	return true;
}

std::uint16_t linePages(const IntroTalk &t, const IntroArt &art) {
	return t.line && *t.line < art.talk.size() ? pagesOf(art.talk[*t.line]) : 1;
}

// An info branch's lines, then the menu again.
bool runInfoPages(IntroTalk &t, bool confirm, const IntroArt &art) {
	if (t.pages.empty()) {
		return false;
	}
	if (!confirm) {
		return true;
	}
	pagePressed(t, false);
	if (t.page + 1 < linePages(t, art)) {
		beginPage(t, static_cast<std::uint16_t>(t.page + 1));
		return true;
	}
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
	return true;
}

// A frame's input as the steps read it.
struct Press {
	input::Actions pressed;
	bool confirm = false, cancel = false;
};

// What a step does with the input, one handler per kind in TalkOp::Kind's order.
void pressNothing(IntroTalk &, const Op &, const Press &, const IntroArt &) {}

void pressSay(IntroTalk &t, const Op &, const Press &p, const IntroArt &art) {
	if (!p.confirm) {
		return;
	}
	const std::uint16_t pages = linePages(t, art);
	pagePressed(t, t.page + 1 >= pages);
	if (t.page + 1 < pages) {
		beginPage(t, static_cast<std::uint16_t>(t.page + 1));
	} else {
		next(t);  // the box keeps the last page, whole, under a menu
	}
}

void pressInfoMenu(IntroTalk &t, const Op &, const Press &p, const IntroArt &) {
	moveCursor(t, p.pressed, kInfoMenuRows);
	if (!p.confirm) {
		return;
	}
	t.sounds.push_back(kSelectSound);
	t.menuOpen = false;
	if (t.cursor == kInfoNone) {
		next(t);
		return;
	}
	const std::span<const std::uint16_t> lines =
		t.cursor == 0 ? std::span<const std::uint16_t>(kControlLines) : std::span<const std::uint16_t>(kAdventureLines);
	t.pages.assign(lines.begin(), lines.end());
	t.line = t.pages.front();
	beginPage(t, 0);
}

void pressBall(IntroTalk &t, const Op &, const Press &p, const IntroArt &) {
	if (p.confirm) {
		t.ball = 0;
	}
}

void pressGender(IntroTalk &t, const Op &, const Press &p, const IntroArt &) {
	if (pressedOf(p.pressed, input::Action::Left) || pressedOf(p.pressed, input::Action::Right)) {
		t.girl = !t.girl;
		t.sounds.push_back(kSelectSound);
	}
	if (p.confirm) {
		t.figure = t.girl ? Figure::Girl : Figure::Boy;
		next(t);
	}
}

void pressYesNo(IntroTalk &t, const Op &op, const Press &p, const IntroArt &) {
	moveCursor(t, p.pressed, kYesNoRows);
	if (!p.confirm && !p.cancel) {
		return;
	}
	t.sounds.push_back(kSelectSound);
	if (p.confirm && t.cursor == 0) {
		next(t);
		return;
	}
	if (op.clearName) {
		t.player.clear();
	}
	enter(t, op.back);
}

void pressRivalMenu(IntroTalk &t, const Op &, const Press &p, const IntroArt &art) {
	moveCursor(t, p.pressed, kRivalMenuRows);
	if (!p.confirm) {
		return;
	}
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

constexpr std::array<void (*)(IntroTalk &, const Op &, const Press &, const IntroArt &), 10> kPresses{
	pressNothing, pressSay, pressInfoMenu, pressBall, pressNothing, pressGender, pressYesNo, pressNothing, pressRivalMenu,
	pressNothing};
static_assert(kPresses.size() == static_cast<std::size_t>(K::Done) + 1);

}  // namespace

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
	const Press press{pressed, pressedOf(pressed, Action::Confirm), pressedOf(pressed, Action::Cancel)};
	if (runFade(t) || runChange(t) || runBall(t) || runLeave(t) || runClosing(t) ||
		runPrinting(t, art, holding, heldBefore) || runNaming(t, pressed, art) || runInfoPages(t, press.confirm, art)) {
		return;
	}
	const Op &op = kOps[t.at];
	kPresses[static_cast<std::size_t>(op.kind)](t, op, press, art);
}

AudioCue talkCue(const IntroTalk &talk) {
	AudioCue cue;
	cue.music = talk.musicStarts ? std::optional(kTalkMusic) : std::nullopt;
	cue.fadeOut = talk.musicFades ? kMusicFade : 0;
	cue.sounds = talk.sounds;
	if (talk.cry) {
		cue.cries.push_back(*talk.cry);
	}
	return cue;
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

namespace {

// A menu's look: its words from `firstWord`, its rows and width, its window's x, and whether the figure stands beside
// it (intro.md, Menus).
struct MenuLook {
	std::uint16_t firstWord = 0;
	std::uint8_t rows = 0;
	std::uint32_t columns = 0;
	std::int32_t x = 0;
	bool beside = false;
};
static_assert(kNoWord == kYesWord + 1);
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
