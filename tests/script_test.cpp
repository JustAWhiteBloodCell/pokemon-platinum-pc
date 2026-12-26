// The script runner on scripts built here; and, when PT_ROM names the player's ROM, every entry of every script file
// run until it ends or stops, with the commands that stop the most listed (docs/design/script-runner.md, Coverage).

#include "script_test_parts.h"

namespace {

void variablesAndFlags() {
	script::ScriptState s;
	PT_CHECK(script::setVariable(s, 0x4000, 7));
	PT_CHECK(script::setVariable(s, 0x411F, 8));
	PT_CHECK(script::setVariable(s, 0x800D, 9));
	PT_CHECK(!script::setVariable(s, 0x4120, 1));
	PT_CHECK(!script::setVariable(s, 0x800E, 1));
	PT_CHECK(!script::setVariable(s, 0x3FFF, 1));
	PT_CHECK(script::variable(s, 0x4000) == 7 && script::variable(s, 0x800D) == 9);
	PT_CHECK(script::value(s, 0x3FFF) == 0x3FFF && script::value(s, 0x411F) == 8);
	PT_CHECK(!script::value(s, 0x7000) && !script::value(s, 0x4120));
	// Past the temporaries an operand is the number itself (tools/harness/script_plain_values.py).
	PT_CHECK(script::value(s, 0x800E) == 0x800E && script::value(s, 0xFFFE) == 0xFFFE);

	PT_CHECK(script::setFlag(s, 0, true));
	PT_CHECK(script::flag(s, 0) == false);
	PT_CHECK(script::setFlag(s, 2911, true) && script::flag(s, 2911) == true);
	PT_CHECK(script::setFlag(s, 0x403F, true) && script::flag(s, 0x403F) == true);
	PT_CHECK(script::flag(s, 0x403E) == false);
	PT_CHECK(script::setFlag(s, 0x403F, false) && script::flag(s, 0x403F) == false);
	PT_CHECK(!script::setFlag(s, 2912, true) && !script::flag(s, 0x4040));
}

void saveAndLoad() {
	script::ScriptState s;
	PT_CHECK(script::setVariable(s, 0x4005, 1234));
	PT_CHECK(script::setVariable(s, 0x8003, 77));
	PT_CHECK(script::setFlag(s, 100, true));
	PT_CHECK(script::setFlag(s, 0x4001, true));
	script::Context c;
	c.file = 3;
	c.messages = 4;
	c.entry = 5;
	c.position = 0x123;
	c.stack = {10, 20};
	c.compare = script::Compare::Greater;
	c.wait = 6;
	c.until = script::Until::Leave;
	c.answer = 0x4080;
	s.contexts = {c, script::Context{}};
	s.sounds = {1500, 7};
	s.cries = {25};
	s.items = {script::ItemChange{17, 3, false}, script::ItemChange{4, 1, true}};
	s.removed = {3, 0};
	s.message = script::Message{12, 3, true};
	s.held = true;
	s.turnToPlayer = true;
	s.buffers[4] = script::Text::PlayerName;
	s.buffers[1] = script::Text::RivalName;
	s.buffers[2] = script::Text::Letters;
	s.bufferLetters[2] = {0x13E, 0x16F, 0x16C};
	s.dayNumber = 0x282055AA;
	s.gender = 1;
	s.number = 3005;
	s.calling = true;
	s.moves = {script::MoveRequest{4, {{12, 2}, {1, 1}}}, script::MoveRequest{255, {}}};
	s.moving = 3;
	s.trainerMusic = 300;
	s.chatter.assign(script::kChatterBytes, 0x7A);
	s.chatterRate = 0x8123;
	s.battle = script::BattleRequest{5, 9, 14};
	s.battleResult = 2;
	s.windowOpen = true;
	s.board = script::Board{1, 7, 3, 2, true};
	s.settleTalker = true;
	s.turnPlayer = 2;
	s.choice = 1;
	s.fade = script::Fade{true, true, 4, 2, 9};
	s.heal = true;
	s.playerChanges = 0x101;
	s.handingOver = true;
	s.healMachine = script::HealMachine{3, 40};
	s.playing = {0, 0, 5, 0, script::kEndless, 0, 0, 9};
	s.soundCycles = 1234;
	s.jingleWait = 15;
	s.musicPaused = true;
	s.musicStopped = true;
	s.music = 1098;
	s.section12Mark = true;
	s.lift = true;
	s.groundShows = {script::GroundShow::ShowAll, script::GroundShow::HideLifted};
	s.placements = {{0, 6, 0, 7, 3}, {255, 1, 2, 3, 0}};
	s.templateMoves = {{0, 6, 7}, {3, 0, 0, script::TemplateMove::What::Movement, 15}};
	s.warpChanges = {{1, 273}, {3, 270}};
	s.warpMoves = {{1, 7, 9}, {20, 0, 0xFFFF}};
	s.additions = {{0, 0}, {4, 2}};
	s.fieldSeed = 0x12345678;
	s.shop = script::Shop{false, 8};
	s.goodsShop = script::GoodsShop{2, 6};
	s.tramStop = 1;
	s.walkways = script::Walkways{2, 3, script::WalkwayTurn{2, 65}};
	s.giratinaForms = script::GiratinaForms::Other;
	s.deoxysForm = 3;
	s.friendshipGains = {{1, 5}, {0, 200}};
	s.listedPeople = {{131, false}, {130, true}};
	s.peopleShown = {{3, false}, {3, true}};
	s.blink = script::Blink{4, 10, 2, true};
	s.escapePoint = script::EscapePoint{266, 762, 714};
	s.roamersStarted = {3, 4, 5};
	s.soundsStopped = {0x5DC};
	s.berriesPlanted = {1, 64};
	s.mulchLaid = 0;
	s.berriesPicked = true;
	s.watering = script::Watering{script::WateringPhase::Stepping, 12, 25, 1};
	s.screen = script::Screen::CardPick;
	s.mysteryGiftGiven = true;
	s.returnPoint = script::ReturnPoint{11, 2, 18, 2, 1};
	s.floorBox = script::FloorBox{20, 1, 0x40CE, 0x40CE};
	s.orbsBack = true;
	s.summaryShown = 4;
	s.contestPick = script::ContestPick{.cursor = 2, .summary = true, .dayCare = true};
	s.warpTo = script::WarpTo{411, 5, 6, 3};
	s.sail = script::Sail{3, 3, 288, 100, 502, 981};
	s.recordsScreen = 5;
	s.frontierRecord = script::FrontierRecord{1, 6, 9};
	s.towerRecord = script::TowerRecord{1, 0x105};
	s.menu = script::Menu{20, 1, 1, true, 0x8004, 361, {{0, 7}, {1, 9}}, true, 3, true, false};
	s.journal = {.year = 26, .month = 12, .weekday = 4, .day = 24, .zone = 411, .pokemonKind = 1, .pokemonLook = 0x46,
				 .pokemonSpecies = 396, .trainer = 3, .trainerZone = 412};
	s.journal.deeds = {{{0x10, 0, 0}, {10, 246, 5}}};
	s.journal.link[7] = 9;
	s.mapWins = 4;
	s.martBought = 2;
	s.martSold = 1;
	s.group1[0] = script::Record{1, 3, {}, 0, 0};
	s.kindBytes = {0, 5, 0, 0, 1, 0};
	s.group2[1] = script::Record{6, 2, {4, 1, 1, 26}, 5, 1};
	s.buffers[2] = script::Text::ItemWithArticle;
	s.bufferValues[2] = 17;
	auto bytes = script::save(s);
	auto back = script::load(bytes);
	PT_CHECK(back && *back == s);
	s.message.reset();
	PT_CHECK(script::load(script::save(s)) == s);

	for (std::size_t cut = 0; cut < bytes.size(); cut += 7) {
		PT_CHECK(!script::load(std::span(bytes).first(cut)));
	}
	auto damaged = bytes;
	damaged[20] ^= 1;
	PT_CHECK(!script::load(damaged));
	auto other = bytes;
	other[4] ^= 0x80u;  // another version, with a checksum that matches it
	std::uint32_t h = 2166136261u;
	for (std::size_t i = 0; i + 4 < other.size(); ++i) {
		h = (h ^ other[i]) * 16777619u;
	}
	test::put32(other, other.size() - 4, h);
	PT_CHECK(!script::load(other));
}

// Variables, a comparison, a jump-if, flags, a call-if into a subroutine and back.
void flow() {
	flow1();
	flow2();
	flow3();
	flow4();
	flow5();
	flow6();
	tvSet();
	linkAlone();
	facilities();
}

// Every way a script can stop with an error, each naming what went wrong.
void errors() {
	const auto stops = [](Builder f, std::uint16_t command, bool isUnknown) {
		const Blob file = f.done();
		// start() walks the file first and refuses most of these, so the context is made by hand, at entry 0, to
		// reach the runner's own checks.
		script::ScriptState s;
		script::Context at;
		at.position = 6;
		s.contexts.push_back(at);
		script::Result<void> r;
		for (int frame = 0; frame < 4 && r && !s.contexts.empty(); ++frame)
			r = script::step(s, script::Commands::engine(), one(file));
		PT_CHECK(!r);
		if (!r) {
			PT_CHECK(r.error().command == command && r.error().unknown == isUnknown);
			PT_CHECK(r.error().message.contains(std::to_string(command)));
		}
		return s;
	};

	{
		Builder f(1);
		f.entry(0);
		f.op(setNumber).u16(0x4000).u16(1);
		f.op(unknown).u8(0).u16(0);
		f.op(cmd::end);
		auto s = stops(f, unknown, true);
		// The context stays, at the unknown command, after what ran before it.
		PT_CHECK(s.contexts.size() == 1 && s.contexts[0].position == 6 + 6);
		PT_CHECK(script::variable(s, 0x4000) == 1);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(static_cast<std::uint16_t>(cmd::count));  // past the game's table
		stops(f, static_cast<std::uint16_t>(cmd::count), true);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(cmd::jump);
		test::append32(f.b, 0x1000);
		stops(f, cmd::jump, false);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(cmd::back);
		stops(f, cmd::back, false);
	}
	{
		Builder f(1);
		f.entry(0);
		f.label("again");
		f.op(cmd::call).to("again");  // calls itself until the stack is full
		stops(f, cmd::call, false);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(cmd::jumpIf).u8(6).to("x");
		f.label("x");
		f.op(cmd::end);
		stops(f, cmd::jumpIf, false);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(compareNumber).u16(0x100).u16(1);  // a number where a variable must be
		f.op(cmd::end);
		stops(f, compareNumber, false);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(setFlag).u16(3000);  // between the saved and the temporary flags
		f.op(cmd::end);
		stops(f, setFlag, false);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(setNumber).u16(0x4000);  // its last operand cut off
		stops(f, setNumber, false);
	}
	{
		// A loop that never yields fails at the frame's limit.
		Builder f(1);
		f.entry(0);
		f.label("top");
		f.op(cmd::jump).to("top");
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		auto r = script::step(s, script::Commands::engine(), one(file));
		PT_CHECK(!r && r.error().message.contains("without yielding"));
	}
	{
		script::ScriptState s;
		Builder f(1);
		f.entry(0);
		f.op(cmd::end);
		const Blob file = f.done();
		PT_CHECK(!script::start(s, one(file), {0, 0, 1}));
		PT_CHECK(!script::start(s, one(file), {1, 0, 0}));
		PT_CHECK(s.contexts.empty());
	}
}

// A meaning set beside the engine's that yields and waits: the context sits out its frames, others run.
void waits() {
	auto commands = script::Commands::engine();
	auto pause = static_cast<std::uint16_t>(formats::command::count - 1);  // the last command with no meaning yet
	while (std::ranges::contains(commands.known(), pause)) {
		--pause;
	}
	commands.set(pause, [](script::Machine &m) -> script::Result<script::Flow> {
		auto frames = m.u16();
		if (!frames) {
			return std::unexpected(frames.error());
		}
		m.context().wait = *frames;
		return script::Flow::Yield;
	});
	PT_CHECK(std::ranges::contains(commands.known(), pause));
	PT_CHECK(!std::ranges::contains(script::Commands::engine().known(), pause));

	Builder g(2);
	g.entry(0);
	g.op(pause).u16(2);
	g.op(setNumber).u16(0x4000).u16(1);
	g.op(cmd::end);
	g.entry(1);
	g.label("top");
	g.op(add).u16(0x4001).u16(1);
	g.op(compareNumber).u16(0x4001).u16(4);
	g.op(cmd::jumpIf).u8(1).to("out");
	g.op(pause).u16(0);
	g.op(cmd::jump).to("top");
	g.label("out");
	g.op(cmd::end);
	const Blob file = g.done();

	script::ScriptState s;
	PT_CHECK(script::start(s, one(file), {0, 0, 0}));
	PT_CHECK(script::start(s, one(file), {0, 0, 1}));
	std::vector<std::pair<std::uint16_t, std::uint16_t>> seen;
	for (int frame = 0; frame < 6; ++frame) {
		PT_CHECK(script::step(s, commands, one(file)));
		seen.emplace_back(*script::variable(s, 0x4000), *script::variable(s, 0x4001));
	}
	// Frame 0: entry 0 pauses for 2; entry 1 adds once and yields. Frames 1-2: entry 0 waits. Frame 3: it ends.
	const std::vector<std::pair<std::uint16_t, std::uint16_t>> expect = {{0, 1}, {0, 2}, {0, 3}, {1, 4}, {1, 4}, {1, 4}};
	PT_CHECK(seen == expect);
	PT_CHECK(s.contexts.empty());
}

// 44 asks for message n of the context's bank and waits until the box says it is out; 49 then waits for a press.
// Neither moves on early, and a press before 49 is not kept for it.
void messages() {
	Builder f(1);
	f.entry(0);
	f.op(holdPeople);
	f.op(facePlayer);
	f.op(showMessage).u8(5);
	f.op(waitPress);
	f.op(setNumber).u16(0x4000).u16(1);
	f.op(closeMessage);
	f.op(releasePeople);
	f.op(setNumber).u16(0x4001).u16(1);
	f.op(cmd::end);
	const Blob file = f.done();
	const auto commands = script::Commands::engine();
	script::ScriptState s;
	PT_CHECK(script::start(s, one(file), {0, 7, 0}));
	const auto at = [&](script::Input in) { PT_CHECK(script::step(s, commands, one(file), in)); };
	// 96 holds everyone and waits until no one is mid-step: a frame to clear the player's mark, then polls; the poll
	// that finds no one moving ends the frame (open-items.md, O34).
	at({});
	PT_CHECK(s.held && s.contexts[0].until == script::Until::Still && !s.message);
	at({false, false, true});  // the player's mark cleared
	PT_CHECK(s.contexts[0].until == script::Until::Still && !s.message);
	at({true, true, false});  // someone mid-step
	PT_CHECK(s.contexts[0].until == script::Until::Still && !s.message);
	at({false, false, true});  // no one: the wait is over, and the frame ends there
	PT_CHECK(s.contexts[0].until == script::Until::Frames && !s.message && !s.turnToPlayer);
	at({});
	// The next frame, 104 asks for the turn and 44 runs.
	PT_CHECK(s.turnToPlayer && s.message == (script::Message{7, 5}));
	PT_CHECK(s.message == (script::Message{7, 5}) && s.contexts.size() == 1);
	PT_CHECK(s.contexts[0].until == script::Until::MessageOut);
	at({false, true, false});  // a press while the text comes out does not end 44
	at({});
	PT_CHECK(s.contexts[0].until == script::Until::MessageOut);
	at({true, false, false});  // out: 49 runs and waits
	PT_CHECK(s.contexts[0].until == script::Until::Press && script::variable(s, 0x4000) == 0);
	at({true, false, false});
	at({});
	PT_CHECK(s.contexts.size() == 1 && script::variable(s, 0x4000) == 0);
	at({false, true, false});
	// 52 closes the box and does not wait: the script runs to its end in the same frame.
	PT_CHECK(s.contexts.empty() && script::variable(s, 0x4000) == 1 && script::variable(s, 0x4001) == 1);
	PT_CHECK(!s.message.has_value() && !s.held);
}

// A wait inside a call keeps the call: the return after it goes back to the caller.
void waitInCall() {
	Builder f(1);
	f.entry(0);
	f.op(cmd::call).to("sub");
	f.op(setNumber).u16(0x4001).u16(1);
	f.op(cmd::end);
	f.label("sub");
	f.op(waitFade);
	f.op(cmd::back);
	const Blob file = f.done();
	script::ScriptState s;
	PT_CHECK(script::start(s, one(file), {0, 0, 0}));
	for (int n = 0; n < 10 && !s.contexts.empty(); ++n) {
		PT_CHECK(script::step(s, script::Commands::engine(), one(file)));
	}
	PT_CHECK(s.contexts.empty() && script::variable(s, 0x4001) == 1);
}

// The same state and the same scripts give the same next state, byte for byte.
void deterministic() {
	Builder f(1);
	f.entry(0);
	f.op(setNumber).u16(0x4000).u16(3);
	f.op(cmd::call).to("sub");
	f.op(cmd::end);
	f.label("sub");
	f.op(add).u16(0x4000).u16(0x4000);
	f.op(cmd::back);
	const Blob file = f.done();
	script::ScriptState a, b;
	PT_CHECK(runAll(a, file) && runAll(b, file));
	PT_CHECK(script::save(a) == script::save(b));
	PT_CHECK(script::variable(a, 0x4000) == 6);
}

}  // namespace

