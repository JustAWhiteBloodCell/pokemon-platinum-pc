// The map block's kinds in play (docs/design/map-blocks.md).

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <map>
#include <queue>

#include "apps/play.h"
#include "sim/map_block.h"
#include "play.h"
#include "rom_fixture.h"

namespace pt::play_test {

// Kind 2's dark rooms (tools/harness/map_block_dark.py): in Hearthome Gym zone 89 the trainer of event 0 stands at (12,
// 7) facing left. Below it at (12, 8), facing up, the player is seen by the dark rooms' sight, though the trainer
// looks away; facing down, no one is seen.
void darkRooms(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kRoom = 89;
	for (const sim::Facing facing : {sim::Facing::Up, sim::Facing::Down}) {
		apps::PlayOptions options = base;
		options.zone = kRoom;
		options.at = std::array<std::int32_t, 2>{12, 8};
		options.facing = facing;
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game) {
			std::printf("play_test: zone 89: %s\n", game.error().message.c_str());
			return;
		}
		apps::Game &g = **game;
		int seen = -1;
		for (int k = 0; k < 30 && seen < 0; ++k) {
			auto stepped = g.step({});
			PT_CHECK(stepped.has_value());
			if (!stepped) {
				std::printf("play_test: zone 89: %s\n", stepped.error().message.c_str());
				return;
			}
			if (g.scripts().sightings[0]) {
				seen = k;
			}
		}
		const auto s = g.scripts().sightings[0].value_or(script::ScriptState::Sighting{});
		std::printf("play_test: zone 89 facing %d: block %d, seen at %d, distance %d, way %d\n",
					static_cast<int>(facing), g.scripts().hearthomeBlock, seen, s.distance, s.direction);
		PT_CHECK(g.scripts().hearthomeBlock);
		PT_CHECK(facing == sim::Facing::Up ? seen >= 0 && s.distance == 1 &&
												 s.direction == static_cast<std::uint8_t>(sim::Facing::Down)
										   : seen < 0);
	}
}

// Kind 3's walls and lifts in play (tools/harness/map_block_canalave.py): in Canalave Gym zone 35, from (11, 14)
// facing up, a step up onto lift 1 at (11, 13) is taken (the map's collision would refuse it) and rides it up to 10
// tiles; there a step left onto (10, 13) is taken, floor 1's grid freeing it, and the next, onto (9, 13), refused.
void canalaveLift(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kGym = 35;
	constexpr std::int32_t kTenTiles = 10 * sim::FieldWorld::kTileUnits;
	apps::PlayOptions options = base;
	options.zone = kGym;
	options.at = std::array<std::int32_t, 2>{11, 14};
	options.facing = sim::Facing::Up;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: zone 35: %s\n", game.error().message.c_str());
		return;
	}
	apps::Game &g = **game;
	const auto hold = [&](sim::FieldInput pad, int frames) {
		for (int k = 0; k < frames; ++k) {
			if (auto stepped = g.step(pad); !stepped) {
				std::printf("play_test: zone 35: %s\n", stepped.error().message.c_str());
				PT_CHECK(false);
				return;
			}
		}
	};
	hold({}, 10);
	PT_CHECK(g.scripts().mapBlockBits.has_value());
	hold(sim::FieldInput{0, -1, false, false}, 4);
	hold({}, 80);
	const sim::FieldState &s = g.state();
	std::printf("play_test: zone 35: at (%d, %d), height %d, riding %d\n", s.x, s.z, s.y / sim::FieldWorld::kTileUnits,
				s.liftRide.has_value());
	PT_CHECK(s.x == 11 && s.z == 13 && s.y == kTenTiles && !s.liftRide);
	hold(sim::FieldInput{-1, 0, false, false}, 40);
	std::printf("play_test: zone 35: left to (%d, %d), height %d\n", g.state().x, g.state().z,
				g.state().y / sim::FieldWorld::kTileUnits);
	PT_CHECK(g.state().x == 10 && g.state().z == 13 && g.state().y == kTenTiles);
}

