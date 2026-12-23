#include "apps/play_frontier_view.h"

#include <algorithm>
#include <format>
#include <numeric>

#include "apps/menu_draw.h"

namespace pt::apps {

namespace {

using rom::Error;

constexpr unsigned kTileSize = 8;
constexpr std::size_t kRowColors = 256;  // an extended palette's row
constexpr std::uint16_t kBackdrop = 0;   // black (tools/harness/frontier_scene_rooms.py)
constexpr std::size_t kFirst = 0, kSecond = 1;

// The layers' priorities (BG3, BG2) and whether the second shows: as the scene's display starts, and as some scenes'
// start hooks set them (frontier-scripts.md, The pictures; tools/harness/frontier_scene_rooms.py reads the registers).
struct Display {
	std::uint8_t first = 3, second = 1;
	bool secondShown = true;
};
struct SceneDisplay {
	std::uint8_t scene = 0;
	Display set;
};
constexpr std::array<SceneDisplay, 4> kHookDisplays{
	{{3, {2, 3, true}}, {10, {3, 2, false}}, {12, {3, 2, true}}, {16, {3, 2, false}}}};

// 103 30's rectangle of the first layer's screen, in tiles (frontier-factory.md, 103's cases).
struct TileRect {
	unsigned x = 0, y = 0, width = 0, height = 0;
	bool has(unsigned tx, unsigned ty) const { return tx >= x && tx < x + width && ty >= y && ty < y + height; }
};
constexpr TileRect kTinted{3, 10, 26, 11};

template <typename T>
rom::Result<T> backgroundMember(const fs::Tree &tree, std::size_t n,
								rom::Result<T> (*read)(std::span<const std::uint8_t>)) {
	auto bytes = tree.member(kSceneBackgrounds, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::format("{} member {}: {}", kSceneBackgrounds, n, out.error().message)});
	}
	return out;
}

// The layer's pixels over the picture, the screen's (x, y) at the picture's top left; `tint` the palette of the tiles
// in kTinted.
void drawRoomLayer(render::Picture &out, const SceneLayerArt &layer, std::int32_t x0, std::int32_t y0,
				   std::optional<std::uint8_t> tint) {
	const std::int64_t width = layer.screen.width, height = layer.screen.height;
	for (std::uint32_t y = 0; y < out.extent.height; ++y) {
		const std::int64_t sy = std::int64_t{y0} + y;
		if (sy < 0 || sy >= height) {
			continue;
		}
		for (std::uint32_t x = 0; x < out.extent.width; ++x) {
			const std::int64_t sx = std::int64_t{x0} + x;
			if (sx < 0 || sx >= width) {
				continue;
			}
			const auto tx = static_cast<unsigned>(sx / kTileSize), ty = static_cast<unsigned>(sy / kTileSize);
			const formats::g2d::ScreenEntry &e = layer.screen.at(tx, ty);
			const std::uint8_t palette = tint && kTinted.has(tx, ty) ? *tint : e.palette;
			const auto px = static_cast<unsigned>(sx % kTileSize), py = static_cast<unsigned>(sy % kTileSize);
			const std::uint8_t v = layer.tiles.pixel(e.tile, e.flipX ? kTileSize - 1 - px : px,
													 e.flipY ? kTileSize - 1 - py : py);
			const std::size_t c = std::size_t{palette} * kRowColors + v;
			if (v != 0 && c < layer.colors.size()) {
				putPixel15(out, x, y, layer.colors[c]);
			}
		}
	}
}

}  // namespace

rom::Result<SceneRoomArt> readSceneRoom(const fs::Tree &tree, const formats::frontier::Scene &scene) {
	SceneRoomArt out;
	for (std::size_t n = 0; n < scene.layers.size(); ++n) {
		if (!scene.layers[n]) {
			continue;
		}
		const formats::frontier::SceneLayer &l = *scene.layers[n];
		auto screen = backgroundMember<formats::g2d::Screen>(tree, l.screen, formats::g2d::readScreen);
		auto tiles = screen ? backgroundMember<formats::g2d::Tiles>(tree, l.tiles, formats::g2d::readTiles)
							: std::unexpected(screen.error());
		auto colors = tiles ? backgroundMember<formats::g2d::Palettes>(tree, l.colors, formats::g2d::readPalettes)
							: std::unexpected(tiles.error());
		if (colors && (screen->kind == formats::g2d::Screen::kindBytes || tiles->bits != 8 || !colors->extended)) {
			colors = std::unexpected(Error{"not a screen of 8-bit tiles and extended colours"});
		}
		if (!colors) {
			return std::unexpected(Error{std::format("the room's layer {}: {}", n, colors.error().message)});
		}
		out.layers[n] = SceneLayerArt{std::move(*screen), std::move(*tiles), std::move(colors->colors)};
	}
	return out;
}

