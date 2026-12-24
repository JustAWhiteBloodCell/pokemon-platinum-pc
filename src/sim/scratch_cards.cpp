#include "sim/scratch_cards.h"

#include <algorithm>
#include <optional>

namespace pt::sim::scratch {

namespace {

constexpr std::uint8_t kNone = 0xFF;  // a spot not drawn yet
constexpr int kWilds = 2, kTries = 30;
// The symbols placed after the wilds, counted from the first drawn. The last two never find a spot free.
constexpr std::array<std::uint8_t, 9> kPlaced{0, 0, 0, 1, 1, 2, 2, 3, 3};

constexpr std::int32_t kColumns = 3;
struct Edges {
	std::int32_t from, to;  // the first in, the last out
};
constexpr std::array<Edges, 3> kSpotX{{{32, 89}, {102, 157}, {170, 227}}}, kSpotY{{{21, 54}, {68, 100}, {114, 148}}};
constexpr std::array<std::int32_t, 3> kMiddleX{42, 117, 189}, kMiddleY{27, 74, 120};
constexpr std::int32_t kMiddleWidth = 25, kMiddleHeight = 20, kNeeded = 380;
constexpr std::int32_t kPenBefore = 3, kPenAfter = 2;  // the pen clears from 3 pixels before its point to 2 after

std::optional<std::size_t> within(const std::array<Edges, 3> &edges, std::int32_t at) {
	const auto found = std::ranges::find_if(edges, [at](const Edges &e) { return at >= e.from && at < e.to; });
	return found == edges.end() ? std::nullopt : std::optional(static_cast<std::size_t>(found - edges.begin()));
}

// A spot not drawn yet, by draws; the first one in order when none is hit in `tries`; kSpots when none is left.
std::size_t freeSpot(const Card &card, Lcg &rng, int tries) {
	for (int i = 0; i < tries; ++i) {
		const std::size_t spot = rng.next() % kSpots;
		if (card.spots[spot] == kNone) {
			return spot;
		}
	}
	return static_cast<std::size_t>(std::ranges::find(card.spots, kNone) - card.spots.begin());
}

}  // namespace

rom::Result<Items> readItems(const rom::Image &image) {
	auto code = rom::codeAt(image, kItemTable, kItems * 2);
	if (!code) {
		return std::unexpected(code.error());
	}
	Items out{};
	for (std::size_t i = 0; i < out.size(); ++i) {
		out[i] = static_cast<std::uint16_t>((*code)[i * 2] | (*code)[i * 2 + 1] << 8);
	}
	Items sorted = out;
	std::ranges::sort(sorted);
	if (std::ranges::unique(sorted).begin() - sorted.begin() < static_cast<std::ptrdiff_t>(kSymbols)) {
		return std::unexpected(rom::Error{"the scratch cards' items are too few to fill a card"});
	}
	return out;
}

Card make(const Items &items, Lcg &rng) {
	Card card;
	card.spots.fill(kNone);
	for (int placed = 0; placed < kWilds;) {
		std::uint8_t &spot = card.spots[rng.next() % kSpots];
		if (spot == kNone) {
			spot = kWild;
			++placed;
		}
	}
	const std::size_t first = rng.next() % kSymbols;
	for (const std::uint8_t symbol : kPlaced) {
		const std::size_t spot = freeSpot(card, rng, kTries);
		if (spot < kSpots) {
			card.spots[spot] = static_cast<std::uint8_t>((first + symbol) % kSymbols);
		}
	}
	const std::size_t special = rng.next() % kSymbols;
	card.prizes[special] = kSpecialItem;
	for (std::size_t row = 0; row < kSymbols; ++row) {
		const std::span<const std::uint16_t> before = std::span(card.prizes).first(row);
		while (row != special) {
			const std::uint16_t item = items[rng.next() % kItems];
			if (!std::ranges::contains(before, item)) {
				card.prizes[row] = item;
				break;
			}
		}
	}
	return card;
}

Prize won(const Card &card, std::span<const std::uint8_t, kPicks> shown) {
	std::optional<std::uint8_t> symbol;
	for (const std::uint8_t spot : shown) {
		const std::uint8_t here = card.spots[spot];
		if (here != kWild && symbol.value_or(here) != here) {
			return {};
		}
		symbol = here != kWild ? here : symbol;
	}
	if (!symbol) {
		return {};  // not of a card `make` gives: it has two wilds
	}
	const std::uint16_t item = card.prizes[*symbol];
	return {item, item == kSpecialItem ? kSpecialWon : kWon};
}

std::size_t spotAt(std::int32_t x, std::int32_t y) {
	const auto column = within(kSpotX, x), row = within(kSpotY, y);
	return column && row ? *row * kColumns + *column : kSpots;
}

Area middleOf(std::size_t spot) {
	return {kMiddleX.at(spot % kColumns), kMiddleY.at(spot / kColumns), kMiddleWidth, kMiddleHeight};
}

bool Film::cleared(std::int32_t x, std::int32_t y) const {
	return x >= 0 && x < kWidth && y >= 0 && y < kHeight && clear_[static_cast<std::size_t>(y * kWidth + x)];
}

bool Film::rub(std::int32_t x, std::int32_t y) {
	const std::size_t spot = spotAt(x, y);
	if (spot == kSpots) {
		return false;
	}
	if (!open_[spot]) {
		if (opened_ == kPicks) {
			return false;
		}
		open_[spot] = true;
		++opened_;
	}
	for (std::int32_t py = std::max(y - kPenBefore, 1); py <= std::min(y + kPenAfter, kHeight - 1); ++py) {
		for (std::int32_t px = std::max(x - kPenBefore, 1); px <= std::min(x + kPenAfter, kWidth - 1); ++px) {
			clear_[static_cast<std::size_t>(py * kWidth + px)] = true;
		}
	}
	const auto counted = std::span(shown_).first(count_);
	if (std::ranges::contains(counted, spot)) {
		return true;
	}
	const Area middle = middleOf(spot);
	std::int32_t marks = 0;
	for (std::int32_t py = middle.y; py < middle.y + middle.height; ++py) {
		for (std::int32_t px = middle.x; px < middle.x + middle.width; ++px) {
			marks += cleared(px, py) ? 1 : 0;
		}
	}
	if (marks < kNeeded) {
		return false;
	}
	shown_[count_++] = static_cast<std::uint8_t>(spot);
	return true;
}

}  // namespace pt::sim::scratch
