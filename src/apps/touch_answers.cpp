#include "apps/touch_answers.h"

#include <string>
#include <utility>

#include "apps/menu_draw.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;
namespace g2d = formats::g2d;

constexpr const char *kArchive = "graphic/touch_subwindow.narc";
// A button's next frame is two members on.
constexpr std::size_t kColors = 0, kTiles = 1, kFirstAnswer = 2, kAnswerStep = 2;

template <typename T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(bytes.error());
	if (!out) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

}  // namespace

Result<TouchAnswers> readTouchAnswers(const fs::Tree &tree) {
	TouchAnswers art;
	auto tiles = member(tree, kTiles, g2d::readTiles);
	auto colors = tiles ? member(tree, kColors, g2d::readPalettes) : std::unexpected(tiles.error());
	if (!colors) {
		return std::unexpected(colors.error());
	}
	if (colors->colors.size() < art.frames.size() * kRowColors) {
		return std::unexpected(Error{std::string(kArchive) + ": fewer than two rows of colours"});
	}
	art.tiles = std::move(*tiles);
	art.colors = std::move(colors->colors);
	for (std::size_t b = 0; b < art.frames.size(); ++b) {
		for (std::size_t f = 0; f < art.frames[b].size(); ++f) {
			auto screen = member(tree, kFirstAnswer + b + kAnswerStep * f, g2d::readScreen);
			if (!screen) {
				return std::unexpected(screen.error());
			}
			for (g2d::ScreenEntry &e : screen->entries) {
				e.palette = static_cast<std::uint8_t>(b);  // the box gives YES its first row and NO its second
			}
			art.frames[b][f] = std::move(*screen);
		}
	}
	return art;
}

void drawTouchAnswer(render::Picture &out, const TouchAnswers &art, std::size_t answer, std::size_t frame,
					 std::int64_t x, std::int64_t y) {
	const g2d::Screen &shown = art.frames.at(answer).at(frame);
	const std::size_t bytes = std::size_t{shown.width} * shown.height * render::kRgbaBytes;
	render::Picture button{{shown.width, shown.height}, std::vector<std::uint8_t>(bytes)};
	drawLayer(button, shown, art.tiles, art.colors);
	pasteOpaque(out, button, x, y);
}

}  // namespace pt::apps
