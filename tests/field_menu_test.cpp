// The field's menus (docs/design/field-menus.md) on synthetic art: the window's frame and fill, the YES/NO menu's words
// and cursor, and the signboard's frame, picture, window and letters; with PT_ROM, the art read from the player's ROM.

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "apps/field_menu.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace {

std::array<std::uint8_t, 4> rgba(std::uint16_t c) {
	const auto five = [&](int shift) { return static_cast<std::uint8_t>((c >> shift & 31) << 3 | (c >> shift & 31) >> 2); };
	return {five(0), five(5), five(10), 255};
}

std::array<std::uint8_t, 4> at(const render::Picture &p, std::uint32_t x, std::uint32_t y) {
	const std::size_t i = (std::size_t{y} * p.extent.width + x) * 4;
	return {p.rgba[i], p.rgba[i + 1], p.rgba[i + 2], p.rgba[i + 3]};
}

// Frame tile t is all colour t + 1; colour n of the frame is n x 1000, of the window n x 2000 + 1.
apps::MenuArt art() {
	apps::MenuArt a;
	a.frame.bits = 4;
	for (std::uint8_t t = 0; t < 9; ++t) {
		const auto v = static_cast<std::uint8_t>((t + 1) | (t + 1) << 4);
		a.frame.data.insert(a.frame.data.end(), 32, v);
	}
	for (std::uint16_t n = 0; n < 16; ++n) {
		a.frameColors[n] = static_cast<std::uint16_t>(n * 1000);
		a.windowColors[n] = static_cast<std::uint16_t>(n * 2000 + 1);
	}
	return a;
}

// Every glyph one ink pixel at its top left, 8 wide.
formats::Font font() {
	formats::Font f;
	f.glyphs.resize(0x120);
	f.widths.assign(0x120, 8);
	for (auto &g : f.glyphs) {
		g[0] = 1;
	}
	return f;
}

void window() {
	const apps::MenuArt a = art();
	const render::Picture p = apps::menuWindow(a, 6, 4);
	PT_CHECK(p.extent.width == 64 && p.extent.height == 48);
	PT_CHECK(at(p, 0, 0) == rgba(1000) && at(p, 8, 0) == rgba(2000) && at(p, 55, 0) == rgba(2000) && at(p, 63, 0) == rgba(3000));
	PT_CHECK(at(p, 0, 8) == rgba(4000) && at(p, 63, 39) == rgba(6000));
	PT_CHECK(at(p, 0, 47) == rgba(7000) && at(p, 30, 47) == rgba(8000) && at(p, 63, 47) == rgba(9000));
	PT_CHECK(at(p, 8, 8) == rgba(30001) && at(p, 55, 39) == rgba(30001));
	apps::MenuArt clear = a;
	clear.frame.data.assign(9 * 32, 0);
	PT_CHECK(at(apps::menuWindow(clear, 6, 4), 0, 0)[3] == 0);  // colour 0 of the frame is clear
}

void yesNo() {
	const apps::MenuArt a = art();
	const formats::Font f = font();
	const render::Picture yes = apps::yesNoPicture(a, f, {5, 6}, {7}, 0);
	// Words from the window's (8, 0) and (8, 16), the cursor at (0, 0): the window's top left is (8, 8).
	PT_CHECK(at(yes, 16, 8) == rgba(2001) && at(yes, 24, 8) == rgba(2001) && at(yes, 16, 24) == rgba(2001));
	PT_CHECK(at(yes, 8, 8) == rgba(2001) && at(yes, 8, 24) == rgba(30001));
	const render::Picture no = apps::yesNoPicture(a, f, {5, 6}, {7}, 1);
	PT_CHECK(at(no, 8, 8) == rgba(30001) && at(no, 8, 24) == rgba(2001));
}

// Board frame tile t is all colour t % 15 + 1, picture tiles all 14; style s's colour n is s x 100 + n.
void board() {
	apps::BoardArt b;
	b.frame.bits = 4;
	for (std::uint8_t t = 0; t < 18; ++t) {
		const auto v = static_cast<std::uint8_t>(t % 15 + 1);
		b.frame.data.insert(b.frame.data.end(), 32, static_cast<std::uint8_t>(v | v << 4));
	}
	for (std::uint16_t style = 0; style < 3; ++style) {
		for (std::uint16_t n = 0; n < 16; ++n) {
			b.colors.push_back(static_cast<std::uint16_t>(style * 100 + n));
		}
	}
	formats::g2d::Tiles picture;
	picture.bits = 4;
	picture.data.assign(24 * 32, 0xEE);
	apps::MessageArt textArt;
	textArt.windowColors[1] = 0x7FFF;
	render::Picture text{apps::kMessageBox, std::vector<std::uint8_t>(std::size_t{256} * 48 * 4, 0)};
	const auto ink = rgba(0x7FFF);
	std::copy(ink.begin(), ink.end(), text.rgba.begin() + (8 * 256 + 16) * 4);  // the window's first pixel
	const render::Picture zero = apps::boardPicture(b, &picture, 0, text, textArt);
	PT_CHECK(zero.extent.width == 256 && zero.extent.height == 48);
	PT_CHECK(at(zero, 0, 0) == rgba(1) && at(zero, 8, 0) == rgba(2) && at(zero, 100, 0) == rgba(3) && at(zero, 232, 0) == rgba(4) &&
			 at(zero, 255, 0) == rgba(6));
	PT_CHECK(at(zero, 0, 8) == rgba(7) && at(zero, 8, 8) == rgba(8) && at(zero, 232, 8) == rgba(10) && at(zero, 0, 40) == rgba(13) &&
			 at(zero, 255, 47) == rgba(3));  // tile 17 is colour 17 % 15 + 1
	PT_CHECK(at(zero, 16, 8) == rgba(14) && at(zero, 63, 39) == rgba(14) && at(zero, 64, 8) == rgba(9));
	PT_CHECK(at(zero, 72, 8) == rgba(1) && at(zero, 80, 8) == rgba(15));  // the letter moved to the window at tile 9
	const render::Picture two = apps::boardPicture(b, nullptr, 2, text, textArt);
	PT_CHECK(at(two, 16, 8) == rgba(201) && at(two, 64, 8) == rgba(215) && at(two, 100, 0) == rgba(203));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("field_menu_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	auto a = apps::readMenuArt(fs::Tree(*image));
	PT_CHECK(a && a->frame.count() >= 9);
	auto b = apps::readBoardArt(fs::Tree(*image));
	PT_CHECK(b && b->frame.count() >= 18 && b->colors.size() >= 48);
	PT_CHECK(apps::readBoardPicture(fs::Tree(*image), 0, 0).has_value() && !apps::readBoardPicture(fs::Tree(*image), 2, 0));
}

}  // namespace

int main() {
	window();
	yesNo();
	board();
	playersRom();
	return test::finish("field_menu_test");
}
