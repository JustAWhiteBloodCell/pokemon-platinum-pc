// The script runner on scripts built here, part 1 (script_test.cpp runs them; docs/design/script-runner.md).

#include "script_test_parts.h"

namespace {

// 87's sequence is the current music: 81 stops it and not the field's, which the next 81 stops; 80 and 82 leave it
// playing and make the field's current again (tools/harness/audio_seventh.py). One on another player is not played.
void currentMusic() {
	const auto commands = script::Commands::engine();
	constexpr std::uint16_t kPlayOver = 87, kPlayMusic = 80, kEndless = 1200, kEffect = 1155, kMusic = 1098;
	script::Input in;
	in.soundOf = [](std::uint16_t n) -> rom::Result<std::optional<script::SoundLength>> {
		const std::uint8_t player = n == kEndless ? script::kMusicOverPlayer : n == kMusic ? 1 : 2;
		return script::SoundLength{player, std::nullopt};
	};
	const auto ran = [&](auto write) {
		Builder b(1);
		b.entry(0);
		write(b);
		b.op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), in) && s.contexts.empty());
		return s;
	};
	const auto over = ran([&](Builder &b) { b.op(kPlayOver).u16(kEndless); });
	PT_CHECK(over.musicOver == kEndless && over.sounds.size() == 1 && script::load(script::save(over)) == over);
	PT_CHECK(!ran([&](Builder &b) { b.op(kPlayOver).u16(kEffect); }).musicOver);
	const auto stopped = ran([&](Builder &b) { b.op(kPlayOver).u16(kEndless).op(stopMusic).u16(0); });
	PT_CHECK(!stopped.musicOver && !stopped.musicStopped && stopped.sounds.empty());
	PT_CHECK(stopped.soundsStopped == std::vector{kEndless} && stopped.playing[script::kMusicOverPlayer] == 0);
	PT_CHECK(ran([&](Builder &b) { b.op(kPlayOver).u16(kEndless).op(stopMusic).u16(0).op(stopMusic).u16(0); }).musicStopped);
	const auto reloaded = ran([&](Builder &b) { b.op(stopMusic).u16(0).op(kPlayOver).u16(kEndless).op(restartMusic); });
	PT_CHECK(!reloaded.musicOver && reloaded.playing[script::kMusicOverPlayer] == 0 && !reloaded.musicStopped);
	for (const bool set : {false, true}) {
		const auto left = ran([&](Builder &b) {
			b.op(kPlayOver).u16(kEndless);
			if (set) {
				b.op(kPlayMusic).u16(kMusic);
			} else {
				b.op(restartMusic);
			}
		});
		PT_CHECK(!left.musicOver && left.soundsStopped.empty() && left.playing[script::kMusicOverPlayer] != 0);
	}
}

