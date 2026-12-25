// The evolution scene (docs/design/evolution.md): its course on lines built here, and with PT_ROM a member that
// evolves after a battle in play, by the scene, stopped by B, and saved; and by a stone and a Rare Candy from
// the bag.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include "apps/evolution_play.h"
#include "apps/evolution_screen.h"
#include "apps/field_menu.h"
#include "play.h"
#include "rom_fixture.h"
#include "sim/bag.h"

using namespace pt;
using apps::EvolutionAsk;
using apps::EvolutionLine;
using apps::EvolutionScreen;
using input::Action;
using Kind = apps::EvolutionAsk::Kind;

namespace {

constexpr std::uint32_t kLongest = 3000;  // frames: more than any line or change takes

input::Actions press(Action a) { return input::Actions{}.set(static_cast<std::size_t>(a)); }

apps::EvolutionSetup setup() {
	apps::EvolutionSetup s;
	const formats::Token letter{formats::Token::Kind::Character, 0x12C, {}};
	for (formats::Message &m : s.lines) {
		m.tokens = {letter, letter, letter};
	}
	s.lines[1].tokens.push_back({formats::Token::Kind::Layout, formats::text::pageWait, {}});  // the first waits for a press
	s.name = {1};
	s.newSpecies = {2};
	return s;
}

// Steps with nothing pressed until `until` holds, A on a line that waits.
template <typename Until>
bool runs(EvolutionScreen &s, Until until) {
	for (std::uint32_t f = 0; f < kLongest; ++f) {
		s.step(f % 2 == 0 ? press(Action::Confirm) : input::Actions{}, {});
		if (until()) {
			return true;
		}
	}
	return false;
}

bool asks(EvolutionScreen &s, Kind kind) {
	return runs(s, [&] { return s.ask() && s.ask()->kind == kind; });
}

void shots() {
	using apps::evolutionShotAt;
	const apps::EvolutionShot first = evolutionShotAt(0);
	PT_CHECK(first == apps::EvolutionShot{});
	bool newAlone = false;
	for (std::uint32_t f = 0; f < kLongest; ++f) {
		const apps::EvolutionShot s = evolutionShotAt(f);
		PT_CHECK(s.oldSize + s.newSize == apps::kFullSize && s.white <= 16 && s.backWhite <= 16 && s.bars <= 40);
		newAlone = newAlone || s.newSize == apps::kFullSize;
	}
	PT_CHECK(newAlone && evolutionShotAt(kLongest) == (apps::EvolutionShot{.oldSize = 0, .newSize = apps::kFullSize}));
	PT_CHECK(evolutionShotAt(189).bars == 40);
	// B as the harness pressed it, 58 frames after the scene's start (evolution.md, B).
	for (const std::uint32_t f : {248u, 250u, 280u, 400u, 600u, 640u}) {
		PT_CHECK(apps::evolutionStops(f - 58));
	}
	for (const std::uint32_t f : {120u, 240u, 246u, 650u, 850u}) {
		PT_CHECK(!apps::evolutionStops(f - 58));
	}
}

void changeAndMoves() {
	EvolutionScreen s(setup());
	PT_CHECK(s.music() && s.line() == EvolutionLine::What);
	std::vector<std::uint16_t> heard;
	int cries = 0;
	PT_CHECK(runs(s, [&] {
		heard.insert(heard.end(), s.sounds().begin(), s.sounds().end());
		cries += s.oldCries() + s.newCries();
		return s.ask().has_value();
	}));
	PT_CHECK(s.ask()->kind == Kind::Change && s.line() == EvolutionLine::Evolved && cries == 2);
	PT_CHECK((heard == std::vector<std::uint16_t>{1500, 1529, 1530, 1531, 1532}));
	PT_CHECK(s.shot().newSize == apps::kFullSize);

	PT_CHECK(asks(s, Kind::Move));
	s.offered(apps::EvolutionMove{.name = {5}, .learnt = true, .known = {}});
	PT_CHECK(s.line() == EvolutionLine::Learnt && asks(s, Kind::Move));

	// Four moves: refused, then thought better of, then the third given up; an HM's move is kept.
	apps::EvolutionMove full{.name = {6}, .learnt = false, .known = {{{7}, {8}, {9}, {10}}}, .hidden = {false, true, false, false}};
	s.offered(full);
	PT_CHECK(s.line() == EvolutionLine::WantsMove && runs(s, [&] { return s.answer().has_value(); }));
	PT_CHECK(s.line() == EvolutionLine::DeleteAsk);
	s.step(press(Action::Cancel), {});
	PT_CHECK(s.line() == EvolutionLine::GiveUpAsk && runs(s, [&] { return s.answer().has_value(); }));
	s.step(press(Action::Down), {});
	PT_CHECK(s.answer() == 1);
	s.step(press(Action::Confirm), {});
	PT_CHECK(s.line() == EvolutionLine::WantsMove && runs(s, [&] { return s.answer().has_value(); }));
	s.step(press(Action::Confirm), {});
	PT_CHECK(s.line() == EvolutionLine::Which && runs(s, [&] { return s.row().has_value(); }));
	s.step(press(Action::Up), {});
	PT_CHECK(s.row() == 0);
	s.step(press(Action::Down), {});
	s.step(press(Action::Confirm), {});
	PT_CHECK(s.row() == 1);  // the HM's move
	s.step(press(Action::Down), {});
	s.step(press(Action::Confirm), {});
	PT_CHECK(!s.row() && s.line() == EvolutionLine::Poof && asks(s, Kind::Answer));
	PT_CHECK(s.ask()->slot == 2 && s.line() == EvolutionLine::LearntAfter && asks(s, Kind::Move));

	// The new move picked in the list, and YES: it is not learnt.
	s.offered(full);
	PT_CHECK(runs(s, [&] { return s.answer().has_value(); }));
	s.step(press(Action::Confirm), {});
	PT_CHECK(runs(s, [&] { return s.row().has_value(); }));
	for (std::size_t k = 0; k < apps::kEvolutionRows; ++k) {
		s.step(press(Action::Down), {});
	}
	PT_CHECK(s.row() == apps::kEvolutionMoves);
	s.step(press(Action::Confirm), {});
	PT_CHECK(s.line() == EvolutionLine::GiveUpAsk && asks(s, Kind::Answer) && !s.ask()->slot);
	PT_CHECK(s.line() == EvolutionLine::NotLearnt && asks(s, Kind::Move));
	s.offered(std::nullopt);
	PT_CHECK(asks(s, Kind::End) && s.shot().black == 16);
}

void stops() {
	EvolutionScreen s(setup());
	PT_CHECK(runs(s, [&] { return std::ranges::contains(s.sounds(), 1530); }));
	for (int f = 0; f < 10; ++f) {
		s.step({}, {});
	}
	s.step(press(Action::Cancel), {});
	PT_CHECK(!s.music() && runs(s, [&] { return s.line() == EvolutionLine::Stopped; }));
	PT_CHECK(s.shot().oldSize == apps::kFullSize && s.shot().bars == 0 && asks(s, Kind::Stop));
	// One that an item brings goes on.
	apps::EvolutionSetup byItem = setup();
	byItem.stoppable = false;
	EvolutionScreen kept(byItem);
	bool stopped = false;
	for (std::uint32_t f = 0; f < kLongest && !kept.ask(); ++f) {
		kept.step(f % 2 == 0 ? press(kept.line() == EvolutionLine::Evolving ? Action::Cancel : Action::Confirm) : input::Actions{}, {});
		stopped = stopped || kept.line() == EvolutionLine::Stopped;
	}
	PT_CHECK(!stopped && kept.ask() == EvolutionAsk{.kind = Kind::Change});
	// A state loaded after the change goes on with the moves.
	apps::EvolutionSetup changed = setup();
	changed.changed = true;
	EvolutionScreen later(changed);
	later.step({}, {});
	PT_CHECK(later.ask() == EvolutionAsk{.kind = Kind::Move} && later.shot().newSize == apps::kFullSize);
}

// The game that a save with one Pokémon of `species`, a point of experience short of `level`, starts, once it has won
// a battle in the grass; none if anything failed.
std::unique_ptr<apps::Game> won(const rom::Image &image, std::uint16_t species, std::uint8_t level, std::uint16_t balls,
								bool scene = true) {
	const auto world = sim::wild::readWorld(image);
	PT_CHECK(world.has_value());
	if (!world) {
		return nullptr;
	}
	const sim::battle::Data &data = world->battle;
	sim::battle::Battler b;
	b.species = species;
	b.level = static_cast<std::uint8_t>(level - 1);
	sim::battle::setStats(b, data.species[species]);
	formats::PartyMember m;
	m.personality = 0x100;
	const auto put = [&](std::size_t section, std::size_t at, std::uint32_t v, std::size_t bytes) {
		for (std::size_t i = 0; i < bytes; ++i) {
			m.section(section)[at + i] = static_cast<std::uint8_t>(v >> 8 * i);
		}
	};
	put(0, 0x00, species, 2);
	put(0, 0x04, 0x12345678, 4);
	put(0, 0x08, data.growth[data.species[species].growthRate][level] - 1, 4);
	put(0, 0x0E, 0x3F, 1);  // markings
	put(0, 0x1C, 1, 1);     // a ribbon
	put(1, 0x00, 33, 2);
	put(1, 0x08, 35, 1);
	put(2, 0x00, 0xFFFF, 2);
	put(3, 0x1B, 3, 1);  // its ball
	const std::array<std::uint16_t, 7> values{b.maxHp, b.maxHp, b.attack, b.defence, b.speed, b.spAttack, b.spDefence};
	m.battle[4] = b.level;
	for (std::size_t i = 0; i < values.size(); ++i) {
		m.battle[6 + 2 * i] = static_cast<std::uint8_t>(values[i]);
		m.battle[7 + 2 * i] = static_cast<std::uint8_t>(values[i] >> 8);
	}
	formats::Save save;
	save.zone = 342;
	save.x = 115;
	save.y = 854;
	save.facing = 3;
	save.name.fill(0xFFFF);
	save.name[0] = 0x12C;
	save.party = {m};
	auto file = formats::writeSave(play_test::blankChip(), save);
	auto start = file ? formats::readSave(*file) : std::unexpected(file.error());
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	PT_CHECK(start && apps::startFromSave(*start, options));
	if (!start) {
		return nullptr;
	}
	if (balls > 0) {
		options.bag[world->itemPockets[sim::battle::kPokeBall]] = {{sim::battle::kPokeBall, balls}};
	}
	options.saveFile = *file;
	options.evolutionScene = scene;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		std::printf("%s\n", made.error().message.c_str());
		return nullptr;
	}
	apps::Game &g = **made;
	g.pin({.battleSeed = 0x310CFF19u, .steps = 5});
	for (int f = 0; f < 60 && !g.battle(); ++f) {
		g.pin({.field = 0x23C4E90Au});  // on each frame: the zone's people draw too as they walk
		PT_CHECK(g.step({.dx = 1}));
	}
	PT_CHECK(g.battle().has_value());
	for (int turn = 0; turn < 20 && g.battle(); ++turn) {
		PT_CHECK(g.choose({.kind = sim::wild::Choice::Kind::Move, .slot = 0}));
	}
	PT_CHECK(!g.battle() && g.wild().evolving.has_value() == scene);
	return std::move(*made);
}

