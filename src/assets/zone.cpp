#include "assets/zone.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "cache/sha256.h"
#include "convert/texture.h"
#include "formats/encounters.h"
#include "formats/map.h"
#include "formats/model.h"

namespace pt::assets {

namespace {

constexpr const char *kBlocks = "fielddata/land_data/land_data.narc";
constexpr const char *kGrids = "fielddata/mapmatrix/map_matrix.narc";
constexpr const char *kAreas = "fielddata/areadata/area_data.narc";
constexpr const char *kBuildings = "fielddata/build_model/build_model.narc";
constexpr const char *kBuildingTextures = "fielddata/areadata/area_build_model/areabm_texset.narc";
constexpr const char *kMapTextures = "fielddata/areadata/area_map_tex/map_tex_set.narc";
constexpr const char *kCharacters = "data/mmodel/mmodel.narc";
// An image's RGBA texels: the alpha byte of each, and the alpha of an opaque one.
constexpr std::size_t kTexelBytes = 4, kAlphaByte = 3;
constexpr std::uint8_t kOpaqueTexel = 255;

template <typename T> Result<T> fromCache(cache::Store *store, const cache::Key &key, auto build, auto load) {
	auto saved = store != nullptr ? store->getOrBuild(key, build) : build();
	if (!saved) {
		return std::unexpected(saved.error());
	}
	return load(*saved);
}

// A model file's mesh, through the cache.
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

std::size_t count(const fs::Tree &tree, const char *path) {
	auto archive = tree.archive(path);
	return archive ? archive->size() : 0;
}

// A texture set and the bytes it views.
struct Set {
	std::vector<std::uint8_t> bytes;
	std::optional<formats::TextureSet> set;
	std::string source;
};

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

// A direction turned by a node's matrix, its length kept at one.
std::array<float, 3> turned(const convert::Matrix &m, const std::array<float, 3> &d) {
	std::array<float, 3> out{};
	for (std::size_t k = 0; k < 3; ++k) {
		out[k] = m[k] * d[0] + m[4 + k] * d[1] + m[8 + k] * d[2];
	}
	const float length = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
	if (length > 0) {
		for (float &c : out) {
			c /= length;
		}
	}
	return out;
}

}  // namespace

std::array<float, 3> blockCentre(std::size_t column, std::size_t row) {
	return {(static_cast<float>(column) + 0.5f) * kBlockSize, 0, (static_cast<float>(row) + 0.5f) * kBlockSize};
}

std::optional<std::size_t> lookUp(std::span<const formats::TextureSet *const> sets, const convert::MeshMaterial &material) {
	for (std::size_t i = 0; i < sets.size(); ++i) {
		const formats::Texture *texture = sets[i]->texture(material.texture);
		if (texture != nullptr && (texture->format == formats::TextureFormat::Direct || sets[i]->palette(material.palette) != nullptr)) {
			return i;
		}
	}
	return std::nullopt;
}

std::optional<std::uint32_t> ZoneBuilder::image(const formats::TextureSet &set, const std::string &source,
												 const convert::MeshMaterial &m) {
	const std::string options = "texture=" + m.texture + ";palette=" + m.palette + ";mirror=" + (m.mirrorS ? "s" : "") +
								(m.mirrorT ? "t" : "");
	const std::string name = source + "/" + options;
	if (const auto found = images_.find(name); found != images_.end()) {
		return found->second;
	}
	const auto build = [&]() -> Result<std::vector<std::uint8_t>> {
		auto image = convert::toImage(set, m.texture, m.palette, m.mirrorS, m.mirrorT);
		if (!image) {
			return std::unexpected(image.error());
		}
		return convert::save(*image);
	};
	auto image = fromCache<formats::Image>(store_, {source, convert::kTextureConverter, options}, build,
										   [](const std::vector<std::uint8_t> &b) { return convert::loadImage(b); });
	std::optional<std::uint32_t> index;
	if (image) {
		index = static_cast<std::uint32_t>(scene_.images.size());
		scene_.images.push_back({std::move(*image), !(m.repeatS || m.mirrorS), !(m.repeatT || m.mirrorT)});
	} else {
		scene_.notes.push_back("texture " + m.texture + " drawn without: " + image.error().message);
	}
	images_.emplace(name, index);
	return index;
}

std::array<float, 2> moveTexture(const formats::TextureMove &move, std::array<float, 2> uv) {
	const float s = uv[0] - 0.5f, t = uv[1] - 0.5f;
	const float rs = move.cosine * s - move.sine * t, rt = move.sine * s + move.cosine * t;
	return {rs * move.scaleS + 0.5f + move.translateS, rt * move.scaleT + 0.5f + move.translateT};
}

Result<void> ZoneBuilder::add(const convert::Mesh &mesh, std::array<float, 3> offset,
							  std::span<const formats::TextureSet *const> sets, std::span<const std::string> sources,
							  const formats::JointAnimation *animation, std::uint32_t frame, std::optional<std::uint32_t> group,
							  const PoseOptions &more) {
	auto world = convert::pose(mesh, animation, frame, more.view);
	if (!world) {
		return std::unexpected(world.error());
	}
	std::vector<std::optional<std::uint32_t>> images(mesh.materials.size());
	std::vector<std::uint8_t> alphas(mesh.materials.size());
	std::vector<bool> animatedAlpha(mesh.materials.size());
	std::vector<std::optional<formats::TextureMove>> moves(mesh.materials.size());
	for (std::size_t i = 0; i < mesh.materials.size(); ++i) {
		convert::MeshMaterial m = mesh.materials[i];
		if (more.pattern != nullptr) {
			if (const auto pick = more.pattern->sample(m.name, frame)) {
				m.texture = pick->texture;
				m.palette = pick->palette;
			}
		}
		alphas[i] = m.alpha;
		if (more.material != nullptr) {
			if (const auto look = more.material->sample(m.name, frame)) {
				alphas[i] = look->alpha;
				animatedAlpha[i] = true;
			}
		}
		if (more.srt != nullptr) {
			moves[i] = more.srt->sample(m.name, frame);
		}
		if (m.texture.empty()) {
			continue;
		}
		if (const auto set = lookUp(sets, m)) {
			images[i] = image(*sets[*set], sources[*set], m);
		} else if (std::ranges::find(scene_.notes, "texture not found: " + m.texture) == scene_.notes.end()) {
			scene_.notes.push_back("texture not found: " + m.texture);
		}
	}
	const auto base = static_cast<std::uint32_t>(scene_.vertices.size());
	std::vector<std::array<float, 2>> scale(mesh.vertices.size(), {1, 1});
	std::vector<std::size_t> materialOf(mesh.vertices.size(), mesh.materials.size());
	for (const convert::MeshBatch &b : mesh.batches) {
		if (alphas[b.material] == 0) {
			continue;
		}
		const auto &chosen = images[b.material];
		const bool blend = chosen.has_value() || alphas[b.material] < 31;
		// Translucent: the material's alpha, or texels neither clear nor opaque (A3I5 and A5I3 textures).
		const bool translucent = alphas[b.material] < 31 || (chosen && seeThrough(*chosen));
		auto &into = byKey_[{translucent, blend, chosen ? static_cast<std::int64_t>(*chosen) : -1, group ? static_cast<std::int64_t>(*group) : -1,
							 mesh.materials[b.material].polygonId}];
		for (std::uint32_t i = b.first; i < b.first + b.count; ++i) {
			const std::uint32_t v = mesh.indices[i];
			into.push_back(base + v);
			materialOf[v] = b.material;
			if (chosen) {
				const formats::Image &picture = scene_.images[*chosen].image;
				scale[v] = {1.0f / static_cast<float>(picture.width), 1.0f / static_cast<float>(picture.height)};
			}
		}
	}
	for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
		const convert::MeshVertex &v = mesh.vertices[i];
		const auto &m = (*world)[v.node];
		ZoneVertex out;
		for (std::size_t k = 0; k < 3; ++k) {
			out.position[k] = m[k] * v.position[0] + m[4 + k] * v.position[1] + m[8 + k] * v.position[2] + m[12 + k] + offset[k];
		}
		out.uv = {v.uv[0] * scale[i][0], v.uv[1] * scale[i][1]};
		out.color = v.color;
		if (const std::size_t material = materialOf[i]; material < mesh.materials.size()) {
			if (v.normal != std::array<float, 3>{}) {
				out.normal = turned(m, v.normal);
				out.lights = mesh.materials[material].lights;
				out.diffuse = mesh.materials[material].diffuse;
				out.ambient = mesh.materials[material].ambient;
			}
			if (moves[material]) {
				out.uv = moveTexture(*moves[material], out.uv);
			}
			if (animatedAlpha[material]) {
				// The mesh's vertex alpha is the material's own at rest (convert::toMesh), which this takes the place of.
				out.color[3] = static_cast<std::uint8_t>(alphas[material] * 255 / 31);
			}
		}
		scene_.vertices.push_back(out);
	}
	return {};
}

