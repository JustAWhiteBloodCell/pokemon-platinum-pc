// The first playable build's own parts: which character frame shows a state, the player's place, and the fixed tour.
// With PT_ROM: the game starts in a zone of the player's ROM, the tour walks the same way twice, and the player's
// character has its 32 frames, each one textured quad. With PT_WILD_WALK too (tools/harness/battle_walk.py writes it),
// each of the game's recorded walks into Route 201's grass is walked again by the Game with the same pins: the same
// steps, the same step counter, the same step starts the battle, with the same battlers, and the first turn ends the
// same.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <numbers>
#include <optional>
#include <sstream>
#include <set>
#include <string>
#include <vector>

#include "apps/field_menu.h"
#include "apps/play.h"
#include "apps/pocket_screen_menu.h"
#include "apps/swirl_screen.h"
#include "assets/zone_people.h"
#include "rom_fixture.h"
#include "sim/eggs.h"

using namespace pt;

namespace {

constexpr int kPrintedFrames = 400;  // a message is out by then at any text speed

sim::FieldState at(sim::Facing facing, sim::Motion motion, std::uint8_t cycle) {
	sim::FieldState s;
	s.facing = facing;
	s.motion = motion;
	s.cycle = cycle;
	return s;
}

// The picture is the field's animation counter / 4 within the facing's group, the run's groups from 16 (play.md).
void frames() {
	using sim::Facing;
	using sim::Motion;
	PT_CHECK(apps::characterFrame(at(Facing::Up, Motion::Stand, 0)) == 0);
	PT_CHECK(apps::characterFrame(at(Facing::Down, Motion::Stand, 0)) == 4);
	PT_CHECK(apps::characterFrame(at(Facing::Left, Motion::Stand, 8)) == 10);
	PT_CHECK(apps::characterFrame(at(Facing::Right, Motion::Stand, 0)) == 12);
	// A walk: standing, then the second picture; standing, then the fourth.
	PT_CHECK(apps::characterFrame(at(Facing::Down, Motion::Walk, 3)) == 4);
	PT_CHECK(apps::characterFrame(at(Facing::Down, Motion::Walk, 4)) == 5);
	PT_CHECK(apps::characterFrame(at(Facing::Down, Motion::Walk, 11)) == 6);
	PT_CHECK(apps::characterFrame(at(Facing::Down, Motion::Walk, 15)) == 7);
	PT_CHECK(apps::characterFrame(at(Facing::Left, Motion::Turn, 4)) == 9);
	PT_CHECK(apps::characterFrame(at(Facing::Left, Motion::Bump, 12)) == 11);
	// Running has its own pictures, 16 on; standing between two run steps shows the walk's standing one.
	PT_CHECK(apps::characterFrame(at(Facing::Right, Motion::Run, 16 + 5)) == 29);
	PT_CHECK(apps::characterFrame(at(Facing::Right, Motion::Run, 16 + 12)) == 31);
	PT_CHECK(apps::characterFrame(at(Facing::Right, Motion::Stand, 16 + 12)) == 14);
}

// The keys the scripts see as newly pressed (58, 59): a direction or B on the frame it is first held, and A with confirm.
void padKeys() {
	namespace pad = script::pad;
	PT_CHECK(apps::padHeld({.dx = 1}) == pad::right && apps::padHeld({.dx = -1, .run = true}) == (pad::left | pad::b));
	PT_CHECK(apps::padHeld({.dz = -1}) == pad::up && apps::padHeld({.dz = 1}) == pad::down && apps::padHeld({}) == 0);
	PT_CHECK(apps::padPressed({.dz = 1}, {}, false) == pad::down);
	PT_CHECK(apps::padPressed({.dz = 1}, {.dz = 1}, false) == 0);  // held, not new
	PT_CHECK(apps::padPressed({.dz = 1, .run = true}, {.dz = 1}, true) == (pad::b | pad::a));
}

// The bag's answers for 123-126 and its changes come from sim::bag over the bag given: 3 Potions (item 17) in Medicine
// (pocket 1).
void bagAnswers() {
	sim::bag::Bag bag{};
	bag[1].push_back({17, 3});
	std::vector<std::uint8_t> pockets(20, 0);
	pockets[17] = 1;
	pockets[19] = 3;
	script::Input input;
	apps::giveBag(input, bag, pockets);
	PT_CHECK(input.itemCount && input.itemRoom && input.itemPocket);
	if (!input.itemCount || !input.itemRoom || !input.itemPocket) {
		return;
	}
	// Items past the table read as item 0.
	const auto potion = input.itemPocket(17), machine = input.itemPocket(19), past = input.itemPocket(500);
	PT_CHECK(potion && *potion == 1 && machine && *machine == 3 && past && *past == pockets[0]);
	const auto potions = input.itemCount(17, {}), none = input.itemCount(18, {});
	PT_CHECK(potions && *potions == std::optional<std::uint16_t>{3} && none && !*none && !input.itemCount(40, {}));
	const auto fits = input.itemRoom(17, 996, {}), over = input.itemRoom(17, 997, {}),
			   machines = input.itemRoom(19, 100, {});
	PT_CHECK(fits && *fits && over && !*over && machines && *machines);
	// Pending changes count first: after giving 990, 7 more fit, 8 do not; after taking 3, none is held.
	const std::vector<script::ItemChange> given{{17, 990, false}}, taken{{17, 3, true}};
	const auto seven = input.itemRoom(17, 6, given), eight = input.itemRoom(17, 7, given);
	const auto gone = input.itemCount(17, taken);
	PT_CHECK(seven && *seven && eight && !*eight && gone && !*gone);
	// Applied in order: 2 given, then 5 taken, empties the slot; a take of more than the slot holds is refused.
	PT_CHECK(apps::applyItems(bag, pockets, std::vector<script::ItemChange>{{17, 2, false}, {17, 5, true}}));
	PT_CHECK(bag[1].empty() && !apps::applyItems(bag, pockets, taken));
	bag[1].push_back({17, 999});
	const auto full = input.itemRoom(17, 1, {});
	PT_CHECK(full && !*full);
}

void smallSets() {
	using sim::Facing;
	using sim::Motion;
	PT_CHECK(apps::characterFrame(at(Facing::Left, Motion::Walk, 4), 1) == 0);  // one frame: always it
	PT_CHECK(apps::characterFrame(at(Facing::Left, Motion::Walk, 4), 4) == 2);  // one a facing
	PT_CHECK(apps::characterFrame(at(Facing::Right, Motion::Run, 16 + 5), 16) == 13);  // no running frames: walking ones
}

// The look table, as overlay bytes made here: pairs {look, member}, ending with look 0xFFFF.
void looks() {
	constexpr std::uint32_t base = assets::kLookTable.offset - 8;  // the table starts 8 bytes into the bytes
	const auto table = [](std::vector<std::uint32_t> words) {
		std::vector<std::uint8_t> bytes(8, 0);
		for (const std::uint32_t w : words) {
			for (int i = 0; i < 4; ++i) {
				bytes.push_back(static_cast<std::uint8_t>(w >> (8 * i)));
			}
		}
		return bytes;
	};
	const auto good = table({0, 90, 1, 0, 263, 91, 0xFFFF, 0});
	auto read = assets::readLooks(good, base, 100);
	PT_CHECK(read && read->size() == 3 && read->at(0) == 90 && read->at(263) == 91);
	PT_CHECK(!assets::readLooks(table({0, 90, 1, 0}), base, 100));          // does not end
	PT_CHECK(!assets::readLooks(table({0, 90, 0xFFFF}), base, 100));        // cut off inside the end pair
	PT_CHECK(!assets::readLooks(table({0, 100, 0xFFFF, 0}), base, 100));    // a member past the archive
	PT_CHECK(!assets::readLooks(table({0x10000, 1, 0xFFFF, 0}), base, 100));  // a look past 16 bits
	PT_CHECK(!assets::readLooks(table({0xFFFF, 0}), base, 100));            // empty
	PT_CHECK(!assets::readLooks(good, assets::kLookTable.offset + 4, 100));  // the table before the bytes
	PT_CHECK(!assets::readLooks({}, base, 100));
}

// Synthetic overlay bytes from kBoardOffsets: the offsets there, the board pairs at kBoardTable.
std::vector<std::uint8_t> boardBytes(const std::vector<std::uint32_t> &pairs, const std::vector<std::uint32_t> &offsets) {
	std::vector<std::uint8_t> bytes(assets::kBoardTable.offset - assets::kBoardOffsets.offset + 8 * pairs.size() / 2, 0);
	const auto put = [&](std::size_t at, const std::vector<std::uint32_t> &words) {
		for (const std::uint32_t w : words) {
			for (int i = 0; i < 4; ++i) {
				bytes.at(at++) = static_cast<std::uint8_t>(w >> (8 * i));
			}
		}
	};
	put(0, offsets);
	put(assets::kBoardTable.offset - assets::kBoardOffsets.offset, pairs);
	return bytes;
}

void boards() {
	constexpr std::uint32_t base = assets::kBoardOffsets.offset;
	std::vector<std::uint32_t> pairs;
	for (std::uint32_t i = 0; i < assets::kBoardCount; ++i) {
		pairs.insert(pairs.end(), {91 + i, 69 + i});
	}
	const std::vector<std::uint32_t> offsets{91, 0, 0, 0xFFFFE000, 92, 0x10000, 0x800, 0, 0xFFFF};
	auto read = assets::readBoards(boardBytes(pairs, offsets), base, 100);
	PT_CHECK(read && read->size() == assets::kBoardCount);
	if (read) {
		PT_CHECK((read->at(91) == assets::Board{69, {0, 0, -2}}));
		PT_CHECK((read->at(92) == assets::Board{70, {16, 0.5f, 0}}));
		PT_CHECK((read->at(93) == assets::Board{71, {0, 0, 0}}));
	}
	PT_CHECK(!assets::readBoards(boardBytes(pairs, offsets), base, 75));  // a member past the archive
	auto twice = pairs;
	twice[2] = 91;
	PT_CHECK(!assets::readBoards(boardBytes(twice, offsets), base, 100));  // a look twice
	PT_CHECK(!assets::readBoards(boardBytes(pairs, {90, 0, 0, 0, 0xFFFF}), base, 100));  // an offset for no board
	PT_CHECK(!assets::readBoards(boardBytes(pairs, {91, 0, 0, 0}), base, 100));  // offsets that do not end
	auto cut = boardBytes(pairs, offsets);
	cut.resize(cut.size() - 1);
	PT_CHECK(!assets::readBoards(cut, base, 100));  // the pairs cut off
	PT_CHECK(!assets::readBoards(boardBytes(pairs, offsets), base + 4, 100));  // the offsets before the bytes
	PT_CHECK(!assets::readBoards({}, base, 100));
}

void focus() {
	sim::FieldState s;
	s.x = 2;
	s.z = 3;
	s.y = 32 << 12;
	const auto f = apps::focusOf(s);
	PT_CHECK(f[0] == 40 && f[1] == 32 && f[2] == 56);  // the middle of the tile, 16 units a tile
}

void tour() {
	apps::Tour a, b;
	sim::FieldState s;
	const auto first = a.next(s);
	PT_CHECK(first.dz == -1 && first.dx == 0 && first.run);
	s.motion = sim::Motion::Bump;
	s.frame = 0;
	const auto turned = a.next(s);
	PT_CHECK(turned.dx != first.dx || turned.dz != first.dz);
	b.next({});
	const auto again = b.next(s);
	PT_CHECK(again.dx == turned.dx && again.dz == turned.dz);
}

// Zone 3 toured and drawn on a software device, loading ahead: the scenes swap in, a picture every 10 steps, and textures
// are let go only after the device is waited for (PlayDrawing::waited).
void drawnTour(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options) {
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	PT_CHECK(device.has_value());
	if (!device) {
		return;
	}
	auto renderer = render::Renderer::create(**device, render::Settings::accurate());
	PT_CHECK(renderer.has_value());
	options.zone = 3;
	auto game = apps::Game::create(image, options);
	auto drawing = renderer ? apps::PlayDrawing::create(*renderer, image, tree, nullptr, options)
							: std::unexpected(rom::Error{"no renderer"});
	PT_CHECK(game && drawing);
	if (!game || !drawing) {
		return;
	}
	apps::Tour tour;
	bool ok = true;
	for (int step = 0; step < 5000 && ok; ++step) {
		ok = (*game)->step(tour.next((*game)->state())).has_value();
		auto scene = (*drawing)->at((*game)->state(), 4.0f / 3);
		ok = ok && scene.has_value();
		if (step % 10 == 9) {  // a picture every 10 steps, as at 10x
			ok = ok && renderer->draw(*scene).has_value() && renderer->endPicture().has_value();
			(*drawing)->pictureEnded();
		}
	}
	PT_CHECK(ok);
	PT_CHECK((*drawing)->loads() > 1 && (*drawing)->triangles() > 0);
	// The saving look (script-commands/600-699.md, Commands 600 and 601): the boy is drawn with look 198's texture.
	const auto textures = [&]() {
		auto scene = (*drawing)->at((*game)->state(), 4.0f / 3);
		std::vector<const render::Texture *> out;
		if (scene) {
			for (const auto &batch : scene->main.batches) {
				out.push_back(batch.material.texture);
			}
		}
		return out;
	};
	const auto usual = textures();
	(*drawing)->wearSavingLook(true);
	const auto saving = textures();
	(*drawing)->wearSavingLook(false);
	PT_CHECK(!usual.empty() && usual.size() == saving.size() && usual.back() != saving.back() && textures() == usual);
}

// The Escape Rope's fades (tools/harness/bag_use_rope.py): black from frame 9 to 19, back 92-102; white from 262 to
// 272, white through the warp, and back in the same steps after it ends, clear 11 frames on. Dig's
// (field_move_spin.py): black 7-17, back 89-99; white 379-389, back 547-557 while still in use.
void useFades() {
	sim::FieldState state;
	const auto at = [&](sim::PartyUse use, std::uint16_t elapsed) {
		state.partyUse = sim::Using{use, elapsed, {}};
		return apps::useFade(state, std::nullopt);
	};
	const auto rope = [&](std::uint16_t e) { return at(sim::PartyUse::EscapeRope, e); };
	const auto dig = [&](std::uint16_t e) { return at(sim::PartyUse::Dig, e); };
	constexpr std::uint8_t full = apps::kFadeLevels;
	PT_CHECK(rope(8).black == 0 && rope(9).black > 0 && rope(18).black < full && rope(19).black == full);
	PT_CHECK(rope(91).black == full && rope(92).black < full && rope(101).black > 0 && rope(102).black == 0);
	PT_CHECK(rope(261).white == 0 && rope(262).white > 0 && rope(264).white > rope(262).white);
	PT_CHECK(rope(271).white < full && rope(272).white == full && rope(sim::kRopeFrames + 1).white == full);
	PT_CHECK(dig(6).black == 0 && dig(7).black > 0 && dig(17).black == full && dig(89).black < full && dig(99).black == 0);
	PT_CHECK(dig(378).white == 0 && dig(379).white > 0 && dig(389).white == full && dig(546).white == full);
	PT_CHECK(dig(547).white < full && dig(556).white > 0 && dig(557).white == 0 && dig(600) == apps::UseFade{});
	// Teleport (field_move_spin.py): black 6-16, back 88-98; black again 378-388, back 545-555. Fly, from the town
	// map's A: black in four steps 23-29, back 105-115; white 311-321, back 488-498.
	const auto teleport = [&](std::uint16_t e) { return at(sim::PartyUse::Teleport, e); };
	const auto fly = [&](std::uint16_t e) { return at(sim::PartyUse::Fly, e); };
	PT_CHECK(teleport(5).black == 0 && teleport(6).black > 0 && teleport(16).black == full && teleport(98).black == 0);
	PT_CHECK(teleport(377).black == 0 && teleport(378).black > 0 && teleport(388).black == full);
	PT_CHECK(teleport(544).black == full && teleport(555).black == 0 && teleport(400).white == 0);
	PT_CHECK(fly(22).black == 0 && fly(23).black == full / 4 && fly(29).black == full && fly(104).black == full);
	PT_CHECK(fly(115).black == 0 && fly(310).white == 0 && fly(321).white == full && fly(487).white == full);
	PT_CHECK(fly(498).white == 0 && at(sim::PartyUse::Flash, 30) == apps::UseFade{});
	state.partyUse.reset();
	constexpr std::uint64_t kEnded = 1000;
	const auto after = [&](std::uint64_t frames) {
		state.frames = kEnded + frames;
		return apps::useFade(state, kEnded).white;
	};
	PT_CHECK(after(0) == full && after(1) < full && after(10) > 0 && after(11) == 0);
	PT_CHECK(apps::useFade(state, std::nullopt) == apps::UseFade{});
}

// The shops of goods from the player's ROM (tools/harness/shop_goods_buy.py): 329's list 0 starts with goods 7 at 500,
// 330's with seal 1 at 50, and 728's with item 333 at 32 points; buying takes the money or points and keeps the goods,
// and the game's state keeps what is held.
// A warp that leads back (field-movement.md, Warps that lead back): the door into a lift's car keeps itself as the
// return point, and the car's exit leads back to it; 283's return point is the field's. The ride's floor box (285)
// closes when its variable reads kFloorBoxClosed.
void warpsBack(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kFloor = 11, kCar = 18, kDoor = 2;  // a TV station floor, its lift's car, the car's door
	constexpr std::int32_t kDoorX = 18, kDoorZ = 3;
	apps::PlayOptions options = base;
	options.zone = kFloor;
	options.at = std::array<std::int32_t, 2>{kDoorX, kDoorZ + 1};
	options.facing = sim::Facing::Up;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	apps::Game &g = **game;
	for (int k = 0; k < 120 && g.state().zone != kCar; ++k) {
		PT_CHECK(g.step({.dz = -1}).has_value());
	}
	const formats::LocationRecord door{kFloor, kDoor, kDoorX, kDoorZ, static_cast<std::uint32_t>(sim::Facing::Up)};
	PT_CHECK(g.state().zone == kCar && g.state().returnPoint == door);
	for (int k = 0; k < 300 && g.state().zone == kCar; ++k) {
		PT_CHECK(g.step({.dz = 1}, k % 2 == 0).has_value());
	}
	PT_CHECK(g.state().zone == kFloor && g.state().x == kDoorX && g.state().z == kDoorZ);
	// Back in and riding: the attendant's menu picks another floor, which 283 makes the return point; the exit leads
	// there.
	constexpr std::int32_t kAttendantSide = 2, kExitX = 3;
	for (int k = 0; k < 30; ++k) {
		PT_CHECK(g.step({.dz = 1}).has_value());
	}
	for (int k = 0; k < 120 && g.state().zone != kCar; ++k) {
		PT_CHECK(g.step({.dz = -1}).has_value());
	}
	for (int k = 0; k < 40 && g.state().x > kAttendantSide; ++k) {
		PT_CHECK(g.step({.dx = -1}).has_value());
	}
	bool moved = false, boxed = false;
	for (int k = 0; k < 3000 && g.state().zone == kCar; ++k) {
		const script::ScriptState &sc = g.scripts();
		boxed = boxed || sc.floorBox.has_value();
		sim::FieldInput in{};
		const bool pick = sc.menu && sc.menu->shown && !moved;
		if (pick) {
			in.dz = 1;  // the next floor down the list
			moved = true;
		} else if (sc.contexts.empty() && k > 0) {
			in = g.state().x < kExitX ? sim::FieldInput{.dx = 1} : sim::FieldInput{.dz = 1};
		}
		PT_CHECK(g.step(in, !pick && k % 10 == 0).has_value());
	}
	const formats::LocationRecord rode = g.state().returnPoint;
	PT_CHECK(moved && g.state().zone == rode.zone && rode.zone != kFloor && rode.warp != formats::kNoWarp);
	// The floor box opened with the talk and closed as its script set the variable to kFloorBoxClosed.
	PT_CHECK(boxed && !g.scripts().floorBox);
	// With no warp in the record the exit leads to the zone's tile (0, 0), as the game passes on only zone and warp.
	apps::PlayOptions inCar = base;
	inCar.zone = kCar;
	inCar.at = std::array<std::int32_t, 2>{3, 6};
	inCar.facing = sim::Facing::Down;
	inCar.returnPoint = {kFloor, formats::kNoWarp, 12, 8, 1};
	if (auto car = apps::Game::create(image, inCar)) {
		for (int k = 0; k < 120 && (*car)->state().zone == kCar; ++k) {
			PT_CHECK((*car)->step({.dz = 1}).has_value());
		}
		PT_CHECK((*car)->state().zone == kFloor && (*car)->state().x == 0 && (*car)->state().z == 0);
	} else {
		PT_CHECK(false);
	}
	apps::PlayOptions pointed = base;
	pointed.scripts.returnPoint = script::ReturnPoint{kCar, 0, 1, 2, 3};
	auto set = apps::Game::create(image, pointed);
	PT_CHECK(set && (*set)->step({}).has_value() && !(*set)->scripts().returnPoint &&
			 ((*set)->state().returnPoint == formats::LocationRecord{kCar, 0, 1, 2, 3}));
}

// The walk out of a door (field-movement.md, Out of a door): out of the Pokémon Center onto its door in zone 418, the
// player is hidden on the door, walks one tile down on the field's frames while the pad is not read, and is free at
// kExitEnd; arriving inside on the mat starts no walk.
void walksOutOfDoor(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kTown = 418;
	constexpr std::int32_t kDoorX = 177, kDoorZ = 842;
	apps::PlayOptions options = base;
	options.zone = kTown;
	options.at = std::array<std::int32_t, 2>{kDoorX, kDoorZ + 1};
	options.facing = sim::Facing::Up;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	apps::Game &g = **game;
	for (int k = 0; k < 120 && g.state().zone == kTown; ++k) {
		PT_CHECK(g.step({.dz = -1}).has_value());
	}
	PT_CHECK(g.state().zone != kTown && !g.state().doorExit);
	for (int k = 0; k < 120 && g.state().zone != kTown; ++k) {
		PT_CHECK(g.step({.dz = 1}).has_value());
	}
	const sim::FieldState &s = g.state();
	PT_CHECK(s.zone == kTown && s.x == kDoorX && s.z == kDoorZ && s.doorExit && s.facing == sim::Facing::Down);
	PT_CHECK(sim::hiddenInDoor(s));
	if (!s.doorExit)
		return;
	// The Pokémon Center's door is a heavy one: 1544 as it opens, nothing as it closes (the harness heard the same).
	constexpr std::uint16_t kHeavyOpens = 1544;
	PT_CHECK(g.heard().sounds == std::vector<std::uint16_t>{kHeavyOpens});
	PT_CHECK(script::doorSound(s.doorExit->model, script::kDoorCloses) == std::nullopt);
	std::uint16_t was = s.doorExit->elapsed;
	bool walked = false;
	for (int k = 0; k < sim::kExitEnd && g.state().doorExit; ++k) {
		PT_CHECK(g.step({.dx = 1}).has_value());  // not read: the player goes only down
		const sim::FieldState &now = g.state();
		if (!now.doorExit)
			break;
		was = now.doorExit->elapsed;
		PT_CHECK(sim::hiddenInDoor(now) == (was < sim::kExitShown));
		PT_CHECK(now.x == kDoorX && now.z == (was < sim::kExitClose ? kDoorZ : kDoorZ + 1));
		walked = walked || now.motion == sim::Motion::Walk;
	}
	PT_CHECK(walked && was + 1 == sim::kExitEnd && !g.state().doorExit);
	PT_CHECK(g.state().x == kDoorX && g.state().z == kDoorZ + 1 && g.state().motion == sim::Motion::Stand);
	for (int k = 0; k < 4; ++k) {  // the pad is read again: right turns the player
		PT_CHECK(g.step({.dx = 1}).has_value());
	}
	PT_CHECK(g.state().facing == sim::Facing::Right);
}

// The lifts whose cars lead back (field-movement.md, Warps that lead back): in the TV station's and the Veilstone
// store's, the attendant's menu picks another floor, 283 makes that floor's door the return point and the exit leads
// there; Hearthome's car takes the player to its other floor by itself.
void liftsRide(const rom::Image &image, const apps::PlayOptions &base) {
	struct Lift {
		std::uint16_t floor, car;
		std::int32_t doorX, doorZ;
		std::int32_t talkX, talkZ;  // where the player stands to talk, facing `talk`
		std::int8_t talkDx, talkDz;
		bool asks;  // an attendant asks which floor; else the car's own script rides
	};
	constexpr std::int32_t kExitX = 3;
	for (const Lift l : {Lift{11, 18, 18, 3, 2, 6, -1, 0, true}, Lift{137, 142, 15, 2, 2, 6, -1, 0, true},
						 Lift{103, 105, 18, 2, 0, 0, 0, 0, false}}) {
		apps::PlayOptions options = base;
		options.zone = l.floor;
		options.at = std::array<std::int32_t, 2>{l.doorX, l.doorZ + 1};
		options.facing = sim::Facing::Up;
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game)
			continue;
		apps::Game &g = **game;
		for (int k = 0; k < 120 && g.state().zone != l.car; ++k) {
			PT_CHECK(g.step({.dz = -1}).has_value());
		}
		for (int k = 0; l.asks && k < 60 && g.state().x > l.talkX; ++k) {
			PT_CHECK(g.step({.dx = -1}).has_value());
		}
		for (int k = 0; l.asks && k < 10; ++k) {
			PT_CHECK(g.step({.dx = l.talkDx, .dz = l.talkDz}).has_value());
		}
		for (int k = 0; k < 20; ++k) {
			PT_CHECK(g.step({}).has_value());
		}
		bool moved = false;
		const auto talking = [&] {
			return g.state().zone == l.car && !((moved || !l.asks) && g.scripts().contexts.empty());
		};
		for (int k = 0; k < 3000 && talking(); ++k) {
			const script::ScriptState &sc = g.scripts();
			const bool pick = sc.menu && sc.menu->shown && !moved;
			moved = moved || pick || sc.choice.has_value();  // a lift of two floors asks YES or NO
			PT_CHECK(g.step({.dz = static_cast<std::int8_t>(pick ? 1 : 0)}, l.asks && !pick && k % 10 == 0).has_value());
		}
		for (int k = 0; k < 200 && g.state().zone == l.car; ++k) {
			PT_CHECK(g.step(g.state().x < kExitX ? sim::FieldInput{.dx = 1} : sim::FieldInput{.dz = 1}).has_value());
		}
		const formats::LocationRecord rode = g.state().returnPoint;
		PT_CHECK((moved || !l.asks) && g.state().zone != l.floor && g.state().zone != l.car && g.scriptError().empty());
		PT_CHECK(!l.asks || (g.state().zone == rode.zone && !g.scripts().floorBox));
	}
}