// Kind 4's push (tools/harness/map_block_bags.py): in Veilstone Gym zone 133 the bag at (16, 10) slides right 2 tiles
// to the wall at 19 when the player at (15, 10), facing it, holds the pad right. It is on (18, 10) 93 frames after the
// push's first frame, and the player is held 104 frames more.
void bagPush(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kGym = 133;
	constexpr int kSwingLeft = 104;  // the frames the bag swings on after a slide of 2 tiles
	apps::PlayOptions options = base;
	options.zone = kGym;
	options.at = std::array<std::int32_t, 2>{15, 10};
	options.facing = sim::Facing::Right;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: zone 133: %s\n", game.error().message.c_str());
		return;
	}
	apps::Game &g = **game;
	for (int k = 0; k < 10; ++k) {
		PT_CHECK(g.step({}).has_value());
	}
	const auto bagAt = [&](std::int32_t x) {
		return std::ranges::any_of(g.state().people, [&](const sim::Person &p) {
			return p.id == sim::map_block::kBagId && p.x == x && p.z == 10;
		});
	};
	PT_CHECK(g.scripts().veilstoneBlock && bagAt(16) && !g.state().bagSlide);
	// A at a bag starts nothing.
	PT_CHECK(g.step({}, true).has_value() && g.step({}).has_value());
	PT_CHECK(g.scripts().contexts.empty() && !g.state().talking && !g.box().shown);
	int on = -1, freed = -1;
	for (int k = 0; k < 300 && freed < 0; ++k) {
		auto stepped = g.step(sim::FieldInput{1, 0, false, false}, k % 2 == 0);  // A pressed on and on
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::printf("play_test: zone 133: %s\n", stepped.error().message.c_str());
			return;
		}
		if (on < 0 && bagAt(18)) {
			on = k;
		}
		if (on >= 0 && !g.state().bagSlide && freed < 0) {
			freed = k;
		}
	}
	std::printf("play_test: zone 133: bag on (18, 10) at %d, player free at %d, at (%d, %d)\n", on, freed,
				g.state().x, g.state().z);
	// The stack at (19, 10), past the bag's last tile, is broken.
	PT_CHECK(std::ranges::none_of(g.state().people, [](const sim::Person &p) { return p.x == 19 && p.z == 10; }));
	PT_CHECK(on == sim::map_block::slideEnds(2) && freed == on + kSwingLeft && g.state().x == 15);
}

