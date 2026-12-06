#include "sim/field.h"

#include <algorithm>
#include <string>
#include <utility>

#include "formats/encounters.h"
#include "fs/tree.h"

namespace pt::sim {

namespace {

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

constexpr std::array<std::uint8_t, 4> kMagic{'P', 'T', 'F', 'S'};
constexpr std::uint32_t kVersion = 1;
constexpr std::size_t kSize = 4 + 4 + 2 + 4 + 4 + 4 + 1 + 1 + 2 + 2 + 8 + 4;
constexpr std::int32_t kBlockTiles = static_cast<std::int32_t>(formats::Block::side);

// FNV-1a: enough to catch damage, not meant against tampering.
std::uint32_t checksum(std::span<const std::uint8_t> bytes) {
	std::uint32_t hash = 2166136261u;
	for (const std::uint8_t byte : bytes) {
		hash = (hash ^ byte) * 16777619u;
	}
	return hash;
}

void put(std::vector<std::uint8_t> &out, std::uint64_t value, int bytes) {
	for (int i = 0; i < bytes; ++i) {
		out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
	}
}

std::uint64_t get(std::span<const std::uint8_t> bytes, std::size_t &at, int count) {
	std::uint64_t value = 0;
	for (int i = 0; i < count; ++i) {
		value |= std::uint64_t{bytes[at++]} << (8 * i);
	}
	return value;
}

// The facing's step on the grid.
std::array<std::int32_t, 2> ahead(Facing facing) {
	switch (facing) {
	case Facing::Up: return {0, -1};
	case Facing::Down: return {0, 1};
	case Facing::Left: return {-1, 0};
	case Facing::Right: return {1, 0};
	}
	return {0, 0};
}

// The state and input as the rules see them: named integers with their ranges.
std::array<lua::Field, 9> fieldsOf(const FieldState &s) {
	return {{{"zone", s.zone, 0, 0xFFFF},
			 {"x", s.x, INT32_MIN, INT32_MAX},
			 {"z", s.z, INT32_MIN, INT32_MAX},
			 {"y", s.y, INT32_MIN, INT32_MAX},
			 {"facing", static_cast<std::int64_t>(s.facing), 0, 3},
			 {"motion", static_cast<std::int64_t>(s.motion), 0, 4},
			 {"frame", s.frame, 0, 0xFFFF},
			 {"length", s.length, 0, 0xFFFF},
			 {"frames", static_cast<std::int64_t>(s.frames), 0, INT64_MAX}}};
}

FieldState stateOf(std::span<const lua::Field> f) {
	FieldState s;
	s.zone = static_cast<std::uint16_t>(f[0].value);
	s.x = static_cast<std::int32_t>(f[1].value);
	s.z = static_cast<std::int32_t>(f[2].value);
	s.y = static_cast<std::int32_t>(f[3].value);
	s.facing = static_cast<Facing>(f[4].value);
	s.motion = static_cast<Motion>(f[5].value);
	s.frame = static_cast<std::uint16_t>(f[6].value);
	s.length = static_cast<std::uint16_t>(f[7].value);
	s.frames = static_cast<std::uint64_t>(f[8].value);
	return s;
}

class RomSource final : public FieldSource {
public:
	RomSource(const rom::Image &image, std::vector<formats::Zone> zones)
		: tree_(image), zones_(std::move(zones)) {}

	Result<std::uint16_t> gridOf(std::uint16_t zone) override {
		if (zone >= zones_.size()) {
			return fail("no zone " + std::to_string(zone));
		}
		return zones_[zone].matrix;
	}

	Result<FieldGrid> grid(std::uint16_t number) override {
		auto bytes = tree_.member(kGrids, number);
		if (!bytes) {
			return std::unexpected(bytes.error());
		}
		auto grid = formats::readGrid(*bytes, count(kBlocks), formats::zoneCount);
		if (!grid) {
			return std::unexpected(grid.error());
		}
		FieldGrid out{grid->width, grid->height, grid->zones, {}};
		const std::size_t buildings = count("fielddata/build_model/build_model.narc");
		std::map<std::uint16_t, std::shared_ptr<const formats::Block>> read;
		for (const std::uint16_t member : grid->blocks) {
			if (member == formats::Grid::none) {
				out.blocks.push_back(nullptr);
				continue;
			}
			if (!read.contains(member)) {
				auto data = tree_.member(kBlocks, member);
				if (!data) {
					return std::unexpected(data.error());
				}
				auto block = formats::readBlock(*data, buildings);
				if (!block) {
					return fail("block " + std::to_string(member) + ": " + block.error().message);
				}
				read[member] = std::make_shared<const formats::Block>(std::move(*block));
			}
			out.blocks.push_back(read[member]);
		}
		return out;
	}

