// The script runner on scripts built here, part 4 (script_test.cpp runs them; docs/design/script-runner.md).

#include "script/sail.h"
#include "script/tram.h"
#include "script_test_parts.h"

namespace {

// 527's rides frame by frame: when each goes on and its brake is heard, as the game's were measured
// (tools/harness/script_tram_path.py). Aboard the game loses up to 4 frames on the way, which ours does not.
void tramRides() {
	constexpr std::uint16_t kBrake = 0x6DA, kBell = 0x6DB, kStart = 0x6D9;
	constexpr int kLost = 4;
	struct Measured {
		std::uint8_t from, to;
		int alone, aloneBrake, aboard, aboardBrake;
	};
	constexpr std::array<Measured, 6> kRides{{{2, 1, 262, 82, 412, 260},
											  {2, 0, 430, 250, 583, 431},
											  {1, 2, 292, 80, 412, 260},
											  {1, 0, 326, 146, 478, 326},
											  {0, 1, 356, 144, 479, 325},
											  {0, 2, 460, 248, 584, 432}}};
	struct Heard {
		int over = 0, brake = 0, bell = 0, start = 0;
	};
	const auto run = [&](const Measured &m, bool aboard) {
		script::ScriptState s;
		s.tramStop = m.to;
		s.tramRide = script::TramRide{m.from, m.to, aboard};
		Heard out;
		while (s.tramRide && out.over < 1000) {
			s.sounds.clear();
			script::stepTram(s);
			++out.over;
			PT_CHECK(script::load(script::save(s)) == s);
			for (const std::uint16_t sound : s.sounds) {
				(sound == kBrake ? out.brake : sound == kBell ? out.bell : out.start) = out.over;
				PT_CHECK(sound == kBrake || sound == kBell || sound == kStart);
			}
		}
		std::int32_t south = 0;
		for (const script::MoveRequest &asked : s.moves) {
			for (const script::MoveStep &step : asked.steps) {
				south += (step.action & 3) == 1 ? step.count : -step.count;
			}
		}
		constexpr std::int32_t kTile = 16 << 12;
		PT_CHECK(south * kTile == (aboard ? script::tramStopZ(m.to) - script::tramStopZ(m.from) : 0));
		return out;
	};
	const auto near = [](int ours, int games) { return ours <= games && ours >= games - kLost; };
	for (const Measured &m : kRides) {
		const Heard alone = run(m, false), aboard = run(m, true);
		PT_CHECK(alone.over == m.alone && alone.brake == m.aloneBrake && alone.bell == 0 && alone.start == 0);
		PT_CHECK(near(aboard.over, m.aboard) && near(aboard.brake, m.aboardBrake) && aboard.bell == 4 && aboard.start == 62);
		script::TramRide last{m.from, m.to, false};
		last.elapsed = static_cast<std::uint16_t>(m.alone - 1);
		PT_CHECK(script::tramZ(m.to, last) == script::tramStopZ(m.to) && script::tramZ(m.to, {}) == script::tramStopZ(m.to));
	}
}

// 573's trips frame by frame, as the game's were filmed (script-commands/500-599.md, Command 573): how far the prop and
// the camera are, the sounds, the first frame of each fade, the scene at sea, the warp and the end.
void sails() {
	constexpr std::int32_t kUnit = 1 << 12;
	struct Place {
		std::uint16_t frame;
		std::int32_t gone, aside;  // quarters of a unit, along the prop's way and across it
	};
	struct Measured {
		std::uint8_t kind;
		std::size_t axis;
		std::int32_t way;
		std::vector<Place> places;
		std::vector<std::pair<int, std::uint16_t>> sounds;
		std::vector<std::pair<int, bool>> fades;  // and whether in
		int sea, warp, over;
	};
	const std::vector<Measured> trips{
		{3, 2, -1, {{2, 0, 0}, {3, 1, 4}, {49, 24, 96}, {51, 29, 100}, {65, 64, 128}, {121, 204, 128}, {679, 1599, 128}, {697, 1599, 128}},
		 {{2, 0x6DD}, {397, 0x6DE}, {707, 0x6DC}}, {{683, false}, {707, true}, {887, false}, {970, true}}, 707, 909, 982},
		{2, 0, 1, {{1, 0, 0}, {2, 1, 2}, {48, 24, 48}, {50, 29, 50}, {192, 384, 192}, {344, 764, 192}, {362, 764, 192}},
		 {{372, 0x6DC}}, {{348, false}, {372, true}, {552, false}, {635, true}}, 372, 574, 647},
		{0, 0, 0, {{20, 0, 0}}, {{28, 0x6DC}}, {{4, false}, {28, true}, {208, false}, {291, true}}, 28, 230, 303},
	};
	for (const Measured &m : trips) {
		script::ScriptState s;
		s.sail = script::Sail{m.kind, 3, 288, 100, 502};
		std::vector<std::pair<int, std::uint16_t>> heard;
		std::vector<std::pair<int, bool>> fades;
		int warp = 0, sea = 0, over = 0;
		auto place = m.places.begin();
		for (int frame = 1; s.sail && frame < 2000; ++frame) {
			script::stepSail(s);
			PT_CHECK(script::load(script::save(s)) == s);
			for (const std::uint16_t sound : std::exchange(s.sounds, {})) {
				heard.emplace_back(frame, sound);
			}
			if (const auto fade = std::exchange(s.fade, std::nullopt)) {
				fades.emplace_back(frame, fade->in);
			}
			if (const auto to = std::exchange(s.warpTo, std::nullopt)) {
				PT_CHECK((*to == script::WarpTo{288, 100, 502, 3}) && script::sailArrived(*s.sail));
				warp = frame;
			}
			over = s.sail ? over : frame;
			if (!s.sail) {
				break;
			}
			PT_CHECK(script::sailBridge(*s.sail).has_value() == (m.kind == 3 && frame >= 399));
			sea = sea == 0 && script::sailSea(*s.sail) == 0 ? frame : sea;
			if (place != m.places.end() && place->frame == frame) {
				const auto gone = script::sailShift(*s.sail), camera = script::sailCamera(*s.sail);
				PT_CHECK(gone[m.axis] == m.way * place->gone * (kUnit / 4) && gone[2 - m.axis] == 0 && gone[1] == 0);
				PT_CHECK(camera[m.axis] == gone[m.axis] && camera[2 - m.axis] == place->aside * (kUnit / 4) && camera[1] == 0);
				++place;
			}
		}
		PT_CHECK(place == m.places.end() && heard == m.sounds && fades == m.fades);
		PT_CHECK(sea == m.sea && warp == m.warp && over == m.over && over == script::sailFrames(m.kind));
	}
}

}  // namespace

