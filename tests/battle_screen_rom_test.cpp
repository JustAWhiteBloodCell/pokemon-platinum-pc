// The battle screen with the player's ROM: its banks, and battles played in the game from the field.
#include <cstdio>
#include <algorithm>
#include <ranges>
#include <cstdlib>
#include <string>

#include "apps/menu_draw.h"
#include "battle_screen.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace pt::battle_screen_test {

using apps::Beat;
using input::Action;

namespace {

// The scene BattlePlay draws, on a software device: the menu's picture fills the DS's screen pixel for pixel.
bool drawnAsPicture(apps::BattlePlay &play, const render::Device &device) {
	auto renderer = render::Renderer::create(device, render::Settings::accurate());
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return false;
	}
	auto scene = play.scene(*renderer);
	auto drawn = scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
	const bool right = drawn && drawn->extent == render::kDsScreen;
	std::size_t differ = 0;
	for (std::size_t i = 0; right && i < drawn->rgba.size(); i += 4) {
		differ += std::equal(&drawn->rgba[i], &drawn->rgba[i + 3], &play.drawn().rgba[i]) ? 0u : 1u;
	}
	play.forget();
	return right && differ == 0;
}

// A frame with beats to come and no line yet, as a turn's first (battle-view.md, Messages): whether the box is drawn.
template <class Screen>
std::optional<bool> emptyBoxDrawn(apps::BattlePlay &play, const Screen &screen, const render::Device &device) {
	if (screen.beats.empty() || screen.line || screen.menu != apps::BattleMenu::None || screen.learn) {
		return std::nullopt;
	}
	if constexpr (requires { screen.opening; }) {
		if (screen.opening) {
			return std::nullopt;  // the box comes in with it
		}
	}
	constexpr std::size_t kPaper = 4 * (168 * 256 + 128);  // a pixel in the box's middle
	return drawnAsPicture(play, device) && play.drawn().rgba[kPaper] > 0;
}

// Walks right into the grass until its battle shows. The people nearby draw from the field's generator too, so it is
// pinned at every update.
void walkToBattle(apps::Game &g, const apps::BattlePlay &play) {
	for (int frames = 0; frames < 60 && !play.active(g); ++frames) {
		g.pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
		PT_CHECK(g.step({.dx = 1}));
	}
}

