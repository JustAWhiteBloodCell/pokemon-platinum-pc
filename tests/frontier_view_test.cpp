// The Battle Frontier scenes' rooms (apps/play_frontier_view.h; frontier-scripts.md, The pictures) on layers built
// here.

#include "apps/play_frontier_view.h"
#include "rom_fixture.h"

using namespace pt;

namespace {

constexpr std::uint16_t kRed = 0x001F, kGreen = 0x03E0, kBlue = 0x7C00;
constexpr std::size_t kRowColors = 256, kTileBytes = 64;

// A 256 x 256 layer of tile 1, all colour 1, at the tiles `at` says and of the clear tile 0 elsewhere; palette 0's
// colour 1 is `color` and palette 1's is blue.
template <typename At>
apps::SceneLayerArt layerOf(std::uint16_t color, At at) {
	apps::SceneLayerArt out;
	out.screen.width = out.screen.height = 256;
	out.screen.kind = formats::g2d::Screen::kindAffine;
	for (unsigned y = 0; y < 32; ++y) {
		for (unsigned x = 0; x < 32; ++x) {
			out.screen.entries.push_back({.tile = static_cast<std::uint16_t>(at(x, y) ? 1 : 0)});
		}
	}
	out.tiles.bits = 8;
	out.tiles.data.assign(2 * kTileBytes, 0);
	std::fill(out.tiles.data.begin() + kTileBytes, out.tiles.data.end(), std::uint8_t{1});
	out.colors.assign(2 * kRowColors, 0);
	out.colors[1] = color;
	out.colors[kRowColors + 1] = kBlue;
	return out;
}

// Which of the three colours a pixel has, or 0 for black.
std::uint16_t colorAt(const render::Picture &p, std::size_t x, std::size_t y) {
	const std::uint8_t *rgba = &p.rgba[(y * p.extent.width + x) * render::kRgbaBytes];
	return static_cast<std::uint16_t>((rgba[0] != 0 ? kRed : 0) | (rgba[1] != 0 ? kGreen : 0) |
									  (rgba[2] != 0 ? kBlue : 0));
}

// The first layer covers all, the second its left half.
apps::SceneRoomArt room() {
	apps::SceneRoomArt art;
	art.layers[0] = layerOf(kRed, [](unsigned, unsigned) { return true; });
	art.layers[1] = layerOf(kGreen, [](unsigned x, unsigned) { return x < 16; });
	return art;
}

constexpr std::uint8_t kPlain = 5, kFirstInFront = 3, kSecondHidden = 10;

void order() {
	const apps::SceneRoomArt art = room();
	const formats::frontier::Scene row;
	const render::Picture plain = apps::scenePicture(art, row, kPlain, {});
	PT_CHECK(colorAt(plain, 0, 0) == kGreen && colorAt(plain, 200, 0) == kRed);
	PT_CHECK(colorAt(apps::scenePicture(art, row, kFirstInFront, {}), 0, 0) == kRed);
	PT_CHECK(colorAt(apps::scenePicture(art, row, kSecondHidden, {}), 0, 0) == kRed);
}

void camera() {
	const apps::SceneRoomArt art = room();
	formats::frontier::Scene row;
	const apps::RoomView view{.cameraX = -64, .cameraY = -80, .backY = 0, .tint = {}};
	PT_CHECK(colorAt(apps::scenePicture(art, row, kPlain, view), 0, 0) == kGreen);  // a row that does not scroll
	row.cameraScrolls = true;
	const render::Picture first = apps::scenePicture(art, row, kPlain, view);
	PT_CHECK(colorAt(first, 0, 0) == kGreen && colorAt(first, 130, 0) == 0 && colorAt(first, 130, 80) == kRed);
	row.backFollows = true;
	const render::Picture both = apps::scenePicture(art, row, kPlain, view);
	PT_CHECK(colorAt(both, 63, 100) == 0 && colorAt(both, 64, 79) == 0);  // outside both: black, no wrap
	PT_CHECK(colorAt(both, 64, 80) == kGreen && colorAt(both, 192, 80) == kRed);
	// 103 31's y takes the second layer's end up the screen.
	const apps::RoomView lowered{.cameraX = 0, .cameraY = 0, .backY = 100, .tint = {}};
	const render::Picture down = apps::scenePicture(art, {}, kPlain, lowered);
	PT_CHECK(colorAt(down, 0, 155) == kGreen && colorAt(down, 0, 156) == kRed);
}

// 76's shake moves the camera's point.
void shake() {
	frontier::State state;
	state.cameraX = 10;
	state.cameraY = -20;
	state.shake.emplace();
	state.shake->x = 2;
	state.shake->y = -3;
	const apps::RoomView view = apps::roomView(state);
	PT_CHECK(view.cameraX == 12 && view.cameraY == -23);
}

// 103 30's rectangle, tiles 3-28 across and 10-20 down, in the palette given, on the first layer only.
void tint() {
	apps::SceneRoomArt art = room();
	art.layers[1].reset();
	const render::Picture p = apps::scenePicture(art, {}, kPlain, {.cameraX = 0, .cameraY = 0, .backY = 0, .tint = 1});
	PT_CHECK(colorAt(p, 24, 80) == kBlue && colorAt(p, 231, 167) == kBlue);
	PT_CHECK(colorAt(p, 23, 80) == kRed && colorAt(p, 24, 79) == kRed && colorAt(p, 232, 167) == kRed &&
			 colorAt(p, 231, 168) == kRed);
}

}  // namespace

int main() {
	order();
	camera();
	tint();
	shake();
	return test::finish("frontier_view_test");
}
