#include "convert/model.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

#include "formats/model_texture.h"

namespace pt::convert {

namespace {

constexpr float kUnit = 1.0f / formats::kOne;
constexpr float kNormalOne = 512;  // a normal's components have 9 fraction bits
constexpr std::uint32_t kLightBits = 15;  // of the polygon attributes: lights 0 to 3
constexpr std::uint32_t kPolygonIdAt = 24, kPolygonIdBits = 63;  // and the polygon ID
constexpr std::uint32_t kFogBit = 1 << 15;                    // and whether fog covers it
constexpr unsigned kAmbientAt = 16;  // the bit of the second color in a word of two: ambient, emission

std::int32_t signExtend(std::uint32_t value, unsigned bits) {
	const std::uint32_t sign = 1u << (bits - 1);
	return static_cast<std::int32_t>((value & ((1u << bits) - 1)) ^ sign) - static_cast<std::int32_t>(sign);
}

// Turns one shape's display list into triangles (models.md, "Display lists").
class Builder {
public:
	explicit Builder(Mesh &mesh) : mesh_(mesh) {}

	void shape(const formats::Shape &shape, std::uint16_t node, float scale, const std::map<std::uint32_t, std::uint16_t> &slots,
			   std::array<std::uint8_t, 4> color, bool lit) {
		std::array<std::int32_t, 3> p{0, 0, 0};
		std::array<float, 3> normal{0, 0, 0};
		std::array<float, 2> uv{0, 0};
		std::array<float, 3> extra{1, 1, 1};
		std::uint16_t current = node;
		for (const formats::GeometryCommand &c : shape.commands) {
			const auto &a = c.params;
			switch (c.op) {
			case 0x40: flush(); primitive_ = a[0] & 3; break;
			case 0x41: flush(); break;
			case 0x14:
				// A matrix the render commands stored; its node, when they did.
				if (auto found = slots.find(a[0] & 31); found != slots.end()) {
					current = found->second;
				}
				extra = {1, 1, 1};
				break;
			case 0x1B:
				for (std::size_t k = 0; k < 3; ++k) {
					extra[k] *= static_cast<float>(static_cast<std::int32_t>(a[k])) * kUnit;
				}
				break;
			case 0x20: color = formats::color(static_cast<std::uint16_t>(a[0])); color[3] = alpha_; break;
			case 0x21:
				for (std::size_t k = 0; k < 3; ++k) {
					normal[k] = static_cast<float>(signExtend(a[0] >> (10 * k), 10)) / kNormalOne;
				}
				break;
			case 0x22:
				uv = {static_cast<float>(signExtend(a[0], 16)) / 16, static_cast<float>(signExtend(a[0] >> 16, 16)) / 16};
				break;
			case 0x23: p = {signExtend(a[0], 16), signExtend(a[0] >> 16, 16), signExtend(a[1], 16)}; break;
			case 0x24: p = {signExtend(a[0], 10) * 64, signExtend(a[0] >> 10, 10) * 64, signExtend(a[0] >> 20, 10) * 64}; break;
			case 0x25: p[0] = signExtend(a[0], 16); p[1] = signExtend(a[0] >> 16, 16); break;
			case 0x26: p[0] = signExtend(a[0], 16); p[2] = signExtend(a[0] >> 16, 16); break;
			case 0x27: p[1] = signExtend(a[0], 16); p[2] = signExtend(a[0] >> 16, 16); break;
			case 0x28:
				for (std::size_t k = 0; k < 3; ++k) {
					p[k] += signExtend(a[0] >> (10 * k), 10);
				}
				break;
			default: break;
			}
			if (c.op >= 0x23 && c.op <= 0x28) {
				MeshVertex v;
				for (std::size_t k = 0; k < 3; ++k) {
					v.position[k] = static_cast<float>(p[k]) * kUnit * scale * extra[k];
				}
				v.uv = uv;
				v.color = color;
				v.node = current;
				if (lit) {
					v.normal = normal;
				}
				pending_.push_back(v);
			}
		}
		flush();
	}