bool ZoneBuilder::seeThrough(std::uint32_t image) {
	if (seeThrough_.size() <= image) {
		seeThrough_.resize(image + 1);
	}
	if (!seeThrough_[image]) {
		const std::vector<std::uint8_t> &rgba = scene_.images.at(image).image.rgba;
		bool partial = false;
		for (std::size_t i = kAlphaByte; i < rgba.size() && !partial; i += kTexelBytes) {
			partial = rgba[i] != 0 && rgba[i] != kOpaqueTexel;
		}
		seeThrough_[image] = partial;
	}
	return *seeThrough_[image];
}

ZoneScene ZoneBuilder::finish() {
	ZoneScene out = std::move(scene_);
	out.indices.clear();
	out.batches.clear();
	for (const auto &[key, indices] : byKey_) {
		const auto first = static_cast<std::uint32_t>(out.indices.size());
		out.indices.insert(out.indices.end(), indices.begin(), indices.end());
		const auto [translucent, blend, image, group, polygonId] = key;
		out.batches.push_back({first, static_cast<std::uint32_t>(indices.size()),
							   image < 0 ? std::nullopt : std::optional(static_cast<std::uint32_t>(image)), blend,
							   group < 0 ? std::nullopt : std::optional(static_cast<std::uint32_t>(group)), polygonId});
	}
	constexpr float big = std::numeric_limits<float>::max();
	out.low = {big, big, big};
	out.high = {-big, -big, -big};
	for (const ZoneVertex &v : out.vertices) {
		for (std::size_t k = 0; k < 3; ++k) {
			out.low[k] = std::min(out.low[k], v.position[k]);
			out.high[k] = std::max(out.high[k], v.position[k]);
		}
	}
	if (out.vertices.empty()) {
		out.low = out.high = {0, 0, 0};
	}
	byKey_.clear();
	images_.clear();
	seeThrough_.clear();
	scene_ = {};
	return out;
}