// The Veilstone Gym from its door to its leader, by twelve pushes, eight of which break a stack in the way: with
// left standing no push opens a way (docs/re/map-blocks.md, The way to the leader). The trainers are beaten.
void bagWay(const rom::Image &image, const apps::PlayOptions &base) {
	using enum sim::Facing;
	struct Push {
		std::int32_t x, z;  // the bag's tile
		sim::Facing way;
		std::int32_t tiles;
		bool breaks;
	};
	constexpr Push kPushes[] = {{15, 26, Right, 4, true}, {3, 10, Down, 4, false}, {3, 14, Right, 4, true},
								{8, 20, Up, 3, false}, {8, 17, Left, 5, false}, {3, 17, Down, 3, true},
								{4, 22, Up, 10, false}, {4, 12, Right, 3, true}, {20, 17, Up, 5, true},
								{16, 10, Left, 3, true}, {13, 10, Left, 4, true}, {8, 7, Right, 3, true}};
	constexpr std::uint16_t kGym = 133;
	constexpr std::uint16_t kTrainers = 928;
	constexpr int kLongest = 1000;
	using Tile = std::pair<std::int32_t, std::int32_t>;
	auto source = sim::romFieldSource(image);
	PT_CHECK(source.has_value());
	if (!source) {
		return;
	}
	sim::FieldWorld world(std::move(*source));
	apps::PlayOptions options = base;
	options.zone = kGym;
	options.at = std::array<std::int32_t, 2>{12, 29};
	options.facing = Up;
	for (std::uint16_t trainer = 0; trainer < kTrainers; ++trainer) {
		PT_CHECK(script::setFlag(options.scripts, static_cast<std::uint16_t>(sim::kFirstBeatenFlag + trainer), true));
	}
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	apps::Game &g = **game;
	const auto pad = [](sim::Facing way) {
		return sim::FieldInput{static_cast<std::int8_t>(way == Right ? 1 : way == Left ? -1 : 0),
							   static_cast<std::int8_t>(way == Down ? 1 : way == Up ? -1 : 0), false, false};
	};
	const auto stands = [&](Tile t) {
		return std::ranges::any_of(g.state().people, [&](const sim::Person &p) { return p.x == t.first && p.z == t.second; });
	};
	// Walks to `to` by the shortest way over open tiles; false when there is none.
	const auto walk = [&](Tile to) {
		std::map<Tile, sim::Facing> towards;  // each tile's step on the way to `to`
		std::queue<Tile> open;
		open.push(to);
		towards[to] = Down;
		while (!open.empty()) {
			const Tile at = open.front();
			open.pop();
			for (const sim::Facing way : {Up, Down, Left, Right}) {
				const sim::FieldInput step = pad(way);
				const Tile from{at.first - step.dx, at.second - step.dz};
				const auto permission = world.permission(kGym, from.first, from.second);
				constexpr std::int64_t kBlocked = 0x8000;
				if (permission && *permission != sim::FieldWorld::none && (*permission & kBlocked) == 0 && !stands(from) &&
					towards.emplace(from, way).second) {
					open.push(from);
				}
			}
		}
		for (int k = 0; k < kLongest; ++k) {
			const Tile at{g.state().x, g.state().z};
			if (at == to && g.state().motion == sim::Motion::Stand) {
				return true;
			}
			if (!towards.contains(at) || !g.step(at == to ? sim::FieldInput{} : pad(towards[at]))) {
				return false;
			}
		}
		return false;
	};
	constexpr Tile kBelowLeader{12, 5};
	PT_CHECK(!walk(kBelowLeader));
	for (const Push &push : kPushes) {
		const sim::FieldInput way = pad(push.way);
		const Tile end{push.x + way.dx * push.tiles, push.z + way.dz * push.tiles};
		const Tile past{end.first + way.dx, end.second + way.dz};
		PT_CHECK(stands({push.x, push.z}) && stands(past) == push.breaks);
		const bool walked = walk({push.x - way.dx, push.z - way.dz});
		PT_CHECK(walked);
		if (!walked) {
			std::printf("play_test: zone 133: no way to the bag at (%d, %d)\n", push.x, push.z);
			return;
		}
		int frame = 0;
		for (; frame < kLongest && !g.state().bagSlide; ++frame) {
			PT_CHECK(g.step(way).has_value());
		}
		for (; frame < kLongest && g.state().bagSlide; ++frame) {
			PT_CHECK(g.step({}).has_value());
		}
		PT_CHECK(stands(end) && !stands(past));
	}
	PT_CHECK(walk(kBelowLeader));
}

namespace {
std::size_t bagsIn(const apps::Game &g) {
	return static_cast<std::size_t>(std::ranges::count(g.state().people, sim::map_block::kBagId, &sim::Person::id));
}

// Holds the pad `way`, A pressed now and then and each battle's first move picked, until the player stands in another
// zone; false when that takes too long.
bool leaves(apps::Game &g, sim::FieldInput way) {
	constexpr int kFrames = 20000, kPressEvery = 10, kSettled = 200;
	const std::uint16_t from = g.state().zone;
	int after = 0;
	bool fought = false;
	for (int frame = 0; frame < kFrames && after < kSettled; ++frame) {
		if (g.battle()) {
			fought = true;
			if (auto turn = g.choose({}); !turn) {
				std::printf("play_test: zone %u: %s\n", from, turn.error().message.c_str());
				return false;
			}
			continue;
		}
		const bool out = g.state().zone != from;
		after += out ? 1 : 0;
		if (auto stepped = g.step(out ? sim::FieldInput{} : way, frame % kPressEvery == 0); !stepped) {
			std::printf("play_test: zone %u: %s\n", from, stepped.error().message.c_str());
			return false;
		}
	}
	if (after != kSettled) {
		std::printf("play_test: still in zone %u at (%d, %d), fought %d, %s\n", from, g.state().x, g.state().z, fought,
					g.scriptError().c_str());
	}
	return after == kSettled;
}
}  // namespace

