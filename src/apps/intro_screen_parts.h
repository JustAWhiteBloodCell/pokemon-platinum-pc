#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/intro_screen.h"
#include "apps/menu_draw.h"

// What intro_screen.cpp and intro_screen_draw.cpp share: the talk's steps and the art's places (intro.md).
namespace pt::apps::intro_parts {

using Op = TalkOp;

using K = TalkOp::Kind;

// demo/intro/intro.narc's members (intro.md, Pictures).
inline constexpr std::uint16_t kBackgroundTiles = 0, kBackgroundScreen = 4, kBackgroundColors = 3, kFigureScreen = 23;

// The figures' art, in kFigureMembers' order: tiles and colours.
enum FigureArt : std::size_t { kRowanArt, kBoyArt, kGirlArt, kRivalArt };

inline constexpr std::array<std::array<std::uint16_t, 2>, 4> kFigureMembers{{{19, 20}, {9, 13}, {14, 18}, {21, 22}}};

// The palette rows the figures' colours go to: the girl's beside the boy's while both stand.
inline constexpr std::array<std::uint8_t, 4> kFigureRow{7, 7, 8, 7};

inline constexpr std::size_t kBackgroundRows = 16;  // the background's palette rows
// The ball's Pokémon (intro.md, The ball): where its picture's coloured part starts, the pink it is tinted toward,
// and the frames of its fall, its two hops and its tint's first step.
inline constexpr std::int32_t kBallPictureLeft = 23, kBallPictureTop = 16;

inline constexpr std::array<std::uint8_t, 3> kBallPink{28, 17, 26};

inline constexpr std::int32_t kFallFrom = 52, kHopFrom = 88, kSecondHop = 108, kHopsEnd = 128, kTintStep = 6;

inline constexpr std::int32_t kTintFirst = 13, kTintLast = 1;

// The flashes (intro.md, The ball): full at the first pair of frames and from the second's start, rising between,
// then fading; levels change every kBallTick frames.
inline constexpr std::int32_t kFirstFlash = 28, kFirstFlashEnd = 30, kRiseFrom = 32, kSecondFlash = 38, kFadeFrom = 42,
					   kFadeEnd = 72, kFadeCount = 40, kRiseStep = 4;

// The Pokémon's path, a tick every kBallTick frames: thrown up from (kThrowX, below kGroundY) at kThrowSpeed half
// pixels a tick, pulled back kThrowPull half pixels a tick squared, drifting left a pixel a tick to the ground at tick
// kLandTick; then two hops of kHopTicks ticks, right then left.
inline constexpr std::int32_t kBallTick = 2, kThrowX = 104, kGroundY = 88, kThrowSpeed = 81, kThrowBelow = 104, kThrowPull = 9,
					   kDriftTicks = 16, kLandTick = 17;

inline constexpr std::int32_t kHopSpeed = 27, kHopPull = 3, kHopTicks = 9, kFirstHopDx = 2, kSecondHopDx = -4;

inline constexpr std::int32_t kHopStartX = kThrowX - kDriftTicks, kSecondHopX = kHopStartX + kFirstHopDx * kHopTicks,
					   kRestX = kSecondHopX + kSecondHopDx * kHopTicks;

// A figure change's and the closing's levels move a step every this many frames.
inline constexpr std::int32_t kLevelFrames = 2;

// The frames from a change's fade out to the box going, before the closing (intro.md, Figure changes).
inline constexpr std::int32_t kBoxAfterFade = 34;

inline constexpr std::int64_t kBoxTop = 144;  // the message box's picture on the screen
// The closing's shrink, its largest step first.
inline constexpr std::uint16_t kBoyShrink = 42, kGirlShrink = 46;

// While both stand, each is moved from the centre by this many pixels, and one figure stands this far right of the
// centre while a list menu is open (intro.md, Pictures).
inline constexpr std::int32_t kBothShift = 48, kBesideMenu = 48;

// The menus' window: its picture's top left, and a list menu's width in tiles (intro.md, Menus).
inline constexpr std::int32_t kMenuX = 8, kInfoMenuX = 0, kMenuY = 16;

inline constexpr std::uint32_t kListColumns = 14, kInfoColumns = 16;

// A row's words from the window's left, past its cursor.
inline constexpr std::int64_t kRowLeft = 8, kRowText = kRowLeft + 12, kRowTop = 8, kRowHeight = 16;

inline constexpr std::uint32_t kYesNoColumns = 6;

// The lines after an info menu row: control info, adventure info (intro.md, Talk).
inline constexpr std::array<std::uint16_t, 3> kControlLines{6, 7, 8};

inline constexpr std::array<std::uint16_t, 1> kAdventureLines{9};

inline constexpr std::uint16_t kInfoRows = 31, kYesWord = 34, kNoWord = 35, kRivalRows = 36;

// The menus' rows: info's last is "none"; the rival menu's first is a new name, then the given names.
inline constexpr std::uint8_t kInfoMenuRows = 3, kInfoNone = 2, kYesNoRows = 2, kRivalMenuRows = 5;

inline constexpr std::uint16_t kInfoQuestion = 1;  // the line the info menu asks under
// The steps a NO goes back to: the boy and the girl shown, and the rival shown.
inline constexpr std::uint8_t kGenderStep = 10, kRivalStep = 22;

inline constexpr std::array kOps{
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

inline std::vector<std::uint16_t> wordOf(const IntroArt &art, std::uint16_t entry) {
	return entry < art.talk.size() ? characters(art.talk[entry]) : std::vector<std::uint16_t>{};
}

inline MessageBuffers buffersOf(const IntroTalk &t) {
	MessageBuffers buffers;
	buffers[0] = t.player;
	buffers[1] = t.rival;
	return buffers;
}

}  // namespace pt::apps::intro_parts
