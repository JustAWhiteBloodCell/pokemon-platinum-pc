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

// The field's weather as a picture over the zone (docs/design/weather.md): a layer and falling sprites, by the
// weather word, and the fog for the zone's drawing. A picture only: it draws its own random numbers, and the simulation never sees it.
namespace pt::apps {

inline constexpr const char *kWeatherArchive = "data/weather_sys.narc";
inline constexpr std::size_t kWeathers = 31;

// The DS's fog: from `offset` in 32768ths of the depth, 32 steps of 0x400 >> slope each; its color (BGR555) thicker by
// the density table, whose entries rise by 4 of 128 from the one the level lets through. A level comes each `every`
// steps and goes each `out`.
struct WeatherFog {
	std::uint8_t slope = 0;
	std::uint16_t offset = 0, color = 0;
	std::uint8_t every = 1, out = 1;
};
inline constexpr std::int32_t kNoFog = 127;  // the level with none; 0 is full
// As the renderer draws it, at `level`.
[[nodiscard]] render::Fog fogOf(const WeatherFog &fog, std::int32_t level);

// A layer blended over the picture: its row of the art, its sixteenths, the frames it comes in over, and its scroll in
// pixels a step, still or against the ground.
struct WeatherLayer {
	std::uint8_t art = 0, share = 0, frames = 1;
	std::array<float, 2> scroll{};
	bool ground = false;  // it moves with the ground
	bool behind = false;  // it lies behind the zone and shows where nothing is drawn, darker as it comes and goes
};

// A light that comes and goes by itself, a layer whose colors are added to the picture's.
enum class WeatherGlow { None, Lightning };
inline constexpr std::uint8_t kLightningArt = 4;
// Lightning's strength in hundredths of a sixteenth: up by `rise` for kFlashRise steps, down by `fall` a step to 0, and
// after `wait` steps there the next flash.
inline constexpr std::uint8_t kFlashRise = 2;
struct WeatherFlash {
	std::int32_t strength = 0, rise = 0, fall = 0;
	std::uint32_t rising = 0, wait = 0;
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
	WeatherGlow glow = WeatherGlow::None;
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
	std::uint8_t loading = 0;     // steps until it begins to come in
	float layer = 0;              // 0 to 1 of its share
	WeatherFlash flash;
	WeatherPace pace;
	std::uint32_t wait = 0, made = 0, gust = 0;
	std::array<float, 2> scrolled{};
	std::vector<WeatherSprite> sprites;
	sim::Lcg rng{1};
};
// The weather `word` is there at once, as after a warp.
void begin(WeatherShow &show, std::uint16_t word);
// The game's weather goes a step every second frame. Every number of it counted in frames here is in these steps.
inline constexpr std::uint64_t kWeatherStepFrames = 2;
// The steps from the end of the old weather, or from asking for one where there was none, to the first of the new one's.
inline constexpr std::uint8_t kWeatherLoadSteps = 15;
// One step, toward `word`.
void step(WeatherShow &show, std::uint16_t word);
// The ground has moved on the screen by `ground` pixels, and what stays over it does too.
void moveGround(WeatherShow &show, std::array<float, 2> ground);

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
	// What the zone's own drawing takes (PlayDrawing::setWeather), as of the last overlay(): the fog, and the layer behind
	// the zone. The texture is kept as the overlay's is.
	[[nodiscard]] std::optional<render::Fog> fog() const;
	[[nodiscard]] const render::Texture *behind() const { return behind_.get(); }
	// The light over the field, under overlay()'s picture; none when it is dark. Kept as the overlay is.
	[[nodiscard]] std::optional<PlayDrawing::Overlay> light() const;
	const WeatherShow &show() const { return show_; }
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
	rom::Result<void> makeBehind(render::Renderer &renderer);
	rom::Result<void> makeLight(render::Renderer &renderer);
	rom::Result<Sheet> read(std::uint32_t tiles, std::uint32_t colors) const;

	const fs::Tree &tree_;
	WeatherShow show_;
	std::uint64_t frame_ = 0;
	std::optional<std::array<float, 3>> focus_;  // the last
	std::array<std::optional<Sheet>, 10> sprites_;
	std::array<std::optional<render::Picture>, 11> layers_;
	std::shared_ptr<const render::Texture> texture_, behind_, light_;
	std::array<std::uint8_t, 2> behindMade_{};  // the row of the art and the sixteenths of behind_
	std::uint8_t lightMade_ = 0;                 // the sixteenths of light_
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
};

}  // namespace pt::apps
