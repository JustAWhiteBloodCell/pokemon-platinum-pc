// The script runner's commands that read or write the world around a script: sound waits, shops, the save script,
// save section 7, doors, the running shoes and the Pokédex (docs/design/script-runner.md).

#include "script_fixture.h"

void soundWaits() {
	const script::SoundOf soundOf = [](std::uint16_t n) -> rom::Result<std::optional<script::SoundLength>> {
		switch (n) {
		case 1: return script::SoundLength{4, 38};
		case 2: return script::SoundLength{3, 217};
		case 3: return script::SoundLength{3, std::nullopt};
		case 4: return script::SoundLength{2, 365};
		case 5: return std::unexpected(rom::Error{"a bad sequence"});
		case 6: return script::SoundLength{9, 1};
		case 8: return script::SoundLength{7, std::nullopt};
		default: return std::nullopt;
		}
	};
	const auto commands = script::Commands::engine();
	// The step at which the command after `ops` runs, or -1 after 2,000 steps; the error if one stops the script.
	const auto after = [&](auto &&ops, const script::Input &input, script::ScriptState s = {}) -> script::Result<int> {
		Builder b(1);
		b.entry(0);
		ops(b);
		b.op(setNumber).u16(0x8004).u16(1);
		b.op(cmd::end);
		const Blob f = b.done();
		PT_CHECK(script::start(s, one(f), {0, 0, 0}));
		for (int step = 0; step < 2000; ++step) {
			if (auto r = script::step(s, commands, one(f), input); !r) {
				return std::unexpected(r.error());
			}
			if (script::variable(s, 0x8004) == 1) {
				return step;
			}
		}
		return -1;
	};
	script::Input input;
	input.soundOf = soundOf;
	const auto playWait = [](std::uint16_t play, std::uint16_t wait) {
		return [=](Builder &b) { b.op(playSound).u16(play).op(waitSound).u16(wait); };
	};
	// Sound 1 lasts 38 + 2 updates from step 0, which leaves 36,414 cycles: quiet at step 13, on at step 15.
	PT_CHECK(after(playWait(1, 1), input) == 15);
	// A variable naming the sound waits as the number does.
	PT_CHECK(after([](Builder &b) { b.op(setNumber).u16(0x8005).u16(1).op(playSound).u16(1).op(waitSound).u16(0x8005); },
				   input) == 15);
	// Another player, or a number the archive does not have: on at step 3.
	PT_CHECK(after(playWait(1, 2), input) == 3);
	PT_CHECK(after(playWait(1, 7), input) == 3);
	// The clock's phase moves the end: sound 2 lasts 219 updates, quiet at step 69; 130,000 cycles on, at step 68.
	PT_CHECK(after(playWait(2, 2), input) == 71);
	script::ScriptState late;
	late.soundCycles = 130000;
	PT_CHECK(after(playWait(2, 2), input, late) == 70);
	// A sound that never ends holds 75.
	PT_CHECK(after(playWait(3, 3), input) == -1);
	// A sound started on the player by whoever else plays (the page turn's) holds 75 as well; started before the step,
	// it counts that step's 3 updates.
	script::ScriptState paged;
	PT_CHECK(script::startSound(paged, script::SoundLength{4, 38}));
	PT_CHECK(after([](Builder &b) { b.op(waitSound).u16(1); }, input, paged) == 14);
	PT_CHECK(!script::startSound(paged, script::SoundLength{8, 1}));
	// 87 plays a sound only on player 7, its number never a variable, and goes on at once; with no lengths it fails
	// (tools/harness/script_loop.py).
	for (const std::uint16_t n : std::array<std::uint16_t, 4>{8, 1, 99, 0x8004}) {
		Builder b(1);
		b.entry(0);
		b.op(setNumber).u16(0x8004).u16(8).op(playOnPlayer7).u16(n).op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), input) && s.contexts.empty());
		const bool quiet = std::ranges::all_of(s.playing, [](std::uint32_t p) { return p == 0; }) && s.sounds.empty();
		PT_CHECK(n == 8 ? s.playing[7] == script::kEndless && s.sounds.size() == 1 && s.sounds[0] == 8 : quiet);
		script::ScriptState bare;
		PT_CHECK(script::start(bare, one(f), {0, 0, 0}) && !script::step(bare, commands, one(f), {}));
	}
	// 408 puts the species of the party member a variable names in a variable, 0 for an egg; a number in the
	// variable's place, a member past the party or no party stops the script. 286 puts the regional seen count
	// (tools/harness/script_party_dex.py).
	{
		const auto ran = [&](std::uint16_t index, std::optional<std::vector<std::uint16_t>> party) {
			Builder b(1);
			b.entry(0);
			b.op(setNumber).u16(0x8000).u16(1).op(partyMemberSpecies).u16(index).u16(0x8001);
			b.op(regionalSeenCount).u16(0x8002).op(cmd::end);
			const Blob f = b.done();
			script::Input in;
			in.partySpecies = std::move(party);
			in.regionalSeen = 7;
			script::ScriptState s;
			const bool ok = script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), in).has_value();
			return ok ? std::optional{std::pair{*script::variable(s, 0x8001), *script::variable(s, 0x8002)}} : std::nullopt;
		};
		const std::vector<std::uint16_t> two{387, 390}, egg{387, 0};
		PT_CHECK((ran(0x8000, two) == std::pair<std::uint16_t, std::uint16_t>{390, 7}));
		PT_CHECK((ran(0x8000, egg) == std::pair<std::uint16_t, std::uint16_t>{0, 7}));
		PT_CHECK(!ran(1, two) && !ran(0x8000, std::vector<std::uint16_t>{387}) && !ran(0x8000, std::nullopt));
	}
	// 213 puts a value, a number or a variable's, in a buffer as a number (tools/harness/script_number.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(setNumber).u16(0x800C).u16(123).op(bufferNumber).u8(1).u16(0x800C).op(bufferNumber).u8(2).u16(5);
		b.op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), input) && s.contexts.empty());
		PT_CHECK(s.buffers[1] == script::Text::Number && s.bufferValues[1] == 123);
		PT_CHECK(s.buffers[2] == script::Text::Number && s.bufferValues[2] == 5);
		PT_CHECK(script::load(script::save(s)) == s);
	}
	// 154 gives the lowest slot whose Pokémon, not an egg, knows the move (a value or a variable), or 6; 214 names a
	// member; 197 shows the cut-in, asks for its cry 73 frames in and holds the script 122 frames
	// (tools/harness/script_fieldmove.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(memberWithMove).u16(0x8000).u16(33).op(setNumber).u16(0x8004).u16(110);
		b.op(memberWithMove).u16(0x8001).u16(0x8004).op(memberWithMove).u16(0x8002).u16(15);
		b.op(bufferMemberName).u8(1).u16(0x8001).op(cutIn).u16(0x8001).op(cmd::end);
		const Blob f = b.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{0, 387, 390};
		in.partyMoves = std::vector<std::array<std::uint16_t, 4>>{{33, 0, 0, 0}, {33, 45, 0, 0}, {110, 0, 0, 0}};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}));
		int frames = 0;
		bool cried = false;
		while (!s.contexts.empty() && frames < 200 && script::step(s, commands, one(f), in)) {
			++frames;
			if (!cried && !s.cries.empty()) {
				cried = true;
				PT_CHECK(frames == 1 + script::kCutInCryFrame && s.cries == std::vector<std::uint16_t>{390});
			}
			if (frames == 1) {
				PT_CHECK(s.cutIn == (script::CutIn{2, 390, 0}) && script::load(script::save(s)) == s);
			}
		}
		PT_CHECK(cried && frames == 1 + script::kCutInFrames && s.contexts.empty() && !s.cutIn);
		PT_CHECK(*script::variable(s, 0x8000) == 1 && *script::variable(s, 0x8001) == 2 && *script::variable(s, 0x8002) == 6);
		PT_CHECK(s.buffers[1] == script::Text::MemberName && s.bufferValues[1] == 2);
		const auto fails = [&](std::uint16_t command, bool moves) {
			Builder e(1);
			e.entry(0);
			e.op(command);
			if (command == bufferMemberName) {
				e.u8(0);
			} else if (command == memberWithMove) {
				e.u16(0x8000);
			}
			e.u16(command == memberWithMove ? 33 : 3).op(cmd::end);
			const Blob g = e.done();
			script::Input i2 = in;
			if (!moves) {
				i2.partyMoves.reset();
			}
			script::ScriptState t;
			return script::start(t, one(g), {0, 0, 0}) && !script::step(t, commands, one(g), i2);
		};
		PT_CHECK(fails(bufferMemberName, true) && fails(cutIn, true) && fails(memberWithMove, false) && !fails(memberWithMove, true));
	}
	// 463-465 set, clear or read one flag each by a mode byte; 352 reads flag 0x961 and 353 sets it
	// (tools/harness/script_moveflags.py); 358 and 359 do the same with flag 0x964 (script_flag964.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(strengthFlag).u8(1).op(flashFlag).u8(1).op(flashFlag).u8(0).op(defogFlag).u8(1);
		b.op(strengthFlag).u8(2).u16(0x8000).op(flashFlag).u8(2).u16(0x8001).op(defogFlag).u8(2).u16(0x8002);
		b.op(readCompanion).u16(0x8003).op(setCompanion).op(readCompanion).u16(0x8004);
		b.op(readFame).u16(0x8005).op(setFame).op(readFame).u16(0x8006).op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), input) && s.contexts.empty());
		PT_CHECK(*script::flag(s, 0x962) && !*script::flag(s, 0x97A) && *script::flag(s, 0x97B) && *script::flag(s, 0x961));
		PT_CHECK(*script::variable(s, 0x8000) == 1 && *script::variable(s, 0x8001) == 0 && *script::variable(s, 0x8002) == 1);
		PT_CHECK(*script::variable(s, 0x8003) == 0 && *script::variable(s, 0x8004) == 1);
		PT_CHECK(*script::variable(s, 0x8005) == 0 && *script::variable(s, 0x8006) == 1 && *script::flag(s, 0x964));
		PT_CHECK(!*script::flag(s, 0x963) && !*script::flag(s, 0x965));
		Builder e(1);
		e.entry(0);
		e.op(strengthFlag).u8(3).op(cmd::end);
		const Blob g = e.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(g), {0, 0, 0}) && !script::step(t, commands, one(g), input));
	}
	// 192 starts the cut-in 2 frames in (its cry at 75), asks the field for the surf at 125 and holds the script 143
	// frames (tools/harness/script_surf.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(setNumber).u16(0x8000).u16(1).op(surf).u16(0x8000).op(cmd::end);
		const Blob f = b.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387, 390};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}));
		int frames = 0, cutInAt = 0, criedAt = 0, askedAt = 0;
		while (!s.contexts.empty() && frames < 200 && script::step(s, commands, one(f), in)) {
			if (frames == 0) {
				PT_CHECK(s.mount == (script::Mount{1, 390, 0}) && script::load(script::save(s)) == s);
			}
			cutInAt = cutInAt == 0 && s.cutIn ? frames : cutInAt;
			criedAt = criedAt == 0 && !s.cries.empty() ? frames : criedAt;
			if (askedAt == 0 && s.surfAsked) {
				askedAt = frames;
				s.surfAsked = false;  // as the field takes it
			}
			++frames;
		}
		PT_CHECK(cutInAt == 2 && criedAt == 75 && askedAt == 125 && frames == 1 + script::kMountFrames && !s.mount);
		PT_CHECK(s.cries == std::vector<std::uint16_t>{390});
		Builder e(1);
		e.entry(0);
		e.op(surf).u16(2).op(cmd::end);
		const Blob g = e.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(g), {0, 0, 0}) && !script::step(t, commands, one(g), in));
	}
	// 195 and 196 ask the field to clear the weather and go on the next frame (script-commands/100-199.md, Commands 195
	// and 196).
	for (const std::uint16_t command : {flash, defog}) {
		Builder b(1);
		b.entry(0);
		b.op(command).op(setNumber).u16(0x8000).u16(1).op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), input));
		PT_CHECK(s.clearWeather && *script::variable(s, 0x8000) == 0 && script::load(script::save(s)) == s);
		PT_CHECK(script::step(s, commands, one(f), input) && *script::variable(s, 0x8000) == 1 && s.contexts.empty());
	}
	// 191 starts the cut-in 2 frames in, asks the field for the climb at 125, and holds the script until the field drops
	// the mount (tools/harness/field_climb.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(rockClimb).u16(0).op(cmd::end);
		const Blob f = b.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}));
		int frames = 0, askedAt = 0;
		while (!s.contexts.empty() && frames < 400 && script::step(s, commands, one(f), in)) {
			if (frames == 0)
				PT_CHECK(s.mount == (script::Mount{0, 387, 0, script::MountKind::Climb}) && script::load(script::save(s)) == s);
			if (askedAt == 0 && s.climbAsked) {
				askedAt = frames;
				s.climbAsked = false;
			}
			if (frames == 200)
				s.mount.reset();  // as the field does at the last tile
			++frames;
		}
		PT_CHECK(askedAt == 125 && frames == 202 && !s.surfAsked && !s.waterfallAsked);
	}
	// 193 starts the cut-in 2 frames in, and at 316 asks the field to carry the player and goes on
	// (tools/harness/field_climb.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(waterfall).u16(0).op(cmd::end);
		const Blob f = b.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}));
		int frames = 0, cutInAt = 0, criedAt = 0, askedAt = 0;
		while (!s.contexts.empty() && frames < 400 && script::step(s, commands, one(f), in)) {
			if (frames == 0) {
				PT_CHECK(s.mount == (script::Mount{0, 387, 0, script::MountKind::Waterfall}));
				PT_CHECK(script::load(script::save(s)) == s);
			}
			cutInAt = cutInAt == 0 && s.cutIn ? frames : cutInAt;
			criedAt = criedAt == 0 && !s.cries.empty() ? frames : criedAt;
			PT_CHECK(!s.surfAsked);
			if (askedAt == 0 && s.waterfallAsked) {
				askedAt = frames;
				s.waterfallAsked = false;  // as the field takes it
			}
			++frames;
		}
		PT_CHECK(cutInAt == 2 && criedAt == 75 && askedAt == 316 && frames == 1 + script::kWaterfallFrames && !s.mount);
		Builder e(1);
		e.entry(0);
		e.op(waterfall).u16(1).op(cmd::end);
		const Blob g = e.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(g), {0, 0, 0}) && !script::step(t, commands, one(g), in));
	}
	// 670 sets its variable to 0, goes on the next frame, and sets it to 1 92 frames after it
	// (tools/harness/script_break.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(setNumber).u16(0x8005).u16(5).op(startBreak).u16(1).u16(0x8005).op(setNumber).u16(0x8006).u16(1).op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), input));
		PT_CHECK(*script::variable(s, 0x8005) == 0 && *script::variable(s, 0x8006) == 0 &&
				 s.breakEffect == (script::Break{1, 0x8005, 0}) && script::load(script::save(s)) == s);
		PT_CHECK(script::step(s, commands, one(f), input) && *script::variable(s, 0x8006) == 1 && s.contexts.empty());
		for (int k = 2; k < script::kBreakFrames; ++k) {
			PT_CHECK(script::step(s, commands, one(f), input));
		}
		PT_CHECK(*script::variable(s, 0x8005) == 0 && s.breakEffect);
		PT_CHECK(script::step(s, commands, one(f), input) && *script::variable(s, 0x8005) == 1 && !s.breakEffect);
		Builder e(1);
		e.entry(0);
		e.op(startBreak).u16(3).u16(0x8005).op(cmd::end);
		const Blob g = e.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(g), {0, 0, 0}) && !script::step(t, commands, one(g), input));
	}
	// 375 gives the party's size, eggs counted (tools/harness/script_watch.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(partyCount).u16(0x4000).op(cmd::end);
		const Blob f = b.done();
		const auto count = [&](std::optional<std::vector<std::uint16_t>> party) -> std::optional<std::uint16_t> {
			script::Input in;
			in.partySpecies = std::move(party);
			script::ScriptState s;
			if (!script::start(s, one(f), {0, 0, 0}) || !script::step(s, commands, one(f), in)) {
				return std::nullopt;
			}
			return *script::variable(s, 0x4000);
		};
		PT_CHECK(count(std::vector<std::uint16_t>{}) == 0 && count(std::vector<std::uint16_t>{387, 0}) == 2);
		PT_CHECK(!count(std::nullopt));
	}
	// 305 gives the Pokétch and holds its script 18 frames; 306 reads it. 307 adds an app (a value or a variable),
	// once, app 3 also setting bit 1; 308 reads one. A new game has app 0 (tools/harness/script_watch.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(hasWatch).u16(0x8000).op(giveWatch).op(hasWatch).u16(0x8001);
		b.op(setNumber).u16(0x8004).u16(4).op(addWatchApp).u16(3).op(addWatchApp).u16(0x8004).op(addWatchApp).u16(3);
		b.op(hasWatchApp).u16(0).u16(0x8002).op(hasWatchApp).u16(0x8004).u16(0x8003).op(hasWatchApp).u16(2).u16(0x8005);
		b.op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		PT_CHECK(s.watch == script::watch::Watch{});
		PT_CHECK(script::start(s, one(f), {0, 0, 0}));
		int frames = 0;
		while (!s.contexts.empty() && frames < 40 && script::step(s, commands, one(f), input)) {
			++frames;
		}
		PT_CHECK(frames == 1 + script::kWatchFrames && s.contexts.empty());
		PT_CHECK(*script::variable(s, 0x8000) == 0 && *script::variable(s, 0x8001) == 1);
		PT_CHECK(*script::variable(s, 0x8002) == 1 && *script::variable(s, 0x8003) == 1 && *script::variable(s, 0x8005) == 0);
		PT_CHECK(s.watch.given && s.watch.counting && s.watch.apps == 0b11001);
		PT_CHECK(script::load(script::save(s)) == s);
		const auto fails = [&](std::uint16_t command, std::uint16_t operand) {
			Builder e(1);
			e.entry(0);
			e.op(command);
			if (command == hasWatchApp) {
				e.u16(operand).u16(0x8000);
			} else if (command == addWatchApp) {
				e.u16(operand);
			}
			e.op(cmd::end);
			const Blob g = e.done();
			script::ScriptState t;
			t.watch.given = true;
			return script::start(t, one(g), {0, 0, 0}) && !script::step(t, commands, one(g), input);
		};
		PT_CHECK(fails(addWatchApp, 25) && fails(hasWatchApp, 25) && fails(giveWatch, 0) && !fails(addWatchApp, 24));
	}
	// 80: the music's player plays the sequence as written, not a variable's value, and the script goes on; a sound
	// on another player, or none, stops the script (tools/harness/script_music.py).
	for (const std::uint16_t n : std::array<std::uint16_t, 5>{9, 0x8004, 8, 2, 77}) {
		const script::SoundOf withMusic = [&](std::uint16_t k) -> rom::Result<std::optional<script::SoundLength>> {
			if (k == 9 || k == 0x8004) {
				return script::SoundLength{1, std::nullopt};
			}
			return soundOf(k);
		};
		script::Input in = input;
		in.soundOf = withMusic;
		Builder b(1);
		b.entry(0);
		b.op(setNumber).u16(0x8004).u16(9).op(playMusic).u16(n).op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		const bool ran = script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), in).has_value();
		PT_CHECK(n == 9 || n == 0x8004 ? ran && s.contexts.empty() && s.music == n : !ran && !s.music);
	}
	// 84 and 85: the step after them is not a tick, as in the house (tools/harness/script_fade.py); the script goes
	// on 2 steps after the fade's last tick, which lowers `left` every other step; a second fade starts on a tick.
	{
		script::ScriptState onTick;
		onTick.soundTick = true;
		PT_CHECK(after([](Builder &b) { b.op(fadeMusic).u16(0).u16(30); }, {}, onTick) == 61);
		PT_CHECK(after([](Builder &b) { b.op(fadeMusic).u16(0).u16(1); }, {}, onTick) == 3);
		PT_CHECK(after([](Builder &b) { b.op(fadeMusic).u16(0).u16(2).op(unfadeMusic).u16(2); }, {}, onTick) == 11);
		PT_CHECK(after([](Builder &b) { b.op(fadeMusic).u16(0).u16(3).op(unfadeMusic).u16(3); }, {}, onTick) == 15);
		// With no music playing no fade starts, and the script goes on after the wait's own frames.
		PT_CHECK(after([](Builder &b) { b.op(stopMusic).u16(0).op(fadeMusic).u16(0).u16(30); }, {}, onTick) == 3);
		PT_CHECK(!after([](Builder &b) { b.op(fadeMusic).u16(128).u16(3); }, {}, onTick));
		script::ScriptState half;
		half.musicVolume = {127, 0, 30, 15};
		PT_CHECK(script::volumeNow(half.musicVolume) == 63 && script::load(script::save(half)) == half);
		PT_CHECK(script::volumeNow(script::VolumeFade{}) == 127);
		half.musicVolume.left = 31;
		PT_CHECK(!script::load(script::save(half)));
		// 82 starts the music again at full volume and goes on at once, a running countdown kept
		// (tools/harness/script_restart.py).
		Builder b(1);
		b.entry(0);
		b.op(stopMusic).u16(0).op(fadeMusic).u16(0).u16(4).op(restartMusic).op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		s.musicStarts = 255;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), {}) && s.contexts.size() == 1);
		while (!s.contexts.empty()) {
			PT_CHECK(script::step(s, commands, one(f), {}));
		}
		PT_CHECK(!s.musicStopped && s.musicStarts == 0 && script::volumeNow(s.musicVolume) == 127);
		PT_CHECK(script::load(script::save(s)) == s);
		script::ScriptState fading;
		fading.musicVolume = {127, 0, 30, 15};
		Builder c(1);
		c.entry(0);
		c.op(restartMusic).op(cmd::end);
		const Blob g = c.done();
		PT_CHECK(script::start(fading, one(g), {0, 0, 0}) && script::step(fading, commands, one(g), {}));
		PT_CHECK(fading.musicVolume.left == 14 && script::volumeNow(fading.musicVolume) == 127);
	}
	// Jingle 4 lasts 365 + 2 updates: player 2 is quiet at step 115, the script on at 147; with no 78, at 3.
	const auto jingle = [](Builder &b) { b.op(playJingle).u16(4).op(waitJingle); };
	PT_CHECK(after(jingle, input) == 147);
	// 78 pauses the field music; it goes on in the step 79 lets the script go, and not a step before.
	{
		Builder b(1);
		b.entry(0);
		b.op(playJingle).u16(4).op(waitJingle).op(setNumber).u16(0x8004).u16(1).op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}));
		std::vector<int> paused;
		for (int step = 0; step < 150; ++step) {
			PT_CHECK(script::step(s, commands, one(f), input));
			if (s.musicPaused) {
				paused.push_back(step);
			}
		}
		PT_CHECK(paused.size() == 147 && paused.front() == 0 && paused.back() == 146);
	}
	PT_CHECK(after([](Builder &b) { b.op(waitJingle); }, input) == 3);
	// A jingle over before 79 still leaves its countdown: 3 + 30 steps.
	script::ScriptState done;
	done.jingleWait = script::kJingleCountdown;
	PT_CHECK(after([](Builder &b) { b.op(waitJingle); }, input, done) == 33);
	// 76 starts the species' cry on player 0 and 77 waits for it as 75 does; with none playing, on at step 3.
	input.cryOf = [](std::uint16_t species) -> rom::Result<std::optional<script::SoundLength>> {
		if (species == 9)
			return std::unexpected(rom::Error{"a bad wave"});
		return script::SoundLength{script::kCryPlayer, 38};
	};
	const auto cry = [](Builder &b) { b.op(playCry).u16(25).u16(0).op(waitCry); };
	PT_CHECK(after(cry, input) == 15);
	PT_CHECK(after([](Builder &b) { b.op(waitCry); }, input) == 3);
	PT_CHECK(!after([](Builder &b) { b.op(playCry).u16(9).u16(0); }, input));
	PT_CHECK(!after([](Builder &b) { b.op(waitCry); }, script::Input{}));
	PT_CHECK(after([](Builder &b) { b.op(playCry).u16(25).u16(0); }, script::Input{}) == 0);
	// With a recording, Chatot's cry is a second long and draws once from the field generator (audio_chatot_cry.py).
	const auto chatot = [](Builder &b) { b.op(playCry).u16(script::kChatotSpecies).u16(0).op(waitCry); };
	script::ScriptState recorded;
	recorded.chatter.assign(script::kChatterBytes, 0xF0);
	script::Input field = input;
	field.fieldSeed = 1;
	PT_CHECK(after(chatot, field, recorded) == 63);
	PT_CHECK(after(chatot, field) == 15);
	PT_CHECK(!after(chatot, input, recorded));  // no generator to draw from
	// Errors: no lengths given, a sequence that cannot be read, a player past the last, a jingle that does not exist.
	PT_CHECK(!after(playWait(1, 1), script::Input{}));
	PT_CHECK(after([](Builder &b) { b.op(playSound).u16(1); }, script::Input{}) == 0);
	PT_CHECK(!after(playWait(5, 1), input));
	PT_CHECK(!after(playWait(6, 1), input));
	PT_CHECK(!after([](Builder &b) { b.op(playJingle).u16(7); }, input));
	PT_CHECK(!after([](Builder &b) { b.op(playJingle).u16(1); }, script::Input{}));
}

