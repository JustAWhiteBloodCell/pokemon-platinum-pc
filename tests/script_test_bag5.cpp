// The save on scripts built here, part 5: the group records of 541 (script_test.cpp runs them;
// docs/design/script-runner.md).

#include "script_test_parts.h"

// 541's modes (tools/harness/script_group_records.py): 0 whether a record is in use, 1 whether it is record 1, 2 and 3
// its names in a buffer, 4 the name entry, 5 record 1 a copy, 6 record 0 made from the player; past 6 nothing.
void bag5() {
	const auto commands = script::Commands::engine();
	script::GroupRecord full;
	full.group = {0x12C, 0x12D, 0xFFFF};
	full.leader = {0x130, 0xFFFF};
	full.gender = 1;
	full.version = 2;
	full.id = 0x12345678;
	full.word = 0x9ABCDEF0;
	const auto ran = [&](const std::vector<std::uint16_t> &halves, script::GroupRecords records,
						 const script::Input &input = {}) {
		Builder f(1);
		f.entry(0);
		f.op(groups);
		for (const std::uint16_t h : halves) {
			f.u16(h);
		}
		f.op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		s.groups = records;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		const bool done = script::step(s, commands, one(file), input).has_value();
		return std::pair{done, s};
	};
	const script::GroupRecords fresh = script::newGroupRecords();
	{
		auto withFull = fresh;
		withFull[2] = full;
		auto groupOnly = fresh;
		groupOnly[2].group[0] = 0x12C;
		PT_CHECK(*script::variable(ran({0, 2, 0x8004}, withFull).second, 0x8004) == 1);
		PT_CHECK(*script::variable(ran({0, 2, 0x8004}, fresh).second, 0x8004) == 0);
		PT_CHECK(*script::variable(ran({0, 2, 0x8004}, groupOnly).second, 0x8004) == 0);
		PT_CHECK(!ran({0, 6, 0x8004}, fresh).first);  // record 6 is past the six
	}
	{
		auto same = fresh;
		same[1] = same[3] = full;
		same[3].word = 0;  // not compared
		PT_CHECK(*script::variable(ran({1, 3, 0x8004}, same).second, 0x8004) == 1);
		same[3].id = 0x12345679;
		PT_CHECK(*script::variable(ran({1, 3, 0x8004}, same).second, 0x8004) == 0);
	}
	{
		auto named = fresh;
		named[2] = full;
		const auto [done, s] = ran({2, 2, 1}, named);
		PT_CHECK(done && s.buffers[1] == script::Text::GroupName && s.bufferValues[1] == 2);
		const auto [done3, s3] = ran({3, 2, 7}, named);
		PT_CHECK(done3 && s3.buffers[7] == script::Text::GroupLeader && s3.bufferValues[7] == 2);
		PT_CHECK(script::load(script::save(s3)) == s3);  // the last text kind loads
		PT_CHECK(!ran({2, 2, script::bufferCount}, named).first);
	}
	{
		auto join = fresh;
		join[4] = full;
		const auto [done, s] = ran({5, 4}, join);
		PT_CHECK(done && (*s.groups)[1] == full && (*s.groups)[4] == full);
	}
	{
		script::Input in;
		in.playerName = script::GroupText{0x12B, 0x12B, 0xFFFF};
		in.groupId = 0xDDF34A5C;
		auto made = fresh;
		made[0].group[0] = 0x12C;
		const auto [done, s] = ran({6}, made, in);
		const script::GroupRecord &own = (*s.groups)[0];
		PT_CHECK(done && own.leader == *in.playerName && own.group[0] == 0x12C && own.version == 2 &&
				 own.id == 0xDDF34A5C && own.word == 0x9C4B924D && (*s.groups)[1] == own);
		PT_CHECK(!ran({6}, made).first);  // no name or draw given
	}
	{
		const auto [done, s] = ran({7}, fresh);
		PT_CHECK(done && s.groups == fresh);  // past the last mode: nothing
		Builder f(1);
		f.entry(0);
		f.op(groups).u16(0).u16(0).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState none;
		PT_CHECK(script::start(none, one(file), {0, 0, 0}) && !script::step(none, commands, one(file), {}));
	}
	// Mode 4: 1 until named; a name a record has gives 2 and keeps record 0; a new one gives 0 and is record 0's.
	{
		auto taken = fresh;
		taken[2] = full;
		const script::GroupText fresher{0x140, 0xFFFF};
		for (const auto &[name, want] : {std::pair{std::optional<script::GroupText>{}, 1},
										 std::pair{std::optional<script::GroupText>{full.group}, 2},
										 std::pair{std::optional<script::GroupText>{fresher}, 0}}) {
			Builder f(1);
			f.entry(0);
			f.op(groups).u16(4).u16(0x8004).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			s.groups = taken;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
			PT_CHECK(s.screen == script::Screen::GroupName && *script::variable(s, 0x8004) == 1);
			PT_CHECK(script::load(script::save(s)) == s);
			PT_CHECK(script::groupNamed(s, name) && !s.screen);
			PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
			PT_CHECK(*script::variable(s, 0x8004) == want);
			PT_CHECK((*s.groups)[0].group == (want == 0 ? fresher : taken[0].group));
		}
		script::ScriptState closed;
		PT_CHECK(!script::groupNamed(closed, std::nullopt));
	}
	// 289 and 291 (tools/harness/script_dex_rating.py): the caught count, and the ratings by the regional seen count
	// (mode 0) and the rated caught count (any other mode), the gender and flag 0x9BA as the harness's cases.
	{
		const auto rated = [&](std::uint8_t mode, std::uint16_t count, std::uint8_t gender, bool flag) -> std::optional<std::uint16_t> {
			Builder f(1);
			f.entry(0);
			f.op(dexRating).u8(mode).u16(0x8004).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			s.gender = gender;
			PT_CHECK(script::setFlag(s, 0x9BA, flag));
			script::Input in;
			in.regionalSeen = count;
			in.ratedCaught = count;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}));
			if (!script::step(s, commands, one(file), in) || !s.contexts.empty()) {
				return std::nullopt;
			}
			return *script::variable(s, 0x8004);
		};
		PT_CHECK(rated(0, 15, 0, false) == 6 && rated(0, 16, 0, false) == 7 && rated(0, 209, 0, false) == 17);
		PT_CHECK(rated(0, 210, 0, false) == 5 && rated(0, 210, 1, true) == 4);
		PT_CHECK(rated(1, 0, 0, false) == 22 && rated(1, 39, 0, false) == 22 && rated(1, 40, 0, false) == 23);
		PT_CHECK(rated(1, 410, 0, false) == 34 && rated(1, 410, 1, false) == 35);
		PT_CHECK(rated(7, 482, 0, false) == 41 && rated(1, 482, 1, false) == 42);
		Builder f(1);
		f.entry(0);
		f.op(caughtCount).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		script::Input in;
		in.caught = 493;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(*script::variable(s, 0x8004) == 493);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(file), {0, 0, 0}) && !script::step(none, commands, one(file), {}));
	}
	// 520 and 521 (tools/harness/script_picture_window.py): the picture and the species seen, the script on 7 frames
	// later; 521 closes it and goes on at the next frame; a saved state keeps the window; bad operands fail.
	{
		Builder f(1);
		f.entry(0);
		f.op(showPicture).u16(488).u16(1).op(closePicture).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK((s.picture == script::SpeciesPicture{488, 1}) && s.seenSpecies == std::vector<std::uint16_t>{488});
		PT_CHECK(script::load(script::save(s)) == s);
		int frames = 1;
		while (s.picture && frames < 20) {
			PT_CHECK(script::step(s, commands, one(file)));
			++frames;
		}
		PT_CHECK(frames == 8 && !s.picture && !s.contexts.empty());
		PT_CHECK(script::step(s, commands, one(file)) && s.contexts.empty());
		for (const auto &[species, gender] : {std::pair{0, 0}, std::pair{494, 0}, std::pair{481, 3}}) {
			Builder b(1);
			b.entry(0);
			b.op(showPicture).u16(static_cast<std::uint16_t>(species)).u16(static_cast<std::uint16_t>(gender));
			const Blob bad = b.done();
			script::ScriptState t;
			PT_CHECK(script::start(t, one(bad), {0, 0, 0}) && !script::step(t, commands, one(bad)));
		}
		Builder b(1);
		b.entry(0);
		b.op(closePicture);
		const Blob shut = b.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(shut), {0, 0, 0}) && !script::step(t, commands, one(shut)));
	}
	// 131 (tools/harness/script_store_add.py): the low byte of A queued for the store while a byte is free, the answer
	// 1, else 0; a byte of 0 queues nothing; 133 then sees the queued bytes; a saved state keeps them; no save fails.
	{
		Builder f(1);
		f.entry(0);
		f.op(storeAdd).u16(0x1234).u16(0x777).u16(0x8004);
		f.op(storeAdd).u16(0x100).u16(0).u16(0x8005);
		f.op(storeRoom).u16(0).u16(0).u16(0x8006);
		f.op(storeAdd).u16(5).u16(0).u16(0x8007);
		f.op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.storeFree = 1;
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(s.storeAdds == std::vector<std::uint8_t>{0x34} && script::variable(s, 0x8004) == 1 &&
				 script::variable(s, 0x8005) == 0 && script::variable(s, 0x8006) == 0 && script::variable(s, 0x8007) == 0);
		PT_CHECK(script::load(script::save(s)) == s);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(file), {0, 0, 0}) && !script::step(none, commands, one(file), {}));
	}
	// 112 (tools/harness/script_take_money.py): four bytes, never a variable, taken from the money down to 0; 113
	// then sees what it took; no money given fails.
	{
		const auto taken = [&](std::uint32_t money, std::uint32_t amount) -> std::optional<std::uint32_t> {
			Builder f(1);
			f.entry(0);
			f.op(takeMoneyRaw).u16(static_cast<std::uint16_t>(amount)).u16(static_cast<std::uint16_t>(amount >> 16));
			f.op(hasMoney).u16(0x8001).u16(1).u16(0);
			f.op(cmd::end);
			const Blob file = f.done();
			script::Input in;
			in.money = money;
			script::ScriptState s;
			if (!script::start(s, one(file), {0, 0, 0}) || !script::step(s, commands, one(file), in)) {
				return std::nullopt;
			}
			PT_CHECK(script::variable(s, 0x8001) == (money > amount ? 1 : 0));
			return money - s.moneyTaken;
		};
		PT_CHECK(taken(1000, 500) == 500u && taken(499, 500) == 0u && taken(0x5000, 0x4000) == 0x1000u);
		PT_CHECK(taken(0x20000, 0x12345) == 0xDCBBu);
		Builder b(1);
		b.entry(0);
		b.op(takeMoneyRaw).u16(1).u16(0).op(cmd::end);
		const Blob bare = b.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(bare), {0, 0, 0}) && !script::step(s, commands, one(bare), {}));
	}
	// 567 (tools/harness/script_interview.py): mode 0 gives bank 0x26D and K + 2, topic 4 the lead's species name in
	// buffer 0; mode 1 writes topic K's record (date, answer, the lead's species for 4) by group 1's rules, uses up a
	// copied topic's byte and adds event 3's points.
	{
		const std::array<std::uint8_t, 4> today{4, 1, 1, 26};
		std::vector<std::uint16_t> points(4, 0);
		points[3] = 30;
		const auto interviewed = [&](const Blob &file, script::ScriptState &s, bool party) {
			script::Input in;
			in.date = today;
			in.scorePoints = points;
			if (party) {
				in.partySpecies = std::vector<std::uint16_t>{0, 387};
			}
			return script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in);
		};
		Builder w(1);
		w.entry(0);
		w.op(interview).u16(0).u16(4).u16(0x8004).u16(0x8005).op(cmd::end);
		const Blob word = w.done();
		script::ScriptState ws;
		PT_CHECK(interviewed(word, ws, true) && script::variable(ws, 0x8004) == 0x26D && script::variable(ws, 0x8005) == 6);
		PT_CHECK(ws.buffers[0] == script::Text::SpeciesName && ws.bufferValues[0] == 387 && ws.score == 0);
		script::ScriptState noParty;
		PT_CHECK(!interviewed(word, noParty, false));
		Builder a(1);
		a.entry(0);
		a.op(interview).u16(1).u16(4).u16(9).u16(0);
		a.op(interview).u16(1).u16(2).u16(7).u16(0);
		a.op(interview).u16(1).u16(10).u16(5).u16(0);
		a.op(interview).u16(1).u16(1).u16(5).u16(0).op(cmd::end);
		const Blob answers = a.done();
		script::ScriptState as;
		as.kindBytes[0] = 1;
		as.group1[3] = script::Record{15, 1};
		PT_CHECK(interviewed(answers, as, true));
		PT_CHECK(as.group1[0].kind == 4 && as.group1[0].value == 387 && as.group1[0].answer == 9 && as.group1[0].date == today);
		PT_CHECK(as.group1[1].kind == 2 && as.group1[1].answer == 7 && as.kindBytes[0] == 0);
		PT_CHECK(as.group1[2].kind == 10 && as.group1[2].answer == 5 && as.score == 120);
		PT_CHECK(script::load(script::save(as)) == as);
		// Full: nothing written, unless an entry is at count 3; the same topic at count 3 is written again.
		Builder f(1);
		f.entry(0);
		f.op(interview).u16(1).u16(10).u16(5).u16(0).op(cmd::end);
		const Blob one10 = f.done();
		script::ScriptState packed;
		packed.group1 = {script::Record{15, 1}, script::Record{16, 1}, script::Record{17, 1}, script::Record{18, 1}};
		const auto was = packed.group1;
		PT_CHECK(interviewed(one10, packed, false) && packed.group1 == was && packed.score == 30);
		script::ScriptState renew;
		renew.group1 = {script::Record{15, 1}, script::Record{16, 3}, script::Record{17, 1}, script::Record{18, 1}};
		PT_CHECK(interviewed(one10, renew, false) && renew.group1[1].kind == 10 && renew.group1[1].count == 0);
		script::ScriptState same;
		same.group1[2] = script::Record{10, 1};
		PT_CHECK(interviewed(one10, same, false) && same.group1[2].answer == 0 && same.group1[0].kind == 0);
	}
	// 507 (tools/harness/script_bank_message.py): bank and number from values, the number a full u16; the script waits
	// for the message as 44 does.
	{
		Builder f(1);
		f.entry(0);
		f.op(setNumber).u16(0x8004).u16(621);
		f.op(showBankMessage).u16(0x8004).u16(300).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK((s.message == script::Message{621, 300}) && s.windowOpen && !s.contexts.empty());
	}
	// 579 (tools/harness/script_phrase_word.py): A emptied, R 0, the screen open and the script waiting; a word chosen
	// gives R 1 and A the word, a cancel leaves them; 580's close refuses 579's screen.
	{
		Builder f(1);
		f.entry(0);
		f.op(phraseWord).u16(0).u16(0x800C).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		for (const std::optional<std::uint16_t> chosen : {std::optional<std::uint16_t>{1234}, std::optional<std::uint16_t>{}}) {
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::setVariable(s, 0x800C, 7));
			PT_CHECK(script::step(s, commands, one(file)) && s.screen == script::Screen::PhraseWord);
			PT_CHECK(script::variable(s, 0x8004) == 0xFFFF && script::variable(s, 0x800C) == 0);
			PT_CHECK(script::load(script::save(s)) == s && !script::phraseWordsChosen(s, std::nullopt));
			PT_CHECK(script::phraseWordChosen(s, chosen) && !s.screen);
			PT_CHECK(script::variable(s, 0x8004) == chosen.value_or(0xFFFF) && script::variable(s, 0x800C) == (chosen ? 1 : 0));
		}
	}
	// 793 (tools/harness/script_giratina_battle.py): 701's battle with the foe in the Origin form, kept in a saved
	// state. 488 (script_small_reads.py): 1 at 210 regional species seen. 631: variable 0x4041.
	{
		Builder f(1);
		f.entry(0);
		f.op(originBattle).u16(487).u16(0x12F).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK(s.battle && s.battle->wildSpecies == 487 && s.battle->wildLevel == 47 &&
				 s.battle->wildForm == script::kOriginForm);
		PT_CHECK(script::load(script::save(s)) == s);
		Builder r(1);
		r.entry(0);
		r.op(regionalComplete).u16(0x8004).op(dailyNumber).u16(0x8005).op(cmd::end);
		const Blob reads = r.done();
		for (const auto &[seen, complete] : {std::pair{209, 0}, std::pair{210, 1}}) {
			script::ScriptState t;
			script::Input in;
			in.regionalSeen = static_cast<std::uint16_t>(seen);
			PT_CHECK(script::start(t, one(reads), {0, 0, 0}) && script::setVariable(t, 0x4041, 1234));
			PT_CHECK(script::step(t, commands, one(reads), in));
			PT_CHECK(script::variable(t, 0x8004) == complete && script::variable(t, 0x8005) == 1234);
		}
	}
	// 823 and 737 (tools/harness/script_small_reads.py): Manaphy's seen bit, or a 794 this step; the table's entry by
	// a variable, and past the table a failure.
	{
		Builder f(1);
		f.entry(0);
		f.op(speciesSeen).u16(490).u16(0x8004).op(speciesSeen).u16(1).u16(0x8005);
		f.op(markSeen).u16(1).op(speciesSeen).u16(1).u16(0x8006).op(cmd::end);
		const Blob file = f.done();
		std::array<std::uint8_t, script::kDexBytes> bits{};
		bits[(490 - 1) / 8] = static_cast<std::uint8_t>(1u << ((490 - 1) % 8));
		script::Input in;
		in.dexSeen = bits;
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8004) == 1 && script::variable(s, 0x8005) == 0);
		for (int i = 0; i < 3 && !s.contexts.empty(); ++i) {
			PT_CHECK(script::step(s, commands, one(file), in));
		}
		PT_CHECK(script::variable(s, 0x8006) == 1);
		const std::array<std::uint16_t, 12> table{176, 175, 177, 178, 179, 180, 181, 182, 183, 11, 7, 10};
		Builder t(1);
		t.entry(0);
		t.op(strollEntry).u16(0x40AB).u16(0x8004).op(strollEntry).u16(12).u16(0x8005).op(cmd::end);
		const Blob tf = t.done();
		script::Input ti;
		ti.strollTable = table;
		script::ScriptState ts;
		PT_CHECK(script::start(ts, one(tf), {0, 0, 0}) && script::setVariable(ts, 0x40AB, 3));
		PT_CHECK(!script::step(ts, commands, one(tf), ti) && script::variable(ts, 0x8004) == 178);
	}
	// 830, 736, 632 and 788 (tools/harness/script_buffer_goods.py, script_small_reads2.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(bufferGoodsWithArticle).u8(2).u16(0x8004).op(nineOrMore).u16(8).u16(0x8005).op(nineOrMore).u16(9).u16(0x8006);
		f.op(memberLevel).u16(0x8007).u16(1).op(lastBattleEnd).u16(0x8008).op(memberLevel).u16(0x8009).u16(2);
		f.op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.partyLevels = std::vector<std::uint8_t>{23, 0};
		script::ScriptState s;
		s.battleResult = script::battleEnd::kCaught;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::setVariable(s, 0x8004, 9));
		PT_CHECK(script::step(s, commands, one(file), in));
		PT_CHECK(s.buffers[2] == script::Text::GoodsWithArticle && s.bufferValues[2] == 9);
		PT_CHECK(script::variable(s, 0x8005) == 0 && script::variable(s, 0x8006) == 1 && script::variable(s, 0x8007) == 0);
		PT_CHECK(script::variable(s, 0x8008) == script::battleEnd::kCaught && !s.contexts.empty());
		PT_CHECK(!script::step(s, commands, one(file), in));  // slot 2 of a party of 2
	}
	// 453, 366, 530 and 619 (tools/harness/script_small_reads3.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(setPassValue).op(dayCareEgg).u16(0x8004).op(memberNature).u16(0x8005).u16(0);
		f.op(memberNature).u16(0x8006).u16(1).op(memberNature).u16(0x8007).u16(2).op(hasRegis).u16(0x8008);
		f.op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.eggWaiting = true;
		in.dayCare = std::array<std::optional<script::DayCareMember>, script::kDayCareSlots>{};
		in.partyNatures = std::vector<std::uint8_t>{12, 0};
		in.partyHeldSpecies = std::vector<std::uint16_t>{377, 379, 378};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x4035) == 0x8200 && script::variable(s, 0x8004) == 1);
		PT_CHECK(script::variable(s, 0x8005) == 12 && script::variable(s, 0x8006) == 0 && script::variable(s, 0x8007) == 0);
		PT_CHECK(script::variable(s, 0x8008) == 1);
	}
	// 223 and 829 (tools/harness/script_buffer_goods.py), and a buffer past the eight.
	{
		Builder f(1);
		f.entry(0);
		f.op(bufferGoodsName).u8(1).u16(0x8004).op(bufferItemPlural).u8(3).u16(4).op(bufferItemPlural).u8(8).u16(4);
		f.op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::setVariable(s, 0x8004, 9));
		PT_CHECK(!script::step(s, commands, one(file), {}));
		PT_CHECK(s.buffers[1] == script::Text::GoodsName && s.bufferValues[1] == 9);
		PT_CHECK(s.buffers[3] == script::Text::ItemPlural && s.bufferValues[3] == 4);
	}
	// 135 and 143 (tools/harness/script_store_lists.py): an entry while a list has room, then 0 once it is full; a first
	// byte of 0 takes no room.
	{
		Builder f(1);
		f.entry(0);
		f.op(storeListAdd).u16(0x1205).u16(7).u16(0x8004).op(storeListAdd).u16(6).u16(0).u16(0x8005);
		f.op(storePairAdd).u16(0).u16(9).u16(0x8006).op(storePairAdd).u16(4).u16(0x0308).u16(0x8007);
		f.op(storePairAdd).u16(5).u16(1).u16(0x8008).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.storeListsFree = std::array<std::uint8_t, 2>{1, 1};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8004) == 1 && script::variable(s, 0x8005) == 0);
		PT_CHECK(script::variable(s, 0x8006) == 1 && script::variable(s, 0x8007) == 1 && script::variable(s, 0x8008) == 0);
		using script::StoreList;
		PT_CHECK((s.listAdds == std::vector<script::ListAdd>{{StoreList::Second, 5, 0}, {StoreList::Third, 0, 9},
															 {StoreList::Third, 4, 8}}));
		script::Input none;
		script::ScriptState t;
		PT_CHECK(script::start(t, one(file), {0, 0, 0}) && !script::step(t, commands, one(file), none));
		auto back = script::load(script::save(s));
		PT_CHECK(back && back->listAdds == s.listAdds);
	}
	// 224 and 225 (tools/harness/script_buffer_goods.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(bufferTrapName).u8(1).u16(0x8004).op(bufferTreasureName).u8(2).u16(7).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::setVariable(s, 0x8004, 9));
		PT_CHECK(script::step(s, commands, one(file), {}));
		PT_CHECK(s.buffers[1] == script::Text::TrapName && s.bufferValues[1] == 9);
		PT_CHECK(s.buffers[2] == script::Text::TreasureName && s.bufferValues[2] == 7);
	}
	// 783 (tools/harness/script_villa_order.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(villaOrder).u16(16).u16(0x8004).op(villaOrder).u16(14).u16(0x8005).op(villaOrder).u16(13).u16(0x8006);
		f.op(villaOrder).u16(20).u16(0x8007).op(villaOrder).u16(21).u16(0x8008).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		s.records[0x39] = 49;
		s.records[0] = 300000;
		for (const std::size_t r : {0x1Du, 0x3Cu, 0x3Du, 0x3Eu}) {
			s.records[r] = 1;
		}
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::setVariable(s, 0x4052, 2));
		PT_CHECK(script::step(s, commands, one(file), {}));
		PT_CHECK(script::variable(s, 0x8004) == 0 && script::variable(s, 0x8005) == 1 && script::variable(s, 0x8006) == 0);
		PT_CHECK(script::variable(s, 0x8007) == 1 && script::variable(s, 0x8008) == 1);
	}
	// 676 (tools/harness/script_friend_count.py): the count given, and a failure with no save.
	{
		Builder f(1);
		f.entry(0);
		f.op(friendCount).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.friendCount = 3;
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8004) == 3);
		script::ScriptState t;
		PT_CHECK(script::start(t, one(file), {0, 0, 0}) && !script::step(t, commands, one(file), {}));
	}
	// 477 48 and 49 (tools/harness/script_tower_ribbons.py): the Tower's ribbons to the team, a holder skipped.
	{
		struct Case {
			std::uint16_t which;
			std::uint8_t mode, flags;
			std::uint16_t field, first;
		};
		constexpr std::array<Case, 4> kCases{
			{{48, 0, 0x04, 0x1B, 1}, {48, 0, 0x00, 0, 0}, {49, 2, 0x10, 0x1D, 1}, {49, 2, 0x00, 0, 0}}};
		for (const Case &k : kCases) {
			Builder f(1);
			f.entry(0);
			f.op(477).u16(k.which).u16(0).u16(0x8000).op(477).u16(k.which).u16(0).u16(0x8001).op(cmd::end);
			const Blob file = f.done();
			script::Input in;
			std::vector<std::array<std::uint32_t, 3>> party(4);
			party[2][0] = 1u << (0x1B - 25);  // member 2 holds field 0x1B already
			in.partyRibbons = party;
			script::ScriptState s;
			script::TowerWork w;
			w.mode = k.mode;
			w.flags = k.flags;
			w.partySize = script::towerPartySize(k.mode);
			w.slots = {0, 2, 3, script::kNoTowerSlot};
			s.tower = w;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
			PT_CHECK(script::variable(s, 0x8000) == k.first && script::variable(s, 0x8001) == 0);
			std::vector<script::RibbonGiven> want;
			for (std::size_t i = 0; k.field != 0 && i < w.partySize; ++i) {
				if (!(w.slots[i] == 2 && k.field == 0x1B)) {
					want.push_back({w.slots[i], k.field});
				}
			}
			PT_CHECK(s.ribbonsGiven == want);
		}
	}
	// 478 and 510 on the work block: partner 1's member 1, and foe 0's intro (bank 613, 3 × trainer).
	{
		Builder f(1);
		f.entry(0);
		f.op(478).u16(1).u16(1).u16(0x8000).u16(0x8001).op(510).u8(0).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		script::TowerWork w;
		w.partners[1].team[1].species = 467;
		w.partners[1].team[1].moves = {315, 1, 2, 3};
		w.foes[0].trainer = 66;
		s.tower = w;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK(script::variable(s, 0x8000) == 467 && script::variable(s, 0x8001) == 315);
		PT_CHECK(s.message && s.message->bank == 613 && s.message->index == 198);
		script::ScriptState t;
		PT_CHECK(script::start(t, one(file), {0, 0, 0}) && !script::step(t, commands, one(file), {}));
	}
	// 477 1 (tools/harness/script_tower_party.py): whether the party can make a team of N.
	{
		struct Case {
			std::vector<std::uint16_t> species, items;
			std::uint16_t n, answer;
		};
		const std::array<Case, 6> kCases{{{{387, 390, 393}, {17, 17, 0}, 2, 1},
										   {{387, 390, 393}, {17, 17, 0}, 3, 0},
										   {{387, 387, 390}, {17, 0, 17}, 2, 1},
										   {{150, 387}, {0, 0}, 2, 0},
										   {{150, 387}, {0, 0}, 1, 0},
										   {{0, 387}, {0, 0}, 2, 0}}};
		for (const Case &k : kCases) {
			Builder f(1);
			f.entry(0);
			f.op(477).u16(1).u16(k.n).u16(0x8000).op(cmd::end);
			const Blob file = f.done();
			script::Input in;
			in.partySpecies = k.species;
			in.partyHeldItems = k.items;
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
			PT_CHECK(script::variable(s, 0x8000) == k.answer);
		}
	}
	// 477 2 (tools/harness/script_tower_reset.py): the game resets, so the script waits on the reset screen for good.
	{
		Builder f(1);
		f.entry(0);
		f.op(477).u16(2).u16(0).u16(0).op(40).u16(0x8000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(s.screen == script::Screen::Reset);
		for (int frame = 0; frame < 3; ++frame) {
			PT_CHECK(script::step(s, commands, one(file), in));
		}
		PT_CHECK(s.screen == script::Screen::Reset && script::variable(s, 0x8000) == 0);
	}
	// 107 (tools/harness/script_player_shift.py): three values, kept for the field to shift the player and the camera,
	// and kept by a saved state.
	{
		Builder f(1);
		f.entry(0);
		f.op(40).u16(0x8004).u16(0xFFF8).op(107).u16(8).u16(0x8004).u16(3).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), script::Input{}));
		PT_CHECK((s.playerShift == std::array<std::uint16_t, 3>{8, 0xFFF8, 3}));
		auto again = script::load(script::save(s));
		PT_CHECK(again && again->playerShift == s.playerShift);
	}
}
