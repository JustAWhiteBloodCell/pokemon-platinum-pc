#include "formats/model_animation.h"

#include <cmath>

#include "rom/bytes.h"

namespace pt::formats {

namespace {

constexpr std::size_t kPivot = 6, kMatrix = 10;

std::int32_t signExtend(std::uint32_t value, unsigned bits) {
	const std::uint32_t sign = 1u << (bits - 1);
	return static_cast<std::int32_t>((value ^ sign) - sign);
}

// The one animation of a BMA0, BTA0 or BTP0 file: its bytes to the block's end, and its frame count.
Result<std::pair<Bytes, std::uint16_t>> oneAnimation(Bytes file, std::string_view tag, std::string_view block,
													 std::string_view magic) {
	auto blocks = readBlocks(file, tag, 1);
	if (!blocks) {
		return std::unexpected(blocks.error());
	}
	const NitroBlock *found = findBlock(*blocks, block);
	if (found == nullptr) {
		return std::unexpected(Error{std::string(tag) + " has no " + std::string(block) + " block"});
	}
	const Reader b(found->data);
	auto entries = readDictionary(b, 8, 4);
	if (!entries || entries->size() != 1) {
		return std::unexpected(Error{std::string(block) + " must hold one animation"});
	}
	const std::size_t at = rom::le32((*entries)[0].entry, 0);
	auto head = b.span(at, 8);
	if (!head || std::string_view(reinterpret_cast<const char *>(head->data()), 4) != magic || rom::le16(*head, 4) == 0) {
		return std::unexpected(Error{std::string(block) + ": not an animation, or no frames"});
	}
	return std::pair(found->data.subspan(at), rom::le16(*head, 4));
}

// A 16-byte zero-padded name at `at`.
Result<std::string> nameAt(const Reader &r, std::size_t at) {
	auto bytes = r.span(at, 16);
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	std::string name(reinterpret_cast<const char *>(bytes->data()), 16);
	name.resize(name.find('\0') == std::string::npos ? 16 : name.find('\0'));
	return name;
}

template <typename T>
std::optional<T> lookUpFrame(const std::vector<std::pair<std::string, std::vector<T>>> &materials, std::string_view name,
							 std::uint32_t frame, std::uint16_t frames) {
	for (const auto &[n, values] : materials) {
		if (n == name) {
			return values[frame % frames];
		}
	}
	return std::nullopt;
}

}  // namespace

Result<MaterialAnimation> MaterialAnimation::readFile(Bytes file) {
	auto one = oneAnimation(file, "BMA0", "MAT0", std::string_view("M\0AM", 4));
	if (!one) {
		return std::unexpected(one.error());
	}
	const Reader r(one->first);
	MaterialAnimation anim;
	anim.frames_ = one->second;
	auto entries = readDictionary(r, 8, 20);
	if (!entries) {
		return std::unexpected(within("MAT0 materials", entries.error()));
	}
	for (const Named &e : *entries) {
		std::vector<MaterialLook> looks(anim.frames_);
		for (std::size_t k = 0; k < 5; ++k) {
			const std::uint16_t value = rom::le16(e.entry, 4 * k), info = rom::le16(e.entry, 4 * k + 2);
			if ((info & 0x1FFF) != anim.frames_ || (info >> 14) != 0) {
				return std::unexpected(Error{"MAT0 track: frames or flags not as described (animations-3d.md)"});
			}
			const bool constant = (info & 0x2000) != 0;
			const std::size_t width = k == 4 ? 1 : 2;
			Bytes values;
			if (!constant) {
				auto span = r.span(value, width * anim.frames_);
				if (!span) {
					return std::unexpected(within("MAT0 track values", span.error()));
				}
				values = *span;
			}
			for (std::size_t f = 0; f < anim.frames_; ++f) {
				const std::uint16_t v = constant ? value : (width == 1 ? values[f] : rom::le16(values, 2 * f));
				if (k == 4 ? v > 31 : v >= 0x8000) {
					return std::unexpected(Error{"MAT0 track: a value out of range"});
				}
				std::uint16_t *colors[] = {&looks[f].diffuse, &looks[f].ambient, &looks[f].specular, &looks[f].emission};
				if (k == 4) {
					looks[f].alpha = static_cast<std::uint8_t>(v);
				} else {
					*colors[k] = v;
				}
			}
		}
		anim.materials_.emplace_back(e.name, std::move(looks));
	}
	return anim;
}

std::optional<MaterialLook> MaterialAnimation::sample(std::string_view material, std::uint32_t frame) const {
	return lookUpFrame(materials_, material, frame, frames_);
}

Result<TextureSrtAnimation> TextureSrtAnimation::readFile(Bytes file) {
	auto one = oneAnimation(file, "BTA0", "SRT0", std::string_view("M\0AT", 4));
	if (!one) {
		return std::unexpected(one.error());
	}
	const Reader r(one->first);
	TextureSrtAnimation anim;
	anim.frames_ = one->second;
	auto entries = readDictionary(r, 8, 40);
	if (!entries) {
		return std::unexpected(within("SRT0 materials", entries.error()));
	}
	constexpr float one16 = 4096.0f;
	for (const Named &e : *entries) {
		std::vector<TextureMove> moves(anim.frames_);
		for (std::size_t k = 0; k < 5; ++k) {
			const std::uint16_t frames = rom::le16(e.entry, 8 * k), flags = rom::le16(e.entry, 8 * k + 2);
			const std::uint32_t word = rom::le32(e.entry, 8 * k + 4);
			if (frames != anim.frames_ || (flags & ~0x3000u) != 0) {
				return std::unexpected(Error{"SRT0 track: frames or flags not as described (animations-3d.md)"});
			}
			const bool constant = (flags & 0x2000) != 0, half = (flags & 0x1000) != 0 && k != 2;
			const std::size_t width = k == 2 || !half ? 4 : 2;
			Bytes values;
			if (!constant) {
				auto span = r.span(word, width * anim.frames_);
				if (!span) {
					return std::unexpected(within("SRT0 track values", span.error()));
				}
				values = *span;
			}
			for (std::size_t f = 0; f < anim.frames_; ++f) {
				const std::uint32_t raw = constant ? word : (width == 2 ? rom::le16(values, 2 * f) : rom::le32(values, 4 * f));
				TextureMove &m = moves[f];
				if (k == 2) {
					m.sine = static_cast<float>(static_cast<std::int16_t>(raw & 0xFFFF)) / one16;
					m.cosine = static_cast<float>(static_cast<std::int16_t>(raw >> 16)) / one16;
					continue;
				}
				const auto value = static_cast<float>(width == 2 ? static_cast<std::int16_t>(raw) : static_cast<std::int32_t>(raw)) / one16;
				float *parts[] = {&m.scaleS, &m.scaleT, nullptr, &m.translateS, &m.translateT};
				*parts[k] = value;
			}
		}
		anim.materials_.emplace_back(e.name, std::move(moves));
	}
	return anim;
}

std::optional<TextureMove> TextureSrtAnimation::sample(std::string_view material, std::uint32_t frame) const {
	return lookUpFrame(materials_, material, frame, frames_);
}

Result<TexturePatternAnimation> TexturePatternAnimation::readFile(Bytes file) {
	auto one = oneAnimation(file, "BTP0", "PAT0", std::string_view("M\0PT", 4));
	if (!one) {
		return std::unexpected(one.error());
	}
	const Reader r(one->first);
	TexturePatternAnimation anim;
	anim.frames_ = one->second;
	auto head = r.span(6, 6);
	if (!head) {
		return std::unexpected(head.error());
	}
	const std::size_t textures = (*head)[0], palettes = (*head)[1];
	const std::size_t textureNames = rom::le16(*head, 2), paletteNames = rom::le16(*head, 4);
	for (std::size_t i = 0; i < textures + palettes; ++i) {
		auto name = nameAt(r, i < textures ? textureNames + 16 * i : paletteNames + 16 * (i - textures));
		if (!name) {
			return std::unexpected(within("PAT0 names", name.error()));
		}
		(i < textures ? anim.textures_ : anim.palettes_).push_back(*name);
	}
	auto entries = readDictionary(r, 12, 8);
	if (!entries) {
		return std::unexpected(within("PAT0 materials", entries.error()));
	}
	for (const Named &e : *entries) {
		const std::size_t count = rom::le16(e.entry, 0), at = rom::le16(e.entry, 6);
		auto bytes = r.span(at, 4 * count);
		if (count == 0 || !bytes) {
			return std::unexpected(Error{"PAT0 material: no keys, or keys past the end"});
		}
		std::vector<Key> keys;
		for (std::size_t i = 0; i < count; ++i) {
			const Key key{rom::le16(*bytes, 4 * i), (*bytes)[4 * i + 2], (*bytes)[4 * i + 3]};
			if (key.texture >= textures || key.palette >= palettes || key.frame >= anim.frames_ ||
				(keys.empty() ? key.frame != 0 : key.frame <= keys.back().frame)) {
				return std::unexpected(Error{"PAT0 key: frame, texture or palette out of range (animations-3d.md)"});
			}
			keys.push_back(key);
		}
		anim.materials_.emplace_back(e.name, std::move(keys));
	}
	return anim;
}

std::optional<TexturePick> TexturePatternAnimation::sample(std::string_view material, std::uint32_t frame) const {
	const std::uint32_t f = frame % frames_;
	for (const auto &[name, keys] : materials_) {
		if (name != material) {
			continue;
		}
		const Key *chosen = &keys.front();
		for (const Key &key : keys) {
			if (key.frame <= f) {
				chosen = &key;
			}
		}
		return TexturePick{textures_[chosen->texture], palettes_[chosen->palette]};
	}
	return std::nullopt;
}

Result<VisibilityAnimation> VisibilityAnimation::readFile(Bytes file) {
	constexpr std::size_t kNodes = 6, kBits = 12, kByteBits = 8;
	auto one = oneAnimation(file, "BVA0", "VIS0", std::string_view("V\0AV", 4));
	if (!one) {
		return std::unexpected(one.error());
	}
	const Reader r(one->first);
	VisibilityAnimation anim;
	anim.frames_ = one->second;
	auto count = r.span(kNodes, 2);
	if (!count) {
		return std::unexpected(within("VIS0 nodes", count.error()));
	}
	anim.nodes_ = rom::le16(*count, 0);
	const std::size_t all = std::size_t{anim.frames_} * anim.nodes_;
	auto bits = r.span(kBits, (all + kByteBits - 1) / kByteBits);
	if (anim.nodes_ == 0 || !bits) {
		return std::unexpected(Error{"VIS0: no nodes, or bits past the end"});
	}
	anim.shown_.reserve(all);
	for (std::size_t i = 0; i < all; ++i) {
		anim.shown_.push_back(((*bits)[i / kByteBits] >> i % kByteBits & 1) != 0);
	}
	return anim;
}

bool VisibilityAnimation::visible(std::size_t node, std::uint32_t frame) const {
	return node >= nodes_ || shown_[std::size_t{frame % frames_} * nodes_ + node];
}

Result<JointAnimation> JointAnimation::readFile(Bytes file) {
	auto blocks = readBlocks(file, "BCA0", 1);
	if (!blocks) {
		return std::unexpected(blocks.error());
	}
	const NitroBlock *block = findBlock(*blocks, "JNT0");
	if (block == nullptr) {
		return std::unexpected(Error{"the file has no joint animation block (JNT0)"});
	}
	const Reader b(block->data);
	auto entries = readDictionary(b, 8, 4);
	if (!entries || entries->size() != 1) {
		return std::unexpected(Error{"JNT0 must hold one animation"});
	}
	const std::size_t at = rom::le32((*entries)[0].entry, 0);
	if (at >= block->data.size()) {
		return std::unexpected(Error{"animation past the end of its block"});
	}
	const Bytes bytes = block->data.subspan(at);
	const Reader r(bytes);
	auto head = r.span(0, 20);
	if (!head || (*head)[0] != 'J' || (*head)[1] != 0 || (*head)[2] != 'A' || (*head)[3] != 'C') {
		return std::unexpected(Error{"not a joint animation (J.AC)"});
	}
	JointAnimation anim;
	anim.name_ = (*entries)[0].name;
	anim.frames_ = rom::le16(*head, 4);
	const std::size_t count = rom::le16(*head, 6), pivots = rom::le32(*head, 12), matrices = rom::le32(*head, 16);
	if (anim.frames_ == 0 || pivots > matrices || matrices > bytes.size()) {
		return std::unexpected(Error{"joint animation: bad frame count or tables"});
	}
	anim.pivots_ = bytes.subspan(pivots, matrices - pivots);
	anim.matrices_ = bytes.subspan(matrices);
	const auto track = [&](std::size_t &p, bool constant, bool rotation, Track &out, bool scale) -> Result<void> {
		out.present = true;
		out.constant = constant;
		out.scale = scale;
		if (constant) {
			auto v = r.s32(p);
			if (!v || !r.span(p, scale ? 8 : 4)) {
				return std::unexpected(Error{"constant past the end"});
			}
			out.value = *v;
			p += scale ? 8 : 4;
			return {};
		}
		auto info = r.u32(p);
		auto offset = r.u32(p + 4);
		if (!info || !offset) {
			return std::unexpected(Error{"track past the end"});
		}
		p += 8;
		out.half = rotation || (*info >> 29 & 1) != 0;
		if ((*info & 0xFFFF) != 0 || (*info >> 16 & 0xFFF) != anim.frames_ || (*info & 0xD0000000) != 0) {
			return std::unexpected(Error{"track: frames or flags not as described (animations-3d.md)"});
		}
		const std::size_t width = (out.half ? 2u : 4u) * (scale ? 2u : 1u);
		auto values = r.span(*offset, width * anim.frames_);
		if (!values) {
			return std::unexpected(within("track values", values.error()));
		}
		out.values = *values;
		return {};
	};
	for (std::size_t i = 0; i < count; ++i) {
		auto offset = r.u16(20 + 2 * i);
		if (!offset) {
			return std::unexpected(offset.error());
		}
		auto tag = r.u32(*offset);
		if (!tag) {
			return std::unexpected(tag.error());
		}
		Joint joint;
		std::size_t p = *offset + 4;
		if ((*tag & 1) == 0) {
			Result<void> ok;
			for (std::size_t k = 0; k < 3 && ok && (*tag & 2) == 0; ++k) {
				ok = track(p, (*tag & 8u << k) != 0, false, joint.translation[k], false);
			}
			if (ok && (*tag & 0x40) == 0) {
				ok = track(p, (*tag & 0x100) != 0, true, joint.rotation, false);
			}
			for (std::size_t k = 0; k < 3 && ok && (*tag & 0x200) == 0; ++k) {
				ok = track(p, (*tag & 0x800u << k) != 0, false, joint.scale[k], true);
			}
			if (!ok) {
				return std::unexpected(within("joint " + std::to_string(i), ok.error()));
			}
		}
		anim.joints_.push_back(joint);
	}
	return anim;
}

Result<std::array<std::int32_t, 9>> JointAnimation::rotation(std::uint16_t index) const {
	const std::size_t entry = index & 0x7FFF;
	if ((index & 0x8000) != 0) {
		if (!rom::fits(pivots_, entry * kPivot, kPivot)) {
			return std::unexpected(Error{"rotation names a pivot past the table"});
		}
		const std::uint16_t info = rom::le16(pivots_, entry * kPivot);
		if ((info & 15) > 8) {
			return std::unexpected(Error{"pivot index past 8"});
		}
		return pivotRotation(info & 15, (info >> 4 & 1) != 0, (info >> 5 & 1) != 0, (info >> 6 & 1) != 0,
							 static_cast<std::int16_t>(rom::le16(pivots_, entry * kPivot + 2)),
							 static_cast<std::int16_t>(rom::le16(pivots_, entry * kPivot + 4)));
	}
	if (!rom::fits(matrices_, entry * kMatrix, kMatrix)) {
		return std::unexpected(Error{"rotation names a matrix past the table"});
	}
	std::array<double, 6> v{};
	std::array<std::uint32_t, 5> low{};
	for (std::size_t k = 0; k < 5; ++k) {
		const std::uint16_t h = rom::le16(matrices_, entry * kMatrix + 2 * k);
		v[k] = signExtend(h >> 3, 13);
		low[k] = h & 7u;
	}
	// The sixth element is in the low bits: the fifth half-word's last bit is its sign, then the first four's.
	v[5] = signExtend((low[4] & 1) << 12 | low[0] << 9 | low[1] << 6 | low[2] << 3 | low[3], 13);
	std::array<std::int32_t, 9> m{};
	for (std::size_t k = 0; k < 6; ++k) {
		m[k] = static_cast<std::int32_t>(std::lround(v[k]));
	}
	// The third row is the cross product of the first two.
	m[6] = static_cast<std::int32_t>(std::lround((v[1] * v[5] - v[2] * v[4]) / kOne));
	m[7] = static_cast<std::int32_t>(std::lround((v[2] * v[3] - v[0] * v[5]) / kOne));
	m[8] = static_cast<std::int32_t>(std::lround((v[0] * v[4] - v[1] * v[3]) / kOne));
	return m;
}

Result<std::optional<Transform>> JointAnimation::sample(std::size_t index, std::uint32_t frame) const {
	if (index >= joints_.size()) {
		return std::optional<Transform>();
	}
	const Joint &joint = joints_[index];
	const std::size_t f = frame % frames_;
	// The frame's value; for a scale, its first half (the inverse is not needed).
	const auto at = [&](const Track &track) -> std::int32_t {
		if (track.constant) {
			return track.value;
		}
		const std::size_t o = f * (track.half ? 2u : 4u) * (track.scale ? 2u : 1u);
		return track.half ? static_cast<std::int16_t>(rom::le16(track.values, o)) : static_cast<std::int32_t>(rom::le32(track.values, o));
	};
	Transform t;
	for (std::size_t k = 0; k < 3; ++k) {
		if (joint.translation[k].present) {
			t.translation[k] = at(joint.translation[k]);
		}
		if (joint.scale[k].present) {
			t.scale[k] = at(joint.scale[k]);
		}
	}
	if (joint.rotation.present) {
		const auto index16 = static_cast<std::uint16_t>(joint.rotation.constant ? joint.rotation.value : at(joint.rotation));
		auto m = rotation(index16);
		if (!m) {
			return std::unexpected(m.error());
		}
		t.rotation = *m;
	}
	return std::optional<Transform>(t);
}

}  // namespace pt::formats