// The commands of Chatot's cry (tools/harness/audio_chatot_script.py). 90 with no microphone answers 0, with one 1
// and 0 while it is on; 92 packs what it heard, 4 bits a sample, and 89 then answers 1.
void chatotCry() {
	const auto commands = script::Commands::engine();
	{
		constexpr std::uint16_t kHas = 89, kStart = 90, kStop = 91, kKeep = 92;
		Builder f(1);
		f.entry(0);
		f.op(kHas).u16(0x4080).op(kStart).u16(0x4081).op(kStart).u16(0x4082).op(kStop).op(kKeep);
		f.op(kHas).u16(0x4083).op(cmd::end);
		const Blob file = f.done();
		const std::array<std::int8_t, 5> heard{-128, 127, -15, 16, -17};
		for (const bool microphone : {false, true}) {
			script::Input in;
			in.microphone = microphone;
			in.heard = heard;
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
			PT_CHECK(script::load(script::save(s)) == s);
			for (int frame = 0; frame < 2; ++frame) {
				PT_CHECK(!s.contexts.empty() && script::step(s, commands, one(file), in));
			}
			PT_CHECK(s.contexts.empty() && !s.microphoneOn);
			PT_CHECK(script::variable(s, 0x4080) == 0 && script::variable(s, 0x4081) == (microphone ? 1 : 0));
			PT_CHECK(script::variable(s, 0x4082) == 0 && script::variable(s, 0x4083) == 1);
			PT_CHECK(s.chatter.size() == script::kChatterBytes && s.chatter[0] == 0xF0 && s.chatter[1] == 0x98);
			PT_CHECK(s.chatter[2] == 0x87 && s.chatter[3] == 0x88 && s.chatter.back() == 0x88);
		}
	}
	// 652 shows a member and marks its species seen, on 8 frames later; 653 moves it, on at the next; 654 waits for the
	// movement's end, 109 frames after 653, or 4 frames with none; 521 closes the picture.
	{
		constexpr std::uint16_t kShow = 652, kMove = 653, kWait = 654, kClose = 521;
		script::Input in;
		in.memberNote = [](std::uint16_t slot) {
			return slot == 1 ? std::optional{script::MemberNote{441, 1, 2, 12, {}}} : std::nullopt;
		};
		const auto count = [&](script::ScriptState &s, const Blob &file, auto &&until) {
			int frames = 0;
			for (; !until(s) && frames < 300; ++frames) {
				PT_CHECK(script::step(s, commands, one(file), in));
			}
			return frames;
		};
		for (const bool moves : {true, false}) {
			Builder f(1);
			f.entry(0);
			f.op(kShow).u16(1);
			if (moves) {
				f.op(kMove);
			}
			f.op(kWait).u16(0x4080).op(kClose).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
			PT_CHECK((s.picture == script::SpeciesPicture{441, 1, 0, 1}) && s.seenSpecies == std::vector<std::uint16_t>{441});
			if (moves) {
				PT_CHECK(count(s, file, [](const script::ScriptState &t) { return t.picture->moving > 0; }) == 8);
				PT_CHECK(script::load(script::save(s)) == s);
			}
			PT_CHECK(count(s, file, [](const script::ScriptState &t) { return !t.picture; }) ==
					 (moves ? script::kPictureMoveFrames : 8 + 4));
		}
		for (const std::uint16_t alone : {kShow, kMove}) {  // no member in slot 0, no picture
			Builder f(1);
			f.entry(0);
			f.op(alone).u16(0).op(cmd::end);
			script::ScriptState s;
			PT_CHECK(!runAll(s, f.done()));
		}
	}
}

// 229 reads the partner as it runs: what the script did to the flag and the variable in the same frame counts
// (tools/harness/script_partner.py).
void battlePartner() {
	constexpr std::uint16_t kClear = 354, kPartner = 0x403F;
	const auto partnerOf = [](bool walking, auto write) {
		Builder b(1);
		b.entry(0);
		write(b);
		b.op(trainerBattle).u16(835).u16(836).op(cmd::end);
		const Blob file = b.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, kPartner, 609) && script::setFlag(s, script::kCompanionFlag, walking));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, script::Commands::engine(), one(file)));
		PT_CHECK(s.battle && s.battle->enemy1 == 835 && s.battle->enemy2 == 836);
		return s.battle ? s.battle->partner : std::uint16_t{0xFFFF};
	};
	PT_CHECK(partnerOf(true, [](Builder &) {}) == 609);
	PT_CHECK(partnerOf(false, [](Builder &) {}) == 0);
	PT_CHECK(partnerOf(false, [](Builder &b) { b.op(kClear).op(setCompanion); }) == 609);
	PT_CHECK(partnerOf(true, [](Builder &b) { b.op(kClear); }) == 0);
	PT_CHECK(partnerOf(true, [](Builder &b) { b.op(setNumber).u16(kPartner).u16(608); }) == 608);
}

}  // namespace

