// PlayDrawing's berry patches: the plant each holds and the soil under it (docs/design/berries.md, Sprites).
#include <algorithm>
#include <array>
#include <cmath>

#include "apps/play_drawing.h"
#include "sim/berries.h"

namespace pt::apps {

namespace {

constexpr std::array<std::uint32_t, 3> kSoilModels{77, 76, 75};  // fldeff.narc's, by sim::berries::Soil

}  // namespace

const sim::berries::Patch *PlayDrawing::patchOf(const sim::Person &person) const {
	return person.look == sim::berries::kPatchLook && person.range < patches_.size() ? &patches_[person.range] : nullptr;
}

std::uint16_t PlayDrawing::shownLook(const sim::Person &person) const {
	const sim::berries::Patch *patch = patchOf(person);
	return patch != nullptr ? sim::berries::plantLook(*patch).value_or(person.look) : person.look;
}

rom::Result<void> PlayDrawing::drawSoils(const sim::FieldState &state, const std::array<float, 3> &focus, float radius) {
	for (const sim::Person &person : state.people) {
		const sim::berries::Patch *patch = patchOf(person);
		const auto soil = patch != nullptr && sim::drawn(person) ? sim::berries::soilOf(*patch) : std::nullopt;
		const auto at = focusOf(person);
		if (!soil || std::max(std::fabs(at[0] - focus[0]), std::fabs(at[2] - focus[2])) > radius) {
			continue;
		}
		auto frame = effectFrame(kSoilModels[static_cast<std::size_t>(*soil)], {}, 0);
		if (!frame) {
			return std::unexpected(frame.error());
		}
		addFrame(**frame, [&](render::Vertex v) {
			for (std::size_t k = 0; k < at.size(); ++k) {
				v.position[k] += at[k];
			}
			return v;
		}, batches_);
	}
	return {};
}

}  // namespace pt::apps
