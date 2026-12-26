// Blocking, the gym, walkways, listed people, level scripts, height, warps, followers and zones by cell, and the
// same states across a save (field_test.cpp runs them).

#include "field_test_parts.h"
#include "sim/clock.h"

void blocked() {
	Run r;
	r.state = {0, 4, 4, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	r.step(right);
	PT_CHECK(r.state.motion == Motion::Bump);
	r.hold(right);
	PT_CHECK(r.state.x == 4 && r.state.motion == Motion::Stand);
	// Off the grid's edge is blocked too.
	r.state = {0, 0, 0, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	r.hold(up);
	PT_CHECK(r.state.z == 0);
	r.state.facing = Facing::Left;
	r.hold(left);
	PT_CHECK(r.state.x == 0);
}

// The gym's grid for the count in 0x404B blocks tiles the map leaves open; other zones and counts past 4 have none.
void gymGrid() {
	Run r;
	r.state = {2, 11, 20, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	r.hold(up);
	PT_CHECK(r.state.z == 20 && r.state.motion == Motion::Stand);
	PT_CHECK(script::setVariable(r.scripts, script::kGymTurnVariable, 1).has_value());
	r.hold(up);
	PT_CHECK(r.state.z == 19);
	r.state.facing = Facing::Right;
	r.hold(right);
	PT_CHECK(r.state.x == 11);
	PT_CHECK(script::setVariable(r.scripts, script::kGymTurnVariable, 0).has_value());
	r.hold(right);
	PT_CHECK(r.state.x == 12);
	PT_CHECK(r.world.gymBlocks(2, 11, 19, 0) == true && r.world.gymBlocks(2, 11, 19, 1) == false);
	PT_CHECK(r.world.gymBlocks(0, 11, 19, 0) == false && r.world.gymBlocks(2, 11, 19, 5) == false);
	PT_CHECK(r.world.gymBlocks(2, 4, 19, 0) == false && r.world.gymBlocks(2, 11, 20, 0) == false);
}

// The walkways' rectangles for the room and rotation block tiles the map leaves open, in any zone.
void walkways() {
	Run r;
	r.state = {0, 11, 18, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	r.scripts.walkways = script::Walkways{0, 1};
	r.hold(right);
	PT_CHECK(r.state.x == 11);
	r.scripts.walkways->rotation = 0;
	r.hold(right);
	PT_CHECK(r.state.x == 12);
	PT_CHECK(r.world.walkwayBlocks(12, 18, sim::kNoWalkways) == false);
	PT_CHECK(r.world.walkwayBlocks(13, 18, 1) == true && r.world.walkwayBlocks(14, 18, 1) == false);
	PT_CHECK(r.world.walkwayBlocks(30, 30, 0) == true && r.world.walkwayBlocks(30, 30, 2) == false);
	PT_CHECK(r.world.walkwayBlocks(12, 18, 4) == false && r.world.walkwayBlocks(12, 18, 12) == false);
}

// The first entry of a kind gives its number; rows give the first whose variable holds its value, read as operands.
// Zone 5's listed people (field-movement.md, Listed people): those whose condition holds, the first record of an id,
// and the zone below's; then 785 adds one only it puts up and 786 takes one away. A person is up by zone and id.
void listedPeople() {
	Run r;
	PT_CHECK(script::setVariable(r.scripts, sim::kProgressVariable, 3).has_value());
	auto p = r.world.people(5, r.scripts);
	PT_CHECK(p.has_value());
	if (!p)
		return;
	std::vector<std::pair<std::uint16_t, std::int32_t>> got;
	for (const sim::Person &q : *p)
		got.emplace_back(q.id, q.x);
	PT_CHECK((got == std::vector<std::pair<std::uint16_t, std::int32_t>>{{128, 4}, {129, 6}, {131, 8}, {133, 40}}));
	PT_CHECK((*p)[1].index == sim::kFirstListedIndex + 2 && (*p)[3].index == sim::kFirstListedIndex + 7);
	// Zone 6 has no zone below: its own list alone.
	auto six = r.world.listed(6);
	PT_CHECK(six && six->size() == 1 && (*six)[0].zone == 6);
	// At progress 4 zone 5's own 133 is up beside zone 6's: the game tests the zone with the id (distortion-world.md,
	// Listed people at a field start).
	{
		script::ScriptState four = r.scripts;
		PT_CHECK(script::setVariable(four, sim::kProgressVariable, 4).has_value());
		auto both = r.world.people(5, four);
		PT_CHECK(both && std::ranges::count(*both, std::uint16_t{133}, &sim::Person::id) == 2);
	}

	r.state.zone = 5;
	r.state.people = *p;
	r.scripts.listedPeople = {{130, false}, {128, false}, {140, false}, {131, true}};
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && r.scripts.listedPeople.empty());
	const auto count = [&](std::uint16_t id) { return std::ranges::count(r.state.people, id, &sim::Person::id); };
	PT_CHECK(count(130) == 1 && count(128) == 1 && count(131) == 0 && count(140) == 0);
	PT_CHECK(r.state.people.back().x == 7 && r.state.people.back().index == sim::kFirstListedIndex + 3);

	// 434 hides id 129 from drawing and 433 shows it again, in order; the person stays, and the state saves it.
	r.scripts.peopleShown = {{129, false}, {133, false}, {133, true}};
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && r.scripts.peopleShown.empty());
	const auto unseen = [&](std::uint16_t id) {
		return std::ranges::find(r.state.people, id, &sim::Person::id)->unseen;
	};
	PT_CHECK(unseen(129) && !unseen(133) && count(129) == 1 && sim::load(sim::save(r.state)) == r.state);
	// With the player's id they do the same to the player, and to nobody else.
	r.scripts.peopleShown = {{script::kPlayerObject, false}};
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && r.state.unseen && !unseen(133));
	PT_CHECK(sim::load(sim::save(r.state)) == r.state);
	r.scripts.peopleShown = {{script::kPlayerObject, true}};
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && !r.state.unseen && unseen(129));

	// 693's tile becomes the escape location, facing down, and is cleared.
	r.scripts.escapePoint = script::EscapePoint{.zone = 266, .x = 762, .z = 714};
	PT_CHECK(r.world.place(r.state, r.scripts).has_value() && !r.scripts.escapePoint);
	PT_CHECK((r.state.escape == sim::Location{266, 762, 714, sim::Facing::Down}));
}

