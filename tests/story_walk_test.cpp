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
#include "sim/bag.h"
#include "sim/map_block.h"
#include "script/state.h"
#include "script/state_requests.h"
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
	PT_CHECK(goals->back().orders[0].when == apps::StoryWhen::Always);
	const auto back = apps::readStoryGoals("stretch\ngoal\n\tagain to 7\n\tto 8");
	PT_CHECK(back && back->front().orders[0].when == apps::StoryWhen::Again && back->front().orders[1].when == apps::StoryWhen::Always);
	const auto out = apps::readStoryGoals("stretch\ngoal\n\tfirst to 7\n\tonward");
	PT_CHECK(out && out->front().orders[0].when == apps::StoryWhen::First && out->front().orders[1].when == apps::StoryWhen::Always);
	PT_CHECK(!apps::readStoryGoals("stretch\ngoal\n\tfirst"));
	PT_CHECK(!apps::readStoryGoals("stretch\ngoal\n\tagain"));
	PT_CHECK(!apps::readStoryGoals("stretch\ngoal\n\tagain again to 7"));
}

// A battle lost before any Pokémon Center wakes the player at home, wherever it was, with no script left to hang.
void wakesAtHome(const rom::Image &image) {
	constexpr std::uint16_t kRoute201 = 342, kHome = 414;
	constexpr int kFrames = 5000, kPressEvery = 10;
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = kRoute201;
	options.at = std::array<std::int32_t, 2>{115, 854};
	const auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	apps::Game &g = **game;
	const auto wild = g.wild();
	PT_CHECK(g.wakeAsAfterLoss().has_value() && g.state().zone == kHome && !g.scripts().contexts.empty());
	PT_CHECK(g.wild() == wild);
	for (int k = 0; k < kFrames && !g.scripts().contexts.empty(); ++k) {
		PT_CHECK(g.step({}, k % kPressEvery == 0).has_value());
	}
	PT_CHECK(g.scripts().contexts.empty() && g.state().zone == kHome && g.scriptError().empty());
}

// Far above a wild foe the move with the most PP that it does not resist, else the strongest; never one that cannot touch it.
void picksMoves(const apps::StoryWalk &walk) {
	constexpr std::uint16_t kCut = 15, kRockSmash = 249, kEarthquake = 89, kLeafStorm = 437;
	constexpr std::size_t kCutSlot = 0, kRockSmashSlot = 1, kEarthquakeSlot = 2, kLeafStormSlot = 3;
	constexpr std::uint8_t kHigh = 60, kNear = 45, kLow = 25;
	const auto &species = walk.game().battleData().species;
	constexpr std::uint16_t kTorterra = 389, kDrifblim = 426, kLickitung = 108, kSteelix = 208;
	sim::battle::Battler user, foe;
	user.species = kTorterra;
	user.types = species.at(kTorterra).types;
	user.level = kHigh;
	user.attack = user.spAttack = 100;
	user.moves = {kCut, kRockSmash, kEarthquake, kLeafStorm};
	user.pp = {30, 15, 10, 5};
	const auto best = [&](std::uint16_t against, std::uint8_t level, bool trainers = false) {
		foe.species = against;
		foe.types = species.at(against).types;
		foe.level = level;
		std::size_t slot = 0;
		for (std::size_t k = 1; k < user.moves.size(); ++k) {
			slot = walk.score(user, foe, k, trainers) > walk.score(user, foe, slot, trainers) ? k : slot;
		}
		return slot;
	};
	PT_CHECK(best(kLickitung, kLow) == kCutSlot && best(kLickitung, kNear) == kLeafStormSlot);
	foe.hp = foe.maxHp = 90;
	PT_CHECK(best(kLickitung, kLow, true) == kEarthquakeSlot);  // a trainer's: one turn, as Leaf Storm, with more PP
	user.moves[kEarthquakeSlot] = kCut;
	PT_CHECK(best(kLickitung, kLow, true) != kLeafStormSlot);  // now the one move for a Ghost, with its last 5 PP
	PT_CHECK(best(kDrifblim, kLow, true) == kLeafStormSlot);
	user.pp[kLeafStormSlot] = 6;
	PT_CHECK(best(kLickitung, kLow, true) == kLeafStormSlot);
	user.pp[kLeafStormSlot] = 5;
	user.moves[kEarthquakeSlot] = kEarthquake;
	foe.hp = 20;
	PT_CHECK(best(kLickitung, kLow, true) == kCutSlot);  // one turn with any: the strong moves are kept
	foe.hp = 0;
	PT_CHECK(best(kSteelix, kLow) == kRockSmashSlot);  // it resists Cut
	PT_CHECK(best(kDrifblim, kLow) == kLeafStormSlot && best(kDrifblim, kNear) == kLeafStormSlot);
	PT_CHECK(walk.score(user, foe, kCutSlot, false) == 0);
	PT_CHECK(walk.touches(user, foe));
	user.pp[kLeafStormSlot] = 0;
	constexpr std::uint16_t kHaunter = 93;  // a Ghost that floats: Earthquake would hit its Poison type
	foe.types = species.at(kHaunter).types;
	PT_CHECK(walk.touches(user, foe));
	foe.ability = std::to_underlying(sim::battle::Ability::Levitate);
	PT_CHECK(!walk.touches(user, foe));
	foe.ability = 0;
	foe.types = species.at(kDrifblim).types;
	PT_CHECK(walk.score(user, foe, kLeafStormSlot, false) < 0 && !walk.touches(user, foe));
}

