// Texture sets on synthetic data: every format decoded, palettes, refusals; truncated and corrupt files; and, when
// PT_ROM names the player's ROM, every texture set and every texture of it (docs/re/textures.md).
#include <cstdlib>

#include "convert/texture.h"
#include "formats/model_texture.h"
#include "model_fixture.h"

using namespace pt;
using test::Blob;

namespace {

Blob btx(const std::vector<test::SyntheticTexture> &textures,
		 const std::vector<std::tuple<std::string, bool, std::vector<std::uint16_t>>> &palettes) {
	return test::container("BTX0", 1, {test::block("TEX0", test::texturePayload(textures, palettes))});
}

std::array<std::uint8_t, 4> pixel(const formats::Image &image, std::size_t i) {
	return {image.rgba[4 * i], image.rgba[4 * i + 1], image.rgba[4 * i + 2], image.rgba[4 * i + 3]};
}

void formatsDecode() {
	// Palette: color i has red i (5 bits).
	std::vector<std::uint16_t> colors(256);
	for (std::size_t i = 0; i < 256; ++i)
		colors[i] = static_cast<std::uint16_t>(i & 31);
	Blob a3i5(64), c4(16), c16(32), c256(64), a5i3(64);
	a3i5[0] = 3 | 7u << 5;
	a3i5[1] = 4 | 2u << 5;
	c4[0] = 0b11'10'01'00;  // texels 0, 1, 2, 3 from the low bits up
	c16[0] = 0x21;          // texels 1, 2
	c256[0] = 200;
	a5i3[0] = 5 | 16u << 3;
	const Blob file = btx({{"a3i5", 1, 0, 0, false, a3i5},
						   {"c4", 2, 0, 0, true, c4},
						   {"c16", 3, 0, 0, false, c16},
						   {"c256", 4, 0, 0, false, c256},
						   {"a5i3", 6, 0, 0, false, a5i3}},
						  {{"pal", false, colors}, {"four", true, {0, 1, 2, 3}}});
	auto set = formats::TextureSet::readFile(file);
	PT_CHECK(set.has_value());
	if (!set) {
		std::fprintf(stderr, "%s\n", set.error().message.c_str());
		return;
	}
	PT_CHECK(set->textures().size() == 5 && set->palettes().size() == 2);
	PT_CHECK(set->palette("four") && set->palette("four")->fourColor && !set->palette("pal")->fourColor);
	const auto *pal = set->palette("pal");
	const auto red = [](std::uint32_t five) { return static_cast<std::uint8_t>(five << 3 | five >> 2); };

	auto image = formats::decode(*set->texture("a3i5"), pal);
	PT_CHECK(image && image->width == 8 && image->height == 8 && image->rgba.size() == 256);
	PT_CHECK(image && pixel(*image, 0) == (std::array<std::uint8_t, 4>{red(3), 0, 0, 255}));  // alpha 7 is 31
	PT_CHECK(image && pixel(*image, 1)[3] == red(9) && pixel(*image, 1)[0] == red(4));       // alpha 2 is 9

	image = formats::decode(*set->texture("c4"), set->palette("four"));
	PT_CHECK(image && pixel(*image, 0)[3] == 0 && pixel(*image, 1)[0] == red(1) && pixel(*image, 3)[0] == red(3));
	image = formats::decode(*set->texture("c16"), pal);
	PT_CHECK(image && pixel(*image, 0)[0] == red(1) && pixel(*image, 1)[0] == red(2) && pixel(*image, 0)[3] == 255);
	image = formats::decode(*set->texture("c256"), pal);
	PT_CHECK(image && pixel(*image, 0)[0] == red(200 & 31));
	image = formats::decode(*set->texture("a5i3"), pal);
	PT_CHECK(image && pixel(*image, 0)[0] == red(5) && pixel(*image, 0)[3] == red(16));

	PT_CHECK(!formats::decode(*set->texture("c16"), nullptr));            // needs a palette
	PT_CHECK(!formats::decode(*set->texture("c256"), set->palette("four")));  // too short for index 200
	PT_CHECK(formats::color(0x7FFF) == (std::array<std::uint8_t, 4>{255, 255, 255, 255}));
}

void refusals() {
	const Blob direct = btx({{"d", 7, 0, 0, false, Blob(128)}}, {{"p", false, {0}}});
	auto set = formats::TextureSet::readFile(direct);
	PT_CHECK(set.has_value());
	if (set) {
		auto image = formats::decode(set->textures()[0], &set->palettes()[0]);
		PT_CHECK(!image && image.error().message.contains("format 7"));
	}
	const Blob noFormat = btx({{"z", 0, 0, 0, false, Blob(64)}}, {});
	PT_CHECK(!formats::TextureSet::readFile(noFormat));
	PT_CHECK(!formats::TextureSet::readFile(test::text("BTX0")));
	PT_CHECK(!formats::TextureSet::readFile(test::syntheticAnimationFile()));  // another kind of file
}

void truncatedAndCorrupt() {
	const Blob good = btx({{"c16", 3, 1, 0, false, Blob(64, 0x11)}}, {{"pal", false, std::vector<std::uint16_t>(16, 1)}});
	PT_CHECK(formats::TextureSet::readFile(good).has_value());
	for (std::size_t n = 0; n < good.size(); ++n)
		PT_CHECK(!formats::TextureSet::readFile(Blob(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n))));
	// Any byte changed: an error, or a set whose textures decode or fail cleanly (the sanitizers watch the reads).
	for (std::size_t at = 0; at < good.size(); ++at) {
		for (std::uint8_t x : {std::uint8_t{0x01}, std::uint8_t{0x80}, std::uint8_t{0xFF}}) {
			Blob bad = good;
			bad[at] ^= x;
			if (auto set = formats::TextureSet::readFile(bad))
				for (const auto &t : set->textures())
					for (const auto &p : set->palettes())
						(void)formats::decode(t, &p);
		}
	}
}

