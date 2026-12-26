// The party's Ball Capsules in the saved script state (docs/design/ball-capsules.md).

#include "script/state_parts.h"

namespace pt::script::state_parts {

void saveCapsules(std::vector<std::uint8_t> &out, const ScriptState &s) {
	put(out, s.heldCapsules.size(), 1);
	for (const formats::HeldCapsule &held : s.heldCapsules) {
		put(out, held.personality, 4);
		put(out, held.number, 1);
		out.insert(out.end(), held.design.begin(), held.design.end());
	}
}

Result<void> loadCapsules(Reader &r, ScriptState &s) {
	const auto count = r.get(1);
	if (count > formats::kMostHeldCapsules) {
		return fail("the script state has more Ball Capsules held than Pokémon to hold them");
	}
	for (std::uint64_t n = 0; n < count && !r.past; ++n) {
		formats::HeldCapsule held{.personality = static_cast<std::uint32_t>(r.get(4)),
								  .number = static_cast<std::uint8_t>(r.get(1)), .design = {}};
		for (std::uint8_t &byte : held.design) {
			byte = static_cast<std::uint8_t>(r.get(1));
		}
		if (!r.past && held.number > formats::kBallCapsules) {
			return fail("the script state has a Ball Capsule of an unknown number");
		}
		s.heldCapsules.push_back(held);
	}
	return {};
}

}  // namespace pt::script::state_parts