// Overlay 9's table: two zones, the second with a list that ends at once; then damage.
void listedTable() {
	constexpr std::uint32_t base = 0x02000000;
	std::vector<std::uint8_t> code(sim::kListedTable + 0x100);
	const auto put32 = [&](std::size_t at, std::uint32_t v) {
		for (std::size_t i = 0; i < 4; ++i)
			code[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
	};
	const std::size_t list = sim::kListedTable + 0x20, record = sim::kListedTable + 0x40, empty = list + 8;
	put32(sim::kListedTable, 579), put32(sim::kListedTable + 4, base + static_cast<std::uint32_t>(list));
	put32(sim::kListedTable + 8, 580), put32(sim::kListedTable + 12, base + static_cast<std::uint32_t>(empty));
	put32(list, base + static_cast<std::uint32_t>(record));
	code[record] = 2, code[record + 2] = 1;                // kind 2, bit 1
	code[record + 8] = 128, code[record + 10] = 84;        // id 128, look 84
	code[record + 0x20] = 75, code[record + 0x22] = 68;    // tile (75, 68)
	code[record + 0x26] = 0x81;                            // height 0x810000
	auto t = sim::parseListed(code, base);
	PT_CHECK(t && t->size() == 2 && t->at(580).empty() && t->at(579).size() == 1);
	if (t && t->contains(579) && t->at(579).size() == 1) {
		const sim::ListedRecord &r = t->at(579)[0];
		PT_CHECK(r.when == sim::ListedWhen::BitSet && r.value == 1 && r.person.id == 128 && r.person.look == 84);
		PT_CHECK(r.person.x == 75 && r.person.z == 68 && r.person.height == 0x81);
	}
	auto bad = code;
	bad[record] = 9;  // no such kind
	PT_CHECK(!sim::parseListed(bad, base));
	bad = code;
	put32(list, base + static_cast<std::uint32_t>(code.size()) - 4);  // a record past the end
	PT_CHECK(!sim::parseListed(code, base));
	PT_CHECK(!sim::parseListed(std::span(code).first(sim::kListedTable + 4), base));  // the table cut short
}

// Overlay 9's hole table: two rows and the end row; then an unknown zone, a missing end, and the table cut short.
void holeTable() {
	std::vector<std::uint8_t> code(sim::kHoleTable + 4 * sim::kHoleRowSize);
	const auto put = [&](std::size_t at, std::uint32_t v, std::size_t n) {
		for (std::size_t i = 0; i < n; ++i)
			code[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
	};
	const auto row = [&](std::size_t k, std::uint32_t zone, std::uint16_t x, std::uint16_t z, std::uint32_t value) {
		const std::size_t at = sim::kHoleTable + k * sim::kHoleRowSize;
		put(at, zone, 4), put(at + 4, x, 2), put(at + 6, z, 2), put(at + 8, value, 4);
	};
	row(0, 579, 76, 68, sim::kPitValue), row(1, 580, 0xFFFF, 67, 0xFFFFFFFF), row(2, sim::kHolesEnd, 0, 0, 0);
	auto t = sim::parseHoles(code);
	PT_CHECK(t && (*t == std::vector<sim::Hole>{{579, 76, 68, sim::kPitValue}, {580, -1, 67, 0xFFFFFFFF}}));
	auto bad = code;
	bad[sim::kHoleTable + sim::kHoleRowSize] = 0xFF, bad[sim::kHoleTable + sim::kHoleRowSize + 1] = 0x02;  // zone 767
	PT_CHECK(!sim::parseHoles(bad));
	row(2, 579, 0, 0, 0), row(3, 579, 0, 0, 0);  // no end row before the bytes end
	PT_CHECK(!sim::parseHoles(code));
	PT_CHECK(!sim::parseHoles(std::span(code).first(sim::kHoleTable + 2)));
	// The kind of fall a hole's value gives with the progress word.
	PT_CHECK(sim::fallKind(sim::kPitValue, 0) == sim::FallKind::Sink);
	PT_CHECK(sim::fallKind(7, 0) == sim::FallKind::Fill && sim::fallKind(7, 1U << 7) == sim::FallKind::Through);
	PT_CHECK(sim::fallKind(0xFFFFFFFF, 0) == sim::FallKind::Through);
}

void levelScripts() {
	Run r;
	using sim::LevelKind;
	constexpr int none = -1, failed = -2;
	auto number = [&](std::uint16_t zone, LevelKind kind) {
		auto n = r.world.levelScript(zone, kind, r.scripts);
		return !n ? failed : *n ? int{**n} : none;
	};
	PT_CHECK(number(0, LevelKind::Entry) == 5);
	PT_CHECK(number(0, LevelKind::Start) == 6);
	PT_CHECK(number(0, LevelKind::Built) == none);
	PT_CHECK(number(1, LevelKind::Entry) == none);
	PT_CHECK(number(2, LevelKind::Entry) == failed);
	// Every variable 0: rows 2 (0x4002 = 0x4003) and 3 hold; the first of them wins.
	PT_CHECK(number(0, LevelKind::Rows) == 8);
	PT_CHECK(script::setVariable(r.scripts, 0x4001, 3).has_value());
	PT_CHECK(number(0, LevelKind::Rows) == 7);
	PT_CHECK(script::setVariable(r.scripts, 0x4001, 1).has_value());
	PT_CHECK(script::setVariable(r.scripts, 0x4003, 2).has_value());
	PT_CHECK(number(0, LevelKind::Rows) == none);
}

// Overlay 8's walkway tables: a synthetic overlay, read; then a pointer outside it and a list past its rectangles.
void walkwayTables() {
	constexpr std::uint32_t base = 0x02249960;
	constexpr std::size_t data = sim::kWalkwayLists + 0x40;  // the props, rectangles and lists go after the tables
	std::vector<std::uint8_t> code(data + 0x200);
	std::size_t next = data;
	for (std::size_t n = 0; n < script::kWalkwayRooms; ++n) {
		test::put32(code, sim::kWalkwayProps + 4 * n, static_cast<std::uint32_t>(base + next));
		for (std::size_t i = 0; i < sim::kWalkwayPropCounts[n]; ++i, next += sim::kWalkwayPropSize) {
			test::put32(code, next, static_cast<std::uint32_t>(458 + n));
			code[next + 4] = static_cast<std::uint8_t>(i);
			code[next + 7] = 9;
		}
		test::put32(code, sim::kWalkwayRects + 4 * n, static_cast<std::uint32_t>(base + next));
		for (std::size_t i = 0; i < 2; ++i, next += sim::kWalkwayRectSize) {
			code[next] = static_cast<std::uint8_t>(10 * n + i);
			code[next + 2] = 2;
			code[next + 3] = 1;
		}
		const std::size_t list = sim::kWalkwayLists + n * sim::kWalkwayListSize;
		test::put32(code, list, 1);
		for (std::size_t r = 0; r < script::kRotations; ++r, ++next) {
			test::put32(code, list + 4 + 4 * r, static_cast<std::uint32_t>(base + next));
			code[next] = static_cast<std::uint8_t>(r % 2);
		}
	}
	auto rooms = sim::parseWalkways(code, base);
	PT_CHECK(rooms.has_value());
	if (rooms) {
		const sim::WalkwayRoom &two = (*rooms)[2];
		PT_CHECK(two.props.size() == 13 && two.props[12] == (sim::WalkwayProp{460, 12, 0, 0, 9}));
		PT_CHECK(two.rects.size() == 2 && two.rects[1] == (sim::WalkwayRect{21, 0, 2, 1}));
		PT_CHECK(two.blocking[3] == std::vector<std::uint8_t>{1});
	}
	std::vector<std::uint8_t> outside = code;
	test::put32(outside, sim::kWalkwayRects + 4, base - 4);
	PT_CHECK(!sim::parseWalkways(outside, base));
	std::vector<std::uint8_t> past = code;
	test::put32(past, sim::kWalkwayLists, 0x1000);
	PT_CHECK(!sim::parseWalkways(past, base));
	PT_CHECK(!sim::parseWalkways(std::span(code).first(sim::kWalkwayLists), base));
	PT_CHECK(!sim::parseWalkways(code, base + 0x10000));
}

void height() {
	Run r;
	r.state = {0, 15, 20, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	r.hold(right);
	PT_CHECK(r.state.x == 16 && r.state.y == fx(8));
	r.state.facing = Facing::Left;
	r.hold(left);
	PT_CHECK(r.state.x == 15 && r.state.y == 0);
}

void warps() {
	Run r;
	r.state = {0, 10, 9, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	r.hold(down);
	PT_CHECK(r.state.zone == 1 && r.state.x == 3 && r.state.z == 7 && r.state.y == fx(2));
	// Holds alternate with the pad's frames: each starts on an even frame. The arrival is an exit mat: stepping off and
	// back on does not warp; walking down off it does, even into its wall.
	r.hold(left);
	r.hold(left);
	PT_CHECK(r.state.zone == 1 && r.state.x == 2);
	r.hold(right);
	r.hold(right);
	PT_CHECK(r.state.zone == 1 && r.state.x == 3 && r.state.z == 7);
	r.hold(down);  // a turn
	PT_CHECK(r.state.zone == 1 && r.state.facing == Facing::Down);
	r.step(down);
	PT_CHECK(r.state.zone == 0 && r.state.x == 10 && r.state.z == 10);
	// The side exit (0x62) and the lower exit (0x6F) warp only on their own direction, pressed on the tile.
	for (const auto &[x, key, facing] : {std::tuple{4, right, Facing::Right}, std::tuple{7, down, Facing::Down}}) {
		Run e;
		e.state = {1, x, facing == Facing::Down ? 6 : 7, fx(2), facing, Motion::Stand, 0, 0, 1};
		e.hold(key);
		PT_CHECK(e.state.zone == 1 && e.state.x == (facing == Facing::Down ? 7 : 5) && e.state.z == 7);
		e.step(key);
		PT_CHECK(e.state.zone == 0 && e.state.x == 10 && e.state.z == 10);
	}

	// 645: a warp sent elsewhere leads to its new zone's warp of the same arrival; a change for a warp the zone does
	// not have is dropped; the save holds the changes, and a new zone drops them.
	Run s;
	s.state = {0, 10, 9, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	PT_CHECK(s.world.enter(s.state).has_value());
	script::ScriptState scripts;
	scripts.warpChanges = {{0, 1}, {2, 1}, {0, 3}};
	PT_CHECK(s.world.place(s.state, scripts).has_value() && scripts.warpChanges.empty());
	PT_CHECK((s.state.warps == std::vector<script::WarpChange>{{0, 3}}));
	PT_CHECK(sim::load(sim::save(s.state)) == s.state);
	auto bad = s.state;
	bad.warps = {{0, 3}, {0, 2}};
	PT_CHECK(!sim::load(sim::save(bad)).has_value());
	s.hold(down);
	PT_CHECK(s.state.zone == 3 && s.state.x == 40 && s.state.z == 1 && s.state.warps.empty());

	// 107 (tools/harness/script_player_shift.py): the player drawn shifted by the last asked, the camera moved by
	// each, read without a sign; the save holds both, and a warp drops them.
	{
		Run h;
		h.state = {0, 10, 9, 0, Facing::Down, Motion::Stand, 0, 0, 1};
		PT_CHECK(h.world.enter(h.state).has_value());
		const auto at = sim::cameraPosition(h.state);
		script::ScriptState asked;
		constexpr std::int32_t kSixteenth = 1 << 12;
		for (const std::array<std::uint16_t, 3> shift : {std::array<std::uint16_t, 3>{8, 2, 3}, {1, 0, 0}}) {
			asked.playerShift = shift;
			PT_CHECK(h.world.place(h.state, asked).has_value() && !asked.playerShift);
		}
		PT_CHECK((h.state.drawShift == std::array<std::int32_t, 3>{kSixteenth, 0, 0}));
		PT_CHECK((sim::cameraPosition(h.state) ==
				  std::array<std::int32_t, 3>{at[0] + 9 * kSixteenth, at[1] + 2 * kSixteenth, at[2] + 3 * kSixteenth}));
		asked.playerShift = std::array<std::uint16_t, 3>{0xFFF8, 0, 0};
		PT_CHECK(h.world.place(h.state, asked).has_value() && h.state.drawShift[0] == 0xFFF8 * kSixteenth);
		PT_CHECK(sim::load(sim::save(h.state)) == h.state);
		h.hold(down);
		constexpr std::array<std::int32_t, 3> kNone{};
		PT_CHECK(h.state.zone != 0 && h.state.drawShift == kNone && h.state.cameraShift == kNone);
	}

	// 394: a moved warp is taken on its new tile and not on its old one; a move of a warp the zone does not have is
	// dropped, a later move of the same warp wins; the save holds the moves, and a new zone drops them.
	Run t;
	t.state = {0, 10, 9, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	PT_CHECK(t.world.enter(t.state).has_value());
	scripts.warpMoves = {{0, 4, 4}, {1, 5, 5}, {0, 11, 9}};
	PT_CHECK(t.world.place(t.state, scripts).has_value() && scripts.warpMoves.empty());
	PT_CHECK((t.state.movedWarps == std::vector<script::WarpMove>{{0, 11, 9}}));
	PT_CHECK(sim::load(sim::save(t.state)) == t.state);
	auto twice = t.state;
	twice.movedWarps = {{0, 11, 9}, {0, 2, 2}};
	PT_CHECK(!sim::load(sim::save(twice)).has_value());
	twice.movedWarps = {{8, 11, 9}};
	PT_CHECK(!sim::load(sim::save(twice)).has_value());
	const auto moved = t.state;
	// The warp's old tile is blocked (bit 15): with the warp moved away it no longer opens (field-movement.md, Warps).
	t.hold(down);
	PT_CHECK(t.state.zone == 0 && t.state.x == 10 && t.state.z == 9);
	t.state = moved;
	t.state.facing = Facing::Right;
	t.hold(right);
	PT_CHECK(t.state.zone == 1 && t.state.x == 3 && t.state.z == 7 && t.state.movedWarps.empty());
	// A warp on a plain tile is not taken (field-movement.md, Warps): moved to (12, 9), the walk ends there.
	t.state = moved;
	t.state.movedWarps = {{0, 12, 9}};
	t.state.x = 11;
	t.state.facing = Facing::Right;
	t.hold(right);
	PT_CHECK(t.state.zone == 0 && t.state.x == 12 && t.state.z == 9);

	// 395: the field keeps a sign's latest tile for the zone; the save holds them; a new zone drops them.
	Run u;
	u.state = {0, 10, 9, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	PT_CHECK(u.world.enter(u.state).has_value());
	scripts.signMoves = {{1, 243, 654}, {0, 4, 4}, {1, 243, 650}};
	scripts.warpMoves = {{0, 11, 9}};  // the way to zone 1, as above
	PT_CHECK(u.world.place(u.state, scripts).has_value() && scripts.signMoves.empty());
	PT_CHECK((u.state.movedSigns == std::vector<script::WarpMove>{{1, 243, 650}, {0, 4, 4}}));
	PT_CHECK(sim::load(sim::save(u.state)) == u.state);
	auto signTwice = u.state;
	signTwice.movedSigns = {{1, 2, 2}, {1, 3, 3}};
	PT_CHECK(!sim::load(sim::save(signTwice)).has_value());
	u.state.facing = Facing::Right;
	u.hold(right);
	PT_CHECK(u.state.zone == 1 && u.state.movedSigns.empty());
}

// The pad is read every other frame: a press held only on an odd frame does nothing.
void everyOtherFrame() {
	Run r;
	r.state = {0, 2, 2, 0, Facing::Right, Motion::Stand, 0, 0, 0};
	r.step(left);  // frame 1
	PT_CHECK(r.state.facing == Facing::Right && r.state.motion == Motion::Stand);
	r.step(left);  // frame 2
	PT_CHECK(r.state.facing == Facing::Left && r.state.motion == Motion::Turn);
}

// Movement 0x30: as the player starts a step, the follower steps toward the tile the player leaves, over the same
// frames, facing that way; a turn alone does not move them; they do not block the player, who takes their tile; a
// run is a walk as fast; one two tiles behind takes one step, along x first.
void follower() {
	Run r;
	r.state = {2, 20, 5, 0, Facing::Right, Motion::Stand, 0, 0, 1};  // the pad is read on the next frame
	sim::Person p;
	p.id = 3, p.movement = 0x30, p.x = 19, p.z = 5;
	r.state.people = {p};
	const sim::Person &f = r.state.people[0];
	r.step(right);
	PT_CHECK(r.state.motion == Motion::Walk && f.motion == Motion::Walk && f.facing == Facing::Right &&
			 f.length == r.state.length && f.x == 19);
	r.hold(right);
	PT_CHECK(r.state.x == 21 && f.x == 20 && f.z == 5 && f.motion == Motion::Stand);
	r.hold(down);  // a turn
	PT_CHECK(r.state.facing == Facing::Down && f.x == 20 && f.motion == Motion::Stand);
	r.hold(left);  // a turn
	r.hold(left);  // onto the follower's tile: they take the player's
	PT_CHECK(r.state.x == 20 && f.x == 21 && f.facing == Facing::Right);
	r.hold(FieldInput{-1, 0, true});  // a run
	PT_CHECK(r.state.x == 19 && f.x == 20 && f.facing == Facing::Left);
	r.state.people[0].x = 22, r.state.people[0].z = 6;
	r.hold(left);
	PT_CHECK(r.state.x == 18 && f.x == 21 && f.z == 6);
	PT_CHECK(sim::load(sim::save(r.state)) == r.state);
}

void zonesByCell() {
	Run r;
	r.state = {2, 31, 5, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	// 108: a kept person walks with the player into the next zone; one let go stays behind.
	script::ScriptState scripts;
	sim::Person a, b;
	a.id = 6, a.x = 30, a.z = 5;
	b.id = 7, b.x = 30, b.z = 6;
	r.state.people = {a, b};
	scripts.keeps = {{6, true}, {7, true}, {7, false}, {8, true}};
	r.world.follow(r.state, scripts);
	PT_CHECK(scripts.keeps.empty() && r.state.people[0].kept && !r.state.people[1].kept);
	PT_CHECK(sim::load(sim::save(r.state)) == r.state);
	// The camera stays the one of the zone play began in or a warp led into (tools/harness/zone_camera_edge.py).
	r.state.cameraZone = 2;
	PT_CHECK(sim::load(sim::save(r.state)) == r.state);
	const auto before = r.state;
	r.hold(right);
	PT_CHECK(r.state.x == 32 && r.state.zone == 3 && r.state.cameraZone == 2);
	PT_CHECK(r.state.people.size() == 1 && r.state.people[0].id == 6 && r.state.people[0].kept);
	// A warp places the new zone's people anew, the kept one too.
	r.hold(left);
	r.hold(left);
	PT_CHECK(r.state.zone == 2 && r.state.people.size() == 1);
	r.state = before;
	r.state.zone = 3, r.state.x = 40, r.state.z = 2, r.state.facing = Facing::Up;
	r.hold(up);
	PT_CHECK(r.state.zone == 0 && r.state.people.size() == 3 && r.state.cameraZone == 0);
}

void sameAcrossSaveAndReload() {
	const auto inputs = walkKeys();
	Run whole;
	whole.state = {0, 1, 1, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	std::vector<std::uint8_t> saved;
	for (std::size_t k = 0; k < inputs.size(); ++k) {
		if (k == 150)
			saved = sim::save(whole.state);
		whole.step(inputs[k]);
	}
	PT_CHECK(whole.state.frames == inputs.size() + 1 && (whole.state.x != 1 || whole.state.z != 1));
	// Loaded from the save, with rules compiled again from the files.
	Run resumed;
	auto loaded = sim::load(saved);
	PT_CHECK(loaded.has_value());
	if (!loaded)
		return;
	resumed.state = *loaded;
	for (std::size_t k = 150; k < inputs.size(); ++k)
		resumed.step(inputs[k]);
	PT_CHECK(resumed.state == whole.state);
}

void ruleErrors() {
	sim::FieldWorld world{std::make_unique<TestSource>()};
	const std::vector<lua::Source> wrong{{"wrong.lua", "function step(state, input) state.x = 5; permission(0, 1) end"}};
	auto f = sim::Field::compile(wrong, world);
	PT_CHECK(f.has_value());
	if (f) {
		const FieldState before{};
		auto r = f->step(before, {});
		PT_CHECK(!r.has_value() && r.error().message.find("permission takes 3 arguments") != std::string::npos);
	}
	const std::vector<lua::Source> missing{{"missing.lua", "function step(state, input) permission(9, 0, 0) end"}};
	auto g = sim::Field::compile(missing, world);
	PT_CHECK(g && !g->step({}, {}).has_value());
	const std::vector<lua::Source> fraction{{"fraction.lua", "function step(state, input) permission(0, 0.5, 0) end"}};
	auto h = sim::Field::compile(fraction, world);
	PT_CHECK(h && !h->step({}, {}).has_value());
}

// 360's search: a door whose tile lies within x - 1 to x + 2 and z to z + 1 of the tile asked, by its model.
void doors() {
	sim::FieldWorld world{std::make_unique<TestSource>()};
	const std::array<std::uint32_t, 1> table{7};
	const auto at = [&](std::int32_t x, std::int32_t z, std::span<const std::uint32_t> models) {
		auto d = world.doorAt(2, x, z, models);
		PT_CHECK(d.has_value());
		return d ? *d : std::nullopt;
	};
	PT_CHECK(at(36, 5, table) == 7);
	PT_CHECK(at(34, 5, table) == 7 && at(37, 5, table) == 7);
	PT_CHECK(!at(33, 5, table) && !at(38, 5, table));
	PT_CHECK(at(36, 4, table) == 7 && !at(36, 6, table) && !at(36, 3, table));
	PT_CHECK(!at(36, 5, std::array<std::uint32_t, 1>{8}));
	PT_CHECK(!world.doorAt(9, 36, 5, table));  // no such zone
}

namespace {

// A zone that follows the calendar takes the day's weather on entering it and keeps it when the day turns; the table's
// columns go by the header's value, and there is none past its columns or its days.
// 193 up a waterfall as high as the step of zone 0 between x 15 and 16 (tools/harness/ride_heights.py): the player
// rises for 128 frames and then goes on for 128, the other way round down; the tile changes at the end.
void fallRides() {
	constexpr std::uint16_t kSteps = 64, kLast = 191;  // 316 - 125 frames
	for (const bool rises : {true, false}) {
		Run r;
		r.state = {0, rises ? 14 : 17, 20, rises ? 0 : fx(8), rises ? Facing::Right : Facing::Left, Motion::Stand, 0, 0, 1};
		r.state.ride = sim::Ride::Surf;
		r.scripts.mount = script::Mount{0, 387, 124, script::MountKind::Waterfall};
		const auto start = sim::position(r.state);
		PT_CHECK(r.world.place(r.state, r.scripts).has_value() && !r.state.fallRide);
		r.scripts.mount->elapsed = 125;
		const std::int32_t way = rises ? 1 : -1, high = fx(8);
		std::size_t wrong = 0;
		for (std::uint16_t f = 0; f < kLast; ++f) {
			PT_CHECK(r.world.place(r.state, r.scripts).has_value() && r.state.fallRide);
			const auto at = sim::position(r.state);
			const std::int32_t step = (f + 1) / 2, first = std::min<std::int32_t>(step, kSteps), then = std::max(0, step - kSteps);
			const std::int32_t climbed = rises ? first : then, along = rises ? then : first;
			wrong += at[0] - start[0] != way * along * fx(32) / kSteps || at[1] - start[1] != way * climbed * high / kSteps ||
					 at[2] != start[2];
			wrong += !(sim::load(sim::save(r.state)) == r.state);
		}
		PT_CHECK(wrong == 0);
		r.scripts.waterfallAsked = true;
		r.scripts.mount.reset();
		PT_CHECK(r.world.place(r.state, r.scripts).has_value() && !r.state.fallRide);
		PT_CHECK(r.state.x == (rises ? 16 : 15) && r.state.y == (rises ? high : 0));
	}
}

void calendarDays() {
	Run r;
	constexpr std::uint16_t kDatedZone = 3;  // TestSource::weather
	for (const auto &[day, word] : {std::pair{58, 0}, {59, 6}, {60, 0}}) {
		r.state.zone = kDatedZone;
		r.state.calendarDay = static_cast<std::uint16_t>(day);
		PT_CHECK(r.world.enter(r.state).has_value() && r.state.weather == word);
		++r.state.calendarDay;
		PT_CHECK(r.state.weather == word && sim::load(sim::save(r.state)) == r.state);
	}
	r.state.calendarDay = sim::clock::kCalendarRows;
	PT_CHECK(!sim::load(sim::save(r.state)));
	const std::array<std::uint8_t, 2 * sim::kCalendarColumns> table{1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
	constexpr std::uint8_t kFirst = sim::kFirstCalendarWeather;
	PT_CHECK(sim::weatherOn(table, 14, 9) == 14 && sim::weatherOn(table, kFirst, 0) == 1);
	PT_CHECK(sim::weatherOn(table, kFirst + 4, 1) == 10);
	PT_CHECK(!sim::weatherOn(table, kFirst + 5, 0) && !sim::weatherOn(table, kFirst, 2) && !sim::weatherOn({}, kFirst, 0));
}

}  // namespace

// A map load clears flags 0-63 and variables 0x4000-0x401F and nothing else (map-load.md).
void mapLoadFlags() {
	script::ScriptState s;
	constexpr std::uint16_t kMark = 0x1234;
	for (const std::uint16_t id : std::array<std::uint16_t, 7>{1, 63, 64, 0x4000, 0x96D, 0x994, 0x996})
		PT_CHECK(script::setFlag(s, id, true).has_value());
	for (const std::uint16_t id : std::array<std::uint16_t, 5>{0x4000, 0x401F, 0x4020, 0x4034, 0x8000})
		PT_CHECK(script::setVariable(s, id, kMark).has_value());
	sim::clearMapLoadFlags(s, false);
	PT_CHECK(!*script::flag(s, 0x96D) && *script::flag(s, 0x994) && !*script::flag(s, 0x996) && *script::variable(s, 0x4034) == 0);
	PT_CHECK(!*script::flag(s, 1) && !*script::flag(s, 63) && *script::flag(s, 64) && *script::flag(s, 0x4000));
	PT_CHECK(*script::variable(s, 0x4000) == 0 && *script::variable(s, 0x401F) == 0);
	PT_CHECK(*script::variable(s, 0x4020) == kMark && *script::variable(s, 0x8000) == kMark);
	sim::clearMapLoadFlags(s, true);
	PT_CHECK(!*script::flag(s, 0x994));
	calendarDays();
	fallRides();
}