void refuses() {
	for (const std::string_view text :
		 {"", "stretch\n", "goal\n", "to 4\n", "stretch\nto 4\n", "stretch 1\ngoal\n", "stretch\ngoal\n\tto\n",
		  "stretch\ngoal\n\tto 4 5\n", "stretch\ngoal\n\tto -1\n", "stretch\ngoal\n\tto 65536\n",
		  "stretch\ngoal\n\tto 4x\n", "stretch\ngoal\n\tto 99999999999999999999\n", "stretch\ngoal\n\tat 1 2 4\n",
		  "stretch\ngoal\n\tnurse 1 2 3\n", "stretch\ngoal\n\tgate\n", "stretch\ngoal\n\tgo u\n", "stretch\ngoal\n\tgo u 2 l\n", "stretch\ngoal\n\tgo 4 2\n", "stretch\ngoal\n\tgo u 0\n", "stretch\ngoal\n\tway 3\n", "stretch\ngoal\n\tway 3 4 5\n", "stretch\ngoal\n\tway 3 4 5 6 7\n", "stretch\ngoal\n\tpush 3 4 5 6\n", "stretch\ngoal\n\tpush 3 4 5 6 7\n", "stretch\ngoal\n\tbuy 4\n", "stretch\ngoal\n\tcatch 4\n", "stretch\ngoal\n\tfly 3\n", "stretch\ngoal flag\n", "stretch\ngoal luck 3\n"}) {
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
std::unique_ptr<apps::StoryWalk> walkFrom(const rom::Image &image, const apps::Game &game, apps::StoryWalkOptions options = {}) {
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

// Balls bought at Pastoria City's mart, then one of Route 201's Pokémon caught with them.
void buysAndCatches(const rom::Image &image) {
	constexpr std::uint16_t kMart = 121, kRoute201 = 342, kPokeBall = 4, kBalls = 20;
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = kMart;
	options.at = std::array<std::int32_t, 2>{3, 7};
	options.facing = sim::Facing::Up;
	options.money = 50000;
	options.party = {{.species = 387, .level = 6, .defence = 90, .speed = 40, .spDefence = 90, .hp = 90, .maxHp = 90, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}}};
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	auto walk = game ? walkFrom(image, **game) : nullptr;
	if (!walk) {
		return;
	}
	walk->setWish(kPokeBall, kBalls);
	const auto bought = walk->press();
	const auto balls = [&] { return sim::bag::count(walk->game().wild().bag, walk->game().itemPockets(), kPokeBall).value_or(0); };
	PT_CHECK(bought.has_value() && *bought == apps::WalkEnd::Done && balls() == kBalls);
	PT_CHECK(walk->game().wild().money < options.money && walk->passedOver().empty());
	if (!bought) {
		std::fprintf(stderr, "story_walk_test: %s\n", bought.error().message.c_str());
	}

	options.zone = kRoute201;
	options.at = std::array<std::int32_t, 2>{116, 854};
	options.bag = walk->game().wild().bag;
	game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	walk = game ? walkFrom(image, **game) : nullptr;
	if (!walk) {
		return;
	}
	walk->setGrass({kRoute201, 116, 854, sim::Facing::Right});
	const auto caught = walk->catchOne(kPokeBall, {396, 399, 401});
	PT_CHECK(caught.has_value() && *caught == apps::WalkEnd::Done && walk->game().wild().party.size() == 2 && balls() < kBalls);
	if (!caught) {
		std::fprintf(stderr, "story_walk_test: %s\n", caught.error().message.c_str());
	}
}

// Medicine goes to the leader until it is whole, and no further.
void mends(const rom::Image &image) {
	constexpr std::uint16_t kPotion = 17, kHeld = 5, kHp = 30, kMaxHp = 65;  // 20 HP each
	constexpr std::uint16_t kUsed = 2;
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = 342;  // Route 201
	options.at = std::array<std::int32_t, 2>{116, 854};
	options.party = {{.species = 387, .level = 20, .hp = kHp, .maxHp = kMaxHp, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}}};
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value() && sim::bag::add(options.bag, (*game)->itemPockets(), kPotion, kHeld).has_value());
	game = apps::Game::create(image, options);
	const auto walk = game ? walkFrom(image, **game) : nullptr;
	if (!walk) {
		return;
	}
	const auto held = [&] { return sim::bag::count(walk->game().wild().bag, walk->game().itemPockets(), kPotion).value_or(0); };
	PT_CHECK(walk->mend().has_value() && held() == kHeld);  // told of no medicine yet
	walk->setMedicine(kPotion);
	PT_CHECK(walk->mend().has_value() && held() == kHeld - kUsed && walk->game().wild().party.front().hp == kMaxHp);
	PT_CHECK(walk->mend().has_value() && held() == kHeld - kUsed);
}