// A trigger reached running or on the bike (field-movement.md, Step triggers): from (11, 20) down onto Iron Island's
// lift tile, the 604 comes 2 frames after the tile is reached, as tools/harness/field_trigger.py saw on frames 24 and
// 26 running, 17 and 19 on the bike. The field reads the pad every other frame (field-movement.md, Timings), and the
// harness's bike run pressed on the other parity from its walk and run: the engine's bike starts a frame later to match.
void triggerRunAndBike(const rom::Image &image, const apps::PlayOptions &base) {
	struct Way {
		bool bike;
		int reached;
	};
	for (const Way way : {Way{false, 24}, Way{true, 17}}) {
		apps::PlayOptions options = base;
		options.zone = 291;
		options.at = std::array<std::int32_t, 2>{11, 20};
		options.scripts.runningShoes = true;
		options.registered = apps::kBicycle;
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game)
			continue;
		apps::Game &g = **game;
		for (int k = 0; k < 20; ++k) {
			PT_CHECK(g.step({}).has_value());
		}
		if (way.bike) {
			PT_CHECK(g.pressItem().has_value() && g.state().ride == sim::Ride::Bike);
			PT_CHECK(g.step({}).has_value());  // the other parity
		}
		const std::uint8_t floor = g.scripts().rideLift ? g.scripts().rideLift->floor : 0;
		int reached = -1, rode = -1;
		for (int k = 0; k < 100 && rode < 0; ++k) {
			PT_CHECK(g.step({.dz = 1, .run = !way.bike}).has_value());
			if (reached < 0 && g.state().z == 23)
				reached = k;
			if (g.scripts().rideLift && g.scripts().rideLift->floor != floor)
				rode = k;
		}
		std::printf("play_test: trigger %s: reached %d, 604 %d\n", way.bike ? "by bike" : "running", reached, rode);
		PT_CHECK(reached == way.reached && rode == reached + 2);
	}
}

// A warp under a trigger (field-movement.md, Step triggers): onto zone 494's warp at (8, 13) from above, the warp
// leads to zone 497 while variable 0x410D is 0; while it is 1 the trigger's script starts instead, on the frame the
// tile is reached, and the player stays on the warp's tile (tools/harness/field_trigger.py). Zones 203 and 284, with
// the other warps under triggers, set their variable as the player enters. (Zone 494's own level script stops on 606,
// which has no meaning yet.)
void warpUnderTrigger(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 494, kVariable = 0x410D, kOtherZone = 497;
	constexpr std::int32_t kWarpX = 8, kWarpZ = 13;
	for (const std::uint16_t value : {std::uint16_t{0}, std::uint16_t{1}}) {
		apps::PlayOptions options = base;
		options.zone = kZone;
		options.at = std::array<std::int32_t, 2>{kWarpX, kWarpZ - 1};
		options.facing = sim::Facing::Down;
		PT_CHECK(script::setVariable(options.scripts, kVariable, value).has_value());
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game)
			continue;
		apps::Game &g = **game;
		for (int k = 0; k < 20; ++k) {
			PT_CHECK(g.step({}).has_value());
		}
		int reached = -1, started = -1;
		for (int k = 0; k < 120; ++k) {
			const bool idle = g.scripts().contexts.empty();
			PT_CHECK(g.step({.dz = 1}).has_value());
			if (reached < 0 && g.state().zone == kZone && g.state().z == kWarpZ)
				reached = k;
			if (started < 0 && idle && !g.scripts().contexts.empty())
				started = k;
		}
		if (value == 0) {
			PT_CHECK(g.state().zone == kOtherZone);
		} else {
			PT_CHECK(g.state().zone == kZone && g.state().x == kWarpX && g.state().z == kWarpZ && reached >= 0 &&
					 started == reached);
		}
	}
}

// Iron Island's lift (field-movement.md, Lifts): walking onto zone 291's lift tile, its step trigger (events.md,
// Triggers) runs script 2, whose 604 comes 2 frames after the tile is reached, as tools/harness/field_trigger.py saw;
// the player stays on the tile with the pad still held. The lift rides down from the top, or up from below; the
// player's height follows the ride, which plays its sounds, and the player is free when it ends, on the other floor.
void liftRidesInPlay(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 291;
	constexpr std::int32_t kLiftX = 11, kLiftZ = 23, kBelowZ = 26;  // 603 sets the lift below for an arrival at z 26
	constexpr std::int32_t kTop = 144 << 12, kBottom = 16 << 12;
	constexpr int kTriggerFrames = 2;  // from the frame the tile is reached to the 604's
	for (const bool fromTop : {true, false}) {
		apps::PlayOptions options = base;
		options.zone = kZone;
		options.at = std::array<std::int32_t, 2>{kLiftX, fromTop ? kLiftZ - 1 : kBelowZ};
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game)
			continue;
		apps::Game &g = **game;
		for (int k = 0; k < 20; ++k) {
			PT_CHECK(g.step({}).has_value());
		}
		const std::int8_t dz = fromTop ? 1 : -1;
		const std::uint8_t floor = g.scripts().rideLift ? g.scripts().rideLift->floor : 0;
		int reached = -1, rode = -1;
		for (int k = 0; k < 100 && rode < 0; ++k) {
			PT_CHECK(g.step({.dz = dz}).has_value());
			if (reached < 0 && g.state().z == kLiftZ)
				reached = k;
			if (g.scripts().rideLift && g.scripts().rideLift->floor != floor)
				rode = k;
		}
		std::vector<std::uint16_t> started, stopped;
		int steps = 0;
		for (int k = 0; k < 600 && !g.scripts().contexts.empty(); ++k) {
			const std::int32_t y = g.state().y;
			PT_CHECK(g.step({.dz = dz}).has_value());
			steps += g.state().y != y ? 1 : 0;
			const auto &h = g.heard();
			started.insert(started.end(), h.sounds.begin(), h.sounds.end());
			stopped.insert(stopped.end(), h.stopped.begin(), h.stopped.end());
		}
		std::printf("play_test: lift %s: reached %d, 604 %d, at %d,%d y %d steps %d error [%s]\n",
					fromTop ? "down" : "up", reached, rode, g.state().x, g.state().z, g.state().y, steps,
					g.scriptError().c_str());
		PT_CHECK(reached >= 0 && rode == reached + kTriggerFrames && g.state().z == kLiftZ);
		PT_CHECK(g.scriptError().empty() && steps == 128 && g.state().y == (fromTop ? kBottom : kTop));
		PT_CHECK(std::ranges::contains(started, sim::kLiftArrivedSound) && std::ranges::contains(stopped, sim::kLiftSound));
	}
}

// 74's stopped sounds leave the state with the step that heard them, for the audio to stop (play-audio.md).
void soundsStopped(const rom::Image &image, const apps::PlayOptions &base) {
	apps::PlayOptions options = base;
	options.scripts.soundsStopped = {0x5DC, 0x602};
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	apps::Game &g = **game;
	PT_CHECK(g.step({}).has_value());
	PT_CHECK((g.heard().stopped == std::vector<std::uint16_t>{0x5DC, 0x602}) && g.scripts().soundsStopped.empty());
	PT_CHECK(g.step({}).has_value() && g.heard().stopped.empty());
}

// 43's message is drawn whole at once: the box opens on its last page, every letter printed
// (script-commands/000-099.md, Command 43); 44's starts on its first page with none.
void messageAtOnce(const rom::Image &image, const apps::PlayOptions &base) {
	const auto boxOf = [&](script::Message m) -> std::optional<apps::MessageBox> {
		apps::PlayOptions options = base;
		options.scripts.message = m;
		auto game = apps::Game::create(image, options);
		if (!game || !(*game)->step({}).has_value()) {
			return std::nullopt;
		}
		return (*game)->box();
	};
	bool tried = false;
	for (std::uint16_t i = 0; i < 40 && !tried; ++i) {
		const auto typed = boxOf({213, i});
		if (!typed || typed->pages < 2) {
			continue;
		}
		tried = true;
		const auto whole = boxOf({213, i, false, true});
		PT_CHECK(typed->page == 0 && !typed->printed());
		PT_CHECK(whole && whole->page == whole->pages - 1 && whole->printed() && whole->out());
	}
	PT_CHECK(tried);
}

void goodsShopSold(const rom::Image &image, const apps::PlayOptions &base) {
	formats::Save save;
	save.zone = 342;
	save.x = 115;
	save.y = 854;
	save.money = 1000;
	save.battlePoints = 100;
	save.name.fill(0xFFFF);
	const auto opened = [&](std::uint8_t kind) -> std::unique_ptr<apps::Game> {
		apps::PlayOptions options = base;
		if (!apps::startFromSave(save, options))
			return nullptr;
		options.scripts.goodsShop = script::GoodsShop{kind, 0};
		auto game = apps::Game::create(image, options);
		return game ? std::move(*game) : nullptr;
	};
	struct Case {
		std::uint8_t kind;
		std::uint16_t first;
		std::uint32_t price;
	};
	for (const Case c : {Case{1, 7, 500}, Case{2, 1, 50}, Case{3, 333, 32}}) {
		auto game = opened(c.kind);
		PT_CHECK(game != nullptr);
		if (!game)
			continue;
		auto stock = game->goodsStock();
		PT_CHECK(stock && !stock->numbers.empty() && stock->numbers[0] == c.first && stock->rows[0].price == c.price);
		const std::uint32_t before = game->goodsFunds();
		PT_CHECK(game->buyGoods(c.first, 1) == sim::mart::GoodsRefusal::None && game->goodsFunds() == before - c.price);
		const sim::mart::Holdings held = game->goodsHeld();
		PT_CHECK(c.kind != 1 || held.store[0] == 7);
		PT_CHECK(c.kind != 2 || held.seals[0] == 1);
		PT_CHECK(c.kind != 3 || (held.points == 68 && game->wild().money == 1000));
		const std::vector<std::uint8_t> state = game->save();
		PT_CHECK(game->load(state).has_value() && game->goodsHeld() == held && game->save() == state);
		game->closeGoodsShop();
		PT_CHECK(!game->scripts().goodsShop && !game->goodsStock());
	}
}

// 527's ride, 573's trip, 473's list of leaders, the screens of 169, 170 and 738 and 726's extra save are served
// in the frame they are asked (O128, O137, O142, O153, O133); 437's, 712's and 782's screens and 800's swirl stay.
void servedAtOnce() {
	script::ScriptState scripts;
	scripts.tramRide = script::TramRide{0, 2, true};
	scripts.sail = script::Sail{1, 3, 418, 12, 34};
	scripts.extraSaveAsked = true;
	scripts.recordsScreen = std::uint8_t{1};
	scripts.frontierRecord = script::FrontierRecord{};
	scripts.towerRecord = script::TowerRecord{1, 2};
	scripts.screen = script::Screen::TownMapView;
	PT_CHECK(apps::serveAtOnce(scripts));
	PT_CHECK(!scripts.tramRide && !scripts.sail && !scripts.extraSaveAsked && scripts.recordsScreen == 1);
	PT_CHECK(scripts.frontierRecord && !scripts.towerRecord && !scripts.screen);
	scripts.towerRecord = script::TowerRecord{0, 1};  // the streaks' page stays for TowerRecordPlay
	(void)apps::serveAtOnce(scripts);
	PT_CHECK(scripts.towerRecord.has_value());
	scripts.towerRecord.reset();
	PT_CHECK((scripts.warpTo == script::WarpTo{418, 12, 34, 3}));
	PT_CHECK(!apps::serveAtOnce(scripts));
	scripts.screen = script::Screen::Phrase;  // 782's screen is served by the field menus
	(void)apps::serveAtOnce(scripts);
	PT_CHECK(scripts.screen == script::Screen::Phrase);
	// 176's game clear stays; as it opens, play heals the party and asks for the save (script-commands/100-199.md,
	// Command 176), once.
	scripts.screen = script::Screen::GameClear;
	(void)apps::serveAtOnce(scripts);
	PT_CHECK(scripts.screen == script::Screen::GameClear && scripts.heal && scripts.saveAsked);
	scripts.heal = scripts.saveAsked = false;
	scripts.screenFrames = 1;
	(void)apps::serveAtOnce(scripts);
	PT_CHECK(scripts.screen == script::Screen::GameClear && !scripts.heal && !scripts.saveAsked);
	scripts.screenFrames = 0;
	scripts.screen.reset();
	// A script that opens 170's screen goes on once play serves it: one entry (its offset 2, past the 0xFD13 that ends
	// the table), then 170 and 2 (end).
	constexpr std::uint16_t kTownMapView = 170, kEnd = 2, kTableEnd = 0xFD13;
	const std::vector<std::uint8_t> file{2, 0, 0, 0, kTableEnd & 0xFF, kTableEnd >> 8, kTownMapView & 0xFF, kTownMapView >> 8,
										 kEnd, 0};
	const script::Files files = [&file](std::uint16_t n) -> rom::Result<rom::Bytes> {
		return n == 0 ? rom::Result<rom::Bytes>(rom::Bytes(file)) : std::unexpected(rom::Error{"no such file"});
	};
	const script::Commands commands = script::Commands::engine();
	script::ScriptState opened;
	PT_CHECK(script::start(opened, files, {0, 0, 0}).has_value());
	for (int frame = 0; frame < 3 && !opened.contexts.empty(); ++frame) {
		PT_CHECK(script::step(opened, commands, files).has_value());
		(void)apps::serveAtOnce(opened);
	}
	PT_CHECK(opened.contexts.empty() && !opened.screen);
}

// 480 and 484 in play read section 23 of the save play started from, a new game's zeros without one
// (apps::giveFrontier; script-commands/400-499.md, Commands 480 and 484).
void frontierGiven() {
	constexpr std::uint16_t kRank = 480, kByte = 484, kEnd = 2, kTableEnd = 0xFD13, kRanked = 0x8004, kRead = 0x8005;
	const std::vector<std::uint8_t> file{2, 0, 0, 0, kTableEnd & 0xFF, kTableEnd >> 8, kRank & 0xFF, kRank >> 8,
										 kRanked & 0xFF, kRanked >> 8, kByte & 0xFF, kByte >> 8,
										 kRead & 0xFF, kRead >> 8, kEnd, 0};
	const script::Files files = [&file](std::uint16_t n) -> rom::Result<rom::Bytes> {
		return n == 0 ? rom::Result<rom::Bytes>(rom::Bytes(file)) : std::unexpected(rom::Error{"no such file"});
	};
	const script::Commands commands = script::Commands::engine();
	const auto answers = [&](const formats::Save *save) -> std::pair<std::uint16_t, std::uint16_t> {
		script::Input input;
		apps::giveFrontier(input, save);
		script::ScriptState s;
		PT_CHECK(script::start(s, files, {0, 0, 0}).has_value() && script::step(s, commands, files, input).has_value());
		PT_CHECK(s.contexts.empty());
		return {script::variable(s, kRanked).value_or(0xFFFF), script::variable(s, kRead).value_or(0xFFFF)};
	};
	formats::Save save;
	save.frontier[0] = 150;  // the Tower's best streak: the third tier
	save.frontierMarks = 1 << 13 | 1 << 0;  // the first two tiers ended
	save.frontierByte = 7;
	PT_CHECK((answers(&save) == std::pair<std::uint16_t, std::uint16_t>{3, 7}));
	PT_CHECK((answers(nullptr) == std::pair<std::uint16_t, std::uint16_t>{0, 0}));
}

// 302 and 303 answer from the save's section 14, and nothing is in use without a save (apps::giveUsedRecords;
// script-commands/300-399.md, Commands 302 and 303).
void usedRecordsGiven() {
	constexpr std::uint16_t kRecord = 302, kPhoto = 303, kEnd = 2, kTableEnd = 0xFD13, kRecords = 0x8004,
							kPhotos = 0x8005, kX = 3;
	const std::vector<std::uint8_t> file{2, 0, 0, 0, kTableEnd & 0xFF, kTableEnd >> 8, kRecord & 0xFF, kRecord >> 8,
										 kX, 0, kRecords & 0xFF, kRecords >> 8, kPhoto & 0xFF, kPhoto >> 8,
										 kX, 0, kPhotos & 0xFF, kPhotos >> 8, kEnd, 0};
	const script::Files files = [&file](std::uint16_t n) -> rom::Result<rom::Bytes> {
		return n == 0 ? rom::Result<rom::Bytes>(rom::Bytes(file)) : std::unexpected(rom::Error{"no such file"});
	};
	const script::Commands commands = script::Commands::engine();
	const auto answers = [&](const formats::Save *save) -> std::pair<std::uint16_t, std::uint16_t> {
		script::Input input;
		apps::giveUsedRecords(input, save);
		script::ScriptState s;
		PT_CHECK(script::start(s, files, {0, 0, 0}).has_value());
		for (int frame = 0; frame < 4 && !s.contexts.empty(); ++frame) {
			PT_CHECK(script::step(s, commands, files, input).has_value());
		}
		PT_CHECK(s.contexts.empty());
		return {script::variable(s, kRecords).value_or(0xFFFF), script::variable(s, kPhotos).value_or(0xFFFF)};
	};
	formats::Save save;
	save.usedRecords = 1 << kX;
	PT_CHECK((answers(&save) == std::pair<std::uint16_t, std::uint16_t>{1, 0}));
	save.usedPhotos = 1 << kX;
	PT_CHECK((answers(&save) == std::pair<std::uint16_t, std::uint16_t>{1, 1}));
	PT_CHECK((answers(nullptr) == std::pair<std::uint16_t, std::uint16_t>{0, 0}));
}

// 655 gets the save's Hall of Fame count, its low 16 bits; none where its ring is broken; a new game's 0 without a
// save (apps::giveFameEntries; script-commands/600-699.md, Command 655).
void fameEntriesGiven() {
	constexpr std::uint32_t kCount = 0x10007, kLow = 7;
	const auto given = [](const formats::Save *save) {
		script::Input input;
		apps::giveFameEntries(input, save);
		return input.fameEntries;
	};
	formats::Save save;
	save.fameEntries = kCount;
	PT_CHECK(given(&save) == std::optional<std::uint16_t>(kLow));
	save.fameEntries = std::nullopt;
	PT_CHECK(!given(&save));
	PT_CHECK(given(nullptr) == std::optional<std::uint16_t>(0));
}

// 591 and 593 get the save's box slots, a new game's empty ones without a save, and a Pokémon caught into a box laid
// over its slot (apps::giveBoxMembers; script-commands/500-599.md, Commands 590, 591 and 593).
void boxMembersGiven() {
	constexpr std::uint16_t kSaved = 65, kCaught = 66, kId = 12345;
	formats::Save save;
	formats::PartyMember m;
	m.section(0)[4] = kId & 0xFF;
	m.section(0)[5] = kId >> 8;
	save.boxes[kSaved] = m;
	sim::wild::Boxed caught{kCaught, {}};
	caught.pokemon.trainerId = 0x10000u + kId;
	caught.pokemon.egg = true;
	script::Input input;
	apps::giveBoxMembers(input, &save, std::span(&caught, 1));
	const auto &b = *input.boxMembers;
	PT_CHECK(b.size() == script::kBoxSlots && std::ranges::count_if(b, [](const auto &o) { return !o; }) == script::kBoxSlots - 2);
	PT_CHECK(b[kSaved] && b[kSaved]->trainerId == kId && !b[kSaved]->egg);
	PT_CHECK(b[kCaught] && b[kCaught]->trainerId == kId && b[kCaught]->egg);
	apps::giveBoxMembers(input, nullptr, {});
	PT_CHECK(std::ranges::none_of(*input.boxMembers, [](const auto &o) { return o.has_value(); }));
}

