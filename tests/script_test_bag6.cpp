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
}
