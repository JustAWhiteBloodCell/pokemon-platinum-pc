// The berry patches in play: kept from the save and back, read by the scripts, and changed as they ask
// (docs/design/berries.md, Commands).

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>

#include "apps/play.h"
#include "apps/play_drawing.h"
#include "render/renderer.h"
#include "rom_fixture.h"
#include "sim/bag.h"
#include "sim/berries.h"
#include "sim/berries_watering.h"

using namespace pt;
#include "play.h"

using namespace pt;

namespace pt::play_test {

namespace fb = formats::berries;

// Records read, an unreadable one kept as saved; the scripts' view of a patch; the pick, the mulch and the planting.
void gardenKept() {
	fb::PatchRecords records{};
	records[fb::kPatchBytes * 2] = 3;  // patch 2: berry 3 at stage 4 with 7 ready, moisture 60, mulch 2
	records[fb::kPatchBytes * 2 + 1] = 4;
	records[fb::kPatchBytes * 2 + 8] = 7;
	records[fb::kPatchBytes * 2 + 0xA] = 60;
	records[fb::kPatchBytes * 2 + 0xC] = 2;
	records[fb::kPatchBytes * 120] = 108;  // patch 120: berry 108, as a new game leaves it, no berry
	records[fb::kPatchBytes * 120 + 1] = 5;
	apps::Garden g = apps::gardenOf(records);
	PT_CHECK(!g.unread[2] && g.unread[120] && g.patches[2].berry == 3 && g.patches[120] == fb::Patch{});
	PT_CHECK(apps::gardenRecords(g, records) == records);
	PT_CHECK(apps::treeOf(g, 2) == (script::BerryTree{3, 4, 2, 60, 7}) && !apps::treeOf(g, 120) && !apps::treeOf(g, 128));
	fb::GrowthTable growth{};
	growth.fill(fb::Growth{3, 15, 1});
	script::ScriptState s;
	s.berriesPicked = true;
	s.mulchLaid = 1;
	s.berriesPlanted = {5};
	PT_CHECK(apps::takeTreeChanges(g, s, 2, growth).has_value());
	PT_CHECK(g.patches[2].berry == 5 && g.patches[2].stage == sim::berries::kStagePlanted && g.patches[2].mulch == 1);
	PT_CHECK(g.patches[2].berries == 0 && g.patches[2].active && !s.berriesPicked && !s.mulchLaid && s.berriesPlanted.empty());
	s.berriesPicked = true;
	PT_CHECK(apps::takeTreeChanges(g, s, 2, growth) && g.patches[2] == fb::Patch{});
	s.mulchLaid = 3;
	PT_CHECK(apps::takeTreeChanges(g, s, 120, growth) && !g.unread[120] && g.patches[120].mulch == 3);
	s.mulchLaid = 3;
	PT_CHECK(!apps::takeTreeChanges(g, s, std::nullopt, growth));
	script::ScriptState none;
	PT_CHECK(apps::takeTreeChanges(g, none, std::nullopt, growth).has_value());
	// 649's Poffins go to the case's first free slots; none free is an error.
	apps::PoffinCase poffins = apps::emptyPoffinCase();
	poffins[0] = 3;
	script::ScriptState made;
	made.poffinsMade = {{5, 10, 20, 0, 0, 0, 7, 0}, {6, 0, 9, 0, 0, 0, 1, 0}};
	PT_CHECK(apps::takePoffins(poffins, made) && made.poffinsMade.empty() && formats::poffinsIn(poffins) == 3);
	PT_CHECK(poffins[8] == 5 && poffins[9] == 10 && poffins[16] == 6 && poffins[24] == formats::kNoPoffin);
	poffins.fill(0);
	made.poffinsMade = {{5, 10, 20, 0, 0, 0, 7, 0}};
	PT_CHECK(!apps::takePoffins(poffins, made));
}

// A new game starts with overlay 57's patches; a save's patches are kept and written back.
void gardenStarts(const rom::Image &image, const apps::PlayOptions &base) {
	auto fresh = apps::Game::create(image, base);
	PT_CHECK(fresh.has_value());
	if (!fresh) {
		return;
	}
	const fb::Patch &first = (*fresh)->garden().patches[0];
	PT_CHECK(first.berry == 7 && first.stage == fb::kLastStage && first.berries == 1 && !first.active);
	PT_CHECK((*fresh)->garden().patches[fb::kStartingPatches] == fb::Patch{});
	formats::Save save;
	save.zone = 342;
	save.x = 115;
	save.y = 854;
	save.name.fill(0xFFFF);
	save.patchRecords[fb::kPatchBytes * 4] = 9;
	save.patchRecords[fb::kPatchBytes * 4 + 1] = 2;
	save.patchRecords[fb::kPatchBytes * 125] = 200;  // unreadable: kept
	apps::PlayOptions options = base;
	PT_CHECK(apps::startFromSave(save, options).has_value());
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	PT_CHECK((*game)->garden().patches[4].berry == 9 && (*game)->garden().patches[0] == fb::Patch{});
	PT_CHECK((*game)->liveSave().patchRecords == save.patchRecords);
	std::printf("play_test: the berry patches: the new game's first holds berry %u\n", first.berry);
}

namespace {

// A talk with A every few frames, a bag that opens closed with `item`, until no script runs or a battle starts.
void talkThrough(apps::Game &g, std::uint16_t item) {
	constexpr int kPressEvery = 12, kTalkFrames = 3000;
	PT_CHECK(g.step({}, true).has_value() && !g.scripts().contexts.empty());
	for (int k = 1; k < kTalkFrames && !g.scripts().contexts.empty() && !g.wild().battle; ++k) {
		if (g.scripts().screen == script::Screen::BerryBag || g.scripts().screen == script::Screen::MulchBag) {
			PT_CHECK(g.closeBagPick(item).has_value());
		}
		auto stepped = g.step({}, k % kPressEvery == 0);
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::fprintf(stderr, "%s\n", stepped.error().message.c_str());
			return;
		}
	}
	PT_CHECK(g.scriptError().empty());
}

// `count` of `item` in its pocket of `options`' bag.
void hold(const rom::Image &image, apps::PlayOptions &options, std::uint16_t item, std::uint16_t count) {
	auto game = apps::Game::create(image, options);
	PT_CHECK(game && item < (*game)->itemPockets().size());
	if (game && item < (*game)->itemPockets().size()) {
		options.bag.at((*game)->itemPockets()[item]) = {{item, count}};
	}
}

}  // namespace