// 800's swirl stays open through play's serving and is drawn from its first picture, until the runner ends it and the
// script goes on, 266 frames after 800 (field-menus.md, The swirl).
void swirlServed() {
	constexpr std::uint16_t kSwirl = 800, kEnd = 2, kTableEnd = 0xFD13;
	const std::vector<std::uint8_t> file{2, 0, 0, 0, kTableEnd & 0xFF, kTableEnd >> 8, kSwirl & 0xFF, kSwirl >> 8, kEnd, 0};
	const script::Files files = [&file](std::uint16_t n) -> rom::Result<rom::Bytes> {
		return n == 0 ? rom::Result<rom::Bytes>(rom::Bytes(file)) : std::unexpected(rom::Error{"no such file"});
	};
	const script::Commands commands = script::Commands::engine();
	script::ScriptState s;
	PT_CHECK(script::start(s, files, {0, 0, 0}).has_value());
	std::uint32_t frames = 0, shown = 0;
	PT_CHECK(script::step(s, commands, files).has_value());
	(void)apps::serveAtOnce(s);
	while (s.screen == script::Screen::Overlay121 && frames < 2 * apps::kSwirlFrames) {
		++frames;
		PT_CHECK(script::step(s, commands, files).has_value());
		(void)apps::serveAtOnce(s);
		if (s.screen == script::Screen::Overlay121) {
			shown += apps::swirlAt(s.screenFrames).shown;
			PT_CHECK(s.screenFrames == frames);
		}
	}
	PT_CHECK(frames == apps::kSwirlFrames && !s.screen);
	PT_CHECK(shown == apps::kSwirlFrames - 11);  // from the first picture, 11 frames after 800
	if (!s.contexts.empty()) {
		PT_CHECK(script::step(s, commands, files).has_value());
	}
	PT_CHECK(s.contexts.empty());
}

// 811's event bits and 695's marks come from the saved entry with the member's personality; a member not in the save
// has none (O132, O134).
void eventSlots() {
	std::vector<sim::battle::Battler> party(3);
	party[0].personality = 11, party[1].personality = 22, party[2].personality = 33;
	std::vector<formats::PartyMember> saved(3);
	saved[0].personality = 22, saved[1].personality = 11, saved[2].personality = 44;
	saved[0].section(1)[0x18] = 0x09;  // event bit and form 1
	saved[1].section(1)[0x18] = 0x02;  // a gender bit only
	saved[2].section(1)[0x18] = 0x01;
	PT_CHECK(apps::partyEventSlots(party, saved) == 0x02);
	PT_CHECK(apps::partyEventSlots(party, {}) == 0);
	// 695's mark: bit 2 of the word at + 4 (O134).
	saved[1].flags = 0x04;
	saved[0].flags = 0x03;
	PT_CHECK(apps::partyBadSlots(party, saved) == 0x01 && apps::partyBadSlots(party, {}) == 0);
	// 559's count: ribbons any member holds, once each, bits past each run not counted, an egg's not counted
	// (tools/harness/script_ribbons.py).
	saved[1].section(0)[0x1C] = 0x07;  // member 0: three ribbons
	saved[0].section(0)[0x1C] = 0x03;  // member 1: two of the same
	saved[0].section(1)[0x14] = 0x01;  // and one more
	saved[0].section(0)[0x1F] = 0xF0;  // past A's 28 ribbon bits
	saved[0].section(2)[0x1A] = 0xF0;  // past C's 20
	PT_CHECK(apps::partyRibbonCount(party, saved) == 4 && apps::partyRibbonCount(party, {}) == 0);
	party[0].egg = true;
	PT_CHECK(apps::partyRibbonCount(party, saved) == 3);
}

// 757's numbers as the harness saw them: 1234 in 6 with spaces and with zeros, 120,000 in 6, and 1234 unpadded (O136).
void paddedNumbers() {
	using script::NumberPad;
	constexpr std::uint16_t zero = 0x121, space = 0x1E2;
	const auto digits = [&](std::initializer_list<int> ds) {
		std::vector<std::uint16_t> out;
		for (const int d : ds)
			out.push_back(d < 0 ? space : static_cast<std::uint16_t>(zero + d));
		return out;
	};
	PT_CHECK(apps::paddedDigits({1234, 6, NumberPad::Spaces}) == digits({-1, -1, 1, 2, 3, 4}));
	PT_CHECK(apps::paddedDigits({1234, 6, NumberPad::Zeros}) == digits({0, 0, 1, 2, 3, 4}));
	PT_CHECK(apps::paddedDigits({120000, 6, NumberPad::Spaces}) == digits({1, 2, 0, 0, 0, 0}));
	PT_CHECK(apps::paddedDigits({1234, 6, NumberPad::None}) == digits({1, 2, 3, 4}));
	PT_CHECK(apps::paddedDigits({0, 3, NumberPad::None}) == digits({0}));
}

// The battle's outcomes as the game's words: a catch 4 and a run 5 (tools/harness/view_battle_caught.py).
void battleWords() {
	PT_CHECK(apps::battleResult(sim::wild::Outcome::Won) == 1 && apps::battleResult(sim::wild::Outcome::Lost) == 2);
	PT_CHECK(apps::battleResult(sim::wild::Outcome::Caught) == 4 && apps::battleResult(sim::wild::Outcome::Ran) == 5);
}

// A walkway prop's place: room 0's middle prop (460 at (8, 0, 8), flags 6: two quarter turns, taken back) and room
// 1's raised one (463 at (15, 3, 8), flags 0xD: turned about x), at rotation 1 (field-movement.md, Walkways); then the
// rotation shown during a turn.
void walkwayPlaced() {
	constexpr float kQuarter = std::numbers::pi_v<float> / 2;
	const apps::WalkwayPlace middle = apps::walkwayPlace({460, 8, 0, 8, 6}, 1);
	PT_CHECK(middle.at == (std::array<float, 3>{136, 0, 136}) && !middle.aboutX);
	PT_CHECK(std::abs(middle.angle - kQuarter) < 1e-6f);
	const apps::WalkwayPlace raised = apps::walkwayPlace({463, 15, 3, 8, 0xD}, 1);
	PT_CHECK(raised.at == (std::array<float, 3>{248, 56, 136}) && raised.aboutX && std::abs(raised.angle) < 1e-6f);
	// During 374's turn the rotation shown is short of the new one by the 1/64 turns to come, one every 2 frames.
	const auto near = [](float a, float b) { return std::abs(a - b) < 1e-6f; };
	PT_CHECK(near(apps::walkwayQuarters({0, 1, {}}), 1));
	PT_CHECK(near(apps::walkwayQuarters({0, 1, script::WalkwayTurn{0, 0}}), 0));
	// The game's steps (field_walkway_turn.py): the first 3 frames after the 374, then every 2, the last at 33 (65).
	PT_CHECK(near(apps::walkwayQuarters({0, 1, script::WalkwayTurn{0, 2}}), 0));
	PT_CHECK(near(apps::walkwayQuarters({0, 1, script::WalkwayTurn{0, 3}}), 1.0f / 16));
	PT_CHECK(near(apps::walkwayQuarters({0, 1, script::WalkwayTurn{0, 17}}), 0.5f));
	PT_CHECK(near(apps::walkwayQuarters({0, 1, script::WalkwayTurn{0, 32}}), 15.0f / 16));
	PT_CHECK(near(apps::walkwayQuarters({0, 1, script::WalkwayTurn{0, 33}}), 1));
	PT_CHECK(near(apps::walkwayQuarters({0, 3, script::WalkwayTurn{1, 9}}), 3.75f));
	PT_CHECK(near(apps::walkwayQuarters({0, 2, script::WalkwayTurn{2, 33}}), 1));
	PT_CHECK(near(apps::walkwayQuarters({0, 2, script::WalkwayTurn{2, 64}}), 31.0f / 16));
	PT_CHECK(near(apps::walkwayQuarters({0, 2, script::WalkwayTurn{2, 65}}), 2));
}

// A Great Marsh step, as tools/harness/field_marsh_steps.py saw it: nothing without flag 0x967; with it a step, the
// visit's end at 500, and with no balls the end and no step.
void marshStepped() {
	script::ScriptState scripts;
	scripts.marsh.steps = 5;
	scripts.marsh.balls = script::kMarshBalls;
	const auto none = apps::marshStep(scripts);
	PT_CHECK(none && !*none && scripts.marsh.steps == 5);
	PT_CHECK(script::setFlag(scripts, script::kMarshFlag, true));
	const auto counted = apps::marshStep(scripts);
	PT_CHECK(counted && !*counted && scripts.marsh.steps == 6);
	scripts.marsh.steps = apps::kMarshStepLimit - 1;
	const auto timeUp = apps::marshStep(scripts);
	PT_CHECK(timeUp && *timeUp == apps::kMarshTimeUpScript && scripts.marsh.steps == apps::kMarshStepLimit);
	scripts.marsh.steps = 5;
	scripts.marsh.balls = 0;
	const auto noBalls = apps::marshStep(scripts);
	PT_CHECK(noBalls && *noBalls == apps::kMarshNoBallsScript && scripts.marsh.steps == 5);
}

// 594's count is the box slots that hold a Pokémon: none, then slots 0, 31 and 539, as the harness checked
// (script-commands/500-599.md, Command 594).
void boxSlotsCounted() {
	sim::wild::State wild;
	PT_CHECK(apps::filledBoxSlots(wild) == 0);
	for (const std::size_t slot : {0u, 31u, 539u}) {
		wild.boxFilled[slot] = true;
	}
	PT_CHECK(apps::filledBoxSlots(wild) == 3);
}

// 641's conditions: a traded member's are its record's (tools/harness/trade_condition.py), any other member's 0.
void conditionsGiven() {
	sim::wild::State wild;
	constexpr std::uint32_t kTradedPersonality = 0x12345678;
	constexpr std::uint8_t kCondition = 20;
	wild.party.resize(2);
	wild.party[1].personality = kTradedPersonality;
	sim::trade::Traded traded;
	traded.personality = kTradedPersonality;
	traded.contest.fill(kCondition);
	wild.traded.push_back(traded);
	const auto conditions = apps::partyConditions(wild);
	PT_CHECK((conditions.size() == 2 && conditions[0] == std::array<std::uint8_t, script::kConditions>{} &&
			 conditions[1] == traded.contest));
}

// 572's prop in Hearthome City's zone 105 (script-commands/500-599.md, Command 572): still until kPropFirstFrame, then
// a new pose every kPropPoseFrames frames, and after as many rounds of its poses as the set (4, and the Battle Tower's
// 3) back on the first and still.
void propAnimated(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options) {
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	PT_CHECK(device.has_value());
	if (!device) {
		return;
	}
	auto renderer = render::Renderer::create(**device, render::Settings::accurate());
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return;
	}
	options.zone = 105;
	auto game = apps::Game::create(image, options);
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
	PT_CHECK(game && drawing);
	if (!game || !drawing) {
		return;
	}
	std::uint8_t set = 4;
	const auto uvs = [&](std::optional<std::uint16_t> elapsed) {
		(*drawing)->showPropAnimation(elapsed ? std::optional(script::PropAnimation{0, set, *elapsed}) : std::nullopt);
		auto scene = (*drawing)->at((*game)->state(), 4.0f / 3);
		std::vector<std::array<float, 2>> out;
		if (scene) {
			for (const render::Vertex &v : scene->vertices) {
				out.push_back(v.uv);
			}
		}
		return out;
	};
	constexpr std::uint16_t kFirst = apps::kPropFirstFrame, kStep = apps::kPropPoseFrames;
	const auto still = uvs(std::nullopt), before = uvs(kFirst - 1), first = uvs(kFirst), second = uvs(kFirst + kStep);
	PT_CHECK(!still.empty() && before == still && first.size() > still.size() && second.size() == first.size() &&
			 second != first && uvs(kFirst + 1) == first);
	// The poses come round again: the last step shows the first pose, and so does every frame after it.
	std::uint16_t poses = 1;
	while (poses < 100 && uvs(static_cast<std::uint16_t>(kFirst + poses * kStep)) != first) {
		++poses;
	}
	for (set = 4; set >= 3; --set) {
		const auto last = static_cast<std::uint16_t>(kFirst + poses * kStep * set);
		PT_CHECK(poses > 1 && poses < 100 && uvs(last) == first && uvs(last + kStep) == first &&
				 uvs(last - kStep) != first);
	}
}

// 604's lift is drawn at its height (field-movement.md, Lifts): in zone 291, at the top, its model's copy stands 128
// units above where the map places it, below none; standing still, as the map has it.
void liftDrawn(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options) {
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	PT_CHECK(device.has_value());
	if (!device) {
		return;
	}
	auto renderer = render::Renderer::create(**device, render::Settings::accurate());
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return;
	}
	options.zone = 291;
	options.at = std::array<std::int32_t, 2>{11, 23};
	auto game = apps::Game::create(image, options);
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
	PT_CHECK(game && drawing);
	if (!game || !drawing) {
		return;
	}
	const auto heights = [&](std::optional<sim::LiftRide> lift) {
		(*drawing)->showLift(lift);
		auto scene = (*drawing)->at((*game)->state(), 4.0f / 3);
		std::vector<float> out;
		if (scene) {
			for (const render::Batch &b : scene->main.batches) {
				for (std::uint32_t k = b.first; k < b.first + b.count; ++k) {
					out.push_back(scene->vertices[scene->indices[k]].position[1]);
				}
			}
		}
		return out;
	};
	constexpr float kRise = 128;  // 144.0 from 16.0
	const auto still = heights(std::nullopt), below = heights(sim::LiftRide{0, 0, sim::kLiftStill}),
			   above = heights(sim::LiftRide{0, 1, sim::kLiftStill});
	PT_CHECK(!still.empty() && below == still && above.size() == still.size());
	// The copy is drawn after the scenery: what is in one scene and not the other, in order, differs by the rise.
	std::multiset<float> gone(still.begin(), still.end()), added;
	for (const float y : above) {
		if (const auto at = gone.find(y); at != gone.end()) {
			gone.erase(at);
		} else {
			added.insert(y);
		}
	}
	std::vector<float> rises;
	for (auto a = added.begin(), g = gone.begin(); a != added.end() && g != gone.end(); ++a, ++g) {
		rises.push_back(*a - *g);
	}
	std::printf("play_test: lift drawn: %zu of %zu vertices moved\n", rises.size(), still.size());
	PT_CHECK(!rises.empty() && rises.size() == added.size() && added.size() == gone.size() &&
			 std::ranges::all_of(rises, [](float r) { return r == kRise; }));
}

// A battery save's place, flags and variables start the game (docs/re/saves.md), people placed by them; the game's
// whole state saves and loads.
void fromSave(const rom::Image &image, const apps::PlayOptions &base) {
	formats::Save save;
	save.zone = 342;  // Route 201
	save.x = 115;
	save.y = 854;
	save.facing = 3;
	for (const std::size_t flag : {370u, 376u, 377u, 381u}) {  // as the game sets them on the route (looks.md)
		save.flags[flag / 8] = static_cast<std::uint8_t>(save.flags[flag / 8] | 1 << flag % 8);
	}
	save.variables[0x20] = 97;  // look 101's
	save.name.fill(0xFFFF);
	save.name[0] = 0x12C;
	save.gender = 1;
	save.trainerId = 0xC8CE7175;
	save.pockets[1] = {{17, 3}};
	save.specialSlot[0] = 6;  // a slot as 754 leaves it, but tag 6 (script-commands/700-799.md, Command 754)
	save.coins = 777;  // block 0 + 0x24 (script-commands/600-699.md, Commands 678, 681, 680 and 640)
	apps::PlayOptions options = base;
	PT_CHECK(apps::startFromSave(save, options).has_value());
	PT_CHECK(options.scripts.specialSlot && *options.scripts.specialSlot == save.specialSlot);
	PT_CHECK(options.scripts.coins == 777);
	options.scripts.seenSpecies = {25, 493};  // as 794 leaves them (script-commands/700-799.md, Command 794)
	PT_CHECK(options.zone == 342 && options.at == (std::array<std::int32_t, 2>{115, 854}) &&
			 options.facing == sim::Facing::Right && options.scripts.saved[0x20] == 97 && options.playerName == save.name &&
			 options.scripts.gender == 1);
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	PT_CHECK((*game)->scripts().coins == 777);
	PT_CHECK((*game)->wild().trainerId == 0xC8CE7175 && (*game)->wild().bag[1].size() == 1 && (*game)->wild().bag[1][0].count == 3);
	const auto &s = (*game)->state();
	PT_CHECK(s.zone == 342 && s.x == 115 && s.z == 854 && s.facing == sim::Facing::Right);
	const auto has = [](const sim::FieldState &state, std::uint16_t id, std::uint16_t look) {
		return std::ranges::any_of(state.people, [&](const sim::Person &p) { return p.id == id && p.look == look; });
	};
	PT_CHECK(!s.people.empty() && !has(s, 6, 97) && !has(s, 2, 148));  // hidden by flags 377 and 370
	// 794's species go in the Pokédex's seen bits at the next step, and leave the scripts.
	PT_CHECK((*game)->step({}).has_value() && (*game)->scripts().seenSpecies.empty());
	PT_CHECK((*game)->wild().dexSeen[24 / 8] >> 24 % 8 & 1 && (*game)->wild().dexSeen[492 / 8] >> 492 % 8 & 1);
	PT_CHECK(!((*game)->wild().dexSeen[23 / 8] >> 23 % 8 & 1));
	options.scripts.seenSpecies.clear();

	save.flags[377 / 8] = static_cast<std::uint8_t>(save.flags[377 / 8] & ~(1 << 377 % 8));
	PT_CHECK(apps::startFromSave(save, options).has_value());
	auto shown = apps::Game::create(image, options);
	PT_CHECK(shown && has((*shown)->state(), 6, 97) && !has((*shown)->state(), 2, 148));  // look 101 as 0x4020's

	// The whole state back, the scripts' and the options word with it; cut bytes are refused and change nothing.
	(*shown)->setOptions(0x0C02);  // fast, frame 3
	const std::vector<std::uint8_t> bytes = (*shown)->save();
	PT_CHECK((*shown)->step({.dx = -1}).has_value() && (*shown)->step({.dx = -1}).has_value());
	PT_CHECK((*shown)->load(bytes).has_value() && (*shown)->save() == bytes);
	PT_CHECK((*shown)->scripts().saved[0x20] == 97 && (*shown)->scripts().flags == save.flags);
	PT_CHECK((*game)->load(bytes).has_value() && (*game)->save() == bytes);  // into another game, flags and all
	PT_CHECK((*game)->scripts().options == 0x0C02 && (*game)->box().frame == 3);
	PT_CHECK(!(*game)->load(std::span(bytes).first(3)) && !(*game)->load(std::span(bytes).first(bytes.size() - 1)));
	std::vector<std::uint8_t> longer = bytes;
	longer[3] = 0xFF;  // the field's length past the end
	PT_CHECK(!(*game)->load(longer) && (*game)->save() == bytes);

	save.facing = 4;
	PT_CHECK(!apps::startFromSave(save, options));
	save.facing = 0;
	save.zone = 0x10000;
	PT_CHECK(!apps::startFromSave(save, options));
}

// A chip whose upper half holds both blocks, zero but for their footers (saves.md, Halves and blocks).
std::vector<std::uint8_t> blankChip() {
	std::vector<std::uint8_t> chip(formats::saveChipSize, 0xFF);
	std::fill(chip.begin() + formats::saveHalfSize, chip.end(), 0);
	for (std::size_t id = 0; id < 2; ++id) {
		const std::size_t base = formats::saveHalfSize + formats::saveBlockOffset[id];
		const std::size_t at = base + formats::saveBlockSize[id] - formats::saveFooterSize;
		const auto put = [&](std::size_t to, std::uint32_t v, std::size_t n) {
			for (std::size_t i = 0; i < n; ++i)
				chip[to + i] = static_cast<std::uint8_t>(v >> 8 * i);
		};
		put(at, 1, 4);
		put(at + 4, 1, 4);
		put(at + 8, static_cast<std::uint32_t>(formats::saveBlockSize[id]), 4);
		put(at + 12, formats::saveFooterMagic, 4);
		put(at + 16, static_cast<std::uint32_t>(id), 2);
		put(at + 18, formats::saveCrc16(std::span(chip).subspan(base, formats::saveBlockSize[id] - formats::saveFooterSize)), 2);
	}
	return chip;
}

