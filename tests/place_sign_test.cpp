// The sign with a place's name (apps/place_sign.h): when it slides, as tools/harness/place_sign.py measured it, a new
// place while one is up, and with PT_ROM a zone's sign from the player's ROM.
#include <algorithm>
#include <cstdlib>

#include "apps/place_sign.h"
#include "rom_fixture.h"

namespace {

using namespace pt;

constexpr apps::ZonePlace kTown{1, 2}, kRoute{16, 3}, kHouse{1, 6, true}, kNameless{0, 0};

void slides() {
	apps::SignShow show;
	apps::step(show, kTown, apps::SignEntry::Walk);
	PT_CHECK(!show.up);  // no sign where the game starts
	apps::step(show, kHouse, apps::SignEntry::Walk);
	PT_CHECK(!show.up);  // the same place
	apps::step(show, kRoute, apps::SignEntry::Walk);
	PT_CHECK(show.up == kRoute);
	std::vector<std::pair<int, int>> seen;
	int last = -apps::kSignTall;
	constexpr int kFrames = 200;
	for (int age = 0; age < kFrames; ++age) {
		if (const int shift = apps::signShift(show); shift != last) {
			seen.emplace_back(age, shift);
			last = shift;
		}
		apps::step(show, kRoute, apps::SignEntry::Walk);
	}
	const std::vector<std::pair<int, int>> game{
		{6, -34}, {8, -30}, {10, -26}, {12, -22}, {14, -18}, {16, -14}, {18, -10}, {20, -6}, {22, -2}, {24, 0},
		{146, -4}, {148, -8}, {150, -12}, {152, -16}, {154, -20}, {156, -24}, {158, -28}, {160, -32}, {162, -36}, {164, -40}};
	PT_CHECK(seen == game && !show.up);
}

void hurried() {
	apps::SignShow show;
	apps::step(show, kTown, apps::SignEntry::Walk);
	apps::step(show, kRoute, apps::SignEntry::Walk);
	constexpr int kUp = 60, kGone = 22;
	for (int i = 0; i < kUp; ++i) {
		apps::step(show, kRoute, apps::SignEntry::Walk);
	}
	PT_CHECK(apps::signShift(show) == 0);
	apps::step(show, kTown, apps::SignEntry::Walk);
	PT_CHECK(show.up == kRoute && show.next == kTown && apps::signShift(show) < 0);
	for (int i = 0; i < kGone; ++i) {
		apps::step(show, kTown, apps::SignEntry::Walk);
	}
	PT_CHECK(show.up == kTown && !show.next);
	// A place with no sign brings none.
	apps::SignShow quiet;
	apps::step(quiet, kTown, apps::SignEntry::Walk);
	apps::step(quiet, kNameless, apps::SignEntry::Walk);
	PT_CHECK(!quiet.up && !quiet.next);
}

// A warp brings the sign of the place it leads to, the same as before or not, but none into a room. A script's own warp
// brings none.
void warps() {
	using apps::SignEntry;
	apps::SignShow show;
	apps::step(show, kTown, SignEntry::Walk);
	apps::step(show, kHouse, SignEntry::Warp);
	PT_CHECK(!show.up);
	apps::step(show, kHouse, SignEntry::Walk);
	apps::step(show, kTown, SignEntry::Warp, apps::kOutdoorsLead);
	PT_CHECK(show.up == kTown && show.age == apps::kOutdoorsLead);
	apps::SignShow quiet;
	apps::step(quiet, kTown, SignEntry::Walk);
	apps::step(quiet, kRoute, SignEntry::Script);
	apps::step(quiet, kRoute, SignEntry::Walk);
	PT_CHECK(!quiet.up);
	// A script that walks the player over a border brings the sign as without it; its warp does not (script_border.py,
	// place_sign_warps.py).
	PT_CHECK(apps::signEntry(false, true, false) == SignEntry::Walk && apps::signEntry(false, true, true) == SignEntry::Script);
	PT_CHECK(apps::signEntry(false, false, true) == SignEntry::Walk && apps::signEntry(true, true, true) == SignEntry::Warp);
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("place_sign_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto sign = apps::PlaceSign::create(*image, tree);
	PT_CHECK(sign.has_value());
	if (!sign) {
		std::fprintf(stderr, "%s\n", sign.error().message.c_str());
		return;
	}
	const render::Picture picture = (*sign)->picture(kRoute);
	const auto alpha = [&](std::size_t x, std::size_t y) {
		return picture.rgba[(y * apps::kSignWide + x) * render::kRgbaBytes + render::kAlpha];
	};
	PT_CHECK(alpha(0, 0) == 0 && alpha(60, 25) != 0 && alpha(133, 39) == 0);
	PT_CHECK(picture.rgba != (*sign)->picture({17, 3}).rgba);  // another route's name
}

}  // namespace

int main() {
	slides();
	hurried();
	warps();
	playersRom();
	return test::finish("place_sign_test");
}
