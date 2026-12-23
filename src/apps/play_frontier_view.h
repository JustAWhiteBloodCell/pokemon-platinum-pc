#pragma once

#include <array>
#include <optional>

#include <map>
#include <memory>

#include "apps/play.h"
#include "formats/frontier_script.h"
#include "formats/g2d.h"
#include "frontier/state.h"
#include "fs/tree.h"
#include "render/types.h"
#include "rom/rom.h"

// The picture of a Battle Frontier scene (frontier-scripts.md, The pictures): its room's background layers.
namespace pt::apps {

inline constexpr const char *kSceneBackgrounds = "resource/eng/frontier_graphic/frontier_bg.narc";

// One layer of a room: an extended affine screen of 8-bit tiles, each entry's palette a row of 256 colours.
struct SceneLayerArt {
	formats::g2d::Screen screen;
	formats::g2d::Tiles tiles;
	std::vector<std::uint16_t> colors;
};
struct SceneRoomArt {
	std::array<std::optional<SceneLayerArt>, formats::frontier::kSceneLayers> layers;
};
[[nodiscard]] rom::Result<SceneRoomArt> readSceneRoom(const fs::Tree &tree, const formats::frontier::Scene &scene);

// Where a layer shows: the layer's pixel at the screen's top left, and its priority, the lower in front.
struct LayerPlace {
	std::int32_t x = 0, y = 0;
	std::uint8_t priority = 0;
	bool shown = true;
};

// The room: black where no layer has a pixel, then the layers from the back, each clear outside its screen (the
// game's layers do not wrap); with `tint`, 103 30's rectangle of the first layer in that palette.
[[nodiscard]] render::Picture roomPicture(const SceneRoomArt &art,
										  const std::array<LayerPlace, formats::frontier::kSceneLayers> &places,
										  std::optional<std::uint8_t> tint = std::nullopt);

// What of the scene's state places its room (frontier::State): the camera's point with 76's shake, 103 31's y of
// the second layer and 103 30's palette.
struct RoomView {
	std::int32_t cameraX = 0, cameraY = 0;
	std::uint8_t backY = 0;
	std::optional<std::uint8_t> tint;
};
[[nodiscard]] RoomView roomView(const frontier::State &state);
// The layers' places for scene `k` of row `row`: the first layer is the game's BG3, the second its BG2, at the
// priorities and with the second shown or hidden as the scene's start sets them; the first follows the camera when the
// row says so, the second too when the row says so, and the second is `backY` further down.
[[nodiscard]] std::array<LayerPlace, formats::frontier::kSceneLayers> roomPlaces(const formats::frontier::Scene &row,
																				  std::uint8_t k, const RoomView &view);
// The room's picture with 103 30's rectangle of the first layer in palette `tint`.
[[nodiscard]] render::Picture scenePicture(const SceneRoomArt &art, const formats::frontier::Scene &row,
										   std::uint8_t k, const RoomView &view);

// The scene in play: while the field's scripts run a scene (ScriptState::frontier), its picture covers the field, under
// the message box. Each room is read when first shown, and a picture is made again only when it changes.
class FrontierScenePlay {
public:
	explicit FrontierScenePlay(const fs::Tree &tree) : tree_(tree) {}
	// The tree must outlive this.
	[[nodiscard]] rom::Result<std::optional<PlayDrawing::Overlay>> overlay(render::Renderer &renderer, const Game &game);
	void pictureEnded();
	void forget();

private:
	const fs::Tree &tree_;
	std::map<std::uint8_t, SceneRoomArt> rooms_;
	std::optional<std::vector<std::uint8_t>> shown_;  // the picture's pixels, to know when it changes
	std::shared_ptr<const render::Texture> texture_;
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
};

}  // namespace pt::apps