// 94 hands its list to whoever moves the objects and counts it running; 95 waits until the count is back to 0. The
// list is read from the offset after the command; actions without a measured meaning and special objects stop.
void movements() {
	// The walk families as tools/harness/script_movement.py measured them: 4-7 64 frames a tile, down to 20-23 4.
	for (std::uint16_t code = 4; code < 24; ++code) {
		const auto a = script::action(code);
		const std::uint16_t want[] = {64, 32, 16, 8, 4};
		PT_CHECK(a && a->act == script::Act::Walk && a->direction == (code & 3) && a->tiles == 1 &&
				 a->frames == want[(code - 4) / 4]);
	}
	// The turn families: 24-27 66 frames, 28-31 34, 32-35 18, 36-39 10 and 40-43 6, facing the code's direction
	// (script_movement.py and script_movement_slides.py).
	for (std::uint16_t code = 24; code < 44; ++code) {
		const auto a = script::action(code);
		const std::uint16_t want[] = {66, 34, 18, 10, 6};
		PT_CHECK(a && a->act == script::Act::Turn && a->direction == (code & 3) && a->frames == want[(code - 24) / 4]);
	}
	PT_CHECK(!script::action(44));
	for (const auto &[code, frames] : {std::pair{60, 4}, {64, 32}, {67, 40}, {68, 40}, {70, 2}, {74, 2}}) {
		const auto a = script::action(static_cast<std::uint16_t>(code));
		PT_CHECK(a && a->act == script::Act::Wait && a->frames == frames);
	}
	PT_CHECK(script::action(71) && script::action(71)->act == script::Act::LockFacing && script::action(71)->frames == 2);
	PT_CHECK(script::action(72) && script::action(72)->act == script::Act::FreeFacing && script::action(72)->frames == 2);
	const auto build = [](std::uint16_t who, std::uint16_t action) {
		Builder f(1);
		f.entry(0);
		f.op(move).u16(who).to("list");
		f.op(waitMoves);
		f.op(setNumber).u16(0x4000).u16(1);
		f.op(cmd::end);
		f.label("list");
		f.u16(12).u16(2).u16(action).u16(1).u16(script::kMovementEnd).u16(0);
		return f.done();
	};
	{
		const Blob file = build(0x8004, 1);
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 3));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, script::Commands::engine(), one(file)));
		const std::vector<script::MoveRequest> want = {{3, {{12, 2}, {1, 1}}}};
		PT_CHECK(s.moves == want && s.moving == 1);
		s.moves.clear();
		for (int frame = 0; frame < 3; ++frame) {
			PT_CHECK(script::step(s, script::Commands::engine(), one(file)));
		}
		PT_CHECK(*script::variable(s, 0x4000) == 0 && s.contexts.size() == 1);
		// The script goes on 3 frames after the count is back to 0 (tools/harness/script_waitframes.py).
		s.moving = 0;
		for (int frame = 1; frame < 3; ++frame) {
			PT_CHECK(script::step(s, script::Commands::engine(), one(file)));
			PT_CHECK(*script::variable(s, 0x4000) == 0);
		}
		PT_CHECK(script::step(s, script::Commands::engine(), one(file)));
		PT_CHECK(*script::variable(s, 0x4000) == 1 && s.contexts.empty());
	}
	for (const auto &[who, action, says] : {std::tuple{std::uint16_t{0}, std::uint16_t{44}, "action 44"},
											std::tuple{std::uint16_t{0xF1}, std::uint16_t{1}, "no stand-in"}}) {
		const Blob file = build(who, action);
		script::ScriptState s;
		auto r = runAll(s, file);
		PT_CHECK(!r && r.error().command == move && r.error().message.contains(says));
		PT_CHECK(s.moves.empty() && s.moving == 0);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(move).u16(0).to("list");
		f.op(cmd::end);
		f.label("list");
		f.u16(12).u16(1);  // no end
		const Blob file = f.done();
		script::ScriptState s;
		auto r = runAll(s, file);
		PT_CHECK(!r && r.error().message.contains("past the file"));
	}
}

