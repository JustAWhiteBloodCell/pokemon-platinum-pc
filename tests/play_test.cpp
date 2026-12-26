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
#include <optional>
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
#include "play.h"

namespace pt::play_test {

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
	// Each look's model: records of four words {look, kind, ..}, then the kinds' pairs, here in one run of bytes.
	constexpr std::uint32_t from = assets::kKindModels.offset;
	const auto models = [&](std::vector<std::uint32_t> kinds, std::vector<std::uint32_t> records) {
		kinds.resize((assets::kLookKinds.offset - from) / 4, 0);
		kinds.insert(kinds.end(), records.begin(), records.end());
		const auto bytes = table(kinds);
		return assets::readLookModels(rom::Bytes(bytes).subspan(8), from, 100);
	};
	const std::vector<std::uint32_t> two{0, 40, 1, 41, 0xFFFF, 0};
	const auto drawnOn = models(two, {0, 0, 7, 7, 87, 1, 7, 7, 0xFFFF, 0xFFFF, 0, 0});
	PT_CHECK(drawnOn && drawnOn->size() == 2 && drawnOn->at(0) == 40 && drawnOn->at(87) == 41);
	PT_CHECK(!models(two, {87, 2, 7, 7, 0xFFFF, 0}));                     // a kind without a model
	PT_CHECK(!models({0, 100, 0xFFFF, 0}, {0, 0, 7, 7, 0xFFFF, 0}));      // a member past the archive
	PT_CHECK(!models(two, {0, 0, 7, 7}));                                 // does not end
	PT_CHECK(!models({0, 40, 0xFFFF, 0}, {0, 0x10000, 7, 7, 0xFFFF, 0}));  // a kind past 16 bits
	constexpr std::uint32_t bits = assets::kLookBits.offset - 8;
	PT_CHECK(assets::readShadowless(table({0, 0x451, 91, 0x401, 0xFFFF, 0}), bits) == std::set<std::uint16_t>{91});
	PT_CHECK(!assets::readShadowless(table({0, 0x451}), bits) && !assets::readShadowless({}, bits));
	using assets::LookPrints;
	PT_CHECK(assets::readPrints(table({0, 0x451, 21, 0x491, 91, 0x401, 0xFFFF, 0}), bits) ==
			 (std::map<std::uint16_t, LookPrints>{{0, LookPrints::Feet}, {21, LookPrints::Bicycle}}));
	PT_CHECK(!assets::readPrints(table({0, 0x4D1, 0xFFFF, 0}), bits));  // a kind of print not known
	PT_CHECK(!assets::readPrints(table({0, 0x451}), bits) && !assets::readPrints({}, bits));
}

namespace {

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

}  // namespace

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
	PT_CHECK(!usual.empty() && usual.size() == saving.size() && textures() == usual);
	std::size_t changed = 0;
	for (std::size_t i = 0; i < usual.size() && i < saving.size(); ++i) {
		changed += usual[i] != saving[i] ? 1u : 0u;
	}
	PT_CHECK(changed == 1);
}

// A person whose look is a variable's (looks 101-116, looks.md) is drawn with the look the variable holds, which no event of
// the zone names: zone 331's person 2, with 3 in 0x4020.
void drawnVariableLook(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options) {
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate()) : std::unexpected(device.error());
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return;
	}
	constexpr std::uint16_t kRoom = 331, kLookVariable = 0x4020, kLook = 3, kPerson = 2;
	options.zone = kRoom;
	options.at = std::array<std::int32_t, 2>{5, 9};
	PT_CHECK(script::setVariable(options.scripts, kLookVariable, kLook));
	auto game = apps::Game::create(image, options);
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
	PT_CHECK(game && drawing);
	if (!game || !drawing) {
		return;
	}
	sim::FieldState state = (*game)->state();
	const auto person = std::ranges::find(state.people, kPerson, &sim::Person::id);
	PT_CHECK(person != state.people.end() && person->look == kLook);
	if (person == state.people.end()) {
		return;
	}
	const auto indices = [&] {
		auto scene = (*drawing)->at(state, 4.0f / 3);
		PT_CHECK(scene.has_value());
		return scene ? scene->indices.size() : 0;
	};
	const std::size_t with = indices();
	person->unseen = true;
	const std::size_t without = indices();
	PT_CHECK(with > without && (*drawing)->notes().empty());
	state.unseen = true;
	PT_CHECK(without > indices());
}