namespace {

// One of a door's or prop's two animations: its joints' or its textures' moves, or neither.
struct DoorAnimation {
	std::optional<formats::JointAnimation> joints;
	std::optional<formats::TextureSrtAnimation> srt;
	std::optional<formats::TexturePatternAnimation> pattern;
	std::uint32_t frames() const {
		return joints ? joints->frames() : srt ? srt->frames() : pattern ? pattern->frames() : 0;
	}
	PoseOptions pose() const { return {nullptr, srt ? &*srt : nullptr, pattern ? &*pattern : nullptr}; }
};
using DoorAnimations = std::array<DoorAnimation, kDoorAnimations>;
constexpr std::string_view kSrtTag = "BTA0", kPatternTag = "BTP0";

// The animations door `model` plays when a script opens (0) and shuts (1) it, and where it has four, when the player
// walks out of it (2 and 3), or prop 0x1F2 plays for 572's A: its bm_anime_list.narc member holds four s32 members of
// bm_anime.narc from +4, -1 for none (O79); a shorter member has fewer. Each read file is kept
// in `bytes`, which the animations view. A texture SRT animation (BTA0) or texture pattern animation (BTP0) is read
// as one, anything else as a joint animation (BCA0), or refused.
Result<DoorAnimations> doorAnimationsOf(const fs::Tree &tree, std::uint32_t model,
										std::vector<std::vector<std::uint8_t>> &bytes) {
	auto list = tree.member("arc/bm_anime_list.narc", model);
	if (!list) {
		return std::unexpected(list.error());
	}
	if (!rom::fits(*list, 4, 8)) {
		return std::unexpected(Error{"its bm_anime_list entry is short"});
	}
	DoorAnimations out;
	for (std::size_t k = 0; k < out.size(); ++k) {
		const std::size_t at = 4 + k * 4;
		if (!rom::fits(*list, at, 4)) {
			break;
		}
		const auto member = static_cast<std::int32_t>(std::uint32_t{(*list)[at]} | std::uint32_t{(*list)[at + 1]} << 8 |
													 std::uint32_t{(*list)[at + 2]} << 16 | std::uint32_t{(*list)[at + 3]} << 24);
		if (member < 0) {
			continue;
		}
		auto file = tree.member("arc/bm_anime.narc", static_cast<std::size_t>(member));
		if (!file) {
			return std::unexpected(file.error());
		}
		bytes.emplace_back(file->begin(), file->end());
		const std::string name = "bm_anime member " + std::to_string(member) + ": ";
		// A door's animations move its joints; the 572 prop's move its textures (script-commands/500-599.md, Command
		// 572).
		if (bytes.back().size() >= 4 && std::equal(kSrtTag.begin(), kSrtTag.end(), bytes.back().begin())) {
			auto animation = formats::TextureSrtAnimation::readFile(bytes.back());
			if (!animation) {
				return std::unexpected(Error{name + animation.error().message});
			}
			out[k].srt = std::move(*animation);
			continue;
		}
		// 602's balls change their textures (script-commands/600-699.md, Command 602).
		if (bytes.back().size() >= 4 && std::equal(kPatternTag.begin(), kPatternTag.end(), bytes.back().begin())) {
			auto animation = formats::TexturePatternAnimation::readFile(bytes.back());
			if (!animation) {
				return std::unexpected(Error{name + animation.error().message});
			}
			out[k].pattern = std::move(*animation);
			continue;
		}
		auto animation = formats::JointAnimation::readFile(bytes.back());
		if (!animation) {
			return std::unexpected(Error{name + animation.error().message});
		}
		out[k].joints = std::move(*animation);
	}
	return out;
}

}  // namespace