// The grass step of play_test's grassToBattle, with the same pins: the battle is played by pressing Confirm (Fight,
// then the first move) until the screen lets the field go on. The beats come in the game's order, and Game is left
// with the battle won.
// With `drain` the HP bars' drain; Fast's clock goes on a 60th of a second a frame. Returns Game's state at the end.
std::vector<std::uint8_t> playFromGrass(const rom::Image &image, const fs::Tree &tree, const render::Device &device,
										apps::HpDrain drain) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	const sim::battle::Battler lead{.species = 387, .level = 6, .attack = 14, .defence = 13, .speed = 9, .spAttack = 11,
									.spDefence = 13, .hp = 23, .maxHp = 23, .moves = {33, 110, 0, 0}, .pp = {35, 40, 0, 0}};
	options.party = {lead};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return {};
	}
	apps::Game &g = **made;
	walkToBattle(g, *play);
	play->setDrain(drain, 250'000'000);
	PT_CHECK(play->active(g) && play->step(g, {}) && play->screen());
	if (!play->screen()) {
		return {};
	}
	PT_CHECK(play->screen()->opening.has_value());
	std::vector<std::uint16_t> lines;
	int frames = 0, choices = 0;
	bool drawnOnce = false, drawnRight = false;
	for (; frames < 20000 && play->active(g); ++frames) {
		const auto &screen = *play->screen();
		if (screen.line && (lines.empty() || lines.back() != screen.line->entry)) {
			lines.push_back(screen.line->entry);
		}
		const bool asking = screen.menu != apps::BattleMenu::None;
		if (asking && !drawnOnce) {
			drawnOnce = true;
			drawnRight = drawnAsPicture(*play, device);
		}
		choices += asking && screen.menu == apps::BattleMenu::Moves ? 1 : 0;
		PT_CHECK(play->step(g, asking ? press({Action::Confirm}) : input::Actions{}, static_cast<std::uint64_t>(frames) * 1'000'000'000 / 60));
	}
	PT_CHECK(drawnRight);
	PT_CHECK(!play->active(g) && !play->screen() && g.wild().last == sim::wild::Outcome::Won);
	PT_CHECK(choices >= 1 && g.wild().party[0].pp[0] == 35 - choices);
	PT_CHECK(lines.size() >= 3 && lines[0] == 965 && lines[1] == 979);
	PT_CHECK(lines.back() == 1);  // the experience gained, last
	PT_CHECK(std::ranges::count(lines, std::uint16_t{30}) + std::ranges::count(lines, std::uint16_t{31}) +
				 std::ranges::count(lines, std::uint16_t{32}) == 1);
	std::printf("battle_screen_test: a battle from the grass in %d frames, %d turns, HP drain %s\n", frames, choices,
				drain == apps::HpDrain::Fast ? "fast" : "game");
	return g.save();
}

// The keys that answer a new move's question: the list's slot, or none for no and then to give up.
input::Actions answering(const apps::MoveQuestion &q, std::optional<std::uint8_t> slot) {
	if (q.row && slot) {
		return *q.row < *slot ? press({Action::Down}) : press({Action::Confirm});
	}
	if (q.answer) {
		return press({slot || q.line == apps::LearnLine::GiveUpAsk ? Action::Confirm : Action::Cancel});
	}
	return {};
}

// The same grass with a Turtwig one point below level 9, which brings Absorb, and four moves: the question comes after
// the level's line. Its answers are played by `slot`: the slot in the list, or none for no and then to give up.
void fifthMove(const rom::Image &image, const fs::Tree &tree, const render::Device &device, std::optional<std::uint8_t> slot) {
	constexpr std::uint16_t kTurtwig = 387, kAbsorb = 71;
	constexpr std::uint8_t kBefore = 8, kAbsorbPp = 25;
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	options.evolutionScene = true;
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(play.has_value());
	if (!play) {
		return;
	}
	const sim::battle::Data &data = play->data();
	const std::uint32_t next = data.growth[data.species[kTurtwig].growthRate][kBefore + 1];
	options.party = {{.species = kTurtwig, .level = kBefore, .attack = 40, .defence = 30, .speed = 30, .spAttack = 20,
					  .spDefence = 30, .hp = 60, .maxHp = 60, .moves = {33, 110, 45, 98}, .pp = {35, 40, 40, 30},
					  .experience = next - 1}};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	walkToBattle(g, *play);
	play->setDrain(apps::HpDrain::Game, 0);  // the fast one goes by a clock the test does not move
	PT_CHECK(play->active(g));
	std::vector<apps::LearnLine> lines;
	bool drawnRight = false;
	for (int frames = 0; frames < 40000 && play->active(g); ++frames) {
		const auto &screen = play->screen();
		input::Actions keys;
		if (screen && screen->learn) {
			const apps::MoveQuestion &q = *screen->learn;
			if (lines.empty() || lines.back() != q.line) {
				lines.push_back(q.line);
			}
			PT_CHECK(g.moveWaiting() == kAbsorb || q.line == apps::LearnLine::Learnt || q.line == apps::LearnLine::NotLearnt);
			drawnRight = drawnRight || (q.row && drawnAsPicture(*play, device));
			keys = answering(q, slot);
		} else if (screen && screen->menu != apps::BattleMenu::None) {
			keys = press({Action::Confirm});
		}
		PT_CHECK(play->step(g, keys).has_value());
	}
	using enum apps::LearnLine;
	const sim::battle::Battler &after = g.wild().party[0];
	PT_CHECK(!play->active(g) && g.wild().last == sim::wild::Outcome::Won && after.level == kBefore + 1 && !g.moveWaiting());
	if (slot) {
		PT_CHECK(drawnRight && after.moves[*slot] == kAbsorb && after.pp[*slot] == kAbsorbPp);
		PT_CHECK((lines == std::vector{WantsMove, KnowsFour, DeleteAsk, Which, Poof, Forgot, And, Learnt}));
	} else {
		PT_CHECK((after.moves == std::array<std::uint16_t, 4>{33, 110, 45, 98}));
		PT_CHECK((lines == std::vector{WantsMove, KnowsFour, DeleteAsk, StopTrying, GiveUpAsk, NotLearnt}));
	}
}

// The same grass with a lead that cannot hurt the foe and has 1 HP: it faints, the members' menu comes up with no way
// back, the second member is sent in and wins.
void faintThenSwitch(const rom::Image &image, const fs::Tree &tree, const render::Device &device) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	const sim::battle::Battler lead{.species = 387, .level = 6, .attack = 14, .defence = 13, .speed = 9, .spAttack = 11,
									.spDefence = 13, .hp = 1, .maxHp = 23, .moves = {45, 0, 0, 0}, .pp = {40, 0, 0, 0}};
	const sim::battle::Battler second{.species = 390, .level = 30, .attack = 80, .defence = 60, .speed = 70, .spAttack = 60,
									  .spDefence = 60, .hp = 90, .maxHp = 90, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}};
	options.party = {lead, second};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	walkToBattle(g, *play);
	PT_CHECK(play->active(g));
	play->setDrain(apps::HpDrain::Game, 0);
	std::vector<std::uint16_t> lines;
	bool asked = false, drawnRight = false;
	for (int frames = 0; frames < 40000 && play->active(g); ++frames) {
		PT_CHECK(play->step(g, {}).has_value());
		if (!play->screen()) {
			break;
		}
		const auto &screen = *play->screen();
		if (screen.line && (lines.empty() || lines.back() != screen.line->entry)) {
			lines.push_back(screen.line->entry);
		}
		if (screen.menu == apps::BattleMenu::Members && !asked) {
			asked = true;
			drawnRight = drawnAsPicture(*play, device);
			PT_CHECK(screen.mustSwitch && sim::wild::waiting(g.wild()));
			PT_CHECK(play->step(g, press({Action::Cancel})).has_value() && play->screen()->menu == apps::BattleMenu::Members);
			PT_CHECK(play->step(g, press({Action::Right})).has_value());
			PT_CHECK(play->step(g, press({Action::Confirm})).has_value());
		} else if (screen.menu != apps::BattleMenu::None && screen.menu != apps::BattleMenu::Members) {
			PT_CHECK(play->step(g, press({Action::Confirm})).has_value());
		}
	}
	PT_CHECK(asked && drawnRight);
	PT_CHECK(!play->active(g) && g.wild().last == sim::wild::Outcome::Won && g.wild().fighting == 1);
	PT_CHECK(g.wild().party[0].hp == 0 && g.wild().party[1].hp > 0);
	PT_CHECK(std::ranges::count(lines, std::uint16_t{979}) == 2 && std::ranges::count(lines, std::uint16_t{985}) == 0);
	std::printf("battle_screen_test: the lead fainted and the second member won, %zu lines\n", lines.size());
}

