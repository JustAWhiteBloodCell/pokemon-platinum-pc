#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "apps/play_drawing.h"
#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "render/renderer.h"

// The sign with a place's name that slides in at the top left on entering it (docs/re/place-sign.md). A picture only:
// nothing in the simulation reads it.
namespace pt::apps {

inline constexpr const char *kSignArchive = "arc/area_win_gra.narc";
inline constexpr std::size_t kSignPictures = 9;
inline constexpr std::int32_t kSignWide = 136, kSignTall = 40;  // pixels, its shadow included

// A zone's place, which names it, and its sign: 0 for none, else the picture's number plus 1.
struct ZonePlace {
	std::uint8_t place = 0, sign = 0;
	bool inside = false;  // a room: a warp into it brings no sign
	bool operator==(const ZonePlace &) const = default;
};

// Which sign is up, and since when.
struct SignShow {
	std::optional<std::uint8_t> last;   // the place the player was in
	std::optional<ZonePlace> up, next;  // the one shown, and the one after it
	std::uint32_t age = 0;              // frames since `up` came
	std::uint32_t nextAge = 0;          // the age `next` comes at
	std::uint32_t leaves = 0;           // the age it starts out at
};
// How the player came to be in a zone on a frame.
enum class SignEntry : std::uint8_t {
	Walk,    // on foot, a script's walk too, or not at all: only another place brings its sign
	Warp,    // a warp's arrival begins: any place but a room does
	Script,  // a script puts the player elsewhere (190): none does
};
// `arrives`: a warp's arrival begins. `scripted`: a script runs. `leapt`: the player's tile is farther than a walk goes.
[[nodiscard]] SignEntry signEntry(bool arrives, bool scripted, bool leapt);
// A warp's sign has slid this many frames when the picture comes back: outdoors, and elsewhere.
inline constexpr std::uint32_t kOutdoorsLead = 16, kArrivalLead = 10;
// One frame in a zone of `now`. A sign that comes while one is up waits until that one, sent out early, has gone.
// `lead`: the frames a new sign has slid already.
void step(SignShow &show, ZonePlace now, SignEntry entry, std::uint32_t lead = 0);
// How far the sign's top is from its place: 0 when it is all in, -kSignTall when it is gone.
[[nodiscard]] std::int32_t signShift(const SignShow &show);

class PlaceSign {
	// A key only the class can make: its factory constructs through make_unique, which needs a public constructor.
	struct Made {
		explicit Made() = default;
	};

public:
	explicit PlaceSign(Made) {}
	[[nodiscard]] static rom::Result<std::unique_ptr<PlaceSign>> create(const rom::Image &image, const fs::Tree &tree);
	// The sign over the picture of `field`; none when none is up. `scripted`: a script runs.
	[[nodiscard]] rom::Result<std::optional<PlayDrawing::Overlay>> overlay(render::Renderer &renderer,
																		   const sim::FieldState &field, bool scripted);
	// The sign of `place` as a picture, clear round it.
	[[nodiscard]] render::Picture picture(ZonePlace place) const;
	void pictureEnded() { gone_ = std::exchange(leaving_, nullptr); }

private:
	struct Art {
		formats::g2d::Tiles tiles;
		formats::g2d::Palettes colors;
	};
	std::vector<ZonePlace> zones_;
	std::array<Art, kSignPictures> art_;
	formats::Font font_;
	std::vector<formats::Message> names_;
	SignShow show_;
	std::optional<std::uint64_t> frame_;
	bool arriving_ = false;  // a warp's arrival was on at frame_
	std::array<std::int32_t, 2> tile_{};  // the player's at frame_
	std::optional<ZonePlace> drawn_;  // what texture_ shows
	std::shared_ptr<const render::Texture> texture_, leaving_, gone_;
};

}  // namespace pt::apps
