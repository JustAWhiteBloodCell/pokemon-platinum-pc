// The bag, the party and the save on scripts built here, part 2 (script_test.cpp runs them;
// docs/design/script-runner.md).

#include "script_test_parts.h"

void bag2() {
	const auto commands = script::Commands::engine();
	// 50: as 48, but a direction ends it too; X does not (tools/harness/script_keywait_any.py).
	for (const auto &[keys, ends] : {std::pair{script::pad::a, true}, {script::pad::b, true}, {script::pad::up, true},
									 {script::pad::down, true}, {script::pad::left, true}, {script::pad::right, true},
									 {script::pad::x, false}}) {
		Builder f(1);
		f.entry(0);
		f.op(waitKeyOrWay).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK(s.contexts.size() == 1 && s.contexts[0].until == script::Until::PressOrWay);
		PT_CHECK(script::load(script::save(s)) == s);
		script::Input in;
		in.pressed = keys;
		in.press = keys == script::pad::a;
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty() == ends);
		PT_CHECK(script::variable(s, 0x4000) == (ends ? 1 : 0));
	}
	// 34: the cases tools/harness/script_flagvar.py ran; a number in the variable's place fails.
	for (const std::uint16_t n : {std::uint16_t{1000}, std::uint16_t{0x4001}, std::uint16_t{0}}) {
		Builder f(1);
		f.entry(0);
		f.op(setFlagNamed).u16(0x8005).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8005, n) && script::start(s, one(file), {0, 0, 0}));
		const auto flags = s.flags;
		const auto temporary = s.temporaryFlags;
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
		PT_CHECK(n == 0 ? s.flags == flags && s.temporaryFlags == temporary : *script::flag(s, n));
		PT_CHECK(n != 1000 || (s.flags[125] == 1 && s.temporaryFlags == temporary));
		PT_CHECK(n != 0x4001 || (s.flags == flags && s.temporaryFlags[0] == 2));
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(setFlagNamed).u16(1000).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && !script::step(s, commands, one(file), {}));
	}
	// 566: the cases tools/harness/script_story.py ran, both 566s in one step.
	{
		auto run = [&](std::array<script::Record, 4> before, std::uint16_t second, bool told)
			-> std::optional<std::array<script::Record, 4>> {
			Builder f(1);
			f.entry(0);
			f.op(addRecord).u16(5).op(addRecord).u16(second).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			s.group2 = before;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}));
			script::Input in;
			if (told) {
				in.date = std::array<std::uint8_t, 4>{6, 4, 1, 26};
				in.place = 1;
			}
			if (!script::step(s, commands, one(file), in)) {
				return std::nullopt;
			}
			PT_CHECK(s.contexts.empty());
			return s.group2;
		};
		using Records = std::array<script::Record, 4>;
		const script::Record five{6, 0, {6, 4, 1, 26}, 5, 1};
		PT_CHECK((run({}, 2, true) == Records{five, {}, {}, {}}));
		const script::Record old{6, 3, {1, 1, 1, 20}, 9, 7};
		PT_CHECK((run({old}, 2, true) == Records{five, {}, {}, {}}));
		const script::Record other{5, 1, {}, 0, 0};
		PT_CHECK((run({other}, 2, true) == Records{other, five, {}, {}}));
		// All four taken by other kinds: the first counted 3 or more is written, else nothing; an empty entry comes first.
		PT_CHECK((run({other, other, other, other}, 2, true) == Records{other, other, other, other}));
		const script::Record spent{5, 3, {}, 0, 0}, spentMore{5, 4, {}, 0, 0};
		PT_CHECK((run({other, spentMore, spent, other}, 2, true) == Records{other, five, spent, other}));
		PT_CHECK((run({spent, {}, {}, {}}, 2, true) == Records{spent, five, {}, {}}));
		PT_CHECK(!run({}, 2, false));
		// 780 writes kind 0x19 with value 1 and place 0 the same way (script_story.py).
		Builder f780(1);
		f780.entry(0);
		f780.op(addRecord780).op(addRecord780).op(cmd::end);
		const Blob file780 = f780.done();
		script::ScriptState s780;
		s780.group2 = {other};
		script::Input dated;
		dated.date = std::array<std::uint8_t, 4>{6, 4, 1, 26};
		PT_CHECK(script::start(s780, one(file780), {0, 0, 0}) && script::step(s780, commands, one(file780), dated));
		PT_CHECK(s780.contexts.empty());
		PT_CHECK((s780.group2 == Records{other, {0x19, 0, {6, 4, 1, 26}, 1, 0}, {}, {}}));
	}
	// 445: the facing as tools/harness/script_facing.py set it, into a variable; no field, no answer.
	for (const std::uint8_t way : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{3}}) {
		Builder f(1);
		f.entry(0);
		f.op(playerFacing).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		script::ScriptState blind = s;
		script::Input in;
		in.facing = way;
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty() && script::variable(s, 0x8004) == way);
		PT_CHECK(!script::step(blind, commands, one(file), {}));
	}
	// 190 asks the field for a warp (values; a variable for the zone; the second operand unused) and waits until the
	// field has made it; a facing past 3 stops.
	{
		Builder f(1);
		f.entry(0);
		f.op(warpPlayer).u16(0x8004).u16(77).u16(5).u16(6).u16(3).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 411) && script::start(s, one(file), {0, 0, 0}));
		for (int k = 0; k < 2; ++k) {
			PT_CHECK(script::step(s, commands, one(file), {}) && (s.warpTo == script::WarpTo{411, 5, 6, 3}) &&
					 s.contexts.size() == 1);
		}
		PT_CHECK(script::load(script::save(s)) == s);
		s.warpTo.reset();
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty() && script::variable(s, 0x4000) == 1);
		Builder b(1);
		b.entry(0);
		b.op(warpPlayer).u16(411).u16(0).u16(5).u16(6).u16(4).op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, b.done()));
		// Into a zone of the Distortion World, the shared space's tile less the zone's origin; one off its grid stops.
		script::Input in;
		in.originOf = [](std::uint16_t zone) {
			return zone == 573 ? std::optional(script::Origin{21, 10}) : std::nullopt;
		};
		Builder d(1);
		d.entry(0);
		d.op(warpPlayer).u16(573).u16(0).u16(55).u16(40).u16(1).op(warpPlayer).u16(573).u16(0).u16(20).u16(40).u16(1);
		const Blob torn = d.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(torn), {0, 0, 0}) && script::step(t, commands, one(torn), in));
		PT_CHECK((t.warpTo == script::WarpTo{573, 34, 30, 1}));
		t.warpTo.reset();
		PT_CHECK(!script::step(t, commands, one(torn), in));
	}
	// 516 asks the field for a warp to the return point it is given and waits as 190 does
	// (tools/harness/script_warp_back.py); with none given it stops.
	{
		Builder f(1);
		f.entry(0);
		f.op(warpBack).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		script::Input in;
		in.returnPoint = script::WarpTo{412, 2, 3, 1};
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK((s.warpTo == script::WarpTo{412, 2, 3, 1}) && s.contexts.size() == 1);
		s.warpTo.reset();
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty());
		script::ScriptState none;
		PT_CHECK(script::start(none, one(file), {0, 0, 0}) && !script::step(none, commands, one(file), {}));
		// Into the Distortion World, the shared space's tile less the zone's origin, as 190's.
		script::Input torn;
		torn.returnPoint = script::WarpTo{573, 55, 40, 1};
		torn.originOf = [](std::uint16_t zone) {
			return zone == 573 ? std::optional(script::Origin{21, 10}) : std::nullopt;
		};
		script::ScriptState t;
		PT_CHECK(script::start(t, one(file), {0, 0, 0}) && script::step(t, commands, one(file), torn));
		PT_CHECK((t.warpTo == script::WarpTo{573, 34, 30, 1}));
		torn.returnPoint = script::WarpTo{573, 20, 40, 1};
		script::ScriptState off;
		PT_CHECK(script::start(off, one(file), {0, 0, 0}) && !script::step(off, commands, one(file), torn));
	}
	// 328 opens shop list L (a value) and waits until whoever runs the shop clears it; L past 19 stops. 327 opens the
	// badge mart, its operand unused.
	{
		Builder f(1);
		f.entry(0);
		f.op(openShop).u16(0x8004).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 8) && script::start(s, one(file), {0, 0, 0}));
		for (int k = 0; k < 3; ++k) {
			PT_CHECK(script::step(s, commands, one(file), {}) && (s.shop == script::Shop{false, 8}) && s.contexts.size() == 1);
		}
		s.shop.reset();
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty() && script::variable(s, 0x4000) == 1);
		Builder g(1);
		g.entry(0);
		g.op(openBadgeShop).u16(9).op(cmd::end);
		const Blob gf = g.done();
		script::ScriptState badge;
		PT_CHECK(script::start(badge, one(gf), {0, 0, 0}) && script::step(badge, commands, one(gf), {}));
		PT_CHECK((badge.shop == script::Shop{true, 0}) && badge.contexts.size() == 1 && script::load(script::save(badge)) == badge);
		Builder b(1);
		b.entry(0);
		b.op(openShop).u16(20).op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, b.done()));
	}
	// 329 and 330 open a shop of goods of kind 1 or 2, the list a value (2 and 7 lists), and wait until whoever runs it
	// clears it; a list past them stops (tools/harness/script_goods_shop.py).
	{
		const auto opened = [&](std::uint16_t command, std::uint16_t list) -> std::optional<script::GoodsShop> {
			Builder f(1);
			f.entry(0);
			f.op(command).u16(0x8004).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob goodsf = f.done();
			script::ScriptState s;
			if (!script::setVariable(s, 0x8004, list) || !script::start(s, one(goodsf), {0, 0, 0})) {
				return std::nullopt;
			}
			for (int k = 0; k < 3; ++k) {
				if (!script::step(s, commands, one(goodsf), {}) || s.contexts.size() != 1 || !s.goodsShop ||
					script::load(script::save(s)) != s) {
					return std::nullopt;
				}
			}
			const script::GoodsShop shop = *s.goodsShop;
			s.goodsShop.reset();
			if (!script::step(s, commands, one(goodsf), {}) || !s.contexts.empty() || script::variable(s, 0x4000) != 1) {
				return std::nullopt;
			}
			return shop;
		};
		PT_CHECK((opened(openGoodsShop, 1) == script::GoodsShop{1, 1}));
		PT_CHECK((opened(openShop330, 6) == script::GoodsShop{2, 6}));
		PT_CHECK(!opened(openGoodsShop, 2) && !opened(openShop330, 7));
		// 728: its list is a byte as written; the shop is of kind 3 (tools/harness/script_goods_shop.py).
		const auto bp = [&](std::uint8_t list) -> std::optional<script::GoodsShop> {
			Builder f(1);
			f.entry(0);
			f.op(openBattlePointsShop).u8(list).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob bpf = f.done();
			script::ScriptState s;
			if (!script::start(s, one(bpf), {0, 0, 0}) || !script::step(s, commands, one(bpf), {}) || !s.goodsShop ||
				!script::step(s, commands, one(bpf), {}) || s.contexts.size() != 1) {
				return std::nullopt;
			}
			const script::GoodsShop shop = *s.goodsShop;
			s.goodsShop.reset();
			PT_CHECK(script::step(s, commands, one(bpf), {}) && s.contexts.empty() && script::variable(s, 0x4000) == 1);
			return shop;
		};
		PT_CHECK((bp(0) == script::GoodsShop{3, 0}) && (bp(1) == script::GoodsShop{3, 1}) && !bp(2));
	}
	// 812, as tools/harness/script_spots.py ran it: a spot sets its bit and asks for sound 0x5CF; a miss, or another
	// table, changes nothing; completing 0x7F gives 0x104.
	{
		const auto mark = [&](std::uint16_t mask, std::uint16_t table, std::uint16_t x, std::uint16_t y) {
			Builder f(1);
			f.entry(0);
			f.op(markSpot).u16(0x8004).u16(table).u16(x).u16(y).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::setVariable(s, 0x8004, mask) && script::start(s, one(file), {0, 0, 0}));
			PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
			return std::pair{*script::variable(s, 0x8004), s.sounds};
		};
		using Sounds = std::vector<std::uint16_t>;
		PT_CHECK((mark(0, 588, 5, 5) == std::pair{std::uint16_t{2}, Sounds{0x5CF}}));
		PT_CHECK((mark(0, 590, 11, 7) == std::pair{std::uint16_t{0x40}, Sounds{0x5CF}}));
		PT_CHECK((mark(0, 592, 9, 9) == std::pair{std::uint16_t{0x40}, Sounds{0x5CF}}));
		PT_CHECK((mark(0, 588, 6, 6) == std::pair{std::uint16_t{0}, Sounds{}}));
		PT_CHECK((mark(0, 589, 4, 7) == std::pair{std::uint16_t{0}, Sounds{}}));
		PT_CHECK((mark(0, 588, 7, 4) == std::pair{std::uint16_t{0}, Sounds{}}));
		PT_CHECK(mark(0x7E, 588, 4, 7).first == 0x104 && mark(0x7F, 592, 5, 5).first == 0x104);
	}
	// 774, as tools/harness/script_scroll_list.py ran it: 68's list of 20 from (first row, cursor row) in 0x8005 and
	// 0x8006, keys 6 frames apart from frame 10; both written back after each move, the answer the option at their sum.
	{
		const auto from = [&](std::uint16_t top, std::uint16_t row, std::vector<std::uint16_t> keys) {
			Builder f(1);
			f.entry(0);
			f.op(setUpList).u8(20).u8(1).u8(0).u8(1).u16(0x8004);
			for (std::uint16_t i = 0; i < 20; ++i) {
				f.op(addListOption).u16(i).u16(0xFF).u16(i);
			}
			f.op(showListFrom).u16(0x8005).u16(0x8006).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::setVariable(s, 0x8005, top) && script::setVariable(s, 0x8006, row));
			const bool shown = script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {});
			for (int k = 1; k < 300 && shown && !s.contexts.empty(); ++k) {
				script::Input in;
				const auto at = static_cast<std::size_t>((k - 10) / 6);
				if (k >= 10 && (k - 10) % 6 == 0 && at < keys.size()) {
					in.pressed = keys[at];
					in.press = keys[at] == script::pad::a;
				}
				PT_CHECK(script::step(s, commands, one(file), in));
				if (s.menu && k == 12) {
					PT_CHECK(script::load(script::save(s)) == s);
				}
			}
			using Answer = std::optional<std::array<std::uint16_t, 3>>;
			if (!shown || !s.contexts.empty()) {
				return Answer{};
			}
			return Answer{{*script::variable(s, 0x8005), *script::variable(s, 0x8006), *script::variable(s, 0x8004)}};
		};
		using script::pad::a, script::pad::b, script::pad::down, script::pad::up, script::pad::right;
		using Place = std::optional<std::array<std::uint16_t, 3>>;
		PT_CHECK((from(5, 2, {a}) == Place{{5, 2, 7}}));
		PT_CHECK((from(5, 2, {down, a}) == Place{{5, 3, 8}} && from(5, 2, {down, down, a}) == Place{{5, 4, 9}}));
		PT_CHECK((from(5, 2, {down, down, down, a}) == Place{{6, 4, 10}}));
		PT_CHECK((from(5, 2, {up, a}) == Place{{4, 3, 7}}));
		std::vector<std::uint16_t> downs(25, down), ups(25, up);
		downs.push_back(a);
		ups.push_back(a);
		PT_CHECK((from(0, 0, downs) == Place{{12, 7, 19}} && from(12, 7, ups) == Place{{0, 0, 0}}));
		PT_CHECK((from(0, 0, {right, a}) == Place{{4, 4, 8}}));
		PT_CHECK((from(5, 2, {b}).value_or(std::array<std::uint16_t, 3>{})[2] == script::kMenuCancelled));
		// The game takes any place; the engine refuses one outside the list.
		PT_CHECK(!from(13, 0, {a}) && !from(0, 8, {a}));
	}
	// 64-67, as tools/harness/script_menu.py ran them: keys count from 5 frames after 67, A gives the option's value
	// and the script goes on 4 frames later; down moves (no wrap with 2 options), B cancels only with cancel 1.
	{
		std::size_t heard = 0;  // the sounds of the last run
		const auto run = [&](std::uint16_t command, std::uint8_t cancel, std::vector<std::pair<int, std::uint16_t>> keys,
							 std::size_t count = 2, std::uint16_t add = addOption) -> std::pair<std::optional<std::uint16_t>, int> {
			Builder f(1);
			f.entry(0);
			f.op(command).u8(20).u8(1).u8(0).u8(cancel).u16(0x8004);
			const bool list = command == setUpList || add == addListOption;
			for (std::size_t i = 0; i < count; ++i) {
				if (list) {
					f.op(addListOption).u16(static_cast<std::uint16_t>(i)).u16(0xFF).u16(static_cast<std::uint16_t>(0x107 + 2 * i));
				} else if (add == addValuesOption) {
					// The first option's entry and value come from 0x8005 and 0x8006.
					const auto n = static_cast<std::uint16_t>(i);
					f.op(add).u16(i == 0 ? 0x8005 : n).u16(i == 0 ? 0x8006 : static_cast<std::uint16_t>(7 + 2 * n));
				} else {
					f.op(addOption).u8(static_cast<std::uint8_t>(i)).u8(static_cast<std::uint8_t>(7 + 2 * i));
				}
			}
			f.op(list ? showList : showMenu).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::setVariable(s, 0x8005, 279) && script::setVariable(s, 0x8006, 0x123));
			PT_CHECK(script::start(s, one(file), {0, 2, 0}) && script::step(s, commands, one(file), {}));
			PT_CHECK(s.menu && s.menu->shown && script::variable(s, 0x8004) == script::kMenuAsking);
			PT_CHECK(add != addValuesOption || s.menu->options.at(0) == (script::MenuOption{279, 0x123}));
			PT_CHECK(s.menu->bank == (command == setUpOwnMenu || command == setUpOwnMenuToo ? 2 : 361) && s.menu->list == list);
			PT_CHECK(script::load(script::save(s)) == s);
			for (int k = 1; k < 80; ++k) {
				script::Input in;
				for (const auto &[at, key] : keys) {
					if (at == k) {
						in.pressed = key;
						in.press = key == script::pad::a;
					}
				}
				PT_CHECK(script::step(s, commands, one(file), in));
				if (s.contexts.empty()) {
					PT_CHECK(!s.menu && script::variable(s, 0x4000) == 1);
					PT_CHECK(std::ranges::all_of(s.sounds, [](std::uint16_t n) { return n == 1500; }));
					heard = s.sounds.size();
					return {*script::variable(s, 0x8004), k};
				}
			}
			return {std::nullopt, 0};
		};
		using script::pad::a, script::pad::b, script::pad::down, script::pad::up;
		PT_CHECK((run(setUpMenu, 1, {{20, a}}) == std::pair{std::optional<std::uint16_t>{7}, 24}));
		// 1500 on each move, on A and on B, one that does not cancel too; not on a key that moves nothing
		// (tools/harness/audio_menus.py).
		const auto sounds = [&](std::uint16_t command, std::uint8_t cancel, const std::vector<std::pair<int, std::uint16_t>> &keys) {
			run(command, cancel, keys);
			return heard;
		};
		for (const std::uint16_t c : {setUpMenu, setUpList}) {
			PT_CHECK(sounds(c, 1, {{20, a}}) == 1 && sounds(c, 1, {{20, b}}) == 1);
			PT_CHECK(sounds(c, 1, {{10, up}, {20, a}}) == 1 && sounds(c, 1, {{10, down}, {20, a}}) == 2);
			PT_CHECK(sounds(c, 0, {{10, b}, {20, a}}) == 2);
		}
		// 5 frames after a press on an odd frame, and one more with 65 or 69 (tools/harness/script_menu.py).
		PT_CHECK((run(setUpMenu, 1, {{4, a}, {5, a}}) == std::pair{std::optional<std::uint16_t>{7}, 10}));
		PT_CHECK((run(setUpMenu, 1, {{31, a}}).second == 36));
		PT_CHECK((run(setUpOwnMenu, 1, {{20, a}}).second == 25 && run(setUpOwnMenuToo, 1, {{20, a}}).second == 25));
		PT_CHECK((run(setUpMenu, 1, {{10, down}, {16, down}, {24, a}}).first == 9));
		PT_CHECK((run(setUpMenu, 1, {{10, b}}).first == script::kMenuCancelled));
		PT_CHECK((run(setUpMenu, 0, {{10, b}, {20, a}}).first == 7));
		PT_CHECK((run(setUpOwnMenu, 1, {{10, down}, {20, a}}).first == 9));
		// 69 runs as 65 (tools/harness/script_menu.py).
		PT_CHECK((run(setUpOwnMenuToo, 1, {{10, down}, {20, a}}).first == 9));
		PT_CHECK((run(setUpOwnMenuToo, 1, {{10, b}}).first == script::kMenuCancelled));
		// 669 (tools/harness/script_menu_values.py): 66's flow, with the entry and value as values, kept whole.
		PT_CHECK((run(setUpMenu, 1, {{20, a}}, 2, addValuesOption) == std::pair{std::optional<std::uint16_t>{0x123}, 24}));
		PT_CHECK((run(setUpMenu, 1, {{10, down}, {20, a}}, 2, addValuesOption).first == 9));
		// With 4 options up from the first wraps to the last.
		PT_CHECK((run(setUpMenu, 1, {{10, up}, {20, a}}, 4).first == 13));
		// 68-71 (tools/harness/script_listmenu.py): the same answers and frames, 70's value by its low byte; the list
		// does not wrap.
		PT_CHECK((run(setUpList, 1, {{20, a}}) == std::pair{std::optional<std::uint16_t>{7}, 24}));
		PT_CHECK((run(setUpOwnMenu, 1, {{20, a}}, 2, addListOption).second == 25));
		PT_CHECK((run(setUpList, 1, {{10, down}, {16, down}, {24, a}}).first == 9));
		PT_CHECK((run(setUpList, 1, {{10, b}}).first == script::kMenuCancelled));
		PT_CHECK((run(setUpList, 0, {{10, b}, {20, a}}).first == 7));
		PT_CHECK((run(setUpList, 1, {{10, up}, {20, a}}, 5).first == 7));
		// 70 and 71 after 64, 65 or 69 make the same list, which does not wrap (tools/harness/script_listmenu.py).
		for (const std::uint16_t c : {setUpMenu, setUpOwnMenu, setUpOwnMenuToo}) {
			PT_CHECK((run(c, 1, {{10, down}, {20, a}}, 2, addListOption).first == 9));
			PT_CHECK((run(c, 1, {{10, b}}, 2, addListOption).first == script::kMenuCancelled));
			PT_CHECK((run(c, 1, {{10, up}, {20, a}}, 4, addListOption).first == 7));
		}
		Builder none(1);
		none.entry(0);
		none.op(addOption).u8(0).u8(1).op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, none.done()));
	}
	// 391 asks the field to place: values (a variable for x), in order; a facing past 3 stops.
	{
		Builder f(1);
		f.entry(0);
		f.op(placePerson).u16(0).u16(0x8004).u16(0).u16(7).u16(3);
		f.op(placePerson).u16(255).u16(1).u16(2).u16(3).u16(0).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 6) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
		PT_CHECK((s.placements == std::vector<script::Placement>{{0, 6, 0, 7, 3}, {255, 1, 2, 3, 0}}));
		Builder b(1);
		b.entry(0);
		b.op(placePerson).u16(0).u16(1).u16(0).u16(1).u16(4).op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, b.done()));
	}
	// 390 asks the field to move templates: values (a variable for x), in order, in the same frame
	// (tools/harness/script_template.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(moveTemplate).u16(0).u16(0x8004).u16(7);
		f.op(moveTemplate).u16(0x7E).u16(1).u16(2).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 6) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
		PT_CHECK((s.templateMoves == std::vector<script::TemplateMove>{{0, 6, 7}, {0x7E, 1, 2}}));
	}
	// 824 asks the field for the lift and goes on in the same frame.
	{
		Builder f(1);
		f.entry(0);
		f.op(liftPerson).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty() && s.lift);
	}
	// 813, 814 and 825 ask the field in order and go on in the same frame.
	{
		Builder f(1);
		f.entry(0);
		f.op(showPeople).op(unshowPeople).op(unshowLifted).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
		PT_CHECK((s.groundShows == std::vector{script::GroundShow::ShowAll, script::GroundShow::HideAll,
											   script::GroundShow::HideLifted}));
	}
	// 100 asks the field to place a person, after the template moves asked before it; a variable works for the id.
	{
		Builder f(1);
		f.entry(0);
		f.op(addPerson).u16(0x8004);
		f.op(moveTemplate).u16(0).u16(6).u16(7);
		f.op(addPerson).u16(0).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 3) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
		PT_CHECK((s.additions == std::vector<script::Addition>{{3, 0}, {0, 1}}));
	}
	// 392 asks the field to change a template's movement (values; a variable works), in order with 390's moves; 505
	// reads its value and changes nothing, as 335 does, in the same frame (tools/harness/script_add.py,
	// script_nothing.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(moveTemplate).u16(0).u16(6).u16(7).op(setTemplateMovement).u16(0).u16(0x8004);
		f.op(nothing505).u16(0x8004).op(nothing335).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 15) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
		PT_CHECK((s.templateMoves ==
				  std::vector<script::TemplateMove>{{0, 6, 7}, {0, 0, 0, script::TemplateMove::What::Movement, 15}}));
		PT_CHECK(script::variable(s, 0x8004) == 15);
	}
	// 411: the cases tools/harness/script_fit.py ran, the slot through a variable too; it fails with no party.
	{
		auto fit = [&](std::optional<std::uint8_t> slots, std::uint16_t left) -> std::optional<std::uint16_t> {
			Builder f(1);
			f.entry(0);
			f.op(countFitBut).u16(0x8004).u16(0x8005).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::setVariable(s, 0x8005, left) && script::start(s, one(file), {0, 0, 0}));
			script::Input in;
			in.fitSlots = slots;
			if (!script::step(s, commands, one(file), in) || !s.contexts.empty()) {
				return std::nullopt;
			}
			return *script::variable(s, 0x8004);
		};
		PT_CHECK(fit(0b001, 6) == 1 && fit(0b001, 0) == 0 && fit(0b001, 1) == 1);
		PT_CHECK(fit(0b011, 6) == 2 && fit(0b011, 1) == 1 && fit(0, 6) == 0 && fit(0b111111, 9) == 6);
		PT_CHECK(!fit(std::nullopt, 6));
	}
}