// Script 2800 at an empty patch (zone 120, (608, 828), from the south): a berry planted, or a mulch laid, is in the
// patch and out of the bag, though the script ends on the frame of its command.
void patchPlanted(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kCheri = 149, kGrowthMulch = 95;
	constexpr std::size_t kPatch = 58, kMulchAt = 12;
	formats::Save save;
	save.zone = 120;
	save.x = 608;
	save.y = 829;
	save.name.fill(0xFFFF);
	for (const std::uint16_t item : {kCheri, kGrowthMulch}) {
		// On a patch with a mulch the script asks only for a berry; on a bare one its list has the mulch first.
		save.patchRecords[fb::kPatchBytes * kPatch + kMulchAt] = item == kCheri ? 1 : 0;
		apps::PlayOptions options = base;
		PT_CHECK(apps::startFromSave(save, options).has_value());
		options.facing = sim::Facing::Up;
		hold(image, options, item, 5);
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game) {
			return;
		}
		apps::Game &g = **game;
		const auto before = g.garden().patches;
		talkThrough(g, item);
		std::size_t changed = 0;
		for (std::size_t n = 0; n < before.size(); ++n) {
			const fb::Patch &p = g.garden().patches[n];
			if (p == before[n]) {
				continue;
			}
			++changed;
			PT_CHECK(n == kPatch);
			PT_CHECK(item == kCheri ? p.berry == 1 && p.stage == 1 && p.mulch == 1 : p.berry == 0 && p.mulch == 1);
		}
		PT_CHECK(changed == 1);
		PT_CHECK(sim::bag::count(g.wild().bag, g.itemPockets(), item) == 4);
	}
}

