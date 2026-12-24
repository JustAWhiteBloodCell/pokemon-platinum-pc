// The script runner on scripts built here, part 5 (script_test.cpp runs them; docs/design/script-runner.md).

#include "script_test_parts.h"

void flow5() {
	const auto commands = script::Commands::engine();
	// 437 opens the records screen its value picks and waits until it is closed; past 5 is refused
	// (tools/harness/script_records_screen.py).
	{
		const auto shown = [&](std::uint16_t screen) {
			Builder rb(1);
			rb.entry(0);
			rb.op(setNumber).u16(0x8004).u16(2).op(showRecords).u16(screen).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob rf = rb.done();
			script::ScriptState rs;
			if (!script::start(rs, one(rf), {0, 0, 0}) || !script::step(rs, commands, one(rf), {})) {
				return std::optional<std::uint8_t>{};
			}
			const std::optional<std::uint8_t> asked = rs.recordsScreen;
			PT_CHECK(script::load(script::save(rs)) == rs);
			PT_CHECK(script::step(rs, commands, one(rf), {}) && rs.contexts.size() == 1);
			rs.recordsScreen.reset();
			PT_CHECK(script::step(rs, commands, one(rf), {}) && rs.contexts.empty() && script::variable(rs, 0x4000) == 1);
			return asked;
		};
		PT_CHECK(shown(0) == 0 && shown(5) == 5 && shown(0x8004) == 2 && !shown(6));
	}
	// 712 opens the Battle Frontier record screen with its three values, the first two cut to a byte, and waits until
	// it is closed (tools/harness/script_frontier_record.py).
	{
		Builder fb(1);
		fb.entry(0);
		fb.op(setNumber).u16(0x8000).u16(0x105);
		fb.op(showFrontierRecord).u16(2).u16(0x8000).u16(9).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob ff = fb.done();
		script::ScriptState fs;
		PT_CHECK(script::start(fs, one(ff), {0, 0, 0}) && script::step(fs, commands, one(ff), {}));
		PT_CHECK((fs.frontierRecord == script::FrontierRecord{2, 5, 9}) && script::load(script::save(fs)) == fs);
		PT_CHECK(script::step(fs, commands, one(ff), {}) && fs.contexts.size() == 1);
		fs.frontierRecord.reset();
		PT_CHECK(script::step(fs, commands, one(ff), {}) && fs.contexts.empty() && script::variable(fs, 0x4000) == 1);
	}
	// 473 opens the Battle Tower record screen with its two values and waits until it is closed
	// (tools/harness/script_tower_record.py).
	{
		Builder tb(1);
		tb.entry(0);
		tb.op(setNumber).u16(0x8001).u16(1);
		tb.op(showTowerRecord).u16(0).u16(0x8001).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob tf = tb.done();
		script::ScriptState ts;
		PT_CHECK(script::start(ts, one(tf), {0, 0, 0}) && script::step(ts, commands, one(tf), {}));
		PT_CHECK((ts.towerRecord == script::TowerRecord{0, 1}) && script::load(script::save(ts)) == ts);
		PT_CHECK(script::step(ts, commands, one(tf), {}) && ts.contexts.size() == 1);
		ts.towerRecord.reset();
		PT_CHECK(script::step(ts, commands, one(tf), {}) && ts.contexts.empty() && script::variable(ts, 0x4000) == 1);
	}
	// 644 writes the count of Unown forms seen into its variable in the same frame; with no Pokédex given it is refused
	// (tools/harness/script_unown_seen.py).
	{
		Builder ub(1);
		ub.entry(0);
		ub.op(unownSeenCount).u16(0x8004).op(cmd::end);
		const Blob uf = ub.done();
		for (const std::uint8_t count : std::array<std::uint8_t, 3>{0, 3, 28}) {
			script::ScriptState us;
			script::Input in;
			in.unownSeen = count;
			PT_CHECK(script::start(us, one(uf), {0, 0, 0}) && script::step(us, commands, one(uf), in) &&
					 us.contexts.empty() && script::variable(us, 0x8004) == count);
		}
		script::ScriptState none;
		PT_CHECK(!runAll(none, uf));
	}
	// 805 gives 0 with the extra save data not made, else the count of species with a win in its block 1; with no
	// save given it is refused (tools/harness/script_hall_species.py).
	{
		Builder hb(1);
		hb.entry(0);
		hb.op(setNumber).u16(0x8005).u16(7).op(hallSpeciesCount).u16(0x8005).op(cmd::end);
		const Blob hf = hb.done();
		const auto counted = [&](std::optional<bool> made, std::optional<std::uint16_t> species) -> std::optional<int> {
			script::ScriptState hs;
			script::Input in;
			in.extraSaveMade = made;
			script::HallCells cells{};
			for (std::size_t n = 0; n < species.value_or(0); ++n) {
				cells[n % script::kHallKinds][n] = 1;
			}
			cells[0][script::kHallCounted] = 1;  // the last species is not counted
			in.hallCells = species ? &cells : nullptr;
			if (!script::start(hs, one(hf), {0, 0, 0}) || !script::step(hs, commands, one(hf), in) ||
				!hs.contexts.empty()) {
				return std::nullopt;
			}
			return script::variable(hs, 0x8005).value_or(0xFFFF);
		};
		PT_CHECK(counted(false, std::nullopt) == 0 && counted(false, 30) == 0 && counted(true, 30) == 30);
		PT_CHECK(counted(true, 0) == 0 && !counted(true, std::nullopt) && !counted(std::nullopt, 30));
	}
	// 655 gives 0 before the Hall of Fame is entered (flag 0x964 clear), else the count it is given, and the script
	// goes on 4 frames later; entered with no count given it is refused (tools/harness/script_fame_count.py).
	{
		Builder fb(1);
		fb.entry(0);
		fb.op(setNumber).u16(0x8005).u16(7).op(fameEntries).u16(0x8005).op(cmd::end);
		const Blob ff = fb.done();
		const auto counted = [&](bool entered, std::optional<std::uint16_t> entries) -> std::pair<int, int> {
			script::ScriptState fs;
			script::Input in;
			in.fameEntries = entries;
			if (!script::setFlag(fs, script::kFameFlag, entered) || !script::start(fs, one(ff), {0, 0, 0})) {
				return {-1, -1};
			}
			int frames = 0;
			while (!fs.contexts.empty() && frames < 10 && script::step(fs, commands, one(ff), in)) {
				++frames;
			}
			return {fs.contexts.empty() ? frames : -1, script::variable(fs, 0x8005).value_or(0xFFFF)};
		};
		PT_CHECK((counted(false, std::nullopt) == std::pair{5, 0} && counted(false, 3) == std::pair{5, 0}));
		PT_CHECK((counted(true, 3) == std::pair{5, 3} && counted(true, std::nullopt).first == -1));
	}
	// The PC's commands (tools/harness/script_pc_paths.py): 436 gives the mailbox's mails, 683 the seal kinds held, 822
	// 1 with no Hall of Fame record, each in its frame, and 436 and 683 are refused with no save given; 779 goes on;
	// 177 and 435 open their screens and wait until they close.
	{
		constexpr std::uint16_t hallOfFame = 177, mailbox = 435, mailCount = 436, sealKinds = 683, afterBoxes = 779,
								noFameRecord = 822;
		Builder pb(1);
		pb.entry(0);
		pb.op(mailCount).u16(0x8000).op(sealKinds).u16(0x8001).op(noFameRecord).u16(0x8002).op(afterBoxes);
		pb.op(cmd::end);
		const Blob pf = pb.done();
		const auto counts = [&](script::Input in) -> std::optional<std::array<std::uint16_t, 3>> {
			script::ScriptState ps;
			if (!script::start(ps, one(pf), {0, 0, 0}) || !script::step(ps, commands, one(pf), in) ||
				!ps.contexts.empty()) {
				return std::nullopt;
			}
			return std::array{*script::variable(ps, 0x8000), *script::variable(ps, 0x8001),
							  *script::variable(ps, 0x8002)};
		};
		script::Input in;
		in.mails = 2;
		in.sealCase.emplace();
		in.sealCase->stored[0] = 3;
		in.sealCase->stored[79] = 1;
		in.sealCase->held[5] = 4;
		in.fameEntries = 0;
		PT_CHECK((counts(in) == std::array<std::uint16_t, 3>{2, 2, 1}));
		in.fameEntries = 12;
		PT_CHECK((counts(in) == std::array<std::uint16_t, 3>{2, 2, 0}));
		in.fameEntries.reset();
		PT_CHECK((counts(in) == std::array<std::uint16_t, 3>{2, 2, 1}));
		script::Input noMail = in;
		noMail.mails.reset();
		script::Input noSeals = in;
		noSeals.sealCase.reset();
		PT_CHECK(!counts(noMail) && !counts(noSeals));
		for (const auto &[command, screen] : {std::pair{hallOfFame, script::Screen::HallOfFame},
											 std::pair{mailbox, script::Screen::Mailbox}}) {
			Builder sb(1);
			sb.entry(0);
			sb.op(command).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob sf = sb.done();
			script::ScriptState ss;
			PT_CHECK(script::start(ss, one(sf), {0, 0, 0}) && script::step(ss, commands, one(sf), {}));
			PT_CHECK(ss.screen == screen && script::load(script::save(ss)) == ss);
			ss.screen.reset();
			PT_CHECK(script::step(ss, commands, one(sf), {}) && ss.contexts.empty() &&
					 script::variable(ss, 0x4000) == 1);
		}
	}
	// 596 gives 1 when all 6 entries of save section 32 hold a Pokémon, else 0, in the same frame; with no save given
	// it is refused (tools/harness/script_transfer_full.py).
	{
		Builder tb(1);
		tb.entry(0);
		tb.op(setNumber).u16(0x800C).u16(7).op(transferFull).u16(0x800C).op(cmd::end);
		const Blob tf = tb.done();
		for (const bool full : {false, true}) {
			script::ScriptState ts;
			script::Input in;
			in.transferFull = full;
			PT_CHECK(script::start(ts, one(tf), {0, 0, 0}) && script::step(ts, commands, one(tf), in) &&
					 ts.contexts.empty() && script::variable(ts, 0x800C) == (full ? 1 : 0));
		}
		script::ScriptState none;
		PT_CHECK(!runAll(none, tf));
	}
	// 785 and 786 ask the field to add and remove people of the zone's own list, in order, by a value each, in the same
	// frame; more than 19 at once is refused (tools/harness/script_listed_people.py).
	{
		Builder lp(1);
		lp.entry(0);
		lp.op(setNumber).u16(0x8004).u16(132);
		lp.op(addListedPerson).u16(131).op(addListedPerson).u16(0x8004).op(removeListedPerson).u16(131).op(cmd::end);
		script::ScriptState ls;
		PT_CHECK(runAll(ls, lp.done()) && ls.contexts.empty());
		PT_CHECK((ls.listedPeople == std::vector<script::ListedPerson>{{131, false}, {132, false}, {131, true}}));
		PT_CHECK(script::load(script::save(ls)) == ls);
		Builder many(1);
		many.entry(0);
		for (std::size_t i = 0; i <= script::kListedPeople; ++i) {
			many.op(addListedPerson).u16(128);
		}
		many.op(cmd::end);
		script::ScriptState full;
		PT_CHECK(!runAll(full, many.done()) && full.listedPeople.size() == script::kListedPeople);
	}
	// 808 asks for Giratina's forms, by the held item for 0, else the other form; its operand is a value, and the
	// script goes on in the next frame (tools/harness/script_form.py).
	{
		const auto asked = [&](std::uint16_t operand) {
			Builder gb(1);
			gb.entry(0);
			gb.op(giratinaForms).u16(operand).op(cmd::end);
			const Blob formf = gb.done();
			script::ScriptState gs;
			PT_CHECK(script::setVariable(gs, 0x8004, 1));
			int frames = 0;
			bool ran = script::start(gs, one(formf), {0, 0, 0}) && script::step(gs, commands, one(formf), {}).has_value();
			while (ran && !gs.contexts.empty() && frames < 10) {
				PT_CHECK(script::load(script::save(gs)) == gs);
				ran = script::step(gs, commands, one(formf), {}).has_value();
				++frames;
			}
			return std::pair{gs.giratinaForms, ran ? frames : -1};
		};
		using script::GiratinaForms;
		PT_CHECK((asked(0) == std::pair{std::optional{GiratinaForms::ByItem}, 1}));
		PT_CHECK((asked(1) == std::pair{std::optional{GiratinaForms::Other}, 1}));
		PT_CHECK((asked(2) == std::pair{std::optional{GiratinaForms::Other}, 1}));
		PT_CHECK((asked(0x8004) == std::pair{std::optional{GiratinaForms::Other}, 1}));
	}
	// 373 makes the map block room N's walkways at rotation 2, 1 or 0, or 0 on the room's row (z 14, 21 or 25); 374
	// turns them a quarter on, a quarter back or a half at once and goes on 34 or 66 frames later
	// (tools/harness/script_walkways.py).
	{
		using script::Walkways;
		const auto walked = [&](std::uint8_t room, std::uint16_t z, std::optional<std::uint8_t> turn) {
			Builder wb(1);
			wb.entry(0);
			wb.op(setUpWalkways).u8(room);
			if (turn) {
				wb.op(turnWalkways).u8(*turn);
			}
			wb.op(cmd::end);
			const Blob wf = wb.done();
			script::ScriptState ws;
			ws.tramStop = 1;
			script::Input at;
			at.playerAt = std::array<std::uint16_t, 2>{0, z};
			int frames = 0;
			bool ran = script::start(ws, one(wf), {0, 0, 0}) && script::step(ws, commands, one(wf), at).has_value();
			if (turn && ran) {
				PT_CHECK(ws.walkways && ws.walkways->turn == (script::WalkwayTurn{*turn, 0}));
				PT_CHECK((ws.sounds == std::vector<std::uint16_t>{script::kWalkwayTurnSound}));
			}
			while (ran && !ws.contexts.empty() && frames < 100) {
				PT_CHECK(script::load(script::save(ws)) == ws);
				ran = script::step(ws, commands, one(wf), at).has_value();
				++frames;
				// The turn lasts as long as the wait: gone in the step the script goes on in.
				if (turn && ws.walkways) {
					PT_CHECK(ws.contexts.empty() ? !ws.walkways->turn
												 : ws.walkways->turn && ws.walkways->turn->elapsed == frames);
				}
			}
			ran = ran && ws.contexts.empty() && !ws.tramStop;
			return std::tuple{ran, ws.walkways, frames};
		};
		const auto turned = [](std::uint8_t room, std::uint8_t rotation, int frames) {
			return std::tuple{true, std::optional{Walkways{room, rotation}}, frames};
		};
		PT_CHECK(walked(0, 0, std::nullopt) == turned(0, 2, 0) && walked(1, 0, std::nullopt) == turned(1, 1, 0));
		PT_CHECK(walked(2, 0, std::nullopt) == turned(2, 0, 0) && walked(0, 14, std::nullopt) == turned(0, 0, 0));
		PT_CHECK(walked(1, 21, std::nullopt) == turned(1, 0, 0) && walked(2, 25, std::nullopt) == turned(2, 0, 0));
		PT_CHECK(walked(1, 14, std::nullopt) == turned(1, 1, 0));
		PT_CHECK(walked(1, 0, 0) == turned(1, 2, 34) && walked(0, 0, 0) == turned(0, 3, 34));
		PT_CHECK(walked(2, 0, 2) == turned(2, 2, 66) && walked(1, 0, 1) == turned(1, 0, 34));
		PT_CHECK(walked(1, 21, 1) == turned(1, 3, 34) && walked(1, 21, 2) == turned(1, 2, 66));
		PT_CHECK(!std::get<0>(walked(1, 0, 3)) && !std::get<0>(walked(3, 0, std::nullopt)));
		Builder alone(1);
		alone.entry(0);
		alone.op(turnWalkways).u8(0).op(cmd::end);
		script::ScriptState none;
		PT_CHECK(!runAll(none, alone.done()));
		Builder nofield(1);
		nofield.entry(0);
		nofield.op(setUpWalkways).u8(0).op(cmd::end);
		script::ScriptState noField;
		PT_CHECK(!runAll(noField, nofield.done()));
	}
	// 603 sets up the zone's lift at floor 0 when the player arrived at its row's z, else floor 1; 604 rides it to the
	// other floor in 262 frames on Iron Island and 166 for the League's first, whose lift at floor 1 stays 2 frames
	// (tools/harness/script_lift_ride.py).
	{
		Builder lb(1);
		lb.entry(0);
		lb.op(setUpLift).op(rideLift).op(cmd::end);
		const Blob liftf = lb.done();
		const auto rode = [&](std::uint16_t zone, std::uint16_t z, script::ScriptState &ls) {
			script::Input at;
			at.zone = zone;
			at.playerAt = std::array<std::uint16_t, 2>{11, z};
			int frames = 0;
			if (!script::start(ls, one(liftf), {0, 0, 0})) {
				return -1;
			}
			while (!ls.contexts.empty() && frames < 400 && script::step(ls, commands, one(liftf), at)) {
				++frames;
			}
			return ls.contexts.empty() ? frames : -1;
		};
		using Lift = script::ScriptState::Lift;
		script::ScriptState iron;
		PT_CHECK(rode(291, 23, iron) == 263 && (iron.rideLift == Lift{0, 0}));
		PT_CHECK(script::load(script::save(iron)) == iron);
		script::ScriptState below;
		PT_CHECK(rode(291, 26, below) == 263 && (below.rideLift == Lift{0, 1}));
		script::ScriptState league;
		PT_CHECK(rode(176, 15, league) == 167 && (league.rideLift == Lift{3, 1}));
		script::ScriptState stays;
		PT_CHECK(rode(176, 16, stays) == 3 && (stays.rideLift == Lift{3, 1, false}));
		PT_CHECK(script::load(script::save(stays)) == stays);
		script::ScriptState noLift;
		PT_CHECK(rode(3, 15, noLift) == -1);
		Builder rb(1);
		rb.entry(0);
		rb.op(rideLift).op(cmd::end);
		const Blob ridef = rb.done();
		script::ScriptState none;
		PT_CHECK(script::start(none, one(ridef), {0, 0, 0}) && !script::step(none, commands, one(ridef), {}));
		// 605 gives 1 for a lift that can ride from where 603 set it up, 0 for the League's at floor 1, and fails with
		// no lift (tools/harness/script_lift_movable.py).
		Builder mb(1);
		mb.entry(0);
		mb.op(setUpLift).op(liftMovable).u16(0x8000).op(cmd::end);
		const Blob movef = mb.done();
		for (const auto &[zone, z, want] : {std::tuple{291, 23, 1}, {291, 26, 1}, {176, 15, 1}, {176, 16, 0}}) {
			script::ScriptState ms;
			script::Input at;
			at.zone = static_cast<std::uint16_t>(zone);
			at.playerAt = std::array<std::uint16_t, 2>{11, static_cast<std::uint16_t>(z)};
			PT_CHECK(script::start(ms, one(movef), {0, 0, 0}) && script::step(ms, commands, one(movef), at) &&
					 ms.contexts.empty() && script::variable(ms, 0x8000) == want);
		}
		Builder nb(1);
		nb.entry(0);
		nb.op(liftMovable).u16(0x8000).op(cmd::end);
		const Blob nolift = nb.done();
		script::ScriptState nl;
		PT_CHECK(script::start(nl, one(nolift), {0, 0, 0}) && !script::step(nl, commands, one(nolift), {}));
	}
	// 447: 1 when the Day Care has an egg waiting, else 0, in the same frame (tools/harness/script_egg_waiting.py).
	// With no save it stops the script.
	{
		Builder eb(1);
		eb.entry(0);
		eb.op(eggWaiting).u16(0x8000).op(cmd::end);
		const Blob eggf = eb.done();
		for (const bool waiting : {false, true}) {
			script::Input in;
			in.eggWaiting = waiting;
			script::ScriptState es;
			PT_CHECK(script::start(es, one(eggf), {0, 0, 0}) && script::step(es, commands, one(eggf), in));
			PT_CHECK(es.contexts.empty() && *script::variable(es, 0x8000) == (waiting ? 1 : 0));
		}
		script::ScriptState bare;
		PT_CHECK(script::start(bare, one(eggf), {0, 0, 0}) && !script::step(bare, commands, one(eggf), {}));
	}
	// 594: the empty box slots, 540 less the filled, in the same frame (tools/harness/script_free_box_slots.py). With
	// no boxes, or more filled slots than there are, it stops the script.
	{
		Builder fb(1);
		fb.entry(0);
		fb.op(freeBoxSlots).u16(0x8000).op(cmd::end);
		const Blob freef = fb.done();
		const auto freeSlots = [&](std::optional<std::uint16_t> filled) -> std::optional<std::uint16_t> {
			script::Input in;
			in.filledBoxSlots = filled;
			script::ScriptState fs;
			if (!script::start(fs, one(freef), {0, 0, 0}) || !script::step(fs, commands, one(freef), in) ||
				!fs.contexts.empty()) {
				return std::nullopt;
			}
			return *script::variable(fs, 0x8000);
		};
		PT_CHECK(freeSlots(0) == 540 && freeSlots(1) == 539 && freeSlots(30) == 510 && freeSlots(540) == 0);
		PT_CHECK(!freeSlots(541) && !freeSlots(std::nullopt));
	}
	// 514 starts (0) or ends (1) a Great Marsh visit and any other byte does nothing; 795 gives the visit's catches,
	// record byte 7; each in the same frame (tools/harness/script_marsh.py).
	{
		const auto marshed = [&](std::uint8_t mode) {
			Builder mb(1);
			mb.entry(0);
			mb.op(visitMarsh).u8(mode).op(marshCatches).u16(0x8000).op(cmd::end);
			const Blob marshf = mb.done();
			script::ScriptState ms;
			ms.marsh = script::Marsh{7, 5, {0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 3}};
			const bool flagWas = mode != 0;
			PT_CHECK(script::setFlag(ms, script::kMarshFlag, flagWas));
			PT_CHECK(script::start(ms, one(marshf), {0, 0, 0}) && script::step(ms, commands, one(marshf), {}));
			PT_CHECK(ms.contexts.empty());
			return std::pair{ms, *script::variable(ms, 0x8000)};
		};
		const auto [started, startCatches] = marshed(0);
		PT_CHECK((started.marsh == script::Marsh{30, 0, {1, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 0}}));
		PT_CHECK(*script::flag(started, script::kMarshFlag) && startCatches == 0);
		const auto [ended, endCatches] = marshed(1);
		PT_CHECK((ended.marsh == script::Marsh{0, 0, {0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 3}}));
		PT_CHECK(!*script::flag(ended, script::kMarshFlag) && endCatches == 3);
		const auto [kept, keptCatches] = marshed(2);
		PT_CHECK((kept.marsh == script::Marsh{7, 5, {0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 3}}));
		PT_CHECK(*script::flag(kept, script::kMarshFlag) && keptCatches == 3);
	}
	// 512 gives the previous zone; 284 the floor of the return zone, 1 for a zone of no lift
	// (tools/harness/script_zones.py).
	{
		const auto ran = [&](std::uint16_t previous, std::uint16_t back) {
			Builder zb(1);
			zb.entry(0);
			zb.op(previousZone).u16(0x8000).op(floorFrom).u16(0x8001).op(cmd::end);
			const Blob zonef = zb.done();
			script::Input in;
			in.previousZone = previous;
			in.returnZone = back;
			script::ScriptState zs;
			PT_CHECK(script::start(zs, one(zonef), {0, 0, 0}) && script::step(zs, commands, one(zonef), in));
			return std::pair{*script::variable(zs, 0x8000), *script::variable(zs, 0x8001)};
		};
		PT_CHECK((ran(412, 139) == std::pair<std::uint16_t, std::uint16_t>{412, 2}));
		PT_CHECK((ran(0x1234, 566) == std::pair<std::uint16_t, std::uint16_t>{0x1234, 5}));
		PT_CHECK(ran(0, 1).second == 1 && ran(0, 11).second == 3 && ran(0, 164).second == 0 && ran(0, 462).second == 0);
	}
	// 114 opens the money box at a tile (values or variables), 116 asks for the amount again and 115 closes it, each
	// going on at once; a box that would leave the screen, or 115 and 116 with none open, stop the script
	// (tools/harness/script_moneybox.py).
	{
		const auto ran = [&](const std::function<void(Builder &)> &body) {
			Builder mb(1);
			mb.entry(0);
			body(mb);
			mb.op(cmd::end);
			const Blob boxf = mb.done();
			script::ScriptState bs;
			const bool ok = script::start(bs, one(boxf), {0, 0, 0}) && script::step(bs, commands, one(boxf)).has_value();
			return ok ? std::optional{bs} : std::nullopt;
		};
		const auto open = ran([&](Builder &b) {
			b.op(setNumber).u16(0x8004).u16(21).op(openMoneyBox).u16(0x8004).u16(3).op(redrawMoneyBox).op(redrawMoneyBox);
		});
		PT_CHECK(open && open->contexts.empty() && (open->moneyBox == script::ScriptState::MoneyBox{21, 3, 2}));
		PT_CHECK(open && script::load(script::save(*open)) == *open);
		const auto closed = ran([&](Builder &b) { b.op(openMoneyBox).u16(20).u16(1).op(closeMoneyBox); });
		PT_CHECK(closed && !closed->moneyBox);
		PT_CHECK(!ran([&](Builder &b) { b.op(openMoneyBox).u16(22).u16(1); }));
		PT_CHECK(!ran([&](Builder &b) { b.op(openMoneyBox).u16(0).u16(1); }));
		PT_CHECK(!ran([&](Builder &b) { b.op(closeMoneyBox); }) && !ran([&](Builder &b) { b.op(redrawMoneyBox); }));
		// 117-119 keep the coins box as the money box, 2 rows high, beside it (tools/harness/script_coinbox.py).
		const auto coins = ran([&](Builder &b) {
			b.op(openMoneyBox).u16(20).u16(1).op(openCoinBox).u16(20).u16(21).op(redrawCoinBox);
		});
		PT_CHECK(coins && (coins->coinBox == script::ScriptState::MoneyBox{20, 21, 1}) && coins->moneyBox);
		PT_CHECK(coins && script::load(script::save(*coins)) == *coins);
		const auto noCoins = ran([&](Builder &b) { b.op(openCoinBox).u16(20).u16(1).op(closeCoinBox); });
		PT_CHECK(noCoins && !noCoins->coinBox);
		PT_CHECK(!ran([&](Builder &b) { b.op(openCoinBox).u16(20).u16(22); }));
		PT_CHECK(!ran([&](Builder &b) { b.op(closeCoinBox); }) && !ran([&](Builder &b) { b.op(redrawCoinBox); }));
	}
	// 401 opens the party screen as 677 does; 403 then gives the member picked, or kNoPartyPick
	// (tools/harness/script_partypick.py).
	for (const std::optional<std::uint8_t> picked : {std::optional<std::uint8_t>{1}, std::optional<std::uint8_t>{}}) {
		Builder pf(1);
		pf.entry(0);
		pf.op(openPlainPick).op(partyPick).u16(0x800C).op(cmd::end);
		const Blob pickf = pf.done();
		script::ScriptState ps;
		PT_CHECK(script::start(ps, one(pickf), {0, 0, 0}) && script::step(ps, commands, one(pickf)) && ps.partyScreen);
		PT_CHECK(script::step(ps, commands, one(pickf)) && ps.contexts.size() == 1);
		PT_CHECK(script::choosePartyMember(ps, picked) && script::step(ps, commands, one(pickf)) && ps.contexts.empty());
		PT_CHECK(script::variable(ps, 0x800C) == picked.value_or(script::kNoPartyPick));
	}
	// 404 and 405: the contest's pick keeps its terms (the rank 0 with the switch set), opens the party screen and gives
	// the slot picked, or kNoPartyPick, and 0 for the summary; 405 without 404's screen closed fails.
	for (const auto &[anyRank, picked] : {std::pair{std::uint16_t{0}, std::optional<std::uint8_t>{2}},
										  std::pair{std::uint16_t{1}, std::optional<std::uint8_t>{}}}) {
		Builder cb(1);
		cb.entry(0);
		cb.op(setNumber).u16(0x8004).u16(3);
		cb.op(openContestPick).u16(1).u16(0x8004).u16(4).u16(anyRank);
		cb.op(contestPick).u16(0x4002).u16(0x800C);
		cb.op(cmd::end);
		const Blob cf = cb.done();
		script::ScriptState cs;
		PT_CHECK(script::start(cs, one(cf), {0, 0, 0}) && script::step(cs, commands, one(cf)) && cs.partyScreen);
		PT_CHECK(cs.contestPick == (script::ContestPick{1, 4, static_cast<std::uint8_t>(anyRank != 0 ? 0 : 3)}));
		PT_CHECK(script::load(script::save(cs)) == cs);
		PT_CHECK(script::step(cs, commands, one(cf)) && !cs.contexts.empty());  // held while the screen is open
		PT_CHECK(script::choosePartyMember(cs, picked) && script::step(cs, commands, one(cf)) && cs.contexts.empty());
		PT_CHECK(script::variable(cs, 0x4002) == picked.value_or(script::kNoPartyPick) &&
				 script::variable(cs, 0x800C) == 0 && !cs.contestPick);
	}
	// A member picked to see its summary: 405's second variable 1, kept in a saved state; refused with no slot, and
	// for 677's screen.
	{
		Builder cb(1);
		cb.entry(0);
		cb.op(openContestPick).u16(0).u16(0).u16(0).u16(1);
		cb.op(contestPick).u16(0x4002).u16(0x800C);
		cb.op(cmd::end);
		const Blob cf = cb.done();
		script::ScriptState cs;
		PT_CHECK(script::start(cs, one(cf), {0, 0, 0}) && script::step(cs, commands, one(cf)));
		PT_CHECK(!script::choosePartyMember(cs, std::nullopt, true) && cs.partyScreen);
		PT_CHECK(script::choosePartyMember(cs, 1, true) && cs.contestPick->summary);
		PT_CHECK(script::load(script::save(cs)) == cs);
		PT_CHECK(script::step(cs, commands, one(cf)) && script::variable(cs, 0x4002) == 1 &&
				 script::variable(cs, 0x800C) == 1);
		Builder pb(1);
		pb.entry(0);
		pb.op(openPartyPick).op(cmd::end);
		const Blob pf = pb.done();
		script::ScriptState ps;
		PT_CHECK(script::start(ps, one(pf), {0, 0, 0}) && script::step(ps, commands, one(pf)));
		PT_CHECK(!script::choosePartyMember(ps, 0, true) && script::choosePartyMember(ps, 0));
	}
	// Who may enter: the harness's cases.
	{
		const script::ContestPick rank1{0, 0, 1}, rank2{0, 2, 2}, any{0, 0, 0};
		const std::array<std::uint16_t, 4> two{33, 110, 0, 0}, gap{33, 0, 110, 0};
		PT_CHECK(script::mayEnter(rank1, {true, two, 1}) && !script::mayEnter(rank1, {true, two, 0}));
		PT_CHECK(script::mayEnter(any, {true, two, 0}) && !script::mayEnter(any, {false, two, 0}));
		PT_CHECK(script::mayEnter(rank2, {true, two, 0x300}) && !script::mayEnter(rank2, {true, two, 0x100}) &&
				 !script::mayEnter(rank2, {true, two, 3}));
		PT_CHECK(!script::mayEnter(any, {true, gap, 0}));
	}
	{
		Builder lone(1);
		lone.entry(0);
		lone.op(contestPick).u16(0x4002).u16(0x800C);
		lone.op(cmd::end);
		const Blob lf = lone.done();
		script::ScriptState ls;
		PT_CHECK(script::start(ls, one(lf), {0, 0, 0}) && !script::step(ls, commands, one(lf)));
	}
	// 550-554, 677 and 403: a trade loaded by number, the wanted species, a party pick, the trade asked for and held
	// until it is made and its demo over, and the record let go.
	{
		const std::array<std::uint16_t, script::kTradeCount> wants{66, 418, 308, 456};
		script::Input in;
		in.tradeWanted = wants;
		Builder tr(1);
		tr.entry(0);
		tr.op(loadTrade).u8(2);
		tr.op(tradeWanted).u16(0x8005);
		tr.op(openPartyPick);
		tr.op(partyPick).u16(0x800C);
		tr.op(makeTrade).u16(0x800C);
		tr.op(endTrade);
		tr.op(tradeWanted).u16(0x8005);
		tr.op(cmd::end);
		const Blob trf = tr.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(trf), {0, 0, 0}) && script::step(e, commands, one(trf), in));
		PT_CHECK(e.trade == 2 && script::variable(e, 0x8005) == 308 && e.partyScreen);
		PT_CHECK(script::load(script::save(e)) == e);
		PT_CHECK(!script::choosePartyMember(e, 6) && script::choosePartyMember(e, 3));
		PT_CHECK(!script::choosePartyMember(e, 3));  // closed
		PT_CHECK(script::step(e, commands, one(trf), in));
		PT_CHECK(script::variable(e, 0x800C) == 3 && e.tradeDemo && e.tradeDemo->trade == 2 && e.tradeDemo->slot == 3);
		PT_CHECK(!e.contexts.empty());
		script::tradeFrame(e);  // not made yet: nothing counts
		PT_CHECK(e.tradeDemo && e.tradeDemo->frames == 0);
		PT_CHECK(!script::tradeMade(e, 74, 308, std::vector<std::uint16_t>(12), {}));
		PT_CHECK(script::tradeMade(e, 74, 308, {0x12C, 0x13D}, {0x131}) && !script::tradeMade(e, 74, 308, {}, {}));
		PT_CHECK(script::load(script::save(e)) == e);
		// 553 ran on step 0 and the trade was made then; 554 runs on step kTradeFrames.
		for (std::uint16_t frame = 1; frame < script::kTradeFrames; ++frame) {
			PT_CHECK(script::step(e, commands, one(trf), in) && e.tradeDemo);
			script::tradeFrame(e);
		}
		PT_CHECK(!e.tradeDemo && e.trade);
		// After 554, 552 has no record to read: the game reads a freed block.
		PT_CHECK(!script::step(e, commands, one(trf), in));
		// Left with no member, 403 gives 0xFF, which 553 refuses as a slot; a trade past the records given is refused,
		// as 553 with none loaded.
		script::ScriptState cancel;
		PT_CHECK(script::start(cancel, one(trf), {0, 0, 0}) && script::step(cancel, commands, one(trf), in));
		PT_CHECK(script::choosePartyMember(cancel, std::nullopt) && !script::step(cancel, commands, one(trf), in));
		PT_CHECK(script::variable(cancel, 0x800C) == script::kNoPartyPick);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(trf), {0, 0, 0}) && !script::step(none, commands, one(trf), {}));
		Builder bare(1);
		bare.entry(0);
		bare.op(makeTrade).u16(0);
		bare.op(cmd::end);
		const Blob baref = bare.done();
		script::ScriptState noTrade;
		PT_CHECK(script::start(noTrade, one(baref), {0, 0, 0}) && !script::step(noTrade, commands, one(baref), in));
	}
}
