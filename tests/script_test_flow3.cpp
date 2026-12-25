// The script runner on scripts built here, part 3 (script_test.cpp runs them; docs/design/script-runner.md).

#include "script_test_parts.h"

void flow3() {
	const auto commands = script::Commands::engine();
	// 3 sets its variable to the count and lowers it every other step; the script goes on 2 × count + 1 steps after
	// the 3. A count of 0 wraps.
	const auto counts = [&](std::uint16_t count, std::optional<std::pair<int, std::uint16_t>> cut) {
		Builder cd(1);
		cd.entry(0);
		cd.op(countDown).u16(count).u16(0x8004);
		cd.op(cmd::end);
		const Blob cdf = cd.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(cdf), {0, 0, 0}) && script::step(e, commands, one(cdf)));
		PT_CHECK(script::variable(e, 0x8004) == count);
		std::vector<std::uint16_t> seen;
		int took = 0;
		for (; took < 200 && !e.contexts.empty(); ++took) {
			if (cut && took + 1 == cut->first) {
				PT_CHECK(script::setVariable(e, 0x8004, cut->second));
			}
			PT_CHECK(script::step(e, commands, one(cdf)));
			seen.push_back(*script::variable(e, 0x8004));
		}
		return std::pair{took, seen};
	};
	PT_CHECK(counts(1, {}) == (std::pair{3, std::vector<std::uint16_t>{0, 0, 0}}));
	PT_CHECK(counts(2, {}) == (std::pair{5, std::vector<std::uint16_t>{1, 1, 0, 0, 0}}));
	PT_CHECK(counts(30, {}).first == 61 && counts(30, std::pair{5, std::uint16_t{1}}).first == 7);
	PT_CHECK(counts(0, {}).first == 200 && counts(0, {}).second.front() == 0xFFFF);

	// A Pokémon Center's commands: 203 gathers changes to the player's look and goes on two steps later, 204 hands
	// them over; 513, 410 and 347 write the zone, the party's count of non-eggs and a badge; 571 asks for the
	// healing machine and waits 180 + 34 × balls steps; 334 asks for the heal.
	Builder pc(1);
	pc.entry(0);
	pc.op(changePlayer).u16(0x100);
	pc.op(applyPlayer);
	pc.op(zoneNumber).u16(0x8004);
	pc.op(hatchedCount).u16(0x8005);
	pc.op(hasBadge).u16(0x8007).u16(0x8006);
	pc.op(healMachine).u16(0x8005);
	pc.op(healParty);
	pc.op(cmd::end);
	const Blob pcf = pc.done();
	script::ScriptState center;
	PT_CHECK(script::setVariable(center, 0x8007, 2));
	script::Input atCenter;
	atCenter.zone = 420;
	atCenter.hatched = 2;
	atCenter.badges = 0x05;
	PT_CHECK(script::start(center, one(pcf), {0, 0, 0}) && script::step(center, commands, one(pcf), atCenter));
	PT_CHECK(center.playerChanges == 0x100 && !center.handingOver);
	PT_CHECK(script::step(center, commands, one(pcf), atCenter) && center.playerChanges == 0x100);
	PT_CHECK(script::step(center, commands, one(pcf), atCenter) && center.handingOver && center.playerChanges == 0);
	PT_CHECK(script::variable(center, 0x8004) == 420 && script::variable(center, 0x8005) == 2 &&
			 script::variable(center, 0x8006) == 1 && center.healMachine && center.healMachine->balls == 2 && !center.heal);
	int machine = 0;
	std::vector<int> soundsAt;
	for (; machine < 400 && !center.heal; ++machine) {
		center.sounds.clear();
		PT_CHECK(script::step(center, commands, one(pcf), atCenter));
		if (!center.sounds.empty()) {
			PT_CHECK(center.sounds.size() == 1 && center.healMachine && center.sounds[0] == 0x5FE);
			soundsAt.push_back(center.healMachine ? center.healMachine->elapsed : 0);
		}
	}
	PT_CHECK(machine == 180 + 34 * 2 && center.contexts.empty() && !center.healMachine);
	PT_CHECK((soundsAt == std::vector<int>{4, 38}));
	// The balls show with their sounds; their animation starts 32 frames after the last.
	using script::HealMachine;
	PT_CHECK(script::healBallsShown(HealMachine{2, 3}) == 0 && script::healBallsShown(HealMachine{2, 37}) == 1);
	PT_CHECK(script::healBallsShown(HealMachine{2, 247}) == 2 && script::healBallsShown(HealMachine{0, 90}) == 0);
	PT_CHECK(!script::healGlowFrame(HealMachine{2, 69}) && script::healGlowFrame(HealMachine{2, 70}) == 0);
	for (const auto &[badge, gives] : {std::pair{0, 1}, {1, 0}, {2, 1}}) {
		Builder bg(1);
		bg.entry(0);
		bg.op(hasBadge).u16(static_cast<std::uint16_t>(badge)).u16(0x8004);
		bg.op(cmd::end);
		const Blob bgf = bg.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(bgf), {0, 0, 0}) && script::step(e, commands, one(bgf), atCenter));
		PT_CHECK(script::variable(e, 0x8004) == gives);
	}
	for (const auto &missing : {std::pair{hasBadge, 2}, {hatchedCount, 1}, {zoneNumber, 1}}) {
		Builder nb2(1);
		nb2.entry(0);
		nb2.op(missing.first);
		if (missing.second == 2) {
			nb2.u16(0);
		}
		nb2.u16(0x8004);
		nb2.op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, nb2.done()));
	}
	Builder b8(1);
	b8.entry(0);
	b8.op(hasBadge).u16(8).u16(0x8004);
	b8.op(cmd::end);
	const Blob b8f = b8.done();
	script::ScriptState noBadge8;
	PT_CHECK(script::start(noBadge8, one(b8f), {0, 0, 0}) && !script::step(noBadge8, commands, one(b8f), atCenter));
	// 608 and 778 add an event's points (a plain number) to the score, up to 99,999,999; an event past the table
	// (0x8004 is not read as a variable), or no table, is refused.
	{
		const std::array<std::uint16_t, 3> pointsTable{1, 2, 30};
		script::Input in;
		in.scorePoints = pointsTable;
		Builder scoreScript(1);
		scoreScript.entry(0);
		scoreScript.op(addScore).u16(2);
		scoreScript.op(addScore).u16(0);
		scoreScript.op(addScoreToo).u16(2);
		scoreScript.op(cmd::end);
		const Blob scoreFile = scoreScript.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(scoreFile), {0, 0, 0}) && script::step(e, commands, one(scoreFile), in));
		PT_CHECK(e.score == 61 && e.contexts.empty());
		script::ScriptState nearCap;
		nearCap.score = script::kScoreMax - 10;
		PT_CHECK(script::start(nearCap, one(scoreFile), {0, 0, 0}) && script::step(nearCap, commands, one(scoreFile), in) &&
				 nearCap.score == script::kScoreMax);
		PT_CHECK(script::load(script::save(nearCap)) == nearCap);
		Builder pastEnd(1);
		pastEnd.entry(0);
		pastEnd.op(addScore).u16(0x8004);  // a plain number, never a variable
		pastEnd.op(cmd::end);
		const Blob pastf = pastEnd.done();
		script::ScriptState pastTable, noTable;
		PT_CHECK(script::start(pastTable, one(pastf), {0, 0, 0}) && !script::step(pastTable, commands, one(pastf), in));
		PT_CHECK(script::start(noTable, one(scoreFile), {0, 0, 0}) && !script::step(noTable, commands, one(scoreFile), {}));
	}
	// 595 0 starts a timed run and sets flag 0x979; 595 1 clears the flag, gives the bonus for the whole seconds the
	// run took (frames x 560,190 / 33,513,982) and adds event 17 to the score; another value, or no points table, is
	// refused (tools/harness/script_timed_run.py).
	{
		std::array<std::uint16_t, 18> pointsTable{};
		pointsTable[script::kTimedRunEvent] = 10;
		script::Input in;
		in.scorePoints = pointsTable;
		const auto run = [&](std::uint16_t first, int frames, const script::Input &with) {
			Builder tb(1);
			tb.entry(0);
			tb.op(timedRun).u16(first).op(cmd::end);
			const Blob tf = tb.done();
			Builder eb(1);
			eb.entry(0);
			eb.op(timedRun).u16(1).op(cmd::end);
			const Blob ef = eb.done();
			script::ScriptState ts;
			if (!script::start(ts, one(tf), {0, 0, 0}) || !script::step(ts, commands, one(tf), with)) {
				return std::optional<std::tuple<bool, std::uint16_t, std::uint32_t, bool>>{};
			}
			const bool flagged = script::flag(ts, script::kTimedRunFlag).value_or(false);
			for (int frame = 0; frame < frames; ++frame) {
				PT_CHECK(script::step(ts, commands, one(tf), with));
			}
			PT_CHECK(script::load(script::save(ts)) == ts);
			if (!script::start(ts, one(ef), {0, 0, 0}) || !script::step(ts, commands, one(ef), with)) {
				return std::optional<std::tuple<bool, std::uint16_t, std::uint32_t, bool>>{};
			}
			return std::optional{std::tuple{flagged, ts.timeBonus, ts.score, script::flag(ts, script::kTimedRunFlag).value_or(true)}};
		};
		// 122 frames between them is 2.04 seconds, and 1202 is 20.09.
		PT_CHECK((run(0, 121, in) == std::tuple{true, std::uint16_t{1996}, std::uint32_t{10}, false}));
		PT_CHECK((run(0, 1201, in) == std::tuple{true, std::uint16_t{1960}, std::uint32_t{10}, false}));
		PT_CHECK((run(1, 0, in) == std::tuple{false, std::uint16_t{0}, std::uint32_t{20}, false}));
		PT_CHECK(!run(2, 0, in) && !run(0, 0, {}));
	}
	// 624 writes V's mark (or 0) into variable 0x4036 + V in the same frame; V past 3 is refused
	// (tools/harness/script_event_marks.py).
	{
		const auto marked = [&](std::uint16_t v, std::uint8_t on) {
			Builder mb(1);
			mb.entry(0);
			for (std::uint16_t k = 0; k < 4; ++k) {
				mb.op(setNumber).u16(static_cast<std::uint16_t>(0x4036 + k)).u16(0xFFFF);
			}
			mb.op(setNumber).u16(0x8004).u16(2).op(setEventMark).u16(v).u8(on).op(cmd::end);
			const Blob mf = mb.done();
			script::ScriptState ms;
			const bool ran = script::start(ms, one(mf), {0, 0, 0}) && script::step(ms, commands, one(mf), {});
			std::array<std::uint16_t, 4> got{};
			for (std::uint16_t k = 0; k < 4; ++k) {
				got[k] = script::variable(ms, static_cast<std::uint16_t>(0x4036 + k)).value_or(0xFFFF);
			}
			return std::optional{std::pair{ran && ms.contexts.empty(), got}};
		};
		using Marks = std::array<std::uint16_t, 4>;
		constexpr std::uint16_t u = 0xFFFF;
		PT_CHECK((marked(0, 1)->second == Marks{520, u, u, u}) && (marked(3, 1)->second == Marks{u, u, u, 4136}));
		PT_CHECK((marked(0x8004, 1)->second == Marks{u, u, 786, u}) && (marked(1, 0)->second == Marks{u, 0, u, u}));
		PT_CHECK(marked(2, 1)->first && !marked(4, 1)->first);
	}
	// 485 counts a game record (a plain number) one more, up to its cap; a record past the 0x94, or no caps, is
	// refused.
	{
		std::vector<std::uint32_t> recordCaps(script::kRecordCount, script::kWideCap);
		recordCaps[0x73] = script::kNarrowCap;
		script::Input in;
		in.recordCaps = recordCaps;
		Builder countScript(1);
		countScript.entry(0);
		countScript.op(countRecord).u16(0x31).op(countRecord).u16(0x31).op(countRecord).u16(0x73);
		countScript.op(cmd::end);
		const Blob countFile = countScript.done();
		script::ScriptState e;
		e.records[0x73] = script::kNarrowCap - 1;
		PT_CHECK(script::start(e, one(countFile), {0, 0, 0}) && script::step(e, commands, one(countFile), in));
		PT_CHECK(e.records[0x31] == 2 && e.records[0x73] == script::kNarrowCap && e.contexts.empty());
		PT_CHECK(script::load(script::save(e)) == e);
		script::ScriptState over;
		over.records[0x31] = 0xFFFF'FFFEu;  // past its cap: set to the cap, as the game does
		PT_CHECK(script::start(over, one(countFile), {0, 0, 0}) && script::step(over, commands, one(countFile), in));
		PT_CHECK(over.records[0x31] == script::kWideCap);
		script::ScriptState wide;
		wide.records[0x73] = 0x10000;
		PT_CHECK(!script::load(script::save(wide)));
		Builder pastEnd(1);
		pastEnd.entry(0);
		pastEnd.op(countRecord).u16(0x94);
		pastEnd.op(cmd::end);
		const Blob pastf = pastEnd.done();
		script::ScriptState pastRecords, noCaps;
		PT_CHECK(script::start(pastRecords, one(pastf), {0, 0, 0}) && !script::step(pastRecords, commands, one(pastf), in));
		PT_CHECK(script::start(noCaps, one(countFile), {0, 0, 0}) && !script::step(noCaps, commands, one(countFile), {}));
	}
	// 757 puts a 4-byte number in a buffer with its count of digits and padding by its style; more digits than the
	// count, or a style past 3, is refused (tools/harness/script_number.py).
	{
		const auto put = [&](std::uint8_t slot, std::uint32_t v, std::uint8_t style, std::uint8_t count) {
			Builder pb(1);
			pb.entry(0);
			pb.op(bufferPaddedNumber).u8(slot).u16(static_cast<std::uint16_t>(v)).u16(static_cast<std::uint16_t>(v >> 16));
			pb.u8(style).u8(count).op(cmd::end);
			const Blob pf = pb.done();
			script::ScriptState ps;
			const bool ran = script::start(ps, one(pf), {0, 0, 0}) && script::step(ps, commands, one(pf), {});
			PT_CHECK(script::load(script::save(ps)) == ps);
			return ran && ps.buffers[slot] == script::Text::PaddedNumber ? std::optional{ps.bufferNumbers[slot]} : std::nullopt;
		};
		using script::BufferNumber, script::NumberPad;
		PT_CHECK((put(0, 1234, 1, 6) == BufferNumber{1234, 6, NumberPad::Spaces}));
		PT_CHECK((put(0, 1234, 2, 6) == BufferNumber{1234, 6, NumberPad::Zeros}));
		PT_CHECK((put(0, 1234, 0, 6) == BufferNumber{1234, 4, NumberPad::None}));
		PT_CHECK((put(1, 120000, 1, 6) == BufferNumber{120000, 6, NumberPad::Spaces}));
		PT_CHECK((put(0, 0, 0, 3) == BufferNumber{0, 1, NumberPad::None}));
		PT_CHECK((put(0, 7, 3, 4) == BufferNumber{7, 4, NumberPad::None}));
		PT_CHECK(!put(2, 1234567, 1, 3) && !put(0, 7, 4, 4));
	}
	// 821 adds a 4-byte amount to a game record, the sum taken in 32 bits, up to its cap
	// (tools/harness/script_records.py).
	{
		std::vector<std::uint32_t> recordCaps(script::kRecordCount, script::kWideCap);
		recordCaps[0x73] = script::kNarrowCap;
		recordCaps[0x23] = script::kWideLargerCap;
		script::Input in;
		in.recordCaps = recordCaps;
		const auto added = [&](std::uint16_t id, std::uint32_t start, std::uint32_t amount) -> std::optional<std::uint32_t> {
			Builder ab(1);
			ab.entry(0);
			ab.op(addToRecord).u16(id).u16(static_cast<std::uint16_t>(amount)).u16(static_cast<std::uint16_t>(amount >> 16));
			ab.op(cmd::end);
			const Blob af = ab.done();
			script::ScriptState as;
			if (id < script::kRecordCount) {
				as.records[id] = start;
			}
			if (!script::start(as, one(af), {0, 0, 0}) || !script::step(as, commands, one(af), in) || !as.contexts.empty()) {
				return std::nullopt;
			}
			return as.records[id];
		};
		PT_CHECK(added(0x23, 5, 100'000) == 100'005u);
		PT_CHECK(added(0x23, 999'999'000, 999'999) == script::kWideLargerCap);
		PT_CHECK(added(0x31, 999'000, 1'000) == script::kWideCap);
		PT_CHECK(added(0x73, 9'950, 100) == script::kNarrowCap);
		PT_CHECK(added(0x23, 5, 0xFFFF'FFFFu) == 4u);
		PT_CHECK(!added(0x94, 0, 1));
		// 820: the same with an amount that is a value (tools/harness/script_store.py).
		const auto addedValue = [&](std::uint16_t id, std::uint32_t start, std::uint16_t value) {
			Builder vb(1);
			vb.entry(0);
			vb.op(setNumber).u16(0x8005).u16(value).op(addToRecordValue).u16(id).u16(0x8005).op(cmd::end);
			const Blob vf = vb.done();
			script::ScriptState vs;
			vs.records[id] = start;
			PT_CHECK(script::start(vs, one(vf), {0, 0, 0}) && script::step(vs, commands, one(vf), in));
			PT_CHECK(vs.contexts.empty());
			return vs.records[id];
		};
		PT_CHECK(addedValue(0x23, 5, 7) == 12u);
		PT_CHECK(addedValue(0x23, 999'999'995, 7) == script::kWideLargerCap);
		PT_CHECK(addedValue(0x73, 9'950, 100) == script::kNarrowCap);
	}
	// 696 writes a record of kind 10 of a party slot (a value) into group 2 as 566 writes its own: the date, the
	// species, gender, language, game and name; a second leaves it (tools/harness/script_member_record.py). A slot past
	// the party, or no date, is refused.
	{
		Builder rm(1);
		rm.entry(0);
		rm.op(recordMember).u16(0x8005).op(recordMember).u16(0x8005).op(cmd::end);
		const Blob rmf = rm.done();
		const script::MemberNote togepi{175, 0, 2, 12, {0x12B, 0x12C, 0x12D, 0xFFFF}};
		script::Input in;
		in.date = std::array<std::uint8_t, 4>{4, 1, 1, 26};
		in.memberNote = [&](std::uint16_t slot) { return slot == 0 ? std::optional{togepi} : std::nullopt; };
		script::ScriptState e;
		PT_CHECK(script::start(e, one(rmf), {0, 0, 0}) && script::step(e, commands, one(rmf), in) && e.contexts.empty());
		script::Record want{10, 0, {4, 1, 1, 26}, 175, 0};
		want.language = 2;
		want.version = 12;
		want.name = togepi.name;
		PT_CHECK(e.group2[0] == want && e.group2[1] == script::Record{});
		PT_CHECK(script::load(script::save(e)) == e);
		script::ScriptState beyond, undated;
		PT_CHECK(script::setVariable(beyond, 0x8005, 1));
		PT_CHECK(script::start(beyond, one(rmf), {0, 0, 0}) && !script::step(beyond, commands, one(rmf), in));
		in.date.reset();
		PT_CHECK(script::start(undated, one(rmf), {0, 0, 0}) && !script::step(undated, commands, one(rmf), in));
	}
	// The look chooser (script-commands/200-299.md, Commands 217 and 340-342): 340 names the four offered looks'
	// classes in buffers 0-3; 341 and 668 give a row's class and look; 342 sets the look; 217 names the look's class;
	// 836 names a class; 838 empties a buffer. Rows past 3, a look that is not the gender's and no looks given are
	// refused.
	{
		const std::array<script::Look, 3> genderLooks{{{3, 60}, {5, 6}, {11, 24}}};
		script::Input in;
		in.looks = genderLooks;
		in.offeredLooks = std::array<script::Look, script::kLookRows>{{{5, 6}, {11, 24}, {3, 60}, {5, 6}}};
		const auto runWith = [&](script::ScriptState &st, const Blob &b, const script::Input &input) {
			return script::start(st, one(b), {0, 0, 0}) && script::step(st, commands, one(b), input) && st.contexts.empty();
		};
		Builder lk(1);
		lk.entry(0);
		lk.op(bufferLooks);
		lk.op(setNumber).u16(0x8004).u16(2);
		lk.op(lookClass).u16(0x8004).u16(0x8005);
		lk.op(lookId).u16(1).u16(0x8006);
		lk.op(setLook).u16(0x8006);
		lk.op(bufferLook).u8(5);
		lk.op(bufferClass).u8(6).u16(0x8005);
		lk.op(clearBuffer).u8(1);
		lk.op(cmd::end);
		script::ScriptState e;
		e.look = 3;
		PT_CHECK(runWith(e, lk.done(), in));
		const auto names = script::Text::ClassWithArticle;
		PT_CHECK(e.buffers[0] == names && e.bufferValues[0] == 6 && e.buffers[2] == names && e.bufferValues[2] == 60);
		PT_CHECK(e.buffers[1] == script::Text::None && e.bufferValues[1] == 0);
		PT_CHECK(script::variable(e, 0x8005) == 60 && script::variable(e, 0x8006) == 11 && e.look == 11);
		PT_CHECK(e.buffers[5] == names && e.bufferValues[5] == 24 && e.buffers[6] == names && e.bufferValues[6] == 60);
		PT_CHECK(script::load(script::save(e)) == e);
		Builder row4(1);
		row4.entry(0);
		row4.op(lookId).u16(4).u16(0x8006);
		row4.op(cmd::end);
		script::ScriptState r4;
		PT_CHECK(!runWith(r4, row4.done(), in));
		Builder unknownLook(1);
		unknownLook.entry(0);
		unknownLook.op(bufferLook).u8(0);
		unknownLook.op(cmd::end);
		script::ScriptState stranger;
		stranger.look = 70;
		PT_CHECK(!runWith(stranger, unknownLook.done(), in));
		script::ScriptState noLooks;
		PT_CHECK(!runWith(noLooks, lk.done(), {}));
	}
	// 564 and 616 give the clock's weekday and hour; 395 asks the field to move a sign, as 394 a warp.
	{
		script::Input in;
		in.date = std::array<std::uint8_t, 4>{5, 2, 1, 26};
		in.hour = 20;
		Builder ck(1);
		ck.entry(0);
		ck.op(weekday).u16(0x8004);
		ck.op(hour).u16(0x8005);
		ck.op(setNumber).u16(0x8006).u16(243);
		ck.op(moveSign).u16(1).u16(0x8006).u16(650);
		ck.op(cmd::end);
		const Blob ckf = ck.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(ckf), {0, 0, 0}) && script::step(e, commands, one(ckf), in));
		PT_CHECK(script::variable(e, 0x8004) == 5 && script::variable(e, 0x8005) == 20);
		PT_CHECK((e.signMoves == std::vector<script::WarpMove>{{1, 243, 650}}));
		PT_CHECK(script::load(script::save(e)) == e);
		script::ScriptState noClock;
		PT_CHECK(script::start(noClock, one(ckf), {0, 0, 0}) && !script::step(noClock, commands, one(ckf), {}));
	}
	// 369 puts the lift down and goes on in the same step (tools/harness/script_hearthome_lift.py).
	{
		Builder lf(1);
		lf.entry(0);
		lf.op(resetLift).op(cmd::end);
		const Blob liftf = lf.done();
		script::ScriptState ls;
		ls.liftUp = true;
		PT_CHECK(script::load(script::save(ls)) == ls);
		PT_CHECK(script::start(ls, one(liftf), {0, 0, 0}) && script::step(ls, commands, one(liftf)));
		PT_CHECK(!ls.liftUp && ls.hearthomeBlock && ls.contexts.empty());
		PT_CHECK(script::load(script::save(ls)) == ls);
		// 367 sets the Pastoria Gym's water to level 1; 372 and 369 leave no water.
		Builder wf(1);
		wf.entry(0);
		wf.op(resetWater).op(cmd::end);
		const Blob waterf = wf.done();
		script::ScriptState ws;
		ws.liftUp = true;
		ws.hearthomeBlock = true;
		PT_CHECK(runAll(ws, waterf) && !ws.liftUp && !ws.hearthomeBlock && ws.waterLevel == script::kStartingWaterLevel);
		PT_CHECK(script::load(script::save(ws)) == ws);
		Builder zf(1);
		zf.entry(0);
		zf.op(clearMapBlock).op(cmd::end);
		PT_CHECK(runAll(ws, zf.done()) && !ws.waterLevel && ws.veilstoneBlock);  // kind 4, the bags' push
		PT_CHECK(script::load(script::save(ws)) == ws);
		// 752 gives the block kind 10 and empties it (script_hearthome_lift.py).
		ws.liftUp = true;
		Builder tf(1);
		tf.entry(0);
		tf.op(setMapKindTen).op(cmd::end);
		PT_CHECK(runAll(ws, tf.done()) && !ws.liftUp);
		// 368 on a switch sets the level at once and holds the script while the water moves: 1 to 0 or 2 takes 96
		// frames, 0 to 0 34, 1 to 1 30, no switch 2; with no level or no field it fails
		// (tools/harness/script_water_switch.py).
		Builder pf(1);
		pf.entry(0);
		pf.op(pressWaterSwitch).op(cmd::end);
		const Blob pressf = pf.done();
		const auto pressed = [&](std::optional<std::uint8_t> from, std::optional<std::uint16_t> model) {
			script::ScriptState press;
			press.waterLevel = from;
			script::Input at;
			at.waterSwitch = model;
			int frames = 0;
			if (!script::start(press, one(pressf), {0, 0, 0})) {
				return std::pair{-1, press.waterLevel};
			}
			while (!press.contexts.empty() && frames < 400 && script::step(press, commands, one(pressf), at)) {
				++frames;
			}
			return std::pair{press.contexts.empty() ? frames : -1, press.waterLevel};
		};
		using Pressed = std::pair<int, std::optional<std::uint8_t>>;
		PT_CHECK(pressed(1, 0xF1) == Pressed(97, 0) && pressed(1, 0xEF) == Pressed(97, 2));
		PT_CHECK(pressed(0, 0xF1) == Pressed(35, 0) && pressed(1, 0xF0) == Pressed(31, 1));
		PT_CHECK(pressed(0, 0xEF) == Pressed(161, 2) && pressed(2, 0) == Pressed(3, 2));
		// Its sound starts 2 frames after 368 and stops 2 before the script goes on, but not from 1 to 1.
		const auto heard = [&](std::uint16_t model) {
			script::ScriptState press;
			press.waterLevel = 1;
			script::Input at;
			at.waterSwitch = model;
			std::pair<int, int> on{-1, -1};
			PT_CHECK(script::start(press, one(pressf), {0, 0, 0}).has_value());
			for (int k = 0; !press.contexts.empty() && k < 400; ++k) {
				press.sounds.clear();
				press.soundsStopped.clear();
				PT_CHECK(script::step(press, commands, one(pressf), at).has_value());
				on.first = std::ranges::contains(press.sounds, script::kWaterSound) ? k : on.first;
				on.second = std::ranges::contains(press.soundsStopped, script::kWaterSound) ? k : on.second;
			}
			return on;
		};
		PT_CHECK(heard(0xF1) == std::pair(2, 94) && heard(0xF0) == std::pair(-1, -1));
		// The water's way (tools/harness/field_water_move.py): from level 1 to 0 and to 2, its first step out 30 frames
		// after 368, one of 1.0 every 2 frames, there after 92; the sound from 2 to 94; saved and read on the way.
		for (const auto &[model, way] : {std::pair{std::uint16_t{0xF1}, -1}, {std::uint16_t{0xEF}, 1}}) {
			script::ScriptState move;
			move.waterLevel = 1;
			script::Input at;
			at.waterSwitch = model;
			PT_CHECK(script::start(move, one(pressf), {0, 0, 0}) && script::step(move, commands, one(pressf), at));
			int sounds = 0, stops = 0;
			for (int t = 1; t <= 96; ++t) {
				move.sounds.clear();
				move.soundsStopped.clear();
				PT_CHECK(script::step(move, commands, one(pressf), at).has_value());
				const int steps = t < 30 ? 0 : std::min((t - 30) / 2 + 1, 32);
				PT_CHECK(script::waterHeight(*move.waterLevel, move.waterMove) == 0x20000 + way * steps * 0x1000);
				sounds += !move.sounds.empty() ? t : 0;
				stops += !move.soundsStopped.empty() ? t : 0;
				PT_CHECK(script::load(script::save(move)) == move);
			}
			PT_CHECK(sounds == 2 && stops == 94 && !move.waterMove);
		}
		PT_CHECK(pressed(std::nullopt, 0xF1).first == -1 && pressed(1, std::nullopt).first == -1);
	}
	// Spear Pillar's 582, 93, 396 and 794 (tools/harness/script_spear_pillar.py): 582 gives 12 in its frame; 93 goes
	// on at the next frame; 396 asks the field to turn someone at once, in its frame; 794 asks play to mark a species
	// seen and goes on 3 frames later. A facing past 3 and species 0 or past 493 fail.
	{
		Builder spear(1);
		spear.entry(0);
		spear.op(alwaysTwelve).u16(0x800C).op(turnAtOnce).u16(0xFF).u16(2).op(cmd::end);
		const Blob spearFile = spear.done();
		script::ScriptState pillar;
		PT_CHECK(script::start(pillar, one(spearFile), {0, 0, 0}) && script::step(pillar, commands, one(spearFile), {}));
		PT_CHECK(pillar.contexts.empty() && script::variable(pillar, 0x800C) == 12);
		PT_CHECK((pillar.turns == std::vector<script::Turn>{{0xFF, 2}}));
		PT_CHECK(script::load(script::save(pillar)) == pillar);
		const auto frames = [&](Builder &b) {
			script::ScriptState run;
			const Blob built = b.done();
			int count = 0;
			if (!script::start(run, one(built), {0, 0, 0})) {
				return std::pair{-1, run};
			}
			while (!run.contexts.empty() && count < 20 && script::step(run, commands, one(built), {})) {
				++count;
			}
			return std::pair{run.contexts.empty() ? count : -1, run};
		};
		Builder scene(1);
		scene.entry(0);
		scene.op(soundScene93).op(cmd::end);
		PT_CHECK(frames(scene).first == 2);
		Builder link(1);  // 336: the next command 3 frames later
		link.entry(0);
		link.op(endLink).op(cmd::end);
		PT_CHECK(frames(link).first == 4);
		Builder seen(1);
		seen.entry(0);
		seen.op(markSeen).u16(483).op(markSeen).u16(484).op(cmd::end);
		const auto marked = frames(seen);
		PT_CHECK(marked.first == 7 && (marked.second.seenSpecies == std::vector<std::uint16_t>{483, 484}));
		PT_CHECK(script::load(script::save(marked.second)) == marked.second);
		for (const std::uint16_t bad : {std::uint16_t{0}, std::uint16_t{494}}) {
			Builder b(1);
			b.entry(0);
			b.op(markSeen).u16(bad).op(cmd::end);
			PT_CHECK(frames(b).first == -1);
		}
		Builder facing(1);
		facing.entry(0);
		facing.op(turnAtOnce).u16(0xFF).u16(4).op(cmd::end);
		PT_CHECK(frames(facing).first == -1);
		// The Distortion World's 801 and 802 (tools/harness/script_distortion.py): 801 0 goes on at the next frame,
		// 802 in its own; 801 with any other effect fails.
		Builder distortion(1);
		distortion.entry(0);
		distortion.op(distortionEffect).u16(0).op(distortionEffectEnd).op(cmd::end);
		PT_CHECK(frames(distortion).first == 2);
		Builder ended(1);
		ended.entry(0);
		ended.op(distortionEffectEnd).op(cmd::end);
		PT_CHECK(frames(ended).first == 1);
		Builder other(1);
		other.entry(0);
		other.op(distortionEffect).u16(1).op(cmd::end);
		PT_CHECK(frames(other).first == -1);
		// The League's 602 (tools/harness/script_league_prop.py): the script goes on 140 + 34 V frames later, V the
		// value's low byte and 0 counted as 1. Its balls (ScriptState::leagueProp, script_league_balls.py): the first
		// shows 7 frames after 602, the last 34 (V - 1) after that, their animation runs from 32 frames after the last
		// until a frame after the script goes on, and they survive a save.
		for (const auto &[v, waited] : {std::pair{0, 174}, std::pair{1, 174}, std::pair{6, 344}, std::pair{0x103, 242}}) {
			script::ScriptState run;
			Builder b(1);
			b.entry(0);
			b.op(leagueProp).u16(static_cast<std::uint16_t>(v)).op(cmd::end);
			const Blob built = b.done();
			int count = 0;
			PT_CHECK(script::start(run, one(built), {0, 0, 0}).has_value());
			const auto balls = static_cast<std::uint8_t>(std::max(v & 0xFF, 1));
			std::optional<int> first, last, glow;
			while (!run.contexts.empty() && count < 400 && script::step(run, commands, one(built), {})) {
				++count;
				if (!run.leagueProp) {
					continue;
				}
				const int elapsed = run.leagueProp->elapsed;
				const std::uint8_t shown = script::leagueBallsShown(*run.leagueProp);
				if (!first && shown > 0) {
					first = elapsed;
				}
				if (!last && shown == balls) {
					last = elapsed;
				}
				if (!glow && script::leagueGlowFrame(*run.leagueProp)) {
					glow = elapsed;
				}
				if (count == 100) {
					auto again = script::load(script::save(run));
					PT_CHECK(again && again->leagueProp == run.leagueProp);
				}
			}
			PT_CHECK(run.contexts.empty() && count == waited + 1);
			PT_CHECK(first == 7 && last == 7 + 34 * (balls - 1) && glow == *last + 32);
			PT_CHECK(run.leagueProp && script::leagueBallsShown(*run.leagueProp) == balls);
			PT_CHECK(script::step(run, commands, one(built), {}).has_value() && !run.leagueProp);
		}
	}
}