Result<ZoneScene> loadZone(const rom::Image &image, const fs::Tree &tree, cache::Store *store, std::uint16_t zone,
						   const ZoneOptions &options) {
	const std::size_t blockCount = count(tree, kBlocks), buildingCount = count(tree, kBuildings);
	const formats::ZoneLimits limits{count(tree, kAreas), count(tree, kGrids), count(tree, "fielddata/script/scr_seq.narc"),
									 count(tree, "msgdata/pl_msg.narc"), count(tree, "fielddata/encountdata/pl_enc_data.narc"),
									 count(tree, "fielddata/eventdata/zone_event.narc")};
	const auto &arm9 = image.header().arm9;
	if (static_cast<std::size_t>(arm9.romOffset) + arm9.size > image.bytes().size()) {
		return std::unexpected(Error{"the ARM9 code lies outside the ROM"});
	}
	auto zones = formats::readZones(image.bytes().subspan(arm9.romOffset, arm9.size), limits);
	if (!zones) {
		return std::unexpected(zones.error());
	}
	if (zone >= zones->size()) {
		return std::unexpected(Error{"zone " + std::to_string(zone) + " is past the zone table's " +
									 std::to_string(zones->size())});
	}
	const formats::Zone &header = (*zones)[zone];

	auto gridBytes = tree.member(kGrids, header.matrix);
	if (!gridBytes) {
		return std::unexpected(gridBytes.error());
	}
	auto grid = formats::readGrid(*gridBytes, blockCount, formats::zoneCount);
	if (!grid) {
		return std::unexpected(grid.error());
	}
	// Each area's two texture sets, read when a cell of it is first drawn: for buildings (by the area's building list,
	// overworld-view.md) and for the ground.
	struct AreaSets {
		Set buildings, map;
	};
	std::map<std::uint16_t, AreaSets> areas;
	std::vector<std::string> notes;
	const auto setsOf = [&](std::uint16_t id) -> Result<const AreaSets *> {
		if (const auto found = areas.find(id); found != areas.end()) {
			return &found->second;
		}
		auto areaBytes = tree.member(kAreas, id);
		if (!areaBytes) {
			return std::unexpected(areaBytes.error());
		}
		auto area = formats::readArea(*areaBytes);
		if (!area) {
			return std::unexpected(area.error());
		}
		AreaSets &sets = areas[id];
		const std::string name = "area " + std::to_string(id) + ": ";
		if (auto bytes = tree.member(kBuildingTextures, area->buildings); !bytes) {
			notes.push_back(name + "no building texture set: " + bytes.error().message);
		} else if (auto read = readSet(sets.buildings, std::move(*bytes)); !read) {
			notes.push_back(name + "building texture set refused: " + read.error().message);
		}
		if (auto bytes = tree.member(kMapTextures, area->textures); !bytes) {
			notes.push_back(name + "no map texture set: " + bytes.error().message);
		} else if (auto read = readSet(sets.map, std::move(*bytes)); !read) {
			notes.push_back(name + "map texture set refused: " + read.error().message);
		}
		return &sets;
	};

	// The cells drawn: the zone's own, or every cell of its grid near a point.
	std::vector<std::size_t> cells;
	if (options.around) {
		const auto [x, z] = *options.around;
		for (std::size_t cell = 0; cell < grid->blocks.size(); ++cell) {
			const auto centre = blockCentre(cell % grid->width, cell / grid->width);
			const float dx = std::max(std::fabs(centre[0] - x) - kBlockSize / 2, 0.0f);
			const float dz = std::max(std::fabs(centre[2] - z) - kBlockSize / 2, 0.0f);
			if (dx * dx + dz * dz <= options.radius * options.radius) {
				cells.push_back(cell);
			}
		}
	} else if (options.cells) {
		cells = formats::zoneCells(*grid, zone);
	}

	ZoneBuilder builder(store);
	std::size_t blocks = 0, buildings = 0;
	std::vector<ZoneDoor> doors;
	std::vector<ZoneAnchor> anchors;
	std::map<std::uint32_t, DoorAnimations> doorAnimations;  // by model
	std::vector<std::vector<std::uint8_t>> animationBytes;  // the animations view them
	std::map<std::uint32_t, std::optional<std::pair<convert::Mesh, Set>>> buildingModels;  // by member; none: refused
	for (const std::size_t cell : cells) {
		// A cell of another zone takes its textures from that zone's area. Zone 0 in a zone plane is a filler (maps.md).
		const std::uint16_t cellZone = grid->zones.empty() || grid->zones[cell] == 0 ? zone : grid->zones[cell];
		auto areaSets = setsOf((*zones)[cellZone].area);
		if (!areaSets) {
			return std::unexpected(areaSets.error());
		}
		const Set &mapSet = (*areaSets)->map, &buildingSet = (*areaSets)->buildings;
		const std::uint16_t member = grid->blocks[cell];
		if (member == formats::Grid::none) {
			continue;
		}
		const auto centre = blockCentre(cell % grid->width, cell / grid->width);
		auto bytes = tree.member(kBlocks, member);
		if (!bytes) {
			return std::unexpected(bytes.error());
		}
		auto block = formats::readBlock(*bytes, buildingCount);
		if (!block) {
			return std::unexpected(Error{"block " + std::to_string(member) + ": " + block.error().message});
		}
		const auto file = std::span<const std::uint8_t>(*bytes).subspan(block->modelOffset, block->modelSize);
		auto mesh = meshOf(store, file, true);
		if (!mesh) {
			builder.notes().push_back("block " + std::to_string(member) + " model refused: " + mesh.error().message);
		} else {
			std::vector<const formats::TextureSet *> sets;
			std::vector<std::string> sources;
			for (const Set *s : std::array<const Set *, 2>{&mapSet, &buildingSet}) {
				if (s->set) {
					sets.push_back(&*s->set);
					sources.push_back(s->source);
				}
			}
			if (auto added = builder.add(*mesh, centre, sets, sources); !added) {
				return std::unexpected(added.error());
			}
			++blocks;
		}
		if (!options.buildings) {
			continue;
		}
		for (const formats::Placement &p : block->placements) {
			auto found = buildingModels.find(p.model);
			if (found == buildingModels.end()) {
				std::optional<std::pair<convert::Mesh, Set>> loaded;
				auto modelBytes = tree.member(kBuildings, p.model);
				if (!modelBytes) {
					builder.notes().push_back("building " + std::to_string(p.model) + ": " + modelBytes.error().message);
				} else if (auto m = meshOf(store, *modelBytes, false); !m) {
					builder.notes().push_back("building " + std::to_string(p.model) + " refused: " + m.error().message);
				} else {
					loaded.emplace(std::move(*m), Set{});
					if (auto read = readSet(loaded->second, std::move(*modelBytes)); !read) {
						loaded->second.set.reset();  // no textures of its own: the area's serve
					}
				}
				found = buildingModels.emplace(p.model, std::move(loaded)).first;
			}
			if (!found->second) {
				continue;
			}
			const auto &[instance, own] = *found->second;
			std::vector<const formats::TextureSet *> sets;
			std::vector<std::string> sources;
			for (const Set *s : std::array<const Set *, 3>{&own, &buildingSet, &mapSet}) {
				if (s->set) {
					sets.push_back(&*s->set);
					sources.push_back(s->source);
				}
			}
			const std::array<float, 3> at{centre[0] + static_cast<float>(p.position[0]) / 4096,
										  centre[1] + static_cast<float>(p.position[1]) / 4096,
										  centre[2] + static_cast<float>(p.position[2]) / 4096};
			if (std::ranges::contains(options.anchors, p.model)) {
				anchors.push_back({p.model, at});
			}
			std::optional<std::uint32_t> door;
			if (std::ranges::find(options.doors, p.model) != options.doors.end()) {
				door = static_cast<std::uint32_t>(doors.size());
				ZoneDoor d;
				d.model = p.model;
				d.height = at[1];
				// From the block's centre in 20.12 units to the tile, 16 units a tile.
				d.x = static_cast<std::int32_t>(cell % grid->width) * 32 + ((p.position[0] + (256 << 12)) >> 16);
				d.z = static_cast<std::int32_t>(cell / grid->width) * 32 + ((p.position[2] + (256 << 12)) >> 16);
				auto animations = doorAnimations.find(p.model);
				if (animations == doorAnimations.end()) {
					animations = doorAnimations.emplace(p.model, DoorAnimations{}).first;
					auto read = doorAnimationsOf(tree, p.model, animationBytes);
					if (!read) {
						builder.notes().push_back("door " + std::to_string(p.model) + " drawn shut: " + read.error().message);
					} else {
						animations->second = std::move(*read);
					}
				}
				for (std::size_t k = 0; k < d.poses.size(); ++k) {
					const DoorAnimation &a = animations->second[k];
					const formats::JointAnimation *joints = a.joints ? &*a.joints : nullptr;
					const PoseOptions more = a.pose();
					for (std::uint32_t f = 0; f < a.frames(); ++f) {
						ZoneBuilder posed(store);
						if (auto added = posed.add(instance, at, sets, sources, joints, f, std::nullopt, more); !added) {
							return std::unexpected(added.error());
						}
						d.poses[k].push_back(posed.finish());
					}
				}
				doors.push_back(std::move(d));
			}
			if (auto added = builder.add(instance, at, sets, sources, nullptr, 0, door); !added) {
				return std::unexpected(added.error());
			}
			++buildings;
		}
	}
	ZoneScene scene = builder.finish();
	if (!options.props.empty()) {
		auto areaSets = setsOf(header.area);
		if (!areaSets) {
			return std::unexpected(areaSets.error());
		}
		for (const std::uint32_t model : options.props) {
			auto modelBytes = tree.member(kBuildings, model);
			if (!modelBytes) {
				notes.push_back("prop " + std::to_string(model) + ": " + modelBytes.error().message);
				continue;
			}
			auto mesh = meshOf(store, *modelBytes, false);
			if (!mesh) {
				notes.push_back("prop " + std::to_string(model) + " refused: " + mesh.error().message);
				continue;
			}
			Set own;
			if (auto read = readSet(own, std::move(*modelBytes)); !read) {
				own.set.reset();  // no textures of its own: the area's serve
			}
			std::vector<const formats::TextureSet *> sets;
			std::vector<std::string> sources;
			for (const Set *s : std::array<const Set *, 3>{&own, &(*areaSets)->buildings, &(*areaSets)->map}) {
				if (s->set) {
					sets.push_back(&*s->set);
					sources.push_back(s->source);
				}
			}
			ZoneBuilder alone(store);
			if (auto added = alone.add(*mesh, {0, 0, 0}, sets, sources); !added) {
				return std::unexpected(added.error());
			}
			scene.props.push_back({model, {}});
			scene.props.back().scene.push_back(alone.finish());
			if (!std::ranges::contains(options.posed, model)) {
				continue;
			}
			std::vector<std::vector<std::uint8_t>> bytes;
			auto animations = doorAnimationsOf(tree, model, bytes);
			if (!animations) {
				notes.push_back("prop " + std::to_string(model) + " at rest: " + animations.error().message);
				continue;
			}
			const DoorAnimation &first = (*animations)[0];
			for (std::uint32_t f = 0; f < first.frames(); ++f) {
				ZoneBuilder posed(store);
				const formats::JointAnimation *joints = first.joints ? &*first.joints : nullptr;
				auto added = posed.add(*mesh, {0, 0, 0}, sets, sources, joints, f, std::nullopt, first.pose());
				if (!added) {
					return std::unexpected(added.error());
				}
				scene.props.back().scene.push_back(posed.finish());
			}
		}
	}
	scene.notes.insert(scene.notes.begin(), notes.begin(), notes.end());
	scene.blocks = blocks;
	scene.buildings = buildings;
	scene.doors = std::move(doors);
	scene.anchors = std::move(anchors);
	return scene;
}

