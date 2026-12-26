// The script runner on scripts built here, part 2 (script_test.cpp runs them; docs/design/script-runner.md).

#include "script_test_parts.h"

void flow2() {
	const auto commands = script::Commands::engine();
	const script::Input withTrainers{false, false, false, {}, [](std::uint16_t index) -> std::optional<std::uint32_t> {
		if (index > 20)
			return std::nullopt;
		return index == 15 ? 2u : 0u;
	}};
	// 800's screen counts its frames and the runner ends it itself: the script goes on 266 frames after 800
	// (tools/harness/script_screens.py).
	{
		Builder sb(1);
		sb.entry(0);
		sb.op(overlay121).op(cmd::end);
		const Blob screenFile = sb.done();
		script::ScriptState ss;
		PT_CHECK(script::start(ss, one(screenFile), {0, 0, 0}) && script::step(ss, commands, one(screenFile), {}));
		int frame = 1;
		for (; frame < 400 && !ss.contexts.empty(); ++frame) {
			PT_CHECK(script::step(ss, commands, one(screenFile), {}));
			PT_CHECK(ss.contexts.empty() || ss.screenFrames == frame);
		}
		PT_CHECK(frame - 1 == script::kTimedScreenFrames && !ss.screen);
	}
	// The screen commands with no operands open their screen and wait until it is left (game-scripts.md, Screens).
	for (const auto &[op, screen] : {std::pair{ballCapsules, script::Screen::BallCapsules},
									 std::pair{townMapView, script::Screen::TownMapView},
									 std::pair{overlay121, script::Screen::Overlay121},
									 std::pair{cardPick, script::Screen::CardPick},
									 std::pair{contestRecord, script::Screen::ContestRecord},
									 std::pair{unnamed634, script::Screen::Unnamed634},
									 std::pair{geonet, script::Screen::Geonet},
									 std::pair{phraseInterview, script::Screen::PhraseInterview},
									 std::pair{autograph, script::Screen::Autograph},
									 std::pair{legend, script::Screen::Legend}}) {
		Builder sb(1);
		sb.entry(0);
		sb.op(op).op(cmd::end);
		const Blob screenFile = sb.done();
		script::ScriptState ss;
		PT_CHECK(script::start(ss, one(screenFile), {0, 0, 0}) && script::step(ss, commands, one(screenFile), {}));
		PT_CHECK(ss.screen == screen && script::load(script::save(ss)) == ss);
		PT_CHECK(script::step(ss, commands, one(screenFile), {}) && !ss.contexts.empty());
		ss.screen.reset();
		PT_CHECK(script::step(ss, commands, one(screenFile), {}) && ss.contexts.empty());
	}
	// 171 keeps its mode in the screen's first word and opens the boxes (script-commands/100-199.md, Command 171).
	{
		Builder bb(1);
		bb.entry(0);
		bb.op(openBoxes).u8(2).op(cmd::end);
		const Blob boxFile = bb.done();
		script::ScriptState bs;
		PT_CHECK(script::start(bs, one(boxFile), {0, 0, 0}) && script::step(bs, commands, one(boxFile), {}));
		PT_CHECK(bs.screen == script::Screen::Boxes && bs.screenWords[0] == 2 && script::load(script::save(bs)) == bs);
		bs.screen.reset();
		PT_CHECK(script::step(bs, commands, one(boxFile), {}) && bs.contexts.empty());
	}
	// 176 keeps whether flag 0x964 was clear, sets 0x964 and 0x966, counts record 0x49 and opens the game clear, which
	// the script never leaves (script-commands/100-199.md, Command 176). It sets the profile's mark, the return and
	// escape points, and gives ribbon field 25 to each member that is not an egg. With no records' caps it fails.
	{
		Builder gb(1);
		gb.entry(0);
		gb.op(gameClear).op(cmd::end);
		const Blob clearf = gb.done();
		std::vector<std::uint32_t> caps(script::kRecordCount, script::kWideCap);
		script::Input in;
		in.recordCaps = caps;
		in.partySpecies = std::vector<std::uint16_t>{387, 0, 390};
		for (const bool before : {false, true}) {
			script::ScriptState gs;
			PT_CHECK(script::setFlag(gs, script::kFameFlag, before).has_value());
			gs.records[0x49] = 2;
			PT_CHECK(script::start(gs, one(clearf), {0, 0, 0}) && script::step(gs, commands, one(clearf), in));
			PT_CHECK(gs.screen == script::Screen::GameClear && gs.firstClear == !before && gs.records[0x49] == 3);
			PT_CHECK(*script::flag(gs, script::kFameFlag) && *script::flag(gs, 0x966));
			PT_CHECK(gs.clearMark && (gs.returnPoint == script::ReturnPoint{415, script::kNoReturnWarp, 4, 6, 0}));
			PT_CHECK((gs.escapePoint == script::EscapePoint{411, 116, 886}));
			PT_CHECK((gs.ribbonsGiven == std::vector<script::RibbonGiven>{{0, 25}, {2, 25}}));
			PT_CHECK(script::load(script::save(gs)) == gs && !gs.contexts.empty());
		}
		script::ScriptState bare;
		PT_CHECK(script::start(bare, one(clearf), {0, 0, 0}) && !script::step(bare, commands, one(clearf), {}));
	}
	// 388 0 takes the watering can out and holds the script until the field has put it away; 388 1 drops it and yields a
	// frame; 388 2 is refused (tools/harness/berry_watering.py, script_tree_pose.py).
	{
		Builder pb(1);
		pb.entry(0);
		pb.op(treePose).u16(0).op(cmd::end);
		const Blob pf = pb.done();
		script::ScriptState ps;
		PT_CHECK(script::start(ps, one(pf), {0, 0, 0}) && script::step(ps, commands, one(pf), {}));
		PT_CHECK(ps.watering == script::Watering{} && script::load(script::save(ps)) == ps);
		for (int frame = 0; frame < 400; ++frame) {
			PT_CHECK(script::step(ps, commands, one(pf), {}).has_value());
		}
		PT_CHECK(!ps.contexts.empty());
		ps.watering->phase = script::WateringPhase::Ending;
		PT_CHECK(script::step(ps, commands, one(pf), {}) && !ps.contexts.empty());
		ps.watering->frame = 1;
		PT_CHECK(script::step(ps, commands, one(pf), {}) && ps.contexts.empty() && ps.watering);
		ps.watering->frame = 2;
		PT_CHECK(!script::load(script::save(ps)));
		Builder ub(1);
		ub.entry(0);
		ub.op(treePose).u16(1).op(cmd::end);
		const Blob uf = ub.done();
		script::ScriptState us;
		us.watering = script::Watering{};
		PT_CHECK(script::start(us, one(uf), {0, 0, 0}) && script::step(us, commands, one(uf), {}) && !us.contexts.empty());
		PT_CHECK(!us.watering && script::step(us, commands, one(uf), {}) && us.contexts.empty());
		Builder bad(1);
		bad.entry(0);
		bad.op(treePose).u16(2).op(cmd::end);
		script::ScriptState none;
		PT_CHECK(!runAll(none, bad.done()));
	}
	// 651 writes 1 when event variable 0x4043 + N holds its target, else 0; N 4 is refused
	// (tools/harness/script_variable_target.py). 614 clears flag 0x97C (tools/harness/script_clear_flag_97c.py).
	{
		Builder tb(1);
		tb.entry(0);
		tb.op(setNumber).u16(0x4046).u16(4355).op(atTarget).u8(3).u16(0x4080);
		tb.op(atTarget).u8(0).u16(0x4081).op(clearFlag614).op(cmd::end);
		const Blob tf = tb.done();
		script::ScriptState ts;
		PT_CHECK(script::setFlag(ts, 0x97C, true) && script::setFlag(ts, 0x97D, true));
		PT_CHECK(script::start(ts, one(tf), {0, 0, 0}) && script::step(ts, commands, one(tf), {}) && ts.contexts.empty());
		PT_CHECK(script::variable(ts, 0x4080).value_or(9) == 1 && script::variable(ts, 0x4081).value_or(9) == 0);
		PT_CHECK(!script::flag(ts, 0x97C).value_or(true) && script::flag(ts, 0x97D).value_or(false));
		Builder bad(1);
		bad.entry(0);
		bad.op(atTarget).u8(4).u16(0x4080).op(cmd::end);
		script::ScriptState none;
		PT_CHECK(!runAll(none, bad.done()));
	}
	// 43 shows its message whole at once and goes on in the same frame (tools/harness/script_message_at_once.py).
	{
		Builder ab(1);
		ab.entry(0);
		ab.op(showMessageAtOnce).u8(9).op(showMessageAtOnce).u8(5).op(cmd::end);
		const Blob af = ab.done();
		script::ScriptState as;
		PT_CHECK(script::start(as, one(af), {0, 0, 0}) && script::step(as, commands, one(af), {}) && as.contexts.empty());
		PT_CHECK(as.message && as.message->index == 5 && as.message->atOnce && !as.message->otherGlyphs && as.windowOpen);
		as.message->otherGlyphs = true;
		PT_CHECK(script::load(script::save(as)) == as);
	}
	// 540 asks whoever keeps the save to start roaming Pokémon, in order, in the same frame; past 5 is refused
	// (tools/harness/script_roamer.py).
	{
		Builder rb(1);
		rb.entry(0);
		rb.op(startRoamer).u8(3).op(startRoamer).u8(4).op(startRoamer).u8(5).op(cmd::end);
		const Blob rf = rb.done();
		script::ScriptState rs;
		PT_CHECK(script::start(rs, one(rf), {0, 0, 0}) && script::step(rs, commands, one(rf), {}) && rs.contexts.empty());
		PT_CHECK((rs.roamersStarted == std::vector<std::uint8_t>{3, 4, 5}) && script::load(script::save(rs)) == rs);
		Builder bad(1);
		bad.entry(0);
		bad.op(startRoamer).u8(6).op(cmd::end);
		script::ScriptState none;
		PT_CHECK(!runAll(none, bad.done()));
	}
	// 791 writes the player's tile x, height in whole tiles (halved toward zero) and tile z, in the same frame; with no
	// field given it is refused (tools/harness/script_player_place.py).
	{
		Builder pp(1);
		pp.entry(0);
		pp.op(playerPlace).u16(0x8004).u16(0x8005).u16(0x8006).op(cmd::end);
		const Blob ppf = pp.done();
		const auto placed = [&](std::int32_t height) -> std::optional<std::array<std::uint16_t, 3>> {
			script::ScriptState ps;
			script::Input in;
			in.playerAt = std::array<std::uint16_t, 2>{300, 502};
			in.playerGridHeight = height;
			if (!script::start(ps, one(ppf), {0, 0, 0}) || !script::step(ps, commands, one(ppf), in) ||
				!ps.contexts.empty()) {
				return std::nullopt;
			}
			return std::array<std::uint16_t, 3>{*script::variable(ps, 0x8004), *script::variable(ps, 0x8005),
												*script::variable(ps, 0x8006)};
		};
		using Place = std::array<std::uint16_t, 3>;
		PT_CHECK((placed(7) == Place{300, 3, 502}) && (placed(8) == Place{300, 4, 502}));
		PT_CHECK((placed(-3) == Place{300, 0xFFFF, 502}) && (placed(0) == Place{300, 0, 502}));
		script::ScriptState none;
		PT_CHECK(!runAll(none, ppf));
	}
	// 693 asks the field to keep a zone and a tile (values) as its escape point, in the same frame
	// (tools/harness/script_escape_point.py).
	{
		Builder eb(1);
		eb.entry(0);
		eb.op(setNumber).u16(0x8004).u16(266).op(setEscapePoint).u16(0x8004).u16(762).u16(714).op(cmd::end);
		const Blob ef = eb.done();
		script::ScriptState es;
		PT_CHECK(script::start(es, one(ef), {0, 0, 0}) && script::step(es, commands, one(ef), {}) && es.contexts.empty());
		PT_CHECK((es.escapePoint == script::EscapePoint{266, 762, 714}) && script::load(script::save(es)) == es);
	}
	// 235 asks for the white-out and yields; whoever runs the field makes it in place of the script.
	{
		Builder wo(1);
		wo.entry(0);
		wo.op(whiteOut);
		wo.op(cmd::end);
		const Blob wof = wo.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(wof), {0, 0, 0}) && script::step(e, commands, one(wof), {}));
		PT_CHECK(e.whiteOut && e.contexts.size() == 1);
	}

	// 466 adds to an accessory's count up to 9, and owns ids 61-99; 469 records each new backdrop's order
	// (script-commands/400-499.md, Commands 466 and 469). Operands are values: 0x8004 holds 60.
	{
		Builder fc(1);
		fc.entry(0);
		fc.op(setNumber).u16(0x8004).u16(60);
		fc.op(giveAccessory).u16(4).u16(1);
		fc.op(giveAccessory).u16(4).u16(9);
		fc.op(giveAccessory).u16(70).u16(1);
		fc.op(giveAccessory).u16(0x8004).u16(3);
		fc.op(giveBackdrop).u16(0);
		fc.op(giveBackdrop).u16(5);
		fc.op(giveBackdrop).u16(0);
		fc.op(cmd::end);
		script::ScriptState e;
		PT_CHECK(runAll(e, fc.done()));
		std::array<std::uint8_t, script::kAccessoryIds> counts{};
		counts[4] = 9;
		counts[60] = 3;
		counts[70] = 1;
		PT_CHECK(e.accessories == counts);
		PT_CHECK(e.backdrops[0] == 0 && e.backdrops[5] == 1 &&
				 std::ranges::count(e.backdrops, script::kBackdropNotOwned) == script::kBackdropCount - 2);
		PT_CHECK(script::load(script::save(e)) == e);
		for (const auto &[command, id] : {std::pair{giveAccessory, 100}, {giveBackdrop, 18}}) {
			Builder bad(1);
			bad.entry(0);
			bad.op(command).u16(static_cast<std::uint16_t>(id));
			if (command == giveAccessory) {
				bad.u16(1);
			}
			bad.op(cmd::end);
			script::ScriptState refused;
			PT_CHECK(!runAll(refused, bad.done()));
		}
	}

	// 51 opens the window and goes on; 52 closes it.
	Builder wn(1);
	wn.entry(0);
	wn.op(openWindow);
	wn.op(setNumber).u16(0x8004).u16(1);
	wn.op(cmd::end);
	script::ScriptState opened;
	PT_CHECK(runAll(opened, wn.done()) && opened.windowOpen && script::variable(opened, 0x8004) == 1);

	// 230 shows the trainer's line of that kind from the trainers' bank and waits until it is out; no such line is an
	// empty one, and no trainer messages given stops it.
	Builder tl(1);
	tl.entry(0);
	tl.op(setNumber).u16(0x8005).u16(2);
	tl.op(trainerLine).u16(14).u16(0x8005);
	tl.op(closeMessage);
	tl.op(cmd::end);
	const Blob tlf = tl.done();
	script::Input lines;
	lines.trainerText = [](std::uint16_t trainer, std::uint16_t kind) -> std::optional<std::uint16_t> {
		if (trainer == 14 && kind == 2)
			return 62;
		return std::nullopt;
	};
	script::ScriptState said;
	PT_CHECK(script::start(said, one(tlf), {0, 0, 0}) && script::step(said, commands, one(tlf), lines));
	PT_CHECK((said.message == script::Message{script::kTrainerBank, 62}) && said.windowOpen && said.contexts.size() == 1);
	lines.messageOut = true;
	PT_CHECK(script::step(said, commands, one(tlf), lines) && said.contexts.empty() && !said.message && !said.windowOpen);
	script::ScriptState noLine;
	lines.trainerText = [](std::uint16_t, std::uint16_t) { return std::optional<std::uint16_t>{}; };
	lines.messageOut = false;
	PT_CHECK(script::start(noLine, one(tlf), {0, 0, 0}) && script::step(noLine, commands, one(tlf), lines));
	PT_CHECK((noLine.message == script::Message{script::kTrainerBank, script::kNoLine}) && noLine.windowOpen);
	lines.messageOut = true;
	PT_CHECK(script::step(noLine, commands, one(tlf), lines) && noLine.contexts.empty() && !noLine.message);
	script::ScriptState noText;
	PT_CHECK(script::start(noText, one(tlf), {0, 0, 0}) && !script::step(noText, commands, one(tlf)));

	// 231 and 232 give the message kinds for the event's trainer: single, first of a double pair, second.
	for (const auto &[command, number, want] :
		 {std::tuple{trainerKinds, std::uint16_t{3013}, std::array<int, 3>{0, 2, 0}}, {trainerKinds, 3014, {3, 5, 6}},
		  {trainerKinds, 5014, {7, 9, 10}}, {otherTrainerKinds, 3013, {0x11, 0, 0}}, {otherTrainerKinds, 3014, {0x12, 0, 6}},
		  {otherTrainerKinds, 5014, {0x13, 0, 10}}}) {
		Builder kb(1);
		kb.entry(0);
		kb.op(command).u16(0x8004).u16(0x8005).u16(0x8006);
		kb.op(cmd::end);
		const Blob kf = kb.done();
		script::ScriptState e;
		e.number = number;
		PT_CHECK(script::start(e, one(kf), {0, 0, 0}) && script::step(e, commands, one(kf), withTrainers));
		PT_CHECK(script::variable(e, 0x8004) == want[0] && script::variable(e, 0x8005) == want[1] &&
				 script::variable(e, 0x8006) == want[2]);
	}

	// 54 builds a board and shows its message, waiting until it is out; 56 3 posts an open, which 57 waits for: it is
	// served 6 steps after it is posted, and the script goes on 4 steps after that; 56 4 removes the board, and 57 then
	// does not wait.
	Builder bd(1);
	bd.entry(0);
	bd.op(showBoard).u8(3).u8(1).u16(0).u16(0x800C);
	bd.op(boardRequest).u8(3);
	bd.op(waitBoard);
	bd.op(setNumber).u16(0x8004).u16(1);
	bd.op(boardRequest).u8(4);
	bd.op(waitBoard);
	bd.op(setNumber).u16(0x8005).u16(1);
	bd.op(cmd::end);
	const Blob bdf = bd.done();
	script::ScriptState sb;
	script::Input out;
	out.messageOut = true;
	PT_CHECK(script::start(sb, one(bdf), {0, 0, 0}) && script::step(sb, commands, one(bdf)));
	PT_CHECK((sb.board == script::Board{1, 0, 0, 0}) && (sb.message == script::Message{0, 3}));
	PT_CHECK(script::step(sb, commands, one(bdf), out) && sb.board && sb.board->request == 3);
	int steps = 0;
	std::vector<int> under{script::boardUnder(*sb.board)};
	while (steps < 20 && !sb.contexts.empty()) {
		PT_CHECK(script::step(sb, commands, one(bdf), out));
		++steps;
		if (sb.board) {
			under.push_back(script::boardUnder(*sb.board));
		}
	}
	// It slides up 16 pixels every other frame, and stands.
	PT_CHECK(under.size() > 7 && std::ranges::equal(std::span(under).first(7), std::array{48, 32, 32, 16, 16, 0, 0}));
	PT_CHECK(under.back() == 0 && script::boardUnder({2, 0, script::boardRequest::kClose, 3, true}) == 32);
	PT_CHECK(steps == script::kBoardFrames + script::kAfterServe && sb.contexts.empty() && !sb.board && !sb.message);
	PT_CHECK(script::variable(sb, 0x8004) == 1 && script::variable(sb, 0x8005) == 1);
	for (const auto &bad : {std::pair{std::uint8_t{3}, std::uint8_t{5}}, {std::uint8_t{4}, std::uint8_t{3}}}) {
		Builder bb(1);
		bb.entry(0);
		bb.op(showBoard).u8(0).u8(bad.first).u16(0).u16(0x800C);
		bb.op(boardRequest).u8(bad.second);
		bb.op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, bb.done()));
	}
	// 55 builds a board with no message, its build request served at the next step, where 57 lets the script on
	// (tools/harness/script_board55.py); a style past 3 stops.
	{
		Builder b5(1);
		b5.entry(0);
		b5.op(buildBoard).u8(2).u16(0x8004).op(waitBoard).op(setNumber).u16(0x8005).u16(1).op(cmd::end);
		const Blob b5f = b5.done();
		script::ScriptState s5;
		PT_CHECK(script::start(s5, one(b5f), {0, 0, 0}) && script::step(s5, commands, one(b5f)));
		PT_CHECK((s5.board == script::Board{2, 0x8004, 1, 0}) && !s5.message && s5.contexts.size() == 1);
		PT_CHECK(script::load(script::save(s5)) == s5);
		PT_CHECK(script::step(s5, commands, one(b5f)) && s5.contexts.empty() && s5.board && s5.board->request == 0);
		PT_CHECK(script::variable(s5, 0x8005) == 1);
		Builder b3(1);
		b3.entry(0);
		b3.op(buildBoard).u8(4).u16(0).op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, b3.done()));
	}
	Builder nb(1);
	nb.entry(0);
	nb.op(boardRequest).u8(3);
	nb.op(cmd::end);
	script::ScriptState noBoard;
	PT_CHECK(!runAll(noBoard, nb.done()));

	// 59 waits for the player to leave the sign: A or B give 0, a direction 0 and turns the player (up before down,
	// left, right), X 1. 58 shows a page on the board and gives 2 once it is out; A does not end it.
	const auto signWait = [&](bool page, std::vector<script::Input> frames) {
		Builder sw(1);
		sw.entry(0);
		sw.op(showBoard).u8(3).u8(0).u16(0).u16(0x800C);
		if (page) {
			sw.op(boardPage).u8(5).u16(0x8004);
		} else {
			sw.op(leaveSign).u16(0x8004);
		}
		sw.op(cmd::end);
		const Blob swf = sw.done();
		script::ScriptState e;
		script::Input shown;
		shown.messageOut = true;
		PT_CHECK(script::start(e, one(swf), {0, 0, 0}) && script::step(e, commands, one(swf)) &&
				 script::step(e, commands, one(swf), shown));
		for (const script::Input &in : frames) {
			PT_CHECK(script::step(e, commands, one(swf), in));
		}
		return e;
	};
	const auto keys = [](std::uint16_t k, bool textOut = false) {
		script::Input in;
		in.pressed = k;
		in.messageOut = textOut;
		return in;
	};
	const auto answer = [](const script::ScriptState &e) {
		return e.contexts.empty() ? static_cast<int>(*script::variable(e, 0x8004)) : -1;
	};
	using namespace script::pad;
	PT_CHECK(answer(signWait(false, {keys(0), keys(0)})) == -1);
	PT_CHECK(answer(signWait(false, {keys(0), keys(a)})) == 0 && answer(signWait(false, {keys(b)})) == 0);
	for (const auto &[k, facing] : {std::pair{up, 0}, {down, 1}, {left, 2}, {right, 3}, {up | down, 0},
									{left | right, 2}, {x | right, 3}}) {
		const auto e = signWait(false, {keys(static_cast<std::uint16_t>(k))});
		PT_CHECK(answer(e) == 0 && e.turnPlayer == facing);
	}
	const auto byX = signWait(false, {keys(x)});
	PT_CHECK(answer(byX) == 1 && !byX.turnPlayer && byX.board);
	const auto paged = signWait(true, {});
	PT_CHECK(answer(paged) == -1 && (paged.message == script::Message{0, 5}));
	PT_CHECK(answer(signWait(true, {keys(a), keys(0, true)})) == 2);
	PT_CHECK(answer(signWait(true, {keys(a), keys(left)})) == 0 && signWait(true, {keys(left)}).turnPlayer == 2);
	PT_CHECK(answer(signWait(true, {keys(x)})) == 1);
	Builder np(1);
	np.entry(0);
	np.op(boardPage).u8(5).u16(0x8004);
	np.op(cmd::end);
	script::ScriptState noPage;
	PT_CHECK(!runAll(noPage, np.done()));
	Builder nv(1);
	nv.entry(0);
	nv.op(leaveSign).u16(0x1234);
	nv.op(cmd::end);
	script::ScriptState noVariable;
	PT_CHECK(!runAll(noVariable, nv.done()));

	// 62 shows the YES/NO menu and waits: A gives the entry under the cursor (0 YES, 1 NO), B gives 1; up and down
	// move the cursor and stop at the ends; the script goes on a step after the answer.
	const auto ask = [&](std::vector<std::uint16_t> frames) {
		Builder yn(1);
		yn.entry(0);
		yn.op(yesNo).u16(0x8004);
		yn.op(cmd::end);
		const Blob ynf = yn.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(ynf), {0, 0, 0}) && script::step(e, commands, one(ynf)));
		PT_CHECK(e.choice == 0);
		for (const std::uint16_t k : frames) {
			PT_CHECK(script::step(e, commands, one(ynf), keys(k)));
		}
		return e;
	};
	PT_CHECK(answer(ask({0, x, left, right, 0})) == -1);
	PT_CHECK(answer(ask({a, 0})) == 0 && answer(ask({b, 0})) == 1 && answer(ask({down, a, 0})) == 1);
	PT_CHECK(answer(ask({down, down, a, 0})) == 1 && answer(ask({down, up, a, 0})) == 0 && answer(ask({up, a, 0})) == 0);
	// 1500 is heard on a move, on A and on B; not on a key that moves nothing (tools/harness/audio_menus.py).
	const std::vector<std::uint16_t> once{1500};
	PT_CHECK(ask({down}).sounds == once && ask({a}).sounds == once && ask({b}).sounds == once);
	PT_CHECK(ask({up}).sounds.empty() && ask({x, left, right}).sounds.empty());
	const auto oneStep = ask({a});
	PT_CHECK(!oneStep.choice && !oneStep.contexts.empty() && script::variable(oneStep, 0x8004) == 0);
	const auto onNo = ask({down});
	PT_CHECK(onNo.choice == 1 && !onNo.contexts.empty());
	Builder nq(1);
	nq.entry(0);
	nq.op(yesNo).u16(0x1234);
	nq.op(cmd::end);
	script::ScriptState noAnswer;
	PT_CHECK(!runAll(noAnswer, nq.done()));

	// 188 starts a fade and goes on; 189 waits until 2 × steps × step frames + 3 frames after the 188. A colour of
	// 0x7FFF is white, 0xFFFF keeps the last fade's colour, any other is black.
	const auto faded = [&](std::uint16_t count, std::uint16_t frames, std::uint16_t kind, std::uint16_t colour,
						   std::optional<script::Fade> before) {
		Builder fb(1);
		fb.entry(0);
		fb.op(startFade).u16(count).u16(frames).u16(kind).u16(colour);
		fb.op(waitFade);
		fb.op(cmd::end);
		const Blob fbf = fb.done();
		script::ScriptState e;
		e.fade = before;
		PT_CHECK(script::start(e, one(fbf), {0, 0, 0}));
		int took = 0;
		for (; took < 100 && !e.contexts.empty(); ++took) {
			PT_CHECK(script::step(e, commands, one(fbf)));
		}
		return std::pair{took - 1, e.fade};
	};
	const script::Fade whiteIn{true, true, 1, 1, 0};
	PT_CHECK(faded(1, 1, 0, 0, {}) == (std::pair{5, std::optional{script::Fade{false, false, 1, 1, 5}}}));
	PT_CHECK(faded(2, 3, 1, 0x7FFF, {}) == (std::pair{15, std::optional{script::Fade{true, true, 2, 3, 15}}}));
	PT_CHECK(faded(1, 1, 0, 0xFFFF, whiteIn).second->white && !faded(1, 1, 0, 0xFFFF, {}).second->white);
	PT_CHECK(!faded(1, 1, 0, 0x001F, whiteIn).second->white);
	// Kind 20, the Contest Hall's wedge, is a fade out of the same length (tools/harness/script_contest_words.py).
	PT_CHECK(faded(6, 1, 20, 0, {}) == (std::pair{15, std::optional{script::Fade{false, false, 6, 1, 15}}}));
	for (const auto &bad : {std::array<std::uint16_t, 3>{0, 1, 0}, {1, 0, 0}, {1, 1, 2}}) {
		Builder bf(1);
		bf.entry(0);
		bf.op(startFade).u16(bad[0]).u16(bad[1]).u16(bad[2]).u16(0);
		bf.op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, bf.done()));
	}
	Builder fadeless(1);
	fadeless.entry(0);
	fadeless.op(waitFade);
	fadeless.op(cmd::end);
	const Blob fadelessFile = fadeless.done();
	script::ScriptState noFade;
	PT_CHECK(script::start(noFade, one(fadelessFile), {0, 0, 0}));
	int fadelessSteps = 0;
	for (; fadelessSteps < 10 && !noFade.contexts.empty(); ++fadelessSteps) {
		PT_CHECK(script::step(noFade, commands, one(fadelessFile)));
	}
	PT_CHECK(fadelessSteps - 1 == static_cast<int>(script::kFadeTail));

}