	Result<std::vector<formats::Warp>> warps(std::uint16_t zone) override {
		if (zone >= zones_.size()) {
			return fail("no zone " + std::to_string(zone));
		}
		auto bytes = tree_.member("fielddata/eventdata/zone_event.narc", zones_[zone].events);
		if (!bytes) {
			return std::unexpected(bytes.error());
		}
		auto events = formats::readEvents(*bytes);
		if (!events) {
			return std::unexpected(events.error());
		}
		return events->warps;
	}

private:
	static constexpr const char *kBlocks = "fielddata/land_data/land_data.narc";
	static constexpr const char *kGrids = "fielddata/mapmatrix/map_matrix.narc";

	std::size_t count(const char *path) const {
		auto a = tree_.archive(path);
		return a ? a->size() : 0;
	}

	fs::Tree tree_;
	std::vector<formats::Zone> zones_;
};

}  // namespace

std::vector<std::uint8_t> save(const FieldState &s) {
	std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
	out.reserve(kSize);
	put(out, kVersion, 4);
	put(out, s.zone, 2);
	put(out, static_cast<std::uint32_t>(s.x), 4);
	put(out, static_cast<std::uint32_t>(s.z), 4);
	put(out, static_cast<std::uint32_t>(s.y), 4);
	put(out, static_cast<std::uint8_t>(s.facing), 1);
	put(out, static_cast<std::uint8_t>(s.motion), 1);
	put(out, s.frame, 2);
	put(out, s.length, 2);
	put(out, s.frames, 8);
	put(out, checksum(out), 4);
	return out;
}

Result<FieldState> load(std::span<const std::uint8_t> bytes) {
	if (bytes.size() != kSize || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) {
		return fail("not a field state");
	}
	std::size_t at = kSize - 4;
	if (get(bytes, at, 4) != checksum(bytes.first(kSize - 4))) {
		return fail("the field state is damaged");
	}
	at = 4;
	if (get(bytes, at, 4) != kVersion) {
		return fail("a field state of another version");
	}
	FieldState s;
	s.zone = static_cast<std::uint16_t>(get(bytes, at, 2));
	s.x = static_cast<std::int32_t>(get(bytes, at, 4));
	s.z = static_cast<std::int32_t>(get(bytes, at, 4));
	s.y = static_cast<std::int32_t>(get(bytes, at, 4));
	const auto facing = get(bytes, at, 1), motion = get(bytes, at, 1);
	if (facing > 3 || motion > 4) {
		return fail("the field state has a facing or motion out of range");
	}
	s.facing = static_cast<Facing>(facing);
	s.motion = static_cast<Motion>(motion);
	s.frame = static_cast<std::uint16_t>(get(bytes, at, 2));
	s.length = static_cast<std::uint16_t>(get(bytes, at, 2));
	s.frames = get(bytes, at, 8);
	return s;
}

std::array<std::int32_t, 3> position(const FieldState &s) {
	constexpr std::int32_t tile = FieldWorld::tileUnits;
	std::int32_t px = s.x * tile + tile / 2, pz = s.z * tile + tile / 2;
	if ((s.motion == Motion::Walk || s.motion == Motion::Run) && s.length > 0) {
		const auto [dx, dz] = ahead(s.facing);
		const std::int32_t along = static_cast<std::int32_t>(std::int64_t{tile} * s.frame / s.length);
		px += dx * along;
		pz += dz * along;
	}
	return {px, s.y, pz};
}

Result<std::unique_ptr<FieldSource>> romFieldSource(const rom::Image &image) {
	const fs::Tree tree(image);
	auto size = [&](const char *path) {
		auto a = tree.archive(path);
		return a ? a->size() : 0;
	};
	const formats::ZoneLimits limits{size("fielddata/areadata/area_data.narc"),
									 size("fielddata/mapmatrix/map_matrix.narc"), size("fielddata/script/scr_seq.narc"),
									 size("msgdata/pl_msg.narc"), size("fielddata/encountdata/pl_enc_data.narc"),
									 size("fielddata/eventdata/zone_event.narc")};
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size()) {
		return fail("the ARM9 code lies outside the ROM");
	}
	auto zones = formats::readZones(image.bytes().subspan(arm9.romOffset, arm9.size), arm9.ramAddress, limits);
	if (!zones) {
		return std::unexpected(zones.error());
	}
	return std::make_unique<RomSource>(image, std::move(*zones));
}