// The shops' items from synthetic ARM9 code: 327 by the badge count, 328 by formats::item::readMartList; refusals
// for bad tables and lists.
void shopLists() {
	constexpr std::uint32_t base = 0x02000000;
	std::vector<std::uint8_t> code(formats::item::kMartLists.offset + 4 * formats::item::martListCount + 0x100, 0);
	const auto put16 = [&](std::uint32_t address, std::uint16_t v) {
		code[address - base] = static_cast<std::uint8_t>(v);
		code[address - base + 1] = static_cast<std::uint8_t>(v >> 8);
	};
	const auto put32 = [&](std::uint32_t address, std::uint32_t v) {
		put16(address, static_cast<std::uint16_t>(v));
		put16(address + 2, static_cast<std::uint16_t>(v >> 16));
	};
	for (std::uint16_t i = 0; i < script::kBadgeMartPairs; ++i) {
		put16(base + script::kBadgeMart.offset + 4 * i, static_cast<std::uint16_t>(100 + i));
		put16(base + script::kBadgeMart.offset + 4 * i + 2, static_cast<std::uint16_t>(1 + i % 6));
	}
	const auto badges = [&](std::uint8_t b) { return script::shopItems(code, base, script::Shop{true, 0}, b); };
	PT_CHECK(badges(0) == std::vector<std::uint16_t>({100, 106, 112, 118}));
	PT_CHECK(badges(0b1) && badges(0b1)->size() == 7 && badges(0b10000001) == *badges(0b11));
	PT_CHECK(badges(0xFF) && badges(0xFF)->size() == script::kBadgeMartPairs);
	const std::uint32_t list = 0x02001000;
	put32(base + formats::item::kMartLists.offset + 4 * 3, list);
	put16(list, 17);
	put16(list + 2, 4);
	put16(list + 4, 0xFFFF);
	const auto fixed = [&](std::uint16_t k) { return script::shopItems(code, base, script::Shop{false, k}, 0); };
	PT_CHECK(fixed(3) == std::vector<std::uint16_t>({17, 4}));
	PT_CHECK(!fixed(20));
	PT_CHECK(!fixed(0));  // its word is 0, below the code
	put32(base + formats::item::kMartLists.offset + 4 * 4, base + static_cast<std::uint32_t>(code.size()) - 2);
	PT_CHECK(!fixed(4));  // no end before the code ends
	put32(base + formats::item::kMartLists.offset + 4 * 5, 0xFFFFFFF0u);
	PT_CHECK(!fixed(5));
	const std::uint32_t endless = 0x02002000;
	put32(base + formats::item::kMartLists.offset + 4 * 6, endless);
	for (std::uint32_t i = 0; i <= formats::item::martListLimit; ++i) {
		put16(endless + 2 * i, 1);
	}
	PT_CHECK(!fixed(6));
	const std::span<const std::uint8_t> cut(code.data(), formats::item::kMartLists.offset);
	PT_CHECK(!script::shopItems(cut, base, script::Shop{false, 3}, 0));
	PT_CHECK(!script::shopItems(std::span<const std::uint8_t>(code.data(), 16), base, script::Shop{true, 0}, 0));
}