// Game::saveBytes: play's place, flags and party saved into the file play started from, read back as the game would.
void savesFromPlay(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank)
		return;
	formats::Save s = *blank;
	s.zone = 342;
	s.x = 115;
	s.y = 854;
	s.facing = 3;
	s.name.fill(0xFFFF);
	s.trainerId = 0xC8CE7175;
	s.money = 3000;
	s.playHours = 12;
	s.playMinutes = 59;
	s.playSeconds = 30;
	s.pockets[1] = {{17, 3}};
	formats::PartyMember m;
	m.personality = 0x8F5A81AF;
	m.section(0)[0] = 387 & 0xFF;
	m.section(0)[1] = 387 >> 8;
	for (std::size_t i = 0; i < 4; ++i)
		m.section(0)[4 + i] = static_cast<std::uint8_t>(0xC8CE7175u >> 8 * i);
	m.section(1)[0] = 33;
	m.section(1)[8] = 35;
	m.section(3)[0x1C] = 4;  // the ball: kept as it was
	constexpr std::uint8_t kOvergrow = 65, kFemaleBit = 0x02;
	m.section(0)[0x0D] = kOvergrow;  // the ability, read and written back
	m.section(1)[0x18] = kFemaleBit;  // below the form's bits: kept
	m.battle[4] = 6;
	m.battle[6] = 20;
	m.battle[8] = 23;
	for (std::size_t i = 0; i < 5; ++i)
		m.battle[0x0A + 2 * i] = static_cast<std::uint8_t>(std::array{14, 13, 9, 11, 13}[i]);
	s.party = {m};
	s.pockets[2] = {{1, 2}};  // two Master Balls
	s.dexGiven = 1;  // the Pokédex, in the national order, carried through (O78)
	s.dexGenders = 1;  // and its gender page (556)
	s.dexLanguages = 1;  // and the other languages' entries (555)
	s.dexNational = 1;
	s.profileMark = true;
	s.options = 0x0402;  // fast text, frame 1
	std::array<std::uint32_t, formats::recordCount> records{};
	records[script::kScoreRecord] = 40;
	records[5] = 7;
	records[0x50] = 9;
	auto sealed = formats::writeRecords(std::array<std::uint8_t, formats::recordsBytes>{}, records);
	PT_CHECK(sealed.has_value());
	if (sealed)
		s.records = *sealed;
	s.accessories[3] = 2;
	s.backdrops.fill(script::kBackdropNotOwned);
	s.backdrops[4] = 0;
	s.frontier[4] = 100;  // kept
	s.frontier[0x0B] = 5;  // the Factory's last streak for A 0 and B 0: cleared by 709
	s.frontier[0x23] = 9;  // the Hall's last streak for A 0: cleared by 721
	s.factoryBits = s.hallBits = s.castleBits = 0xFF;
	s.frontier[0x4B] = 7;  // the Castle's + 5 for A 0: made 1 by 725
	auto file = formats::writeSave(blankChip(), s);
	PT_CHECK(file.has_value());
	auto save = file ? formats::readSave(*file) : blank;
	PT_CHECK(save && save->party.size() == 1);
	if (!file || !save)
		return;
	apps::PlayOptions options = base;
	PT_CHECK(!(*apps::Game::create(image, options))->saveBytes());  // a new game: nothing to save into
	PT_CHECK((*apps::Game::create(image, options))->scripts().coins == 0);  // and no coins
	PT_CHECK(apps::startFromSave(*save, options).has_value());
	PT_CHECK(options.scripts.dexGiven && options.scripts.section7Mark == 1 && options.scripts.profileMark);
	PT_CHECK(options.scripts.dexGenders && options.scripts.dexLanguages);
	PT_CHECK(options.scripts.options == 0x0402);
	PT_CHECK(options.scripts.score == 40 && options.scripts.records[5] == 7 && options.scripts.records[0x50] == 9);
	PT_CHECK(options.scripts.accessories[3] == 2 && options.scripts.backdrops[4] == 0 && options.scripts.backdrops[0] == 0x12);
	options.scripts.score = 41;  // as 608 would leave it
	// As 709 0 0 and 721 0 would leave them (script-commands/700-799.md, Commands 709 and 721).
	options.scripts.frontierClears.records[0x0B / 8] = 1 << 0x0B % 8;
	options.scripts.frontierClears.records[0x23 / 8] = 1 << 0x23 % 8;
	options.scripts.frontierClears.factory = options.scripts.frontierClears.hall = 1;
	options.scripts.frontierClears.ones[0x4B / 8] = 1 << 0x4B % 8;  // and part of 725 0
	options.scripts.frontierClears.castle = 1;
	options.scripts.records[5] = 8;
	options.scripts.accessories[3] = 3;
	options.scripts.backdrops[0] = 1;
	options.saveFile = *file;
	constexpr std::uint16_t kRepel = 79;
	options.party[0].item = kRepel;  // as GIVE would leave it: the entry's A + 2 (saves.md, Party entry)
	PT_CHECK(options.party[0].ability == kOvergrow && options.party[0].form == 0);
	constexpr std::uint8_t kForm = 3;
	options.party[0].form = kForm;  // as a form change would leave it: B + 0x18 bits 3-7 (saves.md, Forms)
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	PT_CHECK((*game)->startSave() && (*game)->startSave()->money == 3000);
	PT_CHECK((*game)->frontier()[0x0B] == 0 && (*game)->frontier()[0x23] == 0 && (*game)->frontier()[4] == 100);
	PT_CHECK((*game)->box().frame == 1);
	for (int i = 0; i < 40; ++i)
		PT_CHECK((*game)->step({.dx = static_cast<std::int8_t>(i < 8 ? -1 : 0)}).has_value());
	const sim::FieldState &field = (*game)->state();
	PT_CHECK(field.x != 115 || field.facing != sim::Facing::Right);
	for (int i = 0; i < 5983; ++i)  // 100 s of play (saves.md, Play time)
		(*game)->countFrame();
	auto out = (*game)->saveBytes();
	PT_CHECK(out.has_value());
	auto back = out ? formats::readSave(*out) : save;
	PT_CHECK(back && back->half != save->half && back->zone == 342 && back->x == field.x && back->y == field.z &&
	         back->facing == static_cast<std::uint32_t>(field.facing) && back->flags == (*game)->scripts().flags &&
	         back->money == 3000 && back->pockets[1] == save->pockets[1] && back->party.size() == 1);
	PT_CHECK(back && back->playHours == 13 && back->playMinutes == 1 && back->playSeconds == 10);
	PT_CHECK(back && back->frontier[0x0B] == 0 && back->frontier[0x23] == 0 && back->frontier[4] == 100);
	PT_CHECK(back && back->factoryBits == 0xFE && back->hallBits == 0xFE && back->castleBits == 0xFE);
	PT_CHECK(back && back->frontier[0x4B] == 1);
	PT_CHECK(back && back->dexGiven == 1 && back->dexNational == 1 && back->profileMark && back->options == 0x0402);
	PT_CHECK(back && back->dexGenders == 1 && back->dexLanguages == 1);
	PT_CHECK(back && (*game)->scripts().coins == back->coins);
	if (back) {
		auto kept = formats::readRecords(back->records);
		PT_CHECK(kept && (*kept)[script::kScoreRecord] == 41 && (*kept)[5] == 8 && (*kept)[0x50] == 9);
		PT_CHECK(back->accessories[3] == 3 && back->backdrops[0] == 1 && back->backdrops[4] == 0);
	}
	PT_CHECK(back && back->fameEntries == 0);
	// 561's ribbon (script-commands/500-599.md, Commands 560, 561 and 563): kept by member at the next step, given to
	// 560 with the saved ones, and written by the save; 563 gets the effort values summed.
	{
		apps::PlayOptions given = options;
		given.scripts.ribbonsGiven = {script::RibbonGiven{0, 102}};
		auto g = apps::Game::create(image, given);
		PT_CHECK(g && (*g)->step({}).has_value() && (*g)->scripts().ribbonsGiven.empty());
		PT_CHECK(g && (*g)->scripts().ribbonsKept.size() == 1 && (*g)->scripts().ribbonsKept[0].field == 102);
		auto bytes = g ? (*g)->saveBytes() : std::unexpected(g.error());
		auto ribboned = bytes ? formats::readSave(*bytes) : std::unexpected(bytes.error());
		PT_CHECK(ribboned && ribboned->party.size() == 1 && (ribboned->party[0].section(1)[0x14 + 3] & 1) != 0);
		const std::vector<script::RibbonKept> kept{{0xABCD, 25}};
		std::vector<sim::battle::Battler> two(2);
		two[1].personality = 0xABCD;
		PT_CHECK((apps::partyRibbonWords(two, {}, kept) ==
				  std::vector<std::array<std::uint32_t, 3>>{{0, 0, 0}, {1, 0, 0}}));
	}
	// The trendy words come from section 34 for 637 and 639 (script-commands/600-699.md, Commands 637 and 639).
	PT_CHECK(save && apps::Game::create(image, options) &&
			 (*apps::Game::create(image, options))->scripts().trendyWords == save->trendyUnlocked);
	// The game clear's save adds the party to the Hall of Fame (script-commands/100-199.md, Command 176).
	{
		apps::PlayOptions cleared = options;
		cleared.scripts.screen = script::Screen::GameClear;
		cleared.scripts.firstClear = true;
		auto g = apps::Game::create(image, cleared);
		auto bytes = g ? (*g)->saveBytes() : std::unexpected(g.error());
		auto fame = bytes ? formats::readSave(*bytes) : std::unexpected(bytes.error());
		PT_CHECK(fame && fame->fameEntries == 1 && fame->party.size() == 1);
	}
	// pt_play's order at the game clear (pt_play_window.cpp): the frame 176 opens its screen is the field's step,
	// which asks for the save (serveAtOnce) and pt_play writes it then; the Hall of Fame and the credits take every
	// frame after it, so the field never steps again; after the credits the title reads that save for CONTINUE
	// (field-menus.md, The credits).
	{
		apps::PlayOptions cleared = options;
		cleared.scripts.screen = script::Screen::GameClear;
		cleared.scripts.screenFrames = 1;
		cleared.scripts.firstClear = true;
		cleared.scripts.saveAsked = true;  // as 176's frame left it
		const fs::Tree tree(image);
		auto g = apps::Game::create(image, cleared);
		auto menus = apps::FieldMenus::create(tree);
		PT_CHECK(g && menus && (*g)->scripts().saveAsked);
		auto written = g && menus ? (*g)->saveBytes() : std::unexpected(rom::Error{"no game"});
		PT_CHECK(written.has_value());
		if (written) {
			(*g)->saveFinished(*written);
			PT_CHECK(!(*g)->scripts().saveAsked);
			constexpr int kFameFrames = 2000, kFinShown = 16614, kFinFade = 84;
			std::vector<std::string> errors;
			for (int frames = 0; frames < kFameFrames + kFinShown + kFinFade && !menus->creditsEnded(); ++frames) {
				input::Actions pressed;
				// A every 30 frames ends the Hall of Fame once the party stands; FIN takes A from 16614 frames on.
				if (frames % 30 == 0) {
					pressed.set(static_cast<std::size_t>(input::Action::Confirm));
				}
				if (!apps::stepMenusInPlay(*menus, **g, pressed, pressed, errors)) {
					PT_CHECK(false);  // the field would step
					break;
				}
			}
			PT_CHECK(menus->creditsEnded() && errors.empty());
			auto read = formats::readSave(*written);
			apps::PlayOptions again;
			PT_CHECK(read && read->fameEntries == 1 && apps::startFromSave(*read, again).has_value());
			again.rules = options.rules;
			again.saveFile = *written;
			PT_CHECK(apps::Game::create(image, again).has_value());
		}
	}
	if (back && back->party.size() == 1) {
		const formats::PartyMember &p = back->party[0];
		PT_CHECK(p.species() == 387 && p.hp() == 20 && p.maxHp() == 23 && p.move(0) == 33 && p.pp(0) == 35 &&
		         p.section(3) == m.section(3));
		PT_CHECK(p.section(0)[2] == kRepel && p.section(0)[3] == 0);
		PT_CHECK(p.section(0)[0x0D] == kOvergrow && p.section(1)[0x18] == (kFemaleBit | kForm << 3));
		apps::PlayOptions again;
		PT_CHECK(apps::startFromSave(*back, again).has_value() && again.party.size() == 1 &&
		         again.party[0].item == kRepel && again.party[0].form == kForm);  // and read back for play and its battles
	}

	// A catch in the grass east of the start: its entry as the game builds it, in the party or, with six, a box.
	const auto catchAndSave = [&](std::size_t members) -> std::optional<formats::Save> {
		formats::Save with = s;
		with.party.assign(members, m);
		auto f = formats::writeSave(blankChip(), with);
		auto start = f ? formats::readSave(*f) : std::unexpected(f.error());
		apps::PlayOptions o = base;
		if (!start || !apps::startFromSave(*start, o))
			return std::nullopt;
		o.saveFile = *f;
		auto g = apps::Game::create(image, o);
		if (!g)
			return std::nullopt;
		(*g)->pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
		for (int i = 0; i < 60 && !(*g)->battle(); ++i)
			PT_CHECK((*g)->step({.dx = 1}));
		PT_CHECK((*g)->battle().has_value());
		if (!(*g)->battle())
			return std::nullopt;
		auto t = (*g)->choose({.kind = sim::wild::Choice::Kind::Item, .item = 1});
		PT_CHECK(t && (*g)->wild().last == sim::wild::Outcome::Caught && (*g)->wild().caught.size() == 1);
		auto written = (*g)->saveBytes();
		PT_CHECK(written.has_value());
		if (!written) {
			std::fprintf(stderr, "%s\n", written.error().message.c_str());
			return std::nullopt;
		}
		auto r = formats::readSave(*written);
		return r ? std::optional{*r} : std::nullopt;
	};
	const auto checkCaught = [&](const formats::PartyMember &c, const formats::Save &r) {
		PT_CHECK(c.species() != 0 && c.trainerId() == 0xC8CE7175 && c.section(0)[0x0F] == 2 && c.section(2)[0x17] == 12);
		PT_CHECK(c.section(3)[0x18] == 16 && c.section(1)[0x1E] == 16);  // Route 201's place (saves.md)
		PT_CHECK(c.section(3)[0x1B] == 1 && c.section(3)[0x1D] == 2 && (c.section(3)[0x1C] & 0x7F) >= 2);
		PT_CHECK(c.nickname()[0] != 0 && std::ranges::count(c.nickname(), 0xFFFF) == 1);
		PT_CHECK((r.dexCaught[(c.species() - 1u) / 8] >> ((c.species() - 1u) % 8) & 1) == 1);
	};
	auto one = catchAndSave(1);
	PT_CHECK(one && one->party.size() == 2);
	if (one && one->party.size() == 2) {
		const formats::PartyMember &c = one->party[1];
		checkCaught(c, *one);
		PT_CHECK(c.level() == c.section(3)[0x1C] && c.hp() > 0 && c.hp() <= c.maxHp() && c.stat(0) > 0);
		PT_CHECK(c.battle[0x19] == 0x02 && c.battle[0x1A] == 0x0C);  // the empty mail's bytes as the game's
	}
	auto six = catchAndSave(6);
	PT_CHECK(six && six->party.size() == 6 && six->boxes[0].has_value());
	if (six && six->boxes[0])
		checkCaught(*six->boxes[0], *six);
	// An egg from 151 (script-commands/100-199.md, Command 151): its entry as the game builds it, and read back as an egg
	// (tools/harness/script_egg.py).
	{
		formats::Save with = s;
		with.party.assign(1, m);
		auto f = formats::writeSave(blankChip(), with);
		auto start = f ? formats::readSave(*f) : std::unexpected(f.error());
		apps::PlayOptions o = base;
		PT_CHECK(start && apps::startFromSave(*start, o));
		if (!f || !start)
			return;
		o.saveFile = *f;
		constexpr std::uint16_t kTogepi = 175, kCynthiasPlace = 2011, kFarAway = 3002;
		o.scripts.gift = script::Gift{kTogepi, 0, 0, kCynthiasPlace};
		auto g = apps::Game::create(image, o);
		PT_CHECK(g && (*g)->step({}) && (*g)->wild().party.size() == 2);
		if (!g || (*g)->wild().party.size() != 2)
			return;
		const sim::battle::Battler &given = (*g)->wild().party[1];
		PT_CHECK(given.egg && given.level == 1 && !sim::battle::able(given));
		auto written = (*g)->saveBytes();
		auto r = written ? formats::readSave(*written) : std::unexpected(written.error());
		PT_CHECK(r && r->party.size() == 2);
		if (!r || r->party.size() != 2)
			return;
		const formats::PartyMember &e = r->party[1];
		const auto u16At = [](const std::array<std::uint8_t, 32> &sec, std::size_t at) {
			return static_cast<std::uint16_t>(sec[at] | sec[at + 1] << 8);
		};
		PT_CHECK(e.species() == kTogepi && e.egg() && e.level() == 1 && e.section(0)[0x0C] == given.friendship);
		PT_CHECK(u16At(e.section(1), 0x1C) == kCynthiasPlace && u16At(e.section(1), 0x1E) == 0);
		PT_CHECK(u16At(e.section(3), 0x16) == kFarAway && u16At(e.section(3), 0x18) == 0);
		PT_CHECK(e.section(3)[0x13] == 0 && e.section(3)[0x14] == 0 && e.section(3)[0x15] == 0 && e.section(3)[0x11] != 0);
		PT_CHECK(e.section(3)[0x1B] == 4 && (e.section(3)[0x1C] & 0x7F) == 0 && e.section(3)[0x1D] == 0);
		PT_CHECK(e.nickname()[3] == 0xFFFF && e.nickname()[0] != 0);
		PT_CHECK((r->dexCaught[(kTogepi - 1u) / 8] >> ((kTogepi - 1u) % 8) & 1) == 0);
		apps::PlayOptions again = base;
		PT_CHECK(apps::startFromSave(*r, again) && again.party.size() == 2 && again.party[1].egg);
	}
}

// With PT_SAVE and PT_SAVE_OUT set: the player's save, a Master Ball given, a step east into the grass from where it
// stands and a catch, saved by play into PT_SAVE_OUT for the harness to load (saves.md, Saving from play). Before play
// starts, the score gains 3, record 5 gains 1, accessory 3 has 2 and backdrop 17 is got next, as scripts would leave
// them; the Battle Frontier's records 4, 0x0B, 0x23, 0x47 and 0x4B are 100, 5, 9, 3 and 7 and its four bytes of bits
// 0xFF in the save, and play saves 709 0 0's, 721 0's and 725 0's writes (script-commands/700-799.md, Commands 709 and
// 721, 725 and 732).
void playersSaveCatch(const rom::Image &image, const apps::PlayOptions &base) {
	const char *in = std::getenv("PT_SAVE");
	const char *out = std::getenv("PT_SAVE_OUT");
	if (!in || !out)
		return;
	std::ifstream file(in, std::ios::binary);
	const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	auto save = formats::readSave(bytes);
	PT_CHECK(save.has_value());
	if (!save) {
		std::fprintf(stderr, "play_test: PT_SAVE: %s\n", save.error().message.c_str());
		return;
	}
	save->pockets[2].push_back({1, 1});
	for (const auto &[id, value] : {std::pair{4, 100}, {0x0B, 5}, {0x23, 9}, {0x47, 3}, {0x4B, 7}}) {
		save->frontier[static_cast<std::size_t>(id)] = static_cast<std::uint16_t>(value);
	}
	save->factoryBits = save->hallBits = save->castleBits = save->arcadeBits = 0xFF;
	auto given = formats::writeSave(bytes, *save);
	auto start = given ? formats::readSave(*given) : std::unexpected(given.error());
	apps::PlayOptions o = base;
	PT_CHECK(start && apps::startFromSave(*start, o));
	if (!start)
		return;
	o.scripts.score += 3;
	++o.scripts.records[5];
	o.scripts.accessories[3] = 2;
	script::FrontierClears &clears = o.scripts.frontierClears;
	for (const int id : {0x0B, 0x0D, 0x23, 0x47, 0x48}) {
		clears.records[static_cast<std::size_t>(id / 8)] |= static_cast<std::uint8_t>(1 << id % 8);
	}
	for (const int id : {0x4B, 0x4C, 0x4D}) {
		clears.ones[static_cast<std::size_t>(id / 8)] |= static_cast<std::uint8_t>(1 << id % 8);
	}
	clears.factory = clears.hall = clears.castle = 1;
	o.scripts.backdrops[17] = static_cast<std::uint8_t>(
		std::ranges::count_if(o.scripts.backdrops, [](std::uint8_t b) { return b != script::kBackdropNotOwned; }));
	std::printf("play_test: score %u, record 5 %u, backdrop 17 %u\n", o.scripts.score, o.scripts.records[5],
	            o.scripts.backdrops[17]);
	o.saveFile = *given;
	auto g = apps::Game::create(image, o);
	PT_CHECK(g.has_value());
	if (!g)
		return;
	(*g)->pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
	for (int i = 0; i < 60 && !(*g)->battle(); ++i)
		PT_CHECK((*g)->step({.dx = 1}));
	PT_CHECK((*g)->battle() && (*g)->choose({.kind = sim::wild::Choice::Kind::Item, .item = 1}));
	auto written = (*g)->saveBytes();
	PT_CHECK(written.has_value());
	if (!written)
		return;
	std::ofstream(out, std::ios::binary).write(reinterpret_cast<const char *>(written->data()),
	                                           static_cast<std::streamsize>(written->size()));
	std::printf("play_test: a catch of species %u saved into %s\n", (*g)->wild().party.back().species, out);
}

// The box's pages end at waits that have text after them; a page shows its two lines in the font, and only its own.
void messageBox() {
	using formats::Token;
	formats::Font font;
	for (std::uint8_t g = 0; g < 3; ++g) {
		std::array<std::uint8_t, formats::Font::cell * formats::Font::cell> glyph{};
		glyph.fill(0);
		glyph[g] = 1;  // glyph g: one letter pixel in its first row, at column g
		font.glyphs.push_back(glyph);
		font.widths.push_back(10);
	}
	const Token letter1{Token::Kind::Character, 1, {}}, letter2{Token::Kind::Character, 2, {}},
		letter3{Token::Kind::Character, 3, {}}, line{Token::Kind::Layout, formats::text::newline, {}},
		page{Token::Kind::Layout, formats::text::pageWait, {}}, scroll{Token::Kind::Layout, formats::text::scrollWait, {}};
	const formats::Message two{{letter1, line, letter2, page, letter3}, false};
	PT_CHECK(apps::pagesOf(two) == 2);
	PT_CHECK(apps::pagesOf(formats::Message{{letter1, page}, false}) == 1);  // a wait with nothing after
	PT_CHECK(apps::pagesOf(formats::Message{{letter1, scroll, letter2, page, letter3}, false}) == 3);
	PT_CHECK(apps::pagesOf(formats::Message{}) == 1);
	const auto pixel = [](const render::Picture &p, std::uint32_t x, std::uint32_t y) {
		const std::size_t at = (std::size_t{y} * p.extent.width + x) * 4;
		return std::array<std::uint8_t, 3>{p.rgba[at], p.rgba[at + 1], p.rgba[at + 2]};
	};
	// A frame whose tile k is all colour k % 15 + 1; window colours 15 paper, 1 letters, 2 shadow.
	apps::MessageArt art;
	art.frame.bits = 4;
	for (std::uint8_t k = 0; k < 18; ++k) {
		const auto v = static_cast<std::uint8_t>(k % 15 + 1);
		art.frame.data.insert(art.frame.data.end(), 32, static_cast<std::uint8_t>(v | v << 4));
	}
	for (std::uint16_t i = 0; i < 16; ++i) {
		art.frameColors[i] = static_cast<std::uint16_t>(i);  // red i
		art.windowColors[i] = static_cast<std::uint16_t>(i << 5);  // green i
	}
	art.frameColors[0] = 0;
	const auto green = [](std::uint8_t i) {
		const auto g = static_cast<std::uint8_t>(i << 3 | i >> 2);
		return std::array<std::uint8_t, 3>{0, g, 0};
	};
	const auto red = [](std::uint8_t i) {
		const auto r = static_cast<std::uint8_t>(i << 3 | i >> 2);
		return std::array<std::uint8_t, 3>{r, 0, 0};
	};
	const std::array<std::uint8_t, 3> paper = green(15), ink = green(1);
	const render::Picture first = apps::messagePicture(two, 0, font, art), second = apps::messagePicture(two, 1, font, art);
	PT_CHECK(first.extent == apps::kMessageBox && first.rgba.size() == std::size_t{first.extent.width} * first.extent.height * 4);
	// The window from (16, 8): letter 1, then 2 a line below; page 2 letter 3 alone.
	PT_CHECK(pixel(first, 16, 8) == ink && pixel(first, 17, 24) == ink && pixel(first, 17, 8) == paper);
	PT_CHECK(pixel(second, 18, 8) == ink && pixel(second, 16, 8) == paper && pixel(second, 17, 24) == paper);
	// The frame: tile 0 at the top left, 2 across the top, 5 at the top right, 7 and 9 beside the window, 14 below it.
	PT_CHECK(pixel(first, 0, 0) == red(1) && pixel(first, 100, 4) == red(3) && pixel(first, 255, 0) == red(6));
	PT_CHECK(pixel(first, 12, 20) == red(8) && pixel(first, 234, 20) == red(10) && pixel(first, 100, 44) == red(15));
	PT_CHECK(pixel(first, 16, 39) == paper && pixel(first, 231, 39) == paper);

	// A buffer command (group 0x01) draws buffer n, its first parameter, where it stands, up to a 0xFFFF; a buffer
	// past the box's, or another group's command, draws nothing.
	apps::MessageBuffers buffers;
	buffers[1] = {3, 3, 0xFFFF, 1};
	const Token name{Token::Kind::Command, 0x0103, {1, 0}}, far{Token::Kind::Command, 0x0103, {99, 0}},
		layout{Token::Kind::Command, 0x0203, {40}};
	const render::Picture named = apps::messagePicture(formats::Message{{letter1, name, far, layout, letter2}, false}, 0, font, art, buffers);
	PT_CHECK(pixel(named, 16, 8) == ink && pixel(named, 28, 8) == ink && pixel(named, 38, 8) == ink);
	PT_CHECK(pixel(named, 47, 8) == ink && pixel(named, 46, 8) == paper && pixel(named, 56, 8) == paper);
	const render::Picture unnamed = apps::messagePicture(formats::Message{{letter1, name, letter2}, false}, 0, font, art);
	PT_CHECK(pixel(unnamed, 27, 8) == ink && pixel(unnamed, 28, 8) == paper);

	// The colour command: colour 1 draws in the window's colours 3 and 4, 255 in 1 and 2 again.
	const Token red1{Token::Kind::Command, 0xFF00, {1}}, plain{Token::Kind::Command, 0xFF00, {255}};
	const render::Picture coloured =
		apps::messagePicture(formats::Message{{letter1, red1, letter1, plain, letter1}, false}, 0, font, art);
	PT_CHECK(pixel(coloured, 16, 8) == ink && pixel(coloured, 26, 8) == green(3) && pixel(coloured, 36, 8) == ink);

	// Another window: 23 tiles from column 4, its frame two tiles to the left and three to the right, clear outside.
	const render::Picture narrow = apps::messagePicture(two, 0, font, art, {}, {4, 23});
	const auto alpha = [&](std::uint32_t x, std::uint32_t y) { return narrow.rgba[(std::size_t{y} * narrow.extent.width + x) * 4 + 3]; };
	PT_CHECK(alpha(15, 20) == 0 && pixel(narrow, 16, 20) == red(7) && pixel(narrow, 32, 8) == ink);
	PT_CHECK(pixel(narrow, 215, 20) == paper && pixel(narrow, 239, 20) == red(12) && alpha(240, 20) == 0);
}

