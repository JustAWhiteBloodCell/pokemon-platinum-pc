// Scripts in play: the friendship checker, the Valley Windworks, Giratina's forms, level scripts, the opening, the
// save script and the text speed.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <numbers>
#include <optional>
#include <sstream>
#include <set>
#include <string>
#include <vector>

#include "apps/field_menu.h"
#include "apps/play.h"
#include "apps/pocket_screen_menu.h"
#include "apps/swirl_screen.h"
#include "assets/zone_people.h"
#include "rom_fixture.h"
#include "sim/eggs.h"
#include "sim/legend_scene.h"

using namespace pt;
#include "play.h"

using namespace pt;

namespace pt::play_test {

// Floaroma's friendship checker (zone 443, person 3, script file 1088 entry 4; script-commands/500-599.md, Commands 583
// and 441): 583 then 441 on the party, compared with 150 and 50; 160, 60 and 10 each give their own message.
void friendshipChecker(const rom::Image &image, apps::PlayOptions options) {
	const auto heard = [&](std::uint8_t friendship) {
		sim::battle::Battler lead;
		lead.species = 387;
		lead.level = 10;
		lead.hp = lead.maxHp = 30;
		lead.moves = {33, 0, 0, 0};
		lead.friendship = friendship;
		options.party = {lead};
		options.zone = 443;
		options.at = std::array<std::int32_t, 2>{3, 9};
		options.facing = sim::Facing::Up;
		options.scripts = {};
		std::vector<std::uint16_t> messages;
		auto made = apps::Game::create(image, options);
		PT_CHECK(made.has_value());
		if (!made)
			return messages;
		apps::Game &g = **made;
		PT_CHECK(g.step({}, true).has_value() && g.state().talking.has_value());
		for (int k = 0; k < 2000 && !g.scripts().contexts.empty(); ++k) {
			const auto &m = g.scripts().message;
			if (m && (messages.empty() || messages.back() != m->index))
				messages.push_back(m->index);
			PT_CHECK(g.step({}, k % 8 == 0).has_value());
		}
		PT_CHECK(g.scripts().contexts.empty() && g.scriptError().empty());
		return messages;
	};
	const auto high = heard(160), mid = heard(60), low = heard(10);
	PT_CHECK(!high.empty() && high != mid && mid != low && high != low);
	PT_CHECK(heard(150) == high && heard(50) == mid);
}

// The Valley Windworks' Drifloon (zone 200, person 4, script file 216 entry 6; script-commands/700-799.md, Command
// 701), end to end: the talk, 701's wild battle with Drifloon at level 15, the run away, then 236 and flag 0xAA8.
namespace {

// 634's trip in play from the ROM (script-commands/200-299.md, Command 634): the field warps to zone 172 at (847, 561)
// and, after A, back to zone 164 on the tile it left, facing up, and the screen closes.
void lighthouseTrip(const rom::Image &image, apps::PlayOptions options) {
	constexpr int kKeyAt = 120, kFrames = 400;
	options.zone = 164;
	options.at.reset();
	options.scripts = {};
	options.scripts.screen = script::Screen::Unnamed634;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	const std::int32_t x = g.state().x, z = g.state().z;
	bool viewed = false;
	for (int k = 0; k < kFrames && g.scripts().screen; ++k) {
		PT_CHECK(g.step({}, k == kKeyAt).has_value());
		viewed = viewed || (g.state().zone == 172 && g.state().x == 847 && g.state().z == 561);
	}
	PT_CHECK(viewed && !g.scripts().screen && g.state().zone == 164 && g.state().x == x && g.state().z == z);
	PT_CHECK(g.state().facing == sim::Facing::Up && g.scriptError().empty());
	if (!g.scriptError().empty()) {
		std::fprintf(stderr, "play_test: %s\n", g.scriptError().c_str());
	}
}

}  // namespace

void windworksDrifloon(const rom::Image &image, apps::PlayOptions options) {
	lighthouseTrip(image, options);
	constexpr std::uint16_t kDrifloon = 425, kBeaten = 0xAA8;
	constexpr std::uint8_t kLevel = 15;
	sim::battle::Battler lead;
	lead.species = 387;
	lead.level = 20;
	lead.hp = lead.maxHp = 60;
	lead.speed = 200;  // away at the first try
	lead.moves = {33, 0, 0, 0};
	options.party = {lead};
	options.zone = 200;
	// The zone's entry script shows Drifloon on a Friday once variable 0x4089 is 2 (script-commands/500-599.md, Command
	// 564).
	constexpr std::uint16_t kWindworksVariable = 0x4089, kWindworksDone = 2;
	options.date = {26, 1, 2};
	options.at = std::array<std::int32_t, 2>{241, 661};
	options.facing = sim::Facing::Up;
	options.scripts = {};
	PT_CHECK(script::setVariable(options.scripts, kWindworksVariable, kWindworksDone).has_value());
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	PT_CHECK(g.step({}, true).has_value() && g.state().talking.has_value());
	for (int k = 0; k < 600 && !g.battle() && !g.scripts().contexts.empty(); ++k) {
		PT_CHECK(g.step({}, k % 8 == 0).has_value());
	}
	PT_CHECK(g.battle().has_value() && g.scripts().battle && g.scripts().battle->wildSpecies == kDrifloon);
	if (!g.battle()) {
		std::fprintf(stderr, "play_test: %s\n", g.scriptError().c_str());
		return;
	}
	PT_CHECK(g.battle()->kind == sim::battle::Kind::Wild && g.battle()->battlers[1].species == kDrifloon &&
			 g.battle()->battlers[1].level == kLevel);
	for (int tries = 0; tries < 10 && g.battle(); ++tries) {
		PT_CHECK(g.choose({.kind = sim::wild::Choice::Kind::Run}).has_value());
	}
	PT_CHECK(!g.battle() && g.wild().last == sim::wild::Outcome::Ran && !g.scripts().battle);
	for (int k = 0; k < 600 && !g.scripts().contexts.empty(); ++k) {
		PT_CHECK(g.step({}, k % 8 == 0).has_value());
	}
	const auto beaten = script::flag(g.scripts(), kBeaten);
	PT_CHECK(g.scripts().contexts.empty() && beaten && *beaten && g.scriptError().empty());
}

// 808's forms in play (script-commands/800-899.md, Command 808; saves.md, Forms): the harness's level-5 Giratina takes
// Origin at the next step, with its stats and ability, and 808's request is cleared.
void giratinaFormed(const rom::Image &image, apps::PlayOptions options) {
	auto data = sim::battle::readData(image);
	PT_CHECK(data.has_value());
	if (!data) {
		return;
	}
	auto giratina = sim::battle::fixedPokemon(487, 5, 0xD9E2A6AC, 0x0A818BD9, *data);
	PT_CHECK(giratina.has_value());
	if (!giratina) {
		return;
	}
	options.party = {*giratina};
	options.scripts = {};
	options.scripts.giratinaForms = script::GiratinaForms::Other;
	auto g = apps::Game::create(image, options);
	PT_CHECK(g.has_value());
	if (!g) {
		return;
	}
	PT_CHECK((*g)->step({}).has_value());
	const sim::battle::Battler &b = (*g)->wild().party.front();
	PT_CHECK(!(*g)->scripts().giratinaForms && b.form == 1 && b.ability == 26 && b.attack == 19 && b.spDefence == 15);
}

// 155's table from the ROM's overlay 5 (tools/harness/script_rematch.py read it from RAM).
void rematchTable(const rom::Image &image) {
	auto bytes = rom::codeAt(image, script::kRematchTable, script::kRematchRows * script::kRematchWords * 2);
	auto rows = bytes ? script::rematchRows(*bytes) : script::Result<std::vector<script::RematchRow>>(std::unexpected(script::Error{bytes.error().message}));
	PT_CHECK(rows && rows->size() == script::kRematchRows);
	PT_CHECK(rows && std::ranges::contains(*rows, script::RematchRow{0x15, 0x273, 0x274, 0xFFFF, 0x275, 0}));
	PT_CHECK(!script::rematchRows(rom::Bytes{}).has_value());
	// 570's table: refused short, with a kind past 5, or a second halfword past 1.
	{
		std::vector<std::uint8_t> table(script::kFootprintRows * script::kFootprintRowBytes);
		PT_CHECK(script::footprints(table).has_value());
		PT_CHECK(!script::footprints(rom::Bytes(table).first(table.size() - 1)).has_value());
		table[script::kFootprintRowBytes * 7] = 6;
		PT_CHECK(!script::footprints(table).has_value());
		table[script::kFootprintRowBytes * 7] = 0;
		table[script::kFootprintRowBytes * 7 + 2] = 2;
		PT_CHECK(!script::footprints(table).has_value());
	}
}

// 611's form in play (script-commands/600-699.md, Command 611): every Deoxys takes the form and its stats.
void deoxysFormed(const rom::Image &image, apps::PlayOptions options) {
	auto data = sim::battle::readData(image);
	auto deoxys = data ? sim::battle::fixedPokemon(script::kDeoxys, 5, 0xD9E2A6AC, 0x0A818BD9, *data)
					   : std::unexpected(data.error());
	PT_CHECK(deoxys.has_value());
	if (!deoxys) {
		return;
	}
	options.party = {*deoxys, *deoxys};
	options.scripts = {};
	options.scripts.deoxysForm = 3;
	auto g = apps::Game::create(image, options);
	PT_CHECK(g.has_value());
	if (!g) {
		return;
	}
	PT_CHECK((*g)->step({}).has_value());
	const auto &party = (*g)->wild().party;
	PT_CHECK(!(*g)->scripts().deoxysForm && party[0].form == 3 && party[1].form == 3);
	PT_CHECK(party[0].speed > deoxys->speed && party[0].attack < deoxys->attack);  // the speed form's
}

// 793's battle in play (script-commands/700-799.md, Command 793): a wild battle asked for with the Origin form
// begins with Giratina in that form, its ability Levitate (26) and its Origin types.
void giratinaOriginBattle(const rom::Image &image, apps::PlayOptions options) {
	constexpr std::uint16_t kGiratina = 487;
	constexpr std::uint8_t kLevel = 47, kLevitate = 26, kGhost = 7, kDragon = 16;
	sim::battle::Battler lead;
	lead.species = 387;
	lead.level = 50;
	lead.hp = lead.maxHp = 120;
	lead.moves = {33, 0, 0, 0};
	options.party = {lead};
	options.scripts = {};
	options.scripts.battle = script::BattleRequest{.wildSpecies = kGiratina, .wildLevel = kLevel,
	                                               .wildForm = script::kOriginForm};
	auto g = apps::Game::create(image, options);
	PT_CHECK(g.has_value());
	if (!g) {
		return;
	}
	PT_CHECK((*g)->step({}).has_value());
	PT_CHECK((*g)->battle().has_value());
	if (!(*g)->battle()) {
		return;
	}
	const sim::battle::Battler &foe = (*g)->battle()->battlers[1];
	PT_CHECK(foe.species == kGiratina && foe.level == kLevel && foe.form == script::kOriginForm &&
	         foe.ability == kLevitate && foe.types[0] == kGhost && foe.types[1] == kDragon);
}

// Zone 373's weather follows the calendar by the date play begins on, and by play's own clock once its frames pass
// midnight (tools/harness/weather_calendar.py: 2 on 13 March, 1 on 15 April).
void calendarWeather(const rom::Image &image, apps::PlayOptions options) {
	constexpr std::uint16_t kDatedZone = 373;
	options.zone = kDatedZone;
	options.at.reset();
	options.scripts = {};
	for (const auto &[month, day, word] : {std::tuple{3, 13, 2}, {4, 15, 1}}) {
		options.date = {26, static_cast<std::uint8_t>(month), static_cast<std::uint8_t>(day)};
		options.hour = 23;
		options.minute = options.second = 59;
		auto g = apps::Game::create(image, options);
		PT_CHECK(g && (*g)->state().weather == word && (*g)->state().cameraZone == kDatedZone);
		if (!g) {
			continue;
		}
		const std::uint16_t today = (*g)->state().calendarDay;
		constexpr int kPastMidnight = 120;  // frames, two seconds
		for (int f = 0; f < kPastMidnight; ++f) {
			(*g)->countFrame();
		}
		PT_CHECK((*g)->state().calendarDay == today + 1 && (*g)->state().weather == word);
	}
}

// A zone's level scripts (field-movement.md, Level scripts): the Valley Windworks' entry script places Drifloon on a
// Friday only, before its people are placed; Sandgem's row (variable 0x4071 at 1) starts script 3 on the first idle
// frame, and with the variable 0 nothing starts; the Sunyshore Gym's sets its walkways up.
void levelScripts(const rom::Image &image, apps::PlayOptions options) {
	constexpr std::uint16_t kDrifloonPerson = 4, kWindworksVariable = 0x4089, kWindworksDone = 2;
	options.scripts = {};
	PT_CHECK(script::setVariable(options.scripts, kWindworksVariable, kWindworksDone).has_value());
	options.zone = 200;
	options.at = std::array<std::int32_t, 2>{241, 661};
	constexpr std::uint8_t kThursday = 1, kFriday = 2;  // of January 2026
	for (const auto &[day, shown] : {std::pair{kThursday, false}, std::pair{kFriday, true}}) {
		options.date = {26, 1, day};
		auto g = apps::Game::create(image, options);
		PT_CHECK(g.has_value());
		if (g) {
			const auto &people = (*g)->state().people;
			PT_CHECK(std::ranges::contains(people, kDrifloonPerson, &sim::Person::id) == shown);
		}
	}
	constexpr std::uint16_t kRowZone = 418, kRowVariable = 0x4071, kRowScript = 3;
	options.zone = kRowZone;
	options.at.reset();
	for (const std::uint16_t value : {std::uint16_t{0}, std::uint16_t{1}}) {
		options.scripts = {};
		PT_CHECK(script::setVariable(options.scripts, kRowVariable, value).has_value());
		auto g = apps::Game::create(image, options);
		PT_CHECK(g && (*g)->scripts().contexts.empty());
		if (!g) {
			continue;
		}
		PT_CHECK((*g)->step({}).has_value());
		const bool started = !(*g)->scripts().contexts.empty();
		PT_CHECK(started == (value == 1) && (!started || (*g)->scripts().number == kRowScript));
		PT_CHECK((*g)->scriptError().empty());
	}
	// The Sunyshore Gym's entry script (373) sets its walkways up (script-commands/300-399.md, Commands 373 and 374).
	constexpr std::uint16_t kGymZone = 154;
	options.zone = kGymZone;
	options.scripts = {};
	auto gym = apps::Game::create(image, options);
	PT_CHECK(gym && (*gym)->scripts().walkways.has_value() && (*gym)->scriptError().empty());
	std::printf("play_test: level scripts: Drifloon by the weekday, zone %u's row starting script %u\n", kRowZone,
				kRowScript);
}

// The opening's first battle, end to end: Route 201's briefcase (zone 342's person 12, script 13), the starter screen,
// the starter given by 150, the rival's battle by 293, and what its script does after a win or a loss
// (script-commands/200-299.md, Command 293; battle.md, Losing).
void opening(const rom::Image &image, apps::PlayOptions options) {
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{113, 854};
	options.facing = sim::Facing::Left;
	options.scripts = {};
	options.money = 3000;
	options.playerName = apps::PlayOptions::filledName();
	options.playerName[0] = 0x12C;
	options.rivalName = apps::PlayOptions::filledName();
	options.rivalName[0] = 0x131;
	PT_CHECK(script::setVariable(options.scripts, 0x4086, 1).has_value());
	struct Run {
		bool screen = false;
		std::uint16_t trainer = 0, foe = 0;
		int turns = 0;
		std::optional<sim::wild::Outcome> last;
		std::uint16_t zone = 0;
		std::uint32_t money = 0;
		std::vector<sim::battle::Battler> party;
		std::string error;
		bool ended = false;
	};
	// Picks starter `cursor`, uses move slot `slot` every turn, and presses A every eighth frame until the scripts end.
	const auto run = [&](std::uint8_t cursor, std::uint8_t slot, std::uint32_t seed = 0x2468ACE0u) {
		Run out;
		auto made = apps::Game::create(image, options);
		if (!made) {
			out.error = made.error().message;
			return out;
		}
		apps::Game &g = **made;
		g.pin({.field = 0x12345678u, .battleSeed = seed});
		for (int k = 0; k < 6000 && out.error.empty(); ++k) {
			if (g.scripts().starterScreen) {
				out.screen = true;
				if (auto r = g.chooseStarter(cursor); !r) {
					out.error = r.error().message;
				}
			} else if (g.battle()) {
				out.trainer = g.wild().trainer;
				out.foe = g.battle()->battlers[1].species;
				++out.turns;
				if (auto t = g.choose({.slot = slot}); !t) {
					out.error = t.error().message;
				}
			} else if (auto r = g.step({}, k % 8 == 0); !r || !g.scriptError().empty()) {
				out.error = r ? g.scriptError() : r.error().message;
			} else if (k > 0 && g.scripts().contexts.empty()) {
				out.ended = true;
				break;
			}
		}
		out.last = g.wild().last;
		out.zone = g.state().zone;
		out.money = g.wild().money;
		out.party = g.wild().party;
		return out;
	};
	const Run won = run(0, 0);
	std::printf("play_test: the opening won: %s trainer %u, foe %u, %d turns, zone %u, money %u%s%s\n",
	            won.screen ? "starter screen," : "no starter screen,", won.trainer, won.foe, won.turns, won.zone, won.money,
	            won.error.empty() ? "" : ", error: ", won.error.c_str());
	PT_CHECK(won.error.empty() && won.ended && won.screen && won.trainer == 851 && won.foe == 390);
	PT_CHECK(won.last == sim::wild::Outcome::Won && won.money == 3500 && won.zone == 414);
	PT_CHECK(won.party.size() == 1 && won.party[0].species == 387 && won.party[0].level == 6);
	const Run lost = run(1, 0);
	std::printf("play_test: the opening lost: trainer %u, %d turns, zone %u, money %u, hp %u%s%s\n", lost.trainer, lost.turns,
	            lost.zone, lost.money, lost.party.empty() ? 0u : lost.party[0].hp, lost.error.empty() ? "" : ", error: ",
	            lost.error.c_str());
	PT_CHECK(lost.error.empty() && lost.ended && lost.trainer == 852 && lost.last == sim::wild::Outcome::Lost);
	PT_CHECK(lost.money == 2960 && lost.zone == 414);
	// The third starter: the rival's Turtwig has Withdraw, which its AI scores (battle.md, Stat-stage moves).
	const Run third = run(2, 0);
	std::printf("play_test: the opening with the third starter: trainer %u, %d turns, outcome %d, zone %u, money %u%s%s\n",
	            third.trainer, third.turns, third.last ? static_cast<int>(*third.last) : -1, third.zone, third.money,
	            third.error.empty() ? "" : ", error: ", third.error.c_str());
	PT_CHECK(third.error.empty() && third.ended && third.trainer == 850 && third.last.has_value() && third.zone == 414);
}

// The field menu's Save starts common script 2005 (field-menus.md, Save); a second start while it runs is refused.
void saveScript(const rom::Image &image, apps::PlayOptions options) {
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	PT_CHECK(g.startScript(apps::kSaveScript).has_value() && !g.scripts().contexts.empty() &&
			 g.scripts().number == apps::kSaveScript);
	PT_CHECK(!g.startScript(apps::kSaveScript));
}

// The field menu's Save run through, as play runs it: A on every question, the file written at 301's request, then
// a second save (game-scripts.md, The SAVE script; field-menus.md, Save).
void saveThrough(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank) {
		return;
	}
	formats::Save s = *blank;
	s.zone = 342;
	s.x = 115;
	s.y = 854;
	s.name.fill(0xFFFF);
	auto file = formats::writeSave(blankChip(), s);
	auto save = file ? formats::readSave(*file) : std::unexpected(file.error());
	PT_CHECK(save.has_value());
	if (!save) {
		return;
	}
	apps::PlayOptions options = base;
	PT_CHECK(apps::startFromSave(*save, options).has_value());
	options.saveFile = *file;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	std::size_t half = save->halves[0];
	for (int round = 0; round < 2; ++round) {
		PT_CHECK(g.startScript(apps::kSaveScript, 0).has_value());
		bool window = false, asked = false;
		for (int frame = 0; frame < 3000 && !g.scripts().contexts.empty(); ++frame) {
			PT_CHECK(g.step({}, frame % 8 == 0).has_value());
			window = window || g.scripts().saveInfo;
			if (g.scripts().saveAsked) {
				asked = true;
				auto bytes = g.saveBytes();
				PT_CHECK(bytes.has_value());
				auto back = bytes ? formats::readSave(*bytes) : std::unexpected(rom::Error{"no bytes"});
				PT_CHECK(back && back->halves[0] != half);
				if (back) {
					half = back->halves[0];
				}
				g.saveFinished(bytes ? std::optional(std::move(*bytes)) : std::nullopt);
			}
		}
		PT_CHECK(window && asked && g.scripts().contexts.empty() && g.scriptError().empty() && g.scripts().reply == 1 &&
				 !g.scripts().saveInfo && !g.scripts().saveClock);
		if (!g.scriptError().empty()) {
			std::fprintf(stderr, "%s\n", g.scriptError().c_str());
		}
	}
}