// The SAVE script's commands (tools/harness/script_savequery.py, script_saveinfo.py, script_save.py).
void saveScript() {
	constexpr std::uint16_t saveStatus = 300, writeSave = 301, showClock = 397, hideClock = 398, giveReply = 399,
							pause = 400, wearSavingLook = 600, dropSavingLook = 601, showSaveInfo = 705,
							hideSaveInfo = 706, setNumber = 40;
	const auto commands = script::Commands::engine();
	// The steps after the one that runs the first command until 0x4000 is set, or -1 if it is not by 100.
	const auto after = [&commands](const Blob &file, script::ScriptState &s, const auto &input) {
		for (int i = 0; i <= 100; ++i) {
			if (!script::step(s, commands, one(file), input(i))) {
				return -2;
			}
			if (script::variable(s, 0x4000) == 1) {
				return i;
			}
		}
		return -1;
	};
	const auto pausing = [](std::uint16_t n) {
		Builder f(1);
		f.entry(0);
		f.op(pause).u16(n).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		return f.done();
	};
	{
		const Blob file = pausing(3);
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(after(file, s, [](int) { return script::Input{}; }) == 7);
	}
	for (const auto &[at, key, want] : {std::tuple{9, script::pad::a, 11}, {10, script::pad::a, 13},
			 {11, script::pad::a, 13}, {10, script::pad::b, 13}, {10, script::pad::x, 61}}) {
		const Blob file = pausing(30);
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		const auto pressing = [at, key](int i) {
			script::Input in;
			if (i == at) {
				in.pressed = key;
				in.press = key == script::pad::a;
			}
			return in;
		};
		PT_CHECK(after(file, s, pressing) == want);
		if (at == 10 && key == script::pad::b) {
			script::ScriptState t;
			PT_CHECK(script::start(t, one(file), {0, 0, 0}) && script::step(t, commands, one(file), {}));
			PT_CHECK(t.contexts.at(0).until == script::Until::Timer && script::load(script::save(t)) == t);
		}
	}
	{
		const Blob file = pausing(0);
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && !script::step(s, commands, one(file), {}));
	}
	// 300 answers in its own step; with no save given it fails.
	{
		Builder f(1);
		f.entry(0);
		f.op(saveStatus).u16(0x8004).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		script::Input in;
		in.saveStatus = 2;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8004) == 2 && script::variable(s, 0x4000) == 1);
		script::ScriptState t;
		PT_CHECK(script::start(t, one(file), {0, 0, 0}) && !script::step(t, commands, one(file), {}));
	}
	// 301 waits for whoever saves, then writes 1 if the game was written and 0 if not.
	for (const bool written : {true, false}) {
		Builder f(1);
		f.entry(0);
		f.op(writeSave).u16(0x8004).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 7) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.saveAsked && !s.saveWritten);
		PT_CHECK(script::step(s, commands, one(file), {}) && script::variable(s, 0x4000) == 0);
		PT_CHECK(script::load(script::save(s)) == s);
		s.saveAsked = false;
		s.saveWritten = written;
		PT_CHECK(script::step(s, commands, one(file), {}) && script::variable(s, 0x4000) == 1);
		PT_CHECK(script::variable(s, 0x8004) == (written ? 1 : 0));
	}
	// 705 holds 5 frames and 706 none; 397 and 600-601 one frame each, 398 none; 399 writes only a given reply word.
	{
		Builder f(1);
		f.entry(0);
		f.op(showSaveInfo).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(after(file, s, [](int) { return script::Input{}; }) == 5 && s.saveInfo);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(showClock).op(wearSavingLook).op(giveReply).u16(0x8005).op(hideSaveInfo).op(dropSavingLook);
		f.op(hideClock).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		s.saveInfo = true;
		s.windowOpen = true;
		s.reply = 0;
		PT_CHECK(script::setVariable(s, 0x8005, 1) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.saveClock && !s.savingLook);
		PT_CHECK(script::step(s, commands, one(file), {}) && s.savingLook && s.reply == 0);
		PT_CHECK(script::load(script::save(s)) == s);
		PT_CHECK(script::step(s, commands, one(file), {}) && s.reply == 1 && !s.saveInfo && !s.savingLook);
		PT_CHECK(s.saveClock && !s.contexts.empty());
		PT_CHECK(script::step(s, commands, one(file), {}) && !s.saveClock && s.contexts.empty());
		Builder g(1);
		g.entry(0);
		g.op(giveReply).u16(5).op(showClock).op(cmd::end);
		const Blob bare = g.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(bare), {0, 0, 0}) && !script::step(t, commands, one(bare), {}) && !t.reply);
	}
}

