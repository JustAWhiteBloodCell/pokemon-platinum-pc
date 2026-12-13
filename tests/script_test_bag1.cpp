// The bag, the party and the save on scripts built here, part 1 (script_test.cpp runs them;
// docs/design/script-runner.md).

#include "script_test_parts.h"

void bag1() {
	const auto commands = script::Commands::engine();
	const auto build = [](std::vector<std::array<std::uint16_t, 3>> asks) {
		Builder f(1);
		f.entry(0);
		std::uint16_t into = 0x8000;
		for (const auto &[command, item, n] : asks) {
			f.op(command).u16(item).u16(n).u16(into++);
		}
		f.op(cmd::end);
		return f.done();
	};
	// 5 of item 17 in the bag, with pending changes on top; room for up to 7 of anything; item 9 has no pocket.
	const auto held = [](std::uint16_t item, std::span<const script::ItemChange> pending) {
		std::int32_t n = item == 17 ? 5 : 0;
		for (const script::ItemChange &c : pending) {
			n += c.item == item ? (c.take ? -c.n : c.n) : 0;
		}
		return n;
	};
	script::Input bag;
	bag.itemCount = [&](std::uint16_t item,
						std::span<const script::ItemChange> pending) -> rom::Result<std::optional<std::uint16_t>> {
		if (item == 9) {
			return std::unexpected(rom::Error{"item 9 has no pocket"});
		}
		const auto n = held(item, pending);
		return n > 0 ? std::optional<std::uint16_t>{static_cast<std::uint16_t>(n)} : std::nullopt;
	};
	bag.itemRoom = [&](std::uint16_t item, std::uint16_t n,
					   std::span<const script::ItemChange> pending) -> rom::Result<bool> {
		if (item == 9) {
			return std::unexpected(rom::Error{"item 9 has no pocket"});
		}
		return held(item, pending) + n <= 7;
	};
	// The variables 0x8000 on get each answer in turn; none if the script does not end in its first step.
	const auto answers = [&](std::vector<std::array<std::uint16_t, 3>> asks, const script::Input &input,
							 std::vector<script::ItemChange> *changes = nullptr) -> std::optional<std::vector<std::uint16_t>> {
		const Blob file = build(asks);
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x4010, 17) && script::setVariable(s, 0x4011, 6));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		if (!script::step(s, commands, one(file), input) || !s.contexts.empty()) {
			return std::nullopt;
		}
		if (changes) {
			*changes = s.items;
		}
		std::vector<std::uint16_t> got;
		for (std::size_t k = 0; k < asks.size(); ++k) {
			got.push_back(*script::variable(s, static_cast<std::uint16_t>(0x8000 + k)));
		}
		return got;
	};
	using Got = std::optional<std::vector<std::uint16_t>>;
	PT_CHECK((answers({{bagHas, 17, 5}, {bagHas, 17, 6}, {bagHas, 18, 0}, {bagHas, 0x4010, 0x4011}}, bag) ==
			  Got{{1, 0, 0, 0}}));
	PT_CHECK((answers({{bagRoom, 17, 2}, {bagRoom, 17, 3}, {bagRoom, 0x4010, 0x4011}}, bag) == Got{{1, 0, 0}}));
	std::vector<script::ItemChange> changes;
	PT_CHECK((answers({{giveItem, 17, 2}, {giveItem, 17, 1}, {bagHas, 17, 7}, {takeItem, 17, 8}, {takeItem, 17, 7},
					   {bagHas, 17, 1}, {takeItem, 18, 0}},
					  bag, &changes) == Got{{1, 0, 1, 0, 1, 0, 0}}));
	PT_CHECK((changes == std::vector<script::ItemChange>{{17, 2, false}, {17, 7, true}}));
	for (const std::uint16_t command : {giveItem, takeItem, bagRoom, bagHas}) {
		PT_CHECK(!answers({{command, 9, 1}}, bag) && !answers({{command, 17, 1}}, {}));
	}
	// 127 and 128 take an item and a variable.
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
	script::Input items;
	items.itemPocket = [](std::uint16_t item) -> rom::Result<std::uint8_t> {
		if (item == 9) {
			return std::unexpected(rom::Error{"no item 9"});
		}
		return static_cast<std::uint8_t>(item == 17 ? 1 : 3);
	};
	PT_CHECK(single(itemPocket, 17, items) == 1u && single(itemPocket, 0x4010, items) == 1u && single(itemPocket, 328, items) == 3u);
	PT_CHECK(!single(itemPocket, 9, items) && !single(itemPocket, 17, {}));
	// 101: the person with the id has their flag set and is asked to go; no one with the id, nothing.
	script::Input people;
	people.flagOf = [](std::uint16_t id) { return id == 3 ? std::optional<std::uint16_t>{1000} : std::nullopt; };
	for (const std::uint16_t who : {std::uint16_t{3}, std::uint16_t{0x4010}, std::uint16_t{5}}) {
		Builder f(1);
		f.entry(0);
		f.op(removePerson).u16(who);
		f.op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x4010, 3) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), people) && s.contexts.empty());
		const bool there = who != 5;
		PT_CHECK(script::flag(s, 1000) == there && s.removed == (there ? std::vector<std::uint16_t>{3} : std::vector<std::uint16_t>{}));
		script::ScriptState blind;
		PT_CHECK(script::start(blind, one(file), {0, 0, 0}) && !script::step(blind, commands, one(file), {}));
	}
	// 180 waits until the starter screen closes; 181 writes the pick to 0x4030 and goes on
	// (tools/harness/script_starter.py). 181 with no pick, a pick with no screen and a fourth cursor fail.
	{
		Builder f(1);
		f.entry(0);
		f.op(openStarters).op(takeStarter).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(!script::chooseStarter(s, 0));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK(s.starterScreen && !s.starterPick && s.contexts.size() == 1);
		PT_CHECK(script::step(s, commands, one(file)) && s.starterScreen && s.contexts.size() == 1);
		PT_CHECK(script::load(script::save(s)) == s);
		PT_CHECK(!script::chooseStarter(s, 3) && s.starterScreen);
		PT_CHECK(script::chooseStarter(s, 1) && !s.starterScreen && s.starterPick == 390);
		PT_CHECK(script::load(script::save(s)) == s);
		PT_CHECK(script::step(s, commands, one(file)) && s.contexts.empty());
		PT_CHECK(script::variable(s, 0x4030) == 390 && script::variable(s, 0x4000) == 1 && !s.starterPick);
		Builder g(1);
		g.entry(0);
		g.op(takeStarter).op(cmd::end);
		script::ScriptState t;
		PT_CHECK(!runAll(t, g.done()));
	}
	// 150 asks for a Pokémon (species from a variable, level, item) and holds the script giftFrames; then whoever keeps
	// the party answers, and the variable gets 1 if it was added, 0 if the party was full
	// (tools/harness/script_gift.py).
	for (const bool added : {true, false}) {
		Builder f(1);
		f.entry(0);
		f.op(givePokemon).u16(0x8000).u16(5).u16(0).u16(0x800C).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8000, 387) && script::setVariable(s, 0x800C, 7));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK((s.gift == script::Gift{387, 5, 0}) && s.contexts.size() == 1);
		PT_CHECK(script::load(script::save(s)) == s);
		PT_CHECK(script::giftTaken(s, added).has_value() && !s.gift);
		int steps = 0;
		while (steps < 10 && !s.contexts.empty()) {
			PT_CHECK(script::step(s, commands, one(file)));
			++steps;
		}
		PT_CHECK(steps == script::kGiftFrames && script::variable(s, 0x800C) == (added ? 1 : 0));
		PT_CHECK(!script::giftTaken(s, true));
	}
	// 151 asks for an egg (species and place, values) and holds the script giftFrames, then until whoever keeps the
	// party takes it; with six in the party it asks nothing and goes on (tools/harness/script_egg.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(giveEgg).u16(0x8004).u16(11).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387, 0};
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 175));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK((s.gift == script::Gift{175, 0, 0, 2011}) && s.contexts.size() == 1);
		PT_CHECK(script::load(script::save(s)) == s);
		int steps = 1;
		while (steps < 10 && !s.contexts.empty()) {
			PT_CHECK(script::step(s, commands, one(file), in));
			++steps;
		}
		PT_CHECK(steps == 10 && !s.contexts.empty());  // held until the egg is taken
		PT_CHECK(script::giftTaken(s, true).has_value());
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty());

		script::ScriptState full;
		in.partySpecies = std::vector<std::uint16_t>(6, 387);
		PT_CHECK(script::setVariable(full, 0x8004, 175));
		PT_CHECK(script::start(full, one(file), {0, 0, 0}) && script::step(full, commands, one(file), in));
		PT_CHECK(!full.gift && full.contexts.empty());

		script::ScriptState unknown;
		PT_CHECK(script::start(unknown, one(file), {0, 0, 0}) && !script::step(unknown, commands, one(file)));
	}
	// 187 opens the naming screen for a party member (a value) and holds until it closes; its variable then gets 0 for
	// a name written or 1 for one kept, and the next command runs kNameWrittenFrames or kNameKeptFrames after the frame
	// that closed it (tools/harness/script_naming.py). A slot past the party is refused.
	for (const bool written : {true, false}) {
		Builder f(1);
		f.entry(0);
		f.op(nameMember).u16(0x8005).u16(0x800C).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387, 175};
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8005, 1) && script::setVariable(s, 0x800C, 7));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK((s.naming == script::Naming{1, false, false}) && s.contexts.size() == 1);
		script::ScriptState none;
		PT_CHECK(!script::nameChosen(none, true));
		for (int i = 0; i < 20; ++i) {
			PT_CHECK(script::step(s, commands, one(file), in));
		}
		PT_CHECK(s.naming && s.contexts.size() == 1 && script::variable(s, 0x800C) == 7);
		PT_CHECK(script::nameChosen(s, written).has_value() && !script::nameChosen(s, written));
		PT_CHECK(script::load(script::save(s)) == s);
		int frames = 0;
		while (frames < 400 && !s.contexts.empty()) {
			PT_CHECK(script::step(s, commands, one(file), in));
			++frames;
		}
		PT_CHECK(frames == (written ? script::kNameWrittenFrames : script::kNameKeptFrames) && !s.naming);
		PT_CHECK(script::variable(s, 0x800C) == (written ? script::kNameWritten : script::kNameKept));

		script::ScriptState past;
		PT_CHECK(script::setVariable(past, 0x8005, 2) && script::start(past, one(file), {0, 0, 0}));
		PT_CHECK(!script::step(past, commands, one(file), in));
	}
	// 293 asks for a battle with one trainer (a value) and waits for it; 236 then reads the result
	// (tools/harness/script_rivalbattle.py).
	for (const std::uint32_t result : {std::uint32_t{1}, std::uint32_t{2}}) {
		Builder f(1);
		f.entry(0);
		f.op(rivalBattle).u16(0x8004).op(notLost).u16(0x800C).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 851) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file)) && s.contexts.size() == 1);
		PT_CHECK((s.battle == script::BattleRequest{851, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file)) && s.contexts.size() == 1);
		s.battle.reset();
		s.battleResult = result;
		PT_CHECK(script::step(s, commands, one(file)) && s.contexts.empty());
		PT_CHECK(script::variable(s, 0x800C) == (result == 1 ? 1 : 0));
	}
	// 222 copies 0x4030 into its variable (tools/harness/script_starterread.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(readStarter).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, script::kStarterVariable, 390) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file)) && s.contexts.empty() && script::variable(s, 0x8004) == 390);
	}
	// 98 and 99 ask the field to pause and let go a person's own movement, by id as written, and go on
	// (tools/harness/script_pause.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(pauseMovement).u16(2).op(resumeMovement).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)) && s.contexts.empty());
		PT_CHECK((s.pauses == std::vector<script::PauseSet>{{2, true}, {0x8004, false}}));
		PT_CHECK(script::load(script::save(s)) == s);
	}
	// 776 asks for 0xF1's stand-in on a tile (values), 94 may then move 0xF1, and 777 deletes it; 94 on 0xF1 or 777
	// with no stand-in stops the script (tools/harness/script_standin.py).
	{
		const auto ran = [&](auto &&ops) {
			Builder f(1);
			f.entry(0);
			f.op(setNumber).u16(0x8004).u16(4);
			ops(f);
			f.op(cmd::end);
			f.label("list");
			f.u16(14).u16(1).u16(0xFE).u16(0);
			const Blob file = f.done();
			script::ScriptState s;
			const bool ok = script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)).has_value();
			return std::pair{ok, s};
		};
		auto [made, s] = ran([](Builder &f) { f.op(makeStandIn).u16(0x8004).u16(9).op(dropStandIn).op(makeStandIn).u16(5).u16(6); });
		PT_CHECK(made && s.standIn && (s.standIns == std::vector<script::StandInChange>{{true, 4, 9}, {}, {true, 5, 6}}));
		PT_CHECK(script::load(script::save(s)) == s);
		PT_CHECK(!ran([](Builder &f) { f.op(dropStandIn); }).first);
		PT_CHECK(!ran([](Builder &f) { f.op(move).u16(0xF1).to("list"); }).first);
		PT_CHECK(ran([](Builder &f) { f.op(makeStandIn).u16(1).u16(1).op(move).u16(0xF1).to("list"); }).first);
		// 102 makes it with the camera on it, and 103 deletes it as 777 does (tools/harness/script_camera.py).
		auto [focused, c] = ran([](Builder &f) { f.op(makeFocus).u16(0x8004).u16(9).op(dropFocus).op(makeFocus).u16(5).u16(6); });
		PT_CHECK(focused && c.standIn &&
				 (c.standIns == std::vector<script::StandInChange>{{true, 4, 9, true}, {}, {true, 5, 6, true}}));
		PT_CHECK(script::load(script::save(c)) == c);
		PT_CHECK(!ran([](Builder &f) { f.op(dropFocus); }).first);
		PT_CHECK(ran([](Builder &f) { f.op(makeStandIn).u16(1).u16(1).op(dropFocus); }).first);
		// 817 asks the field to raise people 0x20 and 2; 818 changes nothing the engine keeps
		// (tools/harness/script_raise.py).
		auto [raised, rs] = ran([](Builder &f) { f.op(raisePeople); });
		PT_CHECK(raised && rs.raise && script::load(script::save(rs)) == rs);
	}
	// 220 puts the rival's starter's name in its buffer: 390 after 387, 393 after 390, 387 after anything else
	// (tools/harness/script_rivalstarter.py).
	for (const auto &[picked, rival] : {std::pair{387, 390}, {390, 393}, {393, 387}, {5, 387}}) {
		Builder f(1);
		f.entry(0);
		f.op(bufferRivalStarter).u8(2).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, script::kStarterVariable, static_cast<std::uint16_t>(picked)));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)) && s.contexts.empty());
		PT_CHECK(s.buffers[2] == script::Text::SpeciesName && s.bufferValues[2] == rival);
		PT_CHECK(script::load(script::save(s)) == s);
	}
	// 834 puts the third starter's name in a colour in its buffer: 393 for 387, 387 for 390, 390 for anything else
	// (tools/harness/script_thirdstarter.py).
	for (const auto &[picked, third] : {std::pair{387, 393}, {390, 387}, {393, 390}, {5, 390}}) {
		Builder f(1);
		f.entry(0);
		f.op(bufferThirdStarter).u8(2).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, script::kStarterVariable, static_cast<std::uint16_t>(picked)));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)) && s.contexts.empty());
		PT_CHECK(s.buffers[2] == script::Text::ColouredSpeciesName && s.bufferValues[2] == third);
		PT_CHECK(script::textBank(script::Text::ColouredSpeciesName) == 413);
		PT_CHECK(script::load(script::save(s)) == s);
	}
	// 60 asks for the field menu after the script where the zone's place is not 0, and fails with no place
	// (tools/harness/script_menu_after.py).
	for (const std::optional<std::uint8_t> place : {std::optional<std::uint8_t>{5}, std::optional<std::uint8_t>{0},
													std::optional<std::uint8_t>{}}) {
		Builder f(1);
		f.entry(0);
		f.op(menuAfter).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		script::Input in;
		in.place = place;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		const bool ran = script::step(s, commands, one(file), in).has_value();
		PT_CHECK(ran == place.has_value() && s.menuAfter == (place && *place != 0));
		PT_CHECK(script::load(script::save(s)) == s);
	}
	// 703 holds the Cycling Road's music 0x4A5, 201 1 sets the slope ride and 201 0 or 2 clears it
	// (tools/harness/script_cycling.py); 789 reads the field's weather into a variable, and fails with no field
	// (tools/harness/script_weather_word.py); 694 changes nothing the engine keeps, and fails for a person not there.
	{
		Builder f(2);
		f.entry(0);
		f.op(holdMusic).op(slopeRide).u8(1).op(readWeather).u16(0x8000).op(holdPerson).u16(4).u8(1).op(cmd::end);
		f.entry(1);
		f.op(slopeRide).u8(1).op(slopeRide).u8(2).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		script::Input in;
		in.weather = 14;
		in.movementOf = [](std::uint16_t id) -> std::optional<std::uint16_t> {
			return id == 4 ? std::optional<std::uint16_t>{1} : std::nullopt;
		};
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in) && s.contexts.empty());
		PT_CHECK(s.heldMusic == 0x4A5 && s.slopeRide && script::variable(s, 0x8000) == 14);
		PT_CHECK(script::load(script::save(s)) == s);
		script::ScriptState off;
		PT_CHECK(script::start(off, one(file), {0, 0, 1}) && script::step(off, commands, one(file), in) && !off.slopeRide);
		script::ScriptState noField;
		PT_CHECK(script::start(noField, one(file), {0, 0, 0}) && !script::step(noField, commands, one(file), {}));
		script::ScriptState away;
		in.movementOf = [](std::uint16_t) -> std::optional<std::uint16_t> { return std::nullopt; };
		PT_CHECK(script::start(away, one(file), {0, 0, 0}) && !script::step(away, commands, one(file), in));
	}
	// The sight script's commands (Commands 182-185): 184 reads slot 0's kind, 185 a slot's trainer, 182 asks the field
	// to walk a trainer up, and 183 gives 0 while it walks and 1 after, waiting a frame each time; both slots are
	// dropped when the script ends. With no sighting each fails.
	{
		Builder f(3);
		f.entry(0);
		f.op(sightKindOf).u16(0x800C).op(sightTrainer).u16(0).u16(0x8004).op(sightTrainer).u16(1).u16(0x8005);
		f.op(startApproach).u16(0).op(approachDone).u16(0).u16(0x8006).op(cmd::end);
		f.entry(1);
		f.op(sightTrainer).u16(1).u16(0x8005).op(cmd::end);
		f.entry(2);
		f.op(approachDone).u16(0).u16(0x8007).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		s.sightings[0] = script::ScriptState::Sighting{3, 1, 3203, 204, script::SightKind::Two, 5, false};
		s.sightings[1] = script::ScriptState::Sighting{2, 1, 3206, 207, script::SightKind::Two, 6, false};
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK(script::variable(s, 0x800C) == 2 && script::variable(s, 0x8004) == 204 &&
				 script::variable(s, 0x8005) == 207 && script::variable(s, 0x8006) == 0);
		PT_CHECK(s.sightings[0] && s.sightings[0]->walking && !s.sightings[1]->walking);
		PT_CHECK(script::load(script::save(s)) == s);
		s.sightings[0]->walking = false;  // the field's walk is over
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
		PT_CHECK(!s.sightings[0] && !s.sightings[1]);
		script::ScriptState over;
		over.sightings[0] = script::ScriptState::Sighting{};
		PT_CHECK(script::start(over, one(file), {0, 0, 2}) && script::step(over, commands, one(file), {}) &&
				 script::variable(over, 0x8007) == 1);
		script::ScriptState none;
		none.sightings[0] = script::ScriptState::Sighting{};
		PT_CHECK(script::start(none, one(file), {0, 0, 1}) && !script::step(none, commands, one(file), {}));
	}
	// 799 zeroes the special slot's bytes 8-13, whatever its tag, and fails with no slot
	// (tools/harness/script_distortion_slot.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(clearSlotWords).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		std::array<std::uint8_t, script::kSpecialSlotSize> slot{};
		for (std::size_t i = 0; i < slot.size(); ++i) {
			slot[i] = static_cast<std::uint8_t>(i + 0x40);
		}
		s.specialSlot = slot;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)) && s.contexts.empty());
		for (std::size_t i = 8; i < 14; ++i) {
			slot[i] = 0;
		}
		PT_CHECK(s.specialSlot == slot);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(file), {0, 0, 0}) && !script::step(none, commands, one(file)));
	}
	// 784 holds the script 530 frames and 790 one, changing nothing (tools/harness/script_library_film.py): the script
	// ends that many steps after the one that ran the command.
	for (const auto &[command, frames] : {std::pair{libraryFilm, 530}, std::pair{waitFrame, 1}}) {
		Builder f(1);
		f.entry(0);
		f.op(command).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		const script::ScriptState before = s;
		int steps = 0;
		while (steps < 1000 && !s.contexts.empty()) {
			PT_CHECK(script::step(s, commands, one(file)));
			++steps;
		}
		PT_CHECK(steps == frames && before.saved == s.saved && before.flags == s.flags);
	}
	// 121 adds to the coins up to 50000 and leaves coins at or past it; 630 answers whether the amount fits
	// (tools/harness/script_coins_add.py). Both fail with no coins given.
	for (const auto &[start, amount, added, fits] : {std::tuple{100, 50, 150, 1}, std::tuple{49990, 50, 50000, 0},
													   std::tuple{50000, 50, 50000, 0}, std::tuple{50001, 50, 50001, 0},
													   std::tuple{49950, 50, 50000, 1}}) {
		Builder f(1);
		f.entry(0);
		f.op(canAddCoins).u16(0x8000).u16(0x8001).op(addCoins).u16(0x8001).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		s.coins = static_cast<std::uint16_t>(start);
		PT_CHECK(script::setVariable(s, 0x8001, static_cast<std::uint16_t>(amount)));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)) && s.contexts.empty());
		PT_CHECK(s.coins == added && script::variable(s, 0x8000) == fits);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(file), {0, 0, 0}) && !script::step(none, commands, one(file)));
	}
	// 380 buffers bank 202's entry v, 691 and 837 bank 12's and 13's entry v - 1 (and fail for 0), and 537 sets 0x403B
	// (tools/harness/script_solaceon_buffers.py).
	{
		Builder f(2);
		f.entry(0);
		f.op(bufferBank202).u8(0).u16(3).op(bufferBank12).u8(1).u16(5).op(bufferBank13).u8(2).u16(0x8001);
		f.op(setVariable403B).u16(0x8001).op(cmd::end);
		f.entry(1);
		f.op(bufferBank12).u8(1).u16(0).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8001, 7));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)) && s.contexts.empty());
		PT_CHECK(s.buffers[0] == script::Text::Bank202Entry && s.bufferValues[0] == 3);
		PT_CHECK(s.buffers[1] == script::Text::Bank12Entry && s.bufferValues[1] == 4);
		PT_CHECK(s.buffers[2] == script::Text::Bank13Entry && s.bufferValues[2] == 6);
		PT_CHECK(script::variable(s, 0x403B) == 7 && script::textBank(script::Text::Bank13Entry) == 13);
		PT_CHECK(script::load(script::save(s)) == s);
		script::ScriptState zero;
		PT_CHECK(script::start(zero, one(file), {0, 0, 1}) && !script::step(zero, commands, one(file)));
	}
	// 153 asks whether a member knows a move, not as an egg; 562 and 581 fill buffers; 611 asks every Deoxys's form and
	// goes on in the next frame (tools/harness/script_party_misc.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(memberKnowsMove).u16(0x8004).u16(33).u16(0).op(memberKnowsMove).u16(0x8005).u16(1).u16(0);
		f.op(memberKnowsMove).u16(0x8006).u16(33).u16(1).op(bufferRibbonName).u8(1).u16(24);
		f.op(bufferPhraseWord).u16(2).u16(500).op(setDeoxysForm).u16(3).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387, 0};
		in.partyMoves = std::vector<std::array<std::uint16_t, 4>>{{33, 110, 0, 0}, {33, 0, 0, 0}};
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8004) == 1 && script::variable(s, 0x8005) == 0 && script::variable(s, 0x8006) == 0);
		PT_CHECK(s.buffers[1] == script::Text::RibbonName && s.bufferValues[1] == 24 && script::textBank(script::Text::RibbonName) == 535);
		PT_CHECK(s.buffers[2] == script::Text::PhraseWord && s.bufferValues[2] == 500);
		PT_CHECK(s.deoxysForm == 3 && !s.contexts.empty());
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty());
		// A slot past the party, a fifth form and a word past the banks are refused.
		for (const auto &bad : {std::array<std::uint16_t, 3>{153, 2, 0}, {611, 4, 0}, {581, 0, 2000}}) {
			Builder b(1);
			b.entry(0);
			if (bad[0] == 153) {
				b.op(memberKnowsMove).u16(0x8004).u16(33).u16(bad[1]);
			} else if (bad[0] == 611) {
				b.op(setDeoxysForm).u16(bad[1]);
			} else {
				b.op(bufferPhraseWord).u16(bad[1]).u16(bad[2]);
			}
			b.op(cmd::end);
			const Blob badFile = b.done();
			script::ScriptState t;
			PT_CHECK(script::start(t, one(badFile), {0, 0, 0}) && !script::step(t, commands, one(badFile), in));
		}
	}
	// 212 and 218 fill buffers, 218 passing over its last two operands; 310 goes on and 309 waits 3 frames
	// (tools/harness/script_link_buffers.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(bufferMoveName).u8(1).u16(467).op(bufferSpeciesWith).u8(2).u16(387).u16(0x1234).u8(7);
		f.op(linkClear).op(linkSync).u16(3).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK(s.buffers[1] == script::Text::MoveName && s.bufferValues[1] == 467 &&
				 script::textBank(script::Text::MoveName) == 647);
		PT_CHECK(s.buffers[2] == script::Text::SpeciesName && s.bufferValues[2] == 387);
		int frames = 1;
		while (!s.contexts.empty() && frames < 10) {
			PT_CHECK(script::step(s, commands, one(file)).has_value());
			++frames;
		}
		PT_CHECK(frames == 1 + script::kLinkSyncFrames);
	}
	// 442 asks a gain for a party slot, none for 0; a slot past the party and a gain past 255 are refused.
	{
		Builder f(1);
		f.entry(0);
		f.op(addFriendship).u16(3).u16(1).op(addFriendship).u16(0).u16(0).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387, 390};
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK((s.friendshipGains == std::vector<script::FriendshipGain>{{1, 3}}));
		for (const auto &bad : {std::array<std::uint16_t, 2>{3, 2}, {256, 0}}) {
			Builder b(1);
			b.entry(0);
			b.op(addFriendship).u16(bad[0]).u16(bad[1]).op(cmd::end);
			const Blob badFile = b.done();
			script::ScriptState t;
			PT_CHECK(script::start(t, one(badFile), {0, 0, 0}) && !script::step(t, commands, one(badFile), in));
		}
	}
	// 155 (tools/harness/script_rematch.py): row 0x15, 0x273, 0x274, none, 0x275; 0 unless the talker's movement is
	// 0x31; the first level not beaten, stepped back past an unset gate; 0 for a trainer with no row.
	{
		const std::vector<script::RematchRow> rows{{0x15, 0x273, 0x274, 0xFFFF, 0x275, 0}, {0x2D, 0xFFFF, 0x276, 0x277, 0xFFFF, 0x278}};
		const auto rematch = [&](std::uint16_t trainer, std::uint16_t movement, std::vector<std::uint16_t> flags) {
			Builder f(1);
			f.entry(0);
			f.op(rematchTrainer).u16(trainer).u16(0x800C).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			for (const std::uint16_t id : flags) {
				PT_CHECK(script::setFlag(s, id, true).has_value());
			}
			script::Input in;
			in.talkerMovement = movement;
			in.rematchRows = rows;
			const bool ran = script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in);
			const auto got = script::variable(s, 0x800C);
			return ran && got ? std::optional<std::uint16_t>(*got) : std::nullopt;
		};
		const std::uint16_t beaten = 0x550, gate1 = 0x97F, gate2 = 0x980, gate3 = 0x981, gate4 = 0x982;
		PT_CHECK(rematch(0x15, 0, {}) == 0 && rematch(0x15, 0x31, {}) == 0x15 && rematch(0x15, 0x31, {gate1}) == 0x273);
		PT_CHECK(rematch(0x15, 0x31, {beaten + 0x273, gate1, gate2}) == 0x274);
		PT_CHECK(rematch(0x15, 0x31, {beaten + 0x273, gate1}) == 0x273);
		PT_CHECK(rematch(0x15, 0x31, {beaten + 0x273, beaten + 0x274, gate1, gate2, gate3, gate4}) == 0x275);
		PT_CHECK(rematch(0x15, 0x31, {beaten + 0x273, beaten + 0x274, gate1, gate2, gate3}) == 0x274);
		PT_CHECK(rematch(0x2D, 0x31, {gate1}) == 0x2D && rematch(5, 0x31, {}) == 0);
		// With no one talked to, 155 fails.
		Builder f(1);
		f.entry(0);
		f.op(rematchTrainer).u16(0x15).u16(0x800C).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && !script::step(s, commands, one(file)));
	}
	// 46 shows a message as 45 does, unhurried (tools/harness/script_message_unhurried.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(showMessageUnhurried).u16(0x103).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK(s.message && s.message->index == 3 && s.message->unhurried && !s.message->atOnce);
		const auto loaded = script::load(script::save(s));
		PT_CHECK(loaded && loaded->message == s.message);
	}
	// 733 finds the first member of a species, not an egg; 533 clears 0x403A; 699 waits as 309
	// (tools/harness/script_small_a02.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(memberOfSpecies).u16(0x8004).u16(387).op(memberOfSpecies).u16(0x8005).u16(390);
		f.op(memberOfSpecies).u16(0x8006).u16(1).op(clearVariable403A).op(linkStep).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x403A, 0x1234).has_value());
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{0, 390, 387};  // slot 0 an egg
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8004) == 2 && script::variable(s, 0x8005) == 1 && script::variable(s, 0x8006) == 0xFF);
		PT_CHECK(script::variable(s, 0x403A) == 0);
		int frames = 1;
		while (!s.contexts.empty() && frames < 10) {
			PT_CHECK(script::step(s, commands, one(file), in).has_value());
			++frames;
		}
		PT_CHECK(frames == 1 + script::kLinkSyncFrames);
	}
	// 226 buffers a zone (play names its place), 227 reads today's swarm into two variables and 539 sets the swarm mark
	// (tools/harness/script_sandgem_swarm.py); 227 fails with no swarm given.
	{
		Builder f(1);
		f.entry(0);
		f.op(bufferPlaceName).u8(1).u16(423).op(todaysSwarm).u16(0x8004).u16(0x8005).op(startSwarms).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		script::Input in;
		in.swarm = std::array<std::uint16_t, 2>{343, 263};
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in) && s.contexts.empty());
		PT_CHECK(s.buffers[1] == script::Text::PlaceName && s.bufferValues[1] == 423 && s.swarmsStarted);
		PT_CHECK(script::textBank(script::Text::PlaceName) == 433);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(file), {0, 0, 0}) && !script::step(none, commands, one(file), {}));
	}
	// 355 reads flag 0x965 into a variable, 356 sets it and 357 clears it, each with no flag beside it changed
	// (tools/harness/script_flag965.py).
	for (const bool before : {false, true}) {
		Builder f(1);
		f.entry(0);
		f.op(readStepMark).u16(0x8000).op(setStepMark).op(readStepMark).u16(0x8001).op(clearStepMark).op(readStepMark).u16(0x8002).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setFlag(s, 0x964, before) && script::setFlag(s, 0x966, before));
		PT_CHECK(script::setFlag(s, script::kStepMarkFlag, before));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)) && s.contexts.empty());
		PT_CHECK(script::variable(s, 0x8000) == (before ? 1 : 0) && script::variable(s, 0x8001) == 1 &&
				 script::variable(s, 0x8002) == 0 && script::flag(s, script::kStepMarkFlag) == false);
		PT_CHECK(script::flag(s, 0x964) == before && script::flag(s, 0x966) == before);
	}
	// 207 puts the other character's name in its buffer: bank 553's entry 1 for a boy, 0 for a girl
	// (tools/harness/script_othername.py); a buffer past those kept fails.
	for (const std::uint8_t gender : {std::uint8_t{0}, std::uint8_t{1}}) {
		Builder f(1);
		f.entry(0);
		f.op(bufferOtherName).u8(2).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		s.gender = gender;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)) && s.contexts.empty());
		PT_CHECK(s.buffers[2] == script::Text::OtherName && s.bufferValues[2] == (gender == 0 ? 1 : 0));
		PT_CHECK(script::load(script::save(s)) == s);
		Builder g(1);
		g.entry(0);
		g.op(bufferOtherName).u8(script::bufferCount).op(cmd::end);
		script::ScriptState t;
		PT_CHECK(!runAll(t, g.done()));
	}
	// 161 holds its script fieldRestartFrames (tools/harness/script_maprestart.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(restartField).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		int steps = 0;
		while (steps < 100 && !s.contexts.empty()) {
			PT_CHECK(script::step(s, commands, one(file)));
			++steps;
			if (steps == 1)
				PT_CHECK(script::load(script::save(s)) == s);
		}
		PT_CHECK(steps == script::kFieldRestartFrames + 1 && script::variable(s, 0x4000) == 1);
	}
	// 504 closes the field map and holds its script 7 frames, 2 with the map closed already; 161 starts it again
	// (tools/harness/script_mapclose.py).
	{
		const auto closing = [&](std::vector<std::uint16_t> ops) {
			Builder f(1);
			f.entry(0);
			for (const std::uint16_t op : ops) {
				f.op(op);
			}
			f.op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState cs;
			PT_CHECK(script::start(cs, one(file), {0, 0, 0}));
			int steps = 0;
			while (steps < 100 && !cs.contexts.empty()) {
				PT_CHECK(script::step(cs, commands, one(file)));
				PT_CHECK(script::load(script::save(cs)) == cs);
				++steps;
			}
			return std::pair{steps, cs.fieldClosed};
		};
		using script::kFieldCloseFrames, script::kFieldClosedFrames, script::kFieldRestartFrames;
		PT_CHECK((closing({closeField}) == std::pair{kFieldCloseFrames + 1, true}));
		PT_CHECK((closing({closeField, restartField}) == std::pair{kFieldCloseFrames + kFieldRestartFrames + 1, false}));
		PT_CHECK((closing({closeField, closeField}) == std::pair{kFieldCloseFrames + kFieldClosedFrames + 1, true}));
	}
	// 337 blanks the screens and goes on; a fade (188) shows them again (tools/harness/script_blank.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(blankScreens).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK(s.screensBlank && s.contexts.empty() && script::variable(s, 0x4000) == 1);
		PT_CHECK(script::load(script::save(s)) == s);
		Builder g(1);
		g.entry(0);
		g.op(startFade).u16(6).u16(1).u16(1).u16(0).op(cmd::end);
		const Blob faded = g.done();
		PT_CHECK(script::start(s, one(faded), {0, 0, 0}) && script::step(s, commands, one(faded)) && !s.screensBlank);
	}
	// 109: the person with the id (a value) is given the code as written; no one with the id, or the player, fails.
	script::Input moving;
	moving.movementOf = [](std::uint16_t id) { return id == 2 ? std::optional<std::uint16_t>{0} : std::nullopt; };
	for (const std::uint16_t who : {std::uint16_t{2}, std::uint16_t{0x4010}, std::uint16_t{5}, std::uint16_t{255}}) {
		Builder f(1);
		f.entry(0);
		f.op(setMovement).u16(who).u16(0x4011);
		f.op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x4010, 2) && script::setVariable(s, 0x4011, 48));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		const bool there = who == 2 || who == 0x4010;
		PT_CHECK(script::step(s, commands, one(file), moving).has_value() == there);
		PT_CHECK(s.movementSets == (there ? std::vector<script::MovementSet>{{2, 0x4011}} : std::vector<script::MovementSet>{}));
		script::ScriptState blind;
		PT_CHECK(script::start(blind, one(file), {0, 0, 0}) && !script::step(blind, commands, one(file), {}));
	}
	// 461: without 460 nothing is written; after it, the list as tools/harness/script_journal.py saw it, one 461 a step
	// (460 goes on in the same step).
	{
		Builder n(1);
		n.entry(0);
		n.op(addJournal).u16(16).u16(0).u16(0).u16(0).u16(0).op(cmd::end);
		script::ScriptState none;
		PT_CHECK(runAll(none, n.done()) && none.journal == (std::array<std::uint32_t, 4>{}));
		Builder f(1);
		f.entry(0);
		f.op(giveJournal);
		const std::vector<std::array<std::uint16_t, 5>> chain{{16, 0, 0, 0, 0}, {16, 0, 0, 0, 0}, {19, 5, 0, 0, 0},
															  {19, 6, 0, 0, 0}, {18, 7, 0, 0, 0}, {36, 0, 0, 0, 0},
															  {20, 0, 0, 0, 0}, {30, 0, 0, 0, 0}, {17, 0, 1, 2, 3}};
		for (const auto &c : chain) {
			f.op(addJournal).u16(c[0]).u16(c[1]).u16(c[2]).u16(c[3]).u16(c[4]);
		}
		f.op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		using List = std::array<std::uint32_t, 4>;
		const std::uint32_t a = 0x10, b = 0x50013, c = 0x60013, d = 0x70012, e = 0x24;
		const std::vector<List> want{{a, 0, 0, 0}, {a, 0, 0, 0}, {a, b, 0, 0}, {a, b, c, 0}, {a, b, c, d},
									 {b, c, d, e}, {b, c, d, e}, {b, c, d, e}, {c, d, e, 0x11}};
		std::vector<List> got;
		for (std::size_t k = 0; k < chain.size(); ++k) {
			PT_CHECK(script::step(s, commands, one(file), {}));
			got.push_back(s.journal);
		}
		PT_CHECK(got == want && !s.contexts.empty() && *script::flag(s, script::kJournalFlag));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
	}
	// 48 and 49: A or B ends the wait, in the step it comes; X does not (tools/harness/script_keywait.py).
	for (const std::uint16_t c : {waitKey, waitPress}) {
		for (const auto &[keys, ends] : {std::pair{script::pad::a, true}, {script::pad::b, true}, {script::pad::x, false},
										 {script::pad::up, false}}) {
			Builder f(1);
			f.entry(0);
			f.op(c).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
			PT_CHECK(s.contexts.size() == 1 && s.contexts[0].until == script::Until::Press);
			script::Input in;
			in.pressed = keys;
			in.press = keys == script::pad::a;
			PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty() == ends);
			PT_CHECK(script::variable(s, 0x4000) == (ends ? 1 : 0));
		}
	}
}
