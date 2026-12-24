#pragma once

// What the player is told when play meets something that is not made yet (docs/design/play.md, After an error): a line
// over the picture for a moment, once for each error, and the whole reason on stderr.

#include <cstdint>
#include <deque>
#include <map>
#include <utility>
#include <string>
#include <string_view>
#include <vector>

#include "formats/text.h"
#include "fs/tree.h"
#include "render/renderer.h"
#include "render/types.h"
#include "rom/rom.h"

namespace pt::play {

// How play went on.
enum class WentOn : std::uint8_t {
	Here,        // from where the player stood
	Back,        // from the last place that worked
	LeftBattle,  // with the battle over
	LeftOut,     // with a part of the picture left out
};

inline constexpr std::uint64_t kNoticeNs = 4'000'000'000;  // the line's time on the screen
// An error that comes back sooner than this after it was last met is the same one still, and is not told again.
inline constexpr std::uint64_t kSameErrorNs = 10'000'000'000;
inline constexpr render::Extent kNoticeSize{256, 20};

[[nodiscard]] std::string_view noticeWords(WentOn how);
[[nodiscard]] render::Picture noticePicture(const formats::Font &font, std::string_view words);

class Notices {
public:
	[[nodiscard]] static rom::Result<Notices> create(const fs::Tree &tree);
	// An error met at host time `now` (platform::Window::now). True when it is told: not when it is the same one still.
	bool tell(const std::string &error, WentOn how, std::uint64_t now);
	[[nodiscard]] bool showing(std::uint64_t now) const { return !words_.empty() && now < until_; }
	// `scene` with the line over it while it shows, else as it is. It views this object until the next call. A line
	// that cannot be drawn is left out.
	[[nodiscard]] render::Scene over(render::Renderer &renderer, const render::Scene &scene, std::uint64_t now);
	// Lets go of the texture, before the renderer goes.
	void forget();

private:
	explicit Notices(formats::Font font) : font_(std::move(font)) {}

	formats::Font font_;
	std::map<std::string, std::uint64_t> met_;  // when each error was last met
	std::string_view words_;
	std::uint64_t until_ = 0;
	std::deque<render::Texture> textures_;  // one for each words drawn, kept until forget()
	std::map<std::string_view, std::size_t> textureOf_;
	std::vector<render::Vertex> vertices_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
};

}  // namespace pt::play
