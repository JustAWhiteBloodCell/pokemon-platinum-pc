#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "input/controls.h"

// The mouse over a screen of one DS picture, as the presses it stands for (controls.md, The PC interface): a screen
// hit-tests the spots it draws, in its own picture's pixels; moving over one may move its cursor, and a click on one
// presses what touching it on the DS would. The simulation sees only the presses.
namespace pt::apps::pointing {

inline constexpr int kWidth = 256, kHeight = 192;  // one DS screen

// A rectangle of the picture, in its pixels.
struct Spot {
	int x = 0, y = 0, width = 0, height = 0;
	[[nodiscard]] constexpr bool has(std::array<int, 2> p) const {
		return p[0] >= x && p[0] < x + width && p[1] >= y && p[1] < y + height;
	}
};

// The pixel under the pointer; none off the picture.
[[nodiscard]] inline std::optional<std::array<int, 2>> pixel(const input::Pointer &pointer) {
	if (!pointer.at) {
		return std::nullopt;
	}
	return std::array{static_cast<int>((*pointer.at)[0] * static_cast<float>(kWidth)),
					  static_cast<int>((*pointer.at)[1] * static_cast<float>(kHeight))};
}

// The first of `spots` under the pointer; none.
[[nodiscard]] inline std::optional<std::size_t> spotAt(std::span<const Spot> spots, const input::Pointer &pointer) {
	if (const auto p = pixel(pointer)) {
		for (std::size_t k = 0; k < spots.size(); ++k) {
			if (spots[k].has(*p)) {
				return k;
			}
		}
	}
	return std::nullopt;
}

// Whether the pointer clicked inside `spot`.
[[nodiscard]] inline bool clickedIn(const Spot &spot, const input::Pointer &pointer) {
	const auto p = pixel(pointer);
	return pointer.clicked && p && spot.has(*p);
}

// `pressed` with `action` pressed too.
[[nodiscard]] inline input::Actions with(input::Actions pressed, input::Action action) {
	pressed.set(static_cast<std::size_t>(action));
	return pressed;
}

// The row of a menu window's list under the pointer: the window's top left at (x, y), `width` wide, its `rows` rows
// `line` high from the frame's tile under its top (menuWindow); none off them.
[[nodiscard]] inline std::optional<std::size_t> rowAt(const input::Pointer &pointer, int x, int y, int width,
													 std::size_t rows, int line = 16) {
	constexpr int kFrame = 8;
	if (const auto p = pixel(pointer)) {
		for (std::size_t k = 0; k < rows; ++k) {
			if (Spot{x, y + kFrame + line * static_cast<int>(k), width, line}.has(*p)) {
				return k;
			}
		}
	}
	return std::nullopt;
}

// A menu's cursor under the mouse (rowAt's row): moving over a row puts the cursor there, a click also presses Confirm.
template <typename Cursor>
[[nodiscard]] input::Actions pickRow(Cursor &cursor, std::optional<std::size_t> row, input::Actions pressed,
									 const input::Pointer &pointer) {
	if (!row) {
		return pressed;
	}
	if (pointer.moved || pointer.clicked) {
		cursor = static_cast<Cursor>(*row);
	}
	return pointer.clicked ? with(pressed, input::Action::Confirm) : pressed;
}

// A click while a message waits for A: Confirm.
[[nodiscard]] inline input::Actions goesOn(input::Actions pressed, const input::Pointer &pointer) {
	return pointer.clicked && pointer.at ? with(pressed, input::Action::Confirm) : pressed;
}

// The presses that move a cursor in a list from `from` to `to`, one direction pressed per step: the screen's own
// step moves it, with its sounds and scrolling, as keys would.
[[nodiscard]] inline input::Actions toward(input::Actions pressed, std::size_t from, std::size_t to,
										  input::Action back = input::Action::Up,
										  input::Action on = input::Action::Down) {
	if (to < from) {
		return with(pressed, back);
	}
	if (to > from) {
		return with(pressed, on);
	}
	return pressed;
}

}  // namespace pt::apps::pointing
