// The bag, the party and the save on scripts built here, part 3 (script_test.cpp runs them;
// docs/design/script-runner.md).

#include "script_test_parts.h"

void bag3() {
	const auto commands = script::Commands::engine();
	// 281 answers the party's virus mark and fails with no party; 354 clears flag 0x961 alone (script_virus.py).
	{
		auto virus = [&](std::optional<bool> infected) -> std::optional<std::uint16_t> {
			Builder f(1);
			f.entry(0);
			f.op(anyVirus).u16(0x8004).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::setVariable(s, 0x8004, 0x77) && script::start(s, one(file), {0, 0, 0}));
			script::Input in;
			in.infected = infected;
			if (!script::step(s, commands, one(file), in) || !s.contexts.empty()) {
				return std::nullopt;
			}
			return *script::variable(s, 0x8004);
		};
		PT_CHECK(virus(false) == 0 && virus(true) == 1 && !virus(std::nullopt));
		for (const bool before : {true, false}) {
			Builder f(1);
			f.entry(0);
			f.op(clearCompanion).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::setFlag(s, 0x960, true) && script::setFlag(s, 0x961, before) && script::setFlag(s, 0x962, true));
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}) && s.contexts.empty());
			PT_CHECK(script::flag(s, 0x960) == true && script::flag(s, 0x961) == false && script::flag(s, 0x962) == true);
		}
	}
	// 394 asks for a warp's new tile, its three operands values (tools/harness/script_movewarp.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(moveWarp).u16(1).u16(7).u16(9).op(moveWarp).u16(0x8006).u16(0x8004).u16(0x8005).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 3) && script::setVariable(s, 0x8005, 4) && script::setVariable(s, 0x8006, 0));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}) && s.contexts.empty());
		PT_CHECK((s.warpMoves == std::vector<script::WarpMove>{{1, 7, 9}, {0, 3, 4}}));
	}
	// 303 answers whether a record of section 14's second group is in use and goes on at the next step, failing past
	// record 4 or with no save (tools/harness/script_slots.py).
	{
		for (const std::uint16_t x : std::array<std::uint16_t, 3>{2, 1, 5}) {
			Builder pb(1);
			pb.entry(0);
			pb.op(photoUsed).u16(x).u16(0x8004).op(cmd::end);
			const Blob photof = pb.done();
			script::Input in;
			in.usedPhotos = 0b100;
			script::ScriptState ps;
			PT_CHECK(script::start(ps, one(photof), {0, 0, 0}));
			if (x == 5) {
				PT_CHECK(!script::step(ps, commands, one(photof), in));
				continue;
			}
			PT_CHECK(script::step(ps, commands, one(photof), in) && ps.contexts.size() == 1);
			PT_CHECK(script::variable(ps, 0x8004) == (x == 2 ? 1 : 0));
		}
		Builder nb(1);
		nb.entry(0);
		nb.op(photoUsed).u16(0).u16(0x8004).op(cmd::end);
		const Blob none = nb.done();
		script::ScriptState ns;
		PT_CHECK(script::start(ns, one(none), {0, 0, 0}) && !script::step(ns, commands, one(none), {}));
	}
	// 787 changes nothing and goes on (tools/harness/script_heap.py); 754 writes tag 9 to the special slot and clears
	// the rest; 302 answers a section 14 record's use and goes on at the next step, failing past record 10 or with no
	// save (tools/harness/script_slots.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(checkHeaps).u16(0).op(checkHeaps).u16(0x8004).op(resetSpecialSlot).op(recordUsed).u16(3).u16(0x8004).op(recordUsed).u16(2).u16(0x8005).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		script::Input in;
		in.usedRecords = 0b1000;
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.size() == 1 && script::variable(s, 0x8004) == 1);
		PT_CHECK(s.specialSlot && (*s.specialSlot)[0] == 9 &&
				 std::ranges::count(*s.specialSlot, std::uint8_t{0}) == static_cast<std::ptrdiff_t>(script::kSpecialSlotSize - 1));
		PT_CHECK(script::load(script::save(s)) == s);
		PT_CHECK(script::step(s, commands, one(file), in) && script::variable(s, 0x8005) == 0);
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty());
		for (const std::uint16_t x : std::array<std::uint16_t, 2>{0, 11}) {
			Builder g(1);
			g.entry(0);
			g.op(recordUsed).u16(x).u16(0x8004).op(cmd::end);
			const Blob bad = g.done();
			script::ScriptState t;
			PT_CHECK(script::start(t, one(bad), {0, 0, 0}) && !script::step(t, commands, one(bad), x == 0 ? script::Input{} : in));
		}
	}
	// 782 opens the phrase screen with its variable at 0 and waits until whoever runs it clears `screen`
	// (tools/harness/script_phrase_screen.py).
	{
		Builder pb(1);
		pb.entry(0);
		pb.op(phraseScreen).u16(0x4080).op(cmd::end);
		const Blob phraseFile = pb.done();
		script::ScriptState ps;
		PT_CHECK(script::setVariable(ps, 0x4080, 0x1234) && script::start(ps, one(phraseFile), {0, 0, 0}));
		PT_CHECK(script::step(ps, commands, one(phraseFile), {}) && script::step(ps, commands, one(phraseFile), {}));
		PT_CHECK(!ps.contexts.empty() && ps.screen == script::Screen::Phrase && ps.screenVariable == 0x4080);
		PT_CHECK(script::variable(ps, 0x4080) == 0 && script::load(script::save(ps)) == ps);
		ps.screen.reset();
		PT_CHECK(script::setVariable(ps, 0x4080, 1) && script::step(ps, commands, one(phraseFile), {}));
		PT_CHECK(ps.contexts.empty() && script::variable(ps, 0x4080) == 1);
	}
	// 606 starts the prop's rounds and goes on; 607 then goes on at the end of the first round at least 8 frames off
	// and parks it, and a later 607 waits 6 frames; 607 with no rounds started fails
	// (tools/harness/script_prop_rounds.py).
	for (const auto &[at, goesOn] : {std::pair<int, int>{157, 253}, {241, 253}, {245, 253}, {249, 375}, {407, 497}}) {
		Builder pb(2);
		pb.entry(0);
		pb.op(startPropRounds).op(cmd::end);
		pb.entry(1);
		pb.op(parkPropRounds).op(setNumber).u16(0x4000).u16(1).op(parkPropRounds).op(setNumber).u16(0x4001).u16(1);
		pb.op(cmd::end);
		const Blob propFile = pb.done();
		script::ScriptState ps;
		PT_CHECK(script::start(ps, one(propFile), {0, 0, 0}) && script::step(ps, commands, one(propFile), {}));
		PT_CHECK(ps.contexts.empty() && (ps.propRounds == script::PropRounds{}));
		{
			script::ScriptState zoned;
			script::Input in;
			in.zone = 494;
			PT_CHECK(script::start(zoned, one(propFile), {0, 0, 0}));
			PT_CHECK(script::step(zoned, commands, one(propFile), in));
			PT_CHECK(zoned.propRounds && zoned.propRounds->zone == 494 && script::load(script::save(zoned)) == zoned);
		}
		for (int f = 1; f < at; ++f) {
			PT_CHECK(script::step(ps, commands, one(propFile), {}));
		}
		// The frame's counters move before its commands run, so 607 sees `at`.
		PT_CHECK(ps.propRounds->elapsed == at - 1 && script::start(ps, one(propFile), {0, 0, 1}));
		int frame = at;
		for (; frame < at + 1000 && script::variable(ps, 0x4000) == 0; ++frame) {
			PT_CHECK(script::step(ps, commands, one(propFile), {}));
		}
		PT_CHECK(frame - 1 == goesOn && ps.propRounds->parked && script::load(script::save(ps)) == ps);
		const int parkedAt = frame - 1;
		for (; frame < parkedAt + 100 && script::variable(ps, 0x4001) == 0; ++frame) {
			PT_CHECK(script::step(ps, commands, one(propFile), {}));
		}
		PT_CHECK(frame - 1 == parkedAt + script::kPropParkedFrames);
	}
	{
		Builder pb(1);
		pb.entry(0);
		pb.op(parkPropRounds).op(cmd::end);
		const Blob propFile = pb.done();
		script::ScriptState ps;
		PT_CHECK(script::start(ps, one(propFile), {0, 0, 0}) && !script::step(ps, commands, one(propFile), {}));
	}
	// 735 gives one field draw's low four bits and goes on at once; it fails with no generator
	// (tools/harness/script_field_nibble.py).
	{
		Builder nb(1);
		nb.entry(0);
		nb.op(fieldNibble).u16(0x4080).op(cmd::end);
		const Blob nibbleFile = nb.done();
		for (const std::uint32_t seed : {0x12345678u, 0xFFFFFFFFu, 0x89ABCDEFu}) {
			script::ScriptState ns;
			script::Input given;
			given.fieldSeed = seed;
			const std::uint32_t after = seed * 0x41C64E6Du + 0x6073u;
			PT_CHECK(script::start(ns, one(nibbleFile), {0, 0, 0}) && script::step(ns, commands, one(nibbleFile), given));
			PT_CHECK(ns.contexts.empty() && script::variable(ns, 0x4080) == (after >> 16 & 0xF) && ns.fieldSeed == after);
		}
		script::ScriptState ns;
		PT_CHECK(script::start(ns, one(nibbleFile), {0, 0, 0}) && !script::step(ns, commands, one(nibbleFile), {}));
	}
	// 428 fails with no party or no egg ready, and otherwise opens the hatch and waits until it is over
	// (tools/harness/script_hatch.py).
	{
		Builder hb(1);
		hb.entry(0);
		hb.op(hatch).op(cmd::end);
		const Blob hatchFile = hb.done();
		for (const std::optional<bool> ready : {std::optional<bool>{}, std::optional<bool>{false}}) {
			script::ScriptState hs;
			script::Input given;
			given.eggReady = ready;
			PT_CHECK(script::start(hs, one(hatchFile), {0, 0, 0}) && !script::step(hs, commands, one(hatchFile), given));
		}
		script::ScriptState hs;
		script::Input given;
		given.eggReady = true;
		PT_CHECK(script::start(hs, one(hatchFile), {0, 0, 0}) && script::step(hs, commands, one(hatchFile), given));
		PT_CHECK(hs.screen == script::Screen::Hatch && script::load(script::save(hs)) == hs);
		hs.screen.reset();
		PT_CHECK(script::step(hs, commands, one(hatchFile), given) && hs.contexts.empty());
	}
	// 525 starts effect 4 and its poll gives 1 once kEffectFourFrames have passed, the loop polling at each step as
	// file 237 does; effect 0's poll does not end effect 4; unused modes fail (tools/harness/script_screen_effect.py).
	{
		Builder eb(1);
		eb.entry(0);
		eb.op(screenEffect).u8(4).u16(0x4080);
		eb.label("poll");
		eb.op(screenEffect).u8(6).u16(0x4080).op(compareNumber).u16(0x4080).u16(0).op(cmd::jumpIf).u8(1).to("poll");
		eb.op(cmd::end);
		const Blob effectFile = eb.done();
		script::ScriptState es;
		PT_CHECK(script::start(es, one(effectFile), {0, 0, 0}));
		int frames = 0;
		while (!es.contexts.empty() && frames < 200 && script::step(es, commands, one(effectFile), {})) {
			++frames;
			if (frames == 50) {
				PT_CHECK(es.screenEffect && es.screenEffect->kind == 4 && script::load(script::save(es)) == es);
			}
		}
		PT_CHECK(es.contexts.empty() && !es.screenEffect && script::variable(es, 0x4080) == 1);
		PT_CHECK(frames >= script::kEffectFourFrames && frames <= script::kEffectFourFrames + 2);
		for (const std::uint8_t mode : {std::uint8_t{2}, std::uint8_t{7}, std::uint8_t{10}}) {
			Builder bad(1);
			bad.entry(0);
			bad.op(screenEffect).u8(mode).u16(0x4080).op(cmd::end);
			const Blob badFile = bad.done();
			script::ScriptState bs;
			PT_CHECK(script::start(bs, one(badFile), {0, 0, 0}) && !script::step(bs, commands, one(badFile), {}));
		}
		Builder wrong(1);
		wrong.entry(0);
		wrong.op(screenEffect).u8(4).u16(0x4080).op(screenEffect).u8(1).u16(0x4080).op(cmd::end);
		const Blob wrongFile = wrong.done();
		script::ScriptState ws;
		PT_CHECK(script::start(ws, one(wrongFile), {0, 0, 0}));
		for (int i = 0; i < 200 && !ws.contexts.empty(); ++i) {
			PT_CHECK(script::step(ws, commands, one(wrongFile), {}));
			if (ws.screenEffect) {
				ws.screenEffect->elapsed = 1000;
			}
		}
		PT_CHECK(ws.screenEffect && script::variable(ws, 0x4080) == 0);
	}
	// 371 empties the map block and keeps the ROM's bits as its kind 3; 369 then clears them; with no bits given it
	// fails (tools/harness/script_hearthome_lift.py).
	{
		Builder bb(1);
		bb.entry(0);
		bb.op(setMapBlockBits).op(cmd::end);
		const Blob bitsFile = bb.done();
		script::ScriptState bs;
		bs.liftUp = true;
		script::Input in;
		in.mapBlockBits = 0xAD0DC0;
		PT_CHECK(script::start(bs, one(bitsFile), {0, 0, 0}) && script::step(bs, commands, one(bitsFile), in));
		PT_CHECK(bs.contexts.empty() && bs.mapBlockBits == 0xAD0DC0u && !bs.liftUp);
		PT_CHECK(script::load(script::save(bs)) == bs);
		Builder lb(1);
		lb.entry(0);
		lb.op(resetLift).op(cmd::end);
		const Blob liftFile = lb.done();
		PT_CHECK(script::start(bs, one(liftFile), {0, 0, 0}) && script::step(bs, commands, one(liftFile), {}));
		PT_CHECK(!bs.mapBlockBits);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(bitsFile), {0, 0, 0}) && !script::step(none, commands, one(bitsFile), {}));
	}
	// 524 shows the message the talked-to person's event word 6 names and waits as 44 does; with no one talked to it
	// fails (tools/harness/script_talker_message.py).
	{
		Builder tb(1);
		tb.entry(0);
		tb.op(showTalkerMessage).op(cmd::end);
		const Blob talkFile = tb.done();
		script::ScriptState ts;
		script::Input in;
		in.talkerKind = 3;
		PT_CHECK(script::start(ts, one(talkFile), {0, 0, 0}) && script::step(ts, commands, one(talkFile), in));
		PT_CHECK(!ts.contexts.empty() && ts.message && ts.message->index == 3 && !ts.message->atOnce);
		PT_CHECK(ts.contexts.front().until == script::Until::MessageOut);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(talkFile), {0, 0, 0}) && !script::step(none, commands, one(talkFile), {}));
	}
	// 72 shows the menu in columns filled down first: with 6 options in 2, right moves 3 on and left 3 back; with 1
	// column right does nothing; 0 columns are refused (tools/harness/script_menu_columns.py).
	{
		const auto pick = [&](std::uint8_t columns, std::vector<std::uint16_t> keys) -> std::optional<std::uint16_t> {
			Builder f(1);
			f.entry(0);
			f.op(setUpMenu).u8(7).u8(2).u8(0).u8(1).u16(0x8004);
			for (std::uint8_t e = 0; e < 6; ++e) {
				f.op(addOption).u8(e).u8(static_cast<std::uint8_t>(10 + e));
			}
			f.op(showMenuInColumns).u8(columns).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}));
			for (int frame = 0; frame < 60 && !s.contexts.empty(); ++frame) {
				script::Input in;
				const auto k = static_cast<std::size_t>(frame / 8);
				in.pressed = frame % 8 == 7 && k < keys.size() ? keys[k] : std::uint16_t{0};
				if (!script::step(s, commands, one(file), in)) {
					return std::nullopt;
				}
				if (frame == 2) {
					PT_CHECK(s.menu && s.menu->columns == columns && script::load(script::save(s)) == s);
				}
			}
			return s.contexts.empty() ? script::variable(s, 0x8004).value_or(0xFFFF) : std::optional<std::uint16_t>{};
		};
		PT_CHECK(pick(2, {script::pad::right, script::pad::a}) == 13);
		PT_CHECK(pick(2, {script::pad::down, script::pad::a}) == 11);
		PT_CHECK(pick(2, {script::pad::right, script::pad::left, script::pad::a}) == 10);
		PT_CHECK(pick(3, {script::pad::right, script::pad::right, script::pad::a}) == 14);
		PT_CHECK(pick(2, {script::pad::right, script::pad::right, script::pad::a}) == 13);
		PT_CHECK(pick(1, {script::pad::right, script::pad::a}) == 10);
		PT_CHECK(!pick(0, {script::pad::a}));
	}
	// 826 and 827 mark the menu's x and y as its right and bottom edges by bit 0 of their byte, each going on at the
	// next step; with no menu they fail (tools/harness/script_edge.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(setUpMenu).u8(20).u8(12).u8(0).u8(1).u16(0x8004).op(menuFromRight).u8(3).op(menuFromBottom).u8(2);
		f.op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		for (int i = 0; i < 4 && !s.contexts.empty(); ++i) {
			PT_CHECK(script::step(s, commands, one(file), {}));
		}
		PT_CHECK(s.contexts.empty() && s.menu && s.menu->fromRight && !s.menu->fromBottom);
		PT_CHECK(script::load(script::save(s)) == s);
		Builder g(1);
		g.entry(0);
		g.op(menuFromRight).u8(1).op(cmd::end);
		const Blob bare = g.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(bare), {0, 0, 0}) && !script::step(t, commands, one(bare), {}));
	}
	// 393 asks for a template's facing (values); 439 draws once from the field generator, writes the draw's high half
	// % n and goes on at the next step, failing for n 0 or with no generator; 45 shows the message its value's low byte
	// names, as 44 (tools/harness/script_add.py, script_random.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(setTemplateFacing).u16(0).u16(0x8004).op(randomBelow).u16(0x8005).u16(10);
		f.op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 2) && script::start(s, one(file), {0, 0, 0}));
		script::Input in;
		in.fieldSeed = 0x1234ABCD;
		const std::uint32_t after = 0x1234ABCDu * 0x41C64E6Du + 0x6073u;
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.size() == 1 && script::variable(s, 0x4000) == 0);
		PT_CHECK((s.templateMoves == std::vector<script::TemplateMove>{{0, 0, 0, script::TemplateMove::What::Facing, 2}}));
		PT_CHECK(script::variable(s, 0x8005) == (after >> 16) % 10 && s.fieldSeed == after);
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty() && script::variable(s, 0x4000) == 1);
		for (const auto &[n, seed] : {std::pair<std::uint16_t, std::optional<std::uint32_t>>{0, 1}, {10, std::nullopt}}) {
			Builder b(1);
			b.entry(0);
			b.op(randomBelow).u16(0x8005).u16(n).op(cmd::end);
			const Blob bad = b.done();
			script::ScriptState e;
			script::Input given;
			given.fieldSeed = seed;
			PT_CHECK(script::start(e, one(bad), {0, 0, 0}) && !script::step(e, commands, one(bad), given));
		}
		// 148 gives or takes seals, within 0 and 99 held, and goes on at once (tools/harness/script_seals.py).
		{
			using Changes = std::optional<std::vector<script::SealChange>>;
			const auto sealsAfter = [&](std::uint8_t stored, std::uint16_t placed,
										std::vector<std::int16_t> gives) -> Changes {
				Builder b(1);
				b.entry(0);
				for (const std::int16_t n : gives) {
					b.op(giveSeals).u16(5).u16(static_cast<std::uint16_t>(n));
				}
				b.op(cmd::end);
				const Blob file148 = b.done();
				script::Input given;
				given.sealCase.emplace();
				given.sealCase->stored[4] = stored;
				given.sealCase->held[4] = static_cast<std::uint16_t>(stored + placed);
				script::ScriptState e;
				if (!script::start(e, one(file148), {0, 0, 0}) || !script::step(e, commands, one(file148), given) ||
					!e.contexts.empty() || script::load(script::save(e)) != e) {
					return std::nullopt;
				}
				return e.seals;
			};
			const auto total = [](const Changes &made) {
				int n = 0;
				for (const script::SealChange &c : made.value_or(std::vector<script::SealChange>{})) {
					n += c.seal == 5 ? c.n : 0;
				}
				return n;
			};
			PT_CHECK(total(sealsAfter(97, 0, {1, 1, 1, 1, 1})) == 2);
			PT_CHECK(total(sealsAfter(97, 0, {3})) == 0);
			PT_CHECK(total(sealsAfter(96, 2, {1, 1, 1, 1, 1})) == 1);
			PT_CHECK(total(sealsAfter(3, 0, {-5})) == 0 && total(sealsAfter(3, 0, {-2})) == -2);
			PT_CHECK(total(sealsAfter(3, 0, {-3})) == -3 && total(sealsAfter(0, 0, {2})) == 2);
			Builder nb(1);
			nb.entry(0);
			nb.op(giveSeals).u16(5).u16(1).op(cmd::end);
			const Blob none = nb.done();
			script::ScriptState e;
			PT_CHECK(script::start(e, one(none), {0, 0, 0}) && !script::step(e, commands, one(none), {}));
		}
		// 756 draws four picks from the field generator, at once (tools/harness/script_draw_picks.py: these seeds'
		// answers and end states are the game's).
		using Picks = std::array<std::uint16_t, 4>;
		const std::array<std::tuple<std::uint32_t, Picks, std::uint32_t>, 3> drawn{
			{{0xE7282C2Fu, {0x81, 0x7F, 0x83, 0xFFF}, 0x34611E03u},
			 {0x83C8DCEFu, {0x7F, 0xFFF, 0x7E, 0x91}, 0xF73C1AC3u},
			 {0xCE50585Fu, {0x82, 0x7E, 0x7F, 0x90}, 0x2517DD33u}}};
		for (const auto &[seed, want, end] : drawn) {
			Builder b(1);
			b.entry(0);
			b.op(drawPicks).u16(0x8004).u16(0x8005).u16(0x8006).u16(0x8007).op(cmd::end);
			const Blob file756 = b.done();
			script::ScriptState e;
			script::Input given;
			given.fieldSeed = seed;
			PT_CHECK(script::start(e, one(file756), {0, 0, 0}) && script::step(e, commands, one(file756), given));
			PT_CHECK(e.contexts.empty() && e.fieldSeed == end);
			for (std::uint16_t i = 0; i < 4; ++i) {
				PT_CHECK(script::variable(e, static_cast<std::uint16_t>(0x8004 + i)) == want[i]);
			}
		}
		// 758 with no Wi-Fi settings gives 0 and goes on at the next step (tools/harness/script_wifi_app.py).
		{
			Builder b(1);
			b.entry(0);
			b.op(wifiApp).u16(0x8005).u16(0x8004).u16(0x800C).op(cmd::end);
			const Blob file758 = b.done();
			script::ScriptState e;
			PT_CHECK(script::start(e, one(file758), {0, 0, 0}) && script::setVariable(e, 0x800C, 7));
			PT_CHECK(script::step(e, commands, one(file758), {}) && !e.contexts.empty());
			PT_CHECK(script::variable(e, 0x800C) == 0);
			PT_CHECK(script::step(e, commands, one(file758), {}) && e.contexts.empty());
		}
		// 440 as 439 (tools/harness/script_random.py): one draw, high half % n, at the next frame.
		{
			Builder b(1);
			b.entry(0);
			b.op(randomBelowToo).u16(0x8005).u16(100).op(cmd::end);
			const Blob file440 = b.done();
			script::ScriptState e;
			script::Input given;
			given.fieldSeed = 0x1234ABCD;
			const std::uint32_t next = 0x1234ABCDu * 0x41C64E6Du + 0x6073u;
			PT_CHECK(script::start(e, one(file440), {0, 0, 0}) && script::step(e, commands, one(file440), given));
			PT_CHECK(!e.contexts.empty() && script::variable(e, 0x8005) == (next >> 16) % 100 && e.fieldSeed == next);
			PT_CHECK(script::step(e, commands, one(file440), given) && e.contexts.empty());
		}
		// 658 draws once: the high half % 101 at most P gives 1, in the same frame
		// (tools/harness/script_percent.py).
		const auto rolled = [&](std::uint8_t p, std::uint32_t seed) -> std::optional<int> {
			Builder pr(1);
			pr.entry(0);
			pr.op(percentRoll).u8(p).u16(0x4000).op(cmd::end);
			const Blob prf = pr.done();
			script::ScriptState ps;
			script::Input given;
			given.fieldSeed = seed;
			if (!script::start(ps, one(prf), {0, 0, 0}) || !script::step(ps, commands, one(prf), given) ||
				!ps.contexts.empty() || ps.fieldSeed != seed * 0x41C64E6Du + 0x6073u) {
				return std::nullopt;
			}
			return script::variable(ps, 0x4000).value_or(0xFFFF);
		};
		constexpr std::uint16_t kFaces = 101;
		for (std::uint32_t seed = 0; seed < 300; ++seed) {
			const std::uint16_t r = static_cast<std::uint16_t>(((seed * 0x41C64E6Du + 0x6073u) >> 16) % kFaces);
			PT_CHECK(rolled(10, seed) == (r <= 10 ? 1 : 0) && rolled(0, seed) == (r == 0 ? 1 : 0));
			PT_CHECK(rolled(150, seed) == 1 && rolled(100, seed) == 1);
		}
		Builder g(1);
		g.entry(0);
		g.op(showMessageBy).u16(0x8004).op(cmd::end);
		const Blob gf = g.done();
		script::ScriptState shown;
		PT_CHECK(script::setVariable(shown, 0x8004, 0x0105) && script::start(shown, one(gf), {0, 0, 0}));
		PT_CHECK(script::step(shown, commands, one(gf), {}) && shown.message && shown.message->index == 5);
		PT_CHECK(shown.contexts.size() == 1 && shown.contexts[0].until == script::Until::MessageOut);
		// 621: the number a u16 as written, in other glyphs (tools/harness/script_other_glyphs.py).
		Builder og(1);
		og.entry(0);
		og.op(showOtherGlyphs).u16(0x105).op(cmd::end);
		const Blob ogf = og.done();
		script::ScriptState glyphs;
		PT_CHECK(script::start(glyphs, one(ogf), {0, 0, 0}) && script::step(glyphs, commands, one(ogf), {}));
		PT_CHECK((glyphs.message == script::Message{0, 0x105, true}) && script::load(script::save(glyphs)) == glyphs);
		PT_CHECK(glyphs.contexts.size() == 1 && glyphs.contexts[0].until == script::Until::MessageOut);
	}
	// The Battle Frontier hub (tools/harness/script_frontier_points.py): 666 compares, 665 takes down to 0 and counts
	// record 0x45, 664 adds up to 9,999 and counts record 0x44, 663 reads the points this step left; 660-662 open,
	// redraw and close the points box; 809 gives the stand-in's place by the save's byte, row 0 past the table.
	{
		constexpr std::uint16_t kOpenBox = 660, kCloseBox = 661, kRedrawBox = 662, kRead = 663, kAdd = 664, kTake = 665,
								kHas = 666, kPlace = 809;
		const std::vector<std::uint32_t> caps(script::kRecordCount, script::kWideCap);
		script::Input in;
		in.recordCaps = caps;
		in.battlePoints = 5;
		Builder f(1);
		f.entry(0);
		f.op(kOpenBox).u8(21).u8(1).op(kHas).u16(5).u16(0x8004).op(kHas).u16(6).u16(0x8005).op(kTake).u16(2);
		f.op(kRedrawBox).op(kRead).u16(0x8006).op(kTake).u16(9).op(kRead).u16(0x8007).op(kAdd).u16(0x8004);
		f.op(kCloseBox).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(s.contexts.empty() && script::variable(s, 0x8004) == 1 && script::variable(s, 0x8005) == 0);
		PT_CHECK(script::variable(s, 0x8006) == 3 && script::variable(s, 0x8007) == 0 && s.pointsNow == 1);
		PT_CHECK(s.records[0x45] == 11 && s.records[0x44] == 1 && !s.pointsBox);
		in.battlePoints = 9995;
		Builder g(1);
		g.entry(0);
		g.op(kOpenBox).u8(21).u8(1).op(kAdd).u16(7).op(kRedrawBox).op(cmd::end);
		const Blob gf = g.done();
		script::ScriptState added;
		PT_CHECK(script::start(added, one(gf), {0, 0, 0}) && script::step(added, commands, one(gf), in));
		PT_CHECK(added.pointsNow == 9999 && (added.pointsBox == script::ScriptState::MoneyBox{21, 1, 1}));
		PT_CHECK(script::load(script::save(added)) == added);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(file), {0, 0, 0}) && !script::step(none, commands, one(file), {}));
		Builder h(1);
		h.entry(0);
		h.op(kOpenBox).u8(22).u8(1).op(cmd::end);
		script::ScriptState wide;
		PT_CHECK(script::start(wide, one(h.done()), {0, 0, 0}) && !script::step(wide, commands, one(h.done()), in));
		Builder p(1);
		p.entry(0);
		p.op(kPlace).u16(0x4001).u16(0x4002).u16(0x4003).u16(0x4004).op(cmd::end);
		const Blob pf = p.done();
		const auto placed = [&](std::optional<std::uint8_t> kind) -> std::optional<std::array<std::uint16_t, 4>> {
			script::Input given;
			given.linkKind = kind;
			script::ScriptState ps;
			if (!script::start(ps, one(pf), {0, 0, 0}) || !script::step(ps, commands, one(pf), given)) {
				return std::nullopt;
			}
			return std::array<std::uint16_t, 4>{script::variable(ps, 0x4001).value_or(0xFFFF),
												script::variable(ps, 0x4002).value_or(0xFFFF),
												script::variable(ps, 0x4003).value_or(0xFFFF),
												script::variable(ps, 0x4004).value_or(0xFFFF)};
		};
		using Place = std::array<std::uint16_t, 4>;
		PT_CHECK(placed(0) == Place({47, 21, 0, 14}) && placed(3) == Place({72, 36, 0, 14}));
		PT_CHECK(placed(4) == Place({37, 61, 1, 15}) && placed(5) == Place({25, 36, 0, 14}));
		PT_CHECK(placed(6) == Place({59, 61, 1, 15}) && placed(7) == Place({47, 21, 0, 14}) && !placed(std::nullopt));
	}
	// 477 (tools/harness/script_tower_block.py): 100 gives 1 with no work block, an empty case gives 0 (or
	// nothing with variable 0), 5 keeps the zone and tile as the return point and sets flag 0x966, 6 clears it; a case
	// that needs the work block fails.
	{
		constexpr std::uint16_t kTower = 477, kNoBlock = 100, kEmpty = 0x21, kSaveReturn = 5, kClearReturn = 6;
		constexpr std::uint16_t kReturnFlag = 0x966, kNeedsBlock = 0x2B;
		script::Input in;
		in.zone = 326;
		in.playerAt = std::array<std::uint16_t, 2>{4, 7};
		Builder f(1);
		f.entry(0);
		f.op(kTower).u16(kNoBlock).u16(0).u16(0x8004).op(kTower).u16(kEmpty).u16(0).u16(0x8005);
		f.op(kTower).u16(0x28).u16(0).u16(0);
		f.op(kTower).u16(kSaveReturn).u16(0).u16(0x8006).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8005, 9).has_value());
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8004) == 1 && script::variable(s, 0x8005) == 0);
		PT_CHECK((s.returnPoint == script::ReturnPoint{326, script::kNoReturnWarp, 4, 7, 0}));
		PT_CHECK(script::flag(s, kReturnFlag) == true);
		Builder g(1);
		g.entry(0);
		g.op(kTower).u16(kClearReturn).u16(0).u16(0x8004).op(cmd::end);
		PT_CHECK(script::start(s, one(g.done()), {0, 0, 0}) && script::step(s, commands, one(g.done()), in));
		PT_CHECK(script::flag(s, kReturnFlag) == false);
		Builder h(1);
		h.entry(0);
		h.op(kTower).u16(kNeedsBlock).u16(0).u16(0x8004).op(cmd::end);
		script::ScriptState blocked;
		PT_CHECK(script::start(blocked, one(h.done()), {0, 0, 0}) && !script::step(blocked, commands, one(h.done()), in));
		script::ScriptState nowhere;
		PT_CHECK(script::start(nowhere, one(file), {0, 0, 0}) && !script::step(nowhere, commands, one(file), {}));
	}
	// 475-477's work block (tools/harness/script_tower_work.py): 475 0 1 makes a double challenge's block and clears
	// the record to its mode; 477 reads and sets the block; 475 1 takes a saved challenge back, with the streak when
	// one runs in its mode; 476 frees the block.
	{
		constexpr std::uint16_t kTower = 477, kMake = 475, kFree = 476, kMode = 43, kSetPartner = 50, kPartner = 51,
								kSlot = 53, kNoBlock = 100;
		script::Input in;
		std::array<std::uint8_t, script::kTowerPointsBytes> points{};
		points[9] = 1;   // + 8 bit 8: a streak runs in mode 0
		points[0xA] = 6;  // mode 0's counter
		in.towerPoints = points;
		std::array<std::uint16_t, script::kFrontierRecordCount> records{};
		records[1] = 12;
		in.frontierRecords = records;
		Builder f(1);
		f.entry(0);
		f.op(kMake).u16(0).u16(1).op(kTower).u16(kMode).u16(0).u16(0x8004).op(kTower).u16(kNoBlock).u16(0).u16(0x8005);
		f.op(kTower).u16(kSetPartner).u16(3).u16(0x8006).op(kTower).u16(kPartner).u16(0).u16(0x8006);
		f.op(kTower).u16(kSlot).u16(1).u16(0x8007).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		s.gender = 1;
		s.frontierChallenge.fill(0x55);
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8004) == 1 && script::variable(s, 0x8005) == 0);
		PT_CHECK(script::variable(s, 0x8006) == 3 && script::variable(s, 0x8007) == 0xFF);
		PT_CHECK(s.tower && s.tower->partySize == 4 && s.tower->battle == 1 && s.tower->gender == 1);
		PT_CHECK(s.tower && s.tower->streak == 0 && s.tower->trainers[13] == script::kNoTowerTrainer);
		PT_CHECK(s.frontierChallenge[0] == 4 && std::ranges::count(s.frontierChallenge, 0) == script::kChallengeBytes - 1);
		PT_CHECK(script::load(script::save(s)) == s);
		s.frontierChallenge = {};
		s.frontierChallenge[0] = 0x02;  // mode 0, saved
		s.frontierChallenge[2] = 3;
		s.frontierChallenge[8] = 2;
		s.frontierChallenge[0xC] = 0x34;
		s.frontierChallenge[0x28] = 0x78;
		Builder g(1);
		g.entry(0);
		g.op(kMake).u16(1).u16(0).op(cmd::end);
		PT_CHECK(script::start(s, one(g.done()), {0, 0, 0}) && script::step(s, commands, one(g.done()), in));
		PT_CHECK(s.tower && s.tower->battle == 3 && s.tower->won == 2 && s.tower->slots[0] == 2);
		PT_CHECK(s.tower && s.tower->trainers[0] == 0x34 && s.tower->random == 0x78 && s.frontierChallenge[0] == 0);
		PT_CHECK(s.tower && s.tower->streak == 12 && s.tower->setsPlayed == 6 && s.tower->partySize == 3);
		Builder h(1);
		h.entry(0);
		h.op(kFree).op(kTower).u16(kNoBlock).u16(0).u16(0x8004).op(kTower).u16(kMode).u16(0).u16(0x8004).op(cmd::end);
		PT_CHECK(script::start(s, one(h.done()), {0, 0, 0}) && !script::step(s, commands, one(h.done()), in));
		PT_CHECK(!s.tower && script::variable(s, 0x8004) == 1);
		script::ScriptState bare;
		PT_CHECK(script::start(bare, one(file), {0, 0, 0}) && !script::step(bare, commands, one(file), {}));
	}
	// 738 opens the scratch cards with no prizes; 740 reads a card's item and count and fails past the third or with
	// none; 739 frees them and the script goes on in the next frame (the explainer's reading, likely).
	{
		constexpr std::uint16_t kCards = 738, kFree = 739, kPrize = 740;
		Builder f(1);
		f.entry(0);
		f.op(kCards).op(kPrize).u16(1).u16(0x8004).u16(0x8005).op(kFree).op(kPrize).u16(0).u16(0x8004).u16(0x8005);
		f.op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK(s.screen == script::Screen::CardPick && (s.cardPrizes == script::ScriptState::CardPrizes{}));
		s.cardPrizes->items[1] = 92;
		s.cardPrizes->counts[1] = 1;
		s.screen.reset();
		PT_CHECK(script::load(script::save(s)) == s);
		PT_CHECK(script::step(s, commands, one(file), {}) && !s.cardPrizes && s.contexts.size() == 1);
		PT_CHECK(script::variable(s, 0x8004) == 92 && script::variable(s, 0x8005) == 1);
		PT_CHECK(!script::step(s, commands, one(file), {}));
		Builder g(1);
		g.entry(0);
		g.op(kCards).op(kPrize).u16(3).u16(0x8004).u16(0x8005).op(cmd::end);
		script::ScriptState past;
		PT_CHECK(script::start(past, one(g.done()), {0, 0, 0}) && script::step(past, commands, one(g.done()), {}));
		past.screen.reset();
		PT_CHECK(!script::step(past, commands, one(g.done()), {}));
	}
}
