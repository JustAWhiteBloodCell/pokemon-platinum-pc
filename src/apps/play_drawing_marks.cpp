// PlayDrawing's marks on people's tiles: the "!" over a trainer that saw the player, the cover a hidden trainer waits
// under, and the snowballs.
#include <algorithm>
#include <cmath>

#include "apps/play_drawing.h"
#include "apps/play_parts.h"
#include "assets/zone.h"

namespace pt::apps {

using rom::Error;

float markHop(std::uint32_t elapsed) {
	if (elapsed < sim::kEmoteFrom) {
		return 0;
	}
	const std::uint32_t at = (elapsed - sim::kEmoteFrom) / kMarkHopEvery;
	return at < kMarkHop.size() ? kMarkHop[at] : 0;
}

rom::Result<void> PlayDrawing::drawMark(const std::array<float, 3> &feet, float hop, const std::array<float, 3> &up) {
	if (!mark_) {
		auto look = assets::loadCharacter(tree_, store_, kSurfArchive, kMarkTextures, kMarkModel);
		auto frames = look ? framesOf(*look) : std::unexpected(look.error());
		if (!frames || frames->empty()) {
			return std::unexpected(Error{"the \"!\": " + (frames ? std::string("no frames") : frames.error().message)});
		}
		mark_ = std::move(*frames);
	}
	const Frame &frame = mark_->front();
	const std::array<float, 3> at{feet[0], feet[1] + kMarkAbove + hop, feet[2] + kMarkNearer};
	addFrame(frame, [&](render::Vertex v) {
		const auto [x, y, z] = v.position;
		v.position = frame.billboard ? std::array<float, 3>{at[0] + x, at[1] + up[1] * y, at[2] + up[2] * y}
									 : std::array<float, 3>{at[0] + x, at[1] + y, at[2] + z};
		return v;
	}, batches_, false);  // no fog covers it
	return {};
}

rom::Result<void> PlayDrawing::drawMarks(const sim::FieldState &state, const std::array<float, 3> &up) {
	for (const sim::Approach &a : state.approaches) {
		if (!sim::emoting(state, a)) {
			continue;
		}
		const auto trainer = std::ranges::find(state.people, a.index, &sim::Person::index);
		if (trainer == state.people.end() || !sim::drawn(*trainer)) {
			continue;
		}
		if (auto drawn = drawMark(focusOf(*trainer), markHop(a.elapsed), up); !drawn) {
			return drawn;
		}
	}
	return bite_ ? drawMark(focusOf(state), markHop(sim::kEmoteFrom + *bite_), up) : rom::Result<void>{};
}

rom::Result<void> PlayDrawing::drawCovers(const sim::FieldState &state, const std::array<float, 3> &focus,
										  float radius) {
	for (const sim::Person &person : state.people) {
		const std::optional<std::uint8_t> kind = sim::coverOf(state, person);
		if (!kind || !sim::drawn(person)) {
			continue;
		}
		const auto at = focusOf(person);
		if (std::max(std::fabs(at[0] - focus[0]), std::fabs(at[2] - focus[2])) > radius) {
			continue;
		}
		auto found = covers_.find(*kind);
		if (found == covers_.end()) {
			const std::uint32_t model = kFirstCoverModel + *kind;
			auto scene = assets::loadPosedModel(tree_, store_, kSurfArchive, model);
			auto frames = scene ? framesOfGroups(*scene) : std::unexpected(scene.error());
			if (!frames || frames->empty()) {
				return std::unexpected(Error{"the hidden trainer's cover " + std::to_string(model) + ": " +
											 (frames ? std::string("no frames") : frames.error().message)});
			}
			found = covers_.emplace(*kind, std::move(frames->front())).first;
		}
		addFrame(found->second, [&](render::Vertex v) {
			for (std::size_t k = 0; k < at.size(); ++k) {
				v.position[k] += at[k];
			}
			return v;
		}, batches_);
	}
	return {};
}

rom::Result<void> PlayDrawing::drawPatches(const sim::FieldState &state) {
	if (radar_.shaking == 0) {
		return {};
	}
	const std::size_t step = (radar_.shaking - 1u) / sim::radar::kShakeStep;
	for (const sim::radar::Patch &patch : radar_.patches) {
		const auto look = static_cast<std::size_t>(sim::radar::shakeOf(patch));
		if (!patch.counts || step >= sim::radar::kShakeSteps[look]) {
			continue;
		}
		sim::Person where;
		where.x = patch.x, where.z = patch.z, where.y = state.y;
		auto at = focusOf(where);
		for (std::size_t k = 0; k < at.size(); ++k) {
			at[k] += kPatchPlace[k];
		}
		auto frame = effectFrame(kPatchModel, kPatchLooks[look], step);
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

rom::Result<void> PlayDrawing::drawSnowballs(const sim::FieldState &state, const std::array<float, 3> &focus,
											 float radius) {
	const auto draw = [&](const std::array<float, 3> &at, std::size_t picture) -> rom::Result<void> {
		if (std::max(std::fabs(at[0] - focus[0]), std::fabs(at[2] - focus[2])) > radius) {
			return {};
		}
		if (snowball_.empty()) {
			static constexpr std::uint32_t breaking[] = {kSnowballBreaking};
			auto scene = assets::loadPosedModel(tree_, store_, kSurfArchive, kSnowballModel, breaking);
			auto frames = scene ? framesOfGroups(*scene) : std::unexpected(scene.error());
			if (!frames || frames->size() != sim::kSnowballPictures) {
				return std::unexpected(Error{
					"the snowball: " + (frames ? std::to_string(frames->size()) + " pictures" : frames.error().message)});
			}
			snowball_ = std::move(*frames);
		}
		addFrame(snowball_[picture], [&](render::Vertex v) {
			for (std::size_t k = 0; k < at.size(); ++k) {
				v.position[k] += at[k];
			}
			return v;
		}, batches_);
		return {};
	};
	for (const sim::Person &person : state.people) {
		if (person.look != sim::kSnowballLook || !sim::drawn(person)) {
			continue;
		}
		if (auto drawn = draw(focusOf(person), 0); !drawn) {
			return drawn;
		}
	}
	for (const sim::BrokenSnowball &ball : state.brokenSnowballs) {
		sim::Person where;
		where.x = ball.x, where.z = ball.z, where.y = ball.y;
		if (auto drawn = draw(focusOf(where), ball.elapsed / sim::kSnowballPictureEvery); !drawn) {
			return drawn;
		}
	}
	return {};
}

}  // namespace pt::apps