// Talking, as play.md (Talking) orders a frame. To the person at (5, 5) of zone 417, from below: the box shows their
// message and holds the player, presses turn its pages, and the talk ends with the player walking again. To the
// rival's mother (zone 412, (4, 6)) in a new game's state: her first message, with the rival's name in buffer 1
// (command 206), its pages, and the end of her script.
void talking(const rom::Image &image, apps::PlayOptions options) {
	const auto begin = [&](std::uint16_t zone, std::int32_t x, std::int32_t z) {
		options.zone = zone;
		options.at = std::array<std::int32_t, 2>{x, z};
		options.facing = sim::Facing::Up;
		options.scripts = {};
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (game) {
			PT_CHECK((*game)->step({}, true).has_value() && (*game)->state().talking.has_value());
		}
		return game;
	};
	const auto walksAgain = [](apps::Game &g) {
		const std::int32_t z = g.state().z;
		for (int k = 0; k < 40; ++k) {
			PT_CHECK(g.step({.dz = 1}).has_value());
		}
		return g.state().z > z;
	};
	if (auto game = begin(417, 5, 6)) {
		apps::Game &g = **game;
		bool held = true;
		for (int k = 0; k < 60 && !g.box().shown; ++k) {
			PT_CHECK(g.step({.dz = 1}).has_value());
			held = held && g.state().z == 6;
		}
		PT_CHECK(g.box().shown && held && g.box().page == 0 && g.box().shown == g.scripts().message);
		const std::vector<std::uint8_t> mid = g.save();
		// Mid-print, sped by a press: a loaded state prints on as the saved one did.
		PT_CHECK(g.step({}, true, true).has_value() && g.step({}, false, true).has_value());
		const std::vector<std::uint8_t> printing = g.save();
		const auto ahead = [&g] {
			for (int k = 0; k < 6; ++k) {
				PT_CHECK(g.step({}, false, k < 2).has_value());
			}
			return std::pair{g.box().letters, g.save()};
		};
		const auto once = ahead();
		PT_CHECK(g.load(printing).has_value() && g.save() == printing && ahead() == once);
		PT_CHECK(once.first > 0 && !g.box().printed() && g.load(mid).has_value());
		int pages = 1;
		bool sounded = true;  // the page sound on each turn, and only then
		for (int k = 0; k < 3000 && !g.scripts().contexts.empty(); ++k) {
			const std::uint16_t page = g.box().page;
			PT_CHECK(g.step({}, k % 8 == 0).has_value());
			const bool turned = g.box().page > page;
			pages += turned ? 1 : 0;
			sounded = sounded && turned == (g.heard().sounds == std::vector<std::uint16_t>{apps::kPageSound});
		}
		PT_CHECK(sounded);
		PT_CHECK(g.scripts().contexts.empty() && !g.state().talking && !g.scripts().held && g.scriptError().empty());
		std::printf("play_test: zone 417's talk: %d page(s), then the end\n", pages);
		PT_CHECK(walksAgain(g));
		PT_CHECK(g.load(mid).has_value() && g.save() == mid && g.box().shown);  // mid-talk, the box with it
		std::vector<std::uint8_t> wrong = mid;
		// The phrase after the goods held, then 299's signature's mark and bytes.
		constexpr std::size_t kPhraseBytes = 16 + 1 + formats::signatureBytes + 1;
		wrong[wrong.size() - kPhraseBytes - 2] = 0xFF;  // the Battle Points held past 9999
		wrong[wrong.size() - kPhraseBytes - 1] = 0xFF;
		PT_CHECK(!g.load(wrong) && g.save() == mid);
	}
	{
		// A buffer that holds the player's name (command 205's mark) gives the box the name's codes when the message
		// is shown, and again when a state with it shown is loaded.
		apps::PlayOptions named = options;
		named.zone = 417;
		named.at = std::array<std::int32_t, 2>{5, 6};
		named.facing = sim::Facing::Up;
		named.scripts = {};
		named.scripts.buffers[2] = script::Text::PlayerName;
		// 209's and 828's marks: item 17's name from bank 392, and with its article from bank 393, letters only.
		named.scripts.buffers[3] = script::Text::ItemName;
		named.scripts.bufferValues[3] = 17;
		named.scripts.buffers[4] = script::Text::ItemWithArticle;
		named.scripts.bufferValues[4] = 17;
		named.scripts.buffers[5] = script::Text::PocketName;
		named.scripts.bufferValues[5] = 3;
		// 211's: TM01's move, 264 (script-commands/200-299.md, Command 211), from bank 647.
		named.scripts.buffers[6] = script::Text::MachineMove;
		named.scripts.bufferValues[6] = 328;
		// 207's, 220's and 213's: entry 1 of bank 553, species 387's name from bank 412, and 1024 in digits.
		named.scripts.buffers[0] = script::Text::OtherName;
		named.scripts.bufferValues[0] = 1;
		named.scripts.buffers[1] = script::Text::SpeciesName;
		named.scripts.bufferValues[1] = 387;
		named.scripts.buffers[7] = script::Text::Number;
		named.scripts.bufferValues[7] = 1024;
		const fs::Tree tree(image);
		auto banks = tree.archive("msgdata/pl_msg.narc");
		auto fonts = tree.archive("graphic/pl_font.narc");
		auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
		auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
		const auto letters = [&](std::uint16_t number, std::size_t entry = 17) {
			std::vector<std::uint16_t> out;
			auto file = banks ? banks->member(number) : std::unexpected(banks.error());
			auto bank = font && file ? formats::readBank(*file, font->glyphs.size()) : std::unexpected(rom::Error{"no bank"});
			PT_CHECK(bank && bank->size() > entry);
			for (const formats::Token &tk : bank && bank->size() > entry ? (*bank)[entry].tokens : std::vector<formats::Token>{}) {
				if (tk.kind == formats::Token::Kind::Character) {
					out.push_back(tk.code);
				}
			}
			return out;
		};
		const auto name = letters(392), withArticle = letters(393), pocket = letters(396, 3), move = letters(647, 264);
		const auto other = letters(553, 1), species = letters(412, 387);
		PT_CHECK(!other.empty() && species == (std::vector<std::uint16_t>{0x13E, 0x13F, 0x13C, 0x13E, 0x141, 0x133, 0x131}));
		PT_CHECK(!move.empty() && !pocket.empty() && !name.empty() && withArticle.size() > name.size() &&
				 std::equal(name.rbegin(), name.rend(), withArticle.rbegin()));
		named.playerName = apps::PlayOptions::filledName();
		named.playerName[0] = 0x12C;
		named.playerName[1] = 0x12D;
		auto game = apps::Game::create(image, named);
		PT_CHECK(game && (*game)->step({}, true).has_value());
		for (int k = 0; game && k < 60 && !(*game)->box().shown; ++k) {
			PT_CHECK((*game)->step({}).has_value());
		}
		const auto has = [&](const apps::Game &g) {
			apps::MessageBuffers expected;
			expected[2] = {0x12C, 0x12D};
			expected[3] = name;
			expected[4] = withArticle;
			expected[5] = pocket;
			expected[6] = move;
			expected[0] = other;
			expected[1] = species;
			expected[7] = {0x122, 0x121, 0x123, 0x125};
			return g.box().shown && g.box().buffers == expected;
		};
		PT_CHECK(game && has(**game));
		if (game) {
			const std::vector<std::uint8_t> bytes = (*game)->save();
			PT_CHECK((*game)->load(bytes).has_value() && has(**game));
		}
		// 214's mark: party member 0's nickname, up to its 0xFFFF.
		sim::battle::Battler member{};
		member.species = 387;
		member.nickname.fill(0xFFFF);
		member.nickname[0] = 0x12E;
		member.nickname[1] = 0x12F;
		named.party = {member};
		named.scripts.buffers[5] = script::Text::MemberName;
		named.scripts.bufferValues[5] = 0;
		auto withMember = apps::Game::create(image, named);
		PT_CHECK(withMember && (*withMember)->step({}, true).has_value());
		for (int k = 0; withMember && k < 60 && !(*withMember)->box().shown; ++k) {
			PT_CHECK((*withMember)->step({}).has_value());
		}
		PT_CHECK(withMember && (*withMember)->box().shown &&
				 (*withMember)->box().buffers[5] == (std::vector<std::uint16_t>{0x12E, 0x12F}));
	}
	options.rivalName = apps::PlayOptions::filledName();
	options.rivalName[0] = 0x131;
	options.rivalName[1] = 0x132;
	if (auto game = begin(412, 4, 7)) {
		apps::Game &g = **game;
		// Her first message, bank 555's message 0, has the game's 4 pages (tools/harness/message_pages.py).
		const fs::Tree tree(image);
		auto banks = tree.archive("msgdata/pl_msg.narc");
		auto fonts = tree.archive("graphic/pl_font.narc");
		auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
		auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
		auto bankFile = banks ? banks->member(555) : std::unexpected(banks.error());
		auto bank = font && bankFile ? formats::readBank(*bankFile, font->glyphs.size()) : std::unexpected(rom::Error{"no bank"});
		PT_CHECK(g.scripts().contexts.size() == 1 && g.scripts().contexts[0].messages == 555);
		PT_CHECK(bank && !bank->empty() && apps::pagesOf((*bank)[0]) == 4);
		for (int k = 0; k < 60 && !g.box().shown; ++k) {
			PT_CHECK(g.step({}).has_value());
		}
		apps::MessageBuffers rival;
		rival[1] = {0x131, 0x132};
		PT_CHECK(g.box().shown && g.box().shown->bank == 555 && g.box().shown->index == 0 && g.box().buffers == rival);
		int pages = 1;
		for (int k = 0; k < 3000 && !g.scripts().contexts.empty(); ++k) {
			const std::uint16_t page = g.box().page;
			PT_CHECK(g.step({}, k % 8 == 0).has_value());
			pages += g.box().page > page ? 1 : 0;
		}
		PT_CHECK(pages == 4 && g.scripts().contexts.empty() && !g.state().talking && g.scriptError().empty());
		PT_CHECK(walksAgain(g));
	}
	// A sign (look 91 at (176, 744) of zone 3; its script shows the board, then waits at 59 for a key): A, B or a
	// direction lets the player go, and a direction also walks away.
	const auto sign = [&](sim::FieldInput leave, bool confirm) {
		auto game = begin(3, 176, 745);
		if (!game) {
			return false;
		}
		apps::Game &g = **game;
		for (int k = 0, after = 0; k < 600 && after < 30; ++k) {
			PT_CHECK(g.step({}).has_value());
			after += g.box().shown && g.box().printed() ? 1 : 0;
		}
		const bool waiting = !g.scripts().contexts.empty() && g.box().shown && g.scriptError().empty();
		PT_CHECK(waiting);
		for (int k = 0; k < 30 && !g.scripts().contexts.empty(); ++k) {
			PT_CHECK(g.step(k == 0 ? leave : sim::FieldInput{}, k == 0 && confirm).has_value());
		}
		PT_CHECK(g.scripts().contexts.empty() && g.scriptError().empty());
		return waiting && walksAgain(g);
	};
	PT_CHECK(sign({.dz = 1}, false) && sign({}, true) && sign({.run = true}, false));
	std::printf("play_test: zone 3's sign: let go by a direction, A and B\n");
}

// Into Route 201's grass from the tile beside it (zone 342, harness.md's grass-jit.dst) with a field seed whose rate
// checks pass and whose slot draw gives slot 0: the step onto the grass starts a battle, the field waits while it runs,
// and when the wild Pokémon faints the field goes on from the same state with the party's HP and PP as the battle left
// them. Sweet Scent from the party menu on Route 201 (field-movement.md, From the party menu): on the grass its end
// starts a battle, on the tile beside it script 2028.
void sweetScent(const rom::Image &image) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.facing = sim::Facing::Right;
	sim::battle::Battler lead;
	lead.species = 387;
	lead.level = 6;
	lead.hp = lead.maxHp = 23;
	lead.moves = {33, 230, 0, 0};
	options.party = {lead};
	const auto ends = [&](std::int32_t x) {
		options.at = std::array<std::int32_t, 2>{x, 854};
		auto made = apps::Game::create(image, options);
		PT_CHECK(made.has_value());
		if (!made) {
			return std::pair{false, std::uint16_t{0}};
		}
		apps::Game &g = **made;
		g.pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u});
		PT_CHECK(g.checkUse(sim::PartyUse::SweetScent) == sim::UseCheck::Allowed);
		PT_CHECK(g.use(sim::PartyUse::SweetScent, 0).has_value());
		int frame = 1;
		for (; frame < sim::sweetScentFrames + 10 && !g.battle() && g.scripts().contexts.empty(); ++frame) {
			PT_CHECK(g.step({}).has_value());
		}
		PT_CHECK(frame - 1 == sim::sweetScentFrames);  // the frame of the last step
		return std::pair{g.battle().has_value(), g.scripts().contexts.empty() ? std::uint16_t{0} : g.scripts().number};
	};
	const auto grass = ends(116);
	PT_CHECK(grass.first && grass.second == 0);
	const auto path = ends(115);
	PT_CHECK(!path.first && path.second == sim::scentNothingScript);
}

// The Great Marsh's battle in play (O123), on Route 201's grass with the Marsh's flag set: the step's battle is the
// Marsh's with the visit's balls, each ball thrown comes back to the visit, and a catch counts in its record byte 7.
// With 2 balls the second catches, and with none left 8802 starts (field_marsh_end.py).
void marshBattle(const rom::Image &image, std::uint16_t balls) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	sim::battle::Battler lead;  // the level 6 Turtwig of grassToBattle
	lead.species = 387;
	lead.level = 6;
	lead.attack = 14;
	lead.defence = 13;
	lead.speed = 9;
	lead.spAttack = 11;
	lead.spDefence = 13;
	lead.hp = lead.maxHp = 23;
	lead.moves = {33, 110, 0, 0};
	lead.pp = {35, 40, 0, 0};
	options.party = {lead};
	PT_CHECK(script::setFlag(options.scripts, script::kMarshFlag, true));
	options.scripts.marsh.balls = balls;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made)
		return;
	apps::Game &g = **made;
	g.pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
	for (int frames = 0; frames < 60 && !g.battle(); ++frames)
		PT_CHECK(g.step({.dx = 1}));
	PT_CHECK(g.battle() && g.battle()->marsh && g.battle()->balls == balls);
	int thrown = 0;
	for (; thrown < balls && g.battle(); ++thrown) {
		auto t = g.choose({.kind = sim::wild::Choice::Kind::Ball});
		PT_CHECK(t && t->marsh && g.scripts().marsh.balls == t->marsh->balls);
		if (!t)
			return;
	}
	PT_CHECK(thrown == 2 && !g.battle() && g.scripts().marsh.balls == balls - thrown);
	PT_CHECK(g.wild().last == sim::wild::Outcome::Caught && g.scripts().marsh.record[script::kMarshCatches] == 1);
	const bool ending = g.scripts().marsh.balls == 0;
	PT_CHECK(!ending || (g.scripts().number == apps::kMarshNoBallsScript && !g.scripts().contexts.empty()));
}

// An egg at 0 with the cycle one step away (field-movement.md, Egg cycles): the step on Route 201 starts script 2031
// and counts record 0xB, with no encounter; the script's 428 hatches it with the player confirming each message.
void eggHatched(const rom::Image &image) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	sim::battle::Battler lead;
	lead.species = 393;
	lead.level = 6;
	lead.hp = lead.maxHp = 23;
	sim::battle::Battler egg;
	egg.species = 387;
	egg.level = sim::wild::kEggLevel;
	egg.hp = egg.maxHp = 11;
	egg.personality = 0xE66;
	egg.egg = true;
	options.party = {lead, egg};
	options.eggSteps = sim::eggs::kCycleSteps - 1;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made)
		return;
	apps::Game &g = **made;
	for (int frames = 0; frames < 60 && g.scripts().number != sim::eggs::kHatchScript; ++frames)
		PT_CHECK(g.step({.dx = 1}));
	PT_CHECK(g.scripts().number == sim::eggs::kHatchScript && !g.battle());
	PT_CHECK(g.scripts().records[sim::eggs::kHatchRecord] == 1);
	// 428 opens the scene and waits for it (field-menus.md, The hatch scene); closing it with a nickname hatches the
	// egg and names it.
	PT_CHECK(!g.closeHatch({}).has_value());
	for (int frames = 0; frames < 3000 && g.scripts().screen != script::Screen::Hatch; ++frames)
		PT_CHECK(g.step({}, frames % 8 == 0, false));
	PT_CHECK(g.scripts().screen == script::Screen::Hatch && g.wild().party[1].egg);
	constexpr std::size_t kNicknameRecord = 0x31;
	const std::vector<std::uint16_t> nickname{0x12B, 0x12C};  // AB (text.md, Characters)
	PT_CHECK(g.closeHatch(nickname).has_value());
	PT_CHECK(!g.scripts().screen && g.scripts().records[kNicknameRecord] == 1);
	for (int frames = 0; frames < 3000 && !g.scripts().contexts.empty(); ++frames)
		PT_CHECK(g.step({}, frames % 8 == 0, false));
	PT_CHECK(g.scripts().contexts.empty() && g.scriptError().empty());
	const sim::battle::Battler &hatched = g.wild().party[1];
	PT_CHECK(!hatched.egg && hatched.friendship == sim::eggs::kHatchedFriendship);
	PT_CHECK(hatched.nickname[0] == 0x12B && hatched.nickname[1] == 0x12C && hatched.nickname[2] == script::kNameEnd);
	constexpr std::size_t kTurtwigByte = (387 - 1) / 8, kTurtwigBit = (387 - 1) % 8;
	PT_CHECK(g.wild().dexCaught[kTurtwigByte] >> kTurtwigBit & 1);
	const auto k = std::ranges::find(g.wild().caught, egg.personality, &sim::wild::Catch::personality);
	PT_CHECK(k != g.wild().caught.end() && k->place != 0 && k->level == 0);
}

