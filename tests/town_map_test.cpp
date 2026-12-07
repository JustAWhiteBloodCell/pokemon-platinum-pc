// The town map Fly opens (town-map.md): the cursor's steps and range, which icon a block picks, A and B, the landing,
// and with the player's ROM its tables and pictures.
#include <cstdio>
#include <cstdlib>

#include "apps/town_map.h"
#include "apps/menu_draw.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace {

input::Actions keys(std::initializer_list<input::Action> actions) {
	input::Actions out;
	for (const input::Action a : actions) {
		out.set(static_cast<std::size_t>(a));
	}
	return out;
}

// A 30 x 30 grid of zone 1 but for zone 2 on block (5, 24) and 0 on (12, 12); a town icon for zone 2 (slot 7) and
// one for block (26, 18) (slot 18); blocks named on (5, 24), (5, 25), (26, 18), and (6, 24) only with unlock bit 8.
apps::TownMapData synthetic() {
	apps::TownMapData d;
	d.width = d.height = 30;
	d.zones.assign(900, 1);
	d.zones[24 * 30 + 5] = 2;
	d.zones[12 * 30 + 12] = 0;
	d.extras = {{12, 12, 207}};
	d.blocks = {{5, 24, 0, 0}, {5, 25, 1, 0}, {26, 18, 2, 0}, {6, 24, 1, 8}};
	d.icons[7] = {2, 7, 2, 1, 0, 31, 164};
	d.icons[18] = {172, 16, 6, 1, 2, 182, 126};
	for (std::size_t i = 0; i < apps::kTownMapIcons; ++i) {
		if (i != 7 && i != 18) {
			d.icons[i] = {999, static_cast<std::uint16_t>(i), 0, 0, 0, 0, 0};
		}
	}
	return d;
}

void cursor() {
	const apps::TownMapData d = synthetic();
	apps::TownMap m;
	m.x = 5, m.z = 25;
	m.age = apps::kMapInput;
	using input::Action;
	// Held right: a step on the first frame, then one each kMapStepFrames, stopping at x 28.
	std::vector<int> steps;
	for (int f = 1; f <= 200; ++f) {
		const std::uint8_t before = m.x;
		PT_CHECK(apps::stepTownMap(m, d, keys({Action::Right}), {}) == apps::TownMapEnd::None);
		if (m.x != before) {
			steps.push_back(f);
		}
	}
	PT_CHECK(m.x == apps::kMapRight && steps.size() == 23 && steps[0] == 1 && steps[1] == 1 + apps::kMapStepFrames);
	for (int f = 0; f < 300; ++f) {
		(void)apps::stepTownMap(m, d, keys({Action::Up, Action::Left}), {});
	}
	PT_CHECK(m.x == apps::kMapLeft && m.z == apps::kMapTop);  // diagonals move both ways, each to its edge
	for (int f = 0; f < 300; ++f) {
		(void)apps::stepTownMap(m, d, keys({Action::Down}), {});
	}
	PT_CHECK(m.z == apps::kMapBottom);
	PT_CHECK(apps::townMapZone(d, 12, 12) == 207 && apps::townMapZone(d, 5, 24) == 2 && apps::townMapZone(d, 29, 29) == 1);
}