	std::uint8_t alpha_ = 255;

private:
	void triangle(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
		mesh_.indices.insert(mesh_.indices.end(), {a, b, c});
	}

	// The vertices since the last begin, as triangles: separate triangles, separate quads, a triangle strip or a quad
	// strip.
	void flush() {
		const auto base = static_cast<std::uint32_t>(mesh_.vertices.size());
		const auto n = static_cast<std::uint32_t>(pending_.size());
		mesh_.vertices.insert(mesh_.vertices.end(), pending_.begin(), pending_.end());
		pending_.clear();
		switch (primitive_) {
		case 0:
			for (std::uint32_t i = 0; i + 3 <= n; i += 3) {
				triangle(base + i, base + i + 1, base + i + 2);
			}
			break;
		case 1:
			for (std::uint32_t i = 0; i + 4 <= n; i += 4) {
				triangle(base + i, base + i + 1, base + i + 2);
				triangle(base + i, base + i + 2, base + i + 3);
			}
			break;
		case 2:
			for (std::uint32_t i = 0; i + 3 <= n; ++i) {
				i % 2 == 0 ? triangle(base + i, base + i + 1, base + i + 2) : triangle(base + i + 1, base + i, base + i + 2);
			}
			break;
		case 3:
			for (std::uint32_t i = 0; i + 4 <= n; i += 2) {
				triangle(base + i, base + i + 1, base + i + 3);
				triangle(base + i, base + i + 3, base + i + 2);
			}
			break;
		default: break;
		}
	}

