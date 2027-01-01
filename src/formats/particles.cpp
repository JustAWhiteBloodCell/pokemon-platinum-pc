#include "formats/particles.h"

#include <algorithm>
#include <format>
#include <string>
#include <utility>

namespace pt::formats::particles {

namespace {

constexpr std::uint32_t kTag = 0x53504120, kVersion = 0x315F3231, kTextureTag = 0x53505420;	 // " APS", "12_1", " TPS"
constexpr std::size_t kHead = 32, kEmitterSize = 88, kTextureHead = 32;
constexpr std::uint32_t kShapes = 10, kAlphaMost = 31;
constexpr std::uint32_t kLargestShift = 7;	// of a texture's side, 8 << it: the DS has none over 1024

// Blocks after an emitter, in the file's order: the bit that names one and its bytes.
struct BlockRow {
	std::uint32_t bit;
	std::size_t size;
};
constexpr BlockRow kSizes{8, 12}, kColours{9, 12}, kAlphas{10, 8}, kPictures{11, 12}, kChild{16, 20}, kPull{24, 8},
	kRandomPush{25, 8}, kMagnet{26, 16}, kOrbit{27, 4}, kFloor{28, 8}, kGather{29, 16};

std::unexpected<Error> wrong(std::size_t at, std::string_view what) {
	return std::unexpected(Error{std::format("particle file at {:#x}: {}", at, what)});
}

bool bit(std::uint32_t word, std::uint32_t n) { return (word >> n & 1) != 0; }
std::uint32_t bits(std::uint32_t word, std::uint32_t at, std::uint32_t count) { return word >> at & ((1u << count) - 1); }
std::int16_t s16(Bytes b, std::size_t at) { return static_cast<std::int16_t>(rom::le16(b, at)); }
Fx s32(Bytes b, std::size_t at) { return static_cast<Fx>(rom::le32(b, at)); }
Vector vector16(Bytes b, std::size_t at) { return {s16(b, at), s16(b, at + 2), s16(b, at + 4)}; }
Vector vector32(Bytes b, std::size_t at) { return {s32(b, at), s32(b, at + 4), s32(b, at + 8)}; }

Repeats repeatsOf(std::uint32_t shifts, std::uint32_t mirrors) {
	return {.across = static_cast<std::uint8_t>(1u << bits(shifts, 0, 2)),
			.down = static_cast<std::uint8_t>(1u << bits(shifts, 2, 2)),
			.mirrorAcross = bit(mirrors, 0), .mirrorDown = bit(mirrors, 1)};
}

// The fixed 88 bytes, which `b` holds.
Emitter emitterOf(Bytes b) {
	const std::uint32_t word = rom::le32(b, 0);
	Emitter e;
	e.shape = static_cast<Shape>(bits(word, 0, 4));
	e.facing = static_cast<Facing>(bits(word, 4, 2));
	e.axis = static_cast<Axis>(bits(word, 6, 2));
	e.turns = bit(word, 12);
	e.randomAngle = bit(word, 13);
	e.endsItself = bit(word, 14);
	e.particlesStay = bit(word, 15);
	e.flatTurnsDiagonal = bits(word, 17, 2) == 1;
	e.flatInXZ = bit(word, 19);
	e.randomPhase = bit(word, 20);
	e.childrenFirst = bit(word, 21);
	e.parentsHidden = bit(word, 22);
	e.offset = vector32(b, 4);
	e.burst = s32(b, 16);
	e.radius = s32(b, 20);
	e.length = s32(b, 24);
	e.ownAxis = vector16(b, 28);
	e.colour = rom::le16(b, 34);
	e.outSpeed = s32(b, 36);
	e.axisSpeed = s32(b, 40);
	e.size = s32(b, 44);
	e.widthRatio = s16(b, 48);
	e.wait = rom::le16(b, 50);
	e.turnLeast = s16(b, 52);
	e.turnMost = s16(b, 54);
	e.firstAngle = rom::le16(b, 56);
	e.emits = rom::le16(b, 60);
	e.life = rom::le16(b, 62);
	e.sizeSpread = b[64];
	e.lifeSpread = b[65];
	e.speedSpread = b[66];
	e.every = b[68];
	e.alpha = b[69];
	e.air = b[70];
	e.texture = b[71];
	e.round = b[72];
	e.stretch = rom::le16(b, 73);
	e.repeats = repeatsOf(b[75], b[76]);
	e.sizeActsOn = static_cast<std::uint8_t>(bits(b[75], 4, 3));
	e.flatToMiddle = bit(b[75], 7);
	e.middle = {s16(b, 80), s16(b, 82)};
	return e;
}

ChildBlock childOf(Bytes b) {
	const std::uint32_t word = rom::le16(b, 0);
	return {.pushed = bit(word, 0), .resized = bit(word, 1), .fades = bit(word, 2), .staysWithEmitter = bit(word, 5),
			.ownColour = bit(word, 6), .takesAngle = static_cast<std::uint8_t>(bits(word, 3, 2)),
			.facing = static_cast<Facing>(bits(word, 7, 2)), .randomSpeed = s16(b, 2), .endSize = s16(b, 4),
			.life = rom::le16(b, 6), .colour = rom::le16(b, 10), .speedShare = b[8], .size = b[9], .count = b[12],
			.firstAt = b[13], .every = b[14], .texture = b[15], .repeats = repeatsOf(b[16], std::uint32_t{b[16]} >> 4)};
}

class Reader {
public:
	explicit Reader(Bytes file) : file_(file) {}