// Route 213 has two parts, and the hotel's hall opens on the south one only. From the north part the walk gives the hall
// up, and does not go over the border to Valor Lakefront and back until its searches end.
void givesAnEdgeUp(const rom::Image &image) {
	constexpr std::uint16_t kRoute213 = 373, kLakefront = 336, kHall = 374;
	constexpr int kSearches = 60;
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = kRoute213;
	options.at = std::array<std::int32_t, 2>{690, 801};
	options.party = {{.species = 387, .level = 90, .hp = 300, .maxHp = 300, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}}};
	const auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	apps::StoryWalkOptions few;
	few.searches = kSearches;
	const auto walk = game ? walkFrom(image, **game, few) : nullptr;
	if (!walk) {
		return;
	}
	walk->setWay(kRoute213, kHall);
	walk->setWay(kRoute213, kLakefront);
	walk->setWay(kLakefront, kRoute213);
	const auto went = walk->toZone(kHall);
	PT_CHECK(!went && went.error().message.starts_with("no way to zone"));
	if (!went) {
		std::fprintf(stderr, "story_walk_test: %s\n", went.error().message.c_str());
	}
}

// A member whom poison brings to its last HP stops a step with a message. The search sees past it, as the walk goes on.
void seesPastPoison(const rom::Image &image) {
	constexpr std::uint16_t kRoute201 = 342, kSandgem = 418;
	constexpr std::uint32_t kPoisoned = 8;
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = kRoute201;
	options.at = std::array<std::int32_t, 2>{116, 854};
	options.party = {{.species = 387, .level = 90, .hp = 300, .maxHp = 300, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}}};
	options.party.push_back(options.party.front());
	options.party[1].hp = 2;
	options.party[1].status = kPoisoned;
	const auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	int asScene = 0;
	apps::StoryWalkOptions heard;
	heard.say = [&](const std::string &line) { asScene += line.contains("into script 2003") ? 1 : 0; };
	const auto walk = game ? walkFrom(image, **game, heard) : nullptr;
	if (!walk) {
		return;
	}
	walk->setWay(kRoute201, kSandgem);
	PT_CHECK(walk->toZone(kSandgem) == apps::WalkEnd::Done && walk->game().state().zone == kSandgem);
	PT_CHECK(asScene == 0 && walk->game().wild().party[1].status == 0);
}