// The can's course with a pad held from `from` for `held` frames: as rows {frame, tile, facing}, the changes; the frames
// that water; and the frame 388's script goes on (tools/harness/berry_watering.py, whose cases these are).
struct Course {
	std::vector<std::array<int, 3>> moves;
	std::vector<int> waters;
	int over = 0;
};
Course course(sim::FieldInput pad, int from, int held, int start, script::Watering &can) {
	constexpr int kEast = 611, kMost = 700;
	sim::FieldState s;
	s.x = start;
	s.facing = sim::Facing::Up;
	Course out;
	std::array<int, 2> last{s.x, 0};
	for (int f = 0; f < kMost; ++f) {
		if (!script::wateringHolds(can)) {
			out.over = f;
			break;
		}
		const bool keyed = f >= from && f < from + held;
		auto waters = sim::berries::waterFrame(can, s, keyed ? pad : sim::FieldInput{}, [&](sim::Facing way) {
			return way == sim::Facing::Right ? s.x == kEast : s.x == start;
		});
		PT_CHECK(waters.has_value());
		if (waters && *waters) {
			out.waters.push_back(f);
		}
		const std::array<int, 2> now{s.x, static_cast<int>(s.facing)};
		if (now != last) {
			out.moves.push_back({f, now[0], now[1]});
			last = now;
		}
	}
	return out;
}

void canCourse() {
	const auto of = [](sim::FieldInput pad, int from, int held, int start) {
		script::Watering can;
		return course(pad, from, held, start, can);
	};
	constexpr int kUp = 0, kRight = 3;
	using Moves = std::vector<std::array<int, 3>>;
	const Course none = of({}, 0, 0, 609);
	PT_CHECK(none.moves.empty() && none.waters == std::vector{5} && none.over == 187);
	const Course once = of({.dx = 1}, 40, 2, 609);
	// The game turns the player a frame later, on the step's first; the can hides it.
	PT_CHECK((once.moves == Moves{{41, 609, kRight}, {72, 610, kRight}, {257, 610, kUp}}));
	PT_CHECK((once.waters == std::vector{5, 77}) && once.over == 259);
	const Course row = of({.dx = 1}, 40, 200, 608);
	PT_CHECK((row.waters == std::vector{5, 77, 113, 149}) && row.over == 151);
	const Course early = of({.dx = 1}, 0, 60, 609);
	PT_CHECK((early.waters == std::vector{5, 41, 77}) && early.over == 259);
	PT_CHECK(of({.dz = 1}, 40, 4, 609).over == 43 && of({.dz = -1}, 40, 4, 609).over == 187);
	// The pictures: the step's four, 8 frames each, then the three of a player who stands.
	script::Watering can;
	PT_CHECK(!sim::berries::canPicture(can));
	can = {script::WateringPhase::Stepping, 9, 0, 0};
	PT_CHECK(sim::berries::canPicture(can) == 1);
	can = {script::WateringPhase::Standing, 40, 8, 0};
	PT_CHECK(sim::berries::canPicture(can) == 5);
	can.round = 25;
	PT_CHECK(sim::berries::canPicture(can) == 6);
}

