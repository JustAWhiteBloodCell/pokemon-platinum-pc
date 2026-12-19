// The Pokétch's marking map (docs/design/poketch.md, The panel): the ROM's map in the kept colour set, with the six
// marks the player moves; a mark dropped asks the game to keep its place.

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "apps/poketch_parts.h"

namespace pt::apps::poketch_parts {

namespace {

using input::Action;

// The map is the DS's lower screen, drawn a third of its size: kShrink DS pixels to a face pixel.
constexpr int kShrink = 3, kDsWidth = 256, kDsHeight = 192;
constexpr int kMapLeft = kFaceLeft, kMapTop = kFaceTop + (kFaceHeight - kDsHeight / kShrink) / 2;
constexpr int kMapWidth = std::min(kFaceWidth, kDsWidth / kShrink), kMapHeight = kDsHeight / kShrink;
// A mark's size on the face, how near the mouse must be to pick one up, and a key's move in DS pixels.
constexpr int kMarkSize = 3, kPlayerSize = 5, kPickReach = 3, kKeyMove = 6;
constexpr int kMarks = static_cast<int>(script::watch::kMarks);

std::array<int, 2> onFace(std::array<std::uint8_t, 2> p) { return {kMapLeft + p[0] / kShrink, kMapTop + p[1] / kShrink}; }

std::array<std::uint8_t, 2> onScreen(int fx, int fy) {
	return {static_cast<std::uint8_t>(std::clamp((fx - kMapLeft) * kShrink, 0, kDsWidth - 1)),
			static_cast<std::uint8_t>(std::clamp((fy - kMapTop) * kShrink, 0, kDsHeight - 1))};
}

std::array<std::uint8_t, 2> moved(std::array<std::uint8_t, 2> p, int dx, int dy) {
	return {static_cast<std::uint8_t>(std::clamp(p[0] + dx, 0, kDsWidth - 1)),
			static_cast<std::uint8_t>(std::clamp(p[1] + dy, 0, kDsHeight - 1))};
}

// The field's things on the map, in our own looks (the DS's sprites, members 118-120, are not drawn): the fixed
// markers shown, the active roamers whose zone has a place, and the player's block, last and on top.
void placed(render::Picture &out, const MapPlaces &places, const PoketchText &text) {
	for (std::size_t n = 0; n < kFixedMarkers; ++n) {
		if (text.markers[n]) {
			const auto [x, y] = onFace(places.markers[n]);
			fill(out, x - 1, y - 1, kMarkSize, kMarkSize, kShadow);
		}
	}
	for (const std::uint32_t zone : text.roamerZones) {
		const auto place = std::ranges::find(places.roamers, zone, &RoamerPlace::zone);
		if (place != places.roamers.end()) {
			const auto [x, y] = onFace(place->at);
			fill(out, x - 1, y - 1, kMarkSize, kMarkSize, kHpMid);
		}
	}
	if (text.playerBlock) {
		const auto [column, row] = *text.playerBlock;
		if (column < static_cast<std::int32_t>(kBlockColumns) && row < static_cast<std::int32_t>(kBlockRows)) {
			const auto [x, y] = onFace({static_cast<std::uint8_t>(places.columns[static_cast<std::size_t>(column)]),
										static_cast<std::uint8_t>(places.rows[static_cast<std::size_t>(row)])});
			fill(out, x - 2, y - 2, kPlayerSize, kPlayerSize, kHpLow);
		}
	}
}

void markingMap(render::Picture &out, const formats::Font &, const PoketchScreen &screen,
				const script::watch::Watch &watch, const PoketchText &text) {
	if (text.art != nullptr) {
		const auto &set = text.art->colorSets[std::min<std::size_t>(watch.colour, kColorSets - 1)];
		for (int y = 0; y < kMapHeight; ++y) {
			for (int x = 0; x < kMapWidth; ++x) {
				const std::uint8_t index = mapIndex(*text.art, static_cast<unsigned>(x * kShrink + 1),
													static_cast<unsigned>(y * kShrink + 1));
				if (index != 0) {
					fill(out, kMapLeft + x, kMapTop + y, 1, 1, set[index]);
				}
			}
		}
	} else {
		fill(out, kMapLeft, kMapTop, kMapWidth, kMapHeight, kKey);
	}
	if (text.places != nullptr) {
		placed(out, *text.places, text);
	}
	for (int m = 0; m < kMarks; ++m) {
		const bool held = screen.markHeld == m;
		const auto [x, y] = onFace(held ? screen.markAt : watch.marks[static_cast<std::size_t>(m)]);
		if (screen.focused && screen.button == m) {
			fill(out, x - 2, y - 2, kMarkSize + 2, kMarkSize + 2, kFocusEdge);
		}
		fill(out, x - 1, y - 1, kMarkSize, kMarkSize, held ? kFocusEdge : kMark);
	}
}

PoketchAsk dropped(PoketchScreen &screen) {
	const auto m = *std::exchange(screen.markHeld, std::nullopt);
	return {.mark = static_cast<std::uint8_t>(m + 1), .markAt = screen.markAt};
}

// The mouse picks up the nearest mark within reach and carries it while held; letting go drops it. With focus,
// Left and Right choose a mark, Confirm picks it up, the directions move it and Confirm drops it.
PoketchAsk stepMap(PoketchScreen &screen, const AppPanel &, const input::Actions &pressed, const Mouse &mouse) {
	if (mouse.at) {
		const auto [fx, fy] = *mouse.at;
		if (mouse.clicked && !screen.markHeld) {
			for (int m = 0; m < kMarks; ++m) {
				const auto [x, y] = onFace(screen.marks[static_cast<std::size_t>(m)]);
				if (std::abs(fx - x) <= kPickReach && std::abs(fy - y) <= kPickReach) {
					screen.markHeld = static_cast<std::uint8_t>(m);
					screen.markDragged = true;
					screen.button = static_cast<std::uint8_t>(m);
					screen.markAt = screen.marks[static_cast<std::size_t>(m)];
					return {};
				}
			}
		}
		if (screen.markHeld && mouse.held) {
			screen.markAt = onScreen(fx, fy);
			return {};
		}
	}
	if (screen.markHeld && screen.markDragged && !mouse.held) {
		return dropped(screen);
	}
	if (screen.markHeld) {
		const int dx = (input::has(pressed, Action::Right) ? kKeyMove : 0) - (input::has(pressed, Action::Left) ? kKeyMove : 0);
		const int dy = (input::has(pressed, Action::Down) ? kKeyMove : 0) - (input::has(pressed, Action::Up) ? kKeyMove : 0);
		screen.markAt = moved(screen.markAt, dx, dy);
		return input::has(pressed, Action::Confirm) ? dropped(screen) : PoketchAsk{};
	}
	if (input::has(pressed, Action::Left)) {
		screen.button = static_cast<std::uint8_t>((screen.button + kMarks - 1) % kMarks);
	}
	if (input::has(pressed, Action::Right)) {
		screen.button = static_cast<std::uint8_t>((screen.button + 1) % kMarks);
	}
	if (input::has(pressed, Action::Confirm) && screen.button < kMarks) {
		screen.markHeld = screen.button;
		screen.markDragged = false;
		screen.markAt = screen.marks[screen.button];
	}
	return {};
}

}  // namespace

AppPanel markingMapPanel() { return {markingMap, {}, nullptr, stepMap}; }

}  // namespace pt::apps::poketch_parts
