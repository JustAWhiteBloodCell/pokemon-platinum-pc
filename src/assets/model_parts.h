#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "assets/zone.h"

// What the loaders of zone scenes and of posed models share: a model file's mesh and texture set, through the cache.
namespace pt::assets {

template <typename T> Result<T> fromCache(cache::Store *store, const cache::Key &key, auto build, auto load) {
	auto saved = store != nullptr ? store->getOrBuild(key, build) : build();
	if (!saved) {
		return std::unexpected(saved.error());
	}
	return load(*saved);
}

// A model file's mesh, through the cache.
[[nodiscard]] Result<convert::Mesh> meshOf(cache::Store *store, std::span<const std::uint8_t> file, bool embedded);

// A texture set and the bytes it views.
struct Set {
	std::vector<std::uint8_t> bytes;
	std::optional<formats::TextureSet> set;
	std::string source;
};
[[nodiscard]] Result<void> readSet(Set &out, std::vector<std::uint8_t> bytes);

}  // namespace pt::assets