namespace {

// Letter timing at each text speed (options.md, Text speed), against the harness's frames for the rival's mother
// (zone 412, (4, 6)) with both names 7 letters long. Frames are the harness's: its box shows 3 frames later than ours
// (the counting offset and the box's 2; O34), so ours are counted from the box, shown at the harness's frame 7.
// `keys` holds A over [from, to], pressed fresh at `from`.
struct Keys {
	std::uint32_t from = 0, to = 0;
};

constexpr std::uint32_t kHarnessBox = 7;

std::vector<std::uint32_t> letterFramesOf(const rom::Image &image, apps::PlayOptions options, std::uint8_t speed,
										  std::uint16_t page, Keys keys, std::uint32_t frames,
										  std::uint32_t tappedAt = 0) {
	options.zone = 412;
	options.at = std::array<std::int32_t, 2>{4, 7};
	options.facing = sim::Facing::Up;
	options.scripts = {};
	options.scripts.options = speed;
	options.playerName = apps::PlayOptions::filledName();
	options.rivalName = apps::PlayOptions::filledName();
	std::fill_n(options.playerName.begin(), 7, std::uint16_t{0x12B});
	std::fill_n(options.rivalName.begin(), 7, std::uint16_t{0x12B});
	std::vector<std::uint32_t> out;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return out;
	}
	apps::Game &g = **game;
	PT_CHECK(g.step({}, true, true).has_value());
	std::optional<std::uint32_t> shift;  // harness frame less ours
	for (std::uint32_t f = 2; f + shift.value_or(0) <= frames; ++f) {
		const std::uint32_t h = f + shift.value_or(0);
		const bool held = shift && h >= keys.from && h <= keys.to;
		const bool tapped = shift && h == tappedAt;
		PT_CHECK(g.step({}, tapped || (held && h == keys.from), tapped || held).has_value());
		if (g.box().shown && !shift) {
			shift = kHarnessBox - f;
		}
		const bool counted = g.box().shown && g.box().page == page;
		while (counted && out.size() < g.box().letters) {
			out.push_back(f + *shift);
		}
	}
	return out;
}

}  // namespace