// Zone 120's row of four dry patches, watered from the west by a player who holds Right while the can is out.
void rowWatered(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::array<std::size_t, 4> kRow{58, 60, 61, 59};
	constexpr std::uint16_t kSprayduck = 448;
	constexpr int kFrames = 4000, kPressEvery = 12;
	formats::Save save;
	save.zone = 120;
	save.x = 608;
	save.y = 829;
	save.name.fill(0xFFFF);
	for (const std::size_t n : kRow) {
		fb::Patch p;
		p.berry = 7;
		p.stage = 3;
		p.minutesLeft = 600;
		std::ranges::copy(fb::patchBytes(p), save.patchRecords.begin() + static_cast<std::ptrdiff_t>(fb::kPatchBytes * n));
	}
	apps::PlayOptions options = base;
	PT_CHECK(apps::startFromSave(save, options).has_value());
	options.facing = sim::Facing::Up;
	hold(image, options, kSprayduck, 1);
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	apps::Game &g = **game;
	int out = 0;
	PT_CHECK(g.step({}, true).has_value() && !g.scripts().contexts.empty());
	for (int k = 1; k < kFrames && !g.scripts().contexts.empty(); ++k) {
		const bool can = script::wateringHolds(g.scripts().watering);
		out += can ? 1 : 0;
		auto stepped = g.step(can ? sim::FieldInput{.dx = 1} : sim::FieldInput{}, !can && k % kPressEvery == 0);
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::fprintf(stderr, "%s\n", stepped.error().message.c_str());
			return;
		}
	}
	PT_CHECK(g.scriptError().empty() && g.scripts().contexts.empty() && !g.scripts().watering);
	PT_CHECK(out > 0 && g.state().x == 611 && g.state().z == 829 && g.state().facing == sim::Facing::Up);
	for (const std::size_t n : kRow) {
		PT_CHECK(g.garden().patches[n].moisture > 90);
	}
	std::printf("play_test: the watering can: out %d frames, x %d\n", out, g.state().x);
}

// The honey tree of zone 354 (script 2008; script-commands/200-299.md, Commands 295-298): honey goes on the bare tree
// for a day, and 1,080 minutes or fewer before its end a Pokémon battles and the tree is bare again.
void honeyTree(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kHoney = 0x5E;
	constexpr std::size_t kTree = 4;
	apps::PlayOptions options = base;
	options.zone = 354;
	options.at = std::array<std::int32_t, 2>{433, 732};
	options.facing = sim::Facing::Up;
	sim::battle::Battler lead;
	lead.species = 387;
	lead.level = 10;
	lead.hp = lead.maxHp = 30;
	lead.moves = {33, 0, 0, 0};
	options.party = {lead};
	hold(image, options, kHoney, 2);
	auto bare = apps::Game::create(image, options);
	options.scripts.honey.trees[kTree].minutes = 500;
	auto ready = apps::Game::create(image, options);
	PT_CHECK(bare && ready);
	if (!bare || !ready) {
		return;
	}
	PT_CHECK((*bare)->shakingTrees().empty() && (*ready)->shakingTrees().empty());  // it waits with kind 0
	talkThrough(**bare, 0);
	const formats::HoneyTree &tree = (*bare)->scripts().honey.trees[kTree];
	PT_CHECK(sim::bag::count((*bare)->wild().bag, (*bare)->itemPockets(), kHoney) == 1 && !(*bare)->wild().battle);
	PT_CHECK((*bare)->scripts().honey.last == kTree && (tree.group == 0 ? tree.minutes == 0 : tree.minutes > 1430));
	PT_CHECK((*bare)->liveSave().honey.trees[kTree].minutes == tree.minutes);
	formats::Honey honey;
	honey.trees[kTree] = {.minutes = 1080, .shake = 2};
	honey.trees[kTree + 1] = {.minutes = 1081, .shake = 2};  // no Pokémon yet
	sim::honey::Zones zones{};
	zones[kTree] = options.zone;
	PT_CHECK((apps::shakingTrees(honey, zones) == apps::TreeShakes{{options.zone, 2}}));
	const auto place = static_cast<std::uint8_t>(std::ranges::find(zones, options.zone) - zones.begin());
	PT_CHECK((apps::shakingTrees(honey, zones, place) == apps::TreeShakes{{options.zone, 0}}));
	talkThrough(**ready, 0);
	PT_CHECK((*ready)->wild().battle && (*ready)->scripts().honey.trees[kTree].minutes == 0);
}

