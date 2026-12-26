// The goal list's reader, and with a ROM the story's first stretch on one seed (docs/design/story-walk.md).
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <unistd.h>

#include "apps/story_goals.h"
#include "rom_fixture.h"
#include "sim/eggs.h"
#include "sim/map_block.h"
#include "sim/wild.h"

using namespace pt;

namespace {

constexpr std::uint32_t kSeed = 1;
constexpr std::uint16_t kFirstStretch = 1;

void reads() {
	const auto goals = apps::readStoryGoals("# a remark\nstretch\ngoal flag 0x10 beat 3\n\tat 4 5 u  # there\n\tpress\n\ngoal\n\tto 7");
	PT_CHECK(goals.has_value());
	if (!goals) {
		return;
	}
	PT_CHECK(goals->size() == 2);
	const apps::StoryGoal &first = goals->front();
	PT_CHECK(first.stretch == 1 && first.line == 3 && first.until.size() == 2 && first.orders.size() == 2);
	PT_CHECK(first.until[0].numbers == std::vector<std::int32_t>{16});
	PT_CHECK((first.orders[0].numbers == std::vector<std::int32_t>{4, 5, 0}));
	PT_CHECK(goals->back().until.empty() && goals->back().orders.size() == 1);
}

void refuses() {
	for (const std::string_view text :
		 {"", "stretch\n", "goal\n", "to 4\n", "stretch\nto 4\n", "stretch 1\ngoal\n", "stretch\ngoal\n\tto\n",
		  "stretch\ngoal\n\tto 4 5\n", "stretch\ngoal\n\tto -1\n", "stretch\ngoal\n\tto 65536\n",
		  "stretch\ngoal\n\tto 4x\n", "stretch\ngoal\n\tto 99999999999999999999\n", "stretch\ngoal\n\tat 1 2 4\n",
		  "stretch\ngoal\n\tnurse 1 2 3\n", "stretch\ngoal\n\tfly 3\n", "stretch\ngoal flag\n", "stretch\ngoal luck 3\n"}) {
		const auto goals = apps::readStoryGoals(text);
		PT_CHECK(!goals.has_value());
		if (goals) {
			std::fprintf(stderr, "story_walk_test: taken: %.*s\n", static_cast<int>(text.size()), text.data());
		}
	}
}

// A repel comes out of the bag: with none there, USE is refused and nothing changes.
void repelNeedsOne(const rom::Image &image) {
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = 411;
	const auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (game) {
		PT_CHECK(!(*game)->useRepel(apps::Game::kRepels[0]).has_value() && !(*game)->repelWorks());
	}
}

// A walk that goes on from `game`, or none where that failed.
std::unique_ptr<apps::StoryWalk> walkFrom(const rom::Image &image, const apps::Game &game) {
	apps::StoryWalkOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	auto walk = apps::StoryWalk::create(image, options);
	PT_CHECK(walk.has_value());
	if (!walk) {
		return nullptr;
	}
	const auto file = std::filesystem::temp_directory_path() / ("pt_story_walk_test_" + std::to_string(::getpid()));
	const auto bytes = game.save();
	std::ofstream(file, std::ios::binary)
		.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	const auto on = (*walk)->goOn(file);
	std::filesystem::remove(file);
	PT_CHECK(on.has_value());
	return on ? std::move(*walk) : nullptr;
}

// An egg that hatches on the way: the walk closes the scene with no nickname, and the step ends.
void hatchesOnTheWay(const rom::Image &image) {
	constexpr std::uint16_t kRoute201 = 342;
	sim::battle::Battler lead;
	lead.species = 393;
	lead.level = 6;
	lead.hp = lead.maxHp = 23;
	sim::battle::Battler egg;
	egg.species = 387;
	egg.level = sim::wild::kEggLevel;
	egg.hp = egg.maxHp = 11;
	egg.egg = true;
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = kRoute201;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	options.party = {lead, egg};
	options.eggSteps = sim::eggs::kCycleSteps - 1;
	const auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	const auto walk = game ? walkFrom(image, **game) : nullptr;
	if (!walk) {
		return;
	}
	const auto end = walk->step(sim::Facing::Right);
	PT_CHECK(end.has_value() && *end == apps::WalkEnd::Done);
	const auto &party = walk->game().wild().party;
	PT_CHECK(party.size() == 2 && !party[1].egg && walk->passedOver().empty());
}

// A push of a bag in the Veilstone Gym ends with the bag at rest and the player where it stood.
void waitsForTheBag(const rom::Image &image) {
	constexpr std::uint16_t kGym = 133;
	constexpr int kArriving = 10;
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = kGym;
	options.at = std::array<std::int32_t, 2>{15, 10};
	options.facing = sim::Facing::Up;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	for (int k = 0; game && k < kArriving; ++k) {
		PT_CHECK((*game)->step({}).has_value());
	}
	const auto walk = game ? walkFrom(image, **game) : nullptr;
	if (!walk) {
		return;
	}
	const auto end = walk->step(sim::Facing::Right);
	PT_CHECK(end.has_value() && *end == apps::WalkEnd::Done);
	const sim::FieldState &at = walk->game().state();
	PT_CHECK(!at.bagSlide && at.x == 15 && at.z == 10);
	PT_CHECK(std::ranges::any_of(at.people, [](const sim::Person &p) {
		return p.id == sim::map_block::kBagId && p.x == 18 && p.z == 10;
	}));
}

void playsFirstStretch(const char *rom) {
	const auto image = rom::Image::load(rom);
	PT_CHECK(image.has_value());
	std::ifstream in(PT_SOURCE_DIR "/tools/story/goals.txt");
	const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	const auto goals = apps::readStoryGoals(text);
	PT_CHECK(goals.has_value());
	if (!image || !goals) {
		return;
	}
	repelNeedsOne(*image);
	hatchesOnTheWay(*image);
	waitsForTheBag(*image);
	apps::StoryWalkOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.seed = kSeed;
	auto walk = apps::StoryWalk::create(*image, options);
	PT_CHECK(walk.has_value());
	if (!walk) {
		return;
	}
	// A new game's bag has no Bicycle and no HM, and the walk may not help itself to one.
	constexpr std::uint16_t kCutMachine = 420;
	PT_CHECK(!(*walk)->ride().has_value() && (*walk)->game().state().ride == sim::Ride::Walk);
	PT_CHECK(!(*walk)->teach(kCutMachine, 0, 0).has_value());
	apps::StoryRunOptions run;
	run.lastStretch = kFirstStretch;
	const apps::StoryRunEnd end = apps::runStory(**walk, *goals, run);
	PT_CHECK(end.stretch == kFirstStretch && end.stopped.empty());
	PT_CHECK((*walk)->game().wild().party.size() == 1);
	PT_CHECK((*walk)->passedOver().empty());
	for (const apps::PassedOver &p : (*walk)->passedOver()) {
		std::fprintf(stderr, "story_walk_test: passed over in zone %u: %s\n", p.zone, p.what.c_str());
	}
	if (!end.stopped.empty()) {
		std::fprintf(stderr, "story_walk_test: %s\n", end.stopped.c_str());
	}
	// Whether it could train is tried and taken back: nothing to try yet, then a nurse whom no way leads to.
	const auto before = (*walk)->game().save();
	const std::uint64_t steps = (*walk)->tally().steps;
	PT_CHECK((*walk)->canTrain().has_value());
	const auto &at = (*walk)->game().state();
	constexpr std::int32_t kOffTheMap = 500;
	(*walk)->setNurse({at.zone, at.x + kOffTheMap, at.z, sim::Facing::Up});
	(*walk)->setGrass({at.zone, at.x, at.z, sim::Facing::Up});
	PT_CHECK(!(*walk)->canTrain().has_value());
	PT_CHECK((*walk)->game().save() == before && (*walk)->tally().steps == steps);
}

}  // namespace

int main() {
	reads();
	refuses();
	if (const char *rom = std::getenv("PT_ROM")) {
		playsFirstStretch(rom);
	}
	return test::failures == 0 ? 0 : 1;
}