void textSpeed(const rom::Image &image, const apps::PlayOptions &options) {
	const auto first = [](std::vector<std::uint32_t> v, std::size_t n) {
		v.resize(std::min(v.size(), n));
		return v;
	};
	using F = std::vector<std::uint32_t>;
	// The box shows at frame 7; letters from frame 8, the second L-1 frames later, then every L.
	PT_CHECK(first(letterFramesOf(image, options, 1, 0, {}, 40), 4) == (F{8, 11, 15, 19}));
	PT_CHECK(first(letterFramesOf(image, options, 0, 0, {}, 40), 3) == (F{8, 15, 23}));
	PT_CHECK(first(letterFramesOf(image, options, 2, 0, {}, 40), 4) == (F{8, 8, 9, 10}));
	// At mid the first page is out at frame 126, line breaks included.
	const F mid = letterFramesOf(image, options, 1, 0, {}, 200);
	PT_CHECK(!mid.empty() && mid.back() == 126);
	// A tap mid-page: a letter 3 frames later, then the normal wait. Held: a letter each frame while held.
	const F tap = letterFramesOf(image, options, 1, 0, {30, 30}, 60);
	PT_CHECK(std::ranges::count(tap, 33) == 1 && std::ranges::count(tap, 37) == 1 && std::ranges::count(tap, 34) == 0);
	const F hold = letterFramesOf(image, options, 1, 0, {30, 59}, 60);
	PT_CHECK(std::ranges::includes(hold, F{33, 34, 35, 36, 37, 38}));
	// The page turn's press at 150: the next page's first letter at 153, 152 at fast, and the speed-up armed.
	PT_CHECK(first(letterFramesOf(image, options, 1, 1, {150, 150}, 170), 3) == (F{153, 157, 161}));
	PT_CHECK(first(letterFramesOf(image, options, 1, 1, {150, 155}, 170), 5) == (F{153, 154, 155, 156, 160}));
	PT_CHECK(first(letterFramesOf(image, options, 2, 1, {150, 150}, 160), 2) == (F{152, 153}));
	// The keys are read once a pass of two frames: held to 151 is as held to 150, to 153 as to 152 (O101).
	for (const std::uint32_t last : {150u, 151u}) {
		PT_CHECK(first(letterFramesOf(image, options, 1, 1, {150, last}, 170), 3) == (F{153, 157, 161}));
	}
	for (const std::uint32_t last : {152u, 153u}) {
		PT_CHECK(first(letterFramesOf(image, options, 1, 1, {150, last}, 170), 3) == (F{153, 154, 158}));
	}
	PT_CHECK(first(letterFramesOf(image, options, 1, 1, {150, 157}, 170), 7) == (F{153, 154, 155, 156, 157, 158, 162}));
	PT_CHECK(first(letterFramesOf(image, options, 0, 1, {300, 300}, 320), 2) == (F{303, 311}));
	// After a page a key has sped, the first letter a frame sooner (O289).
	constexpr std::uint32_t kSpedAt = 30;
	PT_CHECK(first(letterFramesOf(image, options, 1, 1, {150, 150}, 170, kSpedAt), 3) == (F{152, 156, 160}));
	PT_CHECK(first(letterFramesOf(image, options, 1, 1, {150, 155}, 170, kSpedAt), 6) == (F{152, 153, 154, 155, 156, 160}));
	std::printf("play_test: text speed: letters at slow, mid and fast, a press's speed-up and a page turn\n");
}