// Plays the scene to its end, A on every other frame, or B once it can stop the change.
void playScene(apps::EvolutionPlay &play, apps::Game &g, bool stop) {
	std::uint32_t f = 0;
	for (; f < 2 * kLongest; ++f) {
		const bool changing = play.screen() && play.screen()->line() == EvolutionLine::Evolving;
		const input::Actions pressed = f % 2 != 0 ? input::Actions{} : press(stop && changing ? Action::Cancel : Action::Confirm);
		auto stepped = play.step(g, pressed, {});
		PT_CHECK(stepped.has_value());
		if (!stepped || !*stepped) {
			break;
		}
	}
	PT_CHECK(f < 2 * kLongest && !g.wild().evolving);
}

void inPlay(const rom::Image &image) {
	constexpr std::uint16_t kTurtwig = 387, kGrotle = 388, kNincada = 290, kNinjask = 291, kShedinja = 292;
	const fs::Tree tree(image);
	auto play = apps::EvolutionPlay::create(tree);
	PT_CHECK(play.has_value());
	if (!play) {
		std::printf("%s\n", play.error().message.c_str());
		return;
	}
	if (auto g = won(image, kTurtwig, 18, 0); g && g->wild().evolving) {
		// The field stands and nothing is saved while it evolves; the state holds it.
		const sim::FieldState field = g->state();
		PT_CHECK(g->step({.dx = 1}) && g->state() == field && !g->saveBytes());
		const auto bytes = g->save();
		PT_CHECK(g->load(bytes) && g->save() == bytes);
		playScene(*play, *g, true);
		PT_CHECK(g->wild().party[0].species == kTurtwig && g->saveBytes());
		PT_CHECK(g->load(bytes));
		playScene(*play, *g, false);
		PT_CHECK(g->wild().party[0].species == kGrotle && g->step({.dx = 1}));
		auto written = g->saveBytes();
		auto back = written ? formats::readSave(*written) : std::unexpected(written.error());
		PT_CHECK(back && back->party.size() == 1);
		if (back && back->party.size() == 1) {
			const formats::PartyMember &m = back->party[0];
			PT_CHECK(m.species() == kGrotle && m.level() == 18 && m.nickname()[0] != 0xFFFF && (m.section(1)[0x13] & 0x80) == 0);
			PT_CHECK(m.section(0)[0x0E] == 0x3F && m.section(0)[0x1C] == 1 && m.section(3)[0x1B] == 3);
		}
	}
	// With no scene it is made as the battle ends, and the field goes on.
	if (auto g = won(image, kNincada, 20, 2, false)) {
		PT_CHECK(g->wild().party.size() == 2 && g->wild().party[0].species == kNinjask);
		PT_CHECK(g->wild().party[0].moves[1] != 0 && g->saveBytes() && g->step({.dx = 1}));
	}
	if (auto g = won(image, kNincada, 20, 2); g && g->wild().evolving) {
		playScene(*play, *g, false);
		PT_CHECK(g->wild().party.size() == 2 && g->wild().party[0].species == kNinjask);
		auto written = g->saveBytes();
		auto back = written ? formats::readSave(*written) : std::unexpected(written.error());
		if (!written) {
			std::printf("%s\n", written.error().message.c_str());
		}
		PT_CHECK(back && back->party.size() == 2);
		if (back && back->party.size() == 2) {
			const formats::PartyMember &copy = back->party[1];
			PT_CHECK(copy.species() == kShedinja && copy.maxHp() == 1 && (copy.section(1)[0x18] & 6) == 4);
			PT_CHECK(copy.section(0)[0x0E] == 0 && copy.section(0)[0x1C] == 0 && copy.section(3)[0x1B] == 4);
			PT_CHECK(back->party[0].section(0)[0x1C] == 1 && copy.nickname() != back->party[0].nickname());
		}
	}
}