void flow4() {
	const auto commands = script::Commands::engine();
	// 522, the Vs. Seeker: under a full charge it gives 1, full with no trainer near 2, the charge kept, each after 7
	// frames; trainers near, or no count, fail (tools/harness/script_vs_seeker.py).
	{
		Builder vb(1);
		vb.entry(0);
		vb.op(vsSeeker).u16(0x800C).op(cmd::end);
		const Blob seekf = vb.done();
		const auto sought = [&](std::uint16_t charge, std::optional<std::uint8_t> near) {
			script::ScriptState seek;
			script::Input at;
			at.seekerTrainers = near;
			int frames = 0;
			if (!script::setVariable(seek, 0x4033, charge) || !script::start(seek, one(seekf), {0, 0, 0})) {
				return std::tuple{-1, 0, 0};
			}
			while (!seek.contexts.empty() && frames < 40 && script::step(seek, commands, one(seekf), at)) {
				++frames;
			}
			return std::tuple{seek.contexts.empty() ? frames : -1, int{*script::variable(seek, 0x800C)},
							  int{*script::variable(seek, 0x4033)}};
		};
		using Sought = std::tuple<int, int, int>;
		PT_CHECK(sought(0, std::nullopt) == Sought(8, 1, 0) && sought(99, 3) == Sought(8, 1, 99));
		PT_CHECK(sought(100, 0) == Sought(8, 2, 100));
		PT_CHECK(std::get<0>(sought(100, 1)) == -1 && std::get<0>(sought(100, std::nullopt)) == -1);
	}
	// 349 counts the badges, with those 348 gave; 288 puts the seen count; 199 gives 1 on the bike, else 0
	// (tools/harness/script_counts.py). With no save, 349 and 288 stop the script.
	{
		Builder cb(1);
		cb.entry(0);
		cb.op(giveBadge).u16(7).op(badgeCount).u16(0x8000).op(seenCount).u16(0x8001).op(onBicycle).u16(0x8002);
		cb.op(cmd::end);
		const Blob countf = cb.done();
		script::Input in;
		in.badges = 0x05;
		in.seen = 493;
		script::ScriptState cs;
		PT_CHECK(script::start(cs, one(countf), {0, 0, 0}) && script::step(cs, commands, one(countf), in));
		PT_CHECK(cs.contexts.empty() && *script::variable(cs, 0x8000) == 3 && *script::variable(cs, 0x8001) == 493);
		PT_CHECK(*script::variable(cs, 0x8002) == 0);
		in.onBicycle = true;
		script::ScriptState onBike;
		PT_CHECK(script::start(onBike, one(countf), {0, 0, 0}) && script::step(onBike, commands, one(countf), in));
		PT_CHECK(*script::variable(onBike, 0x8002) == 1);
		script::ScriptState bare;
		PT_CHECK(script::start(bare, one(countf), {0, 0, 0}) && !script::step(bare, commands, one(countf), {}));
	}
	// 659 copies event variable 0x4049, 646 0x4054, 647 0x4047 and 648 0x4048; 638 gives 1 when 0x4042 is 5 or more
	// (tools/harness/script_event_counts.py).
	{
		const auto ran = [&](std::uint16_t command, std::uint16_t from, std::uint16_t value) {
			Builder eb(1);
			eb.entry(0);
			eb.op(setNumber).u16(from).u16(value);
			eb.op(command).u16(0x8000);
			eb.op(cmd::end);
			script::ScriptState es;
			PT_CHECK(runAll(es, eb.done()));
			return *script::variable(es, 0x8000);
		};
		PT_CHECK(ran(undergroundCountA, 0x4049, 0) == 0 && ran(undergroundCountA, 0x4049, 300) == 300);
		PT_CHECK(ran(undergroundCountB, 0x4054, 3) == 3 && ran(undergroundCountB, 0x4049, 3) == 0);
		PT_CHECK(ran(undergroundCountC, 0x4047, 5) == 5 && ran(undergroundCountD, 0x4048, 6) == 6);
		PT_CHECK(ran(storeVisits, 0x4042, 4) == 0 && ran(storeVisits, 0x4042, 5) == 1 && ran(storeVisits, 0x4042, 9) == 1);
	}
	// 572 keeps its animation, asks for its two sounds and holds the script 316 frames, as in Hearthome City; an
	// animation other than 0 or 1 fails
	// (tools/harness/script_prop_animation.py).
	{
		const auto propFile = [](std::uint16_t animation, std::uint16_t set) {
			Builder pb(1);
			pb.entry(0);
			pb.op(propAnimation).u16(animation).u16(set);
			pb.op(cmd::end);
			return pb.done();
		};
		// Set 4 (Hearthome City and five other zones) and set 3 (the Battle Tower): the end sound and the end come a
		// round of 62 frames apart (tools/harness/field_prop_zones.py).
		struct PropRun {
			std::uint16_t set;
			int endSoundOn, endedOn;
		};
		for (const PropRun run : {PropRun{4, 250, 316}, PropRun{3, 188, 254}}) {
			const Blob propf = propFile(1, run.set);
			script::ScriptState ps;
			PT_CHECK(script::start(ps, one(propf), {0, 0, 0}) && script::step(ps, commands, one(propf), {}));
			// The animation is kept for the drawing until its frames are over.
			PT_CHECK(ps.propAnimation && ps.propAnimation->animation == 1 && ps.propAnimation->set == run.set);
			PT_CHECK(script::load(script::save(ps)) == ps);
			int frames = 1, startedOn = 0, endedOn = 0;
			ps.sounds.clear();
			while (!ps.contexts.empty() && frames < 400 && script::step(ps, commands, one(propf), {})) {
				++frames;
				for (const std::uint16_t sound : ps.sounds) {
					(sound == script::kPropStartSound ? startedOn : endedOn) = frames;
				}
				ps.sounds.clear();
			}
			PT_CHECK(ps.contexts.empty() && frames == 1 + run.endedOn && !ps.propAnimation);
			PT_CHECK(startedOn == 1 + script::kPropStartFrame && endedOn == 1 + run.endSoundOn);
		}
		for (const Blob &bad : {propFile(2, 4), propFile(0, 0)}) {
			script::ScriptState bs;
			PT_CHECK(script::start(bs, one(bad), {0, 0, 0}) && !script::step(bs, commands, one(bad), {}));
		}
	}
	// 671 sounds 1749 once and holds the script 131 frames for shake 0 and 297 for shake 1; shake 2 fails (tools/harness/script_shake.py).
	{
		const auto shakeFile = [](std::uint16_t kind) {
			Builder kb(1);
			kb.entry(0);
			kb.op(shake).u16(kind);
			kb.op(cmd::end);
			return kb.done();
		};
		const auto framesOf = [&](std::uint16_t kind) {
			const Blob shaken = shakeFile(kind);
			script::ScriptState ss;
			int frames = 0;
			if (!script::start(ss, one(shaken), {0, 0, 0})) {
				return -1;
			}
			while (!ss.contexts.empty() && frames < 400 && script::step(ss, commands, one(shaken), {})) {
				++frames;
			}
			return ss.contexts.empty() && ss.sounds == std::vector<std::uint16_t>{1749} ? frames : -1;
		};
		PT_CHECK(framesOf(0) == 132 && framesOf(1) == 298 && framesOf(2) == -1);
	}
	// 717 asks for weather effect 26 to be drawn and yields a frame (tools/harness/script_weather_set.py).
	{
		Builder wb(1);
		wb.entry(0);
		wb.op(drawWeather);
		wb.op(cmd::end);
		const Blob weatherf = wb.done();
		script::ScriptState ws;
		PT_CHECK(script::start(ws, one(weatherf), {0, 0, 0}) && script::step(ws, commands, one(weatherf), {}));
		PT_CHECK(ws.drawnWeather == 26 && !ws.contexts.empty());
		PT_CHECK(script::load(script::save(ws)) == ws);
		PT_CHECK(script::step(ws, commands, one(weatherf), {}) && ws.contexts.empty());
	}
	// 113: 1 when the money is at least the amount (four bytes, never a variable), else 0
	// (tools/harness/script_money.py). With no save it stops the script.
	{
		constexpr std::uint32_t kAmount = 0x10000;
		Builder mb(1);
		mb.entry(0);
		mb.op(hasMoney).u16(0x8000).u16(kAmount & 0xFFFF).u16(kAmount >> 16);
		mb.op(cmd::end);
		const Blob moneyf = mb.done();
		for (const auto &[money, want] : {std::pair{kAmount - 1, 0}, std::pair{kAmount, 1}, std::pair{kAmount + 1, 1}}) {
			script::Input in;
			in.money = money;
			script::ScriptState ms;
			PT_CHECK(script::start(ms, one(moneyf), {0, 0, 0}) && script::step(ms, commands, one(moneyf), in));
			PT_CHECK(ms.contexts.empty() && *script::variable(ms, 0x8000) == want);
		}
		script::ScriptState bare;
		PT_CHECK(script::start(bare, one(moneyf), {0, 0, 0}) && !script::step(bare, commands, one(moneyf), {}));
	}
	// 419 takes an amount (a value) from the money, down to 0, and 427 answers as 113 with a value; both count what
	// 419 took, which waits in `moneyTaken` for whoever holds the money (tools/harness/script_store.py).
	{
		const auto run = [&](std::uint32_t money, std::uint16_t take, std::uint16_t wanted) {
			Builder tb(1);
			tb.entry(0);
			tb.op(setNumber).u16(0x8005).u16(wanted);
			tb.op(takeMoney).u16(take).op(hasMoneyValue).u16(0x8000).u16(0x8005).op(hasMoney).u16(0x8001).u16(wanted).u16(0);
			tb.op(cmd::end);
			const Blob takef = tb.done();
			script::Input in;
			in.money = money;
			script::ScriptState ss;
			PT_CHECK(script::start(ss, one(takef), {0, 0, 0}) && script::step(ss, commands, one(takef), in));
			PT_CHECK(ss.contexts.empty() && script::load(script::save(ss)) == ss);
			return std::tuple{ss.moneyTaken, *script::variable(ss, 0x8000), *script::variable(ss, 0x8001)};
		};
		PT_CHECK((run(1000, 300, 700) == std::tuple{300u, std::uint16_t{1}, std::uint16_t{1}}));
		PT_CHECK((run(1000, 300, 701) == std::tuple{300u, std::uint16_t{0}, std::uint16_t{0}}));
		PT_CHECK((run(100, 300, 0) == std::tuple{100u, std::uint16_t{1}, std::uint16_t{1}}));
		Builder bb(1);
		bb.entry(0);
		bb.op(takeMoney).u16(1).op(cmd::end);
		const Blob baref = bb.done();
		script::ScriptState bare;
		PT_CHECK(script::start(bare, one(baref), {0, 0, 0}) && !script::step(bare, commands, one(baref), {}));
	}
	// The coin prize counter (tools/harness/script_coins.py): 678 gives entry I's item and price; 681 whether the coins
	// hold an amount; 680 takes it only if they do; 640 is 757 with a value. With no coins 681 and 680 fail; with no
	// table, or past it, 678 fails.
	{
		const std::vector<std::uint16_t> table(script::kPrizeEntries * script::kPrizeHalfwords, 0);
		std::vector<std::uint16_t> prizes = table;
		prizes[14] = 359;  // entry 7
		prizes[15] = 4000;
		const auto counter = [&](std::optional<std::uint16_t> coins, std::uint16_t entry) {
			Builder cb(1);
			cb.entry(0);
			cb.op(setNumber).u16(0x8005).u16(entry).op(prizeEntry).u16(0x8005).u16(0x8000).u16(0x8001);
			cb.op(hasCoins).u16(0x800C).u16(0x8001).op(takeCoins).u16(0x8001);
			cb.op(bufferValueNumber).u8(1).u16(0x8001).u8(1).u8(5).op(cmd::end);
			const Blob counterf = cb.done();
			script::Input in;
			in.prizes = prizes;
			script::ScriptState cs;
			cs.coins = coins;
			const bool ran = script::start(cs, one(counterf), {0, 0, 0}) &&
							 script::step(cs, commands, one(counterf), in) &&
							 cs.contexts.empty();
			return std::pair{ran, cs};
		};
		constexpr std::uint16_t kEnough = 4000, kShort = 3999;
		for (const auto &[held, holds, left] : {std::tuple{kEnough, 1, 0}, std::tuple{kShort, 0, int{kShort}}}) {
			const auto [ran, cs] = counter(held, 7);
			PT_CHECK(ran && *script::variable(cs, 0x8000) == 359 && *script::variable(cs, 0x8001) == 4000);
			PT_CHECK(*script::variable(cs, 0x800C) == holds && cs.coins == left);
			PT_CHECK((cs.bufferNumbers[1] == script::BufferNumber{4000, 5, script::NumberPad::Spaces}));
			PT_CHECK(script::load(script::save(cs)) == cs);
		}
		PT_CHECK(!counter(std::nullopt, 7).first && !counter(4000, 19).first);
	}
	// Trendy words (tools/harness/script_trendy_words.py): 637 learns the not-learned word of the draw's rank, its
	// number in the variable and its name in the buffer; with all learned, 0xFFFF and no draw. 639 tells whether all
	// are.
	{
		const auto teach = [&](std::optional<std::uint32_t> learned, std::uint32_t seed) {
			Builder tb(1);
			tb.entry(0);
			tb.op(teachTrendyWord).u16(0x800C).u16(2).op(allTrendyWords).u16(0x800D).op(cmd::end);
			const Blob teachf = tb.done();
			script::Input in;
			in.fieldSeed = seed;
			script::ScriptState ts;
			ts.trendyWords = learned;
			const bool ran = script::start(ts, one(teachf), {0, 0, 0}) && script::step(ts, commands, one(teachf), in) &&
							 ts.contexts.empty();
			return std::pair{ran, ts};
		};
		constexpr std::uint32_t kSeed = 0x12345678, kNext = kSeed * 0x41C64E6Du + 0x6073u;
		for (const std::uint32_t learned : {0u, 0xAAAAAAAAu, 0xFFFF0000u, 0xFFFFFFFEu, 0x7FFFFFFFu}) {
			const auto [ran, ts] = teach(learned, kSeed);
			std::vector<std::uint8_t> clear;
			for (std::uint8_t b = 0; b < 32; ++b) {
				if ((learned >> b & 1) == 0) {
					clear.push_back(b);
				}
			}
			const std::uint8_t word = clear[(kNext >> 16) % clear.size()];
			PT_CHECK(ran && *script::variable(ts, 0x800C) == word && ts.trendyWords == (learned | 1u << word));
			PT_CHECK(ts.fieldSeed == kNext && ts.buffers[2] == script::Text::TrendyWord && ts.bufferValues[2] == word);
			PT_CHECK(*script::variable(ts, 0x800D) == (learned == 0xFFFFFFFEu || learned == 0x7FFFFFFFu ? 1 : 0));
			PT_CHECK(script::load(script::save(ts)) == ts);
		}
		const auto [ranAll, all] = teach(0xFFFFFFFFu, kSeed);
		PT_CHECK(ranAll && *script::variable(all, 0x800C) == 0xFFFF && !all.fieldSeed && all.trendyWords == 0xFFFFFFFFu);
		PT_CHECK(*script::variable(all, 0x800D) == 1 && all.buffers[2] == script::Text::None);
		PT_CHECK(!teach(std::nullopt, kSeed).first);
	}
	// The move tutor's list and costs (tools/harness/script_tutor_list.py): 742 lists group G's moves and a last row
	// that cancels, A gives the move; 748 opens its costs' window and holds 7 frames; 749 closes it.
	{
		std::vector<script::TutorMove> table(script::kTutorRows, script::TutorMove{1, {}, 2});
		table[3] = script::TutorMove{291, {2, 4, 2, 0}, 0};
		table[9] = script::TutorMove{210, {1, 1, 1, 1}, 0};
		const auto tutor = [&](std::uint16_t slot, std::uint16_t group, std::uint16_t key) {
			Builder tb(1);
			tb.entry(0);
			tb.op(tutorList).u16(slot).u16(group).u16(0x800C);
			tb.op(openTutorCosts).u8(21).u8(1).u16(0x800C).u16(0x800C).op(closeTutorCosts).op(cmd::end);
			const Blob tutorf = tb.done();
			script::Input in;
			in.tutorMoves = table;
			script::ScriptState ts;
			bool ran = script::start(ts, one(tutorf), {0, 0, 0}) && script::step(ts, commands, one(tutorf), in);
			const bool listed = ts.menu && ts.menu->moveNames && ts.menu->options.size() == 3 &&
								ts.menu->options[2] == script::MenuOption{5, script::kMenuCancelled};
			PT_CHECK(!ran || script::load(script::save(ts)) == ts);
			int costsAt = -1, frames = 0;
			for (int k = 1; ran && k < 60 && !ts.contexts.empty(); ++k) {
				script::Input press = in;
				if (k == 10) {
					press.pressed = key;
					press.press = key == script::pad::a;
				}
				ran = script::step(ts, commands, one(tutorf), press).has_value();
				if (ts.tutorCosts && costsAt < 0) {
					costsAt = k;
					PT_CHECK((ts.tutorCosts->costs == std::array<std::uint8_t, 4>{2, 4, 2, 0}) && ts.tutorCosts->x == 21);
					PT_CHECK(script::load(script::save(ts)) == ts);
				}
				frames = k;
			}
			return std::tuple{ran && listed, ran ? script::variable(ts, 0x800C).value_or(0) : 0, frames - costsAt};
		};
		const auto [listed, taught, held] = tutor(0xFF, 0, script::pad::a);
		PT_CHECK(listed && taught == 291 && held == 7);
		// B gives kMenuCancelled, which is no move: 748 is refused.
		PT_CHECK(!std::get<0>(tutor(0xFF, 0, script::pad::b)));
		PT_CHECK(!std::get<0>(tutor(0, 0, script::pad::a)) && !std::get<0>(tutor(0xFF, 3, script::pad::a)));
	}
	// Rotom's forms (tools/harness/script_rotom.py): 771 counts the Rotom not of form 0 and gives the first's slot, or
	// 0xFF; 772 sets a Rotom's form and leaves another species; 773 reads a member's form, after 772's.
	{
		const auto rotom = [&](std::vector<std::uint16_t> species, std::vector<std::uint8_t> forms, std::uint16_t slot,
							   std::uint16_t form) {
			Builder ob(1);
			ob.entry(0);
			ob.op(countChangedRotom).u16(0x8003).u16(0x8004).op(setRotomForm).u16(slot).u16(3).u16(0).u16(form);
			ob.op(formOf).u16(slot).u16(0x8005).op(countChangedRotom).u16(0x8006).u16(0x8007).op(cmd::end);
			const Blob rotomf = ob.done();
			script::Input in;
			in.partySpecies = std::move(species);
			in.partyForms = std::move(forms);
			script::ScriptState os;
			const bool ran = script::start(os, one(rotomf), {0, 0, 0}) && script::step(os, commands, one(rotomf), in) &&
							 os.contexts.empty();
			PT_CHECK(script::load(script::save(os)) == os);
			std::vector<std::uint16_t> got;
			for (std::uint16_t v = 0x8003; ran && v <= 0x8007; ++v) {
				got.push_back(script::variable(os, v).value_or(0xEEEE));
			}
			return std::pair{got, os.rotomForms};
		};
		// An egg (species 0) of form 3 is not counted; slot 1's Rotom goes to form 0.
		const auto [got, forms] = rotom({387, 479, 0, 479}, {0, 2, 3, 5}, 1, 0);
		PT_CHECK((got == std::vector<std::uint16_t>{2, 1, 0, 1, 3}));
		PT_CHECK((forms == std::vector<script::RotomForm>{{1, 0, 3}}));
		const auto [other, none] = rotom({387, 479}, {0, 0}, 0, 4);
		PT_CHECK((other == std::vector<std::uint16_t>{0, 0xFF, 0, 0, 0xFF}) && none.empty());
		PT_CHECK(rotom({479}, {0}, 1, 1).first.empty() && rotom({479}, {0}, 0, 6).first.empty() &&
				 rotom({479}, {}, 0, 1).first.empty());
	}
	// Ribbons and effort (tools/harness/script_ribbon_give.py): 560 reads member S's ribbon K, 561 gives it, 563 sums
	// the effort values. Each fails with no party, a slot past it, or no table; 560 sees what 561 gave.
	{
		std::vector<std::uint16_t> fields(script::kRibbonCount, 25);
		fields[24] = 102;  // B + 0x14 bit 24
		fields[1] = 7;  // no ribbon bit
		const auto ribbons = [&](std::optional<std::vector<std::array<std::uint32_t, 3>>> party, std::uint16_t slot,
								 std::uint16_t k, bool give) {
			Builder rb(1);
			rb.entry(0);
			if (give) {
				rb.op(giveRibbon).u16(slot).u16(k);
			}
			rb.op(hasRibbon).u16(0x800C).u16(slot).u16(k).op(effortTotal).u16(0x800D).u16(slot).op(cmd::end);
			const Blob ribbonf = rb.done();
			script::Input in;
			in.ribbonFields = fields;
			in.partyRibbons = party;
			in.partyEffort = party ? std::optional<std::vector<std::uint16_t>>{std::vector<std::uint16_t>(party->size(), 510)}
								   : std::nullopt;
			script::ScriptState rs;
			const bool ran = script::start(rs, one(ribbonf), {0, 0, 0}) && script::step(rs, commands, one(ribbonf), in) &&
							 rs.contexts.empty();
			return std::pair{ran, rs};
		};
		using Words = std::vector<std::array<std::uint32_t, 3>>;
		const Words two{{0, 0, 0}, {0, 1u << 24, 0}};
		PT_CHECK(ribbons(two, 1, 24, false).first && *script::variable(ribbons(two, 1, 24, false).second, 0x800C) == 1);
		const auto [ranOn0, given] = ribbons(two, 0, 24, true);
		PT_CHECK(ranOn0 && *script::variable(given, 0x800C) == 1 && *script::variable(given, 0x800D) == 510);
		PT_CHECK((given.ribbonsGiven == std::vector<script::RibbonGiven>{{0, 102}}));
		PT_CHECK(script::load(script::save(given)) == given);
		PT_CHECK(*script::variable(ribbons(two, 0, 24, false).second, 0x800C) == 0);
		PT_CHECK(!ribbons(std::nullopt, 0, 24, false).first && !ribbons(two, 2, 24, false).first);
		PT_CHECK(!ribbons(two, 0, 80, false).first && !ribbons(two, 0, 1, false).first);
		PT_CHECK(script::ribbonBit(25) && script::ribbonBit(52) && script::ribbonBit(142) && !script::ribbonBit(53) &&
				 !script::ribbonBit(77) && script::ribbonBit(109)->run == 1 && script::ribbonBit(109)->bit == 31);
	}
	// 526 makes the map block the tram's at stop 2, or keeps the tram's own; 528 gives 5 at the stop written, else 6,
	// and fails with no tram; each in the same frame (tools/harness/script_tram.py).
	{
		const auto tram = [&](std::optional<std::uint8_t> before, std::uint16_t stop) {
			Builder tb(1);
			tb.entry(0);
			tb.op(setUpTram).op(tramAt).u16(stop).u16(0x800C).op(cmd::end);
			const Blob tf = tb.done();
			script::ScriptState ts;
			ts.waterLevel = 1;
			if (before) {
				ts.waterLevel.reset();
				ts.tramStop = before;
			}
			const bool ran = script::start(ts, one(tf), {0, 0, 0}) && script::step(ts, commands, one(tf), {});
			return std::tuple{ran && ts.contexts.empty(), ts.tramStop, ts.waterLevel, *script::variable(ts, 0x800C)};
		};
		PT_CHECK((tram(std::nullopt, 2) == std::tuple{true, std::optional<std::uint8_t>{2}, std::nullopt, 5}));
		PT_CHECK((tram(std::nullopt, 0) == std::tuple{true, std::optional<std::uint8_t>{2}, std::nullopt, 6}));
		PT_CHECK((tram(1, 1) == std::tuple{true, std::optional<std::uint8_t>{1}, std::nullopt, 5}));
		PT_CHECK((tram(0, 1) == std::tuple{true, std::optional<std::uint8_t>{0}, std::nullopt, 6}));
		Builder notram(1);
		notram.entry(0);
		notram.op(tramAt).u16(0).u16(0x800C).op(cmd::end);
		script::ScriptState none;
		PT_CHECK(!runAll(none, notram.done()));
	}
	// 527 moves the tram's stop at once by the stop it is at and the one asked for (a variable), asks the field for the
	// ride and waits until the field has made it; a mode past 3 and 4, or no tram, is refused
	// (tools/harness/script_tram_ride.py).
	{
		const auto ride = [&](std::optional<std::uint8_t> at, std::uint16_t asked, std::uint16_t mode) {
			Builder rb(1);
			rb.entry(0);
			rb.op(setNumber).u16(0x8006).u16(asked).op(rideTram).u16(0x8006).u16(mode).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob rf = rb.done();
			script::ScriptState rs;
			rs.tramStop = at;
			if (!script::start(rs, one(rf), {0, 0, 0}) || !script::step(rs, commands, one(rf), {})) {
				return std::optional<std::pair<std::uint8_t, script::TramRide>>{};
			}
			PT_CHECK(rs.contexts.size() == 1 && script::load(script::save(rs)) == rs);
			PT_CHECK(script::step(rs, commands, one(rf), {}) && rs.contexts.size() == 1);
			const script::TramRide asking = *rs.tramRide;
			rs.tramRide.reset();
			PT_CHECK(script::step(rs, commands, one(rf), {}) && rs.contexts.empty() && script::variable(rs, 0x4000) == 1);
			return std::optional{std::pair{*rs.tramStop, asking}};
		};
		using script::TramRide;
		const std::array<std::array<std::uint8_t, 3>, 3> next{{{2, 1, 2}, {0, 2, 2}, {0, 1, 1}}};
		for (std::uint8_t at = 0; at < 3; ++at) {
			for (std::uint8_t asked = 0; asked < 3; ++asked) {
				const std::uint8_t to = next[at][asked];
				PT_CHECK((ride(at, asked, 3) == std::pair{to, TramRide{at, to, false}}));
			}
		}
		PT_CHECK((ride(2, 1, 4) == std::pair{std::uint8_t{1}, TramRide{2, 1, true}}));
		PT_CHECK((ride(0, 7, 3) == std::pair{std::uint8_t{2}, TramRide{0, 2, false}}));
		PT_CHECK(!ride(2, 0, 5) && !ride(std::nullopt, 0, 3));
	}
	tramRides();
	sails();
	// 573 asks for a trip to a zone, tile and facing and waits until it is made; kind 2 or 3 with its prop
	// not near the player goes on in the next frame with no trip; a kind or facing past 3, or no word on the props, is
	// refused (tools/harness/script_sail.py).
	{
		const auto trip = [&](std::uint8_t kind, std::uint8_t facing, std::optional<std::uint8_t> props) {
			Builder voyage(1);
			voyage.entry(0);
			voyage.op(sail).u8(kind).u8(facing).u16(288).u16(100).u16(502).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob voyageFile = voyage.done();
			script::ScriptState ss;
			script::Input in;
			in.sailProps = props;
			if (!script::start(ss, one(voyageFile), {0, 0, 0}) || !script::step(ss, commands, one(voyageFile), in)) {
				return std::optional<std::pair<std::optional<script::Sail>, int>>{};
			}
			const std::optional<script::Sail> asked = ss.sail;
			PT_CHECK(script::load(script::save(ss)) == ss);
			int frames = 1;
			for (; !ss.contexts.empty() && frames < 4; ++frames) {
				PT_CHECK(script::step(ss, commands, one(voyageFile), in));
				ss.sail.reset();
			}
			PT_CHECK(ss.contexts.empty() && script::variable(ss, 0x4000) == 1);
			return std::optional{std::pair{asked, frames}};
		};
		using script::Sail;
		const auto made = [](std::uint8_t kind, std::uint8_t facing) {
			return std::optional{std::pair{std::optional{Sail{kind, facing, 288, 100, 502}}, 3}};
		};
		PT_CHECK(trip(0, 2, std::nullopt) == made(0, 2) && trip(1, 0, std::nullopt) == made(1, 0));
		PT_CHECK(trip(3, 3, std::uint8_t{1 << 3}) == made(3, 3) && trip(2, 1, std::uint8_t{1 << 2}) == made(2, 1));
		const auto skipped = std::optional{std::pair{std::optional<Sail>{}, 2}};
		PT_CHECK(trip(3, 3, std::uint8_t{1 << 2}) == skipped && trip(2, 0, std::uint8_t{0}) == skipped);
		PT_CHECK(!trip(4, 0, std::nullopt) && !trip(0, 4, std::nullopt) && !trip(3, 0, std::nullopt));
	}
	// A script that fades out and closes the map, then meets a command that does not exist: dropScripts leaves nothing of
	// it (play.md, After an error), and what it set stays. The start place and what is refused are saved.
	{
		constexpr std::uint16_t kNoCommand = 0xFFFF, kSet = 7;
		Builder db(1);
		db.entry(0);
		db.op(setNumber).u16(0x4000).u16(kSet).op(startFade).u16(6).u16(1).u16(0).u16(0).op(closeField).op(kNoCommand);
		const Blob file = db.done();
		script::ScriptState ds;
		PT_CHECK(script::start(ds, one(file), {0, 0, 0}).has_value());
		int frames = 0;
		while (frames < 40 && script::step(ds, commands, one(file), {})) {
			++frames;
		}
		PT_CHECK(frames > 1 && frames < 40 && ds.fade && ds.fieldClosed);
		ds.startedAt = script::ScriptStart{{411, 3, 4, 1}, -5, true, true};
		ds.refused = {{3000, 9}, {2}};
		const auto loaded = script::load(script::save(ds));
		PT_CHECK(loaded.has_value() && *loaded == ds);
		script::dropScripts(ds);
		PT_CHECK(ds.contexts.empty() && !ds.fade && !ds.fieldClosed && !ds.startedAt);
		PT_CHECK(*script::variable(ds, 0x4000) == kSet && ds.refused.scripts.size() == 2);
	}
}