void grassToBattle(const rom::Image &image) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	sim::battle::Battler lead;  // a level 6 Turtwig as the save's (saves.md, Party entry)
	lead.species = 387;
	lead.level = 6;
	lead.attack = 14;
	lead.defence = 13;
	lead.speed = 9;
	lead.spAttack = 11;
	lead.spDefence = 13;
	lead.hp = lead.maxHp = 23;
	lead.moves = {33, 110, 0, 0};
	lead.pp = {35, 40, 0, 0};
	options.party = {lead};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		std::fprintf(stderr, "%s\n", made.error().message.c_str());
		return;
	}
	apps::Game &g = **made;
	g.pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
	int frames = 0;
	for (; frames < 60 && !g.battle(); ++frames) {
		PT_CHECK(g.step({.dx = 1}));
	}
	PT_CHECK(g.battle() && g.state().x == 116 && g.state().motion == sim::Motion::Stand);
	if (!g.battle()) {
		return;
	}
	const sim::FieldState field = g.state();
	const auto &enemy = g.battle()->battlers[1];
	PT_CHECK(enemy.species != 0 && enemy.level >= 2 &&
			 enemy.level <= 3 && g.battle()->battlers[0].types[0] != 0);
	PT_CHECK(g.step({.dx = 1}) && g.state() == field && g.battle());
	const auto bytes = g.save();
	PT_CHECK(g.load(bytes) && g.save() == bytes);
	// Running: away ends the battle ran, back on the same field; a failed try leaves the battle on. Then the saved
	// battle is taken back to fight it out.
	PT_CHECK(g.choose({.kind = sim::wild::Choice::Kind::Run}));
	PT_CHECK(g.battle() || (g.wild().last == sim::wild::Outcome::Ran && g.state() == field));
	PT_CHECK(g.load(bytes) && g.save() == bytes);
	int turns = 0;
	for (; turns < 30 && g.battle(); ++turns) {
		auto t = g.choose({});
		PT_CHECK(t.has_value());
		if (!t) {
			std::fprintf(stderr, "%s\n", t.error().message.c_str());
			return;
		}
	}
	PT_CHECK(!g.battle() && g.wild().last == sim::wild::Outcome::Won && g.state() == field);
	PT_CHECK(g.wild().party[0].pp[0] == 35 - turns && g.wild().party[0].hp > 0);
	PT_CHECK(g.step({.dx = 1}) && g.state().motion != sim::Motion::Stand);
	std::printf("play_test: into the grass, a battle with species %u, won in %d turn(s)\n", enemy.species, turns);

	// Lost (battle.md, Losing): the player wakes at home, the respawn of a new game, facing up, with 8 × level 6 less
	// money; flag 0x961 is cleared, variable 0x403F set to 0, and home's script (0x7E4) runs.
	apps::PlayOptions weak = options;
	weak.party[0].hp = 1;
	weak.party[0].attack = 1;
	weak.money = 3500;
	PT_CHECK(script::setFlag(weak.scripts, 0x961, true) && script::setVariable(weak.scripts, 0x403F, 7));
	auto losing = apps::Game::create(image, weak);
	PT_CHECK(losing.has_value());
	if (!losing) {
		return;
	}
	apps::Game &l = **losing;
	l.pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
	for (int i = 0; i < 60 && !l.battle(); ++i) {
		PT_CHECK(l.step({.dx = 1}));
	}
	std::uint32_t paid = 0;
	for (int i = 0; i < 30 && l.battle(); ++i) {
		auto turn = l.choose({});
		PT_CHECK(turn.has_value());
		if (!turn) {
			std::fprintf(stderr, "%s\n", turn.error().message.c_str());
			return;
		}
		paid = turn->moneyLost;
	}
	PT_CHECK(!l.battle() && l.wild().last == sim::wild::Outcome::Lost);
	PT_CHECK(l.state().zone == 414 && l.state().x == 8 && l.state().z == 8 && l.state().facing == sim::Facing::Up);
	// The white-out makes home's outside tile the escape location (field-movement.md, From the party menu).
	PT_CHECK(l.state().escape == (sim::Location{411, 116, 886, sim::Facing::Down}));
	PT_CHECK(paid == 48 && l.wild().money == 3500 - 48 && l.wild().respawn == sim::wild::homeRespawn);
	PT_CHECK(!*script::flag(l.scripts(), 0x961) && *script::variable(l.scripts(), 0x403F) == 0);
	PT_CHECK(!l.scripts().contexts.empty() && l.scripts().number == 0x7E4);
	int woke = 0;
	for (; woke < 3000 && !l.scripts().contexts.empty(); ++woke) {
		PT_CHECK(l.step({}, woke % 8 == 0));
	}
	std::printf("play_test: lost, woke in zone %u at (%d, %d); home's script %s after %d frames%s%s; HP %u\n",
	            l.state().zone, l.state().x, l.state().z, l.scripts().contexts.empty() ? "ended" : "still runs", woke,
	            l.scriptError().empty() ? "" : ", error: ", l.scriptError().c_str(), l.wild().party[0].hp);

	// With respawn id 2 the player wakes in the Pokémon Center of zone 420, whose script (0x7E5) heals the party.
	weak.respawn = 2;
	auto atCentre = apps::Game::create(image, weak);
	PT_CHECK(atCentre.has_value());
	if (!atCentre) {
		return;
	}
	apps::Game &c = **atCentre;
	c.pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
	for (int i = 0; i < 60 && !c.battle(); ++i) {
		PT_CHECK(c.step({.dx = 1}));
	}
	for (int i = 0; i < 30 && c.battle(); ++i) {
		PT_CHECK(c.choose({}));
	}
	PT_CHECK(c.state().zone == 420 && c.state().x == 8 && c.state().z == 6 && c.scripts().number == 0x7E5);
	PT_CHECK(c.wild().party[0].hp == 0 && c.wild().party[0].pp[0] < 35);
	int healed = 0;
	for (; healed < 6000 && !c.scripts().contexts.empty(); ++healed) {
		PT_CHECK(c.step({}, healed % 8 == 0));
	}
	PT_CHECK(c.scripts().contexts.empty() && c.scriptError().empty());
	PT_CHECK(c.wild().party[0].hp == c.wild().party[0].maxHp && c.wild().party[0].pp[0] == 35 &&
	         c.wild().party[0].pp[1] == 40);
	std::printf("play_test: lost, woke in zone 420; the Pokémon Center's script %s after %d frames%s%s; HP %u of %u\n",
	            c.scripts().contexts.empty() ? "ended" : "still runs", healed, c.scriptError().empty() ? "" : ", error: ",
	            c.scriptError().c_str(), c.wild().party[0].hp, c.wild().party[0].maxHp);

	// 235's white-out (script-commands/200-299.md, Command 235): the same wake as a lost battle's, with the party as it
	// is (the common script's 334 heals it) and no money taken.
	weak.scripts.whiteOut = true;
	weak.respawn = sim::wild::homeRespawn;
	auto scripted = apps::Game::create(image, weak);
	PT_CHECK(scripted.has_value());
	if (!scripted) {
		return;
	}
	apps::Game &w = **scripted;
	PT_CHECK(w.step({}));
	PT_CHECK(w.state().zone == 414 && w.state().x == 8 && w.state().z == 8 && w.scripts().number == 0x7E4);
	PT_CHECK(!w.scripts().whiteOut && w.wild().money == 3500 && w.wild().party[0].hp == 1);
	PT_CHECK(w.state().escape == (sim::Location{411, 116, 886, sim::Facing::Down}));
	weak.scripts.whiteOut = false;
	// 348's badges join the player's.
	weak.scripts.badgesGiven = 0x01;
	auto badged = apps::Game::create(image, weak);
	PT_CHECK(badged.has_value() && (*badged)->step({}) && (*badged)->wild().badges == 0x01 &&
			 (*badged)->scripts().badgesGiven == 0);
	weak.scripts.badgesGiven = 0;
	// 419's money leaves the player's, down to 0.
	for (const auto &[taken, left] : {std::pair{500u, 3000u}, std::pair{9000u, 0u}}) {
		weak.scripts.moneyTaken = taken;
		auto charged = apps::Game::create(image, weak);
		PT_CHECK(charged.has_value() && (*charged)->step({}) && (*charged)->wild().money == left &&
				 (*charged)->scripts().moneyTaken == 0);
	}
	weak.scripts.moneyTaken = 0;
	// 332's respawn becomes the player's.
	weak.scripts.respawnGiven = 9;
	auto respawned = apps::Game::create(image, weak);
	PT_CHECK(respawned.has_value() && (*respawned)->step({}) && (*respawned)->wild().respawn == 9 &&
			 (*respawned)->scripts().respawnGiven == 0);
	weak.scripts.respawnGiven = 0;

	// A script's request for a trainer's battle (as 229 makes): the battle begins at once, the field waits, and its end
	// gives the scripts the result and ends their wait. The trainer: the first single one with one Pokémon, no item,
	// and only moves of plain damage (effect 0), which the trainer AI plays; the enemy is held to its first move.
	auto world = sim::wild::readWorld(image);
	PT_CHECK(world.has_value());
	if (!world) {
		return;
	}
	std::uint16_t chosen = 0;
	for (std::uint16_t n = 1; n < world->battle.trainers.size() && chosen == 0; ++n) {
		auto party = sim::battle::trainerParty(n, world->battle);
		if (!party || party->size() != 1 || world->battle.trainers[n].battleKind != 0 || party->front().item != 0) {
			continue;
		}
		const auto &moves = party->front().moves;
		if (std::all_of(moves.begin(), moves.end(), [&](std::uint16_t m) {
				return m == 0 || (m < world->battle.moves.size() && world->battle.moves[m].effect == 0);
			})) {
			chosen = n;
		}
	}
	PT_CHECK(chosen != 0);
	options.scripts.battle = script::BattleRequest{.enemy1 = chosen};
	auto asked = apps::Game::create(image, options);
	PT_CHECK(asked.has_value());
	if (!asked) {
		return;
	}
	apps::Game &t = **asked;
	t.pin({.battleSeed = 0x310CFF19u});
	const sim::FieldState still = t.state();
	PT_CHECK(t.step({.dx = 1}) && t.battle() && t.battle()->kind == sim::battle::Kind::Trainer && t.state() == still);
	turns = 0;
	for (; turns < 60 && t.battle(); ++turns) {
		auto turn = t.choose({.enemySlot = 0});
		PT_CHECK(turn.has_value());
		if (!turn) {
			std::fprintf(stderr, "%s\n", turn.error().message.c_str());
			return;
		}
	}
	PT_CHECK(!t.battle() && !t.scripts().battle && t.scripts().battleResult == apps::battleResult(*t.wild().last));
	std::printf("play_test: trainer %u's battle from a script's request, result %u in %d turn(s)\n", chosen,
				t.scripts().battleResult, turns);
	// A script's gift (150): it joins the party on the next frame and the scripts learn it was added; with six in the
	// party it is dropped and they learn that.
	for (const std::size_t members : {std::size_t{1}, std::size_t{6}}) {
		apps::PlayOptions gifted = options;
		gifted.scripts = {};
		gifted.scripts.gift = script::Gift{396, 3, 0};
		gifted.party.assign(members, options.party.front());
		auto giving = apps::Game::create(image, gifted);
		PT_CHECK(giving.has_value());
		if (!giving) {
			return;
		}
		apps::Game &k = **giving;
		PT_CHECK(k.step({}).has_value() && !k.scripts().gift && k.scripts().giftAdded == (members == 1));
		PT_CHECK(k.wild().party.size() == (members == 1 ? 2u : 6u) && k.wild().party.back().species == (members == 1 ? 396 : options.party.front().species));
	}
}

// A battler as battle_walk.py prints it: species, types, level, the five stats, HP, maximum HP, moves, PP, stages.
bool readBattler(std::istringstream &in, sim::battle::Battler &b) {
	unsigned v[27];
	for (unsigned &x : v) {
		if (!(in >> x)) {
			return false;
		}
	}
	b.species = static_cast<std::uint16_t>(v[0]);
	b.types = {static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2])};
	b.level = static_cast<std::uint8_t>(v[3]);
	b.attack = static_cast<std::uint16_t>(v[4]);
	b.defence = static_cast<std::uint16_t>(v[5]);
	b.speed = static_cast<std::uint16_t>(v[6]);
	b.spAttack = static_cast<std::uint16_t>(v[7]);
	b.spDefence = static_cast<std::uint16_t>(v[8]);
	b.hp = static_cast<std::uint16_t>(v[9]);
	b.maxHp = static_cast<std::uint16_t>(v[10]);
	for (std::size_t i = 0; i < 4; ++i) {
		b.moves[i] = static_cast<std::uint16_t>(v[11 + i]);
		b.pp[i] = static_cast<std::uint8_t>(v[15 + i]);
	}
	for (std::size_t i = 0; i < 8; ++i) {
		b.stages[i] = static_cast<std::uint8_t>(v[19 + i]);
	}
	return true;
}

// What the game's battler shows of the engine's: the fields the walk records (not personality or IVs).
bool sameShown(sim::battle::Battler engine, const sim::battle::Battler &game) {
	engine.personality = game.personality;
	engine.ivs = game.ivs;
	return engine == game;
}

struct Walk {
	unsigned steps = 0;
	std::vector<std::uint32_t> seeds;
	struct Step {
		int x = 0, z = 0;
		unsigned steps = 0;
		bool battle = false;
	};
	std::vector<Step> walked;
	std::optional<std::uint32_t> battleSeed;
	std::array<sim::battle::Battler, 2> start{}, turn{};
};

std::vector<Walk> readWalks(const char *path) {
	std::ifstream file(path);
	std::vector<Walk> walks;
	std::string line;
	while (std::getline(file, line)) {
		std::istringstream in(line);
		std::string kind;
		in >> kind;
		if (kind == "walk") {
			Walk w;
			in >> w.steps;
			std::string seed;
			while (in >> seed) {
				w.seeds.push_back(static_cast<std::uint32_t>(std::stoul(seed, nullptr, 16)));
			}
			walks.push_back(w);
			continue;
		}
		if (walks.empty()) {
			PT_CHECK(!"a walk file line before its walk");
			return {};
		}
		Walk &w = walks.back();
		if (kind == "step") {
			Walk::Step st;
			int battle = 0;
			in >> st.x >> st.z >> st.steps >> battle;
			st.battle = battle == 1;
			w.walked.push_back(st);
		} else if (kind == "battle") {
			std::string seed;
			in >> seed;
			w.battleSeed = static_cast<std::uint32_t>(std::stoul(seed, nullptr, 16));
		} else if (kind == "start" || kind == "turn") {
			auto &pair = kind == "start" ? w.start : w.turn;
			PT_CHECK(readBattler(in, pair[0]) && readBattler(in, pair[1]));
		}
	}
	return walks;
}

// A double trainer's battle from a script's request, played to its end as pt_play plays it: trainer 112, the first of
// the ROM's double trainers with only moves and AI choices the engine plays (battle-doubles.md, Double battles: the
// ROM's trainers), against three Turtwigs; the first at 1 HP, so a member comes in for it.
void doublesThrough(const rom::Image &image) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	sim::battle::Battler member;
	member.species = 387;
	member.level = 30;
	member.attack = member.defence = member.spAttack = member.spDefence = 60;
	member.speed = 40;
	member.hp = member.maxHp = 90;
	member.moves = {33, 110, 0, 0};
	member.pp = {35, 40, 0, 0};
	options.party = {member, member, member};
	options.party[0].hp = 1;
	constexpr std::uint16_t trainer = 112;
	options.scripts.battle = script::BattleRequest{.enemy1 = trainer};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	g.pin({.battleSeed = 0x2468ACE0u});
	PT_CHECK(g.step({}) && g.doubles().has_value());
	int turns = 0, replaced = 0;
	for (; turns < 100 && g.doubles(); ++turns) {
		const auto &d = *g.doubles();
		if (d.replacing != 4) {
			const std::uint8_t in = 2;  // the one member not out
			PT_CHECK(g.replaceDouble(in));
			++replaced;
			continue;
		}
		const std::uint8_t foe = d.battlers[1].hp > 0 ? 1 : 3;
		auto turn = g.chooseDouble({sim::battle::Choice{0, foe}, sim::battle::Choice{0, foe}});
		PT_CHECK(turn.has_value());
		if (!turn) {
			std::fprintf(stderr, "play_test: trainer %u's double battle: %s\n", trainer, turn.error().message.c_str());
			return;
		}
	}
	PT_CHECK(!g.doubles() && g.wild().last == sim::wild::Outcome::Won && replaced == 1);
	PT_CHECK(g.scripts().battleResult == script::battleEnd::kWon && !g.scripts().battle);
	PT_CHECK(g.wild().party[0].hp == 0 && g.wild().party[2].hp > 0);
	std::printf("play_test: trainer %u's double battle played through: won in %d turns, %d member sent in\n", trainer,
	            turns, replaced);
}

void gamesWalks(const rom::Image &image) {
	const char *path = std::getenv("PT_WILD_WALK");
	if (path == nullptr) {
		std::printf("play_test: PT_WILD_WALK not set, the game's walks not replayed\n");
		return;
	}
	const std::vector<Walk> walks = readWalks(path);
	PT_CHECK(!walks.empty());
	if (walks.empty()) {
		return;
	}
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	sim::battle::Battler lead = walks[0].start[0];
	lead.types = {};
	options.party = {lead};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	const std::vector<std::uint8_t> fresh = g.save();
	int same = 0, steps = 0;
	for (const Walk &w : walks) {
		PT_CHECK(g.load(fresh));
		g.pin({.battleSeed = w.battleSeed, .steps = static_cast<std::uint8_t>(w.steps)});
		bool ok = w.walked.size() <= w.seeds.size();
		for (std::size_t i = 0; ok && i < w.walked.size(); ++i) {
			g.pin({.field = w.seeds[i]});
			const std::int32_t x = g.state().x;
			for (int f = 0; f < 60 && !g.battle() && !(g.state().x != x && g.state().motion == sim::Motion::Stand); ++f) {
				ok = ok && g.step({.dx = 1}).has_value();
			}
			const Walk::Step &want = w.walked[i];
			const bool stepOk = ok && g.wild().steps == want.steps && g.battle().has_value() == want.battle &&
								(want.battle || (g.state().x == want.x && g.state().z == want.z));
			if (ok && !stepOk) {
				std::fprintf(stderr, "walk %08x step %zu: engine at %d,%d counter %u battle %d; game %d,%d counter %u battle %d\n",
							 w.seeds[0], i, g.state().x, g.state().z, g.wild().steps, g.battle().has_value(), want.x,
							 want.z, want.steps, want.battle);
			}
			ok = stepOk;
			++steps;
		}
		if (ok && g.battle()) {
			ok = sameShown(g.battle()->battlers[0], w.start[0]) && sameShown(g.battle()->battlers[1], w.start[1]);
			if (!ok) {
				const auto &e = g.battle()->battlers[1];
				std::fprintf(stderr, "walk %08x start: engine enemy %u lv %u hp %u; game %u lv %u hp %u\n", w.seeds[0],
							 e.species, e.level, e.maxHp, w.start[1].species, w.start[1].level, w.start[1].maxHp);
			}
			auto turn = g.choose({});
			if (ok && !turn) {
				std::fprintf(stderr, "walk %08x turn: %s\n", w.seeds[0], turn.error().message.c_str());
			}
			ok = ok && turn.has_value();
			if (ok && g.battle()) {
				ok = sameShown(g.battle()->battlers[0], w.turn[0]) && sameShown(g.battle()->battlers[1], w.turn[1]);
				if (!ok) {
					std::fprintf(stderr, "walk %08x turn: engine hp %u %u; game %u %u\n", w.seeds[0],
								 g.battle()->battlers[0].hp, g.battle()->battlers[1].hp, w.turn[0].hp, w.turn[1].hp);
				}
			} else if (ok) {
				ok = g.wild().party[0].hp == w.turn[0].hp && g.wild().party[0].pp == w.turn[0].pp;
				if (!ok) {
					std::fprintf(stderr, "walk %08x turn ended the battle: party hp %u; game %u %u\n", w.seeds[0],
								 g.wild().party[0].hp, w.turn[0].hp, w.turn[1].hp);
				}
			}
		}
		PT_CHECK(ok);
		same += ok ? 1 : 0;
	}
	std::printf("play_test: %d of %zu of the game's walks the same (%d steps), battles and first turns\n", same,
				walks.size(), steps);
}

// The mart in play (shop-screen.md, In play): list 8's stock as tools/harness/script_shop.py read it, 327's by the
// badges, a purchase and a sale through the game, and the close that lets the script go on.
// A facing the pond in Twinleaf starts Surf's script (10004) only with badge 3 and a member who knows Surf
// (field-movement.md, Facing a field move's tile).
void fieldMoveStart(const rom::Image &image, apps::PlayOptions options) {
	options.zone = 411;
	options.at = std::array<std::int32_t, 2>{108, 890};
	options.facing = sim::Facing::Down;
	options.scripts = {};
	sim::battle::Battler member;
	member.species = 387;
	member.level = 30;
	member.hp = member.maxHp = 80;
	member.moves = {33, 57, 0, 0};
	const auto starts = [&](std::uint8_t badges, bool surfer) {
		options.badges = badges;
		member.moves[1] = surfer ? 57 : 0;
		options.party = {member};
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game) {
			return false;
		}
		PT_CHECK((*game)->step({}, true).has_value());
		return !(*game)->scripts().contexts.empty() && (*game)->scripts().number == 10004;
	};
	PT_CHECK(starts(1u << 3, true));
	PT_CHECK(!starts(1u << 3, false));
	PT_CHECK(!starts(0, true));
}

// Y in play (field-movement.md, The bicycle): with the Bicycle registered it gets on and off in Twinleaf; with nothing
// registered it shows bank 7 entry 99, which holds the player until it is out and A closes it; in the bedroom the
// check refuses with bank 213 entry 36 and the player stays on foot.
void registeredItem(const rom::Image &image, apps::PlayOptions options) {
	options.zone = 411;
	options.at = std::array<std::int32_t, 2>{105, 876};
	options.facing = sim::Facing::Down;
	options.scripts = {};
	options.registered = apps::kBicycle;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	apps::Game &g = **game;
	PT_CHECK(g.registered() == apps::kBicycle && g.pressItem().has_value() && g.state().ride == sim::Ride::Bike);
	PT_CHECK(g.pressItem().has_value() && g.state().ride == sim::Ride::Walk);
	g.setRegistered(0);
	PT_CHECK(g.pressItem().has_value() && g.scripts().fieldNote && g.box().shown == (script::Message{7, 99}));
	const auto z = g.state().z;
	constexpr sim::FieldInput down{0, 1, false};
	for (int k = 0; k < kPrintedFrames; ++k) {
		PT_CHECK(g.step(down).has_value());
	}
	PT_CHECK(g.state().z == z && g.scripts().fieldNote && g.box().out());
	PT_CHECK(g.step({}, true).has_value() && !g.scripts().fieldNote && !g.box().shown);
	for (int k = 0; k < 40; ++k) {
		PT_CHECK(g.step(down).has_value());
	}
	PT_CHECK(g.state().z > z);
	options.zone = 415;
	options.at = std::array<std::int32_t, 2>{4, 6};
	options.registered = apps::kBicycle;
	auto inside = apps::Game::create(image, options);
	PT_CHECK(inside.has_value());
	if (inside) {
		PT_CHECK((*inside)->pressItem().has_value() && (*inside)->state().ride == sim::Ride::Walk &&
				 (*inside)->box().shown == (script::Message{213, 36}));
	}
}

// Strength in play (field-movement.md, Strength): the boulder's own script, talked to with a member that knows
// Strength, sets flag 0x962, and holding down then pushes the boulder a tile.
void strengthPush(const rom::Image &image, apps::PlayOptions options) {
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 245;
	options.at = std::array<std::int32_t, 2>{41, 33};
	options.facing = sim::Facing::Down;
	options.scripts = {};
	options.badges = 0xFF;
	sim::battle::Battler member;
	member.species = 387;
	member.level = 30;
	member.hp = member.maxHp = 80;
	member.moves = {33, 70, 0, 0};
	options.party = {member};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	const auto first = std::ranges::find_if(g.state().people, [](const sim::Person &p) {
		return p.look == sim::boulderLook && p.x == 41 && p.z == 34;
	});
	PT_CHECK(first != g.state().people.end());
	if (first == g.state().people.end()) {
		return;
	}
	const std::uint16_t index = first->index;
	const auto boulder = [&] {
		return std::ranges::find_if(g.state().people, [&](const sim::Person &p) { return p.index == index; });
	};
	PT_CHECK(g.step({}, true).has_value());
	PT_CHECK(!g.scripts().contexts.empty());
	for (int k = 0; k < 2000 && !g.scripts().contexts.empty(); ++k) {
		PT_CHECK(g.step({}, k % 8 == 0).has_value());
	}
	PT_CHECK(g.scripts().contexts.empty() && g.scriptError().empty());
	PT_CHECK(script::flag(g.scripts(), sim::strengthFlag).value_or(false));
	int frames = 0;
	for (; frames < 200 && boulder()->z == 34; ++frames) {
		PT_CHECK(g.step({0, 1}).has_value());
	}
	PT_CHECK(boulder()->z == 35 && frames < 60);
}

