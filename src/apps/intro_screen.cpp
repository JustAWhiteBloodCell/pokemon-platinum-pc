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

using rom::Error;

constexpr std::uint16_t kLastLine = 30;  // its last press fades the music (intro.md, Sound)

bool pressedOf(input::Actions pressed, input::Action a) { return input::has(pressed, a); }

// A page starts printing: its first letter comes kLetterFrames - 1 frames later.
void beginPage(IntroTalk &t, std::uint16_t page) {
	t.page = page;
	t.letters = 0;
	t.tick = 1;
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

}  // namespace pt::apps