// 602's balls (script-commands/600-699.md, Command 602) in zone 187, whose room has the machine: none before the first
// shows, then the same triangles for each ball shown, through their animation, and none once they are gone; a zone
// without the machine draws none.
void leagueBalls(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options) {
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
	for (const std::uint16_t zone : {std::uint16_t{187}, std::uint16_t{3}}) {
		options.zone = zone;
		auto game = apps::Game::create(image, options);
		auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
		PT_CHECK(game && drawing);
		if (!game || !drawing) {
			return;
		}
		const auto triangles = [&](std::optional<script::LeagueProp> shown) {
			(*drawing)->showLeagueProp(shown);
			auto scene = (*drawing)->at((*game)->state(), 4.0f / 3);
			std::size_t count = 0;
			for (const auto &batch : scene ? scene->main.batches : std::vector<render::Batch>{}) {
				count += batch.count / 3;
			}
			return count;
		};
		constexpr std::uint8_t kBalls = 3;
		const std::size_t none = triangles(std::nullopt);
		const std::size_t before = triangles(script::LeagueProp{kBalls, 6});
		const std::size_t one = triangles(script::LeagueProp{kBalls, 7});
		const std::size_t three = triangles(script::LeagueProp{kBalls, 80});
		const std::size_t glowing = triangles(script::LeagueProp{kBalls, 150});
		const std::size_t gone = triangles(script::LeagueProp{kBalls, script::leaguePropFrames(kBalls)});
		std::printf("play_test: zone %u draws %zu triangles, with one ball %zu, with three %zu\n", zone, none, one,
					three);
		PT_CHECK(before == none && gone == none);
		if (zone == 187) {
			PT_CHECK(one > none && three - none == 3 * (one - none) && glowing == three);
		} else {
			PT_CHECK(one == none && three == none);
		}
	}
}

// The Snowpoint Gym's snowballs (ice-and-snow.md): each near one adds the same triangles, whole or in any picture of its
// breaking, and none once it is gone. Only a whole one has a shadow.
void snowballs(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options) {
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(render::Error{"no device"});
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return;
	}
	options.zone = 167;
	options.at = {7, 14};
	auto game = apps::Game::create(image, options);
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
	PT_CHECK(game && drawing);
	if (!game || !drawing) {
		return;
	}
	const auto triangles = [&](const sim::FieldState &state) {
		auto scene = (*drawing)->at(state, 4.0f / 3);
		PT_CHECK(scene.has_value());
		std::size_t count = 0;
		for (const auto &batch : scene ? scene->main.batches : std::vector<render::Batch>{}) {
			count += batch.count / 3;
		}
		return count;
	};
	sim::FieldState state = (*game)->state();
	const std::size_t whole = triangles(state);
	const auto ball = std::ranges::find_if(state.people, [&](const sim::Person &p) {
		return p.look == sim::kSnowballLook && p.z == state.z && p.x > state.x;
	});
	PT_CHECK(ball != state.people.end());
	if (ball == state.people.end()) {
		return;
	}
	const sim::BrokenSnowball broken{ball->x, ball->z, ball->y, 0};
	state.people.erase(ball);
	const std::size_t gone = triangles(state);
	PT_CHECK(gone < whole);
	state.brokenSnowballs = {broken};
	const std::size_t breaking = triangles(state);
	PT_CHECK(breaking > gone && breaking < whole);
	for (std::uint8_t k = 0; k < sim::kSnowballFrames; ++k) {
		state.brokenSnowballs[0].elapsed = k;
		PT_CHECK(triangles(state) == breaking);
	}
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

void twinleafDoor(const rom::Image &image) {
	// The house door Twinleaf's script names for 360 (script-commands/300-399.md, Commands 360-364) is one of the door
	// models.
	auto doors = apps::doorModels(image);
	auto source = sim::romFieldSource(image);
	PT_CHECK(doors && doors->size() == 20 && source);
	if (doors && source) {
		sim::FieldWorld world(std::move(*source));
		auto door = world.doorAt(411, 105, 875, *doors);
		PT_CHECK(door && *door);
		PT_CHECK(door && !*world.doorAt(411, 105, 865, *doors));
		std::printf("play_test: the door at Twinleaf's house is model %d\n", door && *door ? **door : -1);
	}
}

