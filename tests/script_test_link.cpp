// The script runner on scripts built here: the link commands that run with nobody linked (script_test.cpp runs
// them; docs/design/script-runner.md).

#include "script_test_parts.h"

void linkAlone() {
	const auto commands = script::Commands::engine();
	// 338 takes a raw number and changes nothing; 415 prints a line of bank 636 with buffer 0 the player's name and
	// waits until it is out, not for a press; 416 closes the window (400-499.md, Commands 415 and 416).
	{
		Builder g(1);
		g.entry(0);
		g.op(linkStatus).u16(3);
		g.op(setNumber).u16(0x8000).u16(5);
		g.op(guideMessage).u16(0x8000);
		g.op(guideClose);
		g.op(cmd::end);
		const Blob gf = g.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(gf), {0, 0, 0}) && script::step(e, commands, one(gf)));
		PT_CHECK(e.message && e.message->bank == 636 && e.message->index == 5 && e.windowOpen);
		PT_CHECK(e.buffers[0] == script::Text::PlayerName);
		PT_CHECK(script::load(script::save(e)) == e);
		PT_CHECK(script::step(e, commands, one(gf)) && e.message);  // still printing
		script::Input out;
		out.messageOut = true;
		PT_CHECK(script::step(e, commands, one(gf), out) && !e.message && !e.windowOpen && e.contexts.empty());
	}
	// In the Union Room with nobody linked, 322 hides people 11 to 50, 312 gives line 166 and 314 and 315 change
	// nothing; none waits (300-399.md, Commands 312 to 322).
	{
		Builder u(1);
		u.entry(0);
		u.op(unionPeople);
		u.op(unionTalkStart);
		u.op(unionLine).u16(0x8000);
		u.op(unionTalkEnd);
		u.op(cmd::end);
		const Blob uf = u.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(uf), {0, 0, 0}) && script::step(e, commands, one(uf)));
		PT_CHECK(script::variable(e, 0x8000) == 166 && e.contexts.empty());
		PT_CHECK(e.peopleShown.size() == 40 && e.peopleShown.front() == (script::PersonShown{11, false}) &&
				 e.peopleShown.back() == (script::PersonShown{50, false}));
		PT_CHECK(script::load(script::save(e)) == e);
	}
	// 413 counts the eggs and 502 the members that are no egg with a level of at most its value, fainted ones too
	// (tools/harness/script_link_whole.py: levels 29, 30, 31 and two eggs, L 30, give 2 and 2).
	{
		Builder f(1);
		f.entry(0);
		f.op(eggCount).u16(0x8000).op(levelAtMost).u16(0x8001).u16(30).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.partyLevels = std::vector<std::uint8_t>{55, 29, 30, 31, 0, 0};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 2 && script::variable(s, 0x8001) == 2 && s.contexts.empty());
		script::ScriptState blind;
		PT_CHECK(script::start(blind, one(file), {0, 0, 0}) && !script::step(blind, commands, one(file), {}));
	}
	// 515 keeps the player's place as the return point, facing down whatever the player faces, then warps as 190
	// (the same tool: record 3 holds zone 412, no warp, (4, 7), facing 1).
	{
		Builder f(1);
		f.entry(0);
		f.op(travel).u16(411).u16(0).u16(2).u16(3).u16(1).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.zone = 412;
		in.playerAt = std::array<std::uint16_t, 2>{4, 7};
		in.facing = 0;
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK((s.warpTo == script::WarpTo{411, 2, 3, 1}) && s.contexts.size() == 1);
		PT_CHECK((s.returnPoint == script::ReturnPoint{412, script::kNoReturnWarp, 4, 7, 1}));
		PT_CHECK(script::load(script::save(s)) == s);
		script::ScriptState blind;
		PT_CHECK(script::start(blind, one(file), {0, 0, 0}) && !script::step(blind, commands, one(file), {}));
	}
}