// The same grass with a fast lead whose only move is Baton Pass: Fight, the move, the members open, the second member
// is picked and comes in; it keeps fighting with its own moves and wins.
void batonPassBattle(const rom::Image &image, const fs::Tree &tree) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	constexpr std::uint16_t kBatonPass = 226, kTackle = 33;
	const sim::battle::Battler lead{.species = 387, .level = 30, .attack = 14, .defence = 13, .speed = 200, .spAttack = 11,
									.spDefence = 13, .hp = 60, .maxHp = 60, .moves = {kBatonPass, 0, 0, 0}, .pp = {40, 0, 0, 0}};
	const sim::battle::Battler second{.species = 390, .level = 30, .attack = 80, .defence = 60, .speed = 70, .spAttack = 60,
									  .spDefence = 60, .hp = 90, .maxHp = 90, .moves = {kTackle, 0, 0, 0}, .pp = {35, 0, 0, 0}};
	options.party = {lead, second};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	walkToBattle(g, *play);
	PT_CHECK(play->active(g));
	play->setDrain(apps::HpDrain::Game, 0);
	bool picked = false, passed = false;
	for (int frames = 0; frames < 40000 && play->active(g); ++frames) {
		if (!play->screen()) {
			PT_CHECK(play->step(g, {}).has_value());
			continue;
		}
		const auto &screen = *play->screen();
		if (screen.menu == apps::BattleMenu::Members && screen.passing && !picked) {
			picked = true;
			PT_CHECK(play->step(g, press({Action::Right})).has_value());
			PT_CHECK(play->step(g, press({Action::Confirm})).has_value());
		} else if (screen.menu != apps::BattleMenu::None) {
			PT_CHECK(play->step(g, press({Action::Confirm})).has_value());
		} else {
			PT_CHECK(play->step(g, {}).has_value());
		}
		passed = passed || (g.wild().battle && g.wild().fighting == 1);
		if (play->screen() && passed) {
			PT_CHECK(play->screen()->sendsBack[0] == false && play->screen()->maxPp[0] == 35);
		}
		PT_CHECK(shownAsInGame(*play, g));
	}
	std::printf("battle_screen_test: Baton Pass: picked %d, passed %d, fighting %u, outcome %d\n", picked, passed,
				g.wild().fighting, static_cast<int>(g.wild().last.value_or(sim::wild::Outcome::Ran)));
	PT_CHECK(picked && passed && !play->active(g) && g.wild().last == sim::wild::Outcome::Won && g.wild().fighting == 1);
}