// 73 starts its sound on the sound's player, and 75 waits until that player is quiet: the clock gives 174,592 cycles an
// update against 560,190 a frame, and a sound plays from 2 updates after its frame. 75 goes on 2 steps after the step
// its player goes quiet, or 3 after it on a quiet player; 78 starts a jingle on player 2 with a countdown of 15, and 79
// waits as 75 does on player 2, then 2 steps for each count (docs/re/sound.md, Length). 123-126 ask the bag
// (script-commands/100-199.md, Commands 123 and 124, Commands 125 and 126): 123 gives n when they fit and 124 takes n
// when the first slot holds them, each as a change the bag's answers see at once; 125 tests room and 126 at least n in
// the first slot; item and n may be variables; none waits.
void bagTests() {
	bag1();
	bag2();
	bag3();
	bag4();
	bag5();
	bag6();
	bag7();
}

// 587 sets the PC's prop up under a tag where the field finds one, 588 and 589 switch its screen on and off with no
// sound, 361 waits the PC's frames and 362 frees it; with no PC near, 587 fails (tools/harness/field_pc.py).
void pcScreen() {
	const auto commands = script::Commands::engine();
	constexpr std::uint16_t setUpPc = 587, screenOn = 588, screenOff = 589, waitDoor = 361, freeDoor = 362,
							setNumber = 40;
	constexpr std::uint8_t kTag = 0x5A;
	script::Input in;
	in.pcProp = []() -> std::optional<script::PropAt> { return script::PropAt{119, 12, 3}; };
	const auto tag = [](Builder &f, std::uint16_t command) { f.op(command).u8(kTag); };
	Builder f(1);
	f.entry(0);
	tag(f, setUpPc);
	tag(f, screenOn);
	tag(f, waitDoor);
	f.op(setNumber).u16(0x4000).u16(1);
	tag(f, screenOff);
	tag(f, waitDoor);
	tag(f, freeDoor);
	f.op(setNumber).u16(0x4000).u16(2).op(cmd::end);
	const Blob file = f.done();
	script::ScriptState s;
	PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
	PT_CHECK((s.doors == std::vector{script::Door{kTag, 12, 3, 119, 0, 0}}) && s.sounds.empty());
	PT_CHECK(script::load(script::save(s)) == s);
	for (const int phase : {1, 2}) {
		int steps = 0;
		while (script::variable(s, 0x4000) != phase && steps < 60) {
			PT_CHECK(script::step(s, commands, one(file), in));
			++steps;
		}
		PT_CHECK(steps == script::kPcFrames && s.sounds.empty());
		PT_CHECK(phase == 2 ? s.doors.empty() && s.contexts.empty() : s.doors.at(0).animation == 1);
	}
	script::Input none;
	none.pcProp = []() -> std::optional<script::PropAt> { return std::nullopt; };
	script::ScriptState t;
	PT_CHECK(script::start(t, one(file), {0, 0, 0}) && !script::step(t, commands, one(file), none) && t.doors.empty());
	script::ScriptState u;
	PT_CHECK(script::start(u, one(file), {0, 0, 0}) && !script::step(u, commands, one(file), {}));
}