Result<Character> loadCharacter(const fs::Tree &tree, cache::Store *store, std::uint32_t textures, std::uint32_t model) {
	return loadCharacter(tree, store, kCharacters, textures, model);
}

Result<ZoneScene> loadPosedModel(const fs::Tree &tree, cache::Store *store, const std::string &archive,
								 std::uint32_t model, std::optional<std::uint32_t> animation) {
	std::vector<std::uint32_t> animations;
	if (animation) {
		animations.push_back(*animation);
	}
	return loadPosedModel(tree, store, archive, model, animations);
}

Result<ZoneScene> loadPosedModel(const fs::Tree &tree, cache::Store *store, const std::string &archive,
								 std::uint32_t model, std::span<const std::uint32_t> animations,
								 const convert::ViewAxes *view) {
	auto modelBytes = tree.member(archive, model);
	if (!modelBytes) {
		return std::unexpected(modelBytes.error());
	}
	auto mesh = meshOf(store, *modelBytes, false);
	if (!mesh) {
		return std::unexpected(Error{"model " + std::to_string(model) + ": " + mesh.error().message});
	}
	Set set;
	if (auto read = readSet(set, std::vector<std::uint8_t>(modelBytes->begin(), modelBytes->end())); !read) {
		return std::unexpected(Error{"model " + std::to_string(model) + "'s textures: " + read.error().message});
	}
	// The animations point into their files' bytes, kept here.
	std::vector<std::vector<std::uint8_t>> files;
	std::optional<formats::JointAnimation> joints;
	std::optional<formats::MaterialAnimation> material;
	std::optional<formats::TextureSrtAnimation> srt;
	std::optional<formats::TexturePatternAnimation> pattern;
	std::uint32_t frames = 1;
	files.reserve(animations.size());
	for (const std::uint32_t member : animations) {
		auto bytes = tree.member(archive, member);
		if (!bytes) {
			return std::unexpected(bytes.error());
		}
		files.emplace_back(bytes->begin(), bytes->end());
		const std::vector<std::uint8_t> &file = files.back();
		const std::string tag(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(file.size(), 4)));
		Result<std::uint16_t> read = std::unexpected(Error{"not a joint, material, texture SRT or texture pattern animation"});
		const auto take = [&](auto &into, auto result) -> Result<std::uint16_t> {
			if (!result) {
				return std::unexpected(result.error());
			}
			into = std::move(*result);
			return into->frames();
		};
		if (tag == "BCA0") {
			read = take(joints, formats::JointAnimation::readFile(file));
		} else if (tag == "BMA0") {
			read = take(material, formats::MaterialAnimation::readFile(file));
		} else if (tag == "BTA0") {
			read = take(srt, formats::TextureSrtAnimation::readFile(file));
		} else if (tag == "BTP0") {
			read = take(pattern, formats::TexturePatternAnimation::readFile(file));
		}
		if (!read) {
			return std::unexpected(Error{"animation " + std::to_string(member) + ": " + read.error().message});
		}
		frames = std::max<std::uint32_t>(frames, *read);
	}
	const formats::TextureSet *sets[] = {&*set.set};
	const std::string sources[] = {set.source};
	const PoseOptions more{material ? &*material : nullptr, srt ? &*srt : nullptr, pattern ? &*pattern : nullptr, view};
	ZoneBuilder builder(store);
	for (std::uint32_t k = 0; k < frames; ++k) {
		if (auto added = builder.add(*mesh, {0, 0, 0}, sets, sources, joints ? &*joints : nullptr, k, k, more); !added) {
			return std::unexpected(added.error());
		}
	}
	return builder.finish();
}