FieldWorld::FieldWorld(std::unique_ptr<FieldSource> source) : source_(std::move(source)) {}

Result<const FieldGrid *> FieldWorld::gridFor(std::uint16_t zone) {
	if (!gridOf_.contains(zone)) {
		auto number = source_->gridOf(zone);
		if (!number) {
			return std::unexpected(number.error());
		}
		gridOf_[zone] = *number;
	}
	const std::uint16_t number = gridOf_[zone];
	if (!grids_.contains(number)) {
		auto grid = source_->grid(number);
		if (!grid) {
			return std::unexpected(grid.error());
		}
		if (grid->blocks.size() != std::size_t{grid->width} * grid->height ||
			(!grid->zones.empty() && grid->zones.size() != grid->blocks.size())) {
			return fail("grid " + std::to_string(number) + ": planes of the wrong size");
		}
		grids_[number] = std::move(*grid);
	}
	return &grids_[number];
}

Result<const std::vector<formats::Warp> *> FieldWorld::warpsOf(std::uint16_t zone) {
	if (!warps_.contains(zone)) {
		auto w = source_->warps(zone);
		if (!w) {
			return std::unexpected(w.error());
		}
		warps_[zone] = std::move(*w);
	}
	return &warps_[zone];
}

namespace {

// The cell and the tile within its block, if the tile is on the grid.
struct Place {
	std::size_t cell = 0;
	std::int32_t lx = 0, lz = 0;
};

std::optional<Place> placeOf(const FieldGrid &g, std::int32_t x, std::int32_t z) {
	if (x < 0 || z < 0 || x >= g.width * kBlockTiles || z >= g.height * kBlockTiles) {
		return std::nullopt;
	}
	return Place{static_cast<std::size_t>(z / kBlockTiles) * g.width + static_cast<std::size_t>(x / kBlockTiles),
				 x % kBlockTiles, z % kBlockTiles};
}

}  // namespace

Result<std::int64_t> FieldWorld::permission(std::uint16_t zone, std::int32_t x, std::int32_t z) {
	auto g = gridFor(zone);
	if (!g) {
		return std::unexpected(g.error());
	}
	const auto at = placeOf(**g, x, z);
	if (!at || !(*g)->blocks[at->cell]) {
		return none;
	}
	// Rows by z (maps.md: a guess).
	return (*g)->blocks[at->cell]->permissions[static_cast<std::size_t>(at->lz * kBlockTiles + at->lx)];
}

Result<std::int64_t> FieldWorld::height(std::uint16_t zone, std::int32_t x, std::int32_t z, std::int32_t y) {
	auto g = gridFor(zone);
	if (!g) {
		return std::unexpected(g.error());
	}
	const auto at = placeOf(**g, x, z);
	if (!at || !(*g)->blocks[at->cell]) {
		return noHeight;
	}
	const formats::HeightMap &h = (*g)->blocks[at->cell]->heights;
	// The tile's middle, from the block's centre (maps.md: plates are in the block's own units, from its centre).
	const std::int64_t px = std::int64_t{at->lx * 16 + 8 - 256} << 12, pz = std::int64_t{at->lz * 16 + 8 - 256} << 12;
	const auto strip = std::ranges::find_if(h.strips, [&](const formats::Strip &s) { return s.value >= pz; });
	if (strip == h.strips.end()) {
		return noHeight;
	}
	std::int64_t best = noHeight;
	for (std::size_t k = strip->first; k < std::size_t{strip->first} + strip->count && k < h.access.size(); ++k) {
		if (h.access[k] >= h.plates.size()) {
			continue;
		}
		const formats::Plate &p = h.plates[h.access[k]];
		if (p.low >= h.points.size() || p.high >= h.points.size() || p.normal >= h.normals.size() ||
			p.constant >= h.constants.size()) {
			continue;
		}
		const auto &lo = h.points[p.low], &hi = h.points[p.high];
		if (px < lo[0] || px > hi[0] || pz < lo[1] || pz > hi[1]) {
			continue;
		}
		const auto &n = h.normals[p.normal];
		if (n[1] == 0) {
			continue;
		}
		// n . (x, y, z) + d = 0 (maps.md, Height: likely).
		const std::int64_t sum = (n[0] * px + n[2] * pz) / 4096 + h.constants[p.constant];
		const std::int64_t plateY = -sum * 4096 / n[1];
		if (best == noHeight || std::abs(plateY - y) < std::abs(best - y)) {
			best = plateY;
		}
	}
	return best;
}