// 257's stage in play (docs/design/contest.md): closing it plays the stage on the contest's party member and the
// table's computer entrants and writes each record's place; with none open it is refused. Stepping serves it at once.
void contestStage(const rom::Image &image, apps::PlayOptions options) {
	sim::battle::Battler lead;
	lead.species = 387;
	lead.level = 10;
	lead.hp = lead.maxHp = 30;
	lead.moves = {33, 45, 0, 0};
	options.party = {lead};
	options.zone = 117;
	options.scripts = {};
	options.scripts.fieldSeed = 0x1234;
	options.scripts.screen = script::Screen::ContestStage;
	script::ScriptState::Contest contest;
	contest.mode = 2;
	contest.entrants = {0, 2, 5};
	options.scripts.contest = contest;
	const auto placed = [](const apps::Game &g) {
		auto p = g.scripts().contest ? g.scripts().contest->places : std::nullopt;
		if (!p)
			return false;
		std::ranges::sort(*p);
		return *p == std::array<std::uint8_t, 4>{0, 1, 2, 3};
	};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (made) {
		apps::Game &g = **made;
		PT_CHECK(g.closeContestStage(apps::defaultContestPlay(g.wild(), g.scripts())).has_value());
		PT_CHECK(placed(g) && !g.scripts().screen && g.scripts().fieldSeed != 0x1234u);
		PT_CHECK(!g.closeContestStage({}).has_value());
	}
	auto stepped = apps::Game::create(image, options);
	PT_CHECK(stepped.has_value());
	if (stepped) {
		apps::Game &g = **stepped;
		PT_CHECK(g.step({}, false).has_value());
		PT_CHECK(placed(g) && !g.scripts().screen && g.scriptError().empty());
	}
	// Practice (design/contest.md, Practice): the stage plays its one round and gives the player's place, 0-3.
	for (const std::uint8_t mode : {std::uint8_t{3}, std::uint8_t{5}, std::uint8_t{7}}) {
		options.scripts.contest->mode = mode;
		auto practice = apps::Game::create(image, options);
		PT_CHECK(practice.has_value());
		if (practice) {
			apps::Game &g = **practice;
			PT_CHECK(g.step({}, false).has_value());
			const auto &p = g.scripts().contest->places;
			PT_CHECK(p && (*p)[0] <= 3 && !g.scripts().screen && g.scriptError().empty());
		}
	}
}

