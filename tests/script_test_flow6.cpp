// The script runner on scripts built here, part 6 (script_test.cpp runs them; docs/design/script-runner.md).

#include "script_test_parts.h"

void flow6() {
	const auto commands = script::Commands::engine();
	script::Input atCenter;
	atCenter.zone = 420;
	atCenter.hatched = 2;
	atCenter.badges = 0x05;
	// 701 and 792 ask for a wild battle (species and level values, the level's low byte) and wait for it; 236 then
	// reads it (tools/harness/script_wildbattle.py, script_wild_special.py).
	for (const std::uint16_t op : {wildBattle, specialWildBattle}) {
		Builder wb(1);
		wb.entry(0);
		wb.op(setNumber).u16(0x8004).u16(425);
		wb.op(op).u16(0x8004).u16(0x10F);
		wb.op(notLost).u16(0x800C);
		wb.op(cmd::end);
		const Blob wbf = wb.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(wbf), {0, 0, 0}) && script::step(e, commands, one(wbf)));
		PT_CHECK(e.battle && e.battle->wildSpecies == 425 && e.battle->wildLevel == 15 && e.battle->enemy1 == 0);
		PT_CHECK(script::load(script::save(e)) == e);
		PT_CHECK(script::step(e, commands, one(wbf)) && !e.contexts.empty());
		e.battle.reset();
		e.battleResult = script::battleEnd::kRan;
		PT_CHECK(script::step(e, commands, one(wbf)) && script::variable(e, 0x800C) == 1);
	}
	// 441 gives a party member's friendship (the slot a value); a slot past the party is refused.
	{
		Builder fr(1);
		fr.entry(0);
		fr.op(setNumber).u16(0x8000).u16(1);
		fr.op(friendship).u16(0x800C).u16(0x8000);
		fr.op(friendship).u16(0x800D).u16(0);
		fr.op(cmd::end);
		const Blob frf = fr.done();
		script::Input in;
		in.partyFriendship = std::vector<std::uint8_t>{70, 160};
		script::ScriptState e;
		PT_CHECK(script::start(e, one(frf), {0, 0, 0}) && script::step(e, commands, one(frf), in));
		PT_CHECK(script::variable(e, 0x800C) == 160 && script::variable(e, 0x800D) == 70);
		in.partyFriendship = std::vector<std::uint8_t>{70};
		script::ScriptState beyond;
		PT_CHECK(script::start(beyond, one(frf), {0, 0, 0}) && !script::step(beyond, commands, one(frf), in));
		script::ScriptState none;
		PT_CHECK(script::start(none, one(frf), {0, 0, 0}) && !script::step(none, commands, one(frf), {}));
	}
	// 503 cures a member poisoned at 1 HP and gives 1, else 0 (field-movement.md, Poison); a slot past the party is
	// refused. 331 asks the white-out as 235 does.
	{
		Builder cp(1);
		cp.entry(0);
		cp.op(setNumber).u16(0x8000).u16(1);
		cp.op(curePoison).u16(0x800C).u16(0x8000);
		cp.op(curePoison).u16(0x800D).u16(0);
		cp.op(curePoison).u16(0x800A).u16(0x8000);
		cp.op(whiteOutField);
		cp.op(cmd::end);
		const Blob cpf = cp.done();
		script::Input in;
		in.partyPoisonEnds = std::vector<std::uint8_t>{0, 1};
		script::ScriptState e;
		PT_CHECK(script::start(e, one(cpf), {0, 0, 0}) && script::step(e, commands, one(cpf), in));
		PT_CHECK(script::variable(e, 0x800C) == 1 && script::variable(e, 0x800D) == 0);
		PT_CHECK(script::variable(e, 0x800A) == 0 && e.cures == 0b10 && e.whiteOut);  // asked once
		PT_CHECK(script::load(script::save(e)) == e);
		in.partyPoisonEnds = std::vector<std::uint8_t>{1};
		script::ScriptState beyond;
		PT_CHECK(script::start(beyond, one(cpf), {0, 0, 0}) && !script::step(beyond, commands, one(cpf), in));
	}
	// 641 gives a party member's condition, the slot and the condition values; a slot past the party or a condition
	// past the five is refused (tools/harness/script_condition.py).
	{
		const auto conditionOf = [&](std::uint16_t slot, std::uint16_t which,
									 std::optional<std::vector<std::array<std::uint8_t, script::kConditions>>> party)
			-> std::optional<std::uint16_t> {
			Builder cb(1);
			cb.entry(0);
			cb.op(setNumber).u16(0x8000).u16(slot);
			cb.op(condition).u16(0x8000).u16(which).u16(0x800C).op(cmd::end);
			const Blob conditionf = cb.done();
			script::Input in;
			in.partyConditions = std::move(party);
			script::ScriptState cs;
			if (!script::start(cs, one(conditionf), {0, 0, 0}) || !script::step(cs, commands, one(conditionf), in)) {
				return std::nullopt;
			}
			return *script::variable(cs, 0x800C);
		};
		const std::vector<std::array<std::uint8_t, script::kConditions>> two{{1, 2, 3, 4, 5}, {10, 20, 30, 40, 255}};
		PT_CHECK(conditionOf(0, 0, two) == 1 && conditionOf(0, 4, two) == 5 && conditionOf(1, 2, two) == 30);
		PT_CHECK(conditionOf(1, 4, two) == 255);
		PT_CHECK(!conditionOf(2, 0, two) && !conditionOf(0, 5, two) && !conditionOf(0, 0, std::nullopt));
	}
	// 133 answers whether section 12's store has a free byte, its two values unused; 586 gives the count's low 16
	// of its low 20 bits. Both fail with no save.
	{
		Builder sr(1);
		sr.entry(0);
		sr.op(storeRoom).u16(0x8001).u16(7).u16(0x800C);
		sr.op(section12Count).u16(0x800D);
		sr.op(cmd::end);
		const Blob srf = sr.done();
		for (const auto &[room, count, low] :
			 {std::tuple{true, 0u, 0}, {false, 0xFFF00123u, 0x123}, {true, 0x10123u, 0x123}}) {
			script::Input in;
			in.storeFree = room ? 1 : 0;
			in.section12Count = count;
			script::ScriptState e;
			PT_CHECK(script::start(e, one(srf), {0, 0, 0}) && script::step(e, commands, one(srf), in));
			PT_CHECK(script::variable(e, 0x800C) == room && script::variable(e, 0x800D) == low);
		}
		script::Input roomOnly;
		roomOnly.storeFree = 1;
		script::ScriptState noCount;
		PT_CHECK(script::start(noCount, one(srf), {0, 0, 0}) && !script::step(noCount, commands, one(srf), roomOnly));
		script::ScriptState none;
		PT_CHECK(script::start(none, one(srf), {0, 0, 0}) && !script::step(none, commands, one(srf), {}));
	}
	// 714 counts the Eterna Gym's turns in 0x404B and waits for the field to show each; at 4 it waits one pass and
	// changes nothing. 713 changes nothing the engine keeps.
	{
		Builder gy(1);
		gy.entry(0);
		gy.op(resetGym);
		gy.op(turnGym);
		gy.op(setNumber).u16(0x8000).u16(1);
		gy.op(cmd::end);
		const Blob gyf = gy.done();
		for (const std::uint16_t count : {std::uint16_t{0}, std::uint16_t{3}}) {
			script::ScriptState e;
			PT_CHECK(script::setVariable(e, script::kGymTurnVariable, count).has_value());
			PT_CHECK(script::start(e, one(gyf), {0, 0, 0}) && script::step(e, commands, one(gyf), {}));
			PT_CHECK(e.gymTurn == count + 1 && script::variable(e, script::kGymTurnVariable) == count + 1);
			PT_CHECK(script::load(script::save(e)) == e);
			PT_CHECK(script::step(e, commands, one(gyf), {}) && script::variable(e, 0x8000) == 0);
			e.gymTurn.reset();
			PT_CHECK(script::step(e, commands, one(gyf), {}) && script::variable(e, 0x8000) == 1 && e.contexts.empty());
		}
		script::ScriptState last;
		PT_CHECK(script::setVariable(last, script::kGymTurnVariable, script::kGymTurns).has_value());
		PT_CHECK(script::start(last, one(gyf), {0, 0, 0}) && script::step(last, commands, one(gyf), {}));
		PT_CHECK(!last.gymTurn && script::variable(last, script::kGymTurnVariable) == script::kGymTurns);
		PT_CHECK(script::variable(last, 0x8000) == 0);
		PT_CHECK(script::step(last, commands, one(gyf), {}) && script::variable(last, 0x8000) == 0);
		PT_CHECK(script::step(last, commands, one(gyf), {}) && script::variable(last, 0x8000) == 1);
	}
	// 839 buffers a floor's name, the basement entry 121 for floor 0 and 116-120 for 1-5, and a floor past 5 fails;
	// 835 an entry of bank 387 (tools/harness/script_buffer_floor.py).
	{
		const auto buffered = [&](std::uint8_t floor) {
			Builder fb(1);
			fb.entry(0);
			fb.op(bufferFloor).u8(1).u8(floor).op(bufferAccessoryWithArticle).u8(2).u16(7).op(cmd::end);
			const Blob ff = fb.done();
			script::ScriptState fs;
			const bool ok = script::start(fs, one(ff), {0, 0, 0}) && script::step(fs, commands, one(ff), {});
			return ok ? std::optional{fs} : std::nullopt;
		};
		const auto basement = buffered(0), top = buffered(5);
		PT_CHECK(basement && basement->buffers[1] == script::Text::FloorName && basement->bufferValues[1] == 121);
		PT_CHECK(top && top->bufferValues[1] == 120 && top->buffers[2] == script::Text::AccessoryWithArticle);
		PT_CHECK(top && top->bufferValues[2] == 7 && script::load(script::save(*top)) == *top && !buffered(6));
	}
	// 208 buffers a member's species name and 215 an entry of bank 457 (each a value); 448 answers whether a member
	// that is not an egg (species 0 here) is of the species.
	{
		Builder pn(1);
		pn.entry(0);
		pn.op(setNumber).u16(0x8000).u16(1);
		pn.op(bufferMemberSpecies).u8(3).u16(0x8000);
		pn.op(bufferAppName).u8(2).u16(5);
		pn.op(partyHasSpecies).u16(0x800C).u16(390);
		pn.op(partyHasSpecies).u16(0x800D).u16(0);
		pn.op(cmd::end);
		const Blob pnf = pn.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387, 390, 0};
		script::ScriptState e;
		PT_CHECK(script::start(e, one(pnf), {0, 0, 0}) && script::step(e, commands, one(pnf), in));
		PT_CHECK(e.buffers[3] == script::Text::SpeciesName && e.bufferValues[3] == 390);
		PT_CHECK(e.buffers[2] == script::Text::AppName && e.bufferValues[2] == 5);
		PT_CHECK(script::variable(e, 0x800C) == 1 && script::variable(e, 0x800D) == 0 && e.contexts.empty());
		PT_CHECK(script::load(script::save(e)) == e);
		in.partySpecies = std::vector<std::uint16_t>{387};
		script::ScriptState beyond;
		PT_CHECK(script::start(beyond, one(pnf), {0, 0, 0}) && !script::step(beyond, commands, one(pnf), in));
		script::ScriptState none;
		PT_CHECK(script::start(none, one(pnf), {0, 0, 0}) && !script::step(none, commands, one(pnf), {}));
	}
	// 610 answers whether a member is of the species (a value) and goes on a frame later; 811 whether a member of
	// species 486 that is not an egg has its event bit, at once (tools/harness/script_has_species.py and
	// script_event_member.py).
	{
		const auto has = [&](std::uint16_t species, std::optional<std::vector<std::uint16_t>> party) {
			Builder hb(1);
			hb.entry(0);
			hb.op(hasSpecies).u16(species).u16(0x800C).op(cmd::end);
			const Blob hf = hb.done();
			script::Input in;
			in.partySpecies = party;
			script::ScriptState hs;
			PT_CHECK(script::setVariable(hs, 0x8004, 390));
			int frames = 0;
			bool ran = script::start(hs, one(hf), {0, 0, 0}) && script::step(hs, commands, one(hf), in).has_value();
			while (ran && !hs.contexts.empty() && frames < 10) {
				PT_CHECK(script::load(script::save(hs)) == hs);
				ran = script::step(hs, commands, one(hf), in).has_value();
				++frames;
			}
			return ran ? std::pair{*script::variable(hs, 0x800C), frames} : std::pair{std::uint16_t{0xFFFF}, -1};
		};
		const std::vector<std::uint16_t> two{387, 390};
		PT_CHECK((has(390, two) == std::pair{std::uint16_t{1}, 1}));
		PT_CHECK((has(387, two) == std::pair{std::uint16_t{1}, 1}));
		PT_CHECK((has(25, two) == std::pair{std::uint16_t{0}, 1}));
		PT_CHECK((has(0x8004, two) == std::pair{std::uint16_t{1}, 1}));
		PT_CHECK((has(390, std::vector<std::uint16_t>{}) == std::pair{std::uint16_t{0}, 1}));
		PT_CHECK(has(390, std::nullopt).second == -1);
		const auto event = [&](std::vector<std::uint16_t> party, std::optional<std::uint8_t> slots) {
			Builder eb(1);
			eb.entry(0);
			eb.op(hasEventMember).u16(0x800C).op(cmd::end);
			const Blob ef = eb.done();
			script::Input in;
			in.partySpecies = party;
			in.partyEventSlots = slots;
			script::ScriptState es;
			const bool ran = script::start(es, one(ef), {0, 0, 0}) && script::step(es, commands, one(ef), in);
			return ran && es.contexts.empty() ? std::optional{*script::variable(es, 0x800C)} : std::nullopt;
		};
		PT_CHECK(event({387, 486}, 0) == 0);
		PT_CHECK(event({387, 486}, 0b10) == 1);
		PT_CHECK(event({486, 387}, 0b01) == 1);
		PT_CHECK(event({387, 0}, 0b10) == 0);  // an egg
		PT_CHECK(event({387, 485}, 0b10) == 0);
		PT_CHECK(event({387, 485}, 0b01) == 0);
		PT_CHECK(!event({486}, std::nullopt));
		// 559 gives the party's ribbon count, at once.
		{
			Builder rb(1);
			rb.entry(0);
			rb.op(ribbonCount).u16(0x800C).op(cmd::end);
			const Blob rf = rb.done();
			script::Input in;
			in.ribbonCount = 4;
			script::ScriptState rs;
			PT_CHECK(script::start(rs, one(rf), {0, 0, 0}) && script::step(rs, commands, one(rf), in));
			PT_CHECK(rs.contexts.empty() && script::variable(rs, 0x800C) == 4);
			script::ScriptState none;
			PT_CHECK(script::start(none, one(rf), {0, 0, 0}) && !script::step(none, commands, one(rf), {}));
		}
		// 796: the first slot of the species with the bit, not an egg, else 0xFF, at once.
		const auto find = [&](std::uint16_t species, std::vector<std::uint16_t> party,
							  std::optional<std::uint8_t> slots) {
			Builder fb(1);
			fb.entry(0);
			fb.op(findEventMember).u16(0x800C).u16(species).op(cmd::end);
			const Blob ff = fb.done();
			script::Input in;
			in.partySpecies = party;
			in.partyEventSlots = slots;
			script::ScriptState fs;
			const bool ran = script::start(fs, one(ff), {0, 0, 0}) && script::step(fs, commands, one(ff), in);
			return ran && fs.contexts.empty() ? std::optional{*script::variable(fs, 0x800C)} : std::nullopt;
		};
		PT_CHECK(find(486, {387, 486}, 0b10) == 1);
		PT_CHECK(find(486, {486, 486}, 0b11) == 0);
		PT_CHECK(find(486, {486, 486}, 0b10) == 1);
		PT_CHECK(find(486, {387, 486}, 0) == 0xFF);
		PT_CHECK(find(486, {387, 0}, 0b10) == 0xFF);  // an egg
		PT_CHECK(find(387, {387, 486}, 0b01) == 0);
		PT_CHECK(find(485, {387, 486}, 0b01) == 0xFF);
		PT_CHECK(!find(486, {486}, std::nullopt));
		// 695: 1 when a member's data is marked bad (tools/harness/script_bad_egg.py).
		const auto bad = [&](std::optional<std::uint8_t> slots) {
			Builder bb(1);
			bb.entry(0);
			bb.op(hasBadEgg).u16(0x800C).op(cmd::end);
			const Blob bf = bb.done();
			script::Input in;
			in.partyBadSlots = slots;
			script::ScriptState bs;
			const bool ran = script::start(bs, one(bf), {0, 0, 0}) && script::step(bs, commands, one(bf), in);
			return ran && bs.contexts.empty() ? std::optional{*script::variable(bs, 0x800C)} : std::nullopt;
		};
		PT_CHECK(bad(0) == 0 && bad(0b10) == 1 && bad(0b1) == 1 && !bad(std::nullopt));
	}
	// 726 asks for the extra save data while it is not made and waits until it is; made, it does nothing
	// (tools/harness/script_save_bit.py).
	{
		Builder xb(1);
		xb.entry(0);
		xb.op(makeExtraSave).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob xf = xb.done();
		script::Input made;
		made.extraSaveMade = true;
		script::ScriptState done;
		PT_CHECK(script::start(done, one(xf), {0, 0, 0}) && script::step(done, commands, one(xf), made));
		PT_CHECK(done.contexts.empty() && !done.extraSaveAsked && script::variable(done, 0x4000) == 1);
		script::Input fresh;
		fresh.extraSaveMade = false;
		script::ScriptState xs;
		PT_CHECK(script::start(xs, one(xf), {0, 0, 0}) && script::step(xs, commands, one(xf), fresh));
		PT_CHECK(xs.extraSaveAsked && xs.contexts.size() == 1 && script::load(script::save(xs)) == xs);
		PT_CHECK(script::step(xs, commands, one(xf), fresh) && xs.contexts.size() == 1);
		xs.extraSaveAsked = false;
		PT_CHECK(script::step(xs, commands, one(xf), made) && xs.contexts.empty());
		PT_CHECK(script::variable(xs, 0x4000) == 1);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(xf), {0, 0, 0}) && !script::step(none, commands, one(xf), {}));
	}
	// 583 gives the first party slot that is not an egg (species 0 here), or 0 with none.
	{
		Builder fe(1);
		fe.entry(0);
		fe.op(firstNotEgg).u16(0x8000);
		fe.op(cmd::end);
		const Blob fef = fe.done();
		for (const auto &[party, slot] : {std::pair{std::vector<std::uint16_t>{0, 0, 25}, 2}, {{387}, 0}, {{0}, 0}, {{}, 0}}) {
			script::Input in;
			in.partySpecies = party;
			script::ScriptState e;
			PT_CHECK(script::start(e, one(fef), {0, 0, 0}) && script::step(e, commands, one(fef), in));
			PT_CHECK(script::variable(e, 0x8000) == slot);
		}
		script::ScriptState none;
		PT_CHECK(script::start(none, one(fef), {0, 0, 0}) && !script::step(none, commands, one(fef), {}));
	}
	// 409 gives 0 when the slot in a variable is the player's own Pokémon, else 1 (tools/harness/script_owner.py).
	{
		Builder ow(1);
		ow.entry(0);
		ow.op(setNumber).u16(0x8005).u16(1);
		ow.op(notPlayersMember).u16(0x8005).u16(0x800C);
		ow.op(setNumber).u16(0x8005).u16(2);
		ow.op(notPlayersMember).u16(0x8005).u16(0x800D);
		ow.op(cmd::end);
		const Blob npf = ow.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387, 390, 25};
		in.playersSlots = 0b101;
		script::ScriptState e;
		PT_CHECK(script::start(e, one(npf), {0, 0, 0}) && script::step(e, commands, one(npf), in));
		PT_CHECK(script::variable(e, 0x800C) == 1 && script::variable(e, 0x800D) == 0 && e.contexts.empty());
		in.partySpecies = std::vector<std::uint16_t>{387, 390};
		script::ScriptState beyond;
		PT_CHECK(script::start(beyond, one(npf), {0, 0, 0}) && !script::step(beyond, commands, one(npf), in));
		script::ScriptState none;
		PT_CHECK(script::start(none, one(npf), {0, 0, 0}) && !script::step(none, commands, one(npf), {}));
	}
	// 108 asks the field to keep a person (a value) across a walk into another zone, or let them go.
	{
		Builder kp(1);
		kp.entry(0);
		kp.op(setNumber).u16(0x8004).u16(3);
		kp.op(keepPerson).u16(0x8004).u8(1);
		kp.op(keepPerson).u16(2).u8(0);
		kp.op(cmd::end);
		const Blob kpf = kp.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(kpf), {0, 0, 0}) && script::step(e, commands, one(kpf)));
		PT_CHECK((e.keeps == std::vector<script::KeepSet>{{3, true}, {2, false}}));
		PT_CHECK(script::load(script::save(e)) == e);
	}
	// 609 names an accessory (a value) in a buffer (a byte); 200 0 drops 80's music and asks to get off the bike; 200 1
	// plays the bike's music and asks to get on (tools/harness/field_bike.py).
	{
		Builder ac(1);
		ac.entry(0);
		ac.op(setNumber).u16(0x8004).u16(95);
		ac.op(bufferAccessory).u8(1).u16(0x8004);
		ac.op(bike).u8(0);
		ac.op(cmd::end);
		script::ScriptState e;
		e.music = 1098;  // as 80 sets it
		PT_CHECK(runAll(e, ac.done()));
		PT_CHECK(e.buffers[1] == script::Text::AccessoryName && e.bufferValues[1] == 95 && !e.music && e.bikeAsked == false);
		PT_CHECK(script::load(script::save(e)) == e);
		Builder on(1);
		on.entry(0);
		on.op(bike).u8(1);
		on.op(cmd::end);
		script::ScriptState riding;
		PT_CHECK(runAll(riding, on.done()) && riding.music == 0x480 && riding.bikeAsked == true);
		PT_CHECK(script::load(script::save(riding)) == riding);
	}
	// 627 names a backdrop (a value) in a buffer (a byte) and goes on at the next frame
	// (tools/harness/script_backdrop_name.py).
	{
		Builder bk(1);
		bk.entry(0);
		bk.op(setNumber).u16(0x8004).u16(2).op(bufferBackdrop).u8(0).u16(0x8004).op(setNumber).u16(0x4000).u16(1);
		bk.op(cmd::end);
		const Blob bkf = bk.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(bkf), {0, 0, 0}) && script::step(e, commands, one(bkf), {}));
		PT_CHECK(e.buffers[0] == script::Text::BackdropName && e.bufferValues[0] == 2 && e.contexts.size() == 1);
		PT_CHECK(script::variable(e, 0x4000) == 0 && script::textBank(script::Text::BackdropName) == 388);
		PT_CHECK(script::step(e, commands, one(bkf), {}) && e.contexts.empty() && script::variable(e, 0x4000) == 1);
	}
	// 348 gives a badge (a value) for the field to add; 347 counts it as held at once. Badge 8 is refused.
	{
		Builder gb(1);
		gb.entry(0);
		gb.op(setNumber).u16(0x8005).u16(1);
		gb.op(giveBadge).u16(0x8005);
		gb.op(hasBadge).u16(1).u16(0x8004);
		gb.op(cmd::end);
		const Blob gbf = gb.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(gbf), {0, 0, 0}) && script::step(e, commands, one(gbf), atCenter));
		PT_CHECK(e.badgesGiven == 0x02 && script::variable(e, 0x8004) == 1);
		PT_CHECK(script::load(script::save(e)) == e);
		Builder g8(1);
		g8.entry(0);
		g8.op(giveBadge).u16(8);
		g8.op(cmd::end);
		script::ScriptState none;
		PT_CHECK(!runAll(none, g8.done()) && none.badgesGiven == 0);
	}
	// 332 asks for the respawn id (a value or a variable) for the field to take.
	{
		Builder rb(1);
		rb.entry(0);
		rb.op(setNumber).u16(0x8004).u16(5);
		rb.op(setRespawn).u16(0x8004);
		rb.op(cmd::end);
		script::ScriptState e;
		PT_CHECK(runAll(e, rb.done()) && e.respawnGiven == 5);
		PT_CHECK(script::load(script::save(e)) == e);
	}

	// 105 writes the player's tile x and z; with no field it fails.
	Builder pt(1);
	pt.entry(0);
	pt.op(playerTile).u16(0x8004).u16(0x4080);
	pt.op(cmd::end);
	const Blob ptf = pt.done();
	script::ScriptState at;
	script::Input onField;
	onField.playerAt = std::array<std::uint16_t, 2>{300, 7};
	PT_CHECK(script::start(at, one(ptf), {0, 0, 0}) && script::step(at, commands, one(ptf), onField));
	PT_CHECK(at.contexts.empty() && script::variable(at, 0x8004) == 300 && script::variable(at, 0x4080) == 7);
	script::ScriptState noField;
	PT_CHECK(!runAll(noField, ptf));

	// 53 closes the window and keeps the message, whose picture stays; 52 drops both.
	Builder dw(1);
	dw.entry(0);
	dw.op(showMessage).u8(5);
	dw.op(dropWindow);
	dw.op(cmd::end);
	const Blob dwf = dw.done();
	script::ScriptState dropped;
	script::Input textOut;
	textOut.messageOut = true;
	PT_CHECK(script::start(dropped, one(dwf), {0, 0, 0}) && script::step(dropped, commands, one(dwf), textOut) &&
			 script::step(dropped, commands, one(dwf), textOut));
	PT_CHECK(dropped.contexts.empty() && !dropped.windowOpen && (dropped.message == script::Message{0, 5}));

	// 523 asks the field to settle the person talked to, and goes on.
	Builder st(1);
	st.entry(0);
	st.op(settleTalker);
	st.op(setNumber).u16(0x8004).u16(1);
	st.op(cmd::end);
	script::ScriptState settled;
	PT_CHECK(runAll(settled, st.done()) && settled.settleTalker && script::variable(settled, 0x8004) == 1);

	// Subtraction wraps at 16 bits.
	Builder w(1);
	w.entry(0);
	w.op(subtract).u16(0x4000).u16(1);
	w.op(cmd::end);
	const Blob wf = w.done();
	script::ScriptState t;
	PT_CHECK(runAll(t, wf));
	PT_CHECK(script::variable(t, 0x4000) == 0xFFFF);
}
