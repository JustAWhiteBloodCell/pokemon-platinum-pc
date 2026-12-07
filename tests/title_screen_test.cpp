// The title screen's top screen (docs/design/title-screen.md): the blink of PRESS START, and the layers' order and
// blend, on art built here.

#include <cstdint>
#include <vector>

#include "apps/title_screen.h"
#include "rom_fixture.h"

using namespace pt;

namespace {

// One 8 x 8 tile of colour index `v` everywhere, at `bits` a pixel.
formats::g2d::Tiles solid(std::uint8_t bits, std::uint8_t v) {
	formats::g2d::Tiles t;
	t.bits = bits;
	if (bits == 4) {
		t.data.assign(32, 0);  // tile 0 clear
		t.data.resize(64, static_cast<std::uint8_t>(v | v << 4));
	} else {
		t.data.assign(64, 0);
		t.data.resize(128, v);
	}
	return t;
}

// A 256 x 192 screen with tile 1 in the given rows of tiles (from, to), tile 0 elsewhere.
formats::g2d::Screen rows(unsigned from, unsigned to) {
	formats::g2d::Screen s;
	s.width = 256;
	s.height = 192;
	s.entries.resize(32 * 24);
	for (unsigned y = from; y < to; ++y) {
		for (unsigned x = 0; x < 32; ++x) {
			s.entries[y * 32 + x].tile = 1;
		}
	}
	return s;
}

std::uint16_t at(const render::Picture &p, unsigned x, unsigned y) {
	const std::uint8_t *c = &p.rgba[(std::size_t{y} * p.extent.width + x) * 4];
	return static_cast<std::uint16_t>(c[0] >> 3 | (c[1] >> 3) << 5 | (c[2] >> 3) << 10);
}

void blink() {
	PT_CHECK(!apps::pressStartShown(0));
	PT_CHECK(!apps::pressStartShown(65));
	PT_CHECK(apps::pressStartShown(66));
	PT_CHECK(apps::pressStartShown(97));
	PT_CHECK(!apps::pressStartShown(98));
	PT_CHECK(!apps::pressStartShown(129));
	PT_CHECK(apps::pressStartShown(130));
}

void layers() {
	apps::TitleArt art;
	art.bandTiles = solid(4, 1);
	art.logoTiles = solid(8, 3);
	art.colors = {0x7FFF, 0x0010};  // backdrop, the bands' and gradient's colour 1
	art.logoColors = {0, 0, 0, 0x03E0};
	art.bands = rows(0, 4);       // rows 0-3
	art.gradient = rows(2, 6);    // rows 2-5: over the bands in 2-3, alone in 4-5
	art.logo = rows(3, 4);        // row 3
	const render::Picture p = apps::titlePicture(art, 0);
	PT_CHECK(at(p, 0, 0) == 0x0010);    // the bands
	PT_CHECK(at(p, 0, 16) == 0x0014);   // 16 x 10/16 + 16 x 10/16 = 20 in red
	PT_CHECK(at(p, 0, 24) == 0x03E0);   // the logo in front
	PT_CHECK(at(p, 0, 32) == 0x0010);   // the gradient alone, not blended
	PT_CHECK(at(p, 0, 100) == 0x7FFF);  // the backdrop
}

}  // namespace

int main() {
	blink();
	layers();
	return test::finish("title_screen_test");
}
