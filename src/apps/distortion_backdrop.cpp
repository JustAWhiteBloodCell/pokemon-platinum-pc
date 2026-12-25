#include "apps/distortion_backdrop.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <span>
#include <string_view>
#include <utility>

#include "convert/g2d.h"

namespace pt::apps {

namespace {

constexpr std::string_view kArchive = "data/tw_arc_etc.narc";
constexpr std::uint32_t kTiles = 0, kColors = 1, kScreen = 2, kSpriteColors = 24;
constexpr std::array<std::uint32_t, 6> kSheets{6, 9, 12, 15, 18, 21};  // each a cell file, with its tiles after it
constexpr std::int64_t kStepFrames = 2;
constexpr std::uint32_t kHalfCell = 64;

// The colours go from the file's to these, a sixteenth a level.
using Color = std::array<std::int32_t, 3>;
constexpr Color kPictureDark{4, 4, 8}, kSpriteDark{6, 6, 8};
constexpr std::int32_t kSixteenths = 16;
// A level more for each 56/3 tiles above this one.
constexpr std::int32_t kLitTile = 65, kTilesPerThreeLevels = 56;

constexpr std::uint16_t kLastBattleZone = 582, kFasterFrom = 10, kBackwards = 13;
constexpr std::array<float, DistortionBackdrop::kCircles> kSpeeds{0.5f, 0.75f, 1, 1.25f}, kFaster{0.5f, 1.5f, 3, 5},
	kSlower{-2, -4.5f, -7, -12.5f};

struct Sprite {
	std::size_t sheet = 0, circle = 0;
	std::array<float, 2> center{};
	float radius = 0, start = 0;  // the place on the circle at the start, in degrees clockwise from the right
	float rest = 90;              // how far the picture is turned at 0 degrees
	float size = 1;
};
constexpr std::array<float, 2> kCenter{128, 128}, kOuterCenter{128, 108};
constexpr std::array<Sprite, DistortionBackdrop::kSprites> kSpritesFarFirst{{
	{4, 0, kCenter, 0, 0},
	{3, 1, kCenter, 42, 135},
	{2, 1, kCenter, 42, 315},
	{1, 2, kCenter, 60, 180},
	{0, 2, kCenter, 60, 0},
	{5, 3, kOuterCenter, 104, 270, 135, 2},
	{5, 3, kOuterCenter, 104, 90, 135, 2},
	{5, 3, kOuterCenter, 104, 180, 135, 2},
	{5, 3, kOuterCenter, 104, 0, 135, 2},
}};

formats::g2d::Palettes darker(formats::g2d::Palettes from, const Color &dark, std::size_t level) {
	constexpr unsigned kBits = 5, kMask = 31;
	for (std::uint16_t &color : from.colors) {
		unsigned out = 0;
		for (unsigned c = 0; c < dark.size(); ++c) {
			const auto was = static_cast<std::int32_t>(unsigned{color} >> (c * kBits) & kMask);
			const std::int32_t way = (dark[c] - was) * static_cast<std::int32_t>(level);
			// Rounded down, below 0 too, as the game does.
			const std::int32_t now = was + (way >= 0 ? way / kSixteenths : -((-way + kSixteenths - 1) / kSixteenths));
			out |= static_cast<unsigned>(now) << (c * kBits);
		}
		color = static_cast<std::uint16_t>(out);
	}
	return from;
}

template <class T>
rom::Result<T> read(const fs::Tree &tree, std::uint32_t member, rom::Result<T> (*reader)(rom::Bytes)) {
	auto file = tree.member(kArchive, member);
	auto made = file ? reader(*file) : rom::Result<T>(std::unexpected(file.error()));
	if (!made) {
		return std::unexpected(rom::Error{"behind the Distortion World: " + made.error().message});
	}
	return made;
}

ScreenCorners cornersOf(const Sprite &sprite, float turned) {
	constexpr float kDegree = std::numbers::pi_v<float> / 180;
	const float along = (sprite.start + turned) * kDegree, turn = along + sprite.rest * kDegree;
	const float x = sprite.center[0] + sprite.radius * std::cos(along);
	const float y = sprite.center[1] + sprite.radius * std::sin(along);
	const float half = static_cast<float>(kHalfCell) * sprite.size, c = std::cos(turn) * half, s = std::sin(turn) * half;
	return {{{x - c + s, y - s - c}, {x + c + s, y + s - c}, {x + c - s, y + s + c}, {x - c - s, y - s + c}}};
}

}  // namespace

rom::Result<std::unique_ptr<DistortionBackdrop>> DistortionBackdrop::create(const fs::Tree &tree) {
	namespace g2d = formats::g2d;
	auto made = std::make_unique<DistortionBackdrop>(Made{});
	auto screen = read(tree, kScreen, g2d::readScreen);
	auto tiles = screen ? read(tree, kTiles, g2d::readTiles) : std::unexpected(screen.error());
	auto colors = tiles ? read(tree, kColors, g2d::readPalettes) : std::unexpected(tiles.error());
	auto spriteColors = colors ? read(tree, kSpriteColors, g2d::readPalettes) : std::unexpected(colors.error());
	if (!spriteColors) {
		return std::unexpected(spriteColors.error());
	}
	made->screen_ = std::move(*screen);
	made->tiles_ = std::move(*tiles);
	made->colors_ = std::move(*colors);
	made->spriteColors_ = std::move(*spriteColors);
	for (const std::uint32_t member : kSheets) {
		auto cells = read(tree, member, g2d::readCells);
		auto pixels = cells ? read(tree, member + 1, g2d::readTiles) : std::unexpected(cells.error());
		if (!pixels) {
			return std::unexpected(pixels.error());
		}
		made->sheets_.push_back({std::move(*pixels), std::move(*cells)});
	}
	return made;
}

std::size_t DistortionBackdrop::level(std::uint16_t zone, const Look &look) {
	constexpr auto kMost = static_cast<std::int32_t>(kLevels) - 1;
	return zone == kLastBattleZone && look.story == kBackwards
			   ? kLevels - 1
			   : static_cast<std::size_t>(std::clamp((look.tile - kLitTile) * 3 / kTilesPerThreeLevels, 0, kMost));
}

std::array<float, DistortionBackdrop::kCircles> DistortionBackdrop::speeds(std::uint16_t zone, const Look &look) {
	std::array<float, kCircles> out = kSpeeds;
	if (zone == kLastBattleZone && look.story >= kFasterFrom && look.story <= kBackwards) {
		const auto &change = look.story == kBackwards ? kSlower : kFaster;
		std::ranges::transform(out, change, out.begin(), std::plus{});
	}
	return out;
}

rom::Result<void> DistortionBackdrop::make(render::Renderer &renderer, std::size_t level) {
	std::vector<render::Texture> textures;
	const auto add = [&](const rom::Result<formats::Image> &image) -> rom::Result<void> {
		if (!image) {
			return std::unexpected(rom::Error{"behind the Distortion World: " + image.error().message});
		}
		auto texture = renderer.makeTexture({{image->width, image->height}, image->rgba}, {render::Filter::Nearest, true});
		if (!texture) {
			return std::unexpected(rom::Error{"behind the Distortion World: " + texture.error().message});
		}
		textures.push_back(std::move(*texture));
		return {};
	};
	if (auto added = add(convert::screenImage(screen_, tiles_, darker(colors_, kPictureDark, level))); !added) {
		return added;
	}
	const formats::g2d::Palettes sprites = darker(spriteColors_, kSpriteDark, level);
	for (const Sheet &sheet : sheets_) {
		if (auto added = add(convert::cellImage(sheet.cells, 0, sheet.tiles, sprites, {0, 0, kHalfCell})); !added) {
			return added;
		}
	}
	made_[level] = std::move(textures);
	return {};
}

rom::Result<std::vector<DistortionBackdrop::Shown>> DistortionBackdrop::shown(render::Renderer &renderer, std::uint16_t zone,
																			  const Look &look, std::uint64_t frame) {
	const std::size_t dark = level(zone, look);
	if (made_[dark].empty()) {
		if (auto done = make(renderer, dark); !done) {
			return std::unexpected(done.error());
		}
	}
	const auto step = static_cast<std::int64_t>(frame) / kStepFrames;
	if (zone_ != zone) {
		// The speeds are set as a zone is put up; the variable alone changes none.
		speeds_ = speeds(zone, look);
		step_ = zone_ ? step_ : step;
		zone_ = zone;
	}
	constexpr float kWhole = 360;
	for (std::size_t i = 0; i < kCircles; ++i) {
		turned_[i] = std::fmod(turned_[i] + speeds_[i] * static_cast<float>(step - step_), kWhole);
	}
	step_ = step;
	const std::vector<render::Texture> &textures = made_[dark];
	const auto width = static_cast<float>(screen_.width), height = static_cast<float>(screen_.height);
	std::vector<Shown> out{{&textures.front(), {{{0, 0}, {width, 0}, {width, height}, {0, height}}}}};
	for (const Sprite &sprite : kSpritesFarFirst) {
		out.push_back({&textures[1 + sprite.sheet], cornersOf(sprite, turned_[sprite.circle])});
	}
	return out;
}

}  // namespace pt::apps