render::Picture roomPicture(const SceneRoomArt &art,
							const std::array<LayerPlace, formats::frontier::kSceneLayers> &places,
							std::optional<std::uint8_t> tint) {
	render::Picture out{{kScreenWidth, kScreenHeight}, {}};
	out.rgba.assign(std::size_t{kScreenWidth} * kScreenHeight * render::kRgbaBytes, 0);
	for (std::uint32_t y = 0; y < kScreenHeight; ++y) {
		for (std::uint32_t x = 0; x < kScreenWidth; ++x) {
			putPixel15(out, x, y, kBackdrop);
		}
	}
	std::array<std::size_t, formats::frontier::kSceneLayers> order{};
	std::iota(order.begin(), order.end(), 0);
	// The back first: the higher priority, and of equal ones the later layer.
	std::ranges::sort(order, [&](std::size_t a, std::size_t b) {
		return places[a].priority != places[b].priority ? places[a].priority > places[b].priority : a > b;
	});
	for (const std::size_t n : order) {
		if (art.layers[n]) {
			if (places[n].shown) {
				drawRoomLayer(out, *art.layers[n], places[n].x, places[n].y, n == kFirst ? tint : std::nullopt);
			}
		}
	}
	return out;
}

std::array<LayerPlace, formats::frontier::kSceneLayers> roomPlaces(const formats::frontier::Scene &row,
																   std::uint8_t k, const RoomView &view) {
	Display d;
	if (const auto *hooked = std::ranges::find(kHookDisplays, k, &SceneDisplay::scene); hooked != kHookDisplays.end()) {
		d = hooked->set;
	}
	std::array<LayerPlace, formats::frontier::kSceneLayers> out{};
	out[kFirst].priority = d.first;
	out[kSecond].priority = d.second;
	out[kSecond].shown = d.secondShown;
	if (row.cameraScrolls) {
		out[kFirst].x = view.cameraX;
		out[kFirst].y = view.cameraY;
		if (row.backFollows) {
			out[kSecond].x = view.cameraX;
			out[kSecond].y = view.cameraY;
		}
	}
	out[kSecond].y += view.backY;
	return out;
}

RoomView roomView(const frontier::State &state) {
	const frontier::Shake still;
	const frontier::Shake &shake = state.shake ? *state.shake : still;
	return {state.cameraX + shake.x, state.cameraY + shake.y, state.backY, state.tint};
}

render::Picture scenePicture(const SceneRoomArt &art, const formats::frontier::Scene &row, std::uint8_t k,
							 const RoomView &view) {
	return roomPicture(art, roomPlaces(row, k, view), view.tint);
}

rom::Result<std::optional<PlayDrawing::Overlay>> FrontierScenePlay::overlay(render::Renderer &renderer,
																			  const Game &game) {
	const std::optional<frontier::State> &scene = game.scripts().frontier;
	if (!scene || !scene->started) {
		shown_.reset();
		if (texture_) {
			leaving_.push_back(std::move(texture_));
		}
		return std::optional<PlayDrawing::Overlay>{};
	}
	const auto &scenes = game.frontierData().scenes;
	if (scene->scene >= scenes.size()) {
		return std::unexpected(Error{std::format("no Battle Frontier scene {}", scene->scene)});
	}
	auto room = rooms_.find(scene->scene);
	if (room == rooms_.end()) {
		auto read = readSceneRoom(tree_, scenes[scene->scene]);
		if (!read) {
			return std::unexpected(Error{std::format("Battle Frontier scene {}: {}", scene->scene, read.error().message)});
		}
		room = rooms_.emplace(scene->scene, std::move(*read)).first;
	}
	render::Picture picture = scenePicture(room->second, scenes[scene->scene], scene->scene, roomView(*scene));
	if (!texture_ || shown_ != picture.rgba) {
		auto made = renderer.makeTexture(picture, {render::Filter::Nearest, true});
		if (!made) {
			return std::unexpected(Error{"the Battle Frontier's scene: " + made.error().message});
		}
		if (texture_) {
			leaving_.push_back(std::move(texture_));
		}
		texture_ = std::make_shared<const render::Texture>(std::move(*made));
		shown_ = std::move(picture.rgba);
	}
	return std::optional(PlayDrawing::Overlay{
		{0, 0}, {static_cast<float>(kScreenWidth), static_cast<float>(kScreenHeight)}, texture_.get()});
}

void FrontierScenePlay::pictureEnded() { gone_ = std::exchange(leaving_, {}); }

void FrontierScenePlay::forget() {
	texture_.reset();
	shown_.reset();
	leaving_.clear();
	gone_.clear();
}

}  // namespace pt::apps
