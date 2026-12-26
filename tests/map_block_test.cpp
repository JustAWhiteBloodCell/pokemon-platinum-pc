// The map block's kinds (docs/design/map-blocks.md): the Canalave Gym's lifts and walls, on synthetic tables, and the
// player's ROM's when PT_ROM is set.
#include <cstdio>
#include <cstdlib>

#include "rom/rom.h"
#include "rom_fixture.h"
#include "script/map_block_bytes.h"
#include "sim/map_block.h"

using namespace pt;
using namespace pt::sim;
using namespace pt::sim::map_block;
using test::Blob;

namespace {

constexpr std::int32_t kTile = FieldWorld::kTileUnits;

// Lift 0 rises from (2, 0, 3) to (2, 10, 3); lift 1 slides along x from (5, 10, 6) to (8, 10, 6); lift 2 along z from
// (9, 20, 1) to (9, 20, 4). The rest are rises at (31, 0, 31). Floor 1's grid blocks (4, 6).
Blob lifts() {
	Blob b(kLifts * kLiftBytes, 0);
	const auto lift = [&](std::size_t i, std::uint32_t model, Spot a, Spot c, std::uint8_t fa, std::uint8_t fc) {
		const std::size_t at = i * kLiftBytes;
		test::put32(b, at, model);
		b[at + 4] = a.x, b[at + 5] = a.height, b[at + 6] = a.z;
		b[at + 7] = c.x, b[at + 8] = c.height, b[at + 9] = c.z;
		b[at + 10] = fa, b[at + 11] = fc;
	};
	for (std::size_t i = 0; i < kLifts; ++i) {
		lift(i, 0x128, {31, 0, 31}, {31, 10, 31}, 0, 1);
	}
	lift(0, 0x128, {2, 0, 3}, {2, 10, 3}, 0, 1);
	lift(1, 0x127, {5, 10, 6}, {8, 10, 6}, 1, 1);
	lift(2, 0x126, {9, 20, 1}, {9, 20, 4}, 2, 2);
	return b;
}

Blob grids() {
	Blob b(kFloors * kGridSide * kGridSide, 0);
	b[kGridSide * kGridSide + 6 * kGridSide + 4] = 1;
	return b;
}

FieldState at(std::int32_t x, std::int32_t height, std::int32_t z) {
	FieldState f;
	f.x = x;
	f.z = z;
	f.y = height * kTile;
	return f;
}

// Frames until the ride ends, at most `most`.
int ride(const Canalave &gym, std::uint32_t bits, FieldState &f, int most) {
	for (int n = 1; n <= most; ++n) {
		if (!rideFrame(gym, bits, f)) {
			return n;
		}
	}
	return most + 1;
}

void parses() {
	auto gym = parseCanalave(lifts(), grids());
	PT_CHECK(gym.has_value());
	if (!gym) {
		return;
	}
	PT_CHECK(gym->lifts[0].way == Way::Rise && gym->lifts[1].way == Way::AlongX && gym->lifts[2].way == Way::AlongZ);
	PT_CHECK((gym->lifts[1].ends[1] == Spot{8, 10, 6}) && gym->lifts[2].floors[0] == 2);
	Blob model = lifts();
	model[0] = 0x25;
	PT_CHECK(!parseCanalave(model, grids()));
	Blob off = lifts();
	off[4] = 32;
	PT_CHECK(!parseCanalave(off, grids()));
	Blob floor = lifts();
	floor[10] = 4;
	PT_CHECK(!parseCanalave(floor, grids()));
	PT_CHECK(!parseCanalave(Blob(kLiftBytes, 0), grids()));
	PT_CHECK(!parseCanalave(lifts(), Blob(16, 0)));
}

void walls() {
	auto gym = parseCanalave(lifts(), grids());
	PT_CHECK(gym.has_value());
	if (!gym) {
		return;
	}
	PT_CHECK(blocks(*gym, 10 * kTile, 4, 6) && !blocks(*gym, 0, 4, 6) && !blocks(*gym, 19 * kTile, 3, 6));
	PT_CHECK(blocks(*gym, 40 * kTile, 3, 6) && blocks(*gym, -1, 3, 6) && blocks(*gym, 0, 32, 0));
	PT_CHECK(floorOf(9 * kTile) == 0 && floorOf(10 * kTile) == 1 && floorOf(39 * kTile) == 3 && !floorOf(40 * kTile));
}

// Lift 0 rises 0.5 tile every other frame, 40 frames to 10 tiles; ridden again from the top it comes down. Lift 1,
// its bit set, is at x 8 and slides to 5, a tile every 4 frames.
void rides() {
	auto gym = parseCanalave(lifts(), grids());
	PT_CHECK(gym.has_value());
	if (!gym) {
		return;
	}
	std::uint32_t bits = 1u << 1;
	FieldState f = at(2, 0, 3);
	PT_CHECK(liftAt(*gym, bits, f) == 0 && !liftAt(*gym, bits, at(2, 10, 3)) && !liftAt(*gym, bits, at(5, 10, 6)));
	startRide(f, bits, 0);
	PT_CHECK(bits == 3 && f.liftRide == (map_block::Ride{0, 0}));
	PT_CHECK(rideFrame(*gym, bits, f) && f.y == 0);
	PT_CHECK(rideFrame(*gym, bits, f) && f.y == kTile / 2);
	PT_CHECK(ride(*gym, bits, f, 100) == 38 && f.y == 10 * kTile && !f.liftRide && f.x == 2 && f.z == 3);
	PT_CHECK(liftAt(*gym, bits, f) == 0);
	startRide(f, bits, 0);
	PT_CHECK(ride(*gym, bits, f, 100) == 40 && f.y == 0 && bits == 2);
	FieldState s = at(8, 10, 6);
	PT_CHECK(liftAt(*gym, bits, s) == 1);
	startRide(s, bits, 1);
	PT_CHECK(ride(*gym, bits, s, 100) == 12 && s.x == 5 && s.z == 6 && bits == 0);
	FieldState t = at(9, 20, 1);
	startRide(t, bits, 2);
	PT_CHECK(ride(*gym, bits, t, 100) == 12 && t.z == 4);
}

// The floors and the lifts on them show from 1, 11 and 21 tiles up; the lift ridden is where the player is.
void drawnModels() {
	auto gym = parseCanalave(lifts(), grids());
	PT_CHECK(gym.has_value());
	if (!gym) {
		return;
	}
	constexpr std::uint32_t kFirstFloor = 0x12C;
	const auto floorsAt = [&](std::int32_t y) {
		FieldState f = at(1, 0, 1);
		f.y = y;
		return std::ranges::count_if(gymModels(*gym, 0, f), [&](const GymModel &m) { return m.model >= kFirstFloor; });
	};
	PT_CHECK(floorsAt(0) == 0 && floorsAt(kTile - 1) == 0 && floorsAt(kTile) == 1);
	PT_CHECK(floorsAt(11 * kTile - 1) == 1 && floorsAt(11 * kTile) == 2 && floorsAt(21 * kTile) == 3);
	FieldState f = at(2, 0, 3);
	std::uint32_t bits = 0;
	startRide(f, bits, 0);
	f.y = 5 * kTile;
	const std::array<std::int32_t, 3> ridden{2 * kTile + kTile / 2, 5 * kTile, 3 * kTile + kTile / 2};
	PT_CHECK(std::ranges::contains(gymModels(*gym, bits, f), ridden, &GymModel::at));
}

// A save's block: values out of range and other zones' kinds are refused, with the state left as it was.
void blockBytes() {
	using script::MapBlockKind;
	struct Case {
		std::uint16_t zone;
		MapBlockKind kind;
		std::uint32_t first, second;
		bool taken;
	};
	constexpr std::uint32_t kRow4 = 4u << 16;  // the lift of zone 178
	for (const Case &c : {Case{122, MapBlockKind::Water, 2, 0, true}, {122, MapBlockKind::Water, 3, 0, false},
						  {93, MapBlockKind::Hearthome, 1, 0, true}, {93, MapBlockKind::Hearthome, 2, 0, false},
						  {35, MapBlockKind::Canalave, 0xFFFFFF, 0, true}, {35, MapBlockKind::Canalave, 0x1000000, 0, false},
						  {35, MapBlockKind::None, 0, 0, false}, {35, MapBlockKind::Water, 1, 0, false},
						  {133, MapBlockKind::Veilstone, 0, 0, true}, {155, MapBlockKind::Walkways, 3, 2, true},
						  {155, MapBlockKind::Walkways, 4, 1, false}, {155, MapBlockKind::Walkways, 1, 3, false},
						  {504, MapBlockKind::Tram, 2, 0, true}, {504, MapBlockKind::Tram, 3, 0, false},
						  {178, MapBlockKind::Lift, kRow4 | 1, 0, true}, {178, MapBlockKind::Lift, kRow4 | 2, 1, false},
						  {176, MapBlockKind::Lift, kRow4 | 1, 1, false}, {178, MapBlockKind::Lift, 0xFFFF0000, 1, false},
						  {342, MapBlockKind::None, 0, 0, true}, {342, MapBlockKind::Canalave, 1, 0, false}}) {
		Blob b(script::kSpecialSlotSize, 0);
		test::put32(b, 0, static_cast<std::uint32_t>(c.kind));
		test::put32(b, 4, c.first);
		test::put32(b, 8, c.second);
		const std::span<const std::uint8_t, script::kSpecialSlotSize> bytes(b);
		script::ScriptState s;
		PT_CHECK(script::takeMapBlock(s, c.zone, bytes) == c.taken);
		if (!c.taken) {
			PT_CHECK(s == script::ScriptState{});
		} else if (c.kind != MapBlockKind::None) {
			const auto back = script::mapBlockBytes(s, c.zone);
			PT_CHECK(back && std::ranges::equal(*back, b));
			script::emptyMapBlock(s);
			PT_CHECK(s == script::ScriptState{});
		}
	}
}

void saved() {
	FieldState f = at(2, 10, 3);
	f.liftRide = map_block::Ride{5, 17};
	auto back = load(save(f));
	PT_CHECK(back && back->liftRide == f.liftRide);
}

// A synthetic gym: a row z 5 with a wall at x 9, a Stop at x 2 and a fixed bag at (5, 8); (6, 5) lets a bag go only
// up or down, (7, 5) not left.
Veilstone veilstone() {
	Blob pushable(kPushable * kBagBytes, 0), fixed(kFixed * kBagBytes, 0), rails(kGridSide * kGridSide, 1);
	for (std::size_t i = 0; i < kPushable; ++i) {
		test::put32(pushable, i * kBagBytes, 1);
		test::put32(pushable, i * kBagBytes + 4, kBagTableZ + 1);
	}
	for (std::size_t i = 0; i < kFixed; ++i) {
		test::put32(fixed, i * kBagBytes, 5);
		test::put32(fixed, i * kBagBytes + 4, kBagTableZ + 8);
	}
	for (std::size_t x = 1; x < 9; ++x) {
		rails[5 * kGridSide + x] = 0;
	}
	for (std::size_t z = 3; z < 12; ++z) {
		rails[z * kGridSide + 5] = 0;
	}
	rails[5 * kGridSide + 2] = 4;
	rails[5 * kGridSide + 6] = 3;
	rails[5 * kGridSide + 7] = 5;
	auto gym = parseVeilstone(pushable, fixed, rails);
	PT_CHECK(gym.has_value());
	return gym ? *gym : Veilstone{};
}

void bags() {
	const Veilstone gym = veilstone();
	PT_CHECK((gym.pushable[0] == BagTile{1, 1}) && (gym.fixed[10] == BagTile{5, 8}));
	PT_CHECK(gym.rails[5 * kGridSide + 7] == Rail::NotLeft);
	PT_CHECK(slideLength(gym, gym.fixed, {4, 5}, Facing::Right) == 4);  // to the wall at 9
	PT_CHECK(slideLength(gym, gym.fixed, {4, 5}, Facing::Left) == 2);   // onto the Stop at 2
	PT_CHECK(slideLength(gym, gym.fixed, {2, 5}, Facing::Left) == 1);   // off the Stop, to the wall at 0
	PT_CHECK(slideLength(gym, gym.fixed, {5, 5}, Facing::Down) == 2);   // to the fixed bag at (5, 8)
	PT_CHECK(slideLength(gym, gym.fixed, {5, 5}, Facing::Up) == 2);
	PT_CHECK(slideLength(gym, gym.fixed, {6, 5}, Facing::Right) == 0 && slideLength(gym, gym.fixed, {7, 5}, Facing::Left) == 0);
	PT_CHECK(slideLength(gym, gym.fixed, {7, 5}, Facing::Right) == 1 && slideLength(gym, gym.fixed, {8, 5}, Facing::Right) == 0);
	PT_CHECK(slideLength(gym, {}, {5, 5}, Facing::Down) == 6);  // the stack broken: to the wall at 12
	PT_CHECK(slideEnds(2) == 93 && slideEnds(0) == kSlideBase);
	Blob rails(kGridSide * kGridSide, 6), table(kPushable * kBagBytes, 0);
	PT_CHECK(!parseVeilstone(table, Blob(kFixed * kBagBytes, 0), rails));
	PT_CHECK(!parseVeilstone(Blob(4, 0), Blob(kFixed * kBagBytes, 0), Blob(kGridSide * kGridSide, 0)));
	test::put32(table, 4, 40);
	PT_CHECK(!parseVeilstone(table, Blob(kFixed * kBagBytes, 0), Blob(kGridSide * kGridSide, 0)));
}

// The push: standing at (3, 5) facing right with a bag at (4, 5), the bag slides 4 tiles; it is on (8, 5) from frame
// 125. A bag that cannot move only swings. A stack, a walk or another way pushes none.
void bagPushes() {
	const Veilstone gym = veilstone();
	FieldState f;
	f.x = 3, f.z = 5, f.facing = Facing::Right;
	Person bag;
	bag.index = 7, bag.id = kBagId, bag.x = 4, bag.z = 5;
	f.people = {bag};
	const auto slide = bagPush(gym, f, Facing::Right);
	PT_CHECK((slide == BagSlide{7, static_cast<std::uint8_t>(Facing::Right), 4, 0}));
	PT_CHECK(!bagPush(gym, f, Facing::Left));
	FieldState walking = f;
	walking.motion = Motion::Walk;
	PT_CHECK(!bagPush(gym, walking, Facing::Right));
	FieldState stuck = f;
	stuck.x = 5, stuck.people[0].x = 6;  // (6, 5) lets a bag go only up or down
	PT_CHECK((bagPush(gym, stuck, Facing::Right) == BagSlide{7, static_cast<std::uint8_t>(Facing::Right), 0, 0}));
	FieldState fixedBag = f;
	fixedBag.x = 5, fixedBag.z = 7, fixedBag.facing = Facing::Down, fixedBag.people[0].x = 5, fixedBag.people[0].z = 8;
	fixedBag.people[0].index = kBagFirstIndex;
	PT_CHECK(!bagPush(gym, fixedBag, Facing::Down));
	f.bagSlide = slide;
	int on = -1, frames = 0;
	while (f.bagSlide) {
		slideFrame(f);
		++frames;
		if (on < 0 && f.people[0].x == 8) {
			on = frames;
		}
	}
	PT_CHECK(on == slideEnds(4) && frames == pushEnds(*slide) && f.people[0].z == 5);
	f.bagSlide = BagSlide{7, 3, 4, 20};
	auto back = load(save(f));
	PT_CHECK(back && back->bagSlide == f.bagSlide);
}

// tools/harness/map_block_bags.py: how long after the bag stops the player is free, by way and tiles; the camera's way
// with a far slide and back; the sounds; the stack past the bag broken.
void pushFrames() {
	struct Case {
		Facing way;
		std::uint8_t tiles;
		int swing, free;
	};
	for (const Case &c : {Case{Facing::Right, 2, 104, 104}, Case{Facing::Left, 3, 106, 106}, Case{Facing::Up, 4, 104, 140},
						  Case{Facing::Up, 5, 106, 150}, Case{Facing::Down, 16, 110, 242}}) {
		BagSlide slide{kBagFirstIndex + kFixed, static_cast<std::uint8_t>(c.way), c.tiles, 0};
		const int stop = slideEnds(c.tiles);
		PT_CHECK(swingEnds(slide) - stop == c.swing && pushEnds(slide) - stop == c.free);
		const bool goes = c.free > c.swing;
		std::int32_t before = 0;
		for (slide.frame = 0; slide.frame < pushEnds(slide); ++slide.frame) {
			const BagPose pose = bagPose(slide);
			PT_CHECK(pose.moved >= before && pose.moved <= c.tiles * 0x10000);
			PT_CHECK(slide.frame < stop || pose.moved == c.tiles * 0x10000);
			before = pose.moved;
		}
		slide.frame = static_cast<std::uint16_t>(stop + 10);
		PT_CHECK(bagCamera(slide) == (goes ? c.tiles * 0x10000 : 0));
		slide.frame = 72;
		PT_CHECK(bagCamera(slide) == (goes ? 0x8000 : 0));
		slide.frame = static_cast<std::uint16_t>(swingEnds(slide) + 3);
		PT_CHECK(bagCamera(slide) == (goes ? c.tiles * 0x10000 - 0x4000 : 0));
	}
	FieldState f;
	Person bag, stack;
	bag.index = kBagFirstIndex + kFixed, bag.id = kBagId, bag.x = 16, bag.z = 10;
	stack.index = kBagFirstIndex + 6, stack.id = kBagId, stack.x = 19, stack.z = 10;
	f.people = {stack, bag};
	f.bagSlide = BagSlide{bag.index, static_cast<std::uint8_t>(Facing::Right), 2, 0};
	std::vector<std::pair<int, std::uint16_t>> started;
	int stopped = 0, gone = 0, breaking = 0;
	for (int k = 1; f.bagSlide; ++k) {
		const BagSounds heard = slideFrame(f);
		for (const std::uint16_t sound : heard.started) {
			started.emplace_back(k, sound);
		}
		stopped = heard.stopped == 0x54C ? k : stopped;
		gone = gone == 0 && f.people.size() == 1 ? k : gone;
		breaking = breaking == 0 && brokenStack(f) ? k : breaking;
	}
	PT_CHECK((started == std::vector<std::pair<int, std::uint16_t>>{
							 {3, 0x557}, {61, 0x54C}, {93, 0x557}, {93, 0x54D}, {101, 0x62A}}));
	PT_CHECK(stopped == 93 && breaking == 101 && gone == 191 && f.people[0].x == 18);
	f.bagSlide = BagSlide{bag.index, static_cast<std::uint8_t>(Facing::Right), 0, 0};
	int frames = 0;
	for (; f.bagSlide; ++frames) {
		PT_CHECK((slideFrame(f).started == std::vector<std::uint16_t>{0x557}) == (frames == 0));
	}
	PT_CHECK(frames == 107 && f.people[0].x == 18);
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("map_block_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	auto gym = readCanalave(*image);
	PT_CHECK(gym.has_value());
	if (!gym) {
		std::fprintf(stderr, "%s\n", gym.error().message.c_str());
		return;
	}
	// tools/harness/map_block_canalave.py: lift 1 rises from (11, 0, 13); lift 10 slides along x from 11 to 18 at
	// height 10; floor 1's grid frees (10, 13) and blocks (9, 13). The grids block 638, 678, 773 and 925 tiles.
	PT_CHECK((gym->lifts[1].ends[0] == Spot{11, 0, 13}) && (gym->lifts[1].ends[1] == Spot{11, 10, 13}));
	PT_CHECK(gym->lifts[10].way == Way::AlongX && gym->lifts[10].ends[0].x == 11 && gym->lifts[10].ends[1].x == 18);
	PT_CHECK(!blocks(*gym, 10 * kTile, 10, 13) && blocks(*gym, 10 * kTile, 9, 13));
	const std::array<int, kFloors> counts{638, 678, 773, 925};
	for (std::size_t f = 0; f < kFloors; ++f) {
		PT_CHECK(std::ranges::count_if(gym->grids[f], [](std::uint8_t b) { return b != 0; }) == counts[f]);
	}
	// tools/harness/map_block_bags.py: each push's slide on the ROM's tables.
	auto bags = readVeilstone(*image);
	PT_CHECK(bags.has_value());
	if (!bags) {
		return;
	}
	PT_CHECK((bags->pushable[5] == BagTile{16, 10}) && (bags->fixed[5] == BagTile{12, 10}));
	PT_CHECK(slideLength(*bags, bags->fixed, {16, 10}, Facing::Right) == 2 && slideLength(*bags, bags->fixed, {8, 7}, Facing::Right) == 3);
	PT_CHECK(slideLength(*bags, bags->fixed, {16, 10}, Facing::Left) == 3 && slideLength(*bags, bags->fixed, {21, 24}, Facing::Up) == 4);
	PT_CHECK(slideLength(*bags, bags->fixed, {20, 17}, Facing::Up) == 5 && slideLength(*bags, bags->fixed, {23, 11}, Facing::Down) == 16);
	PT_CHECK(slideLength(*bags, bags->fixed, {4, 22}, Facing::Down) == 0);
}

}  // namespace

int main() {
	parses();
	walls();
	rides();
	saved();
	blockBytes();
	drawnModels();
	bags();
	bagPushes();
	pushFrames();
	playersRom();
	return test::finish("map_block_test");
}