Result<Character> loadCharacter(const fs::Tree &tree, cache::Store *store, const std::string &archive,
								std::uint32_t textures, std::uint32_t model) {
	auto modelBytes = tree.member(archive, model);
	if (!modelBytes) {
		return std::unexpected(modelBytes.error());
	}
	auto mesh = meshOf(store, *modelBytes, false);
	if (!mesh) {
		return std::unexpected(Error{"character model " + std::to_string(model) + ": " + mesh.error().message});
	}
	auto setBytes = tree.member(archive, textures);
	if (!setBytes) {
		return std::unexpected(setBytes.error());
	}
	Set set;
	if (auto read = readSet(set, std::move(*setBytes)); !read) {
		return std::unexpected(Error{"character textures " + std::to_string(textures) + ": " + read.error().message});
	}
	if (set.set->palettes().empty()) {
		return std::unexpected(Error{"character textures " + std::to_string(textures) + ": no palette"});
	}
	const std::string palette = set.set->palettes()[0].name;
	const formats::TextureSet *sets[] = {&*set.set};
	const std::string sources[] = {set.source};
	Character out;
	for (std::size_t k = 1;; ++k) {
		const std::string suffix = "." + std::to_string(k);
		const auto found = std::ranges::find_if(set.set->textures(), [&](const formats::Texture &t) { return t.name.ends_with(suffix); });
		if (found == set.set->textures().end() && (k > 1 || set.set->textures().empty())) {
			break;
		}
		convert::Mesh wearing = *mesh;
		for (convert::MeshMaterial &m : wearing.materials) {
			if (found == set.set->textures().end()) {
				// No numbered frames: the set's textures by the names the model gives, in the palette of the same name
				// or the set's first.
				if (!m.texture.empty() && set.set->palette(m.palette) == nullptr) {
					m.palette = palette;
				}
			} else if (!m.texture.empty() && set.set->texture(m.texture) == nullptr) {
				m.texture = found->name;
				m.palette = palette;
			}
		}
		ZoneBuilder builder(store);
		if (auto added = builder.add(wearing, {0, 0, 0}, sets, sources); !added) {
			return std::unexpected(added.error());
		}
		out.frames.push_back(builder.finish());
		if (!out.frames.back().notes.empty()) {
			return std::unexpected(Error{"character frame " + std::to_string(k) + ": " + out.frames.back().notes.front()});
		}
		if (found == set.set->textures().end()) {
			break;  // the one frame of a set without numbered ones
		}
	}
	if (out.frames.empty()) {
		return std::unexpected(Error{"character textures " + std::to_string(textures) + ": no frames named NAME.1 on"});
	}
	return out;
}

