// The party, messages, buffers and links on scripts built here, part 6 (script_test.cpp runs them;
// docs/design/script-runner.md).

#include "script_test_parts.h"

void bag6() {
	const auto commands = script::Commands::engine();
	// 153 asks whether a member knows a move, not as an egg; 562 and 581 fill buffers; 611 asks every Deoxys's form and
	// goes on in the next frame (tools/harness/script_party_misc.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(memberKnowsMove).u16(0x8004).u16(33).u16(0).op(memberKnowsMove).u16(0x8005).u16(1).u16(0);
		f.op(memberKnowsMove).u16(0x8006).u16(33).u16(1).op(bufferRibbonName).u8(1).u16(24);
		f.op(bufferPhraseWord).u16(2).u16(500).op(setDeoxysForm).u16(3).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387, 0};
		in.partyMoves = std::vector<std::array<std::uint16_t, 4>>{{33, 110, 0, 0}, {33, 0, 0, 0}};
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8004) == 1 && script::variable(s, 0x8005) == 0 && script::variable(s, 0x8006) == 0);
		PT_CHECK(s.buffers[1] == script::Text::RibbonName && s.bufferValues[1] == 24 && script::textBank(script::Text::RibbonName) == 535);
		PT_CHECK(s.buffers[2] == script::Text::PhraseWord && s.bufferValues[2] == 500);
		PT_CHECK(s.deoxysForm == 3 && !s.contexts.empty());
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty());
		// A slot past the party, a fifth form and a word past the banks are refused.
		for (const auto &bad : {std::array<std::uint16_t, 3>{153, 2, 0}, {611, 4, 0}, {581, 0, 2000}}) {
			Builder b(1);
			b.entry(0);
			if (bad[0] == 153) {
				b.op(memberKnowsMove).u16(0x8004).u16(33).u16(bad[1]);
			} else if (bad[0] == 611) {
				b.op(setDeoxysForm).u16(bad[1]);
			} else {
				b.op(bufferPhraseWord).u16(bad[1]).u16(bad[2]);
			}
			b.op(cmd::end);
			const Blob badFile = b.done();
			script::ScriptState t;
			PT_CHECK(script::start(t, one(badFile), {0, 0, 0}) && !script::step(t, commands, one(badFile), in));
		}
	}
	// 212 and 218 fill buffers, 218 passing over its last two operands; 310 goes on and 309 waits 3 frames
	// (tools/harness/script_link_buffers.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(bufferMoveName).u8(1).u16(467).op(bufferSpeciesWith).u8(2).u16(387).u16(0x1234).u8(7);
		f.op(linkClear).op(linkSync).u16(3).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK(s.buffers[1] == script::Text::MoveName && s.bufferValues[1] == 467 &&
				 script::textBank(script::Text::MoveName) == 647);
		PT_CHECK(s.buffers[2] == script::Text::SpeciesName && s.bufferValues[2] == 387);
		int frames = 1;
		while (!s.contexts.empty() && frames < 10) {
			PT_CHECK(script::step(s, commands, one(file)).has_value());
			++frames;
		}
		PT_CHECK(frames == 1 + script::kLinkSyncFrames);
	}
	// 442 asks a gain for a party slot, none for 0; a slot past the party and a gain past 255 are refused.
	{
		Builder f(1);
		f.entry(0);
		f.op(addFriendship).u16(3).u16(1).op(addFriendship).u16(0).u16(0).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387, 390};
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK((s.friendshipGains == std::vector<script::FriendshipGain>{{1, 3}}));
		for (const auto &bad : {std::array<std::uint16_t, 2>{3, 2}, {256, 0}}) {
			Builder b(1);
			b.entry(0);
			b.op(addFriendship).u16(bad[0]).u16(bad[1]).op(cmd::end);
			const Blob badFile = b.done();
			script::ScriptState t;
			PT_CHECK(script::start(t, one(badFile), {0, 0, 0}) && !script::step(t, commands, one(badFile), in));
		}
	}
	// 155 (tools/harness/script_rematch.py): row 0x15, 0x273, 0x274, none, 0x275; 0 unless the talker's movement is
	// 0x31; the first level not beaten, stepped back past an unset gate; 0 for a trainer with no row.
	{
		const std::vector<script::RematchRow> rows{{0x15, 0x273, 0x274, 0xFFFF, 0x275, 0}, {0x2D, 0xFFFF, 0x276, 0x277, 0xFFFF, 0x278}};
		const auto rematch = [&](std::uint16_t trainer, std::uint16_t movement, std::vector<std::uint16_t> flags) {
			Builder f(1);
			f.entry(0);
			f.op(rematchTrainer).u16(trainer).u16(0x800C).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			for (const std::uint16_t id : flags) {
				PT_CHECK(script::setFlag(s, id, true).has_value());
			}
			script::Input in;
			in.talkerMovement = movement;
			in.rematchRows = rows;
			const bool ran = script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in);
			const auto got = script::variable(s, 0x800C);
			return ran && got ? std::optional<std::uint16_t>(*got) : std::nullopt;
		};
		const std::uint16_t beaten = 0x550, gate1 = 0x97F, gate2 = 0x980, gate3 = 0x981, gate4 = 0x982;
		PT_CHECK(rematch(0x15, 0, {}) == 0 && rematch(0x15, 0x31, {}) == 0x15 && rematch(0x15, 0x31, {gate1}) == 0x273);
		PT_CHECK(rematch(0x15, 0x31, {beaten + 0x273, gate1, gate2}) == 0x274);
		PT_CHECK(rematch(0x15, 0x31, {beaten + 0x273, gate1}) == 0x273);
		PT_CHECK(rematch(0x15, 0x31, {beaten + 0x273, beaten + 0x274, gate1, gate2, gate3, gate4}) == 0x275);
		PT_CHECK(rematch(0x15, 0x31, {beaten + 0x273, beaten + 0x274, gate1, gate2, gate3}) == 0x274);
		PT_CHECK(rematch(0x2D, 0x31, {gate1}) == 0x2D && rematch(5, 0x31, {}) == 0);
		// With no one talked to, 155 fails.
		Builder f(1);
		f.entry(0);
		f.op(rematchTrainer).u16(0x15).u16(0x800C).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && !script::step(s, commands, one(file)));
	}
	// 46 shows a message as 45 does, unhurried (tools/harness/script_message_unhurried.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(showMessageUnhurried).u16(0x103).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK(s.message && s.message->index == 3 && s.message->unhurried && !s.message->atOnce);
		const auto loaded = script::load(script::save(s));
		PT_CHECK(loaded && loaded->message == s.message);
	}
	// 733 finds the first member of a species, not an egg; 533 clears 0x403A; 699 waits as 309
	// (tools/harness/script_small_a02.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(memberOfSpecies).u16(0x8004).u16(387).op(memberOfSpecies).u16(0x8005).u16(390);
		f.op(memberOfSpecies).u16(0x8006).u16(1).op(clearVariable403A).op(linkStep).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x403A, 0x1234).has_value());
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{0, 390, 387};  // slot 0 an egg
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8004) == 2 && script::variable(s, 0x8005) == 1 && script::variable(s, 0x8006) == 0xFF);
		PT_CHECK(script::variable(s, 0x403A) == 0);
		int frames = 1;
		while (!s.contexts.empty() && frames < 10) {
			PT_CHECK(script::step(s, commands, one(file), in).has_value());
			++frames;
		}
		PT_CHECK(frames == 1 + script::kLinkSyncFrames);
	}
	// 715 counts a species, or for 0 asks whether two members share one; 489 asks for 482 rated species; 613 and 614 set
	// and clear flag 0x97C; 519 gives 0 and waits a frame (tools/harness/script_small_a03.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(speciesCount).u16(0x8004).u16(403).op(speciesCount).u16(0x8005).u16(0).op(dexAllCaught).u16(0x8006);
		f.op(setFlag97C).op(linkPlayers).u16(0x8007).op(clearFlag97C).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8007, 9).has_value());
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{403, 0, 403, 387};
		in.ratedCaught = 482;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8004) == 2 && script::variable(s, 0x8005) == 1 && script::variable(s, 0x8006) == 1);
		PT_CHECK(script::flag(s, 0x97C) == true && script::variable(s, 0x8007) == 0 && !s.contexts.empty());
		PT_CHECK(script::step(s, commands, one(file), in) && script::flag(s, 0x97C) == false && s.contexts.empty());
		in.partySpecies = std::vector<std::uint16_t>{403, 0, 387};
		in.ratedCaught = 481;
		script::ScriptState t;
		PT_CHECK(script::start(t, one(file), {0, 0, 0}) && script::step(t, commands, one(file), in));
		PT_CHECK(script::variable(t, 0x8005) == 0 && script::variable(t, 0x8006) == 0);
	}
	// 497 sums the fossils' counts, 501 finds the n-th fossil by the running sum, 629 compares 0x4040 with 10, 765 fills
	// a buffer from bank 624 (tools/harness/script_small_a04.py); 534 reads 0x403A and 766 an item's count
	// (script_small_a05.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(fossilCount).u16(0x8004).op(nthFossil).u16(0x8005).u16(0x8006).u16(4).op(nthFossil).u16(0x8007).u16(0x8008).u16(6);
		f.op(variable4040AtTen).u16(0x8009).op(bufferBank624).u8(1).u16(17).op(readVariable403A).u16(0x800A);
		f.op(itemCount).u16(103).u16(0x800B).op(itemCount).u16(99).u16(0x800C).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x4040, 10) && script::setVariable(s, 0x403A, 7));
		script::Input in;
		in.itemCount = [](std::uint16_t item, std::span<const script::ItemChange>) -> rom::Result<std::optional<std::uint16_t>> {
			return item == 103 ? std::optional<std::uint16_t>(3) : item == 105 ? std::optional<std::uint16_t>(2) : std::nullopt;
		};
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8004) == 5 && script::variable(s, 0x8005) == 105 && script::variable(s, 0x8006) == 6);
		PT_CHECK(script::variable(s, 0x8007) == 0 && script::variable(s, 0x8008) == 0 && script::variable(s, 0x8009) == 1);
		PT_CHECK(script::variable(s, 0x800A) == 7 && script::variable(s, 0x800B) == 3 && script::variable(s, 0x800C) == 0);
		PT_CHECK(s.buffers[1] == script::Text::Bank624Entry && s.bufferValues[1] == 17 && script::textBank(script::Text::Bank624Entry) == 624);
		Builder b(1);
		b.entry(0);
		b.op(bufferBank624).u8(1).u16(18).op(cmd::end);
		const Blob badFile = b.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(badFile), {0, 0, 0}) && !script::step(t, commands, one(badFile), in));
	}
	// 500 gives a fossil's species, 0 for another item; 532 reads 0x403E (tools/harness/script_fossils.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(revivedSpecies).u16(0x8004).u16(105).op(revivedSpecies).u16(0x8005).u16(99).op(revivedSpecies).u16(0x8006).u16(1);
		f.op(readVariable403E).u16(0x8007).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8006, 25) && script::setVariable(s, 0x403E, 133));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK(script::variable(s, 0x8004) == 408 && script::variable(s, 0x8005) == 345 && script::variable(s, 0x8006) == 0);
		PT_CHECK(script::variable(s, 0x8007) == 133);
	}
	// 623 clears 0x403E; 219 names the species in 0x4030 as it stands; 755 names a trainer from bank 618
	// (tools/harness/script_small_a06.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(clearVariable403E).op(bufferPlayerStarter).u8(1).op(bufferTrainerName).u8(2).u16(927).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x403E, 5) && script::setVariable(s, 0x4030, 0x130));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK(script::variable(s, 0x403E) == 0 && s.buffers[1] == script::Text::SpeciesName && s.bufferValues[1] == 0x130);
		PT_CHECK(s.buffers[2] == script::Text::TrainerName && s.bufferValues[2] == 927 && script::textBank(script::Text::TrainerName) == 618);
		Builder b(1);
		b.entry(0);
		b.op(bufferTrainerName).u8(1).u16(928).op(cmd::end);
		const Blob badFile = b.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(badFile), {0, 0, 0}) && !script::step(t, commands, one(badFile)));
	}
	// The berry tree commands (tools/harness/script_berry_patch.py, script_plant_berry.py): 381-385 read the tree as this
	// script's changes leave it, 386 lays a mulch, 387 plants and counts record 4, 389 picks into the bag, adds score
	// event 0 and clears the tree; 378 asks the bag about a pocket; 376 opens the bag and 377 gives what it picked.
	{
		std::vector<std::uint32_t> caps(script::kRecordCount, script::kWideCap);
		const std::vector<std::uint16_t> points{1, 5};
		script::Input in;
		in.recordCaps = caps;
		in.scorePoints = points;
		in.berryTree = script::BerryTree{3, 4, 2, 60, 7};
		in.pocketHolds = [](std::uint8_t pocket, std::span<const script::ItemChange>) -> rom::Result<bool> { return pocket == 4; };
		Builder f(1);
		f.entry(0);
		f.op(patchStage).u16(0x8000).op(patchBerry).u16(0x8001).op(patchMulch).u16(0x8002).op(patchMoisture).u16(0x8003);
		f.op(patchReady).u16(0x8004).op(pocketHolds).u16(4).u16(0x8005).op(pocketHolds).u16(0).u16(0x8006);
		f.op(pickBerries).op(patchStage).u16(0x8007).op(layMulch).u16(97).op(patchMulch).u16(0x8008);
		f.op(plantBerry).u16(152).op(patchBerry).u16(0x8009).op(patchMoisture).u16(0x800A).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 4 && script::variable(s, 0x8001) == 151 && script::variable(s, 0x8002) == 96);
		PT_CHECK(script::variable(s, 0x8003) == 2 && script::variable(s, 0x8004) == 7 && script::variable(s, 0x8005) == 1);
		PT_CHECK(script::variable(s, 0x8006) == 0 && script::variable(s, 0x8007) == 0 && script::variable(s, 0x8008) == 97);
		PT_CHECK(script::variable(s, 0x8009) == 152 && script::variable(s, 0x800A) == 2);
		PT_CHECK(s.berriesPicked && s.mulchLaid == 3 && (s.berriesPlanted == std::vector<std::uint8_t>{4}));
		PT_CHECK(s.items.size() == 1 && s.items[0] == (script::ItemChange{151, 7, false}) && s.score == 1);
		PT_CHECK(s.records[4] == 1 && script::load(script::save(s)) == s);
		// Moisture 0 is dry, 50 damp; a tree with no berry cannot be picked; an item that is no mulch is refused, as is
		// a berry tree asked for with none given.
		for (const auto &[moisture, level] : {std::pair{0, 0}, std::pair{50, 1}}) {
			Builder b(1);
			b.entry(0);
			b.op(patchMoisture).u16(0x8000).op(cmd::end);
			script::Input wet = in;
			wet.berryTree->moisture = static_cast<std::uint8_t>(moisture);
			const Blob bf = b.done();
			script::ScriptState t;
			PT_CHECK(script::start(t, one(bf), {0, 0, 0}) && script::step(t, commands, one(bf), wet));
			PT_CHECK(script::variable(t, 0x8000) == level);
		}
		script::Input bare = in;
		bare.berryTree = script::BerryTree{};
		for (const auto &[bad, given] : {std::pair{0, &bare}, std::pair{1, &in}, std::pair{2, &bare}}) {
			Builder b(1);
			b.entry(0);
			if (bad == 0) {
				b.op(pickBerries).op(cmd::end);
			} else if (bad == 1) {
				b.op(layMulch).u16(99).op(cmd::end);
			} else {
				b.op(patchStage).u16(0x8000).op(cmd::end);
			}
			script::Input asked = *given;
			if (bad == 2) {
				asked.berryTree.reset();
			}
			const Blob bf = b.done();
			script::ScriptState t;
			PT_CHECK(script::start(t, one(bf), {0, 0, 0}) && !script::step(t, commands, one(bf), asked));
		}
		// 376 opens the bag on the Berries pocket for 1 and the mulches for 0; 377 gives what was picked.
		Builder p(1);
		p.entry(0);
		p.op(bagPick).u8(1).op(itemPicked).u16(0x8000).op(cmd::end);
		const Blob pf = p.done();
		script::ScriptState ps;
		PT_CHECK(script::start(ps, one(pf), {0, 0, 0}) && script::step(ps, commands, one(pf), in));
		PT_CHECK(ps.screen == script::Screen::BerryBag && !ps.contexts.empty());
		ps.screenWords[0] = 151;
		ps.screen.reset();
		PT_CHECK(script::step(ps, commands, one(pf), in) && script::variable(ps, 0x8000) == 151 && ps.screenWords[0] == 0);
	}
	// 767 gives a member's Hidden Power type from its IVs' low bits, 0xFFFF for a species that cannot learn it
	// (tools/harness/script_hidden_power.py); 472 tells the Poffin house of no berries (1) or a full case (2)
	// (script_poffin_house.py); 292 asks for 701's wild battle (script_wildbattle_292.py).
	{
		script::Input in;
		in.memberGenes = [](std::uint16_t slot) -> std::optional<script::MemberGenes> {
			constexpr std::uint32_t kAllOdd = 0x3FFFFFFF, kSpeedSpDefOdd = 0x3FEFFBDE;
			const std::array<script::MemberGenes, 3> party{{{387, kAllOdd}, {387, kSpeedSpDefOdd}, {129, kAllOdd}}};
			return slot < party.size() ? std::optional<script::MemberGenes>(party[slot]) : std::nullopt;
		};
		in.pocketHolds = [](std::uint8_t pocket, std::span<const script::ItemChange>) -> rom::Result<bool> { return pocket == 4; };
		in.poffinsHeld = 100;
		Builder f(1);
		f.entry(0);
		f.op(hiddenPowerType).u16(0).u16(0x8000).op(hiddenPowerType).u16(1).u16(0x8001).op(hiddenPowerType).u16(2).u16(0x8002);
		f.op(poffinHouseCheck).u16(0x8003).op(wildBattle292).u16(425).u16(0x10F).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 17 && script::variable(s, 0x8001) == 11 && script::variable(s, 0x8002) == 0xFFFF);
		PT_CHECK(script::variable(s, 0x8003) == 2 && s.battle && s.battle->wildSpecies == 425 && s.battle->wildLevel == 15);
		Builder b(1);
		b.entry(0);
		b.op(hiddenPowerType).u16(3).u16(0x8000).op(cmd::end);
		const Blob bf = b.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(bf), {0, 0, 0}) && !script::step(t, commands, one(bf), in));
	}
	// 649 puts a Poffin of five flavours and a smoothness (low bytes) in the case and gives its kind, 0xFFFF with the
	// case full, and draws a Poffin of none's flavours (tools/harness/script_poffin_fill.py); 472 counts those made.
	{
		script::Input in;
		in.pocketHolds = [](std::uint8_t, std::span<const script::ItemChange>) -> rom::Result<bool> { return true; };
		in.poffinsHeld = 98;
		in.fieldSeed = 0;  // its draws set flavours 0, 4 and later 3 (tools/harness/script_poffin_fill.py)
		Builder f(1);
		f.entry(0);
		f.op(poffinFill).u16(0x8000).u16(10).u16(0x114).u16(0).u16(0).u16(0).u16(7);
		f.op(poffinFill).u16(0x8001).u16(0).u16(0).u16(0).u16(0).u16(0).u16(9);
		f.op(poffinFill).u16(0x8002).u16(60).u16(0).u16(0).u16(0).u16(0).u16(1);
		f.op(poffinHouseCheck).u16(0x8003).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 5 && script::variable(s, 0x8001) == 27 && script::variable(s, 0x8002) == 0xFFFF);
		PT_CHECK(script::variable(s, 0x8003) == 2 && s.poffinsMade.size() == 2);
		PT_CHECK((s.poffinsMade[0] == script::Poffin{5, 10, 20, 0, 0, 0, 7, 0}));
		PT_CHECK((s.poffinsMade[1] == script::Poffin{27, 2, 0, 0, 2, 2, 9, 0}) && s.fieldSeed);
		auto back = script::load(script::save(s));
		PT_CHECK(back && back->poffinsMade == s.poffinsMade);
		// 304 leaves its word for record 0 of section 14 (tools/harness/script_gift_word.py).
		Builder w(1);
		w.entry(0);
		w.op(giftWord).u16(0x1A2B).op(savePeople).op(cmd::end);  // 690 goes on (script_save_people.py)
		const Blob wf = w.done();
		script::ScriptState u;
		PT_CHECK(script::start(u, one(wf), {0, 0, 0}) && script::step(u, commands, one(wf), in) && u.giftWord == 0x1A2B);
		auto worded = script::load(script::save(u));
		PT_CHECK(worded && worded->giftWord == 0x1A2B);
		// 379 puts berry item - 149 of bank 424 in a buffer, for any count (tools/harness/script_berry_name.py).
		Builder n(1);
		n.entry(0);
		n.op(bufferBerryName).u8(2).u16(212).u16(5).op(cmd::end);
		const Blob nf = n.done();
		script::ScriptState named;
		PT_CHECK(script::start(named, one(nf), {0, 0, 0}) && script::step(named, commands, one(nf), in));
		PT_CHECK(named.buffers[2] == script::Text::BerryName && named.bufferValues[2] == 63);
		PT_CHECK(script::textBank(script::Text::BerryName) == 424);
		Builder bad(1);
		bad.entry(0);
		bad.op(bufferBerryName).u8(0).u16(213).u16(1).op(cmd::end);
		const Blob badf = bad.done();
		script::ScriptState refused;
		PT_CHECK(script::start(refused, one(badf), {0, 0, 0}) && !script::step(refused, commands, one(badf), in));
		// 548 opens the move-learning screen and waits; 549 gives 0 once a move is learnt, else 0xFF
		// (tools/harness/script_teach_move.py).
		Builder tb(1);
		tb.entry(0);
		tb.op(teachMove).u16(2).u16(14).op(moveTaught).u16(0x8001).op(cmd::end);
		const Blob tf = tb.done();
		for (const bool learnt : {true, false}) {
			script::ScriptState taught;
			PT_CHECK(script::start(taught, one(tf), {0, 0, 0}) && script::step(taught, commands, one(tf), in));
			PT_CHECK(taught.screen == script::Screen::MoveLearn && (taught.screenWords == std::array<std::uint16_t, 2>{2, 14}));
			taught.screen.reset();
			if (learnt)
				taught.screenWords[1] = script::kMoveLearnt;
			PT_CHECK(script::step(taught, commands, one(tf), in) && taught.contexts.empty());
			PT_CHECK(script::variable(taught, 0x8001) == (learnt ? script::kMoveLearnt : script::kMoveNotLearnt));
		}
		in.fieldSeed = std::nullopt;  // a Poffin of none needs the generator
		script::ScriptState t;
		PT_CHECK(script::start(t, one(file), {0, 0, 0}) && !script::step(t, commands, one(file), in));
	}
	// 535 draws once: the high half % 100 picks a bucket, the species a row (tools/harness/script_accessory_find.py).
	{
		std::vector<std::uint16_t> table(60);
		for (std::size_t i = 0; i < table.size(); ++i) {
			table[i] = static_cast<std::uint16_t>(i);
		}
		const auto found = [&](std::uint16_t species, std::uint32_t seed, bool given) -> std::optional<std::uint16_t> {
			Builder f(1);
			f.entry(0);
			f.op(accessoryFind).u16(0x4000).u16(species).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			script::Input in;
			in.fieldSeed = seed;
			if (given) {
				in.accessoryFinds = table;
			}
			if (!script::start(s, one(file), {0, 0, 0}) || !script::step(s, commands, one(file), in) ||
				!s.contexts.empty() || s.fieldSeed != seed * 0x41C64E6Du + 0x6073u) {
				return std::nullopt;
			}
			return script::variable(s, 0x4000).value_or(0xFFFF);
		};
		const auto seedFor = [](std::uint16_t r) {
			std::uint32_t seed = 0;
			while (((seed * 0x41C64E6Du + 0x6073u) >> 16) % 100 != r) {
				++seed;
			}
			return seed;
		};
		PT_CHECK(found(387, seedFor(0), true) == 20 && found(389, seedFor(14), true) == 20);
		PT_CHECK(found(390, seedFor(15), true) == 1 && found(393, seedFor(60), true) == 14);
		PT_CHECK(found(440, seedFor(97), true) == 48 && found(427, seedFor(98), true) == 39);
		PT_CHECK(found(300, seedFor(99), true) == 59 && found(1, seedFor(59), true) == 3);
		PT_CHECK(!found(25, seedFor(0), false));
	}
	// 467 asks for room in the Fashion Case, 470 whether a backdrop is owned (tools/harness/script_fashion_case.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(accessoryRoom).u16(3).u16(7).u16(0x8000).op(accessoryRoom).u16(3).u16(8).u16(0x8001);
		f.op(accessoryRoom).u16(70).u16(1).u16(0x8002).op(accessoryRoom).u16(70).u16(0).u16(0x8003);
		f.op(backdropOwned).u16(0).u16(0x8004).op(backdropOwned).u16(3).u16(0x8005).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		s.accessories[3] = 2;
		s.accessories[70] = 1;
		s.backdrops[3] = 0;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK(script::variable(s, 0x8000) == 1 && script::variable(s, 0x8001) == 0);
		PT_CHECK(script::variable(s, 0x8002) == 0 && script::variable(s, 0x8003) == 1);
		PT_CHECK(script::variable(s, 0x8004) == 0 && script::variable(s, 0x8005) == 1);
		for (const auto &[command, id] : {std::pair{accessoryRoom, 100}, {backdropOwned, 18}}) {
			Builder bad(1);
			bad.entry(0);
			bad.op(command).u16(static_cast<std::uint16_t>(id));
			if (command == accessoryRoom) {
				bad.u16(0);
			}
			bad.u16(0x8000).op(cmd::end);
			const Blob bf = bad.done();
			script::ScriptState t;
			PT_CHECK(script::start(t, one(bf), {0, 0, 0}) && !script::step(t, commands, one(bf), {}));
		}
	}
	// The Day Care's reads and requests (tools/harness/script_day_care.py): 365's words, 366's count, 412's fighters,
	// 430's levels, 426's price, 431's species, 444's words and 446's message; 432 counts record 0x28 and asks to leave
	// a member, 420 to take slot 0 back, 424 to refuse the egg, each going on in the next frame.
	{
		std::vector<std::uint32_t> caps(script::kRecordCount, script::kWideCap);
		script::Input in;
		in.recordCaps = caps;
		in.eggWaiting = false;
		in.fighters = 1;
		in.filledBoxSlots = 3;
		in.partyHeldSpecies = std::vector<std::uint16_t>{387, 0};
		in.dayCare = std::array<std::optional<script::DayCareMember>, script::kDayCareSlots>{
			script::DayCareMember{387, 10, 5}, std::nullopt};
		in.dayCareCompatibility = 50;
		Builder f(1);
		f.entry(0);
		f.op(dayCareNames).op(dayCareEgg).u16(0x8000).op(dayCareFighters).u16(0x8001);
		f.op(dayCareLevels).u16(0x8002).u16(0).op(dayCareLevels).u16(0x8003).u16(1);
		f.op(dayCarePrice).u16(0x8004).u16(0).op(dayCareCompatibility).u16(0x8005);
		f.op(dayCareMemberSpecies).u16(0).u16(0).u16(0x8006).op(dayCareWords).u16(3).u16(4).u16(5).u16(0);
		f.op(dayCareLeave).u16(1).op(dayCareTakeBack).u16(0x8007).u16(0).op(dayCareRefuse).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(s.buffers[2] == script::Text::DayCareTrainer && s.buffers[1] == script::Text::Number);
		PT_CHECK(script::variable(s, 0x8000) == 2 && script::variable(s, 0x8001) == 4);
		PT_CHECK(script::variable(s, 0x8002) == 5 && script::variable(s, 0x8003) == 0 && script::variable(s, 0x8004) == 600);
		PT_CHECK(script::variable(s, 0x8005) == 1 && script::variable(s, 0x8006) == 387);
		PT_CHECK(s.buffers[0] == script::Text::MemberName && s.buffers[3] == script::Text::DayCareName);
		PT_CHECK(s.buffers[4] == script::Text::Number && s.bufferValues[4] == 10);
		PT_CHECK(s.records[0x28] == 1 && (s.dayCareAsk == script::DayCareAsk{script::DayCareAction::Leave, 1, 0}));
		s.dayCareAsk.reset();
		PT_CHECK(script::step(s, commands, one(file), in));
		PT_CHECK((s.dayCareAsk == script::DayCareAsk{script::DayCareAction::TakeBack, 0, 0x8007}));
		s.dayCareAsk.reset();
		PT_CHECK(script::step(s, commands, one(file), in) && s.dayCareAsk->action == script::DayCareAction::Refuse);
		s.dayCareAsk.reset();
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty());
		// No Day Care given, or a slot past two, is refused.
		for (const bool given : {false, true}) {
			Builder b(1);
			b.entry(0);
			b.op(dayCareLevels).u16(0x8000).u16(given ? 2 : 0).op(cmd::end);
			const Blob bf = b.done();
			script::Input none = given ? in : script::Input{};
			script::ScriptState t;
			PT_CHECK(script::start(t, one(bf), {0, 0, 0}) && !script::step(t, commands, one(bf), none));
		}
	}
	// 425 asks for the waiting egg and goes on in the next frame (tools/harness/day_care_egg.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(dayCareGiveEgg).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK(s.dayCareAsk && s.dayCareAsk->action == script::DayCareAction::GiveEgg && !s.contexts.empty());
	}
	// 798: slot 0xFF does nothing; a held Griseous Orb goes to the bag, or with no room the variable gets 0xFF and
	// nothing is asked; a member without one is still asked back to form 0.
	for (const auto &[slot, room, asked, answer] :
		 {std::tuple{std::uint16_t{0xFF}, true, false, 0}, {0, true, true, 0}, {0, false, false, 0xFF}, {1, false, true, 0}}) {
		Builder f(1);
		f.entry(0);
		f.op(returnOrb).u16(slot).u16(0x8000).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.partyHeldItems = std::vector<std::uint16_t>{112, 0};
		in.itemRoom = [room](std::uint16_t, std::uint16_t, std::span<const script::ItemChange>) -> rom::Result<bool> {
			return room;
		};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == answer && s.dayCareAsk.has_value() == asked);
		PT_CHECK(s.items.size() == (slot == 0 && room ? 1u : 0u));
	}
	// 656 opens the party screen at its slot for the Day Care; 657 gives the pick and the summary (party-mode18).
	{
		Builder f(1);
		f.entry(0);
		f.op(openDayCarePick).u16(2).op(dayCarePick).u16(0x8000).u16(0x8001).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK(s.partyScreen && s.contestPick && s.contestPick->dayCare && s.contestPick->cursor == 2);
		PT_CHECK(script::choosePartyMember(s, 1, true) && script::step(s, commands, one(file), {}));
		PT_CHECK(script::variable(s, 0x8000) == 1 && script::variable(s, 0x8001) == 1 && !s.contestPick);
		PT_CHECK(s.contexts.empty());
	}
	// 406 shows a member's summary, closed at once with no screen; 407 gives the member it closed on.
	{
		Builder f(1);
		f.entry(0);
		f.op(openSummary).u16(3).op(summaryShown).u16(0x8000).op(summaryShown).u16(0x8001).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && !script::step(s, commands, one(file), {}));
		PT_CHECK(script::variable(s, 0x8000) == 3 && !s.summaryShown);
	}
	// 815: 1 when a member holds the item, else 0; no party given fails.
	{
		Builder f(1);
		f.entry(0);
		f.op(partyHolds).u16(135).u16(0x8000).op(partyHolds).u16(136).u16(0x8001).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.partyHeldItems = std::vector<std::uint16_t>{0, 135};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 1 && script::variable(s, 0x8001) == 0);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(file), {0, 0, 0}) && !script::step(none, commands, one(file), {}));
	}
	// 775 gives the Poffin case's free slots, those 649 made counted (tools/harness/script_poffin_count.py); no case
	// given fails.
	{
		Builder f(1);
		f.entry(0);
		f.op(poffinRoom).u16(0x8000).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.poffinsHeld = 40;
		script::ScriptState s;
		s.poffinsMade.resize(2);
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 58);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(file), {0, 0, 0}) && !script::step(none, commands, one(file), {}));
	}
	// 636 marks section 27's Amity Square record filled with mode 0, the byte 568 gives for kind 13; modes 1 and 2
	// leave the mark; mode 3 fails (tools/harness/script_amity_record.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(strollRecord).u16(2).u16(7).op(strollRecord).u16(0).u16(0).op(strollRecord).u16(1).u16(0x1A2).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK((s.kindBytes == std::array<std::uint8_t, 6>{0, 0, 0, 1, 0, 0}));
		Builder b(1);
		b.entry(0);
		b.op(strollRecord).u16(3).u16(0).op(cmd::end);
		const Blob bad = b.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(bad), {0, 0, 0}) && !script::step(t, commands, one(bad), {}));
	}
	// 618 shows the person, then hides and shows it every 2 (t + 1) frames, n times, and the script goes on
	// (n + 1) 2 (t + 1) - 1 frames after (tools/harness/script_person_blink.py: n 3, t 4 gave 39).
	{
		Builder f(1);
		f.entry(0);
		f.op(blinkPerson).u16(5).u16(3).u16(4).op(setNumber).u16(0x8000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		std::vector<script::PersonShown> asked = s.peopleShown;
		s.peopleShown.clear();
		int frames = 0;
		while (script::variable(s, 0x8000) != 1 && frames < 100) {
			PT_CHECK(script::step(s, commands, one(file), {}));
			++frames;
			if (frames == 20) {
				auto back = script::load(script::save(s));
				PT_CHECK(back && back->blink == s.blink && s.blink && s.blink->phasesLeft == 1);
			}
			asked.insert(asked.end(), s.peopleShown.begin(), s.peopleShown.end());
			s.peopleShown.clear();
		}
		PT_CHECK(frames == 39 && !s.blink);
		const std::vector<script::PersonShown> want{{5, true}, {5, false}, {5, true}, {5, false}};
		PT_CHECK(asked == want);
	}
	// 570 gives a member's footprint from the table: B its kind, A 1 when it leaves one, none for Giratina's Origin
	// Forme (tools/harness/script_footstep.py); a slot past the party fails.
	{
		Builder f(1);
		f.entry(0);
		f.op(footprint).u16(0x8000).u16(0x8001).u16(1).op(footprint).u16(0x8002).u16(0x8003).u16(2);
		f.op(footprint).u16(0x8004).u16(0x8005).u16(0).op(cmd::end);
		const Blob file = f.done();
		std::vector<script::Footprint> table(494);
		table[129] = {4, false};
		table[487] = {2, true};
		table[1] = {1, true};
		script::Input in;
		in.footprints = table;
		in.partySpecies = std::vector<std::uint16_t>{1, 129, 487};
		in.partyForms = std::vector<std::uint8_t>{0, 0, 1};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 0 && script::variable(s, 0x8001) == 4);
		PT_CHECK(script::variable(s, 0x8002) == 0 && script::variable(s, 0x8003) == 2);
		PT_CHECK(script::variable(s, 0x8004) == 1 && script::variable(s, 0x8005) == 1);
		in.partySpecies = std::vector<std::uint16_t>{1};
		in.partyForms = std::vector<std::uint8_t>{0};
		script::ScriptState past;
		PT_CHECK(script::start(past, one(file), {0, 0, 0}) && !script::step(past, commands, one(file), in));
	}
	// The link desks with no link: 569 backs out (2), 242 and 243 end the search (1), 675 finds no profile (0), 759 and
	// 179 do nothing and 339 does not warp (game-scripts.md, The link desks with no link).
	{
		Builder f(1);
		f.entry(0);
		f.op(colosseumRules).u16(0x8000).op(linkLead).u16(0x8004).u16(0x8005).u16(0).u16(0x8001);
		f.op(linkJoin).u16(0x8004).u16(0x8005).u16(0).u16(0x8002).op(wifiProfile).u16(0x8003);
		f.op(wifiFeature).u16(0x8006).op(wifiMenu).u16(0x8007).op(unionRoom).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK(script::variable(s, 0x8000) == 2 && script::variable(s, 0x8001) == 1 && script::variable(s, 0x8002) == 1);
		PT_CHECK(script::variable(s, 0x8003) == 0 && s.contexts.empty());
	}
	// 642: 1 when the clock's month and day are the birthday (tools/harness/script_birthday.py); no save given fails.
	{
		Builder f(1);
		f.entry(0);
		f.op(birthday).u16(0x8000).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.date = std::array<std::uint8_t, 4>{0, 12, 4, 26};
		for (const auto &[born, want] : {std::pair{std::array<std::uint8_t, 2>{4, 12}, 1}, {{4, 13}, 0}, {{5, 12}, 0}}) {
			in.birthday = born;
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
			PT_CHECK(script::variable(s, 0x8000) == want);
		}
		script::ScriptState none;
		PT_CHECK(script::start(none, one(file), {0, 0, 0}) && !script::step(none, commands, one(file), {}));
	}
	// 615 scores event 5 and 471 changes nothing; neither opens a screen in play, and the script goes on at once
	// (tools/harness/script_slot_machine.py; O217, O218). No points table given, 615 fails.
	{
		Builder f(1);
		f.entry(0);
		f.op(slotMachine).u16(3).op(poffinCooking).u8(0).op(setNumber).u16(0x8000).u16(5).op(cmd::end);
		const Blob file = f.done();
		const std::vector<std::uint16_t> points{0, 0, 0, 0, 0, 1};
		script::Input in;
		in.scorePoints = points;
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 5 && s.contexts.empty() && !s.screen && s.score == 1);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(file), {0, 0, 0}) && !script::step(none, commands, one(file), {}));
	}
	// 0 does nothing and the script goes on in the same step (tools/harness/script_nop.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(nothing).op(nothing).op(setNumber).u16(0x8000).u16(5).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK(script::variable(s, 0x8000) == 5 && s.contexts.empty());
	}
	// 178 gives 0 and 167 gives 1, each a frame later; 166 gives 0 and 490, 491 and 768 go on at once
	// (tools/harness/script_story_screens.py; O219-O221).
	{
		Builder f(1);
		f.entry(0);
		f.op(wifiTerminal).u16(0).u16(0x8000).op(tvRecord).u16(2).u16(0x8001);
		f.op(dressUp).u16(0).u16(0x8002).u16(0x8007).op(dexDiploma).op(dexDiplomaToo).op(recordLead).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK(script::variable(s, 0x8000) == 0 && !s.contexts.empty());
		PT_CHECK(script::step(s, commands, one(file), {}) && script::variable(s, 0x8001) == 1 && !s.contexts.empty());
		PT_CHECK(script::step(s, commands, one(file), {}) && script::variable(s, 0x8002) == 0 && s.contexts.empty());
	}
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
}
