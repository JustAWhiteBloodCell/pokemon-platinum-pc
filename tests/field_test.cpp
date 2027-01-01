// The field's state and step on a small world built here: save and load, turning, walking, running, blocking, height,
// zones by cell and warps, and that the same inputs give the same states across a save, a load and a reload of the
// rules. The timings are the rules' own (scripts/field/timing.lua) and are read from the state, never assumed here.
// With PT_ROM set, the ROM's warps are checked against their grids and the player walks on a real zone.

#include "field_test_parts.h"

void saveAndLoad() {
	FieldState s{3, -7, 40000, fx(-5), Facing::Left, Motion::Run, 3, 8, 123456789012ull, 27};
	auto bytes = sim::save(s);
	PT_CHECK(sim::load(bytes) == s);
	s.cycle = 32;  // past the run's sequence
	PT_CHECK(!sim::load(sim::save(s)).has_value());
	s.cycle = 27;
	for (std::size_t k = 0; k < bytes.size(); ++k) {
		auto bad = bytes;
		bad[k] ^= 0x10;
		PT_CHECK(!sim::load(bad).has_value());
	}
	PT_CHECK(!sim::load(std::span(bytes).first(bytes.size() - 1)).has_value());
}

// People: placed on entering, kept through a step, replaced on a warp, and saved with the player.
void people() {
	Run r;
	r.state = {0, 10, 9, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	PT_CHECK(r.world.enter(r.state).has_value());
	PT_CHECK(r.state.people.size() == 3);
	if (r.state.people.size() != 3)
		return;
	// Each keeps its event's script and sight kind (trainer-sight.md): person 0's are 1 and 3.
	PT_CHECK(r.state.people[0].script == 1 && r.state.people[0].sight == 3 && r.state.people[0].range == 0);
	const sim::Person &a = r.state.people[0], &b = r.state.people[1];
	PT_CHECK(a.index == 0 && a.id == 4 && a.look == 5 && a.x == 7 && a.z == 7 && a.facing == Facing::Left);
	// Grid 0 is flat at 0 for x < 16: the ground wins over the event's height.
	PT_CHECK(a.y == 0 && a.motion == Motion::Stand && !a.hidden);
	PT_CHECK(b.index == 1 && b.facing == Facing::Down && b.y == 0);
	// A new game's state: no flag set, the look from variable 0x4020 at 0.
	PT_CHECK(r.state.people[2].index == 2 && r.state.people[2].look == 0);
	// 685's lookup: a person's movement word by local id, the player's 1 by 255, none for an id no one has or for a
	// person hidden by a script.
	PT_CHECK(a.movement == 9 && sim::movementOf(r.state, 4) == 9 && sim::movementOf(r.state, 1) == 12);
	PT_CHECK(sim::movementOf(r.state, 255) == 1 && !sim::movementOf(r.state, 77));
	auto hid = r.state;
	hid.people[0].hidden = true;
	PT_CHECK(!sim::movementOf(hid, 4));
	// 101's lookup: a person's event flag by local id, none for an id no one has or a hidden person.
	PT_CHECK(sim::flagOf(r.state, 4) == a.flag && !sim::flagOf(r.state, 77) && !sim::flagOf(hid, 4));
	// A person whose event has no script is placed, but no script's id names them (field-movement.md, People named by
	// id): with one sharing the first person's id ahead of it, the lookups by id still find the first person.
	const sim::Person &c = r.state.people[2];
	PT_CHECK(c.scriptless && !a.scriptless && !sim::flagOf(r.state, 9) && !sim::movementOf(r.state, 9));
	auto shared = r.state;
	shared.people.insert(shared.people.begin(), c);
	shared.people.front().id = a.id;
	PT_CHECK(sim::movementOf(shared, 4) == 9 && sim::flagOf(shared, 4) == a.flag);
	PT_CHECK(!sim::namedBy(shared.people.front(), 4) && sim::namedBy(shared.people[1], 4));
	PT_CHECK(sim::load(sim::save(shared)) == shared);
	// Drawn: a person with ground, or without and shown by 813; not a hidden or unseen one.
	PT_CHECK(a.grounded && sim::drawn(a));
	auto lost = r.state;
	lost.people[1].grounded = false;
	PT_CHECK(!sim::drawn(lost.people[1]));
	lost.people[1].shownGroundless = true;
	PT_CHECK(sim::drawn(lost.people[1]));
	lost.people[1].unseen = true;
	PT_CHECK(!sim::drawn(lost.people[1]));
	PT_CHECK(sim::load(sim::save(lost)) == lost);
	const auto drawn = sim::position(a);
	PT_CHECK(drawn[0] == fx(7 * 16 + 8) && drawn[2] == fx(7 * 16 + 8));

	const auto before = r.state.people;
	auto bytes = sim::save(r.state);
	auto back = sim::load(bytes);
	PT_CHECK(back && *back == r.state);
	for (std::size_t k = 0; k < bytes.size(); ++k) {
		auto bad = bytes;
		bad[k] ^= 0x10;
		PT_CHECK(!sim::load(bad).has_value());
	}
	for (std::size_t n = 0; n < bytes.size(); ++n)
		PT_CHECK(!sim::load(std::span(bytes).first(n)).has_value());

	// With the variable at 97 the look is 97. The third person has no script, so word 8 is no flag of theirs: they stay
	// with flag 20 set. With flag 21 set the second person is not placed.
	script::ScriptState scripts;
	PT_CHECK(script::setVariable(scripts, 0x4020, 97));
	auto other = r.state;
	PT_CHECK(r.world.enter(other, scripts) && other.people.size() == 3 && other.people[2].look == 97);
	PT_CHECK(script::setFlag(scripts, 20, true));
	PT_CHECK(r.world.enter(other, scripts) && other.people.size() == 3);
	PT_CHECK(script::setFlag(scripts, 21, true));
	PT_CHECK(r.world.enter(other, scripts) && other.people.size() == 2 && other.people[1].index == 2);

	// 390 in a zone's entry script: the people placed next stand where it moved them (tools/harness/entry_moves.py).
	scripts.templateMoves = {{4, 20, 9}, {4, 0, 0, script::TemplateMove::What::Facing, 3}};
	PT_CHECK(r.world.enter(other, scripts) && other.people[0].id == 4 && other.people[0].x == 20 && other.people[0].z == 9);
	PT_CHECK(other.people[0].facing == Facing::Right);
	PT_CHECK(r.world.place(other, scripts) && other.templates.size() == 2 && scripts.templateMoves.empty());

	// 390: a template of the zone is kept moved, a later move of it wins, an id with no template is dropped; people
	// placed stay; a step keeps them, and the save holds them.
	scripts.templateMoves = {{4, 20, 9}, {77, 1, 1}, {1, 2, 3}, {4, 21, 8}};
	PT_CHECK(r.world.place(r.state, scripts).has_value() && scripts.templateMoves.empty());
	PT_CHECK((r.state.templates == std::vector<script::TemplateMove>{{4, 21, 8}, {1, 2, 3}}));
	PT_CHECK(r.state.people == before);
	PT_CHECK(sim::load(sim::save(r.state)) == r.state);
	auto twice = r.state;
	twice.templates.push_back({1, 5, 5});
	PT_CHECK(!sim::load(sim::save(twice)).has_value());
	r.step(left);
	PT_CHECK(r.state.zone == 0 && r.state.people == before && r.state.templates.size() == 2);
	r.hold(left);
	r.state.x = 10, r.state.facing = Facing::Down;
	r.hold(down);
	PT_CHECK(r.state.zone == 1 && r.state.people.empty() && r.state.templates.empty());
	// A warp keeps the zone it left as the previous zone (script-commands/500-599.md, Commands 512 and 284), saved with
	// the rest.
	PT_CHECK(r.state.previousZone == 0);
	auto marked = r.state;
	marked.returnPoint = {139, 2, 18, 2, 1};
	marked.registered = 450;
	marked.previousZone = 7;
	marked.lift = sim::LiftRide{3, 1, 17};
	PT_CHECK(sim::load(sim::save(marked)) == marked);
	marked.lift.reset();
	// A step keeps what the rules do not see: the return point, the registered item, the previous zone.
	if (auto kept = r.field->step(marked, {}, scripts)) {
		PT_CHECK(kept->returnPoint == marked.returnPoint && kept->registered == 450 && kept->previousZone == 7);
	} else {
		PT_CHECK(false);
	}
	for (int k = 0; k < 100 && r.state.zone == 1; ++k)
		r.step(down);
	PT_CHECK(r.state.zone == 0 && r.state.people == before && r.state.previousZone == 1);
	// Through the warp and back with the flag set: the zone's people are placed by it.
	r.state.x = 10, r.state.z = 9, r.state.facing = Facing::Down;
	for (int k = 0; k < 200 && (r.state.zone == 0 || k < 2); ++k) {
		auto next = r.field->step(r.state, down, scripts);
		PT_CHECK(next.has_value());
		if (next)
			r.state = *next;
		if (r.state.zone == 1)
			break;
	}
	for (int k = 0; k < 200 && r.state.zone == 1; ++k) {
		auto next = r.field->step(r.state, down, scripts);
		PT_CHECK(next.has_value());
		if (next)
			r.state = *next;
	}
	PT_CHECK(r.state.zone == 0 && r.state.people.size() == 2);
}

// Talking: A in front of a person with a script, or across a counter, starts it; while it runs the pad is not read; 104 turns the person
// to the player; the talk ends with the script.
void talking() {
	Run r;
	r.state = {0, 7, 8, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	PT_CHECK(r.world.enter(r.state).has_value());
	script::ScriptState scripts;
	const auto files = talkFiles();
	const auto commands = script::Commands::engine();
	const auto frame = [&](FieldInput in, script::Input said) {
		PT_CHECK(script::step(scripts, commands, files, said).has_value());
		r.world.follow(r.state, scripts);
		auto next = r.field->step(r.state, in, scripts);
		PT_CHECK(next.has_value());
		if (next)
			r.state = *next;
	};
	// Not facing anyone, and facing a person with no script: no talk.
	r.state.facing = Facing::Left;
	PT_CHECK(r.world.talk(r.state, scripts, files) == false);
	r.state.facing = Facing::Up;
	auto started = r.world.talk(r.state, scripts, files);
	PT_CHECK(started && *started && r.state.talking == 0 && scripts.contexts.size() == 1 && scripts.number == 1);
	PT_CHECK(r.state.people[0].id != 0 && *script::variable(scripts, 0x800D) == r.state.people[0].id);  // talking.md
	PT_CHECK(r.world.talk(r.state, scripts, files) == false);  // one talk at a time
	// Across the counter at (7, 6) the person beyond is talked to; not when a half tile higher than the player.
	{
		script::ScriptState across;
		FieldState over = r.state;
		over.z = 5;
		over.facing = Facing::Down;
		auto reached = r.world.talk(over, across, files);
		PT_CHECK(reached && *reached && over.talking == 0);
		script::ScriptState higher;
		over.people[0].y = over.y + fx(8);
		PT_CHECK(r.world.talk(over, higher, files) == false);
	}

	frame(left, {});  // 96 holds and waits
	PT_CHECK(scripts.held && r.state.x == 7 && r.state.facing == Facing::Up && r.state.motion == Motion::Stand);
	frame(left, {false, false, true});  // the player's mark cleared
	frame(left, {false, false, true});  // still: the wait is over, the frame ends there
	PT_CHECK(!scripts.message.has_value());
	frame(left, {false, false, true});  // 104 and 44 run, the person turns
	PT_CHECK(r.state.people[0].facing == Facing::Down && scripts.message.has_value());
	PT_CHECK(r.state.x == 7 && r.state.facing == Facing::Up);
	frame(down, {true, false, true});  // out: 49 waits
	frame(down, {false, true, true});  // A: 52, 97, the end
	PT_CHECK(scripts.contexts.empty() && !scripts.held && !scripts.message && !r.state.talking.has_value());
	// The pad is read again.
	for (int k = 0; k < 4; ++k)
		frame(down, {});
	PT_CHECK(r.state.facing == Facing::Down);

	// Saved and loaded mid-talk.
	FieldState mid = r.state;
	mid.talking = 0;
	auto back = sim::load(sim::save(mid));
	PT_CHECK(back && *back == mid);
}

// 523: the person talked to gets movement code 14 + their facing; with no talk, no one changes.
void settlesTheTalker() {
	Run r;
	r.state = {0, 7, 8, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	PT_CHECK(r.world.enter(r.state).has_value());
	script::ScriptState scripts;
	for (std::uint8_t f = 0; f < 4; ++f) {
		r.state.people[0].facing = static_cast<Facing>(f);
		r.state.people[1].movement = 3;
		r.state.talking = 0;
		scripts.settleTalker = true;
		r.world.follow(r.state, scripts);
		PT_CHECK(r.state.people[0].movement == 14 + f && r.state.people[1].movement == 3 && !scripts.settleTalker);
	}
	r.state.people[0].movement = 2;
	scripts.settleTalker = true;
	r.world.follow(r.state, scripts);
	PT_CHECK(r.state.people[0].movement == 2 && !scripts.settleTalker);
	// 109: the code goes to the person with the id; 14-17 also face them (tools/harness/script_movetype.py).
	r.state.people[0].facing = Facing::Down;
	scripts.movementSets = {{r.state.people[0].id, 16}, {r.state.people[1].id, 48}, {0x7777, 15}};
	const auto other = r.state.people[1].facing;
	r.world.follow(r.state, scripts);
	PT_CHECK(r.state.people[0].movement == 16 && r.state.people[0].facing == Facing::Left);
	PT_CHECK(r.state.people[1].movement == 48 && r.state.people[1].facing == other && scripts.movementSets.empty());
	// 98 and 99: the person with the id is paused and let go; an id no one has changes no one
	// (tools/harness/script_pause.py).
	scripts.pauses = {{r.state.people[0].id, true}, {0x7777, true}};
	r.world.follow(r.state, scripts);
	PT_CHECK(r.state.people[0].paused && !r.state.people[1].paused && scripts.pauses.empty());
	{
		auto back = sim::load(sim::save(r.state));
		PT_CHECK(back && back->people[0].paused);
	}
	scripts.pauses = {{r.state.people[0].id, false}};
	r.world.follow(r.state, scripts);
	PT_CHECK(!r.state.people[0].paused);
	// 58, 59: the player turns as a sign is left.
	scripts.turnPlayer = 3;
	r.world.follow(r.state, scripts);
	PT_CHECK(r.state.facing == Facing::Right && !scripts.turnPlayer);
	// 824: person 0xF goes to the height their tile x picks (tools/harness/script_lift.py); with no person 0xF,
	// nothing changes.
	for (const auto &[x, tiles] : {std::pair{0x1C, 6}, {0x26, 5}, {0x28, 3}, {0x30, 2}, {5, 4}}) {
		auto lifted = r.state;
		lifted.people[1].id = 0xF;
		lifted.people[1].x = x;
		scripts.lift = true;
		r.world.follow(lifted, scripts);
		PT_CHECK(lifted.people[1].y == tiles << 16 && lifted.people[0].y == r.state.people[0].y && !scripts.lift);
	}
	{
		auto none = r.state;
		scripts.lift = true;
		r.world.follow(none, scripts);
		PT_CHECK(none.people == r.state.people && !scripts.lift);
	}
	// 817: people 0x20 and 2 go up 9 tiles, no one else (tools/harness/script_raise.py).
	{
		auto raised = r.state;
		raised.people[0].id = 0x20;
		raised.people[1].id = 2;
		const auto third = r.state.people.size() > 2 ? r.state.people[2].y : 0;
		scripts.raise = true;
		r.world.follow(raised, scripts);
		PT_CHECK(raised.people[0].y == 9 << 16 && raised.people[1].y == 9 << 16 && !scripts.raise);
		PT_CHECK(raised.people.size() <= 2 || raised.people[2].y == third);
	}
	// 813 shows the people with no ground at the player's height, and leaves the others' heights; 825 hides person
	// 0xF again and 814 everyone; 817 and 824 show those they raise (tools/harness/field_no_ground.py).
	{
		auto shown = r.state;
		shown.people[0].grounded = false;
		shown.people[1].id = 0xF;
		shown.y = 3 << 16;
		PT_CHECK(!sim::drawn(shown.people[0]) && sim::drawn(shown.people[1]));
		scripts.groundShows = {script::GroundShow::ShowAll};
		r.world.follow(shown, scripts);
		PT_CHECK(scripts.groundShows.empty() && sim::drawn(shown.people[0]) && shown.people[0].y == 3 << 16);
		PT_CHECK(shown.people[1].shownGroundless && shown.people[1].y == r.state.people[1].y);
		scripts.groundShows = {script::GroundShow::HideLifted};
		r.world.follow(shown, scripts);
		PT_CHECK(shown.people[0].shownGroundless && !shown.people[1].shownGroundless);
		scripts.groundShows = {script::GroundShow::HideAll};
		r.world.follow(shown, scripts);
		PT_CHECK(!sim::drawn(shown.people[0]) && !shown.people[0].shownGroundless);
		scripts.lift = true;
		r.world.follow(shown, scripts);
		PT_CHECK(shown.people[1].shownGroundless);
		auto load = sim::load(sim::save(shown));
		PT_CHECK(load && *load == shown);
	}
	// 391: a person and the player go to their tiles, on the ground nearest the height asked, standing and facing as
	// asked (tools/harness/script_place.py); an id no one has fails.
	{
		auto moved = r.state;
		scripts.placements = {{4, 20, 0, 9, 3}, {255, 6, 4, 6, 0}};
		PT_CHECK(r.world.place(moved, scripts).has_value() && scripts.placements.empty());
		const sim::Person &p = moved.people[0];
		PT_CHECK(p.x == 20 && p.z == 9 && p.y == fx(8) && p.facing == Facing::Right && p.motion == Motion::Stand);
		PT_CHECK(moved.x == 6 && moved.z == 6 && moved.y == 0 && moved.facing == Facing::Up);
		scripts.placements = {{77, 1, 0, 1, 0}};
		PT_CHECK(!r.world.place(moved, scripts).has_value() && scripts.placements.empty());
	}
	// 396: a person and the player turn at once, nothing else changed (tools/harness/script_spear_pillar.py); an id no
	// one has fails.
	{
		auto turned = r.state;
		scripts.turns = {{4, 3}, {255, 2}};
		PT_CHECK(r.world.place(turned, scripts).has_value() && scripts.turns.empty());
		PT_CHECK(turned.people[0].facing == Facing::Right && turned.facing == Facing::Left);
		PT_CHECK(turned.people[0].x == r.state.people[0].x && turned.x == r.state.x && turned.z == r.state.z);
		scripts.turns = {{77, 1}};
		PT_CHECK(!r.world.place(turned, scripts).has_value() && scripts.turns.empty());
	}
	// 100 (tools/harness/script_add.py): a person from the first template with the id, a copy beside one present, at
	// a tile 390 moved the template to and with a movement 392 gave it, only when the change came first; none for an
	// id with no template or with its flag set.
	{
		auto more = r.state;
		scripts.additions = {{4, 0}, {4, 3}, {77, 3}};
		scripts.templateMoves = {{4, 20, 9}, {4, 0, 0, script::TemplateMove::What::Movement, 15},
								 {4, 0, 0, script::TemplateMove::What::Facing, 3}};
		PT_CHECK(r.world.place(more, scripts).has_value() && scripts.additions.empty());
		PT_CHECK(more.people.size() == r.state.people.size() + 2);
		const sim::Person &copy = more.people[more.people.size() - 2], &moved = more.people.back();
		PT_CHECK(copy.id == 4 && copy.index == 0 && copy.x == 7 && copy.z == 7 && copy.facing == Facing::Left);
		PT_CHECK(copy.movement == 9);
		PT_CHECK(moved.id == 4 && moved.x == 20 && moved.z == 9 && moved.y == fx(8) && moved.movement == 15);
		PT_CHECK(moved.facing == Facing::Right && more.templates.size() == 3);
		PT_CHECK(sim::load(sim::save(more)) == more);
		auto flagged = r.state;
		PT_CHECK(script::setFlag(scripts, 20, true));
		scripts.additions = {{9, 0}};
		PT_CHECK(r.world.place(flagged, scripts).has_value() && flagged.people == r.state.people);
		PT_CHECK(script::setFlag(scripts, 20, false));
	}
	// 100 and 94 in one frame: the list for the person put up waits for `place` and goes to them; a list for an id
	// no one has, with no 100, is counted done at once (field-movement.md, People named by id).
	{
		auto bare = r.state;
		std::erase_if(bare.people, [](const sim::Person &p) { return p.id == 4; });
		const std::vector<script::MoveStep> walk{{15, 1}};
		scripts.additions = {{4, 0}};
		scripts.moves = {{4, walk}, {77, walk}};
		scripts.moving = 2;
		r.world.follow(bare, scripts);
		PT_CHECK(bare.scripted.empty() && scripts.moving == 1 && scripts.moves.size() == 1);
		PT_CHECK(r.world.place(bare, scripts).has_value() && scripts.moves.empty() && scripts.moving == 1);
		PT_CHECK(bare.scripted.size() == 1 && bare.scripted[0].object == 0 && bare.scripted[0].steps == walk);
		scripts.moving = 0;
	}
	// 190: the player goes to the zone's tile at once, standing and facing as asked; the new zone's people are placed
	// and the old zone's template moves and warp changes are dropped.
	{
		auto away = r.state;
		away.zone = 0;
		away.templates = {{4, 1, 1}};
		away.warps = {{0, 3}};
		away.talking = 0;
		scripts.warpTo = script::WarpTo{1, 2, 7, 0};
		PT_CHECK(r.world.place(away, scripts).has_value() && !scripts.warpTo);
		PT_CHECK(away.zone == 1 && away.x == 2 && away.z == 7 && away.facing == Facing::Up && away.motion == Motion::Stand);
		PT_CHECK(away.previousZone == 0);
		PT_CHECK(away.people.empty() && away.templates.empty() && away.warps.empty() && !away.talking);
	}
	// 101: the first person present with each id removed goes; an id no one has changes nothing.
	const auto first = r.state.people[0].id;
	const auto count = r.state.people.size();
	scripts.removed = {77, first};
	r.world.follow(r.state, scripts);
	PT_CHECK(r.state.people.size() == count - 1 && scripts.removed.empty());
	PT_CHECK(std::ranges::none_of(r.state.people, [&](const sim::Person &p) { return p.index == 0; }));
}

void turnsThenWalks() {
	Run r;
	r.state = {0, 2, 2, 0, Facing::Down, Motion::Stand, 0, 0, 1};
	r.step(right);
	PT_CHECK(r.state.facing == Facing::Right && r.state.motion == Motion::Turn && r.state.x == 2);
	r.hold(right);
	PT_CHECK(r.state.motion == Motion::Stand && r.state.x == 2);
	// Facing right now: holding right walks one tile.
	r.step(right);
	PT_CHECK(r.state.motion == Motion::Walk && r.state.length > 0);
	const auto start = sim::position(r.state);
	const int length = r.state.length;
	const int frames = r.hold(right);
	PT_CHECK(r.state.x == 3 && r.state.z == 2 && frames == length);
	PT_CHECK(sim::position(r.state)[0] == start[0] + sim::FieldWorld::kTileUnits);
	// Halfway, the drawn position is between the tiles.
	r.step(right);
	for (int k = 0; k < r.state.length / 2; ++k)
		r.step(right);
	const auto mid = sim::position(r.state);
	PT_CHECK(mid[0] > start[0] + sim::FieldWorld::kTileUnits && mid[0] < start[0] + 2 * sim::FieldWorld::kTileUnits);
}

// The animation counter as the harness shows it (tools/harness/character_cycle.py): 1 every other frame walking and
// running, kept standing to a whole half, 4 then 8 turning, 1 every fourth frame bumping, the run's sequence from 16.
void animation() {
	Run r;
	r.state = {0, 2, 2, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	std::vector<int> seen;
	const auto keep = [&](FieldInput input, int frames) {
		seen.clear();
		for (int k = 0; k < frames; ++k) {
			r.step(input);
			seen.push_back(r.state.cycle);
		}
	};
	// Standing, the next step deciding: decisions fall on even frames.
	const auto settle = [&] {
		for (int k = 0; k < 64 && (r.state.motion != Motion::Stand || r.state.frames % 2 == 0); ++k)
			r.step({});
	};
	settle();
	keep(down, 6);  // a turn: 0, then 4 on its first odd frame, 8 on the next
	PT_CHECK(r.state.motion == Motion::Stand && (seen == std::vector<int>{0, 4, 4, 8, 8, 8}));
	settle();
	keep(down, 32);  // two walks from 8: 8 a step, wrapping
	PT_CHECK(r.state.z == 4 && seen[0] == 8 && seen[1] == 9 && seen[7] == 12 && seen[14] == 15 && seen[15] == 0 &&
			 seen[16] == 0 && seen[17] == 1 && seen[31] == 8);
	settle();
	PT_CHECK(r.state.cycle == 8);  // standing keeps a whole half
	keep({0, 1, true}, 8);  // a run carries the stride into its sequence: 8 becomes 16 + 8, 4 a step
	PT_CHECK(r.state.motion == Motion::Stand && seen[0] == 24 && seen[1] == 25 && seen[7] == 28);
	keep({0, 1, true}, 8);
	PT_CHECK(r.state.cycle == 16);  // wrapped within the run's sequence
	keep({}, 1);  // stopping a run: the walk's sequence, down to a half
	PT_CHECK(r.state.cycle == 0);
	settle();
	keep({0, 1, true}, 8);
	PT_CHECK(r.state.cycle == 20);
	settle();
	PT_CHECK(r.state.cycle == 20);  // between steps it is kept, until a decision finds no key
	keep({}, 1);
	PT_CHECK(r.state.cycle == 0);
	keep({0, 1, true}, 14);  // a run part way through its second step
	PT_CHECK(r.state.motion == Motion::Run && r.state.cycle == 22);
	for (int k = 0; k < 4 && r.state.motion != Motion::Walk; ++k)
		r.step(down);  // a walk straight after a run: the walk's sequence from its start
	PT_CHECK(r.state.motion == Motion::Walk && r.state.cycle == 0);
	r.hold(down);
	settle();
	r.state.x = 0;
	r.state.z = 2;
	r.state.facing = Facing::Left;  // a bump into the grid's edge: 1 every fourth frame, 8 in all
	const int before = r.state.cycle;
	keep(left, 34);
	PT_CHECK(seen[0] == before && seen[3] == before + 1 && seen[31] == (before + 8) % 16);
}

void runsATile() {
	Run r;
	r.state = {0, 2, 2, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	r.step({1, 0, true});
	PT_CHECK(r.state.motion == Motion::Run);
	r.hold({1, 0, true});
	PT_CHECK(r.state.x == 3);
}

// Without the running shoes B walks (script-commands/300-399.md, Commands 345 and 346).
void walksWithoutShoes() {
	Run r;
	r.scripts.runningShoes = false;
	r.state = {0, 2, 2, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	r.step({1, 0, true});
	PT_CHECK(r.state.motion == Motion::Walk);
}

// The cases of tools/harness/field_timing.py on open ground, frames counted from the first frame that sees the key (the
// harness's frame 1): the frames on which the tile changes, and on which bumps begin.
std::vector<int> arrivals(FieldState start, const std::vector<std::pair<FieldInput, int>> &keys) {
	Run r;
	r.state = start;
	std::vector<int> out;
	int frame = 0;
	for (const auto &[input, frames] : keys) {
		for (int k = 0; k < frames; ++k, ++frame) {
			const auto x = r.state.x;
			r.step(input);
			if (r.state.x != x)
				out.push_back(frame);
		}
	}
	return out;
}

void matchesTheGame() {
	const FieldState rest{0, 2, 2, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	const FieldInput none{}, runRight{1, 0, true};
	PT_CHECK(arrivals(rest, {{right, 39}}) == (std::vector<int>{15, 31}));
	PT_CHECK(arrivals(rest, {{right, 1}, {none, 30}}) == (std::vector<int>{15}));
	FieldState east = rest;
	east.x = 6;
	PT_CHECK(arrivals(east, {{left, 39}}) == (std::vector<int>{21, 37}));
	PT_CHECK(arrivals(east, {{left, 6}, {none, 30}}).empty());
	PT_CHECK(arrivals(east, {{left, 7}, {none, 30}}) == (std::vector<int>{21}));
	PT_CHECK(arrivals(rest, {{runRight, 39}}) == (std::vector<int>{7, 15, 23, 31}));
	PT_CHECK(arrivals(rest, {{right, 19}, {runRight, 30}}) == (std::vector<int>{15, 31, 39, 47}));
	PT_CHECK(arrivals(rest, {{right, 19}, {left, 12}, {none, 20}}) == (std::vector<int>{15, 31}));

	// Into a wall: a bump begins every 34 frames while the key is held.
	Run r;
	r.state = {0, 4, 4, 0, Facing::Right, Motion::Stand, 0, 0, 1};
	std::vector<int> bumps;
	for (int frame = 0; frame < 100; ++frame) {
		const bool before = r.state.motion == Motion::Bump && r.state.frame > 0;
		r.step(right);
		if (r.state.motion == Motion::Bump && r.state.frame == 0 && !before)
			bumps.push_back(frame);
	}
	PT_CHECK(bumps == (std::vector<int>{0, 34, 68}));
}

int main() {
	talkEvents();
	triggers();
	liftRides();
	partyUses();
	strength();
	weather();
	climbing();
	waterfall();
	facingTiles();
	facingFurniture();
	surfing();
	bike();
	bicycle();
	ledges();
	bikeBlocked();
	bikeThroughWarps();
	narrowBridge();
	bridgeOverWater();
	cyclingRoad();
	snowAndIce();
	deepMud();
	pushTiles();
	slopes();
	snowballs();
	sideWalls();
	snowpointGym();
	raisedPeople();
	sharedWarpTiles();
	romBridges();
	doors();
	saveAndLoad();
	turnsThenWalks();
	runsATile();
	walksWithoutShoes();
	animation();
	matchesTheGame();
	blocked();
	gymGrid();
	walkways();
	walkwayTables();
	levelScripts();
	listedPeople();
	holeTable();
	listedTable();
	mapLoadFlags();
	height();
	warps();
	people();
	talking();
	settlesTheTalker();
	scriptedMovement();
	zonesByCell();
	follower();
	everyOtherFrame();
	sameAcrossSaveAndReload();
	ruleErrors();
	playersRom();
	trainerSight();
	trainerApproach();
	return test::finish("field_test");
}