// A stone in play (evolution.md, By an item): UNABLE! for Turtwig, which it does nothing to, ABLE! for Eevee: A there
// takes one from the bag at once, and Eevee evolves, by the scene if there is one, with the bag open after it. B does
// not stop the scene.
void stoneInPlay(const rom::Image &image, bool scene) {
	constexpr std::uint16_t kWaterStone = 84, kTurtwig = 387, kEevee = 133, kVaporeon = 134, kTackle = 33, kStack = 3;
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.evolutionScene = scene;
	options.bag[static_cast<std::size_t>(formats::Pocket::items)] = {{kWaterStone, kStack}};
	const auto member = [](std::uint16_t species) {
		return sim::battle::Battler{.species = species, .level = 5, .hp = 20, .maxHp = 20, .moves = {kTackle}, .pp = {35}};
	};
	options.party = {member(kTurtwig), member(kEevee)};
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	auto play = apps::EvolutionPlay::create(tree);
	PT_CHECK(game && menus && play);
	if (!game || !menus || !play) {
		return;
	}
	apps::Game &g = **game;
	std::vector<std::string> errors;
	const auto step = [&](Action a) { return apps::stepMenusInPlay(*menus, g, press(a), {}, errors); };
	const auto count = [&] { return sim::bag::count(g.wild().bag, g.itemPockets(), kWaterStone).value_or(0); };
	constexpr int kAnswered = 200;  // frames for the refusal's letters
	PT_CHECK(!g.evolvesWith(0, kWaterStone) && g.evolvesWith(1, kWaterStone) && !g.useEvolutionItem(0, kWaterStone));
	PT_CHECK(step(Action::Menu) && step(Action::Down) && step(Action::Confirm) && menus->pockets());
	(void)step(Action::Confirm);
	(void)step(Action::Confirm);
	PT_CHECK(menus->medicine() && step(Action::Confirm));
	PT_CHECK(menus->medicine() && menus->medicine()->stage == apps::MedicineStage::NoEffect && count() == kStack);
	for (int k = 0; k < kAnswered; ++k) {
		(void)apps::stepMenusInPlay(*menus, g, {}, {}, errors);
	}
	(void)step(Action::Confirm);
	PT_CHECK(!menus->medicine() && menus->pockets() && !g.wild().evolving);
	(void)step(Action::Confirm);
	(void)step(Action::Confirm);
	(void)step(Action::Down);
	(void)step(Action::Confirm);
	PT_CHECK(count() == kStack - 1 && !menus->medicine() && menus->pockets() && g.wild().evolving.has_value() == scene);
	if (scene) {
		PT_CHECK(!g.useEvolutionItem(1, kWaterStone) && count() == kStack - 1);
		playScene(*play, g, true);
	}
	PT_CHECK(g.wild().party[0].species == kTurtwig && g.wild().party[1].species == kVaporeon && menus->pockets());
	PT_CHECK(errors.empty());
}