	Result<Effect> read() {
		if (file_.size() < kHead) {
			return wrong(0, "shorter than its head");
		}
		if (rom::le32(file_, 0) != kTag || rom::le32(file_, 4) != kVersion) {
			return wrong(0, "not a particle file");
		}
		const std::size_t emitters = rom::le16(file_, 8), textures = rom::le16(file_, 10);
		textures_ = textures;
		end_ = rom::le32(file_, 24);
		if (end_ < kHead || end_ > file_.size()) {
			return wrong(24, "its textures start outside it");
		}
		at_ = kHead;
		Effect out;
		for (std::size_t n = 0; n < emitters; ++n) {
			auto one = emitter();
			if (!one) {
				return std::unexpected(one.error());
			}
			out.emitters.push_back(std::move(*one));
		}
		at_ = end_;
		end_ = file_.size();
		for (std::size_t n = 0; n < textures; ++n) {
			auto one = picture();
			if (!one) {
				return std::unexpected(one.error());
			}
			out.pictures.push_back(std::move(*one));
		}
		return out;
	}

private:
	// The next `size` bytes, or none where the part ends before them.
	std::optional<Bytes> take(std::size_t size) {
		if (size > end_ - at_) {
			return std::nullopt;
		}
		const Bytes out = file_.subspan(at_, size);
		at_ += size;
		return out;
	}

	Result<Emitter> emitter() {
		const std::size_t from = at_;
		const auto fixed = take(kEmitterSize);
		if (!fixed) {
			return wrong(from, "an emitter runs off the end");
		}
		const std::uint32_t word = rom::le32(*fixed, 0);
		if (bits(word, 0, 4) >= kShapes) {
			return wrong(from, "an emitter's shape is unknown");
		}
		Emitter e = emitterOf(*fixed);
		if (e.every == 0) {
			return wrong(from, "an emitter's bursts are 0 steps apart");
		}
		bool whole = true;
		const auto block = [&](const BlockRow &row, auto &&use) {
			if (!whole || !bit(word, row.bit)) {
				return;
			}
			if (const auto b = take(row.size)) {
				use(*b);
			} else {
				whole = false;
			}
		};
		block(kSizes, [&](Bytes b) {
			e.sizes = SizeBlock{.start = s16(b, 0), .middle = s16(b, 2), .end = s16(b, 4), .in = b[6], .out = b[7], .loops = bit(b[8], 0)};
		});
		block(kColours, [&](Bytes b) {
			e.colours = ColourBlock{.start = rom::le16(b, 0), .end = rom::le16(b, 2), .a = b[4], .b = b[5], .c = b[6],
									.picked = bit(b[8], 0), .loops = bit(b[8], 1), .blends = bit(b[8], 2)};
		});
		block(kAlphas, [&](Bytes b) {
			const std::uint32_t values = rom::le16(b, 0);
			e.alphas = AlphaBlock{.start = static_cast<std::uint8_t>(bits(values, 0, 5)),
								  .middle = static_cast<std::uint8_t>(bits(values, 5, 5)),
								  .end = static_cast<std::uint8_t>(bits(values, 10, 5)),
								  .spread = b[2], .in = b[4], .out = b[5], .loops = bit(b[3], 0)};
		});
		block(kPictures, [&](Bytes b) {
			PictureBlock p{.count = b[8], .length = b[9], .picked = bit(b[10], 0), .loops = bit(b[10], 1)};
			std::ranges::copy(b.first(p.textures.size()), p.textures.begin());
			e.pictures = p;
		});
		block(kChild, [&](Bytes b) { e.child = childOf(b); });
		block(kPull, [&](Bytes b) { e.pull = PullBlock{vector16(b, 0)}; });
		block(kRandomPush, [&](Bytes b) { e.randomPush = RandomPushBlock{vector16(b, 0), rom::le16(b, 6)}; });
		block(kMagnet, [&](Bytes b) { e.magnet = MagnetBlock{vector32(b, 0), s16(b, 12)}; });
		block(kOrbit, [&](Bytes b) { e.orbit = OrbitBlock{rom::le16(b, 0), b[2]}; });
		block(kFloor, [&](Bytes b) { e.floor = FloorBlock{s32(b, 0), s16(b, 4), rom::le16(b, 6) == 1}; });
		block(kGather, [&](Bytes b) { e.gather = GatherBlock{vector32(b, 0), s16(b, 12)}; });
		if (!whole) {
			return wrong(from, "an emitter's blocks run off the end");
		}
		if (const auto fault = outOfRange(e)) {
			return wrong(from, *fault);
		}
		return e;
	}