// The same grass with a Master Ball in the bag: Bag, the ball pocket, the ball; the throw plays and the wild Pokémon
// joins the party.
void catchFromGrass(const rom::Image &image, const fs::Tree &tree, const render::Device &device) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	options.party = {{.species = 387, .level = 6, .attack = 14, .defence = 13, .speed = 9, .spAttack = 11, .spDefence = 13,
					  .hp = 23, .maxHp = 23, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}}};
	options.bag[static_cast<std::size_t>(formats::Pocket::balls)] = {{sim::battle::kMasterBall, 2}};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	play->setPlayerName({0x12B, 0x12C});
	walkToBattle(g, *play);
	PT_CHECK(play->active(g));
	const std::uint16_t foe = g.battle() ? g.battle()->battlers[1].species : 0;
	std::vector<std::uint16_t> lines, sounds;
	bool bagDrawn = false;
	std::vector<Action> keys{Action::Right, Action::Confirm, Action::Right, Action::Right, Action::Confirm};
	for (int frames = 0; frames < 20000 && play->active(g); ++frames) {
		const bool asking = play->screen() && play->screen()->menu != apps::BattleMenu::None;
		if (asking && play->pockets() && !bagDrawn) {
			bagDrawn = drawnAsPicture(*play, device);
		}
		const input::Actions pressed = asking && !keys.empty() ? press({keys.front()}) : input::Actions{};
		if (asking && !keys.empty()) {
			keys.erase(keys.begin());
		}
		PT_CHECK(play->step(g, pressed).has_value());
		sounds.insert(sounds.end(), play->sounds().begin(), play->sounds().end());
		if (play->screen() && play->screen()->line &&
			(lines.empty() || lines.back() != play->screen()->line->entry)) {
			lines.push_back(play->screen()->line->entry);
		}
	}
	PT_CHECK(keys.empty() && bagDrawn);
	PT_CHECK(!play->active(g) && g.wild().last == sim::wild::Outcome::Caught);
	PT_CHECK(g.wild().party.size() == 2 && g.wild().party.size() == 2 && g.wild().party[1].species == foe);
	PT_CHECK(lines.size() >= 4 && lines[lines.size() - 2] == 857 && lines.back() == 867);
	PT_CHECK(std::ranges::count(sounds, std::uint16_t{0x5FE}) == 3 && std::ranges::count(sounds, std::uint16_t{0x709}) == 1);
	PT_CHECK(std::ranges::count(sounds, std::uint16_t{0x6CA}) == 2);  // the pocket changes
	const auto &balls = g.wild().bag[static_cast<std::size_t>(formats::Pocket::balls)];
	PT_CHECK(balls.size() == 1 && balls[0].count == 1);
	std::printf("battle_screen_test: caught species %u with a ball from the battle's bag\n", foe);
}

// A script's request for trainer 687's double battle against two Turtwig: the field waits, the screen asks battler 0
// then 2, Fight, Tackle and the first foe the grid offers, and the grid is drawn as its picture. The first Turtwig
// holds Leftovers, and the engine plays no held item: the turn is refused with the reason, nothing changes, and the
// screen asks again.
void doubleFromScript(const rom::Image &image, const fs::Tree &tree, const render::Device &device) {
	constexpr std::uint16_t kLeftovers = 234;
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	const sim::battle::Battler turtwig{.species = 387, .level = 6, .attack = 14, .defence = 13, .speed = 9, .spAttack = 11,
									   .spDefence = 13, .hp = 23, .maxHp = 23, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}};
	sim::battle::Battler holding = turtwig;
	holding.item = kLeftovers;
	options.party = {holding, turtwig};
	options.scripts.battle = script::BattleRequest{.enemy1 = 687};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	g.pin({.battleSeed = 0x310CFF19u});
	PT_CHECK(g.step({}) && g.doubles() && !g.battle() && play->active(g));
	const sim::FieldState still = g.state();
	PT_CHECK(g.step({.dx = 1}) && g.state() == still);  // the field waits
	if (!g.doubles()) {
		return;
	}
	const std::vector<std::uint8_t> before = g.save();
	bool drawnRight = false, askedSecond = false;
	std::string refused;
	for (int frames = 0; frames < 20000 && refused.empty(); ++frames) {
		const auto &screen = play->doubleScreen();
		if (screen && screen->menu == apps::BattleMenu::Targets && screen->asking == 0) {
			drawnRight = drawnRight || drawnAsPicture(*play, device);
		}
		askedSecond = askedSecond || (screen && screen->asking == 2);
		const bool menu = screen && screen->menu != apps::BattleMenu::None;
		auto stepped = play->step(g, menu ? press({Action::Confirm}) : input::Actions{});
		refused = stepped ? "" : stepped.error().message;
	}
	PT_CHECK(drawnRight && askedSecond && refused.find("held items are not played") != std::string::npos);
	PT_CHECK(g.save() == before && play->doubleScreen() && play->doubleScreen()->menu == apps::BattleMenu::Commands &&
			 play->doubleScreen()->asking == 0);
	PT_CHECK(!g.replaceDouble(1) && g.save() == before);  // no battler waits for a member
	std::printf("battle_screen_test: trainer 687's double battle in play, the first turn refused: %s\n", refused.c_str());
}