// 557: mode 1 sets section 7's mark and the profile's bit, mode 2 reads the mark, another mode writes 0 and nothing
// else; each goes on in its step (tools/harness/script_section7.py).
void section7Marks() {
	const auto commands = script::Commands::engine();
	constexpr std::uint16_t mark = 557, setNumber = 40;
	for (const auto &[mode, before, want, marked] : {std::tuple{2, 0, 0, false}, {2, 5, 5, false}, {1, 0, 0, true},
			 {3, 5, 0, false}}) {
		Builder f(1);
		f.entry(0);
		f.op(mark).u8(static_cast<std::uint8_t>(mode)).u16(0x8004).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		s.section7Mark = static_cast<std::uint8_t>(before);
		PT_CHECK(script::setVariable(s, 0x8004, 0x77) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty() && script::variable(s, 0x4000) == 1);
		PT_CHECK(script::variable(s, 0x8004) == want && s.profileMark == marked);
		PT_CHECK(s.section7Mark == (marked ? 1 : before));
		PT_CHECK(script::load(script::save(s)) == s);
	}
}

// 360 sets a door up by its tag where the field finds one; 363 and 364 open and close it with its model's sound, 361
// waits doorFrames for the animation, 362 frees it; a tag no door has fails (tools/harness/script_door.py).
void doors() {
	const auto commands = script::Commands::engine();
	constexpr std::uint16_t setUpDoor = 360, waitDoor = 361, freeDoor = 362, openDoor = 363, closeDoor = 364,
							setNumber = 40;
	script::Input in;
	std::uint16_t model = 66;
	in.doorAt = [&model](std::uint16_t x, std::uint16_t z) -> std::optional<std::uint16_t> {
		if (x == 105 && z == 875) {
			return model;
		}
		return std::nullopt;
	};
	const auto tag = [](Builder &f, std::uint16_t command) { f.op(command).u8(77); };
	Builder f(1);
	f.entry(0);
	f.op(setUpDoor).u16(3).u16(27).u16(0x8004).u16(11).u8(77);
	tag(f, openDoor);
	tag(f, waitDoor);
	f.op(setNumber).u16(0x4000).u16(1);
	tag(f, closeDoor);
	tag(f, waitDoor);
	tag(f, freeDoor);
	f.op(setNumber).u16(0x4000).u16(2).op(cmd::end);
	const Blob file = f.done();
	constexpr std::uint16_t kHouseDoor = 66, kGlassDoor = 70;
	for (const std::uint16_t m : {kHouseDoor, kGlassDoor}) {
		model = m;
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 9) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), in) && s.doors.size() == 1);
		PT_CHECK((s.doors[0] == script::Door{77, 105, 875, m, 0, 0}));
		PT_CHECK((s.sounds == std::vector<std::uint16_t>{static_cast<std::uint16_t>(m == kHouseDoor ? 1541 : 1544)}));
		PT_CHECK(script::load(script::save(s)) == s);
		int steps = 0;
		while (script::variable(s, 0x4000) == 0 && steps < 40) {
			PT_CHECK(script::step(s, commands, one(file), in));
			++steps;
		}
		PT_CHECK(steps == (m == kHouseDoor ? 13 : 27) && s.doors.at(0).animation == 1);
		PT_CHECK(s.sounds.size() == (m == kHouseDoor ? 2u : 1u));
		steps = 0;
		while (script::variable(s, 0x4000) == 1 && steps < 40) {
			PT_CHECK(script::step(s, commands, one(file), in));
			++steps;
		}
		PT_CHECK(steps == (m == kHouseDoor ? 14 : 28) && s.doors.empty() && s.contexts.empty());
	}
	// No door near: nothing is set up, and a later 363 fails; no field: 360 fails; tag 0 fails.
	Builder g(1);
	g.entry(0);
	g.op(setUpDoor).u16(3).u16(27).u16(20).u16(20).u8(77);
	tag(g, openDoor);
	g.op(cmd::end);
	const Blob far = g.done();
	script::ScriptState t;
	PT_CHECK(script::start(t, one(far), {0, 0, 0}) && !script::step(t, commands, one(far), in) && t.doors.empty());
	script::ScriptState u;
	PT_CHECK(script::start(u, one(far), {0, 0, 0}) && !script::step(u, commands, one(far), {}));
	Builder h(1);
	h.entry(0);
	h.op(setUpDoor).u16(3).u16(27).u16(9).u16(11).u8(0).op(cmd::end);
	const Blob zero = h.done();
	script::ScriptState v;
	PT_CHECK(script::start(v, one(zero), {0, 0, 0}) && !script::step(v, commands, one(zero), in));
}