	// What a step or a draw would divide by or look up.
	[[nodiscard]] std::optional<std::string_view> outOfRange(const Emitter &e) const {
		if (e.texture >= textures_ || (e.child && e.child->texture >= textures_)) {
			return "an emitter's texture is not in the file";
		}
		if (e.alpha > kAlphaMost) {
			return "an emitter's alpha is over 31";
		}
		if (e.child && e.child->every == 0) {
			return "an emitter's children are 0 steps apart";
		}
		if (e.randomPush && e.randomPush->every == 0) {
			return "an emitter's pushes are 0 steps apart";
		}
		if (e.orbit && e.orbit->axis > 2) {
			return "an emitter's orbit has no axis";
		}
		if (e.pictures) {
			const PictureBlock &p = *e.pictures;
			if (p.count == 0 || p.count > p.textures.size()) {
				return "an emitter's pictures are none or over eight";
			}
			if (std::ranges::any_of(p.textures.begin(), p.textures.begin() + p.count, [&](std::uint8_t n) { return n >= textures_; })) {
				return "an emitter's picture is not in the file";
			}
		}
		return std::nullopt;
	}

	Result<Picture> picture() {
		const std::size_t from = at_;
		const auto head = take(kTextureHead);
		if (!head || rom::le32(*head, 0) != kTextureTag) {
			return wrong(from, "a texture's head");
		}
		const std::uint32_t word = rom::le32(*head, 4);
		const std::size_t texels = rom::le32(*head, 8), coloursAt = rom::le32(*head, 12), colours = rom::le32(*head, 16),
						  size = rom::le32(*head, 28);
		if (size < kTextureHead || !take(size - kTextureHead)) {
			return wrong(from, "a texture runs off the end");
		}
		const Bytes all = file_.subspan(from, size);
		if (bits(word, 4, 4) > kLargestShift || bits(word, 8, 4) > kLargestShift || bit(word, 17)) {
			return wrong(from, "a texture's size or kind has no use in the files");
		}
		Texture t{.name = "of a particle file", .format = static_cast<TextureFormat>(bits(word, 0, 4)),
				  .width = 8u << bits(word, 4, 4), .height = 8u << bits(word, 8, 4), .color0Transparent = bit(word, 16), .texels = {}};
		const std::size_t dots = std::size_t{t.width} * t.height;
		const bool bytes = t.format == TextureFormat::A3I5 || t.format == TextureFormat::A5I3;
		if (!bytes && t.format != TextureFormat::Colors4) {
			return wrong(from, "a texture's kind is unknown");
		}
		if (texels != (bytes ? dots : dots / 4) || !rom::fits(all, kTextureHead, texels) || !rom::fits(all, coloursAt, colours)) {
			return wrong(from, "a texture's dots or colours are not inside it");
		}
		t.texels = all.subspan(kTextureHead, texels);
		const Palette palette{.name = "its own", .fourColor = !bytes, .colors = all.subspan(coloursAt, colours)};
		auto image = decode(t, &palette);
		if (!image) {
			return wrong(from, image.error().message);
		}
		return Picture{std::move(*image), {.across = static_cast<std::uint8_t>(bit(word, 12) ? 2 : 1),
										   .down = static_cast<std::uint8_t>(bit(word, 13) ? 2 : 1),
										   .mirrorAcross = bit(word, 14), .mirrorDown = bit(word, 15)}};
	}

	Bytes file_;
	std::size_t at_ = 0, end_ = 0, textures_ = 0;
};

}  // namespace

Result<Effect> read(Bytes file) { return Reader(file).read(); }

}  // namespace pt::formats::particles