namespace {

struct LegendKeys {
	int every, from;  // A or, with `cancel`, B pressed every so many frames from a frame on
	bool cancel;
	std::vector<std::pair<int, std::uint16_t>> prints;  // the frames the game's later messages open on, and their entries
	int ends;
	std::optional<std::uint32_t> lcrng;  // the state the game leaves, where a run read it
};

}  // namespace

// 763's scene (script-commands/700-799.md, Command 763) with the keys of four runs of the game, one of them loaded into
// a new game over and over: its messages open, it ends and it leaves the LCRNG as in tools/harness/menu_legend_draws.py.
void legendPlayed(const rom::Image &image, apps::PlayOptions options) {
	constexpr std::uint32_t kSeed = 0x36EA518D;  // the LCRNG's state in every run as the scene starts
	constexpr int kLimit = 14000, kKeyHeld = 4, kSaveEvery = 611;
	const std::array<LegendKeys, 5> runs{{
		{30, 100, false, {{2252, 18}, {3222, 19}, {5625, 20}, {6273, 21}, {7423, 22}, {8497, 23}, {9611, 24}, {10096, 25}, {10762, 26}}, 11098, 0xAA56728A},
		{30, 100, true, {{2252, 18}, {3222, 19}, {5625, 20}, {6273, 21}, {7423, 22}, {8497, 23}, {9611, 24}, {10096, 25}, {10762, 26}}, 11098, 0xAA56728A},
		{47, 113, false, {{2304, 18}, {3406, 19}, {5875, 20}, {6601, 21}, {7823, 22}, {9033, 23}, {10161, 24}, {10698, 25}, {11406, 26}}, 11742, 0x2BDC6D69},
		{60, 100, false, {{2340, 18}, {3522, 19}, {6107, 20}, {6843, 21}, {8263, 22}, {9485, 23}, {10631, 24}, {11206, 25}, {11902, 26}}, 12238, 0xA41138DD},
		{11, 101, false, {{2076, 18}, {2690, 19}, {4807, 20}, {5259, 21}, {5977, 22}, {6719, 23}, {7775, 24}, {8190, 25}, {8738, 26}}, 9074, {}},
	}};
	options.zone = 220;
	options.at.reset();
	options.fieldSeed = kSeed;
	std::fill_n(options.playerName.begin(), 7, std::uint16_t{0x12B});  // the runs' name has 7 letters
	options.scripts = {};
	options.scripts.screen = script::Screen::Legend;
	for (const LegendKeys &keys : runs) {
		auto made = apps::Game::create(image, options);
		PT_CHECK(made.has_value());
		if (!made) {
			return;
		}
		std::vector<std::pair<int, std::uint16_t>> prints;
		std::optional<std::uint16_t> entry;
		int ends = 0;
		for (int f = 0; f < kLimit && ends == 0; ++f) {
			if (keys.cancel && f % kSaveEvery == 0) {
				auto again = apps::Game::create(image, options);
				PT_CHECK(again && (*again)->load((*made)->save()).has_value());
				if (!again) {
					return;
				}
				made = std::move(again);
			}
			apps::Game &g = **made;
			const int since = f - keys.from, phase = since % keys.every;
			const bool held = since >= 0 && phase < kKeyHeld;
			sim::FieldInput input;
			input.run = held && keys.cancel;
			PT_CHECK(g.step(input, held && phase == 0 && !keys.cancel, held && !keys.cancel).has_value());
			const auto &shown = g.scripts().message;
			const auto now = shown ? std::optional(shown->index) : std::nullopt;
			if (now && now != entry && *now >= keys.prints.front().second) {
				prints.emplace_back(f, *now);
			}
			entry = now;
			ends = g.scripts().screen ? 0 : f;
		}
		PT_CHECK(prints == keys.prints);
		PT_CHECK(ends == keys.ends);
		PT_CHECK(!keys.lcrng || (*made)->wild().field.state == *keys.lcrng);
	}
}