// Trainer 368's double battle against two strong Turtwig one point below level 9, each with four moves, and a third on
// the bench with an Exp. Share: all ask about Absorb. The first takes it in its second slot, the others give it up, and so
// any later move.
void fifthMovesInDouble(const rom::Image &image, const fs::Tree &tree, const render::Device &device) {
	constexpr std::uint16_t kTurtwig = 387, kAbsorb = 71, kExpShare = 216;
	constexpr std::uint8_t kBefore = 8, kSlot = 1;
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	options.evolutionScene = true;
	options.playOn = true;  // as play has it: the foes' choices reach a rule not measured
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(play.has_value());
	if (!play) {
		return;
	}
	const sim::battle::Data &data = play->data();
	const std::array<std::uint16_t, 4> known{33, 110, 45, 98};
	const sim::battle::Battler strong{.species = kTurtwig, .level = kBefore, .attack = 400, .defence = 200, .speed = 200,
									  .spAttack = 100, .spDefence = 200, .hp = 300, .maxHp = 300, .moves = known,
									  .pp = {35, 40, 40, 30},
									  .experience = data.growth[data.species[kTurtwig].growthRate][kBefore + 1] - 1};
	options.party = {strong, strong, strong};
	options.party[2].item = kExpShare;
	options.scripts.battle = script::BattleRequest{.enemy1 = 368};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	g.pin({.battleSeed = 0x310CFF19u});
	play->setDrain(apps::HpDrain::Game, 0);
	PT_CHECK(g.step({}) && g.doubles() && play->active(g));
	std::vector<std::uint8_t> asked;  // the members that ask about Absorb, in order
	bool drawnRight = false, fromBench = false;
	std::string refused;
	std::optional<bool> emptyBox;
	for (int frames = 0; frames < 40000 && refused.empty() && play->active(g); ++frames) {
		if (play->doubleScreen() && !emptyBox) {
			emptyBox = emptyBoxDrawn(*play, *play->doubleScreen(), device);
		}
		const auto &screen = play->doubleScreen();
		input::Actions keys;
		fromBench = fromBench || (screen && screen->line && screen->line->side == apps::kFirstMember + 2);
		if (screen && screen->learn) {
			const apps::MoveQuestion &q = *screen->learn;
			const bool absorb = g.moveWaiting() == kAbsorb;
			const std::uint8_t member = g.wild().learning.empty() ? std::uint8_t{0} : g.wild().learning.front().member;
			if (absorb && (asked.empty() || asked.back() != member)) {
				asked.push_back(member);
			}
			drawnRight = drawnRight || (q.row && drawnAsPicture(*play, device));
			keys = answering(q, absorb && member == 0 ? std::optional{kSlot} : std::nullopt);
		} else if (screen && screen->menu != apps::BattleMenu::None) {
			keys = press({Action::Confirm});
		}
		auto stepped = play->step(g, keys);
		refused = stepped ? "" : stepped.error().message;
	}
	PT_CHECK(emptyBox == true);
	const auto &party = g.wild().party;
	PT_CHECK(refused.empty() && !play->active(g) && g.wild().last == sim::wild::Outcome::Won && !g.moveWaiting());
	PT_CHECK(drawnRight && asked == (std::vector<std::uint8_t>{0, 1, 2}) && fromBench && party[0].level > kBefore && party[1].level > kBefore);
	PT_CHECK(party[0].moves == (std::array<std::uint16_t, 4>{33, kAbsorb, 45, 98}) && party[1].moves == known);
	std::printf("battle_screen_test: two members of a double battle asked about a fifth move, levels %d and %d%s%s\n",
				party[0].level, party[1].level, refused.empty() ? "" : ", refused: ", refused.c_str());
}