void mart(const rom::Image &image, apps::PlayOptions options) {
	options.scripts.shop = script::Shop{false, 8};
	options.money = 1000;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	const std::vector<std::uint16_t> list8{17, 26, 25, 24, 28, 18, 22, 19, 20, 21, 27};
	PT_CHECK(g.shopStock() == list8);
	PT_CHECK(g.prices().size() > 17 && g.prices()[17] == 300);
	PT_CHECK(g.buy(17, 3) == false && g.wild().money == 100);
	PT_CHECK(sim::bag::count(g.wild().bag, g.itemPockets(), 17) == 3);
	PT_CHECK(!g.buy(17, 1) && g.wild().money == 100);
	PT_CHECK(g.sell(17, 2) == 300u && g.wild().money == 400);
	PT_CHECK(sim::bag::count(g.wild().bag, g.itemPockets(), 17) == 1);
	const std::vector<std::uint8_t> bytes = g.save();
	g.closeShop();
	PT_CHECK(!g.scripts().shop && !g.shopStock() && !g.buy(17, 1) && !g.sell(17, 1));
	PT_CHECK(g.load(bytes).has_value() && g.scripts().shop && g.wild().money == 400);

	options.scripts.shop = script::Shop{true, 0};
	for (const auto &[badges, size] : {std::pair<std::uint8_t, std::size_t>{0, 4}, {0b111, 13}, {0xFF, 19}}) {
		options.badges = badges;
		auto badged = apps::Game::create(image, options);
		PT_CHECK(badged && (*badged)->shopStock() && (*badged)->shopStock()->size() == size);
	}
}

// The starter screen's hand-off (script-commands/100-199.md, Commands 180 and 181): the pick goes to the scripts and
// closes the screen; with no screen open, or a cursor past 2, it is refused.
void starterPick(const rom::Image &image, apps::PlayOptions options) {
	auto shut = apps::Game::create(image, options);
	PT_CHECK(shut && !(*shut)->chooseStarter(0));
	options.scripts.starterScreen = true;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	PT_CHECK(!g.chooseStarter(3) && g.scripts().starterScreen);
	PT_CHECK(g.chooseStarter(1).has_value() && !g.scripts().starterScreen && g.scripts().starterPick == 390);
}

// 553's trade, from play: the swap on the step that sees it, the demo's frames until kTradeFrames or its exit; 677's
// party screen closed with a member or none (script-commands/500-599.md, Commands 550-554).
void tradeFromPlay(const rom::Image &image, apps::PlayOptions options) {
	sim::battle::Battler lead;
	lead.species = 66;
	lead.level = 12;
	lead.hp = lead.maxHp = 34;
	lead.moves = {2, 0, 0, 0};
	options.party = {lead};
	options.scripts.partyScreen = true;
	script::TradeDemo asked;
	asked.trade = 0;
	asked.slot = 0;
	options.scripts.tradeDemo = asked;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	PT_CHECK(!g.choosePartyMember(1) && g.scripts().partyScreen);
	PT_CHECK(g.choosePartyMember(0).has_value() && g.scripts().partyPick == 0 && !g.choosePartyMember(0));
	PT_CHECK(g.step({}).has_value());
	const auto &demo = g.scripts().tradeDemo;
	PT_CHECK(demo && demo->made && demo->given == 66 && demo->received == 63 && demo->frames == 0);
	PT_CHECK(demo && !demo->nickname.empty() && !demo->trainerName.empty());
	PT_CHECK(g.wild().party.size() == 1 && g.wild().party[0].species == 63 && g.wild().party[0].level == 12);
	int steps = 1;
	for (; g.scripts().tradeDemo && steps < script::kTradeFrames + 10; ++steps) {
		PT_CHECK(g.step({}).has_value());
	}
	PT_CHECK(steps == script::kTradeFrames);  // 553's step and the 2928 after it: the script goes on at the next
	// A slot past the party is refused.
	options.scripts.partyScreen = false;
	options.scripts.tradeDemo->slot = 2;
	auto past = apps::Game::create(image, options);
	PT_CHECK(past && !(*past)->step({}));
}

// Oreburgh's trader (zone 54, person 1, script file 60 entry 1; script-commands/500-599.md, Commands 550-554), end to
// end: the talk, YES, the party pick, the species check against 552's, the swap and its frames, flag 0x85, and the
// thanks; with a Pokémon the trainer does not want, no trade.
void oreburghTrade(const rom::Image &image, apps::PlayOptions options) {
	constexpr std::uint16_t kTraded = 0x85, kWanted = 66, kReceived = 63;
	const auto talk = [&](std::uint16_t species) {
		sim::battle::Battler member;
		member.species = species;
		member.level = 12;
		member.hp = member.maxHp = 36;
		member.moves = {2, 0, 0, 0};
		options.party = {member};
		options.zone = 54;
		options.at = std::array<std::int32_t, 2>{11, 8};
		options.facing = sim::Facing::Up;
		options.scripts = {};
		auto made = apps::Game::create(image, options);
		PT_CHECK(made.has_value());
		if (!made) {
			return std::tuple{false, false, std::uint16_t{0}};
		}
		apps::Game &g = **made;
		PT_CHECK(g.step({}, true).has_value() && g.state().talking.has_value());
		bool picked = false, demo = false;
		for (int k = 0; k < 6000 && !g.scripts().contexts.empty(); ++k) {
			if (g.scripts().partyScreen) {
				PT_CHECK(g.choosePartyMember(0).has_value());
				picked = true;
			}
			demo = demo || g.scripts().tradeDemo.has_value();
			PT_CHECK(g.step({}, k % 8 == 0).has_value());
		}
		const auto traded = script::flag(g.scripts(), kTraded);
		PT_CHECK(picked && g.scripts().contexts.empty() && traded && g.scriptError().empty());
		PT_CHECK(g.wild().party.size() == 1 && g.wild().party[0].level == 12 && !g.scripts().trade);
		return std::tuple{demo, traded && *traded, g.wild().party[0].species};
	};
	PT_CHECK(talk(kWanted) == std::tuple(true, true, kReceived));
	PT_CHECK(talk(387) == std::tuple(false, false, std::uint16_t{387}));
}

// 187's naming screen in play: the field menus open it for the member the script names and give its name back once;
// Game::nameMember answers the script, and a name with a letter becomes the member's nickname, saved with the
// IV word's bit 31 set, clear again when it is the species' name (script-commands/100-199.md, Command 187).
void namesMember(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank)
		return;
	formats::Save s = *blank;
	s.zone = 342;
	s.x = 115;
	s.y = 854;
	s.name.fill(0xFFFF);
	s.trainerId = 0xC8CE7175;
	formats::PartyMember m;
	m.personality = 0x8F5A81AF;
	m.section(0)[0] = 387 & 0xFF;
	m.section(0)[1] = 387 >> 8;
	for (std::size_t i = 0; i < 4; ++i)
		m.section(0)[4 + i] = static_cast<std::uint8_t>(0xC8CE7175u >> 8 * i);
	m.section(1)[0] = 33;
	m.battle[4] = 6;
	m.battle[6] = m.battle[8] = 20;
	s.party = {m};
	auto file = formats::writeSave(blankChip(), s);
	auto save = file ? formats::readSave(*file) : blank;
	PT_CHECK(file && save);
	if (!file || !save)
		return;
	const fs::Tree tree(image);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(menus.has_value());
	const auto named = [&](const std::vector<std::uint16_t> &letters) -> std::optional<formats::PartyMember> {
		apps::PlayOptions o = base;
		PT_CHECK(apps::startFromSave(*save, o).has_value());
		o.saveFile = *file;
		o.scripts.naming = script::Naming{0};
		auto game = apps::Game::create(image, o);
		PT_CHECK(game.has_value());
		if (!game || !menus)
			return std::nullopt;
		PT_CHECK(!menus->naming() && menus->step(**game, {}) && menus->naming());
		PT_CHECK(menus->naming()->length == script::kNicknameLength && menus->naming()->emptyKeeps);
		// The screen takes keys from kNamingKeysFrom frames after 187 (script-commands/100-199.md, Command 187).
		for (std::uint32_t f = 1; f <= apps::kNamingKeysFrom; ++f)
			PT_CHECK(menus->step(**game, {}));
		for (const std::uint16_t c : letters)
			menus->type(c);
		input::Actions start, ok;
		start.set(static_cast<std::size_t>(input::Action::Menu));
		ok.set(static_cast<std::size_t>(input::Action::Confirm));
		// The first press only shows the cursor, unless a letter was typed.
		PT_CHECK(menus->step(**game, start) && menus->step(**game, start) && menus->step(**game, ok) && !menus->naming());
		auto name = menus->takeName();
		PT_CHECK(name && *name == letters && !menus->takeName());
		PT_CHECK(name && (*game)->nameMember(*name).has_value() && !(*game)->nameMember({}));
		const auto &n = (*game)->scripts().naming;
		PT_CHECK(n && n->closed && n->written == !letters.empty());
		auto out = (*game)->saveBytes();
		auto back = out ? formats::readSave(*out) : std::unexpected(out.error());
		PT_CHECK(back && back->party.size() == 1);
		if (!back || back->party.empty())
			return std::nullopt;
		return back->party[0];
	};
	const auto bit = [](const formats::PartyMember &p) { return (p.section(1)[0x13] & 0x80) != 0; };
	if (auto kept = named({})) {
		PT_CHECK(kept->nickname() == m.nickname() && !bit(*kept));
	}
	if (auto given = named({0x12B, 0x12C})) {  // synthetic codes
		const auto c = given->nickname();
		PT_CHECK(c[0] == 0x12B && c[1] == 0x12C && c[2] == script::kNameEnd && c[3] == 0 && bit(*given));
	}
}

// 782's phrase screen in play: the field menus open it with the save's phrase and its unlocked words; quitting
// leaves 782's variable 0 and the phrase as it was, CONFIRM writes 1 and keeps the words, saved back with section 34
// (field-menus.md, The phrase screen).
void phraseServed(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank)
		return;
	formats::Save s = *blank;
	s.zone = 342;
	s.x = 115;
	s.y = 854;
	s.name.fill(0xFFFF);
	s.trainerId = 0xC8CE7175;
	formats::PartyMember m;
	m.personality = 0x8F5A81AF;
	m.section(0)[0] = 387 & 0xFF;
	m.section(0)[1] = 387 >> 8;
	for (std::size_t i = 0; i < 4; ++i)
		m.section(0)[4 + i] = static_cast<std::uint8_t>(0xC8CE7175u >> 8 * i);
	m.section(1)[0] = 33;
	m.battle[4] = 6;
	m.battle[6] = m.battle[8] = 20;
	s.party = {m};
	constexpr std::uint16_t kFirstWord = 1281, kThirdStatus = 1058, kVariable = 0x8004;
	s.phrase = {apps::kPhraseKind, 0, kFirstWord, apps::kNoPhraseWord};
	s.greetingsUnlocked = 0x3F;  // every greeting
	s.trendyUnlocked = 1;
	auto file = formats::writeSave(blankChip(), s);
	auto save = file ? formats::readSave(*file) : blank;
	PT_CHECK(file && save);
	if (!file || !save)
		return;
	const fs::Tree tree(image);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(menus.has_value());
	const auto press = [](input::Action a) {
		input::Actions out;
		out.set(static_cast<std::size_t>(a));
		return out;
	};
	// Opens the screen as 782 V leaves the scripts, then presses `keys` 40 frames apart.
	// The save written after, and 782's variable.
	const auto served = [&](const std::vector<input::Action> &keys)
		-> std::optional<std::pair<formats::Save, std::uint16_t>> {
		apps::PlayOptions o = base;
		PT_CHECK(apps::startFromSave(*save, o).has_value());
		o.saveFile = *file;
		o.scripts.screen = script::Screen::Phrase;
		o.scripts.screenVariable = kVariable;
		auto game = apps::Game::create(image, o);
		PT_CHECK(game.has_value());
		if (!game || !menus)
			return std::nullopt;
		std::vector<std::string> errors;
		PT_CHECK(apps::stepMenusInPlay(*menus, **game, {}, {}, errors) && menus->phrase());
		if (!menus->phrase())
			return std::nullopt;
		const apps::PhraseView &view = menus->phrase()->view;
		PT_CHECK(view.words[0] == kFirstWord && view.words[1] == apps::kNoPhraseWord && view.locks.greetings == 0x3F);
		PT_CHECK(view.groups[7] && view.groups[10] && !view.groups[0]);
		constexpr int kGap = 40;
		for (const input::Action k : keys) {
			for (int f = 0; f < kGap; ++f)  // the menus step the field again once the screen has closed
				(void)apps::stepMenusInPlay(*menus, **game, f == 0 ? press(k) : input::Actions{}, {}, errors);
		}
		PT_CHECK(errors.empty() && !menus->phrase() && !(*game)->scripts().screen);
		PT_CHECK(!(*game)->closePhrase(std::nullopt));  // closed already
		auto out = (*game)->saveBytes();
		auto back = out ? formats::readSave(*out) : std::unexpected(out.error());
		PT_CHECK(back.has_value());
		const auto v = script::variable((*game)->scripts(), kVariable);
		PT_CHECK(v.has_value());
		if (!back || !v)
			return std::nullopt;
		return std::pair{*back, *v};
	};
	using input::Action;
	if (const auto quit = served({Action::Cancel, Action::Up, Action::Confirm})) {
		PT_CHECK(quit->second == 0 && quit->first.phrase == s.phrase && quit->first.greetingsUnlocked == 0x3F);
	}
	// STATUS's third word in the first slot, then CONFIRM and YES to its question.
	if (const auto kept = served({Action::Confirm, Action::Down, Action::Right, Action::Confirm, Action::Down,
								  Action::Confirm, Action::Down, Action::Confirm, Action::Confirm})) {
		PT_CHECK(kept->second == 1 && kept->first.phrase[2] == kThirdStatus);
		PT_CHECK(kept->first.phrase[3] == apps::kNoPhraseWord && kept->first.trendyUnlocked == 1);
	}
}

// 299's autograph screen served from a save by the PC's pen: a stroke with Confirm held, DONE by Menu, the pen to YES
// and Confirm. The save written after holds the canvas as the signature, and record 0x72 counts one; the game's
// state keeps it.
void autographServed(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank)
		return;
	formats::Save s = *blank;
	s.zone = 342;
	s.x = 115;
	s.y = 854;
	s.name.fill(0xFFFF);
	auto file = formats::writeSave(blankChip(), s);
	auto save = file ? formats::readSave(*file) : blank;
	PT_CHECK(file && save);
	if (!file || !save)
		return;
	const fs::Tree tree(image);
	auto menus = apps::FieldMenus::create(tree);
	apps::PlayOptions o = base;
	PT_CHECK(apps::startFromSave(*save, o).has_value());
	o.saveFile = *file;
	o.scripts.screen = script::Screen::Autograph;
	auto game = apps::Game::create(image, o);
	PT_CHECK(menus && game);
	if (!menus || !game)
		return;
	const auto actions = [](std::initializer_list<input::Action> list) {
		input::Actions out;
		for (const input::Action a : list)
			out.set(static_cast<std::size_t>(a));
		return out;
	};
	using input::Action;
	std::vector<std::string> errors;
	const auto frames = [&](int n, const input::Actions &pressed, const input::Actions &held) {
		for (int f = 0; f < n; ++f)
			(void)apps::stepMenusInPlay(*menus, **game, f == 0 ? pressed : input::Actions{}, held, errors);
	};
	frames(1, {}, {});
	PT_CHECK(menus->autograph().has_value());
	frames(static_cast<int>(apps::kAutographOpenFrames), {}, {});
	frames(10, {}, actions({Action::Right, Action::Confirm}));  // a stroke 20 pixels long
	frames(1, {}, {});
	frames(80, actions({Action::Menu}), {});  // DONE, and entry 10 printed
	PT_CHECK(menus->autograph() && menus->autograph()->stage == apps::AutographStage::Asking);
	frames(20, {}, actions({Action::Up}));     // the pen from (148, 104) to YES at (224, 64)
	frames(38, {}, actions({Action::Right}));
	frames(2, {}, actions({Action::Confirm}));
	frames(80, {}, {});
	PT_CHECK(errors.empty() && !menus->autograph() && !(*game)->scripts().screen);
	PT_CHECK((*game)->scripts().records[0x72] == 1);
	auto out = (*game)->saveBytes();
	auto back = out ? formats::readSave(*out) : std::unexpected(out.error());
	PT_CHECK(back.has_value());
	if (!back)
		return;
	const auto signature = std::span(back->cardCase).subspan(formats::signatureAt, formats::signatureBytes);
	PT_CHECK(std::ranges::count_if(signature, [](std::uint8_t b) { return b != 0; }) > 0);
	// The game's state keeps the signature: saved again after a load, the same.
	auto again = apps::Game::create(image, o);
	PT_CHECK(again && (*again)->load((*game)->save()).has_value());
	auto out2 = again ? (*again)->saveBytes() : std::unexpected(rom::Error{"no game"});
	PT_CHECK(out2 && out && *out2 == *out);
}

// Oreburgh's trade from a save, then saved: friendship read from the save (A +0x0C), and the traded Pokémon's entry as
// trade.md, The swap, has it.
void oreburghTradeSaved(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank)
		return;
	formats::Save s = *blank;
	s.zone = 54;
	s.x = 11;
	s.y = 8;
	s.facing = 0;  // up, at the trader
	s.name.fill(0xFFFF);
	s.trainerId = 0xC8CE7175;
	formats::PartyMember m;
	m.personality = 0x8F5A81AF;
	m.section(0)[0] = 66;  // Machop, the species trade 0 wants
	for (std::size_t i = 0; i < 4; ++i)
		m.section(0)[4 + i] = static_cast<std::uint8_t>(0xC8CE7175u >> 8 * i);
	m.section(0)[0x0C] = 123;  // friendship
	m.section(1)[0] = 2;
	m.section(1)[8] = 25;
	m.battle[4] = 12;
	m.battle[6] = 36;
	m.battle[8] = 36;
	s.party = {m};
	auto file = formats::writeSave(blankChip(), s);
	auto save = file ? formats::readSave(*file) : std::unexpected(file.error());
	PT_CHECK(save.has_value());
	if (!save)
		return;
	apps::PlayOptions options = base;
	PT_CHECK(apps::startFromSave(*save, options).has_value() && options.party.size() == 1 &&
			 options.party[0].friendship == 123);
	options.saveFile = *file;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made)
		return;
	apps::Game &g = **made;
	PT_CHECK(g.step({}, true).has_value() && g.state().talking.has_value());
	for (int k = 0; k < 6000 && !g.scripts().contexts.empty(); ++k) {
		if (g.scripts().partyScreen) {
			PT_CHECK(g.choosePartyMember(0).has_value());
		}
		PT_CHECK(g.step({}, k % 8 == 0).has_value());
	}
	PT_CHECK(g.wild().party.size() == 1 && g.wild().party[0].species == 63 && g.wild().traded.size() == 1);
	auto written = g.saveBytes();
	auto back = written ? formats::readSave(*written) : std::unexpected(written.error());
	PT_CHECK(back && back->party.size() == 1);
	if (!back || back->party.empty()) {
		std::fprintf(stderr, "play_test: %s\n", back ? "no party" : back.error().message.c_str());
		return;
	}
	const formats::PartyMember &e = back->party[0];
	const sim::trade::Traded &t = g.wild().traded[0];
	const auto u16 = [](const std::array<std::uint8_t, 32> &sec, std::size_t at) {
		return static_cast<std::uint16_t>(sec[at] | sec[at + 1] << 8);
	};
	PT_CHECK(e.species() == 63 && e.personality == t.personality && e.level() == 12);
	PT_CHECK(u16(e.section(0), 2) == g.wild().party[0].item && e.section(0)[0x0F] == t.language);
	PT_CHECK(e.section(0)[0x0C] == g.wild().party[0].friendship);
	PT_CHECK(std::ranges::equal(std::span(e.section(0)).subspan(0x16, 5), t.contest));
	PT_CHECK((e.section(1)[0x13] & 0x80) != 0 && u16(e.section(1), 0x1E) == sim::trade::kMetPlace);
	PT_CHECK(e.nickname() == g.wild().party[0].nickname);
	for (std::size_t i = 0; i < t.trainerName.size(); ++i)
		PT_CHECK(u16(e.section(3), 2 * i) == t.trainerName[i]);
	PT_CHECK(u16(e.section(3), 0x18) == sim::trade::kMetPlace && e.section(3)[0x1B] == 4 && e.section(3)[0x1D] == 0);
	PT_CHECK(e.section(3)[0x1C] == ((t.level & 0x7F) | (t.trainerGender ? 0x80 : 0)) && t.trainerGender == 1);
}

// Floaroma's friendship checker (zone 443, person 3, script file 1088 entry 4; script-commands/500-599.md, Commands 583
// and 441): 583 then 441 on the party, compared with 150 and 50; 160, 60 and 10 each give their own message.
void friendshipChecker(const rom::Image &image, apps::PlayOptions options) {
	const auto heard = [&](std::uint8_t friendship) {
		sim::battle::Battler lead;
		lead.species = 387;
		lead.level = 10;
		lead.hp = lead.maxHp = 30;
		lead.moves = {33, 0, 0, 0};
		lead.friendship = friendship;
		options.party = {lead};
		options.zone = 443;
		options.at = std::array<std::int32_t, 2>{3, 9};
		options.facing = sim::Facing::Up;
		options.scripts = {};
		std::vector<std::uint16_t> messages;
		auto made = apps::Game::create(image, options);
		PT_CHECK(made.has_value());
		if (!made)
			return messages;
		apps::Game &g = **made;
		PT_CHECK(g.step({}, true).has_value() && g.state().talking.has_value());
		for (int k = 0; k < 2000 && !g.scripts().contexts.empty(); ++k) {
			const auto &m = g.scripts().message;
			if (m && (messages.empty() || messages.back() != m->index))
				messages.push_back(m->index);
			PT_CHECK(g.step({}, k % 8 == 0).has_value());
		}
		PT_CHECK(g.scripts().contexts.empty() && g.scriptError().empty());
		return messages;
	};
	const auto high = heard(160), mid = heard(60), low = heard(10);
	PT_CHECK(!high.empty() && high != mid && mid != low && high != low);
	PT_CHECK(heard(150) == high && heard(50) == mid);
}

