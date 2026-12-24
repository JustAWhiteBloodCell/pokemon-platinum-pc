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
}
