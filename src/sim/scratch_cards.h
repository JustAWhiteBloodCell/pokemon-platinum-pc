#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "rom/rom.h"
#include "sim/rng.h"

// Command 738's scratch cards: how a card is made, how a spot is scratched and what the card wins
// (docs/re/script-commands/700-799.md, Commands 738, 739 and 740).
namespace pt::sim::scratch {

inline constexpr std::size_t kSpots = 9, kSymbols = 4, kPicks = 3;  // spots by rows of three; the spots a card allows
inline constexpr std::uint8_t kWild = 4;                            // the symbol that stands for any
inline constexpr std::uint16_t kSpecialItem = 92;                   // one is won of it, kWon of another
inline constexpr std::uint16_t kSpecialWon = 1, kWon = 3;

// The items a card's other prizes are drawn from: u16 each, in overlay 111.
inline constexpr std::size_t kItems = 23;
inline constexpr rom::CodeTable kItemTable{111, 0x2A64};
using Items = std::array<std::uint16_t, kItems>;
// The table from the ROM. Refused: past the overlay, or fewer than kSymbols different items, which could not fill a
// card.
[[nodiscard]] rom::Result<Items> readItems(const rom::Image &image);

struct Card {
	std::array<std::uint8_t, kSpots> spots{};     // each spot's symbol, 0-3 or kWild
	std::array<std::uint16_t, kSymbols> prizes{};  // by symbol
	bool operator==(const Card &) const = default;
};
// A card, drawn from the LCRNG as the game draws it. `items` as readItems gives them.
[[nodiscard]] Card make(const Items &items, Lcg &rng);

struct Prize {
	std::uint16_t item = 0, count = 0;  // both 0: nothing won
	bool operator==(const Prize &) const = default;
};
// What the three spots shown win. Each of `shown` is below kSpots.
[[nodiscard]] Prize won(const Card &card, std::span<const std::uint8_t, kPicks> shown);

// What the screen leaves: each card's prize, and the LCRNG's state after the cards drawn.
inline constexpr std::size_t kCards = 3;
struct Played {
	std::array<Prize, kCards> prizes{};
	std::uint32_t seed = 0;
};

// The film over a card's spots, as the pen clears it, in the lower screen's pixels.
class Film {
public:
	// The pen at (x, y). Opens the spot under it when fewer than kPicks are open, clears the film there if it is open,
	// and returns whether the spot under it now counts as shown.
	bool rub(std::int32_t x, std::int32_t y);
	// The spots that count, in the order they did; the first count() of them.
	[[nodiscard]] const std::array<std::uint8_t, kPicks> &shown() const { return shown_; }
	[[nodiscard]] std::size_t count() const { return count_; }
	[[nodiscard]] bool open(std::size_t spot) const { return open_.at(spot); }
	[[nodiscard]] bool cleared(std::int32_t x, std::int32_t y) const;

	static constexpr std::int32_t kWidth = 240, kHeight = 160;

private:
	std::array<bool, static_cast<std::size_t>(kWidth) * kHeight> clear_{};
	std::array<bool, kSpots> open_{};
	std::array<std::uint8_t, kPicks> shown_{};
	std::size_t opened_ = 0, count_ = 0;
};

// The spot the pen at (x, y) touches, or kSpots for none; and a spot's middle, whose pixels count.
[[nodiscard]] std::size_t spotAt(std::int32_t x, std::int32_t y);
struct Area {
	std::int32_t x = 0, y = 0, width = 0, height = 0;
};
[[nodiscard]] Area middleOf(std::size_t spot);

}  // namespace pt::sim::scratch