void toursAgree(const rom::Image &image, const apps::PlayOptions &options) {
	const auto walk = [&]() -> std::optional<sim::FieldState> {
		auto game = apps::Game::create(image, options);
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
}

void artAndTables(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options) {
	options.zone = 1;  // no warp to start on, and no tile given
	PT_CHECK(!apps::Game::create(image, options));

	auto character = assets::loadCharacter(tree, nullptr, 90, assets::kBillboardModel);
	PT_CHECK(character && character->frames.size() == 32);
	if (character) {
		for (const auto &frame : character->frames) {
			PT_CHECK(frame.vertices.size() == 4 && frame.indices.size() == 6 && frame.images.size() == 1);
		}
	}
	PT_CHECK(!assets::loadCharacter(tree, nullptr, 445, 421));  // a frame table is not a texture set
	// The game's board tables (docs/re/looks.md): 91-96 are members 69-74 of fldeff.narc, 2 units north of the tile.
	auto boards = assets::readBoards(image, tree);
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

	const auto shadowless = assets::readShadowless(image);
	PT_CHECK(shadowless && shadowless->size() == 29 && shadowless->contains(91) && !shadowless->contains(0));
	auto table = assets::readLooks(image, tree);
	PT_CHECK(table && table->size() == 440 && table->at(0) == 90 && table->at(263) == 91);
	// Every look has a model, and loads. An item ball's (87) is half the size of a person's; a painting (203) does not
	// face the camera.
	const auto models = assets::readLookModels(image, tree);
	PT_CHECK(models && models->size() == 440 && models->at(0) == assets::kBillboardModel);
	constexpr std::uint16_t kBall = 87, kPainting = 203;
	for (const auto &[look, member] : table && models ? *table : std::map<std::uint16_t, std::uint32_t>{}) {
		const auto loaded = assets::loadLook(tree, nullptr, look, *table, *models);
		if (!loaded) {
			std::fprintf(stderr, "play_test: look %u: %s\n", static_cast<unsigned>(look), loaded.error().message.c_str());
		}
		PT_CHECK(loaded && !loaded->frames.empty());
		if (loaded && (look == 0 || look == kBall)) {
			const float size = look == kBall ? 16.0f : 32.0f;
			PT_CHECK(loaded->facesCamera && loaded->frames[0].vertices.size() == 4);
			for (const assets::ZoneVertex &v : loaded->frames[0].vertices) {
				PT_CHECK(std::abs(v.position[0]) == size / 2 && (v.position[1] == 0 || v.position[1] == size));
			}
		}
		PT_CHECK(!loaded || look != kPainting || !loaded->facesCamera);
	}
	// A berry plant's (4097) model names the first of its own two pictures: the second frame still wears the second.
	constexpr std::uint16_t kPlant = 4097;
	const auto plant = table && models ? assets::loadLook(tree, nullptr, kPlant, *table, *models)
									   : std::unexpected(rom::Error{"no tables"});
	PT_CHECK(plant && plant->frames.size() == 2 && plant->frames[0].images.size() == 1 &&
			 plant->frames[1].images.size() == 1 &&
			 plant->frames[0].images[0].image.rgba != plant->frames[1].images[0].image.rgba);
	options.zone = 3;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game && !(*game)->state().people.empty());
	if (game && table) {
		// Every look of zone 3's people is in the table or a board; variables' looks are resolved when placed.
		for (const sim::Person &person : (*game)->state().people) {
			PT_CHECK(table->contains(person.look) || (boards && boards->contains(person.look)));
		}
	}
}

