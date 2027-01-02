#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "formats/g2d.h"
#include "formats/model_texture.h"

// The flat pictures a move shows beside its particles: claws, a bone, an eye (docs/design/move-pictures.md, Flat
// pictures). Commands 73 to 80 load them; each kind of 78 has a way of its own. A pass is one of the script's, two frames.
namespace pt::apps {

// The members of wazaeffect/effectclact a 78 names.
struct FlatFiles {
	std::uint16_t tiles = 0, colours = 0, cells = 0, sequences = 0;
	auto operator<=>(const FlatFiles &) const = default;
};
struct FlatArt {
	std::vector<std::shared_ptr<const formats::Image>> cells;  // squares, a cell's (0, 0) at their middle
	formats::g2d::Animations animations;
};

enum class FlatKind : std::uint8_t {
	String = 1, Spoons = 2, Cups = 3, Grows = 4, Returns = 6, Eyes = 7, Searches = 8, Aims = 9, Swells = 10, Stares = 11, Bubbles = 12, Ball = 13, Flames = 15, Claps = 18, Beckons = 19,
	Hands = 20, Paws = 21, Claws = 22, Roots = 23, Points = 26, Crack = 27,
	Wave = 255	// task 49's, with the picture of a 79
};
[[nodiscard]] std::optional<FlatKind> flatKindOf(std::int32_t number);	// a 78's; none: not drawn
[[nodiscard]] std::int32_t flatPasses(FlatKind kind);					// the script waits for them

struct FlatAim {
	std::array<std::int32_t, 2> user{}, target{};  // the middles of their pictures on the screen
	bool foe = false;							   // a foe's move
};
struct FlatLight {
	std::uint8_t own = 16, under = 0;  // sixteenths of its own light and of what it lies over, added
	bool operator==(const FlatLight &) const = default;
};
struct FlatShown {
	std::size_t sequence = 0;
	std::int32_t time = 0;	// into the sequence, in its own counts
	std::array<std::int32_t, 2> at{};
	std::uint32_t size = 256;  // of 256, about `at`
	std::uint32_t high = 0;	   // another height, or 0: as its size
	bool behind = false;	   // the Pokémon
	std::int32_t turn = 0;	   // of 65,536, clockwise
	bool mirrored = false;
	FlatLight light{};
	bool operator==(const FlatShown &) const = default;
};
// What is seen at a pass from the first one with a picture.
[[nodiscard]] std::vector<FlatShown> flatsAt(FlatKind kind, const FlatAim &aim, std::int32_t pass);
// How white all but the flat pictures is at a pass, of 16.
[[nodiscard]] std::uint8_t flashAt(FlatKind kind, std::int32_t pass);
// What the kind makes of its user at a pass.
struct FlatUser {
	std::uint32_t wide = 256, high = 256;  // of 256, about the middle of its picture
	bool onFoot = false;				   // or about its foot
	std::int32_t up = 0;				   // dots
	bool gone = false;					   // it stays so after the kind
	bool operator==(const FlatUser &) const = default;
};
[[nodiscard]] FlatUser userAt(FlatKind kind, std::int32_t pass);
// The cell a sequence shows at a time; none past the last, or where it has no frames.
[[nodiscard]] std::optional<std::size_t> cellAt(const formats::g2d::Animations &animations, std::size_t sequence, std::int32_t time);

// One 78 at a time, as the moves drawn have them.
class FlatPlay {
public:
	void start(FlatKind kind, const FlatAim &aim, std::shared_ptr<const FlatArt> art);
	void stop() { kind_.reset(); }
	void pass() { pass_ += kind_ ? 1 : 0; }
	[[nodiscard]] bool busy() const { return kind_ && pass_ < flatPasses(*kind_); }
	struct Picture {
		std::shared_ptr<const formats::Image> cell;
		FlatShown shown;
	};
	[[nodiscard]] std::vector<Picture> pictures() const;
	[[nodiscard]] FlatUser user() const { return kind_ ? userAt(*kind_, pass_ - kLead) : FlatUser{}; }
	[[nodiscard]] std::uint8_t flash() const { return kind_ ? flashAt(*kind_, pass_ - kLead) : std::uint8_t{0}; }

private:
	static constexpr std::int32_t kLead = 2;  // passes from the command to the first picture
	std::optional<FlatKind> kind_;
	FlatAim aim_;
	std::shared_ptr<const FlatArt> art_;
	std::int32_t pass_ = 0;
};

}  // namespace pt::apps