// The fainted are revived while the bag has one to use, and no other.
void revives(const rom::Image &image) {
	constexpr std::uint16_t kRevive = 28, kHeld = 1, kMaxHp = 65;
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = 342;  // Route 201
	options.at = std::array<std::int32_t, 2>{116, 854};
	const sim::battle::Battler fainted{.species = 387, .level = 20, .hp = 0, .maxHp = kMaxHp, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}};
	options.party = {fainted, fainted, fainted};
	options.party[0].hp = 1;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value() && sim::bag::add(options.bag, (*game)->itemPockets(), kRevive, kHeld).has_value());
	game = apps::Game::create(image, options);
	const auto walk = game ? walkFrom(image, **game) : nullptr;
	PT_CHECK(walk && walk->revive(kRevive) == apps::WalkEnd::Done);
	if (walk) {
		const auto &party = walk->game().wild().party;
		PT_CHECK(party[0].hp == 1 && party[1].hp == kMaxHp / 2 && party[2].hp == 0);
	}
}

// Weak, the walk asks for the nurse, but not where the list says that no way leads to one.
void goesOnWeak(const rom::Image &image) {
	constexpr std::uint16_t kHp = 10, kMaxHp = 65;
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = 342;  // Route 201
	options.at = std::array<std::int32_t, 2>{116, 854};
	options.party = {{.species = 387, .level = 20, .hp = kHp, .maxHp = kMaxHp, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}}};
	const auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	const auto walk = game ? walkFrom(image, **game) : nullptr;
	if (!walk) {
		return;
	}
	walk->setNurse({options.zone, 116, 854, sim::Facing::Up});
	PT_CHECK(walk->wait(1) == apps::WalkEnd::Weak);
	walk->setOnward(true);
	PT_CHECK(walk->wait(1) == apps::WalkEnd::Done);
	walk->setOnward(false);
	PT_CHECK(walk->wait(1) == apps::WalkEnd::Weak);
}

// Between a tree to the north and the way round to the south, both on the way to Hearthome City's gate, the walk cuts the
// tree first. One search shows it; the walk need not reach the gate.
void cutsBeforeItGoesRound(const rom::Image &image) {
	constexpr std::uint16_t kRoute212 = 367, kSouthPart = 371, kGate = 111, kCut = 15, kForestBadge = 1;
	constexpr std::uint16_t kFirstTrainer = 81, kLastTrainer = 101;
	constexpr std::size_t kPlaces = 500;
	constexpr std::uint16_t kTreeScript = 10000;
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = kRoute212;
	options.at = std::array<std::int32_t, 2>{462, 811};
	options.badges = 1u << kForestBadge;
	options.party = {{.species = 387, .level = 50, .hp = 150, .maxHp = 150, .moves = {kCut, 0, 0, 0}, .pp = {30, 0, 0, 0}}};
	for (std::uint16_t trainer = kFirstTrainer; trainer <= kLastTrainer; ++trainer) {
		PT_CHECK(script::setFlag(options.scripts, static_cast<std::uint16_t>(sim::kFirstBeatenFlag + trainer), true).has_value());
	}
	const auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	std::vector<std::string> lines;
	const auto walk = game ? walkFrom(image, **game, {.places = kPlaces, .searches = 1, .say = [&](const std::string &line) { lines.push_back(line); }}) : nullptr;
	if (!walk) {
		return;
	}
	walk->setWay(kRoute212, kGate);
	walk->setWay(kRoute212, kSouthPart);
	walk->setWay(kSouthPart, kGate);
	PT_CHECK(!walk->toZone(kGate).has_value());  // stopped by its cap
	// The tree's own script speaks.
	const std::string tree = std::format("of script {}, zone {} ", kTreeScript, kRoute212);
	PT_CHECK(std::ranges::any_of(lines, [&](const std::string &line) { return line.contains(tree); }));
}