// 477's team pick: the screen closes with its size of distinct slots or with none; both kept by the save.
void teamPick() {
	script::ScriptState s;
	PT_CHECK(!script::teamPicked(s, std::nullopt));
	s.teamPickScreen = script::TeamPickAsk{3};
	PT_CHECK(script::load(script::save(s)) == s);
	PT_CHECK(!script::teamPicked(s, std::vector<std::uint8_t>{0, 2}) && s.teamPickScreen);
	PT_CHECK(!script::teamPicked(s, std::vector<std::uint8_t>{0, 2, 2}) && s.teamPickScreen);
	PT_CHECK(!script::teamPicked(s, std::vector<std::uint8_t>{0, 2, 6}) && s.teamPickScreen);
	PT_CHECK(script::teamPicked(s, std::vector<std::uint8_t>{4, 0, 2}) && !s.teamPickScreen);
	PT_CHECK((s.teamPick == std::vector<std::uint8_t>{4, 0, 2}) && script::load(script::save(s)) == s);
	s.teamPickScreen = script::TeamPickAsk{2};
	PT_CHECK(script::teamPicked(s, std::nullopt) && s.teamPick && s.teamPick->empty());
	std::printf("script_test: the team pick's close and save\n");
}

int main() {
	variablesAndFlags();
	saveAndLoad();
	flow();
	errors();
	waits();
	messages();
	movements();
	waitInCall();
	deterministic();
	bagTests();
	pcScreen();
	teamPick();
	playersRom();
	return test::finish("script_test");
}