	Mesh &mesh_;
	std::vector<MeshVertex> pending_;
	std::uint32_t primitive_ = 0;
};

// Byte writing and checked reading for save and load.
struct Writer {
	std::vector<std::uint8_t> out;
	void raw(const void *data, std::size_t size) {
		const auto *p = static_cast<const std::uint8_t *>(data);
		out.insert(out.end(), p, p + size);
	}
	void u32(std::uint32_t v) { raw(&v, 4); }
	void string(const std::string &s) {
		u32(static_cast<std::uint32_t>(s.size()));
		raw(s.data(), s.size());
	}
	template <typename T> void vector(const std::vector<T> &v) {
		u32(static_cast<std::uint32_t>(v.size()));
		raw(v.data(), v.size() * sizeof(T));
	}
};

struct ReaderBytes {
	std::span<const std::uint8_t> in;
	std::size_t at = 0;
	bool ok = true;
	void raw(void *data, std::size_t size) {
		if (!ok || size > in.size() - at) {
			ok = false;
			return;
		}
		if (size == 0) {
			return;  // an empty vector's data may be null, which memcpy must not get
		}
		std::memcpy(data, in.data() + at, size);
		at += size;
	}
	std::uint32_t u32() {
		std::uint32_t v = 0;
		raw(&v, 4);
		return v;
	}
	std::string string() {
		const std::uint32_t n = u32();
		if (!ok || n > in.size() - at) {
			ok = false;
			return {};
		}
		std::string s(reinterpret_cast<const char *>(in.data() + at), n);
		at += n;
		return s;
	}
	template <typename T> void vector(std::vector<T> &v) {
		const std::uint32_t n = u32();
		if (!ok || n > (in.size() - at) / sizeof(T)) {
			ok = false;
			return;
		}
		v.resize(n);
		raw(v.data(), n * sizeof(T));
	}
};

constexpr std::uint32_t kMeshMagic = 0x48534D50;  // "PMSH"
constexpr std::size_t kSavedVertexSize = 38;  // position, uv, color, node and normal as save writes them

}  // namespace

Result<Mesh> toMesh(const formats::Model &model) {
	if (model.skinned) {
		return std::unexpected(Error{"model " + model.name + " is skinned (render command 0x09), which is not supported yet"});
	}
	Mesh mesh;
	for (const formats::Node &node : model.nodes) {
		mesh.rest.push_back(node.rest);
	}
	for (const formats::Material &m : model.materials) {
		mesh.materials.push_back({m.texture, m.palette, static_cast<std::uint8_t>(m.alpha()), m.repeatS(), m.repeatT(), m.mirrorS(),
								  m.mirrorT(), m.name});
		MeshMaterial &added = mesh.materials.back();
		added.lights = static_cast<std::uint8_t>(m.polygon & kLightBits);
		added.polygonId = static_cast<std::uint8_t>(m.polygon >> kPolygonIdAt & kPolygonIdBits);
		added.fogged = (m.polygon & kFogBit) != 0;
		added.move = m.move;
		for (std::size_t k = 0; k < 3; ++k) {
			added.diffuse[k] = static_cast<std::uint8_t>(m.diffuseAmbient >> (5 * k) & 31);
			added.ambient[k] = static_cast<std::uint8_t>(m.diffuseAmbient >> (kAmbientAt + 5 * k) & 31);
			added.specular[k] = static_cast<std::uint8_t>(m.specularEmission >> (5 * k) & 31);
			added.emission[k] = static_cast<std::uint8_t>(m.specularEmission >> (kAmbientAt + 5 * k) & 31);
		}
	}
	std::vector<bool> visible(model.nodes.size(), true);
	std::map<std::uint32_t, std::uint16_t> slots;
	std::uint16_t node = 0;
	std::uint32_t material = 0;
	bool scaled = false;
	Builder builder(mesh);
	for (const formats::RenderCommand &c : model.commands) {
		const auto &a = c.params;
		const std::uint8_t base = c.op & 0x1F, variant = c.op >> 5;
		switch (base) {
		case formats::render_op::kVisibility: visible[a[0]] = a[1] != 0; break;
		case formats::render_op::kRestore:
			if (auto found = slots.find(a[0]); found != slots.end()) {
				node = found->second;
			}
			break;
		case formats::render_op::kMaterial: material = a[0]; break;
		case formats::render_op::kNode:
		case formats::render_op::kBillboard:
		case formats::render_op::kBillboardY: {
			// Node and parent for 0x06; billboards name only a node, built on the matrix in use.
			const std::uint16_t parent = base == formats::render_op::kNode ? a[1] : node;
			node = a[0];
			if (node >= model.nodes.size() || parent >= model.nodes.size()) {
				return std::unexpected(Error{"a render command names a node that is not there"});
			}
			mesh.links.push_back({node, parent});
			if (base == formats::render_op::kBillboard && std::ranges::find(mesh.billboards, node) == mesh.billboards.end()) {
				mesh.billboards.push_back(node);
			}
			const std::size_t slotAt = base == formats::render_op::kNode ? 3 : 1;
			if ((variant == 1 || variant == 3) && a.size() > slotAt) {
				slots[a[slotAt]] = node;
			}
			break;
		}
		case formats::render_op::kScaleUp & 0x1F:
			scaled = variant == 0;  // 0x0B up, 0x2B back down
			break;
		case formats::render_op::kShape: {
			if (!visible[node]) {
				break;
			}
			const auto first = static_cast<std::uint32_t>(mesh.indices.size());
			const formats::Material &m = model.materials[material];
			// A material's diffuse color stands for vertex colors when its bit 15 says so, unless lights are on and the
			// shape has normals: then the DS lights it. Lit vertices carry their normals and stay white here, so a
			// drawing that does not light them draws them fully lit (models.md, Lighting; open-items.md O21).
			const bool lit = (m.polygon & kLightBits) != 0 && (model.shapes[a[0]].flags & 1) != 0;
			std::array<std::uint8_t, 4> color{255, 255, 255, 255};
			if (!lit && (m.diffuseAmbient >> 15 & 1) != 0) {
				color = formats::color(static_cast<std::uint16_t>(m.diffuseAmbient & 0x7FFF));
			}
			builder.alpha_ = static_cast<std::uint8_t>(m.alpha() * 255 / 31);
			color[3] = builder.alpha_;
			builder.shape(model.shapes[a[0]], node, scaled ? static_cast<float>(model.positionScale) * kUnit : 1.0f, slots, color, lit);
			const auto count = static_cast<std::uint32_t>(mesh.indices.size()) - first;
			if (!mesh.batches.empty() && mesh.batches.back().material == material && mesh.batches.back().first + mesh.batches.back().count == first) {
				mesh.batches.back().count += count;
			} else if (count > 0) {
				mesh.batches.push_back({first, count, material});
			}
			break;
		}
		default: break;
		}
	}
	return mesh;
}

std::vector<std::uint8_t> save(const Mesh &mesh) {
	Writer w;
	w.u32(kMeshMagic);
	// Field by field: the struct's padding would put bytes of no value into the cache.
	w.u32(static_cast<std::uint32_t>(mesh.vertices.size()));
	for (const MeshVertex &v : mesh.vertices) {
		w.raw(v.position.data(), 12);
		w.raw(v.uv.data(), 8);
		w.raw(v.color.data(), 4);
		w.raw(&v.node, 2);
		w.raw(v.normal.data(), 12);
	}
	w.vector(mesh.indices);
	w.vector(mesh.batches);
	w.u32(static_cast<std::uint32_t>(mesh.materials.size()));
	for (const MeshMaterial &m : mesh.materials) {
		w.string(m.name);
		w.string(m.texture);
		w.string(m.palette);
		const std::array<std::uint8_t, 6> flags{m.alpha, m.repeatS, m.repeatT, m.mirrorS, m.mirrorT, m.fogged};
		w.raw(flags.data(), flags.size());
		w.raw(&m.lights, 1);
		w.raw(&m.polygonId, 1);
		w.raw(m.diffuse.data(), 3);
		w.raw(m.ambient.data(), 3);
		w.raw(m.specular.data(), 3);
		w.raw(m.emission.data(), 3);
		const formats::TextureMove move = m.move.value_or(formats::TextureMove{});
		const std::uint8_t hasMove = m.move ? 1 : 0;
		w.raw(&hasMove, 1);
		for (const float part : {move.scaleS, move.scaleT, move.sine, move.cosine, move.translateS, move.translateT}) {
			w.raw(&part, sizeof(part));
		}
	}
	w.vector(mesh.links);
	w.vector(mesh.billboards);
	w.vector(mesh.rest);
	return w.out;
}

Result<Mesh> loadMesh(std::span<const std::uint8_t> bytes) {
	ReaderBytes r{bytes};
	Mesh mesh;
	if (r.u32() != kMeshMagic) {
		return std::unexpected(Error{"not a converted mesh"});
	}
	const std::uint32_t vertices = r.u32();
	if (!r.ok || vertices > (bytes.size() - r.at) / kSavedVertexSize) {
		return std::unexpected(Error{"a converted mesh that does not read back whole"});
	}
	mesh.vertices.resize(vertices);
	for (MeshVertex &v : mesh.vertices) {
		r.raw(v.position.data(), 12);
		r.raw(v.uv.data(), 8);
		r.raw(v.color.data(), 4);
		r.raw(&v.node, 2);
		r.raw(v.normal.data(), 12);
	}
	r.vector(mesh.indices);
	r.vector(mesh.batches);
	const std::uint32_t materials = r.u32();
	for (std::uint32_t i = 0; r.ok && i < materials; ++i) {
		MeshMaterial m;
		m.name = r.string();
		m.texture = r.string();
		m.palette = r.string();
		std::array<std::uint8_t, 6> flags{};
		r.raw(flags.data(), flags.size());
		m.alpha = flags[0];
		m.repeatS = flags[1] != 0;
		m.repeatT = flags[2] != 0;
		m.mirrorS = flags[3] != 0;
		m.mirrorT = flags[4] != 0;
		m.fogged = flags[5] != 0;
		r.raw(&m.lights, 1);
		r.raw(&m.polygonId, 1);
		r.raw(m.diffuse.data(), 3);
		r.raw(m.ambient.data(), 3);
		r.raw(m.specular.data(), 3);
		r.raw(m.emission.data(), 3);
		formats::TextureMove move;
		std::uint8_t hasMove = 0;
		r.raw(&hasMove, 1);
		for (float *part : {&move.scaleS, &move.scaleT, &move.sine, &move.cosine, &move.translateS, &move.translateT}) {
			r.raw(part, sizeof(*part));
		}
		if (hasMove != 0) {
			m.move = move;
		}
		mesh.materials.push_back(std::move(m));
	}
	r.vector(mesh.links);
	r.vector(mesh.billboards);
	r.vector(mesh.rest);
	if (!r.ok || r.at != bytes.size()) {
		return std::unexpected(Error{"a converted mesh that does not read back whole"});
	}
	for (const MeshBatch &b : mesh.batches) {
		if (b.material >= mesh.materials.size() || b.first > mesh.indices.size() || b.count > mesh.indices.size() - b.first) {
			return std::unexpected(Error{"a converted mesh with a batch out of range"});
		}
	}
	for (const std::uint32_t i : mesh.indices) {
		if (i >= mesh.vertices.size()) {
			return std::unexpected(Error{"a converted mesh with an index out of range"});
		}
	}
	for (const MeshVertex &v : mesh.vertices) {
		if (v.node >= mesh.rest.size()) {
			return std::unexpected(Error{"a converted mesh with a vertex of a node that is not there"});
		}
	}
	for (const NodeLink &l : mesh.links) {
		if (l.node >= mesh.rest.size() || l.parent >= mesh.rest.size()) {
			return std::unexpected(Error{"a converted mesh with a link to a node that is not there"});
		}
	}
	for (const std::uint16_t node : mesh.billboards) {
		if (node >= mesh.rest.size()) {
			return std::unexpected(Error{"a converted mesh with a billboard node that is not there"});
		}
	}
	return mesh;
}

Matrix multiply(const Matrix &a, const Matrix &b) {
	Matrix m{};
	for (std::size_t col = 0; col < 4; ++col) {
		for (std::size_t row = 0; row < 4; ++row) {
			float sum = 0;
			for (std::size_t k = 0; k < 4; ++k) {
				sum += a[k * 4 + row] * b[col * 4 + k];
			}
			m[col * 4 + row] = sum;
		}
	}
	return m;
}

Matrix toMatrix(const formats::Transform &t) {
	// The DS multiplies row vectors by its matrices, so a rotation stored row by row is, for column vectors, its
	// transpose: element (row, col) of the stored matrix goes to (col, row) here (models.md).
	Matrix m{};
	for (std::size_t row = 0; row < 3; ++row) {
		for (std::size_t col = 0; col < 3; ++col) {
			// Rotation then scale, applied to a vector: v' = R (S v).
			m[col * 4 + row] = static_cast<float>(t.rotation[col * 3 + row]) * kUnit * static_cast<float>(t.scale[col]) * kUnit;
		}
		m[12 + row] = static_cast<float>(t.translation[row]) * kUnit;
	}
	m[15] = 1;
	return m;
}

Result<std::vector<Matrix>> pose(const Mesh &mesh, const formats::JointAnimation *animation, std::uint32_t frame,
								 const ViewAxes *view) {
	std::vector<Matrix> world(mesh.rest.size());
	for (std::size_t i = 0; i < world.size(); ++i) {
		world[i] = toMatrix(mesh.rest[i]);
	}
	for (const NodeLink &link : mesh.links) {
		formats::Transform local = mesh.rest[link.node];
		if (animation != nullptr) {
			auto sampled = animation->sample(link.node, frame);
			if (!sampled) {
				return std::unexpected(sampled.error());
			}
			if (*sampled) {
				local = **sampled;
			}
		}
		Matrix &m = world[link.node];
		m = link.parent == link.node ? toMatrix(local) : multiply(world[link.parent], toMatrix(local));
		if (view != nullptr && std::ranges::find(mesh.billboards, link.node) != mesh.billboards.end()) {
			const std::array<const std::array<float, 3> *, 3> axes{&view->right, &view->up, &view->back};
			for (std::size_t c = 0; c < 3; ++c) {
				const float length = std::hypot(m[4 * c], m[4 * c + 1], m[4 * c + 2]);
				for (std::size_t r = 0; r < 3; ++r) {
					m[4 * c + r] = (*axes[c])[r] * length;
				}
			}
		}
	}
	return world;
}

}  // namespace pt::convert
