#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "apps/play_drawing.h"
#include "assets/zone_camera.h"
#include "formats/g2d.h"
#include "fs/tree.h"
#include "render/renderer.h"
#include "sim/rng.h"

// The field's weather as a picture over the zone (docs/design/weather.md): fog, a layer and falling sprites, by the
// weather word. A picture only: it draws its own random numbers, and the simulation never sees it.
namespace pt::apps {

inline constexpr const char *kWeatherArchive = "data/weather_sys.narc";
inline constexpr std::size_t kWeathers = 31;

// The DS's fog: from `offset` in 32768ths of the depth, 32 steps of 0x400 >> slope each; its color (BGR555) thicker by
// the density table, whose entries rise by 4 of 128 from the one the level lets through. A level goes each `every`
// frames.
struct WeatherFog {
	std::uint8_t slope = 0;
	std::uint16_t offset = 0, color = 0;
	std::uint8_t every = 1;
};
inline constexpr std::int32_t kNoFog = 127;  // the level with none; 0 is full
// How much of the fog's color covers a depth, 0 to 1, at `level`.
[[nodiscard]] float fogAt(const WeatherFog &fog, float depth, std::int32_t level);

// A layer blended over the picture: its row of the art, its sixteenths, the frames it comes in over, and its scroll in
// pixels a frame, still or against the ground.
struct WeatherLayer {
	std::uint8_t art = 0, share = 0, frames = 1;
	std::array<std::int8_t, 2> scroll{};
	bool ground = false;  // it moves with the ground
};

// How sprites are made: `number` each `gap` frames from `first` to `full`; the gap goes down by gapStep a making, the
// number up by numberStep every `makings`.
struct WeatherPace {
	std::uint8_t number = 0, gap = 0;
};
struct WeatherFall {
	std::uint8_t art = 0;
	WeatherPace first, full;
	std::uint8_t gapStep = 0, makings = 1, numberStep = 0;
	std::uint8_t atOnce = 0;  // made at the start when the weather is there from the first picture
};
struct WeatherLook {
	std::optional<WeatherFog> fog{};
	std::optional<WeatherLayer> layer{};
	std::optional<WeatherFall> fall{};
};
// Nothing for a word past the table.
[[nodiscard]] const WeatherLook &weatherLook(std::uint16_t weather);

// A sprite of the weather.
struct WeatherSprite {
	float x = 0, y = 0;    // of its centre, in the DS screen's pixels
	float dx = 0, dy = 0;  // a frame
	std::uint8_t picture = 0;
	std::uint16_t age = 0, life = 0;  // frames; gone at `life`
	bool splashes = false;            // a drop that shows its splash at the end
};
inline constexpr std::size_t kMostWeatherSprites = 48;

// The weather's running state: which is up, how far it has come, and its sprites.
struct WeatherShow {
	std::uint16_t shown = 0, wanted = 0;
	bool going = false;
	std::int32_t level = kNoFog;  // of the fog
	std::uint32_t frame = 0;      // since `shown` began
	float layer = 0;              // 0 to 1 of its share
	WeatherPace pace;
	std::uint32_t wait = 0, made = 0, gust = 0;
	std::array<float, 2> scrolled{};
	std::vector<WeatherSprite> sprites;
	sim::Lcg rng{1};
};
// The weather `word` is there at once, as after a warp.
void begin(WeatherShow &show, std::uint16_t word);
// One frame: toward `word`, the ground having moved on the screen by `ground` pixels.
void step(WeatherShow &show, std::uint16_t word, std::array<float, 2> ground);

class WeatherView {
	// A key only the class can make: its factory constructs through make_unique, which needs a public constructor.
	struct Made {
		explicit Made() = default;
	};

public:
	WeatherView(Made, const fs::Tree &tree) : tree_(tree) {}
	[[nodiscard]] static rom::Result<std::unique_ptr<WeatherView>> create(const fs::Tree &tree);
	// The weather over the field's picture this frame, seen by `camera` at `focus`; none when nothing shows. After a
	// warp, seen by the focus's jump, the new weather is there at once.
	[[nodiscard]] rom::Result<std::optional<PlayDrawing::Overlay>> overlay(render::Renderer &renderer, std::uint16_t word,
																		   std::uint64_t frame,
																		   const assets::FieldCamera &camera,
																		   std::array<float, 3> focus);
	void pictureEnded() { gone_ = std::exchange(leaving_, {}); }

private:
	struct Sheet {
		formats::g2d::Tiles tiles;
		formats::g2d::Palettes colors;
		std::optional<formats::g2d::Cells> cells;    // of sprites
		std::optional<formats::g2d::Screen> screen;  // of a layer
	};
	rom::Result<const Sheet *> sprites(std::uint8_t art);
	rom::Result<const render::Picture *> layer(std::uint8_t art);
	rom::Result<Sheet> read(std::uint32_t tiles, std::uint32_t colors) const;

	const fs::Tree &tree_;
	WeatherShow show_;
	std::uint64_t frame_ = 0;
	std::optional<std::array<float, 3>> focus_;  // the last
	std::array<std::optional<Sheet>, 10> sprites_;
	std::array<std::optional<render::Picture>, 11> layers_;
	std::shared_ptr<const render::Texture> texture_;
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
};

}  // namespace pt::apps