Result<std::int64_t> FieldWorld::zoneAt(std::uint16_t zone, std::int32_t x, std::int32_t z) {
	auto g = gridFor(zone);
	if (!g) {
		return std::unexpected(g.error());
	}
	const auto at = placeOf(**g, x, z);
	if (!at || (*g)->zones.empty()) {
		return zone;
	}
	return (*g)->zones[at->cell];
}

Result<std::int64_t> FieldWorld::warpAt(std::uint16_t zone, std::int32_t x, std::int32_t z) {
	auto w = warpsOf(zone);
	if (!w) {
		return std::unexpected(w.error());
	}
	for (std::size_t i = 0; i < (*w)->size(); ++i) {
		if ((**w)[i].x == x && (**w)[i].z == z) {
			return static_cast<std::int64_t>(i);
		}
	}
	return none;
}

Result<formats::Warp> FieldWorld::warp(std::uint16_t zone, std::int64_t index) {
	auto w = warpsOf(zone);
	if (!w) {
		return std::unexpected(w.error());
	}
	if (index < 0 || static_cast<std::size_t>(index) >= (*w)->size()) {
		return fail("zone " + std::to_string(zone) + " has no warp " + std::to_string(index));
	}
	return (**w)[static_cast<std::size_t>(index)];
}

std::vector<lua::HostFunction> FieldWorld::hostFunctions() {
	using Args = std::span<const std::int64_t>;
	auto toLua = [](Result<std::int64_t> r) -> std::expected<std::int64_t, lua::Error> {
		if (!r) {
			return std::unexpected(lua::Error{r.error().message});
		}
		return *r;
	};
	auto zoneArg = [](std::int64_t v) { return static_cast<std::uint16_t>(std::clamp<std::int64_t>(v, 0, 0xFFFF)); };
	auto tileArg = [](std::int64_t v) { return static_cast<std::int32_t>(std::clamp<std::int64_t>(v, INT32_MIN, INT32_MAX)); };
	auto warpField = [this, toLua, zoneArg](Args a, int which) -> std::expected<std::int64_t, lua::Error> {
		auto w = warp(zoneArg(a[0]), a[1]);
		if (!w) {
			return toLua(std::unexpected(w.error()));
		}
		const std::int64_t values[] = {w->zone, w->arrival, w->x, w->z};
		return values[which];
	};
	return {
		{"permission", 3, [=, this](Args a) { return toLua(permission(zoneArg(a[0]), tileArg(a[1]), tileArg(a[2]))); }},
		{"height", 4,
		 [=, this](Args a) { return toLua(height(zoneArg(a[0]), tileArg(a[1]), tileArg(a[2]), tileArg(a[3]))); }},
		{"zone_at", 3, [=, this](Args a) { return toLua(zoneAt(zoneArg(a[0]), tileArg(a[1]), tileArg(a[2]))); }},
		{"warp_at", 3, [=, this](Args a) { return toLua(warpAt(zoneArg(a[0]), tileArg(a[1]), tileArg(a[2]))); }},
		{"warp_zone", 2, [=](Args a) { return warpField(a, 0); }},
		{"warp_arrival", 2, [=](Args a) { return warpField(a, 1); }},
		{"warp_x", 2, [=](Args a) { return warpField(a, 2); }},
		{"warp_z", 2, [=](Args a) { return warpField(a, 3); }},
	};
}

Result<Field> Field::load(const std::filesystem::path &folder, FieldWorld &world) {
	auto sources = lua::Rules::read(folder);
	if (!sources) {
		return fail(sources.error().message);
	}
	return compile(*sources, world);
}

Result<Field> Field::compile(std::span<const lua::Source> sources, FieldWorld &world) {
	const auto host = world.hostFunctions();
	auto rules = lua::Rules::compile(sources, host);
	if (!rules) {
		return fail(rules.error().message);
	}
	return Field(std::move(*rules));
}

Result<FieldState> Field::step(const FieldState &state, const FieldInput &input) {
	auto fields = fieldsOf(state);
	const std::array<lua::Field, 3> in{{{"dx", std::clamp<std::int64_t>(input.dx, -1, 1), -1, 1},
										{"dz", std::clamp<std::int64_t>(input.dz, -1, 1), -1, 1},
										{"run", input.run ? 1 : 0, 0, 1}}};
	if (auto r = rules_.step(fields, in); !r) {
		return fail(r.error().message);
	}
	return stateOf(fields);
}

}  // namespace pt::sim
