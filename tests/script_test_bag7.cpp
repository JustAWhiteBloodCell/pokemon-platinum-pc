// The story places' commands on scripts built here, part 7 (script_test.cpp runs them;
// docs/design/script-runner.md).

#include "script_test_parts.h"

void bag7() {
	const auto commands = script::Commands::engine();
	// 620: 0x22 plus one field draw mod the accessories with room; 0xFFFF and no draw with none
	// (tools/harness/script_random_accessory.py: seed 1 gave 0x28).
	{
		Builder f(1);
		f.entry(0);
		f.op(randomAccessory).u16(0x8000).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.fieldSeed = 1;
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 0x28 && s.fieldSeed == 0x41C6AEE0u);
		script::ScriptState full;
		for (std::size_t id = 0x22; id < 0x32; ++id) {
			full.accessories[id] = 9;
		}
		PT_CHECK(script::start(full, one(file), {0, 0, 0}) && script::step(full, commands, one(file), in));
		PT_CHECK(script::variable(full, 0x8000) == 0xFFFF && !full.fieldSeed);
	}
	// 492 and 493: as tools/harness/script_garden.py measured them with the field generator at 0. From no picks, the
	// first draw's top 4 bits (0) are today's; from (0, none), 0 is drawn again and the second draw's 14 is today's.
	{
		Builder f(1);
		f.entry(0);
		f.op(pickGardenSpecies).op(gardenSpecies).u16(0x8000).op(cmd::end);
		const Blob file = f.done();
		std::array<std::uint16_t, 16> species{};  // synthetic: entry i is species 100 + i
		for (std::size_t i = 0; i < species.size(); ++i) {
			species[i] = static_cast<std::uint16_t>(100 + i);
		}
		script::Input in;
		in.fieldSeed = 0;
		in.gardenSpecies = species;
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 100 && (s.gardenPicks == std::array<std::uint16_t, 2>{0, 0xFFFF}));
		script::ScriptState again;
		again.gardenPicks = {0, 0xFFFF};
		PT_CHECK(script::start(again, one(file), {0, 0, 0}) && script::step(again, commands, one(file), in));
		PT_CHECK(script::variable(again, 0x8000) == 114 && (again.gardenPicks == std::array<std::uint16_t, 2>{14, 0}));
		PT_CHECK(again.fieldSeed == 0xE97E7B6Au);
		// 493 with no pick stops, as the game does; so does 492 with no species given.
		Builder g(1);
		g.entry(0);
		g.op(gardenSpecies).u16(0x8000).op(cmd::end);
		const Blob read = g.done();
		script::ScriptState none;
		PT_CHECK(script::start(none, one(read), {0, 0, 0}) && !script::step(none, commands, one(read), in));
		script::ScriptState bare;
		PT_CHECK(script::start(bare, one(file), {0, 0, 0}) && !script::step(bare, commands, one(file), script::Input{}));
	}
	// 529: a byte, and the script goes on a frame later (tools/harness/script_player_hold.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(playerHold).u8(0).op(setNumber).u16(0x8000).u16(7).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		const script::Input in;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 0);
		PT_CHECK(script::step(s, commands, one(file), in) && script::variable(s, 0x8000) == 7);
	}
	// 599: no operands, and the script goes on in its frame (play has no exchange, O223).
	{
		Builder f(1);
		f.entry(0);
		f.op(flowerShop).op(setNumber).u16(0x8000).u16(7).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), script::Input{}));
		PT_CHECK(script::variable(s, 0x8000) == 7);
	}
}