// Up a lift of the Canalave Gym and down again: from the lift's own tile the way is a step off it and back on.
void ridesBackDown(const rom::Image &image) {
	constexpr std::uint16_t kGym = 35;
	constexpr std::array<std::int32_t, 2> kFoot{11, 14}, kLift{11, 13}, kBelow{11, 15};  // kBelow is a wall on the floor above
	constexpr int kArrive = 10;  // frames for the zone's script to set the lifts
	constexpr std::int32_t kUp = 10;  // tiles
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = kGym;
	options.at = kFoot;
	const auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	for (int k = 0; game && k < kArrive; ++k) {
		PT_CHECK((*game)->step({}).has_value());
	}
	const auto walk = game ? walkFrom(image, **game) : nullptr;
	if (!walk) {
		return;
	}
	const auto up = walk->toTile(kLift[0], kLift[1]);
	PT_CHECK(up.has_value() && walk->game().state().y == kUp * sim::FieldWorld::kTileUnits);
	const auto down = walk->toTile(kBelow[0], kBelow[1]);
	PT_CHECK(down.has_value() && *down == apps::WalkEnd::Done && walk->game().state().y == 0);
	if (!down) {
		std::fprintf(stderr, "story_walk_test: %s\n", down.error().message.c_str());
	}
}

// Through the hall of Mt. Coronet whose boulders close both ways, and back when they stand in their places again.
void pushesBothWays(const rom::Image &image) {
	constexpr std::uint16_t kHall = 218, kNorth = 219, kSouth = 365, kStrength = 70, kRockSmash = 249, kGruntsGone = 666;
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = kHall;
	options.at = std::array<std::int32_t, 2>{3, 41};
	options.badges = 0xFF;
	sim::battle::Battler lead;
	lead.species = 389;
	lead.level = 90;
	lead.attack = lead.defence = lead.spAttack = lead.spDefence = lead.speed = 200;
	lead.hp = lead.maxHp = 300;
	lead.moves = {kStrength, kRockSmash, 0, 0};
	lead.pp = {15, 15, 0, 0};
	options.party = {lead};
	PT_CHECK(script::setFlag(options.scripts, kGruntsGone, true).has_value());
	const auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	const auto walk = game ? walkFrom(image, **game) : nullptr;
	if (!walk) {
		return;
	}
	PT_CHECK(!walk->toZone(kNorth).has_value());  // a search alone finds no push
	using enum sim::Facing;
	for (const apps::WalkSpot &spot : {apps::WalkSpot{kHall, 17, 39, Right}, {kHall, 18, 39, Right}, {kHall, 29, 31, Up},
									   {kHall, 29, 30, Up}, {kHall, 29, 29, Up}}) {
		walk->setPush(spot, kNorth);
	}
	for (const apps::WalkSpot &spot : {apps::WalkSpot{kHall, 29, 29, Down}, {kHall, 19, 39, Left}, {kHall, 18, 39, Left},
									   {kHall, 17, 39, Left}, {kHall, 16, 39, Left}, {kHall, 15, 39, Left}}) {
		walk->setPush(spot, kSouth);
	}
	for (const std::uint16_t zone : {kNorth, kSouth}) {
		const auto there = walk->toZone(zone);
		PT_CHECK(there.has_value() && *there == apps::WalkEnd::Done && walk->game().state().zone == zone);
		if (!there) {
			std::fprintf(stderr, "story_walk_test: to zone %u: %s\n", zone, there.error().message.c_str());
		}
	}
}

// The Spear Pillar scene reads the keys every second frame: its pages are turned whichever frame the presses fall on.
void turnsTheScenesPages(const rom::Image &image) {
	constexpr std::uint16_t kSpearPillar = 220;
	for (const std::uint32_t late : {0u, 1u}) {
		apps::PlayOptions options;
		options.rules = PT_SOURCE_DIR "/scripts/field";
		options.zone = kSpearPillar;
		options.scripts.screen = script::Screen::Legend;
		const auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		const auto walk = game ? walkFrom(image, **game) : nullptr;
		if (!walk) {
			return;
		}
		const auto over = walk->wait(late);
		PT_CHECK(over.has_value() && *over == apps::WalkEnd::Done && !walk->game().scripts().screen);
	}
}

// Steps by their way and number: each a tile on, whichever way the player looked.
void goes(const rom::Image &image) {
	constexpr std::uint16_t kRoute201 = 342, kCut = 15;
	constexpr std::int32_t kX = 116, kZ = 854;
	sim::battle::Battler lead;
	lead.species = 389;
	lead.level = sim::battle::kTopLevel;
	lead.hp = lead.maxHp = 300;
	lead.attack = lead.defence = lead.spAttack = lead.spDefence = lead.speed = 200;
	lead.moves = {kCut, 0, 0, 0};
	lead.pp = {30, 0, 0, 0};
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = kRoute201;
	options.at = std::array<std::int32_t, 2>{kX, kZ};
	options.party = {lead};
	const auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	const auto walk = game ? walkFrom(image, **game) : nullptr;
	if (walk) {
		const auto right = walk->go(sim::Facing::Right, 1);
		PT_CHECK(right && *right == apps::WalkEnd::Done && walk->game().state().x == kX + 1);
		const auto left = walk->go(sim::Facing::Left, 1);
		PT_CHECK(left && *left == apps::WalkEnd::Done && walk->game().state().x == kX && walk->game().state().z == kZ);
	}
}