void flow1() {
	currentMusic();
	Builder f(2);
	f.entry(0);
	f.op(setNumber).u16(0x4000).u16(5);
	f.op(setNumber).u16(0x4001).u16(3);
	f.op(add).u16(0x4000).u16(0x4001);  // 8
	f.op(add).u16(0x4000).u16(2);  // 10: a plain number
	f.op(subtract).u16(0x4000).u16(1);  // 9
	f.op(compareNumber).u16(0x4000).u16(9);
	f.op(cmd::jumpIf).u8(1).to("equal");
	f.op(cmd::end);
	f.label("equal");
	f.op(setFlag).u16(7);
	f.op(testFlag).u16(7);
	f.op(cmd::callIf).u8(1).to("sub");
	f.op(clearFlag).u16(7);
	f.op(compareVariables).u16(0x4000).u16(0x8000);
	f.op(cmd::jumpIf).u8(5).to("wrong");  // not equal: the subroutine made them equal
	f.op(cmd::jump).to("last");
	f.label("wrong");
	f.op(setNumber).u16(0x4002).u16(1);
	f.label("last");
	f.op(cmd::end);
	f.label("sub");
	f.op(setValue).u16(0x8000).u16(0x4000);
	f.op(copy).u16(0x8001).u16(0x8000);
	f.op(cmd::back);
	f.entry(1);
	f.op(setFlagAt).u16(0x4001);  // flag 1360 + 3
	f.op(testFlagAt).u16(3);
	f.op(cmd::end);
	const Blob file = f.done();

	script::ScriptState s;
	auto r = runAll(s, file);
	PT_CHECK(r);
	if (!r) {
		std::fprintf(stderr, "flow: %s\n", r.error().message.c_str());
	}
	PT_CHECK(s.contexts.empty());
	PT_CHECK(script::variable(s, 0x4000) == 9 && script::variable(s, 0x8000) == 9 && script::variable(s, 0x8001) == 9);
	PT_CHECK(script::variable(s, 0x4002) == 0);
	PT_CHECK(script::flag(s, 7) == false);

	PT_CHECK(script::start(s, one(file), {0, 0, 1}));
	auto commands = script::Commands::engine();
	PT_CHECK(script::run(s, commands, one(file), {}, 0, file) == script::Flow::End);
	PT_CHECK(script::flag(s, 1363) == true && s.contexts[0].compare == script::Compare::Equal);

	// Each condition against each comparison result.
	const std::uint8_t expect[6][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 0}, {0, 1, 1}, {1, 0, 1}};
	for (std::uint8_t cond = 0; cond < 6; ++cond) {
		for (std::uint16_t v = 4; v <= 6; ++v) {
			Builder g(1);
			g.entry(0);
			g.op(setNumber).u16(0x4000).u16(v);
			g.op(compareNumber).u16(0x4000).u16(5);
			g.op(cmd::jumpIf).u8(cond).to("taken");
			g.op(cmd::end);
			g.label("taken");
			g.op(setNumber).u16(0x4001).u16(1);
			g.op(cmd::end);
			const Blob gf = g.done();
			script::ScriptState t;
			PT_CHECK(runAll(t, gf));
			PT_CHECK(script::variable(t, 0x4001) == expect[cond][v - 4]);
		}
	}

	// 73 asks for a sound: a number as it stands, or a variable's value.
	Builder snd(1);
	snd.entry(0);
	snd.op(setNumber).u16(0x4010).u16(1502);
	snd.op(playSound).u16(1500);
	snd.op(playSound).u16(0x4010);
	snd.op(cmd::end);
	const Blob sf = snd.done();
	script::ScriptState heard;
	PT_CHECK(runAll(heard, sf));
	PT_CHECK(heard.sounds == (std::vector<std::uint16_t>{1500, 1502}));

	// 76 asks for a cry by species, a number or a variable's value; its second operand is not used.
	Builder cry(1);
	cry.entry(0);
	cry.op(setNumber).u16(0x4010).u16(54);
	cry.op(playCry).u16(25).u16(7);
	cry.op(playCry).u16(0x4010).u16(0);
	cry.op(cmd::end);
	const Blob cf = cry.done();
	script::ScriptState cried;
	PT_CHECK(runAll(cried, cf));
	PT_CHECK(cried.cries == (std::vector<std::uint16_t>{25, 54}) && cried.sounds.empty());

	// 333 gives the gender; 205 and 206 name buffer n as the player's or the rival's name; a buffer past those kept is
	// an error.
	Builder g(2);
	g.entry(0);
	g.op(getGender).u16(0x800C);
	g.op(bufferPlayerName).u8(4);
	g.op(bufferRivalName).u8(1);
	g.op(bufferItem).u8(2).u16(17);
	g.op(bufferItemWithArticle).u8(3).u16(0x800C);
	g.op(bufferMachineMove).u8(5).u16(328);
	g.op(bufferPocket).u8(6).u16(3);
	g.op(cmd::end);
	g.entry(1);
	g.op(bufferPlayerName).u8(8);
	g.op(cmd::end);
	const Blob gf = g.done();
	script::ScriptState girl;
	girl.gender = 1;
	PT_CHECK(runAll(girl, gf));
	PT_CHECK(script::variable(girl, 0x800C) == 1 && girl.buffers[4] == script::Text::PlayerName);
	PT_CHECK(girl.buffers[1] == script::Text::RivalName);
	// 209 and 828 name buffer n as an item's name, plain or with its article, the item a value.
	PT_CHECK(girl.buffers[2] == script::Text::ItemName && girl.bufferValues[2] == 17);
	PT_CHECK(girl.buffers[3] == script::Text::ItemWithArticle && girl.bufferValues[3] == 1);
	PT_CHECK(girl.buffers[5] == script::Text::MachineMove && girl.bufferValues[5] == 328);
	PT_CHECK(girl.buffers[6] == script::Text::PocketName && girl.bufferValues[6] == 3);
	PT_CHECK(girl.buffers[0] == script::Text::None);
	script::ScriptState past;
	PT_CHECK(!runAll(past, gf, 1));

	// 228 counts the started number within its range: less 2999 below 5000, less 4999 from 5000, wrapping.
	Builder n(1);
	n.entry(0);
	n.op(getStartedIndex).u16(0x8004);
	n.op(cmd::end);
	const Blob nf = n.done();
	for (const auto &[number, want] : {std::pair<std::uint16_t, std::uint16_t>{1, 62538}, {3005, 6}, {4999, 2000},
									  {5000, 1}, {6000, 1001}}) {
		script::ScriptState e;
		e.number = number;
		PT_CHECK(runAll(e, nf));
		PT_CHECK(script::variable(e, 0x8004) == want && e.number == number);
	}

	// 20 starts a common script, which runs in the same frame, and the caller waits until that script runs 21; a
	// called script that ends without 21 leaves the caller waiting; a zone's own number is an error.
	Builder caller(3);
	caller.entry(0);
	caller.op(callScript).u16(2001);
	caller.op(playCry).u16(25).u16(0);
	caller.op(cmd::end);
	caller.entry(1);
	caller.op(callScript).u16(2000);
	caller.op(playCry).u16(25).u16(0);
	caller.op(cmd::end);
	caller.entry(2);
	caller.op(callScript).u16(1999);
	caller.op(cmd::end);
	Builder common(2);
	common.entry(0);
	common.op(cmd::end);
	common.entry(1);
	common.op(playCry).u16(54).u16(0);
	common.op(waitPress);
	common.op(endCalled);
	common.op(cmd::end);
	const Blob callerFile = caller.done(), commonFile = common.done();
	const script::Files both = [&](std::uint16_t member) -> rom::Result<rom::Bytes> {
		if (member == 0)
			return rom::Bytes(callerFile);
		if (member == 211)
			return rom::Bytes(commonFile);
		return std::unexpected(rom::Error{"no such file"});
	};
	script::ScriptState called;
	PT_CHECK(script::start(called, both, {0, 0, 0}));
	PT_CHECK(script::step(called, commands, both));
	PT_CHECK(called.contexts.size() == 2 && called.calling && called.contexts[1].file == 211);
	PT_CHECK(called.cries == std::vector<std::uint16_t>{54});
	PT_CHECK(script::step(called, commands, both, {false, true, false}));  // 21 and the end; the caller still waits
	PT_CHECK(called.contexts.size() == 1 && !called.calling && called.cries == std::vector<std::uint16_t>{54});
	// The caller goes on 4 frames after the 21 (tools/harness/script_waitframes.py).
	for (int frame = 1; frame < 4; ++frame) {
		PT_CHECK(script::step(called, commands, both));
		PT_CHECK(called.cries == std::vector<std::uint16_t>{54});
	}
	PT_CHECK(script::step(called, commands, both));
	PT_CHECK(called.contexts.empty() && (called.cries == std::vector<std::uint16_t>{54, 25}));
	script::ScriptState stuck;
	PT_CHECK(script::start(stuck, both, {0, 0, 1}));
	for (int frame = 0; frame < 10; ++frame)
		PT_CHECK(script::step(stuck, commands, both));
	PT_CHECK(stuck.contexts.size() == 1 && stuck.calling && stuck.cries.empty());
	script::ScriptState own;
	PT_CHECK(script::start(own, both, {0, 0, 2}));
	PT_CHECK(!script::step(own, commands, both));

	// 685 puts the movement code of the person the second operand names (looked up) into the first, 0 for no one,
	// and fails where no field answers.
	Builder mv(1);
	mv.entry(0);
	mv.op(getMovement).u16(0x8001).u16(0x800D);
	mv.op(getMovement).u16(0x8002).u16(77);
	mv.op(cmd::end);
	const Blob mvf = mv.done();
	const script::Input field{false, false, false, [](std::uint16_t who) -> std::optional<std::uint16_t> {
		if (who == 3)
			return std::uint16_t{51};
		return std::nullopt;
	}};
	script::ScriptState moved;
	PT_CHECK(script::setVariable(moved, 0x800D, 3) && script::setVariable(moved, 0x8002, 9));
	PT_CHECK(script::start(moved, one(mvf), {0, 0, 0}) && script::step(moved, commands, one(mvf), field));
	PT_CHECK(moved.contexts.empty() && script::variable(moved, 0x8001) == 51 && script::variable(moved, 0x8002) == 0);
	script::ScriptState nowhere;
	PT_CHECK(script::start(nowhere, one(mvf), {0, 0, 0}) && !script::step(nowhere, commands, one(mvf)));

	// 233 gives 1 when the trainer the event's number names has a non-zero battle kind word, 0 when it is zero, and
	// fails past the trainers or where no trainer data is given.
	Builder tk(1);
	tk.entry(0);
	tk.op(getDoubleTrainer).u16(0x8004);
	tk.op(cmd::end);
	const Blob tkf = tk.done();
	const script::Input withTrainers{false, false, false, {}, [](std::uint16_t index) -> std::optional<std::uint32_t> {
		if (index > 20)
			return std::nullopt;
		return index == 15 ? 2u : 0u;
	}};
	for (const auto &[number, want] : {std::pair<std::uint16_t, int>{3014, 1}, {5014, 1}, {3013, 0}, {3020, -1}}) {
		script::ScriptState e;
		e.number = number;
		PT_CHECK(script::start(e, one(tkf), {0, 0, 0}));
		const auto stepped = script::step(e, commands, one(tkf), withTrainers);
		PT_CHECK(want < 0 ? !stepped : stepped && script::variable(e, 0x8004) == want);
	}
	script::ScriptState noData;
	noData.number = 3014;
	PT_CHECK(script::start(noData, one(tkf), {0, 0, 0}) && !script::step(noData, commands, one(tkf)));

	// 234 asks for a trainer's music (the operand looked up) and goes on.
	Builder mu(1);
	mu.entry(0);
	mu.op(setNumber).u16(0x8004).u16(14);
	mu.op(trainerMusic).u16(0x8004);
	mu.op(cmd::end);
	script::ScriptState sung;
	PT_CHECK(runAll(sung, mu.done()) && sung.trainerMusic == 14);

	// 238 gives 1 when two or more of the party can fight, else 0, and fails where no party is given.
	Builder fd(1);
	fd.entry(0);
	fd.op(canFightDouble).u16(0x8004);
	fd.op(cmd::end);
	const Blob fdf = fd.done();
	for (const auto &[count, want] : {std::pair<int, int>{0, 0}, {1, 0}, {2, 1}, {6, 1}}) {
		script::ScriptState e;
		script::Input party;
		party.fighters = static_cast<std::uint8_t>(count);
		PT_CHECK(script::start(e, one(fdf), {0, 0, 0}) && script::step(e, commands, one(fdf), party));
		PT_CHECK(script::variable(e, 0x8004) == want && e.contexts.empty());
	}
	script::ScriptState noParty;
	PT_CHECK(script::start(noParty, one(fdf), {0, 0, 0}) && !script::step(noParty, commands, one(fdf)));

	// 229, 672 and 239 ask for a battle and wait until it is over; 236 and 237 then read how it ended.
	for (const auto &[made, want] :
		 {std::pair<int, script::BattleRequest>{229, {5, 7, 14}}, {672, {5, 9, 14}}, {239, {1, 0, 0}}}) {
		Builder bt(1);
		bt.entry(0);
		bt.op(setNumber).u16(0x8004).u16(5);
		if (made == 229)
			bt.op(trainerBattle).u16(0x8004).u16(14);
		else if (made == 672)
			bt.op(partnerBattle).u16(9).u16(0x8004).u16(14);
		else
			bt.op(firstTrainerBattle);
		bt.op(notLost).u16(0x8005);
		bt.op(notWonOrCaught).u16(0x8006);
		bt.op(cmd::end);
		const Blob btf = bt.done();
		script::ScriptState e;
		PT_CHECK(script::setVariable(e, 0x403F, 7) && script::setFlag(e, script::kCompanionFlag, true));
		PT_CHECK(script::start(e, one(btf), {0, 0, 0}) && script::step(e, commands, one(btf)));
		PT_CHECK(e.battle == want && e.contexts.size() == 1);
		PT_CHECK(script::step(e, commands, one(btf)) && e.contexts.size() == 1);
		e.battle.reset();
		e.battleResult = 2;
		PT_CHECK(script::step(e, commands, one(btf)) && e.contexts.empty());
		PT_CHECK(script::variable(e, 0x8005) == 0 && script::variable(e, 0x8006) == 1);
	}
	for (const auto &[result, notLostWant, otherWant] :
		 {std::tuple{0u, 1, 1}, {1u, 1, 0}, {2u, 0, 1}, {3u, 0, 1}, {4u, 1, 0}, {5u, 1, 1}}) {
		Builder rd(1);
		rd.entry(0);
		rd.op(notLost).u16(0x8005);
		rd.op(notWonOrCaught).u16(0x8006);
		rd.op(cmd::end);
		script::ScriptState e;
		e.battleResult = result;
		PT_CHECK(runAll(e, rd.done()) && script::variable(e, 0x8005) == notLostWant && script::variable(e, 0x8006) == otherWant);
	}
	// 700 gives 0 when the result is 4, else 1, and the script goes on a frame later
	// (tools/harness/script_not_caught.py).
	for (std::uint32_t result = 0; result < 6; ++result) {
		Builder nc(1);
		nc.entry(0);
		nc.op(notCaught).u16(0x8005).op(setNumber).u16(0x8006).u16(1).op(cmd::end);
		const Blob ncf = nc.done();
		script::ScriptState e;
		e.battleResult = result;
		PT_CHECK(script::start(e, one(ncf), {0, 0, 0}) && script::step(e, commands, one(ncf), {}));
		PT_CHECK(script::variable(e, 0x8005) == (result == 4 ? 0 : 1) && script::variable(e, 0x8006) == 0);
		PT_CHECK(script::step(e, commands, one(ncf), {}) && e.contexts.empty() && script::variable(e, 0x8006) == 1);
	}
	// 727 gives bit 0 of save section 10 + 0x74D, in the same frame; with no save it stops the script
	// (tools/harness/script_save_bit.py).
	{
		Builder xb(1);
		xb.entry(0);
		xb.op(extraSaveMade).u16(0x8005).op(cmd::end);
		const Blob xf = xb.done();
		for (const bool made : {false, true}) {
			script::Input in;
			in.extraSaveMade = made;
			script::ScriptState e;
			PT_CHECK(script::start(e, one(xf), {0, 0, 0}) && script::step(e, commands, one(xf), in));
			PT_CHECK(e.contexts.empty() && script::variable(e, 0x8005) == (made ? 1 : 0));
		}
		script::ScriptState bare;
		PT_CHECK(script::start(bare, one(xf), {0, 0, 0}) && !script::step(bare, commands, one(xf), {}));
	}

	// 434 asks the field to hide a person (by id, a value) and 433 to show one, in order, in the same frame
	// (tools/harness/script_person_bit.py); past kPeopleShown asked at once is refused.
	{
		Builder pb(1);
		pb.entry(0);
		pb.op(setNumber).u16(0x8004).u16(3);
		pb.op(setPersonBit).u16(0x8004).op(clearPersonBit).u16(3).op(setNumber).u16(0x8005).u16(1).op(cmd::end);
		const Blob pbf = pb.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(pbf), {0, 0, 0}) && script::step(e, commands, one(pbf), {}));
		PT_CHECK(e.contexts.empty() && script::variable(e, 0x8005) == 1);
		PT_CHECK((e.peopleShown == std::vector<script::PersonShown>{{3, false}, {3, true}}));
		Builder pm(1);
		pm.entry(0);
		for (std::size_t k = 0; k <= script::kPeopleShown; ++k) {
			pm.op(setPersonBit).u16(1);
		}
		pm.op(cmd::end);
		const Blob pmf = pm.done();
		script::ScriptState full;
		PT_CHECK(script::start(full, one(pmf), {0, 0, 0}) && !script::step(full, commands, one(pmf), {}));
	}
	// 74 asks whoever plays sounds to stop one (a value) and quiets its player, in the same frame
	// (tools/harness/script_stop_sound.py).
	{
		Builder sb(1);
		sb.entry(0);
		sb.op(setNumber).u16(0x8004).u16(0x5DC).op(stopSound).u16(0x8004).op(cmd::end);
		const Blob stopf = sb.done();
		script::ScriptState ss;
		ss.playing[2] = 500;
		script::Input in;
		in.soundOf = [](std::uint16_t) -> rom::Result<std::optional<script::SoundLength>> {
			return script::SoundLength{2, 100};
		};
		PT_CHECK(script::start(ss, one(stopf), {0, 0, 0}) && script::step(ss, commands, one(stopf), in) && ss.contexts.empty());
		PT_CHECK((ss.soundsStopped == std::vector<std::uint16_t>{0x5DC}) && ss.playing[2] == 0);
		PT_CHECK(script::load(script::save(ss)) == ss);
	}
	// 283 asks whoever keeps the save for a return point of five values, in the same frame
	// (tools/harness/script_return_point.py).
	{
		Builder rb(1);
		rb.entry(0);
		rb.op(setNumber).u16(0x8004).u16(18).op(setReturnPoint).u16(11).u16(2).u16(0x8004).u16(2).u16(1).op(cmd::end);
		const Blob returnFile = rb.done();
		script::ScriptState rs;
		PT_CHECK(script::start(rs, one(returnFile), {0, 0, 0}) && script::step(rs, commands, one(returnFile), {}));
		PT_CHECK(rs.contexts.empty() && (rs.returnPoint == script::ReturnPoint{11, 2, 18, 2, 1}));
		PT_CHECK(script::load(script::save(rs)) == rs);
	}
	// 285 opens the floor box at x and y for the drawing and goes on in the same frame
	// (tools/harness/script_floor_box.py).
	{
		Builder fb(1);
		fb.entry(0);
		fb.op(floorBox).u8(20).u8(1).u16(0x40CE).u16(7).op(cmd::end);
		const Blob boxFile = fb.done();
		script::ScriptState fs;
		PT_CHECK(script::start(fs, one(boxFile), {0, 0, 0}) && script::step(fs, commands, one(boxFile), {}));
		PT_CHECK(fs.contexts.empty() && (fs.floorBox == script::FloorBox{20, 1, 0x40CE, 7}));
		PT_CHECK(script::variable(fs, 0x40CE) == 0xEEEE);
	}
	// 797 puts the party's Griseous Orbs (112) in the bag and asks for the forms back; a bag with no room for them all
	// sets 0xFF and changes nothing (tools/harness/script_orb_back.py).
	{
		constexpr std::uint16_t kOrb = 112, kResult = 0x4080;
		Builder ob(1);
		ob.entry(0);
		ob.op(orbsBack).u16(kResult).op(cmd::end);
		const Blob orbFile = ob.done();
		const auto orbsRun = [&](std::vector<std::uint16_t> held, std::uint16_t room, int *frames) {
			script::Input in;
			in.partyHeldItems = std::move(held);
			in.itemRoom = [room](std::uint16_t, std::uint16_t count, std::span<const script::ItemChange>) -> rom::Result<bool> {
				return count <= room;
			};
			script::ScriptState os;
			PT_CHECK(script::setVariable(os, kResult, 0x1234) && script::start(os, one(orbFile), {0, 0, 0}));
			*frames = 0;
			while (!os.contexts.empty() && *frames < 4 && script::step(os, commands, one(orbFile), in)) {
				++*frames;
			}
			return os;
		};
		int frames = 0;
		const auto orbsMoved = orbsRun({487, kOrb, 0, kOrb}, 2, &frames);
		PT_CHECK(orbsMoved.contexts.empty() && frames == 2 && orbsMoved.orbsBack == true && script::variable(orbsMoved, kResult) == 0);
		PT_CHECK((orbsMoved.items == std::vector<script::ItemChange>{{kOrb, 2, false}}));
		const auto none = orbsRun({0, 5}, 0, &frames);
		PT_CHECK(none.contexts.empty() && frames == 1 && none.orbsBack == false && none.items.empty());
		const auto full = orbsRun({kOrb, kOrb}, 1, &frames);
		PT_CHECK(full.contexts.empty() && frames == 1 && !full.orbsBack && full.items.empty());
		PT_CHECK(script::variable(full, kResult) == 0xFF);
		script::ScriptState orbsNoParty;
		PT_CHECK(script::start(orbsNoParty, one(orbFile), {0, 0, 0}) && !script::step(orbsNoParty, commands, one(orbFile), {}));
	}
	// 574's modes read the waiting Mystery Gift from Input, write their variables and go on at once; 4 asks for the
	// gift to be given; with none waiting, mode 3 is refused (tools/harness/script_mystery_gift.py).
	{
		Builder gb(1);
		gb.entry(0);
		gb.op(mysteryGift).u16(0).op(mysteryGift).u16(1).u16(0x4080).op(mysteryGift).u16(2).u16(0x4081);
		gb.op(mysteryGift).u16(3).u16(0x4082).op(mysteryGift).u16(5).u16(0x4083).u16(0x4084);
		gb.op(mysteryGift).u16(6).u16(0x4085).u16(0x4086).op(mysteryGift).u16(4).op(mysteryGift).u16(7).op(cmd::end);
		const Blob giftFile = gb.done();
		script::ScriptState gs;
		script::Input in;
		in.mysteryGift = script::MysteryGift{3, true, 379, 9, 379, 5};
		PT_CHECK(script::start(gs, one(giftFile), {0, 0, 0}) && script::step(gs, commands, one(giftFile), in) && gs.contexts.empty());
		const std::array<std::uint16_t, 7> want{1, 3, 1, 379, 9, 379, 5};
		for (std::uint16_t k = 0; k < want.size(); ++k) {
			PT_CHECK(script::variable(gs, static_cast<std::uint16_t>(0x4080 + k)).value_or(0xFFFF) == want[k]);
		}
		PT_CHECK(gs.mysteryGiftGiven && script::load(script::save(gs)) == gs);
		Builder nb(1);
		nb.entry(0);
		nb.op(mysteryGift).u16(1).u16(0x4080).op(mysteryGift).u16(3).u16(0x4081).op(cmd::end);
		const Blob noGiftFile = nb.done();
		script::ScriptState ns;
		in.mysteryGift = script::MysteryGift{};
		PT_CHECK(script::start(ns, one(noGiftFile), {0, 0, 0}) && !script::step(ns, commands, one(noGiftFile), in));
		Builder bad(1);
		bad.entry(0);
		bad.op(mysteryGift).u16(9).op(cmd::end);
		script::ScriptState none;
		PT_CHECK(!runAll(none, bad.done()));
	}
	chatotCry();
	battlePartner();
}
