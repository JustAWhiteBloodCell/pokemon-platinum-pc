// Command 763's scene (sim/legend_scene.h) against two runs of the game (tools/harness/menu_legend_draws.py, A every 30
// frames from 100 and every 47 from 113): each message and cry on its frame, and with the ROM's ten targets every draw
// (script-commands/700-799.md, Command 763).

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

#include <algorithm>

#include "rom_fixture.h"
#include "rom/rom.h"
#include "sim/legend_scene.h"

using namespace pt;

namespace {

using Frames = std::vector<std::pair<int, std::uint16_t>>;  // a frame, and the entry or species

struct Run {
	const char *keys;
	std::vector<int> taken;  // the frame before the pass that saw each message over
	Frames prints, cries;
	int ends;  // the script's cry a frame later
	std::uint32_t before, after;  // the LCRNG's state at the first draw and after the last
	std::vector<std::pair<int, int>> draws;  // how many were made before a frame
};

const std::vector<Run> kRuns{
	{"every 30",
	 {372, 674, 3221, 4001, 6132, 7422, 8414, 8682, 9852, 10421},
	 {{193, 14}, {373, 16}, {2252, 18}, {3222, 19}, {5625, 20}, {6273, 21}, {7423, 22}, {8497, 23}, {9611, 24},
	  {10096, 25}, {10762, 26}},
	 {{1890, 483}, {2008, 484}, {4420, 480}, {4854, 481}, {5122, 482}, {9489, 483}, {9539, 484}, {9853, 487},
	  {10898, 487}},
	 11098,
	 0x36EA518D,
	 0xAA56728A,
	 {{4103, 0}, {4104, 6}, {5490, 9}, {8444, 9}, {8445, 11}, {9000, 65}, {9500, 113}, {10000, 161}, {10500, 211},
	  {11000, 260}, {11098, 263}}},
	{"every 47",
	 {396, 726, 3405, 4251, 6460, 7822, 8950, 9232, 10454, 11065},
	 {{193, 14}, {397, 16}, {2304, 18}, {3406, 19}, {5875, 20}, {6601, 21}, {7823, 22}, {9033, 23}, {10161, 24},
	  {10698, 25}, {11406, 26}},
	 {{1942, 483}, {2060, 484}, {4670, 480}, {5104, 481}, {5372, 482}, {10039, 483}, {10089, 484}, {10455, 487},
	  {11542, 487}},
	 11742,
	 0x36EA518D,
	 0x2BDC6D69,
	 {{9000, 12}, {9500, 61}, {10000, 108}, {10500, 154}, {11000, 199}, {11500, 249}, {11742, 268}}},
};

constexpr int kLimit = 20000;

// The run's frames, its keys pressed at every other frame a message is out too when `eager`: those change nothing.
void timeline(const Run &want) {
	script::LegendRun run;
	const sim::LegendTargets targets{};
	sim::Lcg rng;
	Frames prints, cries;
	int ended = 0;
	for (int f = 0; f < kLimit && ended == 0; ++f) {
		PT_CHECK(sim::legendValid(run));
		const auto now = sim::stepLegend(run, targets, rng, std::ranges::contains(want.taken, f));
		if (now.prints) {
			prints.emplace_back(f, *now.prints);
		}
		for (const std::uint16_t species : now.cries) {
			cries.emplace_back(f, species);
		}
		ended = now.ended ? f : 0;
	}
	PT_CHECK(prints == want.prints);
	PT_CHECK(cries == want.cries);
	PT_CHECK(ended == want.ends);
	if (prints != want.prints || cries != want.cries || ended != want.ends) {
		std::fprintf(stderr, "legend_scene_test: %s: ends at %d, not %d\n", want.keys, ended, want.ends);
	}
}

// With no key the scene waits at entry 14 for good, and draws nothing.
void waits() {
	script::LegendRun run;
	sim::Lcg rng{1};
	int prints = 0;
	for (int f = 0; f < kLimit; ++f) {
		const auto now = sim::stepLegend(run, {}, rng, false);
		prints += now.prints ? 1 : 0;
		PT_CHECK(!now.ended);
	}
	PT_CHECK(prints == 1 && rng.state == 1 && !run.over);
}

void refused() {
	const auto bad = [](auto change) {
		script::LegendRun run;
		change(run);
		return !sim::legendValid(run);
	};
	PT_CHECK(sim::legendValid({}));
	PT_CHECK(bad([](auto &r) { r.part = 0xFF; }));
	PT_CHECK(bad([](auto &r) { r.taken = 0xFF; }));
	PT_CHECK(bad([](auto &r) { r.sprites[0].mode = script::LegendSpriteMode{0}; }));
	PT_CHECK(bad([](auto &r) { r.sprites[1].target = sim::kLegendTargets; }));
	PT_CHECK(bad([](auto &r) { r.sprites[2].angle = 360; }));
	PT_CHECK(bad([](auto &r) { r.sprites[2].size[1] = 0; }));
	PT_CHECK(bad([](auto &r) { r.sprites[0].x = INT32_MIN; }));
}

void draws(const Run &want, const sim::LegendTargets &targets) {
	script::LegendRun run;
	sim::Lcg rng{want.before};
	std::vector<std::pair<int, int>> made;
	for (int f = 0; f <= want.ends; ++f) {
		if (std::ranges::contains(want.draws, f, &std::pair<int, int>::first)) {
			int count = 0;
			for (sim::Lcg from{want.before}; from.state != rng.state && count < kLimit; ++count) {
				(void)from.next();
			}
			made.emplace_back(f, count);
		}
		(void)sim::stepLegend(run, targets, rng, std::ranges::contains(want.taken, f));
	}
	PT_CHECK(made == want.draws);
	PT_CHECK(rng.state == want.after);
	std::printf("legend_scene_test: %s: %d draws, the game's\n", want.keys, made.back().second);
}

}  // namespace

int main() {
	for (const Run &run : kRuns) {
		timeline(run);
	}
	waits();
	refused();
	if (const char *path = std::getenv("PT_ROM")) {
		const auto image = rom::Image::load(path);
		PT_CHECK(image.has_value());
		const auto targets = image ? sim::readLegendTargets(*image) : std::unexpected(rom::Error{"no image"});
		PT_CHECK(targets.has_value());
		if (targets) {
			for (const Run &run : kRuns) {
				draws(run, *targets);
			}
		}
	}
	return pt::test::finish("legend_scene_test");
}