// Command 672's multi battle as Jubilife's script starts it (battle-doubles.md, Multi battles): partner 613 with the
// player against 414 and 415, each with one Pokémon, from a script in play, run to its end with Confirm at each menu:
// the partner is never asked. A strong Turtwig wins: both prizes are paid and the field goes on.
void multiFromScript(const rom::Image &image, const fs::Tree &tree) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	const sim::battle::Battler turtwig{.species = 387, .level = 60, .attack = 200, .defence = 200, .speed = 200,
									   .spAttack = 100, .spDefence = 200, .hp = 300, .maxHp = 300, .moves = {33, 0, 0, 0},
									   .pp = {35, 0, 0, 0}};
	options.party = {turtwig};
	options.scripts.battle = script::BattleRequest{.enemy1 = 414, .partner = 613, .enemy2 = 415};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	g.pin({.battleSeed = 0x310CFF19u});
	play->setDrain(apps::HpDrain::Game, 0);  // the HP bars drain by frames: the loop passes no time
	PT_CHECK(g.step({}) && g.doubles() && g.doubles()->multi && play->active(g));
	const std::uint32_t money = g.wild().money;
	bool askedPartner = false;
	int turns = 0, frames = 0;
	std::vector<std::pair<std::uint16_t, std::uint16_t>> lines;
	std::string refused;
	for (; frames < 20000 && refused.empty() && play->active(g); ++frames) {
		const auto &screen = play->doubleScreen();
		askedPartner = askedPartner || (screen && screen->menu != apps::BattleMenu::None && screen->asking == 2);
		const bool menu = screen && screen->menu != apps::BattleMenu::None;
		turns += menu && screen->menu == apps::BattleMenu::Targets;
		if (screen && screen->line && (lines.empty() || lines.back() != std::pair{screen->line->bank, screen->line->entry})) {
			lines.emplace_back(screen->line->bank, screen->line->entry);
		}
		auto stepped = play->step(g, menu ? press({Action::Confirm}) : input::Actions{});
		refused = stepped ? "" : stepped.error().message;
	}
	PT_CHECK(!askedPartner && turns > 0);
	PT_CHECK(refused.empty() && !play->active(g) && !g.doubles());
	PT_CHECK(g.wild().last == sim::wild::Outcome::Won && g.wild().money > money);
	PT_CHECK(g.step({}).has_value());  // the field goes on
	// Both are beaten, each says their line, and the prizes' line ends it (battle-view.md, Trainers' lines).
	const auto beaten = [&](std::uint16_t trainer) {
		return std::pair{apps::kTrainerLines, g.trainerLine(trainer, std::to_underlying(apps::TrainerSays::Beaten)).value_or(0)};
	};
	const std::vector<std::pair<std::uint16_t, std::uint16_t>> end{{apps::kBattleMessages, 953}, beaten(414), beaten(415),
																   {apps::kBattleMessages, 33}};
	PT_CHECK(lines.size() > end.size() && std::equal(end.rbegin(), end.rend(), lines.rbegin()));
	std::printf("battle_screen_test: the multi battle in play, %d frames, %d menus, money %u to %u%s%s\n", frames,
				turns, money, g.wild().money, refused.empty() ? "" : ", refused: ", refused.c_str());
}

// Trainer 4 (two Pokémon) from a script with the new game's options, SHIFT: after its first faints, the question,
// Switch Pokémon and the second member, which comes in free and wins.
void shiftFromScript(const rom::Image &image, const fs::Tree &tree, const render::Device &device) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	sim::battle::Battler strong{.species = 390, .level = 30, .attack = 80, .defence = 60, .speed = 70, .spAttack = 60,
								.spDefence = 60, .hp = 90, .maxHp = 90, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}};
	options.party = {strong, strong};
	options.party[1].hp = 77;
	options.scripts.options = sim::options::kNewGameWord;
	options.scripts.battle = script::BattleRequest{.enemy1 = 4};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	g.pin({.battleSeed = 0x310CFF19u});
	PT_CHECK(g.step({}) && g.battle() && g.wild().shift && play->active(g));
	play->setDrain(apps::HpDrain::Game, 0);
	bool asked = false, drawnRight = false;
	std::optional<bool> emptyBox;
	for (int frames = 0; frames < 40000 && play->active(g); ++frames) {
		if (play->screen() && !emptyBox) {
			emptyBox = emptyBoxDrawn(*play, *play->screen(), device);
		}
		const auto &screen = play->screen();
		input::Actions keys;
		if (screen && screen->menu == apps::BattleMenu::Question && !asked) {
			asked = true;
			drawnRight = drawnAsPicture(*play, device);
			PT_CHECK(g.wild().switchOffered && screen->nextFoe && screen->nextFoe->empty);
			keys = press({Action::Confirm});
		} else if (screen && screen->menu == apps::BattleMenu::Members) {
			keys = press({screen->member == 0 ? Action::Right : Action::Confirm});
		} else if (screen && screen->menu != apps::BattleMenu::None) {
			keys = press({Action::Confirm});
		}
		auto stepped = play->step(g, keys);
		if (!stepped) {
			std::printf("battle_screen_test: SHIFT step refused: %s\n", stepped.error().message.c_str());
			PT_CHECK(stepped.has_value());
			break;
		}
		PT_CHECK(shownAsInGame(*play, g));
	}
	PT_CHECK(emptyBox == true);
	PT_CHECK(asked && drawnRight && !play->active(g) && g.wild().last == sim::wild::Outcome::Won);
	PT_CHECK(g.wild().fighting == 1 && g.wild().party[0].hp == 90);
	std::printf("battle_screen_test: trainer 4 under SHIFT, asked and switched to the second member\n");
}

