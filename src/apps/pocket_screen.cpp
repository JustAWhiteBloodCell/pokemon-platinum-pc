#include "apps/pocket_screen.h"

#include <algorithm>

namespace pt::apps {

namespace {

// The place fitted to a list of `length` rows: the cursor on an item or CLOSE BAG, the list shown no further than its
// end.
PocketPlace fit(PocketPlace place, std::uint16_t length) {
	const std::uint16_t last = static_cast<std::uint16_t>(length - 2);  // CLOSE BAG
	const std::uint16_t maxScroll = length > kPocketRowsShown ? static_cast<std::uint16_t>(length - kPocketRowsShown) : 0;
	place.scroll = static_cast<std::uint8_t>(std::min<std::uint16_t>(place.scroll, maxScroll));
	place.row = static_cast<std::uint8_t>(std::clamp<int>(place.row, 1, std::min<int>(kPocketRowsShown - 1, last - place.scroll)));
	return place;
}

}  // namespace

PocketScreen openPocketScreen(const PocketMemory &memory, const sim::bag::Bag &bag) {
	PocketScreen out;
	out.at.pocket = memory.pocket < kPocketCount ? memory.pocket : 0;
	for (std::size_t p = 0; p < kPocketCount; ++p) {
		out.at.places[p] = fit(memory.places[p], pocketListLength(bag[p].size()));
	}
	return out;
}

std::optional<std::uint16_t> stepPocketScreen(PocketScreen &screen, const sim::bag::Bag &bag, const input::Actions &pressed) {
	using input::Action;
	screen.sounds.clear();
	const std::uint8_t pocket = screen.at.pocket;
	const auto &items = bag[pocket];
	const std::uint16_t length = pocketListLength(items.size());
	PocketPlace &place = screen.at.places[pocket];
	if (input::has(pressed, Action::Cancel)) {
		screen.sounds.push_back(kPocketChoiceSound);
		screen.closed = true;
		return std::nullopt;
	}
	if (input::has(pressed, Action::Confirm)) {
		screen.sounds.push_back(kPocketChoiceSound);
		const std::uint16_t index = pocketIndex(place);
		if (index >= 1 && index <= items.size()) {
			return items[index - 1].item;
		}
		screen.closed = true;
		return std::nullopt;
	}
	const bool up = input::has(pressed, Action::Up), down = input::has(pressed, Action::Down);
	if (up != down) {
		const PocketPlace before = place;
		const std::uint16_t index = pocketIndex(place);
		if (down && index + 1 <= length - 2) {
			if (place.row < kPocketRowsShown - 1 - kPocketMargin || place.scroll + kPocketRowsShown >= length) {
				++place.row;
			} else {
				++place.scroll;
			}
		} else if (up && index > 1) {
			if (place.row > kPocketMargin || place.scroll == 0) {
				--place.row;
			} else {
				--place.scroll;
			}
		}
		if (place != before) {
			screen.sounds.push_back(kPocketCursorSounds[screen.turn]);
			screen.turn = static_cast<std::uint8_t>((screen.turn + 1) % kPocketCursorSounds.size());
		}
		return std::nullopt;
	}
	const bool left = input::has(pressed, Action::Left), right = input::has(pressed, Action::Right);
	if (left != right) {
		screen.at.pocket = static_cast<std::uint8_t>((pocket + (right ? 1 : kPocketCount - 1)) % kPocketCount);
		screen.sounds.push_back(kPocketSound);
	}
	return std::nullopt;
}

}  // namespace pt::apps