// The Wi-Fi club desk with no link (game-scripts.md, The link desks with no link): script 9202 started below
// the clerk in zone 474, with a save to write, its first choice and YES with A, saves, fades out, closes the map and reaches 163, which goes straight on to
// the 161 and the fade in; the script ends with the picture shown.
void wifiDesk(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kDeskScript = 9202, kCenter = 474;
	constexpr int kFrames = 4000, kPressEvery = 10;
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank) {
		return;
	}
	formats::Save start = *blank;
	start.zone = kCenter;
	start.name.fill(0xFFFF);
	auto file = formats::writeSave(blankChip(), start);
	auto save = file ? formats::readSave(*file) : std::unexpected(file.error());
	PT_CHECK(save.has_value());
	if (!save) {
		return;
	}
	apps::PlayOptions options = base;
	options.startSave = *save;  // what the save writes into; the game is not loaded from it
	options.saveFile = *file;
	options.zone = kCenter;
	options.at = std::array<std::int32_t, 2>{8, 6};  // below the desk's clerk at (8, 4), over the counter
	options.facing = sim::Facing::Up;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	apps::Game &g = **game;
	PT_CHECK(g.startScript(kDeskScript).has_value());
	bool saved = false;
	for (int k = 0; k < kFrames && !g.scripts().contexts.empty(); ++k) {
		if (g.scripts().saveAsked) {
			saved = true;
			auto bytes = g.saveBytes();
			PT_CHECK(bytes.has_value());
			g.saveFinished(bytes ? std::optional(std::move(*bytes)) : std::nullopt);
		}
		auto stepped = g.step({}, k % kPressEvery == 0);
		PT_CHECK(stepped.has_value());
		if (!stepped)
			return;
	}
	const script::ScriptState &s = g.scripts();
	const bool shown = !s.screensBlank && (!s.fade || s.fade->in);
	std::printf("play_test: the Wi-Fi desk: saved %d, ended %d, error '%s', shown %d\n", saved, s.contexts.empty(),
				g.scriptError().c_str(), shown);
	if (!s.contexts.empty()) {
		std::printf("play_test: the Wi-Fi desk waits at %#x, until %d\n", s.contexts.back().position,
					static_cast<int>(s.contexts.back().until));
	}
	PT_CHECK(saved && s.contexts.empty() && g.scriptError().empty() && shown);
}