// Trainer 4 from a script: the poisoned lead faints at the turn's end and the second member comes in for it (battle.md,
// A faint at the turn's end), then the player switches to the third by choice (An action that is not a move), and wins.
void switchesInTrainerBattle(const rom::Image &image, const fs::Tree &tree) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	const sim::battle::Battler strong{.species = 390, .level = 30, .attack = 80, .defence = 60, .speed = 70,
	                                  .spAttack = 60, .spDefence = 60, .hp = 90, .maxHp = 90, .moves = {33, 0, 0, 0},
	                                  .pp = {35, 0, 0, 0}};
	options.party = {strong, strong, strong};
	options.party[0].hp = 10;  // poison takes 90 / 8
	options.party[0].moves[0] = 110;  // Withdraw
	options.party[0].status = sim::battle::kPoisoned;
	options.scripts.battle = script::BattleRequest{.enemy1 = 4};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	g.pin({.battleSeed = 0x310CFF19u});
	PT_CHECK(g.step({}) && g.battle() && play->active(g));
	play->setDrain(apps::HpDrain::Game, 0);
	bool fainted = false, chosen = false;
	for (int frames = 0; frames < 40000 && play->active(g); ++frames) {
		const auto &screen = play->screen();
		input::Actions keys;
		if (screen && screen->menu == apps::BattleMenu::Members) {
			fainted = fainted || screen->mustSwitch;
			const std::uint8_t to = g.wild().party[0].hp == 0 && screen->mustSwitch ? 1 : 2;
			const Action towards = (screen->member & 1) != (to & 1) ? Action::Right : Action::Down;
			keys = press({screen->member == to ? Action::Confirm : towards});
		} else if (screen && screen->menu == apps::BattleMenu::Commands && fainted && !chosen) {
			chosen = screen->command == 2;
			keys = press({chosen ? Action::Confirm : (screen->command & 1) != 0 ? Action::Left : Action::Down});
		} else if (screen && screen->menu == apps::BattleMenu::Question) {
			keys = press({screen->answerCursor == 0 ? Action::Down : Action::Confirm});
		} else if (screen && screen->menu != apps::BattleMenu::None) {
			const bool away = screen->menu == apps::BattleMenu::Commands && screen->command != 0;
			keys = press({away ? Action::Up : Action::Confirm});
		}
		auto stepped = play->step(g, keys);
		if (!stepped) {
			std::printf("battle_screen_test: a switch refused: %s\n", stepped.error().message.c_str());
			PT_CHECK(stepped.has_value());
			break;
		}
		PT_CHECK(shownAsInGame(*play, g));
	}
	PT_CHECK(fainted && chosen && !play->active(g) && g.wild().last == sim::wild::Outcome::Won);
	PT_CHECK(g.wild().fighting == 2 && g.wild().party[0].hp == 0);
}