// The Veilstone Gym's bags stay in the gym: none is in the next zone, by the door or after a lost battle, and a state an
// older build kept, with the bags carried into the Pokémon Center, loses them in its first frame.
void bagsStay(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kGym = 133, kCity = 132, kCenter = 134;
	constexpr std::uint16_t kDoorFree = 401;  // no one stands before the gym's door
	constexpr std::size_t kBags = 20;
	const auto begin = [&](std::uint16_t zone, std::array<std::int32_t, 2> at, sim::Facing facing, bool weak) {
		apps::PlayOptions options = base;
		options.zone = zone;
		options.at = at;
		options.facing = facing;
		PT_CHECK(script::setFlag(options.scripts, kDoorFree, true));
		if (weak) {
			sim::battle::Battler member;
			member.species = 387;
			member.level = 1;
			member.hp = member.maxHp = 1;
			member.attack = member.defence = member.speed = member.spAttack = member.spDefence = 1;
			member.moves = {33, 0, 0, 0};
			member.pp = {35, 0, 0, 0};
			options.party = {member};
		}
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value() && (*game)->step({}).has_value());
		return game ? std::move(*game) : nullptr;
	};
	const auto gym = begin(kGym, {12, 29}, sim::Facing::Down, false);
	const auto lost = begin(kGym, {11, 14}, sim::Facing::Up, true);  // A talks to the trainer at (11, 13)
	const auto center = begin(kCenter, {8, 6}, sim::Facing::Up, false);
	if (!gym || !lost || !center) {
		return;
	}
	PT_CHECK(bagsIn(*gym) == kBags && bagsIn(*lost) == kBags && bagsIn(*center) == 0);
	const std::vector<std::uint8_t> inGym = gym->save();
	constexpr sim::FieldInput kDown{0, 1, false, false}, kUp{0, -1, false, false};
	PT_CHECK(leaves(*gym, kDown) && gym->state().zone == kCity);
	PT_CHECK(bagsIn(*gym) == 0 && !gym->scripts().veilstoneBlock);
	PT_CHECK(leaves(*gym, kUp) && gym->state().zone == kGym && bagsIn(*gym) == kBags);
	PT_CHECK(leaves(*lost, {}) && lost->state().zone != kGym);
	PT_CHECK(bagsIn(*lost) == 0 && !lost->scripts().veilstoneBlock);
	std::printf("play_test: zone 133: out to zone %u and in again, %zu bags; lost, awake in zone %u\n", kCity,
				bagsIn(*gym), lost->state().zone);

	// The center's state with the gym's bags among its people and the gym's block: the field's bytes after their length,
	// then the scripts' after theirs (Game::save).
	sim::FieldState field = center->state();
	const sim::FieldState there = [&] {
		PT_CHECK(gym->load(inGym).has_value());
		return gym->state();
	}();
	std::ranges::copy_if(there.people, std::back_inserter(field.people),
						 [](const sim::Person &p) { return p.id == sim::map_block::kBagId; });
	script::ScriptState scripts = center->scripts();
	scripts.veilstoneBlock = true;
	const std::vector<std::uint8_t> whole = center->save();
	const std::size_t rest = sim::save(center->state()).size() + script::save(center->scripts()).size() + 8;
	std::vector<std::uint8_t> old;
	for (const auto &part : {sim::save(field), script::save(scripts)}) {
		for (int byte = 0; byte < 4; ++byte) {
			old.push_back(static_cast<std::uint8_t>(part.size() >> 8 * byte));
		}
		old.insert(old.end(), part.begin(), part.end());
	}
	old.insert(old.end(), whole.begin() + static_cast<std::ptrdiff_t>(rest), whole.end());
	PT_CHECK(center->load(old).has_value() && bagsIn(*center) == kBags);
	PT_CHECK(center->step({}).has_value() && bagsIn(*center) == 0);
	PT_CHECK(leaves(*center, kDown) && center->state().zone == kCity && !center->scripts().veilstoneBlock);
}

}  // namespace pt::play_test
