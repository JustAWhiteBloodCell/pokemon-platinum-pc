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
};
// A turn: the face shrinks for 8 ticks, the side changes and stays a line for 7, then it grows for 7.
inline constexpr std::uint8_t kCardFlipTicks = 22, kCardTurnTick = 9;
// The colon goes at tick count 0 and comes back at 15; the count starts at 19 as the card is shown.
inline constexpr std::uint8_t kCardClockPeriod = 30, kCardColonOn = 15, kCardClockStart = 19;

// The sounds as the card opens, turns and closes (trainer-card.md, Keys and sounds).
inline constexpr std::uint16_t kCardOpenSound = 0x695, kCardTurnSound = 0x696, kCardCloseSound = 0x5DC;

[[nodiscard]] CardScreen openCardScreen(const sim::card::Card &card);

// One frame: Confirm turns the card over, Cancel closes it; neither is read while it turns.
void stepCardScreen(CardScreen &screen, const input::Actions &pressed);

// The horizontal scale of the card's face at tick `flip` of a turn, 0x1000 for 1.
[[nodiscard]] std::int32_t cardFlipScale(std::uint8_t flip);

// The upper screen, 256 x 192, opaque: the backdrop, the card's face (scaled across about x 128 while it turns), its
// words and the figure on the front, the signature on the back.
[[nodiscard]] render::Picture cardPicture(const CardArt &art, const CardScreen &screen);

}  // namespace pt::apps
