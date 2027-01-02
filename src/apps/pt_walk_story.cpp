// Plays the story through by a list of goals, without a window or help (docs/design/story-walk.md): the seed is set once
// at the new game. Prints each goal as it is reached and what play passed over, then a report.
//
// usage: pt_walk_story ROM --seed N [--goals FILE] [--rules DIR] [--starter 0-2] [--until STRETCH] [--keep DIR]
//                      [--from FILE --goal K] [--training 1]
//   --goals  the list (default tools/story/goals.txt)
//   --keep   write the state after each goal and at a stop there: a state of the player's game, never for the repository
//   --from   go on from a kept state, before goal K; the report says so
//   --training  1: after each goal try the way from the nurse to the grass, put the game back, and end at 1 if one failed
// Ends at 0 when the list, or stretch STRETCH, is played to its end, else at 1.
#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>

#include "apps/story_goals.h"
#include "rom/rom.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_walk_story: %s\n", message.c_str());
	return 1;
}

unsigned long number(const std::string &text) { return std::strtoul(text.c_str(), nullptr, 0); }

}  // namespace

int main(int argc, char **argv) {
	std::map<std::string, std::string> given{{"--goals", "tools/story/goals.txt"}, {"--rules", "scripts/field"},
											 {"--starter", "0"}, {"--until", "65535"}, {"--goal", "0"},
											 {"--seed", ""}, {"--keep", ""}, {"--from", ""}, {"--save", ""}, {"--training", "0"}};
	if (argc < 2 || argc % 2 != 0) {
		return fail("usage: pt_walk_story ROM --seed N [--goals FILE] [--rules DIR] [--starter 0-2] [--until STRETCH] "
					"[--keep DIR] [--save FILE.sav] [--from FILE.state] [--goal K] [--training 1]");
	}
	for (int k = 2; k + 1 < argc; k += 2) {
		const auto option = given.find(argv[k]);
		if (option == given.end()) {
			return fail(std::string("unknown option ") + argv[k]);
		}
		option->second = argv[k + 1];
	}
	if (given.at("--seed").empty()) {
		return fail("--seed is needed: a run says which seed it played");
	}
	std::setvbuf(stdout, nullptr, _IOLBF, 0);
	std::ifstream in(given.at("--goals"));
	const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	const auto goals = apps::readStoryGoals(text);
	if (!goals) {
		return fail(goals.error().message);
	}
	const auto image = rom::Image::load(argv[1]);
	if (!image) {
		return fail(image.error().message);
	}
	apps::StoryWalkOptions options;
	options.rules = given.at("--rules");
	options.seed = static_cast<std::uint32_t>(number(given.at("--seed")));
	options.save = given.at("--save");
	options.starter = static_cast<std::uint8_t>(number(given.at("--starter")));
	options.say = [](const std::string &line) { std::printf("%s\n", line.c_str()); };
	auto made = apps::StoryWalk::create(*image, options);
	if (!made) {
		return fail(made.error().message);
	}
	apps::StoryWalk &walk = **made;
	const std::string from = given.at("--from"), keep = given.at("--keep");
	apps::StoryRunOptions run;
	run.first = from.empty() && options.save.empty() ? 0 : number(given.at("--goal"));
	run.lastStretch = static_cast<std::uint16_t>(number(given.at("--until")));
	if (!from.empty()) {
		if (auto on = walk.goOn(from); !on) {
			return fail(on.error().message);
		}
	}
	run.reached = [&](std::size_t k) -> rom::Result<void> {
		const auto &g = walk.game();
		const auto &party = g.wild().party;
		std::printf("goal %zu reached: stretch %u, zone %u at %d,%d, step %llu, level %u, HP %u/%u\n", k, (*goals)[k].stretch,
					g.state().zone, g.state().x, g.state().z, static_cast<unsigned long long>(walk.tally().steps),
					party.empty() ? 0u : party.front().level, party.empty() ? 0u : party.front().hp,
					party.empty() ? 0u : party.front().maxHp);
		return keep.empty() ? rom::Result<void>{} : walk.keep(std::format("{}/goal-{:03}.state", keep, k));
	};
	bool trains = true;
	if (number(given.at("--training")) != 0) {
		run.untrained = [&](std::size_t k, const std::string &why) {
			trains = false;
			std::printf("NO TRAINING on the way to goal %zu: %s\n", k, why.c_str());
		};
	}
	const apps::StoryRunEnd end = apps::runStory(walk, *goals, run);
	if (!end.stopped.empty() && !keep.empty()) {
		if (const auto kept = walk.keep(keep + "/stopped.state"); !kept) {
			std::printf("the stop's state is not kept: %s\n", kept.error().message.c_str());
		}
	}
	const apps::WalkTally &t = walk.tally();
	const auto &s = walk.game().state();
	std::printf("seed %u%s: %zu of %zu goals, stretch %u played, zone %u at %d,%d, step %llu\n", options.seed,
				!from.empty() ? " from a kept state" : options.save.empty() ? "" : " from a game save", end.goals, goals->size(), end.stretch, s.zone, s.x, s.z,
				static_cast<unsigned long long>(t.steps));
	std::printf("  battles %u, %u of them double, lost %u, ran %u, nurse %u; passed over %zu\n", t.battles, t.doubles,
				t.lost, t.ran, t.nursed, walk.passedOver().size());
	std::printf("  wild Pokemon met %u in %u steps on their tiles; the rule gives %.1f\n", t.met, t.grassSteps, t.metExpected);
	std::printf("  places entered %zu:", t.places.size());
	for (const std::uint8_t place : t.places) {
		std::printf(" %u", place);
	}
	std::printf("\n");
	for (const apps::PassedOver &p : walk.passedOver()) {
		std::printf("  zone %u: %s\n", p.zone, p.what.c_str());
	}
	if (!end.stopped.empty()) {
		std::printf("  people there, as id:look at x,z:");
		for (const auto &p : s.people) {
			if (!p.hidden) {
				std::printf(" %u:%u at %d,%d", p.id, p.look, p.x, p.z);
			}
		}
		std::printf("\nSTOPPED %s\n", end.stopped.c_str());
		return 1;
	}
	return trains ? 0 : 1;
}
