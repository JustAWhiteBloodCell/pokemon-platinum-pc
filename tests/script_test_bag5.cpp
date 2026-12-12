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
}