// The Valley Windworks' Drifloon (zone 200, person 4, script file 216 entry 6; script-commands/700-799.md, Command
// 701), end to end: the talk, 701's wild battle with Drifloon at level 15, the run away, then 236 and flag 0xAA8.
void windworksDrifloon(const rom::Image &image, apps::PlayOptions options) {
	constexpr std::uint16_t kDrifloon = 425, kBeaten = 0xAA8;
	constexpr std::uint8_t kLevel = 15;
	sim::battle::Battler lead;
	lead.species = 387;
	lead.level = 20;
	lead.hp = lead.maxHp = 60;
	lead.speed = 200;  // away at the first try
	lead.moves = {33, 0, 0, 0};
	options.party = {lead};
	options.zone = 200;
	// The zone's entry script shows Drifloon on a Friday once variable 0x4089 is 2 (script-commands/500-599.md, Command
	// 564).
	constexpr std::uint16_t kWindworksVariable = 0x4089, kWindworksDone = 2;
	options.date = {26, 1, 2};
	options.at = std::array<std::int32_t, 2>{241, 661};
	options.facing = sim::Facing::Up;
	options.scripts = {};
	PT_CHECK(script::setVariable(options.scripts, kWindworksVariable, kWindworksDone).has_value());
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	PT_CHECK(g.step({}, true).has_value() && g.state().talking.has_value());
	for (int k = 0; k < 600 && !g.battle() && !g.scripts().contexts.empty(); ++k) {
		PT_CHECK(g.step({}, k % 8 == 0).has_value());
	}
	PT_CHECK(g.battle().has_value() && g.scripts().battle && g.scripts().battle->wildSpecies == kDrifloon);
	if (!g.battle()) {
		std::fprintf(stderr, "play_test: %s\n", g.scriptError().c_str());
		return;
	}
	PT_CHECK(g.battle()->kind == sim::battle::Kind::Wild && g.battle()->battlers[1].species == kDrifloon &&
			 g.battle()->battlers[1].level == kLevel);
	for (int tries = 0; tries < 10 && g.battle(); ++tries) {
		PT_CHECK(g.choose({.kind = sim::wild::Choice::Kind::Run}).has_value());
	}
	PT_CHECK(!g.battle() && g.wild().last == sim::wild::Outcome::Ran && !g.scripts().battle);
	for (int k = 0; k < 600 && !g.scripts().contexts.empty(); ++k) {
		PT_CHECK(g.step({}, k % 8 == 0).has_value());
	}
	const auto beaten = script::flag(g.scripts(), kBeaten);
	PT_CHECK(g.scripts().contexts.empty() && beaten && *beaten && g.scriptError().empty());
}

// 808's forms in play (script-commands/800-899.md, Command 808; saves.md, Forms): the harness's level-5 Giratina takes
// Origin at the next step, with its stats and ability, and 808's request is cleared.
void giratinaFormed(const rom::Image &image, apps::PlayOptions options) {
	auto data = sim::battle::readData(image);
	PT_CHECK(data.has_value());
	if (!data) {
		return;
	}
	auto giratina = sim::battle::fixedPokemon(487, 5, 0xD9E2A6AC, 0x0A818BD9, *data);
	PT_CHECK(giratina.has_value());
	if (!giratina) {
		return;
	}
	options.party = {*giratina};
	options.scripts = {};
	options.scripts.giratinaForms = script::GiratinaForms::Other;
	auto g = apps::Game::create(image, options);
	PT_CHECK(g.has_value());
	if (!g) {
		return;
	}
	PT_CHECK((*g)->step({}).has_value());
	const sim::battle::Battler &b = (*g)->wild().party.front();
	PT_CHECK(!(*g)->scripts().giratinaForms && b.form == 1 && b.ability == 26 && b.attack == 19 && b.spDefence == 15);
}

// A zone's level scripts (field-movement.md, Level scripts): the Valley Windworks' entry script places Drifloon on a
// Friday only, before its people are placed; Sandgem's row (variable 0x4071 at 1) starts script 3 on the first idle
// frame, and with the variable 0 nothing starts; the Sunyshore Gym's sets its walkways up.
void levelScripts(const rom::Image &image, apps::PlayOptions options) {
	constexpr std::uint16_t kDrifloonPerson = 4, kWindworksVariable = 0x4089, kWindworksDone = 2;
	options.scripts = {};
	PT_CHECK(script::setVariable(options.scripts, kWindworksVariable, kWindworksDone).has_value());
	options.zone = 200;
	options.at = std::array<std::int32_t, 2>{241, 661};
	constexpr std::uint8_t kThursday = 1, kFriday = 2;  // of January 2026
	for (const auto &[day, shown] : {std::pair{kThursday, false}, std::pair{kFriday, true}}) {
		options.date = {26, 1, day};
		auto g = apps::Game::create(image, options);
		PT_CHECK(g.has_value());
		if (g) {
			const auto &people = (*g)->state().people;
			PT_CHECK(std::ranges::contains(people, kDrifloonPerson, &sim::Person::id) == shown);
		}
	}
	constexpr std::uint16_t kRowZone = 418, kRowVariable = 0x4071, kRowScript = 3;
	options.zone = kRowZone;
	options.at.reset();
	for (const std::uint16_t value : {std::uint16_t{0}, std::uint16_t{1}}) {
		options.scripts = {};
		PT_CHECK(script::setVariable(options.scripts, kRowVariable, value).has_value());
		auto g = apps::Game::create(image, options);
		PT_CHECK(g && (*g)->scripts().contexts.empty());
		if (!g) {
			continue;
		}
		PT_CHECK((*g)->step({}).has_value());
		const bool started = !(*g)->scripts().contexts.empty();
		PT_CHECK(started == (value == 1) && (!started || (*g)->scripts().number == kRowScript));
		PT_CHECK((*g)->scriptError().empty());
	}
	// The Sunyshore Gym's entry script (373) sets its walkways up (script-commands/300-399.md, Commands 373 and 374).
	constexpr std::uint16_t kGymZone = 154;
	options.zone = kGymZone;
	options.scripts = {};
	auto gym = apps::Game::create(image, options);
	PT_CHECK(gym && (*gym)->scripts().walkways.has_value() && (*gym)->scriptError().empty());
	std::printf("play_test: level scripts: Drifloon by the weekday, zone %u's row starting script %u\n", kRowZone,
				kRowScript);
}

// The opening's first battle, end to end: Route 201's briefcase (zone 342's person 12, script 13), the starter screen,
// the starter given by 150, the rival's battle by 293, and what its script does after a win or a loss
// (script-commands/200-299.md, Command 293; battle.md, Losing).
void opening(const rom::Image &image, apps::PlayOptions options) {
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{113, 854};
	options.facing = sim::Facing::Left;
	options.scripts = {};
	options.money = 3000;
	options.playerName = apps::PlayOptions::filledName();
	options.playerName[0] = 0x12C;
	options.rivalName = apps::PlayOptions::filledName();
	options.rivalName[0] = 0x131;
	PT_CHECK(script::setVariable(options.scripts, 0x4086, 1).has_value());
	struct Run {
		bool screen = false;
		std::uint16_t trainer = 0, foe = 0;
		int turns = 0;
		std::optional<sim::wild::Outcome> last;
		std::uint16_t zone = 0;
		std::uint32_t money = 0;
		std::vector<sim::battle::Battler> party;
		std::string error;
		bool ended = false;
	};
	// Picks starter `cursor`, uses move slot `slot` every turn, and presses A every eighth frame until the scripts end.
	const auto run = [&](std::uint8_t cursor, std::uint8_t slot, std::uint32_t seed = 0x2468ACE0u) {
		Run out;
		auto made = apps::Game::create(image, options);
		if (!made) {
			out.error = made.error().message;
			return out;
		}
		apps::Game &g = **made;
		g.pin({.field = 0x12345678u, .battleSeed = seed});
		for (int k = 0; k < 6000 && out.error.empty(); ++k) {
			if (g.scripts().starterScreen) {
				out.screen = true;
				if (auto r = g.chooseStarter(cursor); !r) {
					out.error = r.error().message;
				}
			} else if (g.battle()) {
				out.trainer = g.wild().trainer;
				out.foe = g.battle()->battlers[1].species;
				++out.turns;
				if (auto t = g.choose({.slot = slot}); !t) {
					out.error = t.error().message;
				}
			} else if (auto r = g.step({}, k % 8 == 0); !r || !g.scriptError().empty()) {
				out.error = r ? g.scriptError() : r.error().message;
			} else if (k > 0 && g.scripts().contexts.empty()) {
				out.ended = true;
				break;
			}
		}
		out.last = g.wild().last;
		out.zone = g.state().zone;
		out.money = g.wild().money;
		out.party = g.wild().party;
		return out;
	};
	const Run won = run(0, 0);
	std::printf("play_test: the opening won: %s trainer %u, foe %u, %d turns, zone %u, money %u%s%s\n",
	            won.screen ? "starter screen," : "no starter screen,", won.trainer, won.foe, won.turns, won.zone, won.money,
	            won.error.empty() ? "" : ", error: ", won.error.c_str());
	PT_CHECK(won.error.empty() && won.ended && won.screen && won.trainer == 851 && won.foe == 390);
	PT_CHECK(won.last == sim::wild::Outcome::Won && won.money == 3500 && won.zone == 414);
	PT_CHECK(won.party.size() == 1 && won.party[0].species == 387 && won.party[0].level == 6);
	const Run lost = run(1, 0);
	std::printf("play_test: the opening lost: trainer %u, %d turns, zone %u, money %u, hp %u%s%s\n", lost.trainer, lost.turns,
	            lost.zone, lost.money, lost.party.empty() ? 0u : lost.party[0].hp, lost.error.empty() ? "" : ", error: ",
	            lost.error.c_str());
	PT_CHECK(lost.error.empty() && lost.ended && lost.trainer == 852 && lost.last == sim::wild::Outcome::Lost);
	PT_CHECK(lost.money == 2960 && lost.zone == 414);
	// The third starter: the rival's Turtwig has Withdraw, which its AI scores (battle.md, Stat-stage moves).
	const Run third = run(2, 0);
	std::printf("play_test: the opening with the third starter: trainer %u, %d turns, outcome %d, zone %u, money %u%s%s\n",
	            third.trainer, third.turns, third.last ? static_cast<int>(*third.last) : -1, third.zone, third.money,
	            third.error.empty() ? "" : ", error: ", third.error.c_str());
	PT_CHECK(third.error.empty() && third.ended && third.trainer == 850 && third.last.has_value() && third.zone == 414);
}

// The field menu's Save starts common script 2005 (field-menus.md, Save); a second start while it runs is refused.
void saveScript(const rom::Image &image, apps::PlayOptions options) {
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	PT_CHECK(g.startScript(apps::kSaveScript).has_value() && !g.scripts().contexts.empty() &&
			 g.scripts().number == apps::kSaveScript);
	PT_CHECK(!g.startScript(apps::kSaveScript));
}

// The field menu's Save run through, as play runs it: A on every question, the file written at 301's request, then
// a second save (game-scripts.md, The SAVE script; field-menus.md, Save).
void saveThrough(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank) {
		return;
	}
	formats::Save s = *blank;
	s.zone = 342;
	s.x = 115;
	s.y = 854;
	s.name.fill(0xFFFF);
	auto file = formats::writeSave(blankChip(), s);
	auto save = file ? formats::readSave(*file) : std::unexpected(file.error());
	PT_CHECK(save.has_value());
	if (!save) {
		return;
	}
	apps::PlayOptions options = base;
	PT_CHECK(apps::startFromSave(*save, options).has_value());
	options.saveFile = *file;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	std::size_t half = save->half;
	for (int round = 0; round < 2; ++round) {
		PT_CHECK(g.startScript(apps::kSaveScript, 0).has_value());
		bool window = false, asked = false;
		for (int frame = 0; frame < 3000 && !g.scripts().contexts.empty(); ++frame) {
			PT_CHECK(g.step({}, frame % 8 == 0).has_value());
			window = window || g.scripts().saveInfo;
			if (g.scripts().saveAsked) {
				asked = true;
				auto bytes = g.saveBytes();
				PT_CHECK(bytes.has_value());
				auto back = bytes ? formats::readSave(*bytes) : std::unexpected(rom::Error{"no bytes"});
				PT_CHECK(back && back->half != half);
				if (back) {
					half = back->half;
				}
				g.saveFinished(bytes ? std::optional(std::move(*bytes)) : std::nullopt);
			}
		}
		PT_CHECK(window && asked && g.scripts().contexts.empty() && g.scriptError().empty() && g.scripts().reply == 1 &&
				 !g.scripts().saveInfo && !g.scripts().saveClock);
		if (!g.scriptError().empty()) {
			std::fprintf(stderr, "%s\n", g.scriptError().c_str());
		}
	}
}

// Letter timing at each text speed (options.md, Text speed), against the harness's frames for the rival's mother
// (zone 412, (4, 6)) with both names 7 letters long. Frames are the harness's: its box shows 3 frames later than ours
// (the counting offset and the box's 2; O34), so ours are counted from the box, shown at the harness's frame 7.
// `keys` holds A over [from, to], pressed fresh at `from`.
struct Keys {
	std::uint32_t from = 0, to = 0;
};
constexpr std::uint32_t kHarnessBox = 7;
std::vector<std::uint32_t> letterFramesOf(const rom::Image &image, apps::PlayOptions options, std::uint8_t speed,
										  std::uint16_t page, Keys keys, std::uint32_t frames) {
	options.zone = 412;
	options.at = std::array<std::int32_t, 2>{4, 7};
	options.facing = sim::Facing::Up;
	options.scripts = {};
	options.scripts.options = speed;
	options.playerName = apps::PlayOptions::filledName();
	options.rivalName = apps::PlayOptions::filledName();
	std::fill_n(options.playerName.begin(), 7, std::uint16_t{0x12B});
	std::fill_n(options.rivalName.begin(), 7, std::uint16_t{0x12B});
	std::vector<std::uint32_t> out;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return out;
	}
	apps::Game &g = **game;
	PT_CHECK(g.step({}, true, true).has_value());
	std::optional<std::uint32_t> shift;  // harness frame less ours
	for (std::uint32_t f = 2; f + shift.value_or(0) <= frames; ++f) {
		const std::uint32_t h = f + shift.value_or(0);
		const bool held = shift && h >= keys.from && h <= keys.to;
		PT_CHECK(g.step({}, held && h == keys.from, held).has_value());
		if (g.box().shown && !shift) {
			shift = kHarnessBox - f;
		}
		const bool counted = g.box().shown && g.box().page == page;
		while (counted && out.size() < g.box().letters) {
			out.push_back(f + *shift);
		}
	}
	return out;
}

void textSpeed(const rom::Image &image, const apps::PlayOptions &options) {
	const auto first = [](std::vector<std::uint32_t> v, std::size_t n) {
		v.resize(std::min(v.size(), n));
		return v;
	};
	using F = std::vector<std::uint32_t>;
	// The box shows at frame 7; letters from frame 8, the second L-1 frames later, then every L.
	PT_CHECK(first(letterFramesOf(image, options, 1, 0, {}, 40), 4) == (F{8, 11, 15, 19}));
	PT_CHECK(first(letterFramesOf(image, options, 0, 0, {}, 40), 3) == (F{8, 15, 23}));
	PT_CHECK(first(letterFramesOf(image, options, 2, 0, {}, 40), 4) == (F{8, 8, 9, 10}));
	// At mid the first page is out at frame 126, line breaks included.
	const F mid = letterFramesOf(image, options, 1, 0, {}, 200);
	PT_CHECK(!mid.empty() && mid.back() == 126);
	// A tap mid-page: a letter 3 frames later, then the normal wait. Held: a letter each frame while held.
	const F tap = letterFramesOf(image, options, 1, 0, {30, 30}, 60);
	PT_CHECK(std::ranges::count(tap, 33) == 1 && std::ranges::count(tap, 37) == 1 && std::ranges::count(tap, 34) == 0);
	const F hold = letterFramesOf(image, options, 1, 0, {30, 59}, 60);
	PT_CHECK(std::ranges::includes(hold, F{33, 34, 35, 36, 37, 38}));
	// The page turn's press at 150: the next page's first letter at 153, 152 at fast, and the speed-up armed.
	PT_CHECK(first(letterFramesOf(image, options, 1, 1, {150, 150}, 170), 3) == (F{153, 157, 161}));
	PT_CHECK(first(letterFramesOf(image, options, 1, 1, {150, 155}, 170), 5) == (F{153, 154, 155, 156, 160}));
	PT_CHECK(first(letterFramesOf(image, options, 2, 1, {150, 150}, 160), 2) == (F{152, 153}));
	PT_CHECK(first(letterFramesOf(image, options, 0, 1, {300, 300}, 320), 2) == (F{303, 311}));
	std::printf("play_test: text speed: letters at slow, mid and fast, a press's speed-up and a page turn\n");
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("play_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 3;
	const fs::Tree tree(*image);
	// The house door Twinleaf's script names for 360 (script-commands/300-399.md, Commands 360-364) is one of the door
	// models.
	auto doors = apps::doorModels(*image);
	auto source = sim::romFieldSource(*image);
	PT_CHECK(doors && doors->size() == 20 && source);
	if (doors && source) {
		sim::FieldWorld world(std::move(*source));
		auto door = world.doorAt(411, 105, 875, *doors);
		PT_CHECK(door && *door);
		PT_CHECK(door && !*world.doorAt(411, 105, 865, *doors));
		std::printf("play_test: the door at Twinleaf's house is model %d\n", door && *door ? **door : -1);
	}
	const auto walk = [&]() -> std::optional<sim::FieldState> {
		auto game = apps::Game::create(*image, options);
		PT_CHECK(game.has_value());
		if (!game) {
			std::fprintf(stderr, "%s\n", game.error().message.c_str());
			return std::nullopt;
		}
		apps::Tour tour;
		for (int i = 0; i < 2000; ++i) {
			if (!(*game)->step(tour.next((*game)->state()))) {
				return std::nullopt;
			}
		}
		return (*game)->state();
	};
	const auto one = walk(), two = walk();
	PT_CHECK(one && two && *one == *two);
	marshBattle(*image, script::kMarshBalls);
	marshBattle(*image, 2);
	grassToBattle(*image);
	sweetScent(*image);
	doublesThrough(*image);
	gamesWalks(*image);

	options.zone = 1;  // no warp to start on, and no tile given
	PT_CHECK(!apps::Game::create(*image, options));

	auto character = assets::loadCharacter(tree, nullptr, 90, assets::kBillboardModel);
	PT_CHECK(character && character->frames.size() == 32);
	if (character) {
		for (const auto &frame : character->frames) {
			PT_CHECK(frame.vertices.size() == 4 && frame.indices.size() == 6 && frame.images.size() == 1);
		}
	}
	PT_CHECK(!assets::loadCharacter(tree, nullptr, 445, 421));  // a frame table is not a texture set
	// The game's board tables (docs/re/looks.md): 91-96 are members 69-74 of fldeff.narc, 2 units north of the tile.
	auto boards = assets::readBoards(*image, tree);
	PT_CHECK(boards && boards->size() == assets::kBoardCount);
	if (boards) {
		for (const auto &[look, board] : *boards) {
			auto model = assets::loadCharacter(tree, nullptr, assets::kBoardArchive, board.member, board.member);
			PT_CHECK(model && model->frames.size() == 1 && model->frames[0].vertices.size() >= 4);
		}
		for (std::uint16_t look = 91; look <= 96; ++look) {
			PT_CHECK((boards->contains(look) && boards->at(look) == assets::Board{look - 22u, {0, 0, -2}}));
		}
		PT_CHECK(boards->contains(183) && boards->contains(209) && boards->contains(262) && !boards->contains(97));
	}

	// The message box's art (tools/harness/message_frame.py): 18 frame tiles or more, for each of 20 styles.
	auto art = apps::readMessageArt(tree);
	PT_CHECK(art && art->frame.count() >= 18 && art->frame.bits == 4);
	PT_CHECK(apps::readMessageArt(tree, apps::kFrameStyles - 1).has_value() && !apps::readMessageArt(tree, apps::kFrameStyles));
	// Command 233's trainer words: one a record, 0 or 2 (trainers.md), until the archive ends.
	auto kinds = apps::trainerKinds(tree);
	PT_CHECK(kinds.has_value());
	if (kinds) {
		std::size_t records = 0, doubles = 0;
		bool known = true;
		for (; records < 2000 && (*kinds)(static_cast<std::uint16_t>(records)); ++records) {
			const std::uint32_t kind = *(*kinds)(static_cast<std::uint16_t>(records));
			known = known && (kind == 0 || kind == 2);
			doubles += kind == 2 ? 1 : 0;
		}
		std::printf("play_test: %zu trainer records, %zu with kind 2\n", records, doubles);
		PT_CHECK(known && records > 900 && records < 2000 && doubles > 0);
	}

	auto table = assets::readLooks(*image, tree);
	PT_CHECK(table && table->size() == 440 && table->at(0) == 90 && table->at(263) == 91);
	options.zone = 3;
	auto game = apps::Game::create(*image, options);
	PT_CHECK(game && !(*game)->state().people.empty());
	if (game && table) {
		// Every look of zone 3's people is in the table or a board; variables' looks are resolved when placed.
		for (const sim::Person &person : (*game)->state().people) {
			PT_CHECK(table->contains(person.look) || (boards && boards->contains(person.look)));
		}
	}
	auto models = assets::characterModels(tree);
	PT_CHECK(models && models->contains("billboad") && models->at("billboad") == assets::kBillboardModel);
	drawnTour(*image, tree, options);
	propAnimated(*image, tree, options);
	liftDrawn(*image, tree, options);
	boxSlotsCounted();
	goodsShopSold(*image, options);
	soundsStopped(*image, options);
	messageAtOnce(*image, options);
	warpsBack(*image, options);
	walksOutOfDoor(*image, options);
	liftsRide(*image, options);
	liftRidesInPlay(*image, options);
	triggerRunAndBike(*image, options);
	warpUnderTrigger(*image, options);
	servedAtOnce();
	swirlServed();
	frontierGiven();
	usedRecordsGiven();
	fameEntriesGiven();
	boxMembersGiven();
	eventSlots();
	paddedNumbers();
	marshStepped();
	battleWords();
	walkwayPlaced();
	useFades();
	conditionsGiven();
	fromSave(*image, options);
	savesFromPlay(*image, options);
	playersSaveCatch(*image, options);
	talking(*image, options);
	textSpeed(*image, options);
	fieldMoveStart(*image, options);
	strengthPush(*image, options);
	registeredItem(*image, options);
	mart(*image, options);
	saveScript(*image, options);
	starterPick(*image, options);
	tradeFromPlay(*image, options);
	oreburghTrade(*image, options);
	oreburghTradeSaved(*image, options);
	namesMember(*image, options);
	phraseServed(*image, options);
	autographServed(*image, options);
	eggHatched(*image);
	windworksDrifloon(*image, options);
	levelScripts(*image, options);
	giratinaFormed(*image, options);
	friendshipChecker(*image, options);
	opening(*image, options);
	saveThrough(*image, options);
}

}  // namespace

int main() {
	padKeys();
	frames();
	smallSets();
	bagAnswers();
	looks();
	boards();
	focus();
	tour();
	messageBox();
	playersRom();
	return test::finish("play_test");
}