// The clock ticks from the save's record as the counted frames move the RTC (tools/harness/berry_clock.py): whole
// minutes grow an active patch, a new day runs the daily routine, and the garden and clock are in play's saved state.
void clockTicks(const rom::Image &image, const apps::PlayOptions &base) {
	formats::Save save;
	save.zone = 342;
	save.x = 115;
	save.y = 854;
	save.name.fill(0xFFFF);
	save.clock = {true, {26, 1, 1, 4, 12, 0, 0}, 9497};
	const std::size_t at = fb::kPatchBytes * 4;  // patch 4: berry 9 at stage 2, 10 minutes left, active
	save.patchRecords[at] = 9;
	save.patchRecords[at + 1] = 2;
	save.patchRecords[at + 2] = 10;
	save.patchRecords[at + 0xA] = 100;
	save.patchRecords[at + 0xB] = 5;
	save.patchRecords[at + 0xD] = 1;
	save.flags[sim::clock::kFirstDailyFlag / 8] |= 1;
	save.groups[1].word = 0x0390F8F5;  // the harness state's (tools/harness/day_change.py)
	apps::PlayOptions options = base;
	PT_CHECK(apps::startFromSave(save, options).has_value());
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	apps::Game &g = **game;
	const auto steps = [&](int n) {
		for (int i = 0; i < n; ++i) {
			PT_CHECK(g.step(sim::FieldInput{}).has_value());
		}
	};
	const auto frames = [&](std::uint64_t n) {
		for (std::uint64_t i = 0; i < n; ++i) {
			g.countFrame();
		}
	};
	steps(8);
	PT_CHECK(g.garden().patches[4].minutesLeft == 10 && g.clock().last.minute == 0);
	frames(19745);  // 330 s of DS frames: 12:05:30
	steps(8);
	PT_CHECK(g.garden().patches[4].minutesLeft == 5 && (g.clock().last == sim::clock::Moment{26, 1, 1, 4, 12, 5, 30}));
	PT_CHECK(script::flag(g.scripts(), sim::clock::kFirstDailyFlag) == true);
	frames(std::uint64_t{86400} * 33513982 / 560190 + 2);  // a day on
	steps(2);
	PT_CHECK(g.clock().days == 9498 && script::flag(g.scripts(), sim::clock::kFirstDailyFlag) == false);
	// Today's number is the game's, and so is the Tower's seed made from it.
	PT_CHECK(g.scripts().dayNumber == 0x282055AAu && script::variable(g.scripts(), 0x403C) == 0x5B5A);
	PT_CHECK(g.scripts().towerPoints && rom::le32(*g.scripts().towerPoints, 4) == 0x97B51A13);  // the Tower's day seed
	const std::uint16_t drawn = script::variable(g.scripts(), 0x4041).value_or(0);
	PT_CHECK(drawn >= 2 && drawn <= 99);
	PT_CHECK(g.liveSave().clock.days == 9498 && g.liveSave().clock.reading[2] == 2);
	auto other = apps::Game::create(image, options);
	PT_CHECK(other && (*other)->load(g.save()).has_value());
	PT_CHECK(other && (*other)->garden() == g.garden() && (*other)->clock() == g.clock());
}

// 702's counts from the save (script-commands/700-799.md, Command 702): the Pokédex past 482 outside the skipped 11, a
// section 23 value at an even index, and section 12's word's low 20 bits.
void starsCounted() {
	sim::wild::DexBits caught{}, seen{};
	std::array<std::uint16_t, 10> values{};
	PT_CHECK(apps::savedStars(caught, seen, values, 0) == 0);
	for (std::size_t bit = 0; bit < 493; ++bit) {  // species bit + 1
		if (bit + 1 != 151 && bit + 1 != 493) {
			caught[bit / 8] = static_cast<std::uint8_t>(caught[bit / 8] | 1u << bit % 8);
		}
	}
	PT_CHECK(apps::savedStars(caught, seen, values, 0) == 0);  // caught but not seen
	seen = caught;
	PT_CHECK(apps::savedStars(caught, seen, values, 0) == 1);
	caught[0] = static_cast<std::uint8_t>(caught[0] & ~1);  // species 1 missing: 481
	values[1] = 100;
	PT_CHECK(apps::savedStars(caught, seen, values, 49 | 0xFFF00000u) == 0);
	values[8] = 100;
	PT_CHECK(apps::savedStars(caught, seen, values, 50) == 2 && apps::savedStars({}, {}, {}, 0) == 0);
}

