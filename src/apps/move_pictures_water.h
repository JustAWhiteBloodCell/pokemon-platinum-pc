#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>

#include "formats/model_texture.h"

// The water of Surf and Muddy Water: a layer that rises over the ground under the Pokémon, or comes down it for a foe's
// (docs/design/move-pictures.md, The water). A pass is one of the script's, two frames.
namespace pt::apps {

struct WaterShown {
	std::array<std::int32_t, 2> at{};  // the picture's dot at the screen's top left; it goes round to the sides alone
	std::uint8_t own = 0, under = 16;  // sixteenths of its own light and of what it lies over, added
	bool operator==(const WaterShown &) const = default;
};
enum class WaterKind : std::uint8_t { Surf, Mud };
// At a pass from the first one that shows it; none once it is over.
[[nodiscard]] std::optional<WaterShown> waterAt(WaterKind kind, bool foe, std::int32_t pass);

class WaterPlay {
public:
	void start(WaterKind kind, bool foe, std::shared_ptr<const formats::Image> picture);
	void pass() { pass_ += busy() ? 1 : 0; }
	[[nodiscard]] bool busy() const { return picture_ && (pass_ < kLead || shown()); }
	[[nodiscard]] std::optional<WaterShown> shown() const { return waterAt(kind_, foe_, pass_ - kLead); }
	[[nodiscard]] const std::shared_ptr<const formats::Image> &picture() const { return picture_; }

private:
	static constexpr std::int32_t kLead = 2;  // passes from the command
	WaterKind kind_ = WaterKind::Surf;
	bool foe_ = false;
	std::int32_t pass_ = 0;
	std::shared_ptr<const formats::Image> picture_;
};

}  // namespace pt::apps
