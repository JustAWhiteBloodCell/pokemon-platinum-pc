#include "assets/zone_join.h"

#include <algorithm>
#include <functional>
#include <iterator>
#include <utility>

namespace pt::assets {

void join(ZoneScene &to, ZoneScene from, std::array<float, 3> by) {
	const auto vertices = static_cast<std::uint32_t>(to.vertices.size()), indices = static_cast<std::uint32_t>(to.indices.size()),
			   images = static_cast<std::uint32_t>(to.images.size());
	const bool only = to.vertices.empty();
	const auto moved = [&](std::array<float, 3> at) {
		std::ranges::transform(at, by, at.begin(), std::plus{});
		return at;
	};
	for (ZoneVertex &v : from.vertices) {
		v.position = moved(v.position);
	}
	if (!from.vertices.empty()) {
		from.low = moved(from.low), from.high = moved(from.high);
		for (std::size_t i = 0; i < by.size(); ++i) {
			to.low[i] = only ? from.low[i] : std::min(to.low[i], from.low[i]);
			to.high[i] = only ? from.high[i] : std::max(to.high[i], from.high[i]);
		}
	}
	to.vertices.insert(to.vertices.end(), from.vertices.begin(), from.vertices.end());
	std::ranges::transform(from.indices, std::back_inserter(to.indices), [&](std::uint32_t i) { return i + vertices; });
	for (ZoneBatch &batch : from.batches) {
		batch.first += indices;
		if (batch.image) {
			*batch.image += images;
		}
	}
	const auto clear = [](const std::vector<ZoneBatch> &batches) {
		return std::ranges::find(batches, true, &ZoneBatch::translucent);
	};
	const auto solid = clear(from.batches) - from.batches.begin();
	to.batches.insert(clear(to.batches), from.batches.begin(), from.batches.begin() + solid);
	to.batches.insert(to.batches.end(), from.batches.begin() + solid, from.batches.end());
	std::ranges::move(from.images, std::back_inserter(to.images));
	for (ZoneMoving &moving : from.moving) {
		moving.image += images;
		std::ranges::transform(moving.images, moving.images.begin(), [&](std::uint32_t i) { return i + images; });
		to.moving.push_back(std::move(moving));
	}
	for (ZoneMover &mover : from.movers) {
		to.movers.push_back({std::move(mover.poses), moved(mover.at)});
	}
	to.blocks += from.blocks;
	to.buildings += from.buildings;
	std::ranges::move(from.notes, std::back_inserter(to.notes));
}

}  // namespace pt::assets
