#include "formats/model.h"

#include <algorithm>

#include "rom/bytes.h"

namespace pt::formats {

namespace {

constexpr std::size_t kMaterialSize = 44;  // without its texture matrix

// Parameter bytes of each render command (models.md); 0x09 counts its own.
constexpr int renderParams(std::uint8_t op) {
	switch (op) {
	case 0x00: case 0x01: case 0x0B: case 0x2B: return 0;
	case 0x03: case 0x04: case 0x24: case 0x44: case 0x05: case 0x07: case 0x08: return 1;
	case 0x02: case 0x27: case 0x47: case 0x28: case 0x48: case 0x0C: case 0x0D: return 2;
	case 0x06: case 0x67: case 0x68: return 3;
	case 0x26: case 0x46: return 4;
	case 0x66: return 5;
	default: return -1;
	}
}

// Parameter words of each geometry command (the DS's).
constexpr int geometryParams(std::uint8_t op) {
	switch (op) {
	case 0x00: case 0x11: case 0x15: case 0x41: return 0;
	case 0x10: case 0x12: case 0x13: case 0x14: case 0x20: case 0x21: case 0x22: case 0x24: case 0x25: case 0x26:
	case 0x27: case 0x28: case 0x29: case 0x2A: case 0x2B: case 0x30: case 0x31: case 0x32: case 0x33: case 0x40:
	case 0x50: case 0x60: case 0x72: return 1;
	case 0x23: case 0x71: return 2;
	case 0x1B: case 0x1C: case 0x70: return 3;
	case 0x1A: return 9;
	case 0x17: case 0x19: return 12;
	case 0x16: case 0x18: return 16;
	case 0x34: return 32;
	default: return -1;
	}
}

#define PT_TRY(var, expr)                                                                                              \
	auto var = (expr);                                                                                                 \
	if (!var) {                                                                                                        \
		return std::unexpected(var.error());                                                                           \
	}

Result<Transform> readNode(const Reader &r, std::size_t at) {
	PT_TRY(flags, r.u16(at));
	PT_TRY(first, r.s16(at + 2));
	Transform t;
	std::size_t p = at + 4;
	if ((*flags & 1) == 0) {
		for (std::size_t k = 0; k < 3; ++k) {
			PT_TRY(v, r.s32(p + 4 * k));
			t.translation[k] = *v;
		}
		p += 12;
	}
	if ((*flags & 2) == 0) {
		if ((*flags & 8) != 0) {
			PT_TRY(a, r.s16(p));
			PT_TRY(b, r.s16(p + 2));
			const unsigned index = *flags >> 4 & 15;
			if (index > 8) {
				return std::unexpected(Error{"node pivot index past 8"});
			}
			t.rotation = pivotRotation(index, (*flags >> 8 & 1) != 0, (*flags >> 9 & 1) != 0, (*flags >> 10 & 1) != 0, *a, *b);
			p += 4;
		} else {
			t.rotation[0] = *first;
			for (std::size_t k = 0; k < 8; ++k) {
				PT_TRY(v, r.s16(p + 2 * k));
				t.rotation[k + 1] = *v;
			}
			p += 16;
		}
	}
	if ((*flags & 4) == 0) {
		for (std::size_t k = 0; k < 3; ++k) {
			PT_TRY(v, r.s32(p + 4 * k));
			t.scale[k] = *v;
		}
	}
	return t;
}

Result<std::vector<GeometryCommand>> readDisplayList(Bytes list) {
	std::vector<GeometryCommand> out;
	std::size_t p = 0;
	while (p < list.size()) {
		if (!rom::fits(list, p, 4)) {
			return std::unexpected(Error{"display list ends inside a packed word"});
		}
		const std::array<std::uint8_t, 4> ops{list[p], list[p + 1], list[p + 2], list[p + 3]};
		p += 4;
		for (const std::uint8_t op : ops) {
			const int n = geometryParams(op);
			if (n < 0) {
				return std::unexpected(Error{"display list: unknown geometry command " + std::to_string(op)});
			}
			if (!rom::fits(list, p, 4 * static_cast<std::size_t>(n))) {
				return std::unexpected(Error{"display list: parameters past the end"});
			}
			GeometryCommand command{op, {}};
			for (int k = 0; k < n; ++k) {
				command.params.push_back(rom::le32(list, p));
				p += 4;
			}
			out.push_back(std::move(command));
		}
	}
	return out;
}

}  // namespace

Result<std::optional<TextureMove>> ownTextureMove(std::span<const std::uint8_t> material) {
	// Of the flags: it has a matrix, and that this has no scale, turn or shift.
	constexpr unsigned kHas = 1, kNoScale = 2, kNoTurn = 4, kNoShift = 8;
	constexpr float kUnits = 4096;
	const Reader r(material);
	PT_TRY(flags, r.u16(30));
	if ((*flags & kHas) == 0) {
		return std::optional<TextureMove>{};
	}
	TextureMove move;
	std::size_t at = kMaterialSize;
	const auto pair = [&](float &a, float &b) -> Result<void> {
		PT_TRY(words, r.span(at, 8));
		a = static_cast<float>(static_cast<std::int32_t>(rom::le32(*words, 0))) / kUnits;
		b = static_cast<float>(static_cast<std::int32_t>(rom::le32(*words, 4))) / kUnits;
		at += 8;
		return {};
	};
	if ((*flags & kNoScale) == 0) {
		PT_TRY(scale, pair(move.scaleS, move.scaleT));
	}
	if ((*flags & kNoTurn) == 0) {
		PT_TRY(turn, r.span(at, 4));
		move.sine = static_cast<float>(static_cast<std::int16_t>(rom::le16(*turn, 0))) / kUnits;
		move.cosine = static_cast<float>(static_cast<std::int16_t>(rom::le16(*turn, 2))) / kUnits;
		at += 4;
	}
	if ((*flags & kNoShift) == 0) {
		PT_TRY(shift, pair(move.translateS, move.translateT));
	}
	return std::optional(move);
}

std::array<std::int32_t, 9> pivotRotation(unsigned index, bool negative, bool flipC, bool flipD, std::int32_t a, std::int32_t b) {
	std::array<std::int32_t, 9> m{};
	const unsigned row = index / 3, col = index % 3;
	m[index] = negative ? -kOne : kOne;
	std::array<unsigned, 2> rows{}, cols{};
	for (unsigned i = 0, nr = 0, nc = 0; i < 3; ++i) {
		if (i != row) {
			rows[nr++] = i;
		}
		if (i != col) {
			cols[nc++] = i;
		}
	}
	m[rows[0] * 3 + cols[0]] = a;
	m[rows[0] * 3 + cols[1]] = b;
	m[rows[1] * 3 + cols[0]] = flipC ? -b : b;
	m[rows[1] * 3 + cols[1]] = flipD ? -a : a;
	return m;
}

Result<Model> Model::readFile(Bytes file, bool embedded) {
	auto blocks = readBlocks(file, "BMD0", 2, !embedded);
	if (!blocks) {
		return std::unexpected(blocks.error());
	}
	const NitroBlock *block = findBlock(*blocks, "MDL0");
	if (block == nullptr) {
		return std::unexpected(Error{"the file has no model block (MDL0)"});
	}
	auto models = readDictionary(Reader(block->data), 8, 4);
	if (!models) {
		return std::unexpected(within("MDL0", models.error()));
	}
	if (models->size() != 1) {
		return std::unexpected(Error{"MDL0 holds " + std::to_string(models->size()) + " models, not one"});
	}
	return read(block->data, rom::le32((*models)[0].entry, 0), (*models)[0].name);
}

Result<Model> Model::read(Bytes block, std::size_t at, std::string name) {
	const Reader whole(block);
	PT_TRY(size, whole.u32(at));
	PT_TRY(bytes, whole.span(at, *size));
	const Reader r(*bytes);
	PT_TRY(head, r.span(0, 0x40));
	const std::size_t commands = rom::le32(*head, 4), materials = rom::le32(*head, 8), shapes = rom::le32(*head, 12),
					  skin = rom::le32(*head, 16);
	if (!(0x40 < commands && commands < materials && materials < shapes && shapes <= skin && skin <= *size)) {
		return std::unexpected(Error{"model " + name + ": sections out of order"});
	}
	Model model;
	model.name = std::move(name);
	model.positionScale = static_cast<std::int32_t>(rom::le32(*head, 0x1C));
	model.vertices = rom::le16(*head, 0x24);
	model.triangles = rom::le16(*head, 0x28);
	model.quads = rom::le16(*head, 0x2A);
	for (std::size_t k = 0; k < 6; ++k) {
		model.box[k] = static_cast<std::int16_t>(rom::le16(*head, 0x2C + 2 * k));
	}
	model.boxScale = static_cast<std::int32_t>(rom::le32(*head, 0x38));
	model.skinned = skin < *size;

	auto nodes = readDictionary(r, 0x40, 4);
	if (!nodes) {
		return std::unexpected(within("nodes", nodes.error()));
	}
	for (const Named &entry : *nodes) {
		auto rest = readNode(r, 0x40 + rom::le32(entry.entry, 0));
		if (!rest) {
			return std::unexpected(within("node " + entry.name, rest.error()));
		}
		model.nodes.push_back({entry.name, *rest});
	}

	for (std::size_t p = commands;;) {
		if (p >= materials) {
			return std::unexpected(Error{"render commands do not end"});
		}
		const std::uint8_t op = (*bytes)[p];
		std::size_t n = 0;
		if (op == render_op::kSkin) {
			PT_TRY(count, r.u8(p + 2));
			n = 2 + 3 * std::size_t{*count};
		} else if (const int params = renderParams(op); params >= 0) {
			n = static_cast<std::size_t>(params);
		} else {
			return std::unexpected(Error{"unknown render command " + std::to_string(op)});
		}
		PT_TRY(params, r.span(p + 1, n));
		if (p + 1 + n > materials) {
			return std::unexpected(Error{"render commands run into the materials"});
		}
		model.commands.push_back({op, std::vector<std::uint8_t>(params->begin(), params->end())});
		p += 1 + n;
		if (op == render_op::kEnd) {
			break;
		}
	}

	PT_TRY(texturePairs, r.u16(materials));
	PT_TRY(palettePairs, r.u16(materials + 2));
	auto named = readDictionary(r, materials + 4, 4);
	if (!named) {
		return std::unexpected(within("materials", named.error()));
	}
	for (const Named &entry : *named) {
		const std::size_t o = materials + rom::le32(entry.entry, 0);
		PT_TRY(m, r.span(o, kMaterialSize));
		Material material;
		material.name = entry.name;
		material.diffuseAmbient = rom::le32(*m, 4);
		material.specularEmission = rom::le32(*m, 8);
		material.polygon = rom::le32(*m, 12);
		material.textureParameters = rom::le32(*m, 20);
		material.flags = rom::le16(*m, 30);
		PT_TRY(record, r.span(o, std::max<std::size_t>(rom::le16(*m, 2), kMaterialSize)));
		auto move = ownTextureMove(*record);
		if (!move) {
			return std::unexpected(within("material " + entry.name, move.error()));
		}
		material.move = *move;
		model.materials.push_back(std::move(material));
	}
	for (const auto &[offset, texture] : {std::pair{std::size_t{*texturePairs}, true}, {std::size_t{*palettePairs}, false}}) {
		auto pairs = readDictionary(r, materials + offset, 4);
		if (!pairs) {
			return std::unexpected(within("material pairings", pairs.error()));
		}
		for (const Named &entry : *pairs) {
			PT_TRY(ids, r.span(materials + rom::le16(entry.entry, 0), entry.entry[2]));
			for (const std::uint8_t id : *ids) {
				if (id >= model.materials.size()) {
					return std::unexpected(Error{"a pairing names material " + std::to_string(id) + ", which is not there"});
				}
				(texture ? model.materials[id].texture : model.materials[id].palette) = entry.name;
			}
		}
	}

	auto shapeNames = readDictionary(r, shapes, 4);
	if (!shapeNames) {
		return std::unexpected(within("shapes", shapeNames.error()));
	}
	for (const Named &entry : *shapeNames) {
		const std::size_t o = shapes + rom::le32(entry.entry, 0);
		PT_TRY(header, r.span(o, 16));
		PT_TRY(list, r.span(o + rom::le32(*header, 8), rom::le32(*header, 12)));
		auto decoded = readDisplayList(*list);
		if (!decoded) {
			return std::unexpected(within("shape " + entry.name, decoded.error()));
		}
		model.shapes.push_back({entry.name, rom::le32(*header, 4), std::move(*decoded)});
	}

	for (const RenderCommand &c : model.commands) {
		const auto base = c.op & 0x1F;
		const bool bad = (base == render_op::kMaterial && c.params[0] >= model.materials.size()) ||
						 (base == render_op::kShape && c.params[0] >= model.shapes.size()) ||
						 (base == render_op::kNode && (c.params[0] >= model.nodes.size() || c.params[1] >= model.nodes.size())) ||
						 (base == render_op::kVisibility && c.params[0] >= model.nodes.size());
		if (bad) {
			return std::unexpected(Error{"a render command names a node, material or shape that is not there"});
		}
	}
	return model;
}

}  // namespace pt::formats