// A Rare Candy in play (field-menus.md, A level): nothing at level 100; a fainted Turtwig stands up at 17 with the HP its
// maximum gained, and is asked about the level's move, which takes the first place; the next one makes it evolve, which B
// stops, and the candy stays used.
void candyInPlay(const rom::Image &image) {
	constexpr std::uint16_t kRareCandy = 50, kTurtwig = 387, kCurse = 174, kStack = 3;
	constexpr std::uint8_t kCursePp = 10;
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.evolutionScene = true;
	options.bag[static_cast<std::size_t>(formats::Pocket::medicine)] = {{kRareCandy, kStack}};
	const auto turtwig = [](std::uint8_t level, std::uint16_t hp) {
		return sim::battle::Battler{.species = kTurtwig, .level = level, .hp = hp, .maxHp = 42,
									.moves = {33, 110, 71, 45}, .pp = {35, 40, 25, 40}, .friendship = 70};
	};
	options.party = {turtwig(16, 0), turtwig(100, 42)};
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	auto play = apps::EvolutionPlay::create(tree);
	PT_CHECK(game && menus && play);
	if (!game || !menus || !play) {
		return;
	}
	apps::Game &g = **game;
	std::vector<std::string> errors;
	const auto step = [&](Action a) { return apps::stepMenusInPlay(*menus, g, press(a), {}, errors); };
	const auto count = [&] { return sim::bag::count(g.wild().bag, g.itemPockets(), kRareCandy).value_or(0); };
	const auto use = [&] {
		(void)step(Action::Confirm);
		(void)step(Action::Confirm);
		return menus->medicine().has_value();
	};
	// A on every other frame until the bag is back; the stages passed through.
	const auto goThrough = [&] {
		std::vector<apps::MedicineStage> stages;
		for (std::uint32_t f = 0; f < kLongest && menus->medicine(); ++f) {
			const apps::MedicineStage stage = menus->medicine()->stage;
			if (stages.empty() || stages.back() != stage) {
				stages.push_back(stage);
			}
			(void)apps::stepMenusInPlay(*menus, g, f % 2 == 0 ? input::Actions{} : press(Action::Confirm), {}, errors);
		}
		return stages;
	};
	using Stage = apps::MedicineStage;
	PT_CHECK(step(Action::Menu) && step(Action::Down) && step(Action::Confirm) && step(Action::Right) && menus->pockets());
	PT_CHECK(use() && step(Action::Down) && step(Action::Confirm));
	PT_CHECK(goThrough() == std::vector{Stage::NoEffect} && count() == kStack && g.wild().party[1].level == 100);
	PT_CHECK(use() && step(Action::Confirm));
	PT_CHECK(count() == kStack - 1 && g.wild().party[0].level == 17 && g.wild().party[0].friendship == 75);
	const std::uint16_t maxHp = g.wild().party[0].maxHp;
	PT_CHECK(goThrough() == (std::vector{Stage::Elevated, Stage::Gains, Stage::Totals, Stage::Asking}));
	const sim::battle::Battler &b = g.wild().party[0];
	PT_CHECK(b.moves == (std::array<std::uint16_t, 4>{kCurse, 110, 71, 45}) && b.pp[0] == kCursePp && b.hp == maxHp - 42);
	PT_CHECK(!menus->teach() && menus->pockets() && !g.wild().evolving && errors.empty());
	PT_CHECK(use() && step(Action::Confirm));
	PT_CHECK(goThrough() == (std::vector{Stage::Elevated, Stage::Gains, Stage::Totals}) && menus->pockets());
	PT_CHECK(b.level == 18 && count() == kStack - 2 && g.wild().evolving && sim::evolution::stoppable(*g.wild().evolving));
	playScene(*play, g, true);
	PT_CHECK(b.species == kTurtwig && b.level == 18 && count() == kStack - 2 && errors.empty());
	for (const std::string &e : errors) {
		std::printf("%s\n", e.c_str());
	}
}

}  // namespace

int main() {
	shots();
	changeAndMoves();
	stops();
	if (const char *path = std::getenv("PT_ROM")) {
		const auto image = rom::Image::load(path);
		PT_CHECK(image);
		if (image) {
			inPlay(*image);
			stoneInPlay(*image, true);
			stoneInPlay(*image, false);
			candyInPlay(*image);
		}
	} else {
		std::printf("evolution_play_test: PT_ROM not set, the player's ROM not read\n");
	}
	return test::finish("evolution_play_test");
}
