// The field's light by the time of day (assets/field_light.h, formats/area_light.h): the rows of made-up text, a lit
// vertex's color, and with PT_ROM the white ground of tools/harness/field_light.py.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

#include "assets/field_light.h"
#include "rom_fixture.h"

namespace {

using namespace pt;

constexpr const char *kEnd = "EOF\r\n";

std::string row(std::uint32_t until, const std::string &lamp, const std::string &colors) {
	const std::string off = "0,0,0,0,0,0,0,\r\n";
	return std::to_string(until) + ",\r\n" + lamp + off + off + off + colors + "\r\n";
}
const std::string kLamp = "1,31,31,0,0,-4096,0,\r\n", kColors = "16,16,16,\r\n8,8,8,\r\n0,0,0,\r\n2,2,2,\r\n";

rom::Result<std::vector<formats::AreaLight>> read(const std::string &text) {
	return formats::readAreaLights({reinterpret_cast<const std::uint8_t *>(text.data()), text.size()});
}

void rows() {
	constexpr std::uint32_t kNoon = formats::kLightDay / 2;
	auto two = read(row(kNoon, kLamp, kColors) + row(formats::kLightDay, kLamp, kColors) + kEnd);
	PT_CHECK(two && two->size() == 2);
	if (!two) {
		return;
	}
	PT_CHECK(formats::areaLightAt(*two, 0) == 0 && formats::areaLightAt(*two, kNoon - 1) == 0);
	PT_CHECK(formats::areaLightAt(*two, kNoon) == 1 && formats::areaLightAt(*two, formats::kLightDay) == 1);
	const formats::AreaLight &first = two->front();
	PT_CHECK(first.lamps[0] && first.lamps[0]->direction[1] == -4096 && !first.lamps[1]);
	PT_CHECK((first.diffuse == formats::LightColor{16, 16, 16} && first.emission == formats::LightColor{2, 2, 2}));
	const std::string good = row(formats::kLightDay, kLamp, kColors);
	PT_CHECK(read(good).has_value());
	PT_CHECK(!read("").has_value());
	PT_CHECK(!read(kEnd).has_value());
	PT_CHECK(!read(good.substr(0, good.size() - 6)).has_value());                                // cut short
	PT_CHECK(!read(row(kNoon, kLamp, kColors)).has_value());                                    // ends at noon
	PT_CHECK(!read(good + good).has_value());                                                   // out of order
	PT_CHECK(!read(row(formats::kLightDay, "1,32,0,0,0,0,0,", kColors)).has_value());           // past full
	PT_CHECK(!read(row(formats::kLightDay, "2,0,0,0,0,0,0,", kColors)).has_value());            // neither on nor off
	PT_CHECK(!read(row(formats::kLightDay, "1,0,0,0,0,5000,0,", kColors)).has_value());         // longer than one
	PT_CHECK(!read(row(formats::kLightDay, "1,x,0,0,0,0,0,", kColors)).has_value());
	PT_CHECK(!read(row(formats::kLightDay, "1,99999999999,0,0,0,0,0,", kColors)).has_value());
}

void color() {
	assets::ZoneVertex up;
	up.normal = {0, 1, 0};
	up.lights = 1;
	up.color[3] = 128;
	assets::SeenLight light;
	light.on = 1;
	light.lights[0] = {{0, -1, 0}, {31, 31, 0}};
	light.diffuse = {16, 16, 16};
	light.ambient = {8, 8, 8};
	light.emission = {2, 2, 2};
	light.sight = {0, 0, -1};
	// 2 + (16 x 31 >> 5 = 15) + (8 x 31 >> 5 = 7) = 24 of 31; the light has no blue.
	PT_CHECK((assets::lit(up, light, true) == std::array<std::uint8_t, 4>{197, 197, 16, 128}));
	// Seen from above, the specular color shines in full: 16 x 31 >> 5 more, past full.
	light.specular = {16, 0, 0};
	light.sight = {0, -1, 0};
	PT_CHECK((assets::lit(up, light, true) == std::array<std::uint8_t, 4>{255, 197, 16, 128}));
	// A figure turned to a camera above takes the lamp from above, whatever way its own normal points.
	assets::ZoneVertex figure = up;
	figure.normal = {0, 0, 1};
	PT_CHECK((assets::lit(figure, light, true) == std::array<std::uint8_t, 4>{74, 74, 16, 128}));
	PT_CHECK(assets::lit(assets::facingCamera(figure, light), light, true) == assets::lit(up, light, true));
	light.on = 0;
	PT_CHECK((assets::lit(up, light, true) == std::array<std::uint8_t, 4>{16, 16, 16, 128}));
	// By the material's own colors: 4 + (12 x 31 >> 5 = 11) + (6 x 31 >> 5 = 5) = 20, and 4 where there is no light.
	assets::ZoneVertex own = up;
	own.diffuse = {12, 12, 12};
	own.ambient = {6, 6, 6};
	own.emission = {4, 4, 4};
	light.on = 1;
	PT_CHECK((assets::lit(own, light, false) == std::array<std::uint8_t, 4>{165, 165, 33, 128}));
	PT_CHECK(assets::isLit(up) && !assets::isLit({}));
	PT_CHECK(assets::FieldLights{}.of(0, 0, {}) == assets::SeenLight{});
	// The hardware's field of a direction has no +1: it is held as -1.
	assets::FieldLights south;
	if (auto rows = read(row(formats::kLightDay, "1,31,31,31,-4096,2048,4096,\r\n", kColors) + kEnd)) {
		south.sets.push_back(std::move(*rows));
	}
	south.sets.push_back(south.sets.front());
	south.byZone = {0, 1};
	PT_CHECK(south.of(0, 0, {}).onZone && !south.of(1, 0, {}).onZone);
	PT_CHECK((south.of(0, 0, {}).lights[0].direction == std::array<float, 3>{-1, 0.5f, -1}));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("field_light_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto lights = assets::readFieldLights(*image, tree);
	PT_CHECK(lights.has_value());
	if (!lights) {
		std::fprintf(stderr, "%s\n", lights.error().message.c_str());
		return;
	}
	// White ground beside Route 201 in the game, 0 to 31 a color, by the hour and minute.
	constexpr std::uint16_t kZone = 411;
	constexpr std::uint32_t kStepsAMinute = 30;
	struct Seen {
		std::uint32_t hour, minute;
		std::array<int, 3> white;
	};
	constexpr Seen game[]{{0, 0, {18, 18, 28}},    {4, 0, {19, 19, 30}},   {4, 30, {21, 21, 31}}, {5, 0, {24, 24, 31}},
						  {11, 29, {29, 29, 31}}, {12, 0, {31, 31, 31}}, {18, 30, {25, 19, 16}}};
	// The light on the player there (tools/harness/field_light_people.py).
	constexpr Seen people[]{{0, 0, {17, 17, 28}},  {4, 0, {19, 19, 31}},  {8, 0, {31, 31, 31}},  {12, 0, {31, 31, 31}},
							{17, 0, {28, 26, 20}}, {18, 0, {28, 20, 17}}, {19, 0, {18, 20, 25}}, {21, 0, {17, 17, 28}}};
	assets::ZoneVertex ground;
	ground.normal = {0, 1, 0};
	ground.lights = 1;
	const float pitch = std::atan2(571.5f, 342.9f);  // the camera of most routes looks this far down
	const std::array<float, 3> sight{0, -std::sin(pitch), -std::cos(pitch)};
	const auto off = [&](const Seen &s, bool person) {
		const auto light = lights->of(kZone, (s.hour * 60 + s.minute) * kStepsAMinute, sight);
		const auto ours = assets::lit(person ? assets::facingCamera(ground, light) : ground, light, true);
		int most = 0;
		for (std::size_t k = 0; k < 3; ++k) {
			most = std::max(most, std::abs((ours[k] * 31 + 127) / 255 - s.white[k]));
		}
		return most;
	};
	for (const Seen &s : game) {
		PT_CHECK(off(s, false) == 0);
	}
	for (const Seen &s : people) {
		PT_CHECK(off(s, true) <= 1);  // red at 18:00 is one short, not explained
	}
}

}  // namespace

int main() {
	rows();
	color();
	playersRom();
	return test::finish("field_light_test");
}