// Zone 120's four patches: what is planted adds to the picture, and the plants sway together, 64 frames a picture.
void plantsDrawn(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::size_t kFirst = 58, kPatches = 4;
	apps::PlayOptions options = base;
	options.zone = 120;
	options.at = std::array<std::int32_t, 2>{609, 830};
	options.facing = sim::Facing::Right;
	auto game = apps::Game::create(image, options);
	const fs::Tree tree(image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(device.error());
	PT_CHECK(game.has_value() && renderer.has_value());
	if (!game || !renderer) {
		return;
	}
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
	PT_CHECK(drawing.has_value());
	if (!drawing) {
		return;
	}
	sim::FieldState state = (*game)->state();
	const auto shown = [&](const std::array<fb::Patch, kPatches> &patches) {
		sim::berries::Patches garden{};
		std::ranges::copy(patches, garden.begin() + kFirst);
		(*drawing)->showGarden(garden);
		auto scene = (*drawing)->at(state, 4.0f / 3);
		auto picture = scene ? renderer->render(*scene) : std::unexpected(render::Error{"no scene"});
		PT_CHECK(picture.has_value());
		return picture ? std::pair{scene->indices.size(), picture->rgba}
					   : std::pair{std::size_t{0}, std::vector<std::uint8_t>{}};
	};
	const auto patch = [](std::uint8_t berry, std::uint8_t stage, std::uint8_t moisture) {
		fb::Patch p;
		p.berry = berry;
		p.stage = stage;
		p.moisture = moisture;
		return p;
	};
	const auto empty = shown({});
	const auto seeds = shown({patch(7, 1, 0), patch(7, 1, 1), patch(7, 1, 51), {}});
	const std::array<fb::Patch, kPatches> plants{patch(7, 2, 100), patch(7, 3, 100), patch(7, 4, 100),
												 patch(7, 5, 100)};
	// A new look waits for the zones that are being read.
	constexpr int kTries = 500;
	constexpr std::size_t kQuad = 6;
	const std::size_t soil = (seeds.first - empty.first) / 3, whole = empty.first + kPatches * (soil + kQuad);
	auto grown = shown(plants);
	for (int n = 0; n < kTries && grown.first < whole; ++n) {
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
		grown = shown(plants);
	}
	PT_CHECK(soil > 0 && seeds.first == empty.first + 3 * soil && grown.first == whole);
	// The plants' part of the screen: the map's own pictures move elsewhere.
	const auto swayed = [&](std::uint64_t frames) {
		constexpr std::size_t kWide = 256, kLeft = 106, kRight = 166, kTop = 46, kBottom = 70;
		state.frames = frames;
		const auto rgba = shown(plants).second;
		std::vector<std::uint8_t> part;
		for (std::size_t y = kTop; y < kBottom && !rgba.empty(); ++y) {
			const auto row = rgba.begin() + static_cast<std::ptrdiff_t>(4 * y * kWide);
			part.insert(part.end(), row + 4 * kLeft, row + 4 * kRight);
		}
		return part;
	};
	constexpr std::uint64_t kSway = 64;
	const auto left = swayed(0), right = swayed(kSway);
	PT_CHECK(!left.empty() && left != right && swayed(kSway - 1) == left);
	PT_CHECK(swayed(2 * kSway - 1) == right && swayed(2 * kSway) == left);
}

}  // namespace pt::play_test
