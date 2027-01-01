// The particle files' reader (docs/re/particles.md) on files built here: every field and block, and truncated and corrupt
// ones. With PT_ROM, every particle file of the moves and the balls is read.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <string>
#include <string_view>

#include "formats/particles.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "rom_fixture.h"

using namespace pt;
using test::Blob;
namespace particles = formats::particles;

namespace {

constexpr std::size_t kHead = 32, kEmitter = 88, kSide = 8, kTextureHead = 32, kColours = 16;
constexpr std::size_t kTexture = kTextureHead + kSide * kSide + kColours;
constexpr std::size_t kSizesAt = kHead + kEmitter, kChildAt = kSizesAt + 12 + 12 + 8 + 12, kPullAt = kChildAt + 20;
constexpr std::size_t kAllBlocks = 12 + 12 + 8 + 12 + 20 + 8 + 8 + 16 + 4 + 8 + 16;
constexpr std::uint32_t kEveryBlock = 0x3F010F00;

void tag(Blob &b, std::size_t at, std::string_view text) { std::ranges::copy(text, b.begin() + static_cast<std::ptrdiff_t>(at)); }

// One emitter with the blocks `word` names, `blocks` bytes of them, and one texture of 5 bits of alpha over 8 colours.
Blob file(std::uint32_t word, std::size_t blocks) {
	Blob b(kHead + kEmitter + blocks + kTexture);
	const std::size_t textures = kHead + kEmitter + blocks;
	tag(b, 0, " APS12_1");
	test::put16(b, 8, 1);
	test::put16(b, 10, 1);
	test::put32(b, 16, static_cast<std::uint32_t>(kEmitter + blocks));
	test::put32(b, 20, kTexture);
	test::put32(b, 24, static_cast<std::uint32_t>(textures));
	test::put32(b, kHead, word);
	b[kHead + 68] = 2;	 // steps between bursts
	tag(b, textures, " TPS");
	test::put32(b, textures + 4, 6 | 1u << 12 | 1u << 15);	// across it repeats; down it would be mirrored
	test::put32(b, textures + 8, kSide * kSide);
	test::put32(b, textures + 12, kTextureHead + kSide * kSide);
	test::put32(b, textures + 16, kColours);
	test::put32(b, textures + 28, kTexture);
	b[textures + kTextureHead] = 31 << 3 | 1;  // the first dot: solid, colour 1
	test::put16(b, textures + kTextureHead + kSide * kSide + 2, 0x7C00);
	return b;
}

Blob full() {
	Blob b = file(kEveryBlock | 6 | 1u << 4 | 3u << 6 | 1u << 12 | 1u << 14, kAllBlocks);
	test::put32(b, kHead + 4, static_cast<std::uint32_t>(-4096));
	test::put32(b, kHead + 16, 3 * 4096 / 2);
	test::put16(b, kHead + 50, 5);
	test::put16(b, kHead + 52, 0xFF00);
	test::put16(b, kHead + 60, 30);
	test::put16(b, kHead + 62, 12);
	b[kHead + 69] = 31;
	b[kHead + 70] = 128;
	test::put16(b, kHead + 73, 0x1234);
	b[kHead + 75] = 1 | 2 << 2 | 1 << 4;
	b[kHead + 76] = 0xFE;  // only its two lowest bits count
	test::put16(b, kSizesAt + 2, 4096);
	b[kSizesAt + 6] = 10;
	b[kSizesAt + 8] = 1;
	test::put16(b, kSizesAt + 24, 1 | 2 << 5 | 3 << 10);
	b[kSizesAt + 32 + 8] = 1;  // one picture
	b[kChildAt] = 1 | 2 << 3;
	b[kChildAt + 14] = 4;
	b[kChildAt + 16] = 1 | 1 << 5;
	test::put16(b, kPullAt, 0xFFFF);
	test::put16(b, kPullAt + 8 + 6, 3);		 // the random push, every 3 steps
	test::put16(b, kPullAt + 32 + 2, 2);	 // the orbit about z
	test::put16(b, kPullAt + 36 + 6, 1);	 // the floor bounces
	return b;
}

void fields() {
	const auto read = particles::read(full());
	PT_CHECK(read && read->emitters.size() == 1 && read->pictures.size() == 1);
	if (!read || read->emitters.empty() || read->pictures.empty()) {
		std::printf("particles_test: %s\n", read ? "no emitter" : read.error().message.c_str());
		return;
	}
	const particles::Emitter &e = read->emitters[0];
	PT_CHECK(e.shape == particles::Shape::OnTube && e.facing == particles::Facing::AlongWay && e.axis == particles::Axis::Own);
	PT_CHECK(e.turns && !e.randomAngle && e.endsItself && !e.particlesStay);
	PT_CHECK(e.offset[0] == -particles::kOne && e.burst == 3 * particles::kOne / 2 && e.wait == 5 && e.turnLeast == -256);
	PT_CHECK(e.emits == 30 && e.life == 12 && e.every == 2 && e.alpha == 31 && e.air == 128 && e.stretch == 0x1234);
	PT_CHECK(e.repeats.across == 2 && e.repeats.down == 4 && !e.repeats.mirrorAcross && e.repeats.mirrorDown && e.sizeActsOn == 1);
	PT_CHECK(e.sizes && e.sizes->middle == particles::kOne && e.sizes->in == 10 && e.sizes->loops);
	PT_CHECK(e.alphas && e.alphas->start == 1 && e.alphas->middle == 2 && e.alphas->end == 3);
	PT_CHECK(e.colours && e.pictures && e.pictures->count == 1);
	PT_CHECK(e.child && e.child->pushed && e.child->takesAngle == 2 && e.child->every == 4 && e.child->repeats.across == 2 &&
			 !e.child->repeats.mirrorAcross && e.child->repeats.mirrorDown);
	PT_CHECK(e.pull && e.pull->push[0] == -1 && e.randomPush && e.randomPush->every == 3 && e.magnet);
	PT_CHECK(e.orbit && e.orbit->axis == 2 && e.floor && e.floor->bounces && e.gather);

	const particles::Picture &p = read->pictures[0];
	PT_CHECK(p.image.width == kSide && p.image.height == kSide && p.repeats.across == 2 && p.repeats.down == 1);
	PT_CHECK(p.repeats.mirrorDown && !p.repeats.mirrorAcross);
	PT_CHECK(p.image.rgba[0] == 0 && p.image.rgba[2] == 255 && p.image.rgba[3] == 255 && p.image.rgba[7] == 0);

	const auto plain = particles::read(file(0, 0));
	PT_CHECK(plain && !plain->emitters[0].sizes && !plain->emitters[0].child && !plain->emitters[0].gather);
}

void refused() {
	const Blob good = full();
	for (std::size_t size = 0; size < good.size(); ++size) {
		PT_CHECK(!particles::read(std::span(good).first(size)));
	}
	const std::size_t texture = good.size() - kTexture;
	const auto bad = [&](std::size_t at, std::uint8_t value) {
		Blob b = good;
		b[at] = value;
		PT_CHECK(!particles::read(b));
	};
	bad(0, 0);					 // the tag
	bad(8, 2);					 // an emitter more than there are
	bad(10, 2);					 // a texture more
	bad(27, 0xFF);				 // where the textures start
	bad(kHead, 0x0F);			 // the shape
	bad(kHead + 68, 0);			 // bursts 0 steps apart
	bad(kHead + 69, 32);		 // the alpha
	bad(kHead + 71, 1);			 // the texture
	bad(kSizesAt + 32, 1);		 // a picture's texture
	bad(kSizesAt + 32 + 8, 9);	 // more than eight pictures
	bad(kChildAt + 14, 0);		 // children 0 steps apart
	bad(kChildAt + 15, 1);		 // a child's texture
	bad(kPullAt + 8 + 6, 0);	 // pushes 0 steps apart
	bad(kPullAt + 32 + 2, 3);	 // the orbit's axis
	bad(texture, 0);			 // a texture's tag
	bad(texture + 4, 5);		 // its kind
	bad(texture + 5, 0x1F);		 // its height
	bad(texture + 15, 0xFF);	 // where its colours start
	bad(texture + 16, 2);		 // one colour, and a dot of colour 1
	bad(texture + 31, 0xFF);	 // its whole size
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		return;
	}
	const auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	struct Archive {
		const char *path;
		std::size_t files, emitters, pictures;
	};
	for (const Archive &a : {Archive{particles::kMoveArchive, 485, 1468, 1437},
							 Archive{"wazaeffect/effectdata/ball_particle.narc", 117, 242, 259}}) {
		auto archive = tree.archive(a.path);
		PT_CHECK(archive && archive->size() == a.files);
		std::size_t emitters = 0, pictures = 0;
		for (std::size_t m = 0; archive && m < archive->size(); ++m) {
			const auto bytes = archive->member(m);
			const auto read = bytes ? particles::read(*bytes) : std::unexpected(bytes.error());
			if (!read) {
				std::printf("particles_test: %s %zu: %s\n", a.path, m, read.error().message.c_str());
				continue;
			}
			emitters += read->emitters.size();
			pictures += read->pictures.size();
		}
		PT_CHECK(emitters == a.emitters && pictures == a.pictures);
		std::printf("particles_test: %s: %zu emitters, %zu textures\n", a.path, emitters, pictures);
	}
}

}  // namespace

int main() {
	fields();
	refused();
	playersRom();
	return test::finish("particles_test");
}