// A leader at the top level has nothing to train for, as after a loss two levels below it or less.
void trainsToTheTop(const rom::Image &image) {
	constexpr std::uint16_t kRoute201 = 342, kCut = 15;
	sim::battle::Battler lead;
	lead.species = 389;
	lead.level = sim::battle::kTopLevel;
	lead.hp = lead.maxHp = 300;
	lead.attack = lead.defence = lead.spAttack = lead.spDefence = lead.speed = 200;
	lead.moves = {kCut, 0, 0, 0};
	lead.pp = {30, 0, 0, 0};
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = kRoute201;
	options.at = std::array<std::int32_t, 2>{116, 854};
	options.party = {lead};
	const auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::fprintf(stderr, "story_walk_test: %s\n", game.error().message.c_str());
	}
	const auto walk = game ? walkFrom(image, **game) : nullptr;
	if (walk) {
		const auto trained = walk->train(sim::battle::kTopLevel + 1);
		PT_CHECK(trained.has_value() && *trained == apps::WalkEnd::Done && walk->tally().battles == 0);
	}
}

// Beside a companion the grass gives two wild Pokémon, and a weak party runs from them, faster than both.
void runsFromTwo(const rom::Image &image) {
	constexpr std::uint16_t kRoute201 = 342, kPartnerVariable = 0x403F, kPartner = 7;
	constexpr int kMostSteps = 200;
	sim::battle::Battler lead;
	lead.species = 387;
	lead.level = 6;
	lead.attack = lead.defence = lead.spAttack = lead.spDefence = 13;
	lead.speed = 40;
	lead.maxHp = 23;
	lead.hp = 5;
	lead.moves = {33, 110, 0, 0};
	lead.pp = {35, 40, 0, 0};
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = kRoute201;
	options.at = std::array<std::int32_t, 2>{116, 854};
	options.party = {lead};
	PT_CHECK(script::setFlag(options.scripts, script::kCompanionFlag, true).has_value() &&
			 script::setVariable(options.scripts, kPartnerVariable, kPartner).has_value());
	const auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	const auto walk = game ? walkFrom(image, **game) : nullptr;
	if (!walk) {
		return;
	}
	for (int k = 0; k < kMostSteps && walk->tally().battles == 0; ++k) {
		PT_CHECK(walk->step(k % 2 == 0 ? sim::Facing::Right : sim::Facing::Left).has_value());
	}
	const apps::WalkTally &tally = walk->tally();
	PT_CHECK(tally.battles == 1 && tally.doubles == 1 && tally.ran == 1 && tally.lost == 0);
	PT_CHECK(walk->game().wild().last == sim::wild::Outcome::Ran && walk->passedOver().empty());
}