// The battle scene (battle-view.md, Battle scene): a move's line stays 125 frames after its letters with the scene ON,
// 51 with it OFF, from the options word as the battle begins.
void sceneFromOptions(const rom::Image &image, const fs::Tree &tree) {
	std::array<std::uint32_t, 2> moveFrames{};
	for (const bool off : {false, true}) {
		apps::PlayOptions options;
		options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
		options.zone = 342;
		options.at = std::array<std::int32_t, 2>{115, 854};
		options.facing = sim::Facing::Right;
		const sim::battle::Battler strong{.species = 390, .level = 30, .attack = 80, .defence = 60, .speed = 70,
										  .spAttack = 60, .spDefence = 60, .hp = 90, .maxHp = 90, .moves = {33, 0, 0, 0},
										  .pp = {35, 0, 0, 0}};
		options.party = {strong};
		sim::options::Options chosen = sim::options::fromWord(sim::options::kNewGameWord);
		chosen.values[static_cast<std::size_t>(sim::options::Row::Scene)] = off ? sim::options::kSceneOff : 0;
		options.scripts.options = sim::options::toWord(chosen);
		options.scripts.battle = script::BattleRequest{.enemy1 = 4};
		auto made = apps::Game::create(image, options);
		auto play = apps::BattlePlay::create(image, tree);
		PT_CHECK(made.has_value() && play.has_value());
		if (!made || !play) {
			return;
		}
		apps::Game &g = **made;
		g.pin({.battleSeed = 0x310CFF19u});
		PT_CHECK(g.step({}) && g.battle());
		play->setDrain(apps::HpDrain::Game, 0);
		// The move's line with the waits its animation's sounds split it into.
		std::optional<std::uint32_t> used;
		std::size_t sounds = 0;
		bool pictures = false;
		for (int frames = 0; frames < 5000 && !used && play->active(g); ++frames) {
			const auto &screen = play->screen();
			const bool menu = screen && screen->menu != apps::BattleMenu::None;
			PT_CHECK(play->step(g, menu ? press({Action::Confirm}) : input::Actions{}).has_value());
			if (!play->screen()) {
				continue;
			}
			const auto &beats = play->screen()->beats;
			for (auto b = beats.begin(); b != beats.end() && !used; ++b) {
				if (b->kind != Beat::Kind::Line || b->bank != apps::kMoveUseMessages) {
					continue;
				}
				used = b->frames;
				for (++b; b != beats.end() && (b->kind == Beat::Kind::Wait || b->kind == Beat::Kind::Sound ||
											   b->kind == Beat::Kind::Cry || b->kind == Beat::Kind::Pictures);
					 ++b) {
					if (b->kind == Beat::Kind::Pictures) {
						pictures = true;
						continue;
					}
					*used += b->frames;
					sounds += b->kind != Beat::Kind::Wait;
				}
				break;
			}
		}
		PT_CHECK(used.has_value());
		// The scene's animation asks for its sounds (Tackle's 1833); with the scene OFF none.
		PT_CHECK(off ? sounds == 0 : sounds > 0);
		PT_CHECK(pictures != off);
		moveFrames[off ? 1 : 0] = used.value_or(0);
	}
	const apps::Pacing pacing;
	PT_CHECK(moveFrames[1] > 0 && moveFrames[0] == moveFrames[1] + pacing.move - pacing.moveNoScene);
}

}  // namespace

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("battle_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto t = apps::readBattleText(tree);
	PT_CHECK(t.has_value());
	if (!t) {
		return;
	}
	PT_CHECK(t->battle.size() > 979 && t->moveUse.size() > 3 * 467 && t->moves.size() > 467 && t->types.size() >= 17);
	// The lines' names of the moves have small letters after the first, 26 codes after the capitals.
	constexpr std::size_t kWrap = 35;
	PT_CHECK(t->movesInLines.size() == t->moves.size() && t->moves.size() > kWrap);
	const auto capitals = apps::characters(t->moves[kWrap]), small = apps::characters(t->movesInLines[kWrap]);
	PT_CHECK(capitals.size() == 4 && small.size() == 4 && small[0] == capitals[0]);
	PT_CHECK(std::ranges::equal(small | std::views::drop(1), capitals | std::views::drop(1), {}, {}, [](std::uint16_t c) { return c + 26; }));
	PT_CHECK(t->stats.size() == 6 && std::ranges::none_of(t->stats, &std::vector<std::uint16_t>::empty));
	sim::battle::Battler turtwig{.species = 387};
	PT_CHECK(apps::battlerName(turtwig, *t) == (std::vector<std::uint16_t>{0x13E, 0x13F, 0x13C, 0x13E, 0x141, 0x133, 0x131}));
	sim::battle::Battler named{.species = 387};
	named.nickname = {0x12B, 0x12C, 0xFFFF};
	PT_CHECK(apps::battlerName(named, *t) == (std::vector<std::uint16_t>{0x12B, 0x12C}));
	auto d = sim::battle::readData(*image);
	PT_CHECK(d.has_value());
	if (d) {
		PT_CHECK(apps::isFemale({.species = 387, .personality = 0x1E}, *d) == true);
		PT_CHECK(apps::isFemale({.species = 387, .personality = 0x1F}, *d) == false);
	}
}

void playersGame() {
	const char *path = std::getenv("PT_ROM");
	auto image = path != nullptr ? rom::Image::load(path) : std::unexpected(rom::Error{"PT_ROM not set"});
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	PT_CHECK(device.has_value());
	if (image && device) {
		const fs::Tree tree(*image);
		// The drain is drawing only: Game and Fast leave the same game.
		const auto game = playFromGrass(*image, tree, **device, apps::HpDrain::Game);
		const auto fast = playFromGrass(*image, tree, **device, apps::HpDrain::Fast);
		PT_CHECK(!game.empty() && game == fast);
		faintThenSwitch(*image, tree, **device);
		batonPassBattle(*image, tree);
		fifthMove(*image, tree, **device, std::uint8_t{1});
		fifthMove(*image, tree, **device, std::nullopt);
		catchFromGrass(*image, tree, **device);
		doubleFromScript(*image, tree, **device);
		fifthMovesInDouble(*image, tree, **device);
		multiFromScript(*image, tree);
		shiftFromScript(*image, tree, **device);
		switchesInTrainerBattle(*image, tree);
		newcomerInPlay(*image, tree, **device);
		sceneFromOptions(*image, tree);
		drawnMoves(*image, tree, **device);
	}
}

}  // namespace pt::battle_screen_test