// Canalave's ship (script-commands/500-599.md, Command 573): the sailor (zone 33, person 16 at (45, 750)) takes the
// player from beside the ship to Iron Island, zone 288 at (100, 502) facing right; Iron Island's sailor (person 0 at
// (99, 502)) takes the player back to (44, 750) facing left. The sailors' scripts wait for each trip.
void canalaveShip(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kCanalave = 33, kIronIsland = 288;
	constexpr int kPressEvery = 12, kTalkFrames = 3000;
	apps::PlayOptions options = base;
	options.zone = kCanalave;
	options.at = std::array<std::int32_t, 2>{44, 750};
	options.facing = sim::Facing::Right;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		std::fprintf(stderr, "%s\n", made.error().message.c_str());
		return;
	}
	apps::Game &g = **made;
	// A every few frames until the zone is `zone` and no script runs.
	const auto talkUntil = [&](std::uint16_t zone) {
		for (int k = 0; k < kTalkFrames && !(g.state().zone == zone && g.scripts().contexts.empty()); ++k) {
			auto stepped = g.step({}, k % kPressEvery == 0);
			PT_CHECK(stepped.has_value());
			if (!stepped) {
				std::fprintf(stderr, "%s\n", stepped.error().message.c_str());
				return;
			}
		}
	};
	talkUntil(kIronIsland);
	PT_CHECK(g.state().zone == kIronIsland && g.state().x == 100 && g.state().z == 502);
	PT_CHECK(g.state().facing == sim::Facing::Right);
	for (int k = 0; k < 8 && g.state().facing != sim::Facing::Left; ++k) {
		PT_CHECK(g.step({.dx = -1}).has_value());
	}
	for (int k = 0; k < 8; ++k) {
		PT_CHECK(g.step({}).has_value());
	}
	PT_CHECK(g.state().x == 100 && g.state().facing == sim::Facing::Left);
	talkUntil(kCanalave);
	PT_CHECK(g.state().zone == kCanalave && g.state().x == 44 && g.state().z == 750);
	PT_CHECK(g.state().facing == sim::Facing::Left);
}

}  // namespace pt::play_test