void choosing() {
	const apps::TownMapData d = synthetic();
	using input::Action;
	const auto settle = [&](apps::TownMap &m) {
		for (int f = 0; f < 10; ++f) {
			(void)apps::stepTownMap(m, d, {}, {});
		}
	};
	apps::TownMap m;
	m.x = 5, m.z = 25;
	m.age = apps::kMapInput;
	(void)apps::stepTownMap(m, d, keys({Action::Up}), {});
	PT_CHECK(m.z == 24 && !m.selected);  // the town is closed
	settle(m);
	PT_CHECK(apps::stepTownMap(m, d, {}, keys({Action::Confirm})) == apps::TownMapEnd::None);
	m.open[7] = true;
	(void)apps::stepTownMap(m, d, keys({Action::Down}), {});
	settle(m);
	(void)apps::stepTownMap(m, d, keys({Action::Up}), {});
	PT_CHECK(m.selected == 7u);
	PT_CHECK(apps::stepTownMap(m, d, {}, keys({Action::Confirm})) == apps::TownMapEnd::None);  // mid-step
	settle(m);
	PT_CHECK(apps::stepTownMap(m, d, {}, keys({Action::Confirm})) == apps::TownMapEnd::Chosen);
	const std::vector<sim::Location> open{{9, 0, 0}, {2, 180, 777, sim::Facing::Down}};
	PT_CHECK(apps::townMapLanding(m, d, open) == open[1]);
	PT_CHECK(m.ending == apps::TownMapEnd::Chosen && m.closing == 1);
	PT_CHECK(apps::stepTownMap(m, d, {}, keys({Action::Cancel})) == apps::TownMapEnd::None && m.closing == 2);
	m.ending = apps::TownMapEnd::None;
	PT_CHECK(apps::stepTownMap(m, d, {}, keys({Action::Cancel})) == apps::TownMapEnd::Closed);

	// A block-kind icon: only its block; with two open towns of its zone, the one in the cursor's block.
	apps::TownMap league;
	league.x = 26, league.z = 18;
	league.age = apps::kMapInput;
	league.open[18] = true;
	(void)apps::stepTownMap(league, d, keys({Action::Up}), {});
	PT_CHECK(!league.selected);
	settle(league);
	(void)apps::stepTownMap(league, d, keys({Action::Down}), {});
	PT_CHECK(league.selected == 18u);
	const std::vector<sim::Location> two{{172, 26 * 32 + 5, 17 * 32 + 9}, {172, 26 * 32 + 5, 18 * 32 + 9}};
	PT_CHECK(apps::townMapLanding(league, d, two) == two[1]);

	// A block with an unlock mask names nothing without its bit.
	apps::TownMap far;
	far.x = 6, far.z = 24;
	PT_CHECK(apps::townMapBlock(d, far) == nullptr);
	far.unlock = 8;
	PT_CHECK(apps::townMapBlock(d, far) != nullptr);
}