std::array<std::uint8_t, 4> lit(const ZoneVertex &vertex, const std::array<float, 3> &normal,
								const std::array<Light, 4> &lights) {
	constexpr float kFull = 31;
	constexpr unsigned kShift = 5;
	std::array<float, 3> sum{};
	for (std::size_t i = 0; i < lights.size(); ++i) {
		if ((vertex.lights >> i & 1) == 0) {
			continue;
		}
		const Light &light = lights[i];
		const float facing = -(light.direction[0] * normal[0] + light.direction[1] * normal[1] +
							   light.direction[2] * normal[2]);
		for (std::size_t k = 0; k < 3; ++k) {
			// The DS scales a material's color by the light's in 32nds, dropping the fraction.
			const auto diffuse = static_cast<float>(vertex.diffuse[k] * light.color[k] >> kShift);
			const auto ambient = static_cast<float>(vertex.ambient[k] * light.color[k] >> kShift);
			sum[k] += std::floor(diffuse * std::max(0.0f, facing)) + ambient;
		}
	}
	std::array<std::uint8_t, 4> out{0, 0, 0, vertex.color[3]};
	for (std::size_t k = 0; k < 3; ++k) {
		out[k] = static_cast<std::uint8_t>(std::lround(std::min(sum[k], kFull) * 255 / kFull));
	}
	return out;
}

}  // namespace pt::assets
