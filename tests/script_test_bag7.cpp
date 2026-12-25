// The story places' commands on scripts built here, part 7 (script_test.cpp runs them;
// docs/design/script-runner.md).

#include "formats/species.h"
#include "script/sizes.h"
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
	// Solaceon's 538, 147, 149 and 536, as tools/harness/script_solaceon.py measured them: 0x403B; seal 5's held count;
	// member 0's form; with species 1 (no regional number), 3 and 2 seen, the field draw of seed 0x12345678 (high half
	// odd) picks the second in regional order.
	{
		Builder f(1);
		f.entry(0);
		f.op(readVariable403B).u16(0x8000).op(sealsHeld).u16(5).u16(0x8001).op(memberForm).u16(0).u16(0x8002);
		f.op(seenRegional).u16(0x8003).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x403B, 77));
		script::Input in;
		script::SealCase seals;
		seals.held[4] = 7;
		in.sealCase = seals;
		in.partySpecies = std::vector<std::uint16_t>{487};
		in.partyForms = std::vector<std::uint8_t>{1};
		std::array<std::uint8_t, script::kDexBytes> seen{};
		seen[0] = 0b111;  // species 1, 2 and 3
		in.dexSeen = seen;
		const std::array<std::uint16_t, 4> numbers{0, 0, 9, 4};  // species 3 is regional 4, species 2 regional 9
		in.regionalNumbers = numbers;
		in.fieldSeed = 0x12345678;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 77 && script::variable(s, 0x8001) == 7 && script::variable(s, 0x8002) == 1);
		PT_CHECK(script::variable(s, 0x8003) == 2 && s.fieldSeed == 0x0B71C18Bu);
		// Seal 0 and no seen regional species stop, where the game reads outside the case and divides by 0.
		Builder g(1);
		g.entry(0);
		g.op(sealsHeld).u16(0).u16(0x8001).op(cmd::end);
		const Blob bad = g.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(bad), {0, 0, 0}) && !script::step(t, commands, one(bad), in));
		in.dexSeen = std::array<std::uint8_t, script::kDexBytes>{};
		script::ScriptState u;
		PT_CHECK(script::setVariable(u, 0x403B, 77));
		PT_CHECK(script::start(u, one(file), {0, 0, 0}) && !script::step(u, commands, one(file), in));
	}
	// 612: 2 for a male and a female Combee, 1 for one gender, 0 for none (tools/harness/script_combee.py); 518 goes on
	// at once (play has no binoculars' view, O224).
	{
		Builder f(1);
		f.entry(0);
		f.op(binoculars).op(combeePair).u16(0x8000).op(cmd::end);
		const Blob file = f.done();
		const auto ran = [&](std::vector<std::uint16_t> species, std::vector<std::uint8_t> genders) {
			script::Input in;
			in.partySpecies = std::move(species);
			in.partyGenders = std::move(genders);
			script::ScriptState s;
			const bool ok = script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in);
			return ok ? script::variable(s, 0x8000) : 0xFFFF;
		};
		PT_CHECK(ran({415, 415}, {formats::kMale, formats::kFemale}) == 2);
		PT_CHECK(ran({415, 415, 0}, {formats::kMale, formats::kMale, formats::kFemale}) == 1);
		PT_CHECK(ran({387, 415}, {formats::kFemale, formats::kGenderless}) == 0);
	}
	// 622: 0, no cartridge, and the script goes on a frame later (tools/harness/script_story_screens.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(setNumber).u16(0x8000).u16(9).op(cartridgeKind).u16(0x8000).op(setNumber).u16(0x8001).u16(7).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		const script::Input in;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 0 && script::variable(s, 0x8001) == 0);
		PT_CHECK(script::step(s, commands, one(file), in) && script::variable(s, 0x8001) == 7);
	}
	// 543 gives the member's mark; 545 opens the move-learning screen on the member's list (kRelearnMoves) and waits;
	// 547 then gives 0xFF when nothing was written (tools/harness/script_relearn.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(canRelearn).u16(0x8000).u16(1).op(relearnMove).u16(1).op(relearnTaught).u16(0x8001).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.partyRelearns = std::vector<std::uint8_t>{0, 1};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 1 && s.screen == script::Screen::MoveLearn);
		PT_CHECK((s.screenWords == std::array<std::uint16_t, 2>{1, script::kRelearnMoves}));
		s.screen.reset();  // closed with nothing written
		PT_CHECK(script::step(s, commands, one(file), in) && script::variable(s, 0x8001) == script::kMoveNotLearnt);
		// A slot past the party stops.
		Builder g(1);
		g.entry(0);
		g.op(canRelearn).u16(0x8000).u16(2).op(cmd::end);
		const Blob bad = g.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(bad), {0, 0, 0}) && !script::step(t, commands, one(bad), in));
	}
	// 531 gives the first slot with the nature, eggs passed over, else 0xFF; 584 gives a member's two types
	// (tools/harness/script_nature_types.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(findNature).u16(0x8000).u16(7).op(findNature).u16(0x8001).u16(3).op(memberTypes).u16(0x8002).u16(0x8003).u16(
			2);
		f.op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.partyNatures = std::vector<std::uint8_t>{0, 7, 7};
		in.partySpecies = std::vector<std::uint16_t>{0, 101, 102};  // slot 0 an egg
		in.partyTypes = std::vector<std::array<std::uint8_t, 2>>{{1, 1}, {2, 2}, {6, 2}};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 1 && script::variable(s, 0x8001) == 0xFF);
		PT_CHECK(script::variable(s, 0x8002) == 6 && script::variable(s, 0x8003) == 2);
		// Types play does not read stop 584.
		in.partyTypes = std::vector<std::array<std::uint8_t, 2>>{{1, 1}, {2, 2}, {script::kTypesNotRead, script::kTypesNotRead}};
		script::ScriptState t;
		PT_CHECK(script::start(t, one(file), {0, 0, 0}) && !script::step(t, commands, one(file), in));
	}
	// The move deleter (tools/harness/script_move_deleter.py): 456 counts the moves, 458 reads one, 457 forgets one and
	// the later ones move up, read at once by 456 and 458 and left for play; 459 buffers a move's name; 454 goes on
	// and 455 gives 0xFF, as backed out of.
	{
		Builder f(1);
		f.entry(0);
		f.op(knownMoveCount).u16(0x8000).u16(1).op(forgetMove).u16(1).u16(1).op(knownMoveCount).u16(0x8001).u16(1);
		f.op(moveAt).u16(0x8002).u16(1).u16(1).op(bufferMemberMove).u8(2).u16(1).u16(2);
		f.op(pickMoveToForget).u16(1).op(movePickedToForget).u16(0x8003).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{0, 101};
		in.partyMoves = std::vector<std::array<std::uint16_t, 4>>{{1, 2, 3, 4}, {11, 12, 13, 14}};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 4 && script::variable(s, 0x8001) == 3);
		PT_CHECK(script::variable(s, 0x8002) == 13 && script::variable(s, 0x8003) == 0xFF);
		PT_CHECK(s.buffers[2] == script::Text::MoveName && s.bufferValues[2] == 14);
		PT_CHECK((s.moveChanges == std::vector<script::MoveChange>{{1, 1}}));
		// An egg knows none; a move slot past 3 stops.
		Builder g(1);
		g.entry(0);
		g.op(knownMoveCount).u16(0x8000).u16(0).op(moveAt).u16(0x8001).u16(1).u16(4).op(cmd::end);
		const Blob bad = g.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(bad), {0, 0, 0}) && !script::step(t, commands, one(bad), in));
		PT_CHECK(script::variable(t, 0x8000) == 0);
	}
	// Route 222's size record (tools/harness/script_size_record.py): keys from made-up personalities and IVs; 449
	// compares lengths at a tenth of an inch, 450 records the member's key, 451 and 452 buffer a length.
	{
		PT_CHECK(script::sizeKey(0x12345678, 0) == 0x7856);  // IVs of 0: the personality's low bytes swapped
		PT_CHECK(script::sizeKey(0, 0x3FFFFFFF) == 0);       // all 31: each pair's XOR is 0
		PT_CHECK(script::sizeTenths(0, 10) == 114);          // 10 dm × 290 / 10 = 290 mm, 11.4 inches
		PT_CHECK(script::sizeTenths(0xFFFF, 10) == 679);     // the last row: 1700 + 25
		PT_CHECK(script::sizeTenths(65300, 10) == 608);      // past row 13's: the last row, a negative step
		const std::vector<std::uint32_t> heights{0, 10};
		Builder f(1);
		f.entry(0);
		f.op(compareSize).u16(0x8000).u16(0).op(recordSize).u16(0).op(compareSize).u16(0x8001).u16(0);
		f.op(bufferMemberSize).u8(0).u8(1).u16(0).op(bufferRecordSize).u8(2).u8(3).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{1};
		in.partySizeKeys = std::vector<std::uint16_t>{0xFFFF};
		in.speciesHeights = heights;
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 2 && script::variable(s, 0x8001) == 1);  // larger than 0, then equal
		PT_CHECK(script::variable(s, script::kSizeRecordVariable) == 0xFFFF);
		PT_CHECK(s.buffers[0] == script::Text::PaddedNumber && s.bufferNumbers[0].value == 67);
		PT_CHECK(s.bufferNumbers[1].value == 9 && s.bufferNumbers[1].digits == 1 && s.bufferNumbers[3].value == 9);
		// No height for the species stops.
		in.speciesHeights = {};
		script::ScriptState t;
		PT_CHECK(script::start(t, one(file), {0, 0, 0}) && !script::step(t, commands, one(file), in));
	}
	// The shard tutor (tools/harness/script_shard_tutor.py): 741 asks whether a member's row allows a move of the group
	// it does not know; 742 with a slot lists those; 746 whether the bag holds a move's shards, 747 takes them; 745
	// writes a move, read at once by 741; 743 goes on and 744 gives 4, as backed out of.
	{
		std::vector<script::TutorMove> table(script::kTutorRows, script::TutorMove{1, {}, 2});
		table[0] = script::TutorMove{291, {2, 0, 1, 0}, 0};
		table[9] = script::TutorMove{210, {1, 1, 1, 1}, 0};
		std::vector<std::uint16_t> held{2, 0, 1, 0};  // items 72-75
		Builder f(1);
		f.entry(0);
		f.op(canLearnFromTutor).u16(0).u16(0).u16(0x8000).op(affordTutorMove).u16(291).u16(0x8001);
		f.op(affordTutorMove).u16(210).u16(0x8002).op(payTutorMove).u16(291).op(affordTutorMove).u16(291).u16(0x8003);
		f.op(teachTutorMove).u16(0).u16(3).u16(291).op(canLearnFromTutor).u16(0).u16(0).u16(0x8004);
		f.op(pickMoveToReplace).u16(0).u16(291).op(movePickedToReplace).u16(0x8005).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.tutorMoves = table;
		in.partySpecies = std::vector<std::uint16_t>{101};
		in.partyMoves = std::vector<std::array<std::uint16_t, 4>>{{210, 0, 0, 0}};
		in.partyTutorBits = std::vector<script::TutorBits>{{0x01, 0x02, 0, 0, 0}};  // rows 0 (291) and 9 (210)
		in.itemCount = [&](std::uint16_t item, std::span<const script::ItemChange> pending) -> rom::Result<std::optional<std::uint16_t>> {
			std::int32_t n = held.at(static_cast<std::size_t>(item - 72));
			for (const script::ItemChange &c : pending) {
				n += c.item == item ? (c.take ? -c.n : c.n) : 0;
			}
			return std::optional(static_cast<std::uint16_t>(n));
		};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 1 && script::variable(s, 0x8001) == 1 && script::variable(s, 0x8002) == 0);
		PT_CHECK(script::variable(s, 0x8003) == 0 && script::variable(s, 0x8004) == 0 && script::variable(s, 0x8005) == 4);
		PT_CHECK((s.moveChanges == std::vector<script::MoveChange>{{0, 3, 291}}));
		PT_CHECK(script::load(script::save(s)) == s);
		// A move not in the table stops 746.
		Builder g(1);
		g.entry(0);
		g.op(affordTutorMove).u16(7).u16(0x8000).op(cmd::end);
		const Blob bad = g.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(bad), {0, 0, 0}) && !script::step(t, commands, one(bad), in));
		// The table's form rows.
		PT_CHECK(script::tutorRowOf(1, 0) == 0 && script::tutorRowOf(386, 1) == 493 && script::tutorRowOf(479, 5) == 504);
		PT_CHECK(script::tutorRowOf(386, 4) == 385 && !script::tutorRowOf(0, 0));
	}
	// 370 (tools/harness/script_lift_370.py): the lift goes up from height 0, down from any other; the script goes on
	// at the next frame.
	{
		Builder f(1);
		f.entry(0);
		f.op(rideHearthomeLift).op(cmd::end);
		const Blob file = f.done();
		for (const std::int32_t height : {0, 32}) {
			script::Input in;
			in.playerGridHeight = height;
			script::ScriptState s;
			s.liftUp = height != 0;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
			PT_CHECK(s.liftUp == (height == 0) && !s.contexts.empty());
			PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty());
		}
		script::ScriptState t;
		PT_CHECK(script::start(t, one(file), {0, 0, 0}) && !script::step(t, commands, one(file), script::Input{}));
	}
	// The Villa (tools/harness/script_villa.py): 762 gives the field's music, 764 1 with A or B held; 760 and 761 go
	// on a frame later, 781 at once; 807 shows 69 and 70's list as 71 does.
	{
		Builder f(1);
		f.entry(0);
		f.op(musicNow).u16(0x8000).op(aOrBHeld).u16(0x8001).op(villaRecord).u16(3).op(villaPerformance);
		f.op(villaMusicBack).u16(0x8000).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.fieldMusic = 1004;
		in.held = script::pad::b;
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 1004 && script::variable(s, 0x8001) == 1 && !s.contexts.empty());
		PT_CHECK(s.music == 0x4C2);
		PT_CHECK(script::step(s, commands, one(file), in) && !s.contexts.empty() && s.music == 1004);  // 761
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty());
		Builder g(1);
		g.entry(0);
		g.op(setUpOwnMenuToo).u8(1).u8(1).u8(0).u8(1).u16(0x8002);
		for (std::uint16_t k = 0; k < 10; ++k) {
			g.op(addListOption).u16(0).u16(0xFF).u16(k);
		}
		g.op(showWideList).u16(18).op(cmd::end);
		const Blob listed = g.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(listed), {0, 0, 0}) && script::step(t, commands, one(listed), in));
		PT_CHECK(t.menu && t.menu->shown && t.menu->list && t.menu->options.size() == 10 && t.menu->cancel);
		// No field: 762 stops.
		script::ScriptState u;
		PT_CHECK(script::start(u, one(file), {0, 0, 0}) && !script::step(u, commands, one(file), script::Input{}));
	}
	// The Contest Hall's first batch (tools/harness/script_contest_hall.py): 650 gives 1 while the Poffin case has
	// room; 248, 275, 276, 688 and 689 go on at once; 168 gives 1 and goes on a frame later, as 167.
	{
		Builder f(1);
		f.entry(0);
		f.op(poffinCaseRoom).u16(0x8000).op(contestSync).u16(3).op(rasterOff).op(rasterOn).op(wirelessIconOn);
		f.op(wirelessIconOff).op(contestPhotos).u16(2).u16(0x8001).op(cmd::end);
		const Blob file = f.done();
		for (const std::uint8_t held : {std::uint8_t{99}, std::uint8_t{100}}) {
			script::Input in;
			in.poffinsHeld = held;
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
			PT_CHECK(script::variable(s, 0x8000) == (held < 100 ? 1 : 0) && script::variable(s, 0x8001) == 1);
			PT_CHECK(!s.contexts.empty() && script::step(s, commands, one(file), in) && s.contexts.empty());
		}
	}
	// The contest's set-up (tools/harness/script_contest_entrants.py): 250 reseeds the field generator from the clock
	// and picks rows 3, 0 and 2 of three that enter for records 1-3; the reads give record 3 - E; 251 puts the
	// generator back.
	{
		std::vector<script::ComputerEntrant> table;
		for (std::uint16_t i = 0; i < 4; ++i) {
			constexpr std::uint16_t kCoolRank0 = 0x8, kCuteRank0 = 0x10;
			table.push_back({.look = static_cast<std::uint16_t>(100 + i), .nickname = static_cast<std::uint16_t>(20 + i),
							 .trainer = static_cast<std::uint16_t>(40 + i), .flags = i == 1 ? kCuteRank0 : kCoolRank0});
		}
		Builder f(1);
		f.entry(0);
		f.op(setUpContest).u16(0).u16(0).u16(0).u16(2);
		for (std::uint16_t e = 0; e < 4; ++e) {
			f.op(entrantLook).u16(e).u16(static_cast<std::uint16_t>(0x8000 + e));
		}
		f.op(playerEntrant).u16(0x8004).op(contestKind).u16(0x8005);
		f.op(contestSettings).u16(0x8006).u16(0x8007).u16(0x8008).u16(0x8009);
		f.op(entrantName).u16(1).u16(0).op(entrantPokemonName).u16(3).u16(1).op(contestNumber).u16(42).u16(2);
		f.op(contestRankWord).u16(3).op(contestCategoryWord).u16(4).op(contestSyncWait).u16(3).op(joinContest);
		f.op(closeContest).u16(0).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.fieldSeed = 1;
		in.clockSeconds = 3 * 86400 + 1;  // one second into a day
		in.contestEntrants = table;
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(s.contest && s.contest->entrants == (std::array<std::uint16_t, 3>{3, 0, 2}) && s.fieldSeed != 1u);
		PT_CHECK(script::variable(s, 0x8000) == 102 && script::variable(s, 0x8001) == 100);
		PT_CHECK(script::variable(s, 0x8002) == 103 && script::variable(s, 0x8003) == 0xBA);
		PT_CHECK(script::variable(s, 0x8004) == 3 && script::variable(s, 0x8005) == 0 && script::variable(s, 0x8009) == 2);
		PT_CHECK(s.buffers[0] == script::Text::ContestName && s.bufferValues[0] == 40);
		PT_CHECK(s.buffers[1] == script::Text::MemberName && s.bufferValues[1] == 2);
		PT_CHECK(s.buffers[2] == script::Text::Number && s.bufferValues[2] == 42);
		PT_CHECK(s.buffers[3] == script::Text::ContestWord && s.bufferValues[3] == 0x2E);
		PT_CHECK(s.buffers[4] == script::Text::ContestWord && s.bufferValues[4] == 0x29);
		int frames = 1;
		while (!s.contexts.empty() && frames < 20 && script::step(s, commands, one(file), in)) {
			++frames;
		}
		PT_CHECK(frames == 7 && !s.contest && s.fieldSeed == 1u);  // 249 2 frames, 256 4
		// Fewer than three entering stops 250; the reads need a contest.
		script::Input few = in;
		few.contestEntrants = std::span(table).first(2);
		script::ScriptState t;
		PT_CHECK(script::start(t, one(file), {0, 0, 0}) && !script::step(t, commands, one(file), few));
		Builder g(1);
		g.entry(0);
		g.op(playerEntrant).u16(0x8000).op(cmd::end);
		const Blob lone = g.done();
		script::ScriptState u;
		PT_CHECK(script::start(u, one(lone), {0, 0, 0}) && !script::step(u, commands, one(lone), in));
	}
	// An entrant record's fields: look, moves, names, contest stats and sheen, flags (skill in bits 14-15), place.
	{
		Blob rec(script::kComputerEntrantBytes);
		rec[0x08] = 0x21;
		for (std::size_t m = 0; m < 4; ++m) {
			rec[0x0C + 2 * m] = static_cast<std::uint8_t>(84 + m);
		}
		for (std::size_t c = 0; c < 6; ++c) {
			rec[0x1A + c] = static_cast<std::uint8_t>(c + 1);
		}
		rec[0x21] = 0xC0;
		rec[0x2E] = 2;
		auto e = script::readContestEntrants(rec);
		PT_CHECK(e && e->size() == 1);
		const script::ComputerEntrant &r = e->front();
		PT_CHECK(r.look == 0x21 && (r.moves == std::array<std::uint16_t, 4>{84, 85, 86, 87}));
		PT_CHECK((r.stats == std::array<std::uint8_t, 5>{1, 2, 3, 4, 5}) && r.sheen == 6 && r.place == 2);
		PT_CHECK(script::skillOf(r) == 3);
		rec.pop_back();
		PT_CHECK(!script::readContestEntrants(rec));
	}
	// The kind-3 entrant: kept aside by the first draw, never taken by the picker's, put in record 1 + the last.
	{
		std::vector<script::ComputerEntrant> table(5, script::ComputerEntrant{.flags = 0x8});
		table[4].flags = 0x8 | 0xC00;
		const std::array<std::uint16_t, 6> draws{0, 1, 3, 0, 0, 2};
		std::size_t next = 0;
		auto picked = script::pickEntrants(table, {.late = true}, [&] { return draws.at(next++); });
		PT_CHECK(picked && *picked == (std::array<std::uint16_t, 3>{1, 0, 4}) && next == draws.size());
		PT_CHECK(!script::entersContest(table[4], {}) && script::entersContest(table[0], {.late = true}));
	}
	// 267 and the flashes (tools/harness/script_contest_shows.py): 267 gives a record's +0x2E, 1 for the player; 274
	// lets the script go on 2 x 40 + 2 x 12 + 2 frames after 273 at rank 0 with flash bit 0.
	{
		std::vector<script::ComputerEntrant> table(3, script::ComputerEntrant{.flags = 0x8, .place = 4});
		Builder f(1);
		f.entry(0);
		f.op(setUpContest).u16(0).u16(0).u16(0).u16(0).op(entrantPlace).u16(0).u16(0x8000);
		f.op(entrantPlace).u16(3).u16(0x8001).op(contestTextOn).op(contestTextOff).op(startFlashes).u16(3);
		f.op(waitFlashes).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.fieldSeed = 1;
		in.clockSeconds = 1;
		in.contestEntrants = table;
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 4 && script::variable(s, 0x8001) == 1);
		int frames = 0;
		std::vector<int> flashed;  // tools/harness/audio_side_sounds.py
		while (!s.contexts.empty() && frames < 200 && script::step(s, commands, one(file), in)) {
			++frames;
			if (!std::exchange(s.sounds, {}).empty()) {
				flashed.push_back(frames);
			}
		}
		PT_CHECK(frames == 106 && flashed == std::vector<int>({39, 91}));
		std::vector<int> top;
		const std::uint16_t all = script::flashFrames(3, false);
		for (std::uint16_t left = all; left-- > 0;) {
			if (script::flashes(3, false, left)) {
				top.push_back(all - left);
			}
		}
		PT_CHECK(top == std::vector<int>({16, 44, 72, 100, 172}) && !script::flashes(0xFF, true, 1));
		PT_CHECK(script::flashFrames(3, false) == 2 * 62 + 5 * 12 + 3);
	}
	// 198 (tools/harness/script_outfit_spin.py) holds its script 191 frames; the spin turns the player 33 times, down
	// first and down last, and puts on the outfit 84 frames in; it is over at 188.
	{
		Builder f(1);
		f.entry(0);
		f.op(outfitSpin).op(cmd::end);
		const Blob file = f.done();
		const script::Input in;
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK((s.outfitSpin == script::OutfitSpin{0}) && !s.contestOutfit && !script::outfitSpinFacing(*s.outfitSpin));
		int frames = 1, turns = 0;
		std::optional<std::uint8_t> facing;
		while (!s.contexts.empty() && frames < 300 && script::step(s, commands, one(file), in)) {
			++frames;
			if (s.outfitSpin) {
				const auto now = script::outfitSpinFacing(*s.outfitSpin);
				turns += now != facing;
				facing = now;
				PT_CHECK(s.contestOutfit == (s.outfitSpin->elapsed >= script::kOutfitLookFrame));
				if (frames == 100) {
					PT_CHECK(script::load(script::save(s)) == s);
				}
			}
		}
		PT_CHECK(frames == 1 + script::kOutfitSpinHold && !s.outfitSpin && s.contestOutfit);
		PT_CHECK(turns == 32 && facing == std::uint8_t{3});  // the last turn, back to down, ends the spin
		PT_CHECK(script::outfitSpinFacing(script::OutfitSpin{script::kOutfitSpinFrames}) == std::uint8_t{1});
		PT_CHECK(script::outfitSpinFacing(script::OutfitSpin{2}) == std::uint8_t{1});
	}
	// 257 opens the stage and waits until it is closed; with no contest it stops the script.
	{
		Builder f(1);
		f.entry(0);
		f.op(runContest).op(cmd::end);
		const Blob file = f.done();
		const script::Input in;
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && !script::step(s, commands, one(file), in));
		script::ScriptState t;
		t.contest = script::ScriptState::Contest{};
		t.contest->places = std::array<std::uint8_t, 4>{1, 0, 2, 3};
		PT_CHECK(script::start(t, one(file), {0, 0, 0}) && script::step(t, commands, one(file), in));
		PT_CHECK(t.screen == script::Screen::ContestStage && !t.contest->places && !t.contexts.empty());
		PT_CHECK(script::load(script::save(t)) == t);
		PT_CHECK(script::step(t, commands, one(file), in) && !t.contexts.empty());
		t.contest->places = std::array<std::uint8_t, 4>{1, 0, 2, 3};
		t.screen.reset();
		PT_CHECK(script::step(t, commands, one(file), in) && t.contexts.empty());
	}
	// The reads after the stage (tools/harness/script_contest_results.py), with the places poked as the stage leaves
	// them: record 2 first, the player third.
	{
		std::vector<script::ComputerEntrant> table(3, script::ComputerEntrant{.nickname = 7, .trainer = 9, .flags = 0x8});
		Builder f(1);
		f.entry(0);
		f.op(contestPlace).u16(0x8000).op(winnerEntrant).u16(0x8001).op(contestPrize).u16(0x8002);
		f.op(playerLost).u16(0x8003).op(winnerName).u16(0).op(winnerPokemonName).u16(1).op(contestRibbonWord).u16(2);
		f.op(hasContestRibbon).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.contestEntrants = table;
		std::vector<std::uint16_t> fields(0x40, 0);
		const std::uint16_t ribbon = 0x21 + 4 * 1 + 2;  // category 1, rank 2
		fields[ribbon] = 0x7B + 4 * 1 + 2;
		in.ribbonFields = fields;
		const auto bit = script::ribbonBit(fields[ribbon]);
		PT_CHECK(bit.has_value());
		std::vector<std::array<std::uint32_t, 3>> ribbons(1);
		ribbons[0][bit->run] = 1u << bit->bit;
		in.partyRibbons = ribbons;
		const auto played = [&](std::array<std::uint8_t, 4> places) {
			script::ScriptState s;
			s.contest = script::ScriptState::Contest{.rank = 2, .category = 1, .entrants = {0, 1, 2}, .places = places};
			const bool ran = script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in);
			return std::pair{ran, s};
		};
		auto [ran, s] = played({2, 1, 0, 3});
		PT_CHECK(ran && script::variable(s, 0x8000) == 2 && script::variable(s, 0x8001) == 1);
		PT_CHECK(script::variable(s, 0x8002) == 0xFFFF && script::variable(s, 0x8003) == 1);
		PT_CHECK(s.buffers[0] == script::Text::ContestName && s.bufferValues[0] == 9 && s.bufferValues[1] == 7);
		PT_CHECK(s.buffers[2] == script::Text::RibbonName && s.bufferValues[2] == ribbon && script::variable(s, 0x8004) == 1);
		auto [won, w] = played({0, 1, 2, 3});
		PT_CHECK(won && script::variable(w, 0x8001) == 3 && script::variable(w, 0x8002) == 0x48 + 5 * 2 + 2);
		PT_CHECK(script::variable(w, 0x8003) == 0 && w.buffers[0] == script::Text::PlayerName);
		// Before the stage there are no places, and the reads stop.
		script::ScriptState before;
		before.contest = script::ScriptState::Contest{};
		PT_CHECK(script::start(before, one(file), {0, 0, 0}) && !script::step(before, commands, one(file), in));
	}
	// 625 opens the naming screen for the stone's word and holds until it closes, its variable then 0 for a word
	// written or 1 for none; 626 buffers the word; 819 sets the field's music volume (tools/harness/script_stone_word.py).
	// Without a save's word both stop the script; a volume past 127 is refused.
	for (const bool written : {true, false}) {
		Builder f(1);
		f.entry(0);
		f.op(nameStoneWord).u16(0x800C).op(bufferStoneWord).u8(1).op(setMusicVolume).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		s.stoneWord = script::StoneWord{};
		PT_CHECK(script::setVariable(s, 0x8004, 40) && script::setVariable(s, 0x800C, 7));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK((s.naming == script::Naming{.stoneWord = true}) && s.contexts.size() == 1);
		PT_CHECK(script::load(script::save(s)) == s);
		PT_CHECK(script::nameChosen(s, written).has_value());
		s.stoneWord->front() = 0x12B;
		PT_CHECK(script::load(script::save(s)) == s);
		int frames = 0;
		while (frames < 400 && !s.contexts.empty()) {
			PT_CHECK(script::step(s, commands, one(file)));
			++frames;
		}
		PT_CHECK(frames == (written ? script::kNameWrittenFrames : script::kNameKeptFrames) && !s.naming);
		PT_CHECK(script::variable(s, 0x800C) == (written ? script::kNameWritten : script::kNameKept));
		PT_CHECK(s.buffers[1] == script::Text::StoneWordText && s.fieldVolume == 40);
		PT_CHECK(script::load(script::save(s)) == s);

		script::ScriptState none;
		PT_CHECK(script::start(none, one(file), {0, 0, 0}) && !script::step(none, commands, one(file)));
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(setMusicVolume).u16(128).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && !script::step(s, commands, one(file)));
		script::ScriptState loud;
		loud.fieldVolume = 128;
		PT_CHECK(!script::load(script::save(loud)));
	}
	// 617 shakes a person's sprite: a step every other frame from the next, sin(angle) times the sizes, and the script
	// goes on in the last step's frame, 63 frames after Snowpoint Temple's 617 0 8 90 3 0
	// (tools/harness/script_person_shake.py). Endless or unmeasured speeds are refused.
	{
		Builder f(1);
		f.entry(0);
		f.op(shakePerson).u16(0).u16(8).u16(90).u16(3).u16(0).op(setMusicVolume).u16(5).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK((s.personShake == script::PersonShake{0, 8, 90, 3, 0}) && s.fieldVolume == script::fullVolume);
		std::vector<std::int32_t> xs;
		int frames = 0;
		while (frames < 200 && s.fieldVolume != 5) {
			PT_CHECK(script::step(s, commands, one(file)));
			++frames;
			if (s.personShake && s.personShake->elapsed % 2 == 1) {
				xs.push_back(script::shakeOffset(*s.personShake)[0] / 4096);
			}
			if (frames == 20) {
				PT_CHECK(script::load(script::save(s)) == s);
			}
		}
		std::vector<std::int32_t> want;
		for (int i = 0; i < 31; ++i) {
			want.push_back(std::array{0, 3, 0, -3}[static_cast<std::size_t>(i % 4)]);
		}
		PT_CHECK(frames == 63 && !s.personShake && xs == want);
		const script::PersonShake slow{0, 2, 45, 4, 2, 3};
		PT_CHECK((script::shakeOffset(slow) == std::array<std::int32_t, 2>{2896 * 4, 2896 * 2}));
		PT_CHECK(script::shakeFrames(slow) == 31);
		for (const std::uint16_t speed : {std::uint16_t{0}, std::uint16_t{30}}) {
			Builder g(1);
			g.entry(0);
			g.op(shakePerson).u16(0).u16(1).u16(speed).u16(3).u16(0).op(cmd::end);
			const Blob bad = g.done();
			script::ScriptState t;
			PT_CHECK(script::start(t, one(bad), {0, 0, 0}) && !script::step(t, commands, one(bad)));
		}
	}
	// 770: forms 1-5 of Rotom that are not eggs, from the party (with 772's forms), the Day Care and the boxes
	// (tools/harness/script_rotom_owned.py); refused without any of the three.
	{
		Builder f(1);
		f.entry(0);
		f.op(ownedRotomForms).u16(0x4080).u16(0x4081).u16(0x4082).u16(0x4083).u16(0x4084).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387, 479, 0};
		in.partyForms = std::vector<std::uint8_t>{1, 2, 5};  // a Turtwig's form and an egg's do not count
		std::array<std::optional<script::DayCareMember>, script::kDayCareSlots> care{};
		care[1] = script::DayCareMember{.species = 479, .form = 4};
		in.dayCare = care;
		std::vector<std::optional<script::BoxMember>> boxes(script::kBoxSlots);
		boxes.back() = script::BoxMember{.species = 479, .form = 3};
		boxes.front() = script::BoxMember{.egg = true, .species = 479, .form = 1};
		in.boxMembers = boxes;
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x4080, 7));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		std::vector<std::uint16_t> got;
		for (std::uint16_t v = 0x4080; v <= 0x4084; ++v) {
			got.push_back(script::variable(s, v).value_or(0xEEEE));
		}
		PT_CHECK((got == std::vector<std::uint16_t>{0, 1, 1, 1, 0}));
		script::Input none = in;
		none.boxMembers.reset();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(file), {0, 0, 0}) && !script::step(t, commands, one(file), none));
	}
	// 295-298 on tree 1 with rules of the test's own: bare, slathered, met as 297's battle, bare again.
	{
		Builder f(1);
		f.entry(0);
		f.op(honeyTreeState).u16(0x8000).op(slatherHoney).op(honeyTreeState).u16(0x8001).op(honeyTreeBattle);
		f.op(honeyTreeState).u16(0x8002).op(stillHoneyTree).op(cmd::end);
		const Blob file = f.done();
		constexpr std::uint32_t kSeed = 5, kSlathered = 6, kMet = 7;
		script::Input in;
		in.zone = 9;
		in.fieldSeed = kSeed;
		in.honey = script::HoneyInput{
			.tree = 1,
			.look = [](const formats::HoneyTree &t) { return static_cast<std::uint8_t>(t.minutes == 0 ? 1 : 2); },
			.slather =
				[](formats::Honey &honey, std::uint32_t &field) {
					PT_CHECK(field == kSeed);
					honey.trees[1] = {.minutes = 90, .slot = 3, .list = 2, .group = 3, .shake = 1};
					honey.last = 1;
					field = kSlathered;
				},
			.meet = [](const formats::HoneyTree &t, std::uint32_t &field) -> rom::Result<script::HoneyMet> {
				PT_CHECK(field == kSlathered && t.slot == 3 && t.list == 2);
				field = kMet;
				return script::HoneyMet{265, 12};
			}};
		const std::vector<std::uint32_t> caps(script::kRecordCount, script::kWideCap);
		in.recordCaps = caps;
		script::ScriptState s;
		s.honey.last = 7;
		formats::Honey want;
		want.trees[1] = {.minutes = 0, .slot = 3, .list = 2, .group = 3, .shake = 1};
		want.last = 1;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 1 && script::variable(s, 0x8001) == 2 && s.honey == want);
		PT_CHECK(s.battle && s.battle->wildSpecies == 265 && s.battle->wildLevel == 12 && s.fieldSeed == kMet);
		PT_CHECK(s.records[7] == 1);
		auto back = script::load(script::save(s));
		PT_CHECK(back && *back == s);
		// 298's mark is kept with the state, and 297 takes it off.
		s.battle.reset();
		s.battleResult = script::battleEnd::kWon;
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty() && s.stillTree == 1);
		back = script::load(script::save(s));
		PT_CHECK(back && *back == s);
		s.honey = {}, s.fieldSeed = kSeed;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in) && !s.stillTree);
		s.stillTree = static_cast<std::uint8_t>(s.honey.trees.size());
		PT_CHECK(!script::load(script::save(s)));
		script::Input elsewhere = in;
		elsewhere.honey.reset();  // no tree: the game stops
		script::ScriptState t;
		PT_CHECK(script::start(t, one(file), {0, 0, 0}) && !script::step(t, commands, one(file), elsewhere));
	}
}