void converts() {
	Blob texels(32, 0);
	texels[0] = 0x21;  // texels 1 and 2 in the first row
	const Blob file = btx({{"t", 3, 0, 0, false, texels}}, {{"p", false, {0, 1, 2, 3}}});
	auto set = formats::TextureSet::readFile(file);
	PT_CHECK(set.has_value());
	if (!set)
		return;
	auto plain = convert::toImage(*set, "t", "p", false, false);
	auto both = convert::toImage(*set, "t", "p", true, true);
	PT_CHECK(plain && plain->width == 8 && both && both->width == 16 && both->height == 16);
	if (plain && both) {
		// The mirrored half: the first row read backwards, and the rows from the bottom up.
		PT_CHECK(pixel(*both, 15) == pixel(*plain, 0) && pixel(*both, 14) == pixel(*plain, 1));
		PT_CHECK(pixel(*both, 15 * 16) == pixel(*plain, 0) && pixel(*both, 15 * 16 + 1) == pixel(*plain, 1));
		const auto bytes = convert::save(*both);
		auto loaded = convert::loadImage(bytes);
		PT_CHECK(loaded && loaded->rgba == both->rgba && loaded->width == 16);
		for (std::size_t n = 0; n < bytes.size(); n += 7)
			PT_CHECK(!convert::loadImage(std::span(bytes).first(n)));
	}
	PT_CHECK(!convert::toImage(*set, "none", "p", false, false) && !convert::toImage(*set, "t", "none", false, false));
}

// Counts from tools/re/check_textures.py (docs/re/textures.md).
void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("texture_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	std::size_t sets = 0, textures = 0, decoded = 0, failed = 0;
	test::forEachFile(*image, [&](const std::string &, rom::Bytes d) {
		if (d.size() < 4 || !((d[0] == 'B' && d[1] == 'T' && d[2] == 'X') || (d[0] == 'B' && d[1] == 'M' && d[2] == 'D')))
			return;
		auto set = formats::TextureSet::readFile(d);
		if (!set)
			return;  // a model without a texture set
		++sets;
		textures += set->textures().size();
		// Each texture with the first palette of its kind that is long enough: the pairings are the models' to say.
		for (const auto &t : set->textures()) {
			bool any = false;
			for (const auto &p : set->palettes())
				if (p.fourColor == (t.format == formats::TextureFormat::Colors4) && formats::decode(t, &p)) {
					any = true;
					break;
				}
			any ? ++decoded : ++failed;
		}
	});
	PT_CHECK(sets == 1681 && textures == 12917);
	std::printf("texture_test: player's ROM: %zu texture sets, %zu textures, %zu decoded with a palette of theirs, %zu not\n",
				sets, textures, decoded, failed);
}

}  // namespace

int main() {
	formatsDecode();
	refusals();
	truncatedAndCorrupt();
	converts();
	playersRom();
	return test::finish("texture_test");
}
