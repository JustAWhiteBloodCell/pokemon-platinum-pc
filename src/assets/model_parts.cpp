#include "assets/model_parts.h"

#include "cache/sha256.h"
#include "formats/model.h"

namespace pt::assets {

Result<convert::Mesh> meshOf(cache::Store *store, std::span<const std::uint8_t> file, bool embedded) {
	const auto build = [&]() -> Result<std::vector<std::uint8_t>> {
		auto model = formats::Model::readFile(file, embedded);
		if (!model) {
			return std::unexpected(model.error());
		}
		auto mesh = convert::toMesh(*model);
		if (!mesh) {
			return std::unexpected(mesh.error());
		}
		return convert::save(*mesh);
	};
	return fromCache<convert::Mesh>(store, {cache::hex(cache::sha256(file)), convert::kMeshConverter, ""}, build,
									[](const std::vector<std::uint8_t> &b) { return convert::loadMesh(b); });
}

Result<void> readSet(Set &out, std::vector<std::uint8_t> bytes) {
	out.bytes = std::move(bytes);
	out.source = cache::hex(cache::sha256(out.bytes));
	auto set = formats::TextureSet::readFile(out.bytes);
	if (!set) {
		return std::unexpected(set.error());
	}
	out.set = std::move(*set);
	return {};
}

}  // namespace pt::assets