// Friendship by walking (field-movement.md, Friendship by walking): the 128th step on Route 201 draws for each member in
// order before the encounter's draws, and the count starts again.
void walkingFriendship(const rom::Image &image) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	options.fieldSeed = 0x12345678;
	options.friendshipSteps = sim::eggs::kFriendshipSteps - 1;
	sim::battle::Battler member;
	member.species = 393;
	member.level = 6;
	member.hp = member.maxHp = 23;
	member.friendship = 70;
	options.party = {member, member, member};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made)
		return;
	apps::Game &g = **made;
	sim::Lcg field{};
	for (int frames = 0; frames < 60 && g.wild().friendshipSteps != 0; ++frames) {
		field = g.wild().field;
		PT_CHECK(g.step({.dx = 1}));
	}
	PT_CHECK(g.wild().friendshipSteps == 0);
	PT_CHECK(script::variable(g.scripts(), 0x403A) == 1);  // the same step, in the count that 534 reads
	for (const sim::battle::Battler &b : g.wild().party) {
		PT_CHECK(b.friendship == member.friendship + (field.next() % 2 == 0 ? 1 : 0));
	}
}

void playersRom(Part &part) {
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
	part.run(frontierFactoryRom, *image, tree);
	part.run(legendPlayed, *image, options);
	part.run(twinleafDoor, *image);
	part.run(toursAgree, *image, options);
	part.run(marshBattle, *image, script::kMarshBalls);
	part.run(marshBattle, *image, std::uint16_t{2});
	part.run(grassToBattle, *image);
	part.run(surfToBattle, *image);
	part.run(surfAcross, *image);
	part.run(sweetScent, *image);
	part.run(doublesThrough, *image);
	part.run(gamesWalks, *image);
	part.run(artAndTables, *image, tree, options);
	part.run(drawnTour, *image, tree, options);
	part.run(drawnVariableLook, *image, tree, options);
	part.run(snowballs, *image, tree, options);
	part.run(leagueBalls, *image, tree, options);
	part.run(propAnimated, *image, tree, options);
	part.run(liftDrawn, *image, tree, options);
	part.run(boxSlotsCounted);
	part.run(goodsShopSold, *image, options);
	part.run(storeListsFilled, *image, options);
	part.run(soundsStopped, *image, options);
	part.run(messageAtOnce, *image, options);
	part.run(droppedAfterWarp, *image, options);
	part.run(failedStepKept, *image, options);
	part.run(droppedSighting, *image, options);
	part.run(leftBattle, *image, options);
	part.run(leftGiratina, *image, options);
	part.run(playedGiratina, *image, options);
	part.run(refusedChoices, *image, options);
	part.run(triedUntold, *image);
	part.run(noticeOnce, tree);
	part.run(noticeDrawn, *image, tree, options);
	part.run(warpsBack, *image, options);
	part.run(walksOutOfDoor, *image, options);
	part.run(stairsCountNoStep, *image, options);
	part.run(warpPassages, *image, options);
	part.run(liftsRide, *image, options);
	part.run(liftRidesInPlay, *image, options);
	part.run(fishing, *image, options);
	part.run(triggerRunAndBike, *image, options);
	part.run(warpUnderTrigger, *image, options);
	part.run(distortionTrigger, *image, options);
	part.run(distortionLift, *image, options);
	part.run(distortionArrival, *image, options);
	part.run(distortionFirstPicture, *image, options);
	part.run(tramRidden, *image, options);
	part.run(sailed, *image, options);
	part.run(ownColors, *image, options);
	part.run(distortionHop, *image, options);
	part.run(distortionExit, *image, options);
	part.run(distortionWalkIn, *image, options);
	part.run(distortionLoss, *image, options);
	part.run(darkRooms, *image, options);
	part.run(bagPush, *image, options);
	part.run(bagWay, *image, options);
	part.run(bagsStay, *image, options);
	part.run(canalaveLift, *image, options); part.run(savedPlaces, *image, options);
	part.run(trainerSees, *image, options);
	part.run(twoTrainersTogether, *image, options);
	part.run(spearPillarGrunts, *image, options);
	part.run(cutAndSmash, *image, options);
	part.run(companionPair, *image, options);
	part.run(pokeRadar, *image, options);
	part.run(grassInPlay, *image, options);
	part.run(shadowInPlay, *image, options);
	part.run(lintelHides, *image, options);
	part.run(darkRoomInPlay, *image, options);
	part.run(plantsDrawn, *image, options);
	part.run(boulderSettles);
	part.run(modelsMove, *image, options);
	part.run(printsInPlay, *image, options);
	part.run(tracesInPlay, *image, options);
	part.run(watersInPlay, *image, options);
	part.run(atTheCenter, *image, options);
	part.run(servedAtOnce);
	part.run(swirlServed);
	part.run(frontierGiven);
	part.run(towerRest);
	part.run(usedRecordsGiven);
	part.run(fameEntriesGiven);
	part.run(boxMembersGiven);
	part.run(fixedPhraseFound);
	part.run(eventSlots);
	part.run(friendshipGains);
	part.run(gardenKept);
	part.run(canCourse);
	part.run(starsCounted);
	part.run(paddedNumbers);
	part.run(marshStepped);
	part.run(battleWords);
	part.run(walkwayPlaced);
	part.run(useFades);
	part.run(poisonShakes, *image, options);
	part.run(conditionsGiven);
	part.run(fromSave, *image, options);
	part.run(gardenStarts, *image, options);
	part.run(clockTicks, *image, options);
	part.run(patchPlanted, *image, options);
	part.run(rowWatered, *image, options);
	part.run(honeyTree, *image, options);
	part.run(continuesAtReturn, *image, options);
	part.run(savesFromPlay, *image, options);
	part.run(ridesFromSave, *image, options);
	part.run(interviewAnswered, *image, options);
	part.run(mailboxUsed, *image, options);
	part.run(lettersWritten, *image, options), part.run(hallLookedAt, *image, options), part.run(capsulesEdited, *image, options);
	part.run(playersSaveCatch, *image, options);
	part.run(talking, *image, options);
	part.run(itemBall, *image, options);
	part.run(textSpeed, *image, options);
	part.run(fieldMoveStart, *image, options);
	part.run(strengthPush, *image, options);
	part.run(registeredItem, *image, options);
	part.run(menuAfterScript, *image, options);
	part.run(mart, *image, options);
	part.run(saveScript, *image, options);
	part.run(starterPick, *image, options);
	part.run(tradeFromPlay, *image, options);
	part.run(oreburghTrade, *image, options);
	part.run(oreburghTradeSaved, *image, options);
	part.run(namesMember, *image, options);
	part.run(namesStoneWord, *image, options);
	part.run(phraseServed, *image, options);
	part.run(autographServed, *image, options);
	part.run(moveLearnClosed, *image, options);
	part.run(boxesServed, *image, options);
	part.run(pcThroughBoxes, *image, options);
	part.run(canalaveShip, *image, options);
	part.run(wifiDesk, *image, options);
	part.run(dayCareServed, *image, options);
	part.run(orbReturned, *image, options);
	part.run(dayCareLastSlot, *image, options);
	part.run(eggHatched, *image);
	part.run(walkingFriendship, *image);
	part.run(windworksDrifloon, *image, options);
	part.run(levelScripts, *image, options);
	part.run(entryMoves, *image, options);
	part.run(borderWalked, *image, options);
	part.run(giratinaFormed, *image, options);
	part.run(deoxysFormed, *image, options);
	part.run(rematchTable, *image);
	part.run(giratinaOriginBattle, *image, options);
	part.run(friendshipChecker, *image, options);
	part.run(contestStage, *image, options);
	part.run(opening, *image, options);
	part.run(saveThrough, *image, options);
}

}  // namespace pt::play_test

// With "K/N", K from 0, only that part of the cases: ctest runs the parts side by side (CMakeLists.txt). Else all of them.
int main(int argc, char **argv) {
	// Line-buffered, so a run that dies with no report still prints the step it reached (open-items.md).
	std::setvbuf(stdout, nullptr, _IOLBF, 0);
	using namespace play_test;
	Part part;
	if (argc > 1 && (argc > 2 || !part.parse(argv[1]))) {
		std::fprintf(stderr, "usage: play_test [K/N], K below N\n");
		return EXIT_FAILURE;
	}
	part.run(padKeys);
	part.run(frames);
	part.run(smallSets);
	part.run(bagAnswers);
	part.run(looks);
	part.run(boards);
	part.run(focus);
	part.run(tour);
	part.run(messageBox);
	part.run(grassUnderfoot);
	part.run(printsLeft);
	part.run(tracesLeft);
	part.run(shadowLooks);
	part.run(beamsAndFog);
	part.run(frontierSceneChange);
	part.run(frontierSceneText);
	part.run(frontierBattle);
	playersRom(part);
	std::printf("play_test: %zu of %zu cases run\n", part.taken, part.seen);
	return test::finish("play_test");
}
