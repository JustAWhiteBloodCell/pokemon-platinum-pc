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

}  // namespace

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
			joint.animated = true;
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
	std::array<std::uint16_t, 5> h{};
	std::uint32_t low = 0;
	for (std::size_t k = 0; k < 5; ++k) {
		h[k] = rom::le16(matrices_, entry * kMatrix + 2 * k);
		low = low << 3 | (h[k] & 7u);
	}
	std::array<double, 6> v{};
	for (std::size_t k = 0; k < 5; ++k) {
		v[k] = signExtend(h[k] >> 3, 13);
	}
	// The sixth element's sign: the stored 15 bits cannot hold one of 0.5 or more (animations-3d.md, a guess), so the
	// sign that keeps the first two rows orthogonal is taken.
	const double magnitude = signExtend(low, 15) / 8.0;
	const double dot = v[0] * v[3] + v[1] * v[4];
	const double flipped = (static_cast<double>(low) - (low & 0x4000 ? 0.0 : 32768.0)) / 8.0;
	v[5] = std::abs(dot + v[2] * magnitude) <= std::abs(dot + v[2] * flipped) ? magnitude : flipped;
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

Result<std::optional<Transform>> JointAnimation::sample(std::size_t index, std::uint32_t frame, const Transform &rest) const {
	if (index >= joints_.size() || !joints_[index].animated) {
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
	Transform t = rest;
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