// 346 gives the running shoes and 345 reads them; 643 asks for a sequence's player's volume, at most 127; each goes
// on in its step (tools/harness/script_shoes.py, script_volume.py).
void shoesAndVolume() {
	const auto commands = script::Commands::engine();
	constexpr std::uint16_t readShoes = 345, giveShoes = 346, setVolume = 643, setNumber = 40;
	Builder f(1);
	f.entry(0);
	f.op(readShoes).u16(0x8004).op(giveShoes).op(readShoes).u16(0x8005).op(setVolume).u16(0x8006).u16(200);
	f.op(setVolume).u16(1030).u16(50).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
	const Blob file = f.done();
	script::ScriptState s;
	PT_CHECK(script::setVariable(s, 0x8006, 1004) && script::start(s, one(file), {0, 0, 0}));
	Builder g(1);
	g.entry(0);
	g.op(readShoes).u16(0x8004).op(giveShoes).op(readShoes).u16(0x8005).op(setVolume).u16(0x8006).u16(200);
	g.op(cmd::end);
	const Blob first = g.done();
	script::ScriptState t;
	PT_CHECK(script::setVariable(t, 0x8006, 1004) && script::start(t, one(first), {0, 0, 0}));
	PT_CHECK(script::step(t, commands, one(first), {}) && t.contexts.empty() && t.runningShoes);
	PT_CHECK(script::variable(t, 0x8004) == 0 && script::variable(t, 0x8005) == 1);
	PT_CHECK((t.sequenceVolume == script::SequenceVolume{1004, 127}));
	PT_CHECK(script::load(script::save(t)) == t);
	PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty() && script::variable(s, 0x4000) == 1);
	PT_CHECK((s.sequenceVolume == script::SequenceVolume{1030, 50}));
}

// 343 before and after 344, as dex_records.py ran them.
void dexGiven() {
	const auto commands = script::Commands::engine();
	constexpr std::uint16_t readDex = 343, giveDex = 344;
	Builder f(1);
	f.entry(0);
	f.op(readDex).u16(0x8004).op(giveDex).op(readDex).u16(0x8005).op(cmd::end);
	const Blob file = f.done();
	script::ScriptState s;
	PT_CHECK(script::start(s, one(file), {0, 0, 0}));
	PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty() && s.dexGiven);
	PT_CHECK(script::variable(s, 0x8004) == 0 && script::variable(s, 0x8005) == 1);
	PT_CHECK(script::load(script::save(s)) == s);
}

int main() {
	soundWaits();
	shopLists();
	saveScript();
	section7Marks();
	doors();
	shoesAndVolume();
	dexGiven();
	return test::finish("script_world_test");
}
