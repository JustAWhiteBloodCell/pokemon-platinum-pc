#include "apps/pointing_script.h"

#include <algorithm>
#include <utility>

#include "apps/menu_window.h"
#include "apps/pointing.h"

namespace pt::apps {

namespace {

constexpr int kTilePixels = 8;
constexpr std::size_t kYesNoRows = 2;  // YES, then NO
constexpr int kYesNoPictureWidth = 64;

// The cursor of the prompt shown, if one is.
std::optional<std::uint8_t> cursorOf(const script::ScriptState &scripts) {
	if (scripts.choice) {
		return scripts.choice;
	}
	if (scripts.menu && scripts.menu->shown) {
		return scripts.menu->cursor;
	}
	return std::nullopt;
}

// 72's columns are filled down first: a column holds this many options.
std::size_t columnRows(const script::Menu &menu) {
	const std::size_t columns = menu.columns > 0 ? menu.columns : 1;
	return (menu.options.size() + columns - 1) / columns;
}

std::int8_t toward(std::size_t from, std::size_t to) { return to < from ? std::int8_t{-1} : std::int8_t{1}; }

}  // namespace

std::optional<std::uint8_t> scriptOptionAt(const script::Menu &menu, const ScriptMenuPlace &place,
										   const input::Pointer &pointer) {
	const std::size_t count = menu.options.size();
	const std::size_t columns = menu.columns > 0 ? menu.columns : 1;
	const std::size_t rows = menu.list ? std::min(count, kListRows) : columnRows(menu);
	const int inside = static_cast<int>(place.extent.width) - 2 * kTilePixels;
	if (count == 0 || inside <= 0) {
		return std::nullopt;
	}
	const auto row = pointing::rowAt(pointer, place.at[0], place.at[1], static_cast<int>(place.extent.width), rows);
	const auto at = pointing::pixel(pointer);
	if (!row || !at) {
		return std::nullopt;
	}
	const int x = (*at)[0] - place.at[0] - kTilePixels;
	const auto column = static_cast<std::size_t>(std::clamp(x * static_cast<int>(columns) / inside, 0,
															 static_cast<int>(columns) - 1));
	const std::size_t option = menu.list ? place.top + *row : column * rows + *row;
	return option < count ? std::optional(static_cast<std::uint8_t>(option)) : std::nullopt;
}

void ScriptPointer::point(const script::ScriptState &scripts, const ScriptMenuPlace &place,
						  const input::Pointer &pointer) {
	if (!pointer.moved && !pointer.clicked) {
		return;
	}
	std::optional<std::uint8_t> option;
	if (scripts.choice) {
		const auto row = pointing::rowAt(pointer, kYesNoAt[0], kYesNoAt[1], kYesNoPictureWidth, kYesNoRows);
		option = row ? std::optional(static_cast<std::uint8_t>(*row)) : std::nullopt;
	} else if (scripts.menu && scripts.menu->shown) {
		option = scriptOptionAt(*scripts.menu, place, pointer);
	} else {
		confirm_ = confirm_ || (pointer.clicked && scripts.windowOpen);
		return;
	}
	if (option) {
		aim_ = option;
		confirm_ = pointer.clicked;
	}
}

void ScriptPointer::step(const script::ScriptState &scripts, sim::FieldInput &input, bool &confirm) {
	const std::optional<std::uint8_t> cursor = cursorOf(scripts);
	if (!cursor || !aim_ || *cursor == *aim_ || input.dx != 0 || input.dz != 0) {
		pressedLast_ = false;
	}
	if (!cursor) {
		aim_.reset();
		confirm = std::exchange(confirm_, false) || confirm;
		return;
	}
	if (!aim_ || input.dx != 0 || input.dz != 0) {
		aim_.reset();
		confirm_ = false;
		return;
	}
	if (*cursor == *aim_) {
		confirm = std::exchange(confirm_, false) || confirm;
		aim_.reset();
		return;
	}
	if (std::exchange(pressedLast_, false)) {
		return;
	}
	pressedLast_ = true;
	if (scripts.menu && scripts.menu->shown && scripts.menu->columns > 1 && !scripts.menu->list) {
		const std::size_t rows = columnRows(*scripts.menu);
		if (*cursor / rows != *aim_ / rows) {
			input.dx = toward(*cursor / rows, *aim_ / rows);
			return;
		}
	}
	input.dz = toward(*cursor, *aim_);
}

}  // namespace pt::apps