// A weak party that a wild Pokémon holds cannot run, and fights on instead of asking for ever.
void fightsWhereItCannotRun(const rom::Image &image) {
	constexpr std::uint16_t kRoute201 = 342;
	constexpr int kMostFrames = 6000, kThere = 32;  // frames one way before it turns
	sim::battle::Battler lead;
	lead.species = 387;
	lead.level = 6;
	lead.attack = lead.defence = lead.spAttack = lead.spDefence = 13;
	lead.speed = 40;
	lead.maxHp = 23;
	lead.hp = 5;
	lead.moves = {33, 110, 0, 0};
	lead.pp = {35, 40, 0, 0};
	apps::PlayOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.zone = kRoute201;
	options.at = std::array<std::int32_t, 2>{116, 854};
	options.party = {lead};
	const auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	for (int k = 0; k < kMostFrames && !(*game)->battle(); ++k) {
		PT_CHECK((*game)->step({.dx = static_cast<std::int8_t>(k / kThere % 2 == 0 ? 1 : -1)}, false, false).has_value());
	}
	PT_CHECK((*game)->battle().has_value());
	if (!(*game)->battle()) {
		return;
	}
	// The same state, the lead under Mean Look.
	sim::wild::State held = (*game)->wild();
	const auto before = sim::wild::save(held);
	held.battle->battlers[0].condition |= sim::battle::kHeld;
	const auto after = sim::wild::save(held);
	auto bytes = (*game)->save();
	const auto at = std::ranges::search(bytes, before);
	PT_CHECK(!at.empty() && before.size() == after.size());
	if (at.empty() || before.size() != after.size()) {
		return;
	}
	std::ranges::copy(after, at.begin());
	PT_CHECK((*game)->load(bytes).has_value());
	const auto walk = walkFrom(image, **game);
	if (!walk) {
		return;
	}
	PT_CHECK(walk->step(sim::Facing::Right).has_value());
	PT_CHECK(!walk->game().battle() && walk->tally().ran == 0 && walk->passedOver().empty());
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

// What a walk keeps as a game save, another goes on from: the place, the party, the bag, the story's flags and variables,
// the generators' states and the run's counts.
void goesOnFromTheSave(const rom::Image &image, const apps::StoryWalk &walk) {
	const auto dir = std::filesystem::temp_directory_path() / ("pt_story_walk_save_" + std::to_string(::getpid()));
	std::filesystem::create_directory(dir);
	PT_CHECK(walk.keep(dir / "goal.state").has_value());
	apps::StoryWalkOptions options;
	options.rules = PT_SOURCE_DIR "/scripts/field";
	options.seed = kSeed;
	options.save = dir / "goal.sav";
	auto on = apps::StoryWalk::create(image, options);
	PT_CHECK(on.has_value());
	std::ofstream(dir / "goal.run") << "field one\n";
	PT_CHECK(!apps::StoryWalk::create(image, options).has_value());
	std::filesystem::remove(dir / "goal.run");  // without it the generators begin at the seed
	const auto fresh = apps::StoryWalk::create(image, options);
	PT_CHECK(fresh.has_value() && (*fresh)->game().generators().twister == sim::Twister(kSeed) &&
			 (*fresh)->tally().steps == 0);
	options.save = dir / "none.sav";
	PT_CHECK(!apps::StoryWalk::create(image, options).has_value());
	if (on) {
		const apps::Game &was = walk.game(), &is = (*on)->game();
		PT_CHECK(is.state().zone == was.state().zone && is.state().x == was.state().x && is.state().z == was.state().z);
		PT_CHECK(is.state().facing == was.state().facing && is.wild().bag == was.wild().bag);
		PT_CHECK(is.scripts().flags == was.scripts().flags && is.scripts().saved == was.scripts().saved);
		PT_CHECK(is.wild().party.size() == 1 && is.wild().respawn == was.wild().respawn);
		if (is.wild().party.size() == was.wild().party.size() && !is.wild().party.empty()) {
			const auto &a = is.wild().party.front(), &b = was.wild().party.front();
			PT_CHECK(a.personality == b.personality && a.level == b.level && a.hp == b.hp && a.experience == b.experience);
			PT_CHECK(a.moves == b.moves && a.pp == b.pp);
		}
		PT_CHECK(is.generators() == was.generators() && (*on)->passedOver() == walk.passedOver());
		const apps::WalkTally &a = (*on)->tally(), &b = walk.tally();
		PT_CHECK(a.steps == b.steps && a.battles == b.battles && a.places == b.places && a.metExpected == b.metExpected);
	} else {
		std::fprintf(stderr, "story_walk_test: from the save: %s\n", on.error().message.c_str());
	}
	std::filesystem::remove_all(dir);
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
	wakesAtHome(*image);
	hatchesOnTheWay(*image);
	runsFromTwo(*image);
	fightsWhereItCannotRun(*image);
	cutsBeforeItGoesRound(*image);
	ridesBackDown(*image);
	pushesBothWays(*image);
	turnsTheScenesPages(*image);
	goes(*image);
	trainsToTheTop(*image);
	buysAndCatches(*image);
	mends(*image);
	goesOnWeak(*image);
	revives(*image);
	seesPastPoison(*image);
	givesAnEdgeUp(*image);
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
	picksMoves(**walk);
	goesOnFromTheSave(*image, **walk);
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
