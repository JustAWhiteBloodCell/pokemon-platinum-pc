// The TV set, 565, and its timetable (script_test.cpp runs them; docs/re/script-commands/500-599.md, Command 565).

#include "script/tv.h"
#include "script_test_parts.h"

namespace {

// A timetable with programme 1 + (slot mod 9) in each slot and programme p in group 1 + (p - 1) / 2.
std::pair<std::vector<std::uint8_t>, std::vector<std::uint8_t>> timetableBytes() {
	std::vector<std::uint8_t> table(script::tv::kQuarters * script::tv::kDays + 203);  // the member's tail of 0s
	for (std::size_t i = 0; i < script::tv::kQuarters * script::tv::kDays; ++i) {
		table[i] = static_cast<std::uint8_t>(1 + i % script::tv::kProgrammes);
	}
	std::vector<std::uint8_t> programmes(script::tv::kProgrammes * script::tv::kProgrammeBytes);
	for (std::size_t p = 0; p < script::tv::kProgrammes; ++p) {
		programmes[p * script::tv::kProgrammeBytes] = static_cast<std::uint8_t>(1 + p / 2);
	}
	return {table, programmes};
}

}  // namespace

void tvSet() {
	// The timetable: Monday 05:00 is slot 0, Sunday 04:45 the last; short members and bad numbers are refused.
	{
		auto [table, programmes] = timetableBytes();
		auto t = script::tv::read(table, programmes);
		PT_CHECK(t.has_value() && t->programme[0] == 1 && t->group[8] == 5);
		PT_CHECK(script::tv::slotAt(1, 5, 0) == 0 && script::tv::slotAt(0, 4, 50) == 671);
		PT_CHECK(script::tv::slotAt(3, 13, 20) == 33 * 7 + 2);
		PT_CHECK(!script::tv::read(std::span(table).first(671), programmes));
		PT_CHECK(!script::tv::read(table, std::span(programmes).first(107)));
		table[5] = 10;
		PT_CHECK(!script::tv::read(table, programmes));
		table[5] = 1;
		programmes[0] = 0;
		PT_CHECK(!script::tv::read(table, programmes));
	}
	const auto commands = script::Commands::engine();
	const std::array<std::uint32_t, script::kMainDraws> draws{7, 8, 9, 10};
	const auto tvAt = [&](std::uint8_t programme, std::uint8_t group, std::uint16_t slot, std::uint8_t hour) {
		script::Input in;
		in.tv = script::Input::TvNow{programme, group, slot};
		in.hour = hour;
		in.badges = 0;
		in.regionalSeen = 0;
		in.mainDraws = draws;
		return in;
	};
	// Programme 5 (group 2) at 13:00, nothing shown: mode 0 gives 2; mode 1 K 0 the day's greeting, K 3 "nothing
	// left"; mode 6 0 (no records); mode 2 marks it watched, and mode 0 then gives 0; mode 4 takes one draw and
	// picks among the five lines always allowed (tools/harness/script_tv.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(tvSetOp).u16(0).u16(0x8000);
		f.op(tvSetOp).u16(1).u16(0).u16(0x8001).u16(0x8002);
		f.op(tvSetOp).u16(6).u16(0x8003);
		f.op(tvSetOp).u16(1).u16(3).u16(0x8004).u16(0x8005);
		f.op(tvSetOp).u16(2);
		f.op(tvSetOp).u16(0).u16(0x8006);
		f.op(tvSetOp).u16(4).u16(0x8007).u16(0x8008);
		f.op(cmd::end);
		const Blob tf = f.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(tf), {0, 0, 0}) && script::step(e, commands, one(tf), tvAt(5, 2, 40, 13)));
		const auto v = [&](std::uint16_t id) { return script::variable(e, id).value_or(0xFFFF); };
		PT_CHECK(v(0x8000) == 2 && v(0x8001) == 622 && v(0x8002) == 7 * 4 + 1 && v(0x8003) == 0);
		PT_CHECK(v(0x8004) == 622 && v(0x8005) == 7 * 4 + 6 && v(0x8006) == 0);
		PT_CHECK(v(0x8007) == 623 && v(0x8008) == 7 % 5 && e.mainDraws == 1 && e.tvWatched && e.tvSlot == 40);
		PT_CHECK(script::load(script::save(e)) == e);
	}
	// A new slot clears the watched mark; the greeting by the hour: 0 at 4-9, 1 at 10-16, 2 else.
	for (const auto &[hour, line] : {std::pair{4, 0}, {9, 0}, {10, 1}, {16, 1}, {17, 2}, {3, 2}}) {
		Builder f(1);
		f.entry(0);
		f.op(tvSetOp).u16(0).u16(0x8000);
		f.op(tvSetOp).u16(1).u16(0).u16(0x8001).u16(0x8002);
		f.op(cmd::end);
		const Blob tf = f.done();
		script::ScriptState e;
		e.tvSlot = 3;
		e.tvWatched = true;
		const auto in = tvAt(9, 5, 4, static_cast<std::uint8_t>(hour));
		PT_CHECK(script::start(e, one(tf), {0, 0, 0}) && script::step(e, commands, one(tf), in));
		PT_CHECK(script::variable(e, 0x8000) == 2 && script::variable(e, 0x8002) == 7 * 8 + line && e.tvSlot == 4);
	}
	// Mode 6 in a programme whose items need no records, mode 3, mode 5 and no clock are refused by name.
	for (const auto &[mode, group, clock] : {std::tuple{6, 4, true}, {3, 2, true}, {5, 2, true}, {0, 2, false}}) {
		Builder f(1);
		f.entry(0);
		f.op(tvSetOp).u16(static_cast<std::uint16_t>(mode)).u16(0x8000).u16(0x8001).u16(0x8002);
		f.op(cmd::end);
		const Blob tf = f.done();
		script::ScriptState e;
		auto in = tvAt(7, static_cast<std::uint8_t>(group), 0, 12);
		if (!clock) {
			in.tv.reset();
		}
		PT_CHECK(script::start(e, one(tf), {0, 0, 0}) && !script::step(e, commands, one(tf), in));
	}
}