// The way in and out (town-map.md, Fades), frame by frame as one run measured them, and the cursor's two cells.
void ways() {
	const apps::TownMapData d = synthetic();
	apps::TownMap m;
	m.x = 5, m.z = 25;
	m.age = 1;
	using input::Action;
	using Cover = apps::TownMapCover;
	std::vector<std::pair<std::uint16_t, Cover>> in;
	for (std::uint16_t age = 1; age <= 80; ++age) {
		if (age > 1) {
			PT_CHECK(apps::stepTownMap(m, d, keys({Action::Down}), keys({Action::Cancel})) == apps::TownMapEnd::None ||
					 age >= apps::kMapInput);
		}
		if (m.ending != apps::TownMapEnd::None) {
			break;
		}
		const Cover c = apps::townMapCover(m);
		if (in.empty() || in.back().second != c) {
			in.emplace_back(age, c);
		}
	}
	// B pressed every frame closes on kMapInput, and the cursor did not move before.
	PT_CHECK(m.ending == apps::TownMapEnd::Closed && m.age == apps::kMapInput && m.z == 25);
	const std::vector<std::pair<std::uint16_t, Cover>> wantIn{
		{1, {false, std::nullopt, 0}},  {6, {false, std::nullopt, 2}},  {8, {false, std::nullopt, 5}},
		{10, {false, std::nullopt, 7}}, {12, {false, std::nullopt, 10}}, {14, {false, std::nullopt, 13}},
		{16, {false, std::nullopt, 16}}, {45, {true, 42, 0}},            {47, {true, 85, 0}},
		{49, {true, 127, 0}},           {51, {true, std::nullopt, 0}}};
	PT_CHECK(in == wantIn);
	std::vector<std::pair<std::uint16_t, Cover>> out{{1, apps::townMapCover(m)}};
	while (!apps::townMapDone(m)) {
		(void)apps::stepTownMap(m, d, {}, keys({Action::Confirm}));
		const Cover c = apps::townMapCover(m);
		if (out.back().second != c) {
			out.emplace_back(m.closing, c);
		}
	}
	const std::vector<std::pair<std::uint16_t, Cover>> wantOut{
		{1, {true, std::nullopt, 0}},    {23, {true, 128, 0}},           {25, {true, 85, 0}},
		{27, {true, 42, 0}},             {29, {false, std::nullopt, 16}}, {56, {false, std::nullopt, 13}},
		{58, {false, std::nullopt, 10}}, {60, {false, std::nullopt, 8}},  {62, {false, std::nullopt, 5}},
		{64, {false, std::nullopt, 2}},  {66, {false, std::nullopt, 0}}};
	PT_CHECK(out == wantOut && m.closing == 66);
	m.ending = apps::TownMapEnd::Chosen;
	m.closing = 104;
	PT_CHECK(!apps::townMapDone(m) && apps::townMapCover(m).dark == 16);
	m.closing = 105;
	PT_CHECK(apps::townMapCover(m).dark == 13);
	m.closing = 115;
	PT_CHECK(apps::townMapDone(m) && apps::townMapCover(m).dark == 0);

	// The circle: row 96 from x 86 to 169 at radius 42, row 55 from 119 to 136, row 54 and row 138 black.
	const render::Picture iris = apps::townMapIris(42);
	const auto clear = [&](std::size_t x, std::size_t y) { return iris.rgba[(y * 256 + x) * 4 + 3] == 0; };
	PT_CHECK(clear(86, 96) && clear(169, 96) && !clear(85, 96) && !clear(170, 96));
	PT_CHECK(clear(119, 55) && clear(136, 55) && !clear(118, 55) && !clear(137, 55));
	PT_CHECK(!clear(128, 54) && !clear(128, 138) && clear(128, 137));

	apps::TownMap c;
	for (const auto &[age, cell] : std::vector<std::pair<std::uint16_t, std::size_t>>{
			 {45, 1}, {46, 0}, {79, 0}, {80, 1}, {113, 1}, {114, 0}, {148, 1}}) {
		c.age = age;
		PT_CHECK(apps::townMapCursorCell(c) == cell);
	}
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("town_map_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto data = apps::readTownMapData(tree);
	PT_CHECK(data.has_value());
	if (!data) {
		std::fprintf(stderr, "%s\n", data.error().message.c_str());
		return;
	}
	PT_CHECK(data->blocks.size() == 182 && data->extras.size() == 13 && data->width == 30);
	PT_CHECK(data->icons[0].zone == 411 && data->icons[7].zone == 3 && data->icons[17].flag == 67);
	// The harness's blocks (town_map_fly.py): Route 201, Twinleaf and Jubilife.
	PT_CHECK(apps::townMapZone(*data, 3, 26) == 342 && apps::townMapZone(*data, 3, 27) == 411 &&
			 apps::townMapZone(*data, 5, 24) == 3);
	auto art = apps::readTownMapArt(tree);
	PT_CHECK(art.has_value());
	if (!art) {
		std::fprintf(stderr, "%s\n", art.error().message.c_str());
	}
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	PT_CHECK(art && font);
	if (art && font) {
		// The map from Route 201 with Twinleaf and Jubilife open, as the game drew it (town-map.md, The pictures):
		// a road blended over the map, Jubilife's icon in the city row, and the bar's ink.
		apps::TownMap m;
		m.x = m.playerX = 3, m.z = m.playerZ = 26;
		m.open[0] = m.open[7] = true;
		const std::vector<std::uint16_t> word{0x12C};
		const render::Picture p = apps::townMapPicture(*art, m, *data, *font, word, word);
		const auto five = [&](std::int64_t x, std::int64_t y) {
			const std::size_t i = static_cast<std::size_t>(y * 256 + x) * 4;
			return std::array<int, 3>{p.rgba[i] >> 3, p.rgba[i + 1] >> 3, p.rgba[i + 2] >> 3};
		};
		PT_CHECK(p.extent.width == 256 && p.extent.height == 192);
		PT_CHECK((five(70, 100) == std::array{31, 21, 8}) && (five(56, 130) == std::array{30, 13, 13}));
	}
	std::printf("town_map_test: %zu blocks, %zu extra zones\n", data->blocks.size(), data->extras.size());
}

}  // namespace

int main() {
	cursor();
	choosing();
	ways();
	playersRom();
	return test::finish("town_map_test");
}
