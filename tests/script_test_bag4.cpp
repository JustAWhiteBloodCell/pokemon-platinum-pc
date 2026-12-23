// The bag, the party and the save on scripts built here, part 4 (script_test.cpp runs them;
// docs/design/script-runner.md).

#include <numeric>

#include "script/phrase_words.h"
#include "script_test_parts.h"

void bag4() {
	const auto commands = script::Commands::engine();
	const auto single = [&](std::uint16_t command, std::uint16_t item, const script::Input &input) -> std::optional<std::uint32_t> {
		Builder f(1);
		f.entry(0);
		f.op(command).u16(item).u16(0x8000);
		f.op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x4010, 17));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		if (!script::step(s, commands, one(file), input) || !s.contexts.empty()) {
			return std::nullopt;
		}
		return *script::variable(s, 0x8000);
	};
	// 81 stops the field music for whoever plays it, its operand unused, in the same frame
	// (tools/harness/script_quiet.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(stopMusic).u16(0x1234).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK(s.contexts.empty() && s.musicStopped);
	}
	// 438: every hour as tools/harness/script_period.py ran it, in the same frame; it fails with no hour or past 23.
	{
		auto period = [&](std::optional<std::uint8_t> hour) -> std::optional<std::uint16_t> {
			Builder f(1);
			f.entry(0);
			f.op(timeOfDay).u16(0x8004).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}));
			script::Input in;
			in.hour = hour;
			if (!script::step(s, commands, one(file), in) || !s.contexts.empty()) {
				return std::nullopt;
			}
			return *script::variable(s, 0x8004);
		};
		std::vector<std::uint16_t> seen;
		for (std::uint8_t h = 0; h < 24; ++h) {
			seen.push_back(period(h).value_or(99));
		}
		PT_CHECK((seen == std::vector<std::uint16_t>{4, 4, 4, 4, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3}));
		PT_CHECK(!period(std::nullopt) && !period(24));
	}
	// 645: the cases tools/harness/script_warps.py ran, with seeds found the same way; a second 645 in the step draws
	// on from the first; it fails without the player's tile or the generator.
	{
		const auto next = [](std::uint32_t x) { return x * 0x41C64E6Du + 0x6073u; };
		const auto seedFor = [&](bool low) {
			for (std::uint32_t k = 1;; ++k) {
				const auto first = next(k) >> 16, second = next(next(k)) >> 16;
				if ((first % 100 < 25) == low && (low || second % 6 == 2)) {
					return k;
				}
			}
		};
		const std::uint32_t two = seedFor(false), low = seedFor(true);
		struct Asked {
			std::vector<script::WarpChange> changes;
			std::optional<std::uint32_t> seed;
		};
		auto pick = [&](std::uint16_t a, std::uint16_t b, std::array<std::uint16_t, 2> at, std::optional<std::uint32_t> seed,
						int times = 1) -> std::optional<Asked> {
			Builder f(1);
			f.entry(0);
			for (int k = 0; k < times; ++k) {
				f.op(pickWarps).u16(a).u16(b);
			}
			f.op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}));
			script::Input in;
			in.playerAt = at;
			in.fieldSeed = seed;
			if (!script::step(s, commands, one(file), in) || !s.contexts.empty()) {
				return std::nullopt;
			}
			return Asked{s.warpChanges, s.fieldSeed};
		};
		using W = std::vector<script::WarpChange>;
		auto got = pick(0, 0, {11, 1}, two);
		PT_CHECK(got && (got->changes == W{{1, 273}, {2, 273}, {3, 273}}) && got->seed == next(next(two)));
		got = pick(1, 0, {11, 1}, two);
		PT_CHECK(got && got->changes.size() == 3 && got->changes[0].zone == 523);
		got = pick(0, 0, {11, 1}, low);
		PT_CHECK(got && got->changes[0].zone == 269 && got->seed == next(low));
		got = pick(3, 0, {11, 1}, two);
		PT_CHECK(got && got->changes[0].zone == 270 && !got->seed);
		got = pick(0, 30, {11, 1}, two);
		PT_CHECK(got && got->changes[0].zone == 268 && !got->seed);
		got = pick(0, 0, {20, 1}, two);
		PT_CHECK(got && (got->changes == W{{0, 273}, {2, 273}, {3, 273}}));
		got = pick(0, 0, {11, 20}, two);
		PT_CHECK(got && (got->changes == W{{0, 273}, {1, 273}, {3, 273}}));
		got = pick(0, 0, {11, 5}, two);
		PT_CHECK(got && got->changes.size() == 4);
		got = pick(0, 0, {3, 1}, two);
		PT_CHECK(got && (got->changes == W{{0, 273}, {1, 273}, {2, 273}}));
		got = pick(0, 0, {11, 1}, two, 2);
		const std::uint32_t second = next(next(two));
		const std::uint32_t after = (next(second) >> 16) % 100 < 25 ? next(second) : next(next(second));
		PT_CHECK(got && got->changes.size() == 6 && got->seed == after);
		PT_CHECK(!pick(0, 0, {11, 1}, std::nullopt));
	}
	// 484 gives the byte it is given, whole, and goes on at once; it fails without one
	// (tools/harness/script_frontier_byte.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(readFrontierByte).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		for (const std::uint8_t byte : std::array<std::uint8_t, 5>{0, 1, 5, 0x80, 0xFF}) {
			script::ScriptState s;
			script::Input in;
			in.frontierByte = byte;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
			PT_CHECK(s.contexts.empty() && script::variable(s, 0x8004) == byte);
		}
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && !script::step(s, commands, one(file), {}));
	}
	// 480: the cases tools/harness/script_frontier_prize.py ran; it fails without the save's values.
	{
		Builder f(1);
		f.entry(0);
		f.op(rankTowerStreak).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		const auto ranked = [&](std::optional<std::uint16_t> best,
								std::uint16_t marks) -> std::optional<std::uint16_t> {
			script::ScriptState s;
			script::Input in;
			in.towerBest = best;
			in.frontierMarks = marks;
			if (!script::start(s, one(file), {0, 0, 0}) || !script::step(s, commands, one(file), in) ||
				!s.contexts.empty()) {
				return std::nullopt;
			}
			return script::variable(s, 0x8004).value_or(0xFFFF);
		};
		constexpr std::uint16_t a = 1 << 13, b = 1 << 0, c = 1 << 1, d = 1 << 14, e = 1 << 2, f6 = 1 << 3;
		const std::array<std::tuple<std::uint16_t, std::uint16_t, std::uint16_t>, 14> cases{{
				{19, 0, 0}, {20, 0, 1}, {20, d, 4}, {20, a | b | c, 0}, {49, a, 0}, {50, a, 2}, {50, a | e, 5},
				{0xFFFF, a | e, 5}, {99, a | b, 0}, {100, a | b, 3}, {100, a | b | f6, 6}, {100, a | b | c | f6, 0},
				{100, a | b | d | e, 3}, {200, b | c, 1}}};
		for (const auto &[best, marks, want] : cases) {
			PT_CHECK(ranked(best, marks) == want);
		}
		PT_CHECK(!ranked(std::nullopt, 0));
	}
	// 803: 1 once 120 seconds have passed since a stamp of 0, at once (tools/harness/script_clock_passed.py); it fails
	// without the clock.
	{
		Builder f(1);
		f.entry(0);
		f.op(clockPassed).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		const auto passed = [&](std::optional<std::uint64_t> seconds) -> std::optional<std::uint16_t> {
			script::ScriptState s;
			script::Input in;
			in.clockSeconds = seconds;
			if (!script::start(s, one(file), {0, 0, 0}) || !script::step(s, commands, one(file), in) ||
				!s.contexts.empty()) {
				return std::nullopt;
			}
			return script::variable(s, 0x8004).value_or(0xFFFF);
		};
		PT_CHECK(passed(820584411) == 1 && passed(120) == 1 && passed(119) == 0 && passed(0) == 0);
		PT_CHECK(!passed(std::nullopt));
	}
	// 556 gives the Pokédex's gender page and goes on at once (tools/harness/script_dex_genders.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(giveDexGenders).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK(s.contexts.empty() && s.dexGenders && script::load(script::save(s)) == s);
		// 555 the other languages' entries, the same way.
		Builder g(1);
		g.entry(0);
		g.op(giveDexLanguages).op(cmd::end);
		const Blob file555 = g.done();
		script::ScriptState l;
		PT_CHECK(script::start(l, one(file555), {0, 0, 0}) && script::step(l, commands, one(file555), {}));
		PT_CHECK(l.contexts.empty() && l.dexLanguages && !l.dexGenders && script::load(script::save(l)) == l);
	}
	// 709 and 721 (tools/harness/script_frontier_clear.py): the records and bits each clears, going on at once; A 3,
	// and B past 1, are refused.
	{
		const auto cleared = [&](std::vector<std::uint16_t> ops) -> std::optional<script::FrontierClears> {
			Builder f(1);
			f.entry(0);
			f.op(ops[0]);
			for (std::size_t i = 1; i < ops.size(); ++i) {
				f.u16(ops[i]);
			}
			f.op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::setVariable(s, 0x8004, 2));
			if (!script::start(s, one(file), {0, 0, 0}) || !script::step(s, commands, one(file), {})) {
				return std::nullopt;
			}
			PT_CHECK(s.contexts.empty() && script::load(script::save(s)) == s);
			return s.frontierClears;
		};
		const auto records = [](std::vector<int> ids) {
			script::FrontierClears c;
			for (const int id : ids) {
				c.records[static_cast<std::size_t>(id / 8)] |= static_cast<std::uint8_t>(1 << id % 8);
			}
			return c;
		};
		auto factory = records({0x0B, 0x0D});
		factory.factory = 1;
		PT_CHECK(cleared({clearFactoryStreak, 0, 0}) == factory);
		factory = records({0x1F, 0x21});  // A 2 (in 0x8004), B 1: from 0x0A + 16 + 4
		factory.factory = 1 << 6;
		PT_CHECK(cleared({clearFactoryStreak, 0x8004, 1}) == factory);
		auto hall = records({0x2F});
		hall.hall = 2;
		PT_CHECK(cleared({clearHallStreak, 1}) == hall);
		PT_CHECK(!cleared({clearFactoryStreak, 3, 0}) && !cleared({clearFactoryStreak, 0, 2}));
		PT_CHECK(!cleared({clearHallStreak, 3}));
		// 725 and 732: the Castle's last streak and points made 0 and + 5 to + 7 made 1, the Arcade's last streak.
		auto castle = records({0x4F, 0x50});
		for (const int id : {0x53, 0x54, 0x55}) {
			castle.ones[static_cast<std::size_t>(id / 8)] |= static_cast<std::uint8_t>(1 << id % 8);
		}
		castle.castle = 2;
		PT_CHECK(cleared({clearCastleStreak, 1}) == castle);
		auto arcade = records({0x63});
		arcade.arcade = 4;
		PT_CHECK(cleared({clearArcadeStreak, 0x8004}) == arcade);
		PT_CHECK(!cleared({clearCastleStreak, 3}) && !cleared({clearArcadeStreak, 3}));
	}
	// 702: the cases tools/harness/script_stars.py ran, with the saved counts added; it fails without them.
	{
		auto stars = [&](std::vector<std::uint16_t> flags, std::optional<std::uint8_t> saved) -> std::optional<std::uint16_t> {
			Builder f(1);
			f.entry(0);
			f.op(countStars).u16(0x8004).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			for (const std::uint16_t n : flags) {
				PT_CHECK(script::setFlag(s, n, true));
			}
			PT_CHECK(script::start(s, one(file), {0, 0, 0}));
			script::Input in;
			in.savedStars = saved;
			if (!script::step(s, commands, one(file), in) || !s.contexts.empty()) {
				return std::nullopt;
			}
			return *script::variable(s, 0x8004);
		};
		PT_CHECK(stars({}, 0) == 0 && stars({0x964}, 0) == 1 && stars({0x964, 0x96A}, 0) == 2);
		for (std::uint16_t n = 0x968; n <= 0x96C; ++n) {
			PT_CHECK(stars({n}, 0) == 1);
		}
		PT_CHECK(stars({0x968, 0x96C}, 0) == 1 && stars({}, 1) == 1 && stars({0x964, 0x969}, 1) == 3);
		PT_CHECK(stars({0x964, 0x969}, 3) == 5 && !stars({}, std::nullopt) && !stars({}, 4));
	}
	// 568: the cases tools/harness/script_room.py ran.
	{
		auto room = [&](std::uint16_t kind, std::vector<std::pair<std::uint8_t, std::uint8_t>> entries,
						std::uint8_t kindByte = 0, std::uint8_t watch = 0,
						std::optional<std::uint16_t> used = std::nullopt) -> std::optional<std::uint16_t> {
			Builder f(1);
			f.entry(0);
			f.op(recordRoom).u16(kind).u16(0x8004).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			s.kindBytes.fill(kindByte);
			s.watch.given = watch != 0;
			script::Input given;
			given.usedRecords = used;
			for (std::size_t i = 0; i < entries.size(); ++i) {
				s.group1[i].kind = entries[i].first;
				s.group1[i].count = entries[i].second;
			}
			PT_CHECK(script::setVariable(s, 0x8004, 0x77) && script::start(s, one(file), {0, 0, 0}));
			if (!script::step(s, commands, one(file), given)) {
				return std::nullopt;
			}
			PT_CHECK(s.contexts.empty());
			return *script::variable(s, 0x8004);
		};
		PT_CHECK(room(1, {}) == 1u && room(3, {}) == 1u);
		PT_CHECK(room(1, {{1, 0}}) == 0u && room(1, {{1, 1}}) == 0u && room(1, {{1, 3}}) == 1u);
		PT_CHECK(room(1, {{1, 1}, {5, 1}, {5, 1}, {5, 1}}) == 0u && room(1, {{1, 3}, {5, 1}, {5, 1}, {5, 1}}) == 1u);
		PT_CHECK(room(1, {{5, 1}, {5, 1}, {5, 1}, {5, 1}}) == 0u && room(1, {{5, 1}, {5, 1}, {5, 3}, {5, 1}}) == 1u);
		for (const std::uint16_t k : script::kGroup1Kinds) {
			PT_CHECK(room(k, {}, 0) == 0u && room(k, {}, 5) == 5u && room(k, {{static_cast<std::uint8_t>(k), 1}}, 5) == 0u);
		}
		// Kind 6 gives the Pokétch's bit; kind 9 record 0 of section 14 in use, and fails with no save to ask.
		PT_CHECK(room(6, {}, 0, 1) == 1u && room(6, {}, 0, 0) == 0u);
		PT_CHECK(room(6, {{6, 0}}, 0, 1) == 0u);
		PT_CHECK(room(9, {}, 0, 0, 0b101) == 1u && room(9, {}, 0, 0, 0b110) == 0u && room(9, {{9, 0}}, 0, 0, 1) == 0u);
		PT_CHECK(!room(9, {}) && room(9, {{9, 0}}) == 0u && !room(0, {}) && !room(20, {}));
	}
	// 674: 135 or 136 (a value) sets the section 12 mark; other values leave it.
	for (const auto &[v, marks] : {std::pair{135, true}, {136, true}, {0x4010, false}, {134, false}, {137, false}}) {
		Builder f(1);
		f.entry(0);
		f.op(markSection12).u16(static_cast<std::uint16_t>(v));
		f.op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x4010, 3) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty() && s.section12Mark == marks);
	}
	PT_CHECK(single(isPlate, 297, {}) == 0u && single(isPlate, 298, {}) == 1u && single(isPlate, 313, {}) == 1u &&
			 single(isPlate, 314, {}) == 0u);
	PT_CHECK(single(isMachine, 327, {}) == 0u && single(isMachine, 328, {}) == 1u && single(isMachine, 427, {}) == 1u &&
			 single(isMachine, 428, {}) == 0u);
	// Jubilife TV's draw (tools/harness/script_id_lottery.py): 590 reads 0x403C; 591 finds the best match of the last
	// digits in the party, then the boxes, the party's winning a tie; 593 names a box slot.
	{
		using Boxes = std::vector<std::optional<script::BoxMember>>;
		const auto lottery = [&](std::vector<std::uint16_t> species, std::vector<std::uint16_t> ids, Boxes boxes) {
			Builder lb(1);
			lb.entry(0);
			lb.op(setNumber).u16(0x403C).u16(12345).op(lotteryNumber).u16(0x8000);
			lb.op(bestIdMatch).u16(0x8001).u16(0x8002).u16(0x8003).u16(0x8000);
			lb.op(bufferBoxMemberName).u8(0).u16(65).op(cmd::end);
			const Blob lotteryf = lb.done();
			script::Input in;
			in.partySpecies = std::move(species);
			in.partyTrainerIds = std::move(ids);
			in.boxMembers = std::move(boxes);
			script::ScriptState ls;
			const bool ran = script::start(ls, one(lotteryf), {0, 0, 0}) && script::step(ls, commands, one(lotteryf), in) &&
							 ls.contexts.empty();
			std::vector<std::uint16_t> got;
			for (std::uint16_t v = 0x8000; ran && v <= 0x8003; ++v) {
				got.push_back(script::variable(ls, v).value_or(0xEEEE));
			}
			PT_CHECK(!ran || (ls.buffers[0] == script::Text::BoxMemberName && ls.bufferValues[0] == 65));
			return got;
		};
		Boxes boxes(script::kBoxSlots);
		boxes[65] = script::BoxMember{1, false, {}};
		boxes[3] = script::BoxMember{12345, true, {}};  // an egg: not matched
		PT_CHECK((lottery({387, 390}, {345, 2345}, boxes) == std::vector<std::uint16_t>{12345, 1, 4, 0}));
		boxes[65]->trainerId = 12345;
		PT_CHECK((lottery({387, 390}, {11111, 7}, boxes) == std::vector<std::uint16_t>{12345, 65, 5, 1}));
		boxes[65]->trainerId = 50345;
		PT_CHECK((lottery({387, 390}, {345, 7}, boxes) == std::vector<std::uint16_t>{12345, 0, 3, 0}));
		boxes[65]->trainerId = 1;
		PT_CHECK((lottery({387, 0}, {11111, 12345}, boxes) == std::vector<std::uint16_t>{12345, 0, 0, 0}));
		// 593 refuses an empty slot; 591 refuses without the boxes.
		boxes[65].reset();
		PT_CHECK(lottery({387}, {1}, boxes).empty() && lottery({387}, {1}, Boxes(3)).empty());
	}
	// Jubilife TV's phrases (tools/harness/script_tv_phrases.py): 585 decodes four words of a list into a wallpaper
	// for the trainer id and unlocks it; 682 compares with the fixed phrase; 684 marks the gift phrase.
	{
		constexpr std::uint16_t kTrainer = 29045;
		std::vector<std::uint16_t> list(351);
		std::iota(list.begin(), list.end(), std::uint16_t{964});
		// The harness's inverse of the decoder, with the key seen in the game.
		const auto rotateLeft = [](std::vector<std::uint8_t> b, unsigned count) {
			for (unsigned k = 0; k < count; ++k) {
				const unsigned carry = b[0] >> 7;
				for (std::size_t i = 0; i < b.size(); ++i) {
					const unsigned next = i + 1 < b.size() ? b[i + 1] >> 7 : carry;
					b[i] = static_cast<std::uint8_t>(unsigned{b[i]} << 1 | next);
				}
			}
			return b;
		};
		const auto phrase = [&](std::uint16_t id, std::uint8_t wall) {
			const auto hi = static_cast<std::uint8_t>(id >> 8), lo = static_cast<std::uint8_t>(id & 0xFF);
			const auto b0 = static_cast<std::uint8_t>(0x60 | wall);
			std::vector<std::uint8_t> b{b0, static_cast<std::uint8_t>(hi ^ b0), static_cast<std::uint8_t>(lo ^ b0),
										static_cast<std::uint8_t>((b0 + hi) * lo)};
			auto top = rotateLeft({b[0], b[1], b[2]}, b[3] & 0xFu);
			const auto key = static_cast<std::uint8_t>((b[3] >> 4) * 0x11u);
			b = rotateLeft({static_cast<std::uint8_t>(top[0] ^ key), static_cast<std::uint8_t>(top[1] ^ key),
							static_cast<std::uint8_t>(top[2] ^ key), b[3]}, 5);
			std::array<std::uint16_t, 4> w{};
			std::size_t at = b[0];
			for (std::size_t i = 0; i < 4; ++i) {
				at = i == 0 ? at : (at + b[i]) % list.size();
				w[i] = list[at];
			}
			return w;
		};
		const auto ran = [&](const std::vector<std::array<std::uint16_t, 4>> &asked, std::optional<std::uint8_t> walls) {
			Builder pb(1);
			pb.entry(0);
			for (std::size_t i = 0; i < asked.size(); ++i) {
				pb.op(wallpaperPhrase).u16(static_cast<std::uint16_t>(0x8000 + i));
				for (const std::uint16_t w : asked[i]) {
					pb.u16(w);
				}
			}
			pb.op(cmd::end);
			const Blob pf = pb.done();
			script::Input in;
			in.phraseWordList = list;
			in.trainerId = kTrainer;
			script::ScriptState ps;
			ps.phraseWallpapers = walls;
			std::vector<std::uint16_t> got;
			if (script::start(ps, one(pf), {0, 0, 0}) && script::step(ps, commands, one(pf), in)) {
				for (std::size_t i = 0; i < asked.size(); ++i) {
					got.push_back(script::variable(ps, static_cast<std::uint16_t>(0x8000 + i)).value_or(0xEEEE));
				}
				got.push_back(ps.phraseWallpapers.value_or(0xEE));
				PT_CHECK(script::load(script::save(ps)) == ps);
			}
			return got;
		};
		for (std::uint8_t wall = 0; wall < 8; ++wall) {
			const auto w = phrase(kTrainer, wall);
			PT_CHECK((ran({w, w}, 0) == std::vector<std::uint16_t>{static_cast<std::uint16_t>(wall + 1), 0,
																		static_cast<std::uint16_t>(1u << unsigned{wall})}));
		}
		auto changed = phrase(kTrainer, 2);
		changed[3] = changed[3] == 964 ? 965 : 964;
		PT_CHECK((ran({changed, {1, 2, 3, 4}, phrase(kTrainer + 1, 2)}, 0x10) ==
				  std::vector<std::uint16_t>{0xFF, 0xFF, 0xFF, 0x10}));
		PT_CHECK(ran({phrase(kTrainer, 0)}, std::nullopt).empty());  // no save's wallpapers: refused

		Builder fb(1);
		fb.entry(0);
		fb.op(fixedPhrase).u16(0x8000).u16(10).u16(20).u16(30).u16(40);
		fb.op(fixedPhrase).u16(0x8001).u16(11).u16(20).u16(30).u16(41);
		fb.op(fixedPhrase).u16(0x8002).u16(10).u16(20).u16(31).u16(40).op(setGiftPhrase).op(cmd::end);
		const Blob ff = fb.done();
		script::Input in;
		in.fixedPhrase = std::array<std::vector<std::uint16_t>, 4>{{{10}, {20}, {30}, {40, 41}}};
		script::ScriptState fs;
		PT_CHECK(script::start(fs, one(ff), {0, 0, 0}) && script::step(fs, commands, one(ff), in) && fs.contexts.empty());
		PT_CHECK(script::variable(fs, 0x8000) == 1 && script::variable(fs, 0x8001) == 0 && script::variable(fs, 0x8002) == 0);
		PT_CHECK(fs.giftPhrase && script::load(script::save(fs)) == fs);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(ff), {0, 0, 0}) && !script::step(none, commands, one(ff), {}));
		// 580 empties the words, opens its screen and waits; the words chosen go to A and B with 1 in R.
		Builder wb(1);
		wb.entry(0);
		wb.op(phraseWords).u16(0).u16(0x800C).u16(0x8000).u16(0x8001).op(cmd::end);
		const Blob wf = wb.done();
		for (const bool chosen : {true, false}) {
			script::ScriptState ws;
			PT_CHECK(script::setVariable(ws, 0x800C, 7) && script::start(ws, one(wf), {0, 0, 0}) &&
					 script::step(ws, commands, one(wf), {}));
			PT_CHECK(ws.screen == script::Screen::PhraseWords && script::variable(ws, 0x800C) == 0 &&
					 script::variable(ws, 0x8000) == 0xFFFF && script::variable(ws, 0x8001) == 0xFFFF);
			PT_CHECK(script::load(script::save(ws)) == ws);
			PT_CHECK(script::phraseWordsChosen(ws, chosen ? std::optional{std::array<std::uint16_t, 2>{964, 1000}}
															  : std::nullopt));
			PT_CHECK(!ws.screen && script::step(ws, commands, one(wf), {}) && ws.contexts.empty());
			PT_CHECK(script::variable(ws, 0x800C) == (chosen ? 1 : 0) &&
					 script::variable(ws, 0x8000) == (chosen ? 964 : 0xFFFF) &&
					 script::variable(ws, 0x8001) == (chosen ? 1000 : 0xFFFF));
			PT_CHECK(!script::phraseWordsChosen(ws, std::nullopt));  // closed: refused
		}
	}
	// 585's list: the low halves of the u32s; an empty member or a broken u32 is refused.
	{
		const std::vector<std::uint8_t> two{0xC4, 0x03, 0x00, 0x00, 0x9F, 0x05, 0x01, 0x00};
		PT_CHECK((script::readPhraseWordList(two) == std::vector<std::uint16_t>{964, 1439}));
		PT_CHECK(!script::readPhraseWordList(std::span(two).first(7)) && !script::readPhraseWordList({}));
	}
	// 750, 483 and 816 (tools/harness/script_tower_judge.py): the IVs' sum, the highest and its stat's message, a tie
	// kept or taken by an even field draw; 483 the two bytes; 816 goes on in the next frame.
	{
		constexpr std::uint16_t kJudge = 750, kRoom = 483, kMeet = 816;
		const auto judged = [&](std::array<std::uint32_t, 6> ivs, std::uint32_t seed) {
			std::uint32_t word = 0;
			for (std::size_t i = 0; i < ivs.size(); ++i) {
				word |= ivs[i] << (5 * i);
			}
			script::Input in;
			in.fieldSeed = seed;
			in.memberGenes = [word](std::uint16_t slot) {
				return slot == 0 ? std::optional(script::MemberGenes{387, word}) : std::nullopt;
			};
			Builder f(1);
			f.entry(0);
			f.op(kJudge).u16(0).u16(0x8000).u16(0x8001).u16(0x8002).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
			return std::array<std::uint16_t, 3>{script::variable(s, 0x8000).value_or(0),
												script::variable(s, 0x8001).value_or(0),
												script::variable(s, 0x8002).value_or(0)};
		};
		using Judged = std::array<std::uint16_t, 3>;
		PT_CHECK(judged({1, 2, 3, 31, 4, 5}, 0) == Judged({46, 127, 31}));
		PT_CHECK(judged({30, 2, 3, 4, 5, 6}, 0) == Judged({50, 122, 30}));
		// Seed 0's draw is 0, even: Sp. Atk takes Attack's place; seed 0x10000's is 0x4E6D, odd: Attack stays.
		PT_CHECK(judged({3, 25, 1, 2, 25, 4}, 0) == Judged({60, 125, 25}));
		PT_CHECK(judged({3, 25, 1, 2, 25, 4}, 0x10000) == Judged({60, 123, 25}));
		Builder r(1);
		r.entry(0);
		r.op(kRoom).u16(0x8000).u16(0x8001).op(kMeet).op(cmd::end);
		const Blob rf = r.done();
		script::Input in;
		in.towerRoom = std::array<std::uint8_t, 2>{9, 7};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(rf), {0, 0, 0}) && script::step(s, commands, one(rf), in));
		PT_CHECK(script::variable(s, 0x8000) == 9 && script::variable(s, 0x8001) == 7 && !s.contexts.empty());
		PT_CHECK(script::step(s, commands, one(rf), in) && s.contexts.empty());
		script::ScriptState none;
		PT_CHECK(script::start(none, one(rf), {0, 0, 0}) && !script::step(none, commands, one(rf), {}));
	}
	// 511 (tools/harness/script_seen_legends.py): message A + n with its own words, the number and the n seen ones'
	// species in the game's order; the script waits for it.
	{
		Builder f(1);
		f.entry(0);
		f.op(511).u8(4).u16(0x8004).u16(0).u8(0).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		std::array<std::uint8_t, script::kDexBytes> seen{};
		for (const unsigned species : {493u, 151u, 1u, 384u}) {
			seen[(species - 1u) / 8] = static_cast<std::uint8_t>(seen[(species - 1u) / 8] | 1u << (species - 1u) % 8);
		}
		in.dexSeen = seen;
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 7) && script::start(s, one(file), {0, 0, 0}) &&
				 script::step(s, commands, one(file), in));
		PT_CHECK(s.message && s.message->index == 4 + 3 && !s.contexts.empty() &&
				 s.message->ownWords == (script::OwnWords{7, {151, 384, 493}}));
		PT_CHECK(script::load(script::save(s)) == s);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(file), {0, 0, 0}) && !script::step(none, commands, one(file), {}));
	}
	// 479's streak gifts (tools/harness/script_tower_gift.py): the same nine cases.
	{
		constexpr std::uint16_t kGift = 479, kD = 1u << 0xD, kE = 1u << 0xE;
		struct Case {
			std::uint16_t wins, flags;
			bool full;
			std::uint16_t answer, after;
		};
		constexpr std::array<Case, 9> kCases{{{19, 0, false, 0, 0}, {20, 0, false, 1, kD}, {20, 0, true, 4, kE},
											  {60, kD, false, 2, kD | 1}, {60, kD | 1, false, 0, kD | 1},
											  {100, kD | 1, false, 3, kD | 3}, {100, kD | 3, false, 0, kD | 3},
											  {100, kD, true, 4, kD | 4}, {49, kD, false, 0, kD}}};
		Builder f(1);
		f.entry(0);
		f.op(kGift).u16(0x8000).op(cmd::end);
		const Blob file = f.done();
		for (const Case &k : kCases) {
			script::Input in;
			std::array<std::uint8_t, script::kTowerPointsBytes> points{};
			points[8] = static_cast<std::uint8_t>(k.flags);
			points[9] = static_cast<std::uint8_t>(k.flags >> 8);
			in.towerPoints = points;
			std::array<std::uint16_t, script::kFrontierRecordCount> records{};
			records[0] = k.wins;
			in.frontierRecords = records;
			in.storeFree = k.full ? 0 : 3;
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
			PT_CHECK(script::variable(s, 0x8000) == k.answer && (s.towerPoints ? rom::le16(*s.towerPoints, 8) : k.flags) == k.after);
			PT_CHECK(script::load(script::save(s)) == s);
		}
	}
	// 477 57 and 52 (tools/harness/script_tower_set.py): the day's seed, the generator and the set's seven trainers,
	// as the game made them for a new run and for streaks run in sets 6 and 9.
	{
		constexpr std::uint16_t kMake = 475, kTower = 477, kSeed = 57, kTrainers = 52;
		struct Case {
			std::uint8_t mode;
			std::uint32_t seed;
			bool running;
			std::uint16_t sets, answer;
			std::array<std::uint16_t, 7> trainers;
			std::uint32_t kept, after;
		};
		const std::array<Case, 3> kCases{{
			{0, 0x12345678, false, 2, 28509, {66, 70, 78, 43, 57, 38, 103}, 3940107609u, 0xF49E3711},
			{0, 0x0BADF00D, true, 6, 48171, {206, 204, 183, 199, 201, 190, 306}, 0x0BADF00D, 0xD641D2C4},
			{1, 0x01020304, true, 9, 6309, {222, 201, 230, 293, 276, 218, 283}, 0x01020304, 0x1F9399A4},
		}};
		for (const Case &k : kCases) {
			Builder f(1);
			f.entry(0);
			f.op(kMake).u16(0).u16(k.mode).op(kTower).u16(kSeed).u16(0).u16(0x8000);
			f.op(kTower).u16(kTrainers).u16(0).u16(0x8001).op(cmd::end);
			const Blob file = f.done();
			script::Input in;
			std::array<std::uint8_t, script::kTowerPointsBytes> points{};
			for (std::size_t i = 0; i < 4; ++i) {
				points[4 + i] = static_cast<std::uint8_t>(k.seed >> (8 * i));
			}
			const unsigned runs = k.running ? 1u << (8 + k.mode) : 0;
			points[8] = static_cast<std::uint8_t>(runs);
			points[9] = static_cast<std::uint8_t>(runs >> 8);
			points[0xAu + 2u * k.mode] = static_cast<std::uint8_t>(k.sets);
			in.towerPoints = points;
			in.frontierRecords = std::array<std::uint16_t, script::kFrontierRecordCount>{};
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in) && s.tower);
			if (!s.tower) {
				continue;
			}
			PT_CHECK(script::variable(s, 0x8000) == k.answer && s.tower->random == k.after);
			PT_CHECK(s.towerPoints && rom::le32(*s.towerPoints, 4) == k.kept);
			PT_CHECK(std::equal(k.trainers.begin(), k.trainers.end(), s.tower->trainers.begin()) &&
					 s.tower->trainers[7] == script::kNoTowerTrainer);
			PT_CHECK(script::load(script::save(s)) == s);
		}
	}
	// 477 14 (tools/harness/script_tower_unsaved.py): a set left unsaved in modes 0, 4 and 5.
	{
		struct Case {
			std::uint8_t mode;
			std::uint32_t seed, seedAfter, random;
			std::uint16_t current;
		};
		constexpr std::array<Case, 3> kCases{{{0, 0x12345678, 0xEAD94559, 1868348374, 0},
											  {4, 0x11111111, 0x11111111, 0, 0},
											  {5, 0x22222222, 0x22222222, 0, 9}}};
		Builder f(1);
		f.entry(0);
		f.op(477).u16(14).u16(0).u16(0x8000).op(cmd::end);
		const Blob file = f.done();
		for (const Case &k : kCases) {
			script::Input in;
			std::array<std::uint8_t, script::kTowerPointsBytes> points{};
			for (std::size_t i = 0; i < 4; ++i) {
				points[4 + i] = static_cast<std::uint8_t>(k.seed >> (8 * i));
			}
			points[9] = static_cast<std::uint8_t>(1u << k.mode);
			points[0xAu + 2u * std::min<unsigned>(k.mode, 5)] = 3;
			in.towerPoints = points;
			std::array<std::uint16_t, script::kFrontierRecordCount> records{};
			records[2u * k.mode + 1] = 9;
			in.frontierRecords = records;
			script::ScriptState s;
			s.frontierChallenge[0] = static_cast<std::uint8_t>(k.mode << 2);
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
			PT_CHECK(script::variable(s, 0x8000) == k.mode && rom::le32(s.frontierChallenge, 0x28) == k.random);
			const auto p = s.towerPoints.value_or(points);
			PT_CHECK(rom::le32(p, 4) == k.seedAfter && (rom::le16(p, 8) == 0) == (k.mode != 5));
			PT_CHECK(s.frontierClears.values[2u * k.mode + 1].value_or(9) == k.current);
			PT_CHECK(script::load(script::save(s)) == s);
		}
	}
	// 477 30, 31 and 32 (tools/harness/script_tower_team.py): the team pick waited on, then taken into W and checked;
	// the party is 387 and 390 holding item 17, then 387 and 393 holding none.
	{
		struct Case {
			std::optional<std::vector<std::uint8_t>> picks;
			std::uint16_t taken, checked;
		};
		const std::array<Case, 4> kCases{{{std::nullopt, 0, 1},
										   {std::vector<std::uint8_t>{1, 0, 3}, 1, 2},
										   {std::vector<std::uint8_t>{0, 2, 3}, 1, 1},
										   {std::vector<std::uint8_t>{3, 1, 2}, 1, 0}}};
		Builder f(1);
		f.entry(0);
		f.op(475).u16(0).u16(0).op(477).u16(30).u16(0).u16(0x8000);
		f.op(477).u16(31).u16(0).u16(0x8001).op(477).u16(32).u16(0).u16(0x8002).op(cmd::end);
		const Blob file = f.done();
		for (const Case &k : kCases) {
			script::Input in;
			in.towerPoints = std::array<std::uint8_t, script::kTowerPointsBytes>{};
			in.frontierRecords = std::array<std::uint16_t, script::kFrontierRecordCount>{};
			in.partyHeldSpecies = std::vector<std::uint16_t>{387, 390, 387, 393};
			in.partyHeldItems = std::vector<std::uint16_t>{17, 17, 0, 0};
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
			PT_CHECK(s.teamPickScreen && s.teamPickScreen->size == 3 && script::variable(s, 0x8001) == 0);
			PT_CHECK(script::step(s, commands, one(file), in) && s.teamPickScreen);
			PT_CHECK(script::teamPicked(s, k.picks).has_value());
			PT_CHECK(script::step(s, commands, one(file), in) && s.tower && !s.teamPick);
			PT_CHECK(script::variable(s, 0x8001) == k.taken && script::variable(s, 0x8002) == k.checked);
			if (k.picks && s.tower) {
				for (std::size_t i = 0; i < k.picks->size(); ++i) {
					const std::uint8_t slot = (*k.picks)[i];
					PT_CHECK(s.tower->slots[i] == slot && s.tower->species[i] == (*in.partyHeldSpecies)[slot] &&
							 s.tower->items[i] == (*in.partyHeldItems)[slot]);
				}
			}
			PT_CHECK(script::load(script::save(s)) == s);
		}
	}
	// 477 4, 3, 11, 12 and 15 (tools/harness/script_tower_rank.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(477).u16(4).u16(0).u16(0x8000).op(477).u16(3).u16(0).u16(0).op(477).u16(4).u16(0).u16(0x8001);
		f.op(477).u16(11).u16(1).u16(0).op(477).u16(12).u16(0).u16(0x8002);
		f.op(477).u16(11).u16(0).u16(0).op(477).u16(12).u16(0).u16(0x8003);
		f.op(477).u16(15).u16(0).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.towerPoints = std::array<std::uint8_t, script::kTowerPointsBytes>{};
		in.towerStored = 1;
		script::ScriptState s;
		s.frontierChallenge.fill(0xFF);
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 1 && script::variable(s, 0x8001) == 0 &&
				 script::variable(s, 0x8002) == 1 && script::variable(s, 0x8003) == 0 &&
				 script::variable(s, 0x8004) == 1);
		PT_CHECK(std::ranges::all_of(s.frontierChallenge, [](std::uint8_t b) { return b == 0; }));
	}
	// 477 55 and 16 (tools/harness/script_tower_looks.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(475).u16(0).u16(2).op(477).u16(50).u16(3).u16(0);
		f.op(477).u16(55).u16(2).u16(0x8000).op(477).u16(55).u16(1).u16(0x8001).op(477).u16(55).u16(0).u16(0x8002);
		f.op(477).u16(16).u16(0).u16(0x8003).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.towerPoints = std::array<std::uint8_t, script::kTowerPointsBytes>{};
		in.frontierRecords = std::array<std::uint16_t, script::kFrontierRecordCount>{};
		in.towerPartnerLooks = std::array<std::uint16_t, script::kTowerPartners>{141, 145, 142, 143, 144, 0, 256, 1026};
		script::ScriptState s;
		s.gender = 1;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8000) == 3 && script::variable(s, 0x8001) == 143 &&
				 script::variable(s, 0x8002) == 0x61 && script::variable(s, 0x8003) == 1);
	}
}
