#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "sim/card.h"

// The trainer card's upper screen (docs/design/trainer-card.md): its front and back, and the flip between them.
namespace pt::apps {

// The art (trainer-card.md, Art): graphic/trainer_case.narc member 0's colours, each card colour (members 0-6) and the
// version's (member 10); tiles 28 with screen 37 (the backdrop), tiles 27 with screens 35 and 36 (the card's faces),
// tiles 31 with screens 40 and 41 (the figure); pl_font member 0; banks 616 (the card's words) and 414 (the months).
struct CardArt {
	std::vector<std::uint16_t> colors;
	std::array<std::vector<std::uint16_t>, 7> cardColors;
	std::vector<std::uint16_t> versionColors;
	formats::g2d::Tiles backTiles, faceTiles, figureTiles;
	formats::g2d::Screen backdrop, front, back, boy, girl;
	formats::Font font;
	std::vector<formats::Message> words, months;
	// The lower screen (trainer-card.md, Badge case): member 13's colours; tiles 29 with screen 38 (the case), tiles 30
	// with screen 39 (the lid); the sprites' tiles 33, colours 14, cells 44 and animations 46, and each badge's colours
	// (members 16-23).
	std::vector<std::uint16_t> caseColors;
	formats::g2d::Tiles caseTiles, lidTiles, spriteTiles;
	formats::g2d::Screen caseScreen, lidScreen;
	formats::g2d::Palettes spriteColors;
	std::array<std::vector<std::uint16_t>, 8> badgeColors;
	formats::g2d::Cells cells;
	formats::g2d::Animations animations;
};
inline constexpr std::uint16_t kCardWordsBank = 616, kMonthsBank = 414;
[[nodiscard]] rom::Result<CardArt> readCardArt(const fs::Tree &tree);

// The card while it is open. The card steps once every second frame (a tick); presses wait for the next tick.
struct CardScreen {
	sim::card::Card card;
	bool back = false;       // the side shown
	std::uint8_t flip = 0;   // ticks into a turn, 0 when none is running
	std::uint8_t clock = 0;  // the colon's tick counter, 0-29
	bool colon = true;
	bool odd = false;        // the next frame is a tick
	bool confirm = false, cancel = false;
	bool closed = false;
	// The badge case, which the DS shows on the lower screen: one screen shows it in place of the card.
	bool showCase = false;
	bool tap = false;           // Confirm on the case: the lid's button, waiting for a tick
	std::uint8_t lid = 0;       // the lid's steps: 0 closed, kCardLidSteps open
	std::int8_t lidMoving = 0;  // 1 opening, -1 closing, 0 still
	std::uint8_t lidClock = 0;  // frames since the lid began to move
	std::uint32_t frames = 0;   // since the card opened: the shines' animation
};
// The lid moves a step every second frame, the first 7 frames after the tick that read the button (trainer-card.md,
// Badge case).
inline constexpr std::uint8_t kCardLidSteps = 14, kCardLidFirst = 7;
inline constexpr std::uint16_t kCardLidSound = 0x699;
// The shines' animation is this many frames in as the card opens (trainer-card.md, Badge case).
inline constexpr std::uint32_t kCardShineStart = 8;
// A turn: the face shrinks for 8 ticks, the side changes and stays a line for 7, then it grows for 7.
inline constexpr std::uint8_t kCardFlipTicks = 22, kCardTurnTick = 9;
// The colon goes at tick count 0 and comes back at 15; the count starts at 19 as the card is shown.
inline constexpr std::uint8_t kCardClockPeriod = 30, kCardColonOn = 15, kCardClockStart = 19;

// The sounds as the card opens, turns and closes (trainer-card.md, Keys and sounds).
inline constexpr std::uint16_t kCardOpenSound = 0x695, kCardTurnSound = 0x696, kCardCloseSound = 0x5DC;

[[nodiscard]] CardScreen openCardScreen(const sim::card::Card &card);

// One frame. On the card, Confirm turns it over and Down shows the badge case; on the case, Confirm presses the lid's
// button and Up shows the card. Cancel closes either. No key is read while the card turns or the lid moves.
void stepCardScreen(CardScreen &screen, const input::Actions &pressed);
// The mouse on it, as presses (controls.md, Party, bag, Pokédex, boxes, the trainer card): on the card a click turns it,
// one on the band at its foot shows the case; on the case a click on the lid's button presses it, one on the band at
// its top shows the card.
[[nodiscard]] input::Actions pointedCard(const CardScreen &screen, input::Actions pressed, const input::Pointer &pointer);

// The horizontal scale of the card's face at tick `flip` of a turn, 0x1000 for 1.
[[nodiscard]] std::int32_t cardFlipScale(std::uint8_t flip);

// The upper screen, 256 x 192, opaque: the backdrop, the card's face (scaled across about x 128 while it turns), its
// words and the figure on the front, the signature on the back.
[[nodiscard]] render::Picture cardPicture(const CardArt &art, const CardScreen &screen);

// The lid's vertical scale after `step` steps of opening, 0x1000 for 1 (trainer-card.md, Badge case).
[[nodiscard]] std::int32_t cardLidScale(std::uint8_t step);

// A badge's polish level, 0-4, from its polish (trainer-card.md, Badge case).
[[nodiscard]] std::uint8_t badgeLevel(std::uint32_t polish);

// The lower screen, 256 x 192, opaque: the case, the badges owned and their shines while the lid is open, the lid
// squeezed toward the top, and the lid's button.
[[nodiscard]] render::Picture badgeCasePicture(const CardArt &art, const CardScreen &screen);

}  // namespace pt::apps
