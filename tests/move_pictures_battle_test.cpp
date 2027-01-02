// The pictures of moves in a battle of the player's ROM (docs/design/move-pictures.md, In a battle): Turtwig uses each
// of the first moves drawn whole on a wild Starly, the Starly its Tackle on Turtwig, and one of two Turtwig Ember in a
// double battle. They start with the move's sounds, and the hit waits for their end.
// Into PT_MOVE_PICTURES, every second frame as a PPM, by frames from the move's first sound.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>
#include <functional>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "battle_screen.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace pt::battle_screen_test {

namespace {

constexpr std::uint16_t kTurtwig = 387, kStarly = 396;
constexpr int kLongest = 3000;  // frames until the move is over

void keep(const std::string &folder, const std::string &name, int frame, const render::Picture &picture) {
	std::ofstream file(std::format("{}/{}-{:04}.ppm", folder, name, frame), std::ios::binary);
	file << "P6 256 192 255\n";
	for (std::size_t k = 0; k < picture.rgba.size(); k += 4) {
		file.write(reinterpret_cast<const char *>(&picture.rgba[k]), 3);
	}
}

void drawnMove(const rom::Image &image, const fs::Tree &tree, render::Renderer &renderer, std::uint16_t move) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{116, 854};
	options.party = {{.species = kTurtwig, .level = 6, .attack = 14, .defence = 13, .speed = 30, .spAttack = 11, .spDefence = 13,
					  .hp = 23, .maxHp = 23, .moves = {move, 0, 0, 0}, .pp = {35, 0, 0, 0}}};
	options.scripts.battle = script::BattleRequest{.wildSpecies = kStarly, .wildLevel = 3};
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
	const char *folder = std::getenv("PT_MOVE_PICTURES");
	std::optional<int> sounded, began, ended;
	bool moved = false, tinted = false, dark = false;
	int after = 0;	// frames since the pictures' end
	for (int frame = 0; frame < kLongest && play->active(g) && after < 40; ++frame) {
		const auto &before = play->screen();
		const bool menu = !began && before && before->menu != apps::BattleMenu::None;
		PT_CHECK(play->step(g, menu ? press({input::Action::Confirm}) : input::Actions{}).has_value());
		const auto &screen = play->screen();
		if (!screen) {
			continue;
		}
		if (screen->moving && !began) {
			began = frame;
		}
		if (began && !sounded && (!play->sounds().empty() || !play->panned().empty())) {
			sounded = frame;
		}
		if (began && !screen->moving) {
			ended = ended ? ended : frame;
			++after;
		}
		if (screen->moving) {
			moved = moved || screen->moving->moved(0) != std::array{0, 0} || screen->moving->moved(1) != std::array{0, 0};
			tinted = tinted || screen->moving->tint(1).strength != 0;
			dark = dark || screen->moving->backdrop().strength != 0;
		}
		if (began && (folder != nullptr || frame == *began + 20)) {
			PT_CHECK(play->scene(renderer).has_value());
			if (folder != nullptr && (frame - *began) % 2 == 0) {
				keep(folder, std::format("b{}", move), frame - *began, play->drawn());
			}
		}
	}
	play->forget();
	PT_CHECK(began && ended && *ended > *began);
	std::printf("battle_screen_test: move %u: pictures at %d, sound at %d, over after %d frames; %s%s%s\n", move, began.value_or(-1),
				sounded.value_or(-1), ended.value_or(-1) - began.value_or(-1), moved ? "moves " : "", tinted ? "tints " : "",
				dark ? "darkens" : "");
	constexpr std::uint16_t kEmber = 52, kLeer = 43, kPoisonSting = 40;
	PT_CHECK(moved && tinted == (move == kEmber || move == kPoisonSting) && dark == (move == kLeer));
}

// The battle that goes on, of two or of four, to arrange: the test's own game gives it out to be read alone.
sim::battle::BattleState *fought(const apps::Game &g) {
	const auto &battle = g.battle() ? g.battle() : g.doubles();
	return battle ? const_cast<sim::battle::BattleState *>(&*battle) : nullptr;
}

sim::battle::Battler turtwig(std::uint16_t move, std::uint16_t speed) {
	return {.species = kTurtwig, .level = 6, .attack = 14, .defence = 13, .speed = speed, .spAttack = 11, .spDefence = 13,
			.hp = 23, .maxHp = 23, .moves = {move, 0, 0, 0}, .pp = {35, 0, 0, 0}};
}

// How far a battler goes at the most while its move of the first turn is drawn, none for one not drawn; the pictures
// into the folder.
std::optional<std::array<std::int32_t, 2>> farthest(const rom::Image &image, const fs::Tree &tree, render::Renderer &renderer,
									 const script::BattleRequest &battle, std::vector<sim::battle::Battler> party,
									 std::uint32_t seed, std::uint8_t battler, const std::string &name,
									 const std::function<void(sim::battle::BattleState &)> &arrange = {},
									 std::optional<std::uint8_t> target = std::nullopt) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{116, 854};
	options.party = std::move(party);
	options.scripts.battle = battle;
	options.playOn = true;	// past a rule that is not measured, as play goes
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	std::array<std::int32_t, 2> out{};
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return std::nullopt;
	}
	apps::Game &g = **made;
	g.pin({.battleSeed = seed});
	PT_CHECK(g.step({}).has_value());
	bool set = !arrange;
	play->setDrain(apps::HpDrain::Game, 0);
	const char *folder = std::getenv("PT_MOVE_PICTURES");
	std::optional<int> began;
	bool seen = false;	// its pictures, over or not
	for (int frame = 0; frame < 2 * kLongest && play->active(g); ++frame) {
		if (auto *state = fought(g); !set && state != nullptr) {
			arrange(*state);
			set = true;
		}
		const auto menuOf = [](const auto &s) { return s && s->menu != apps::BattleMenu::None; };
		const bool menu = !seen && (menuOf(play->screen()) || menuOf(play->doubleScreen()));
		const auto stepped = play->step(g, menu ? press({input::Action::Confirm}) : input::Actions{});
		if (!stepped) {
			std::printf("battle_screen_test: %s refused: %s\n", name.c_str(), stepped.error().message.c_str());
			break;
		}
		const auto *moving = play->screen() && play->screen()->moving				? &*play->screen()->moving
							 : play->doubleScreen() && play->doubleScreen()->moving ? &*play->doubleScreen()->moving
																					: nullptr;
		if (moving != nullptr && moving->use().attacker == battler) {
			began = began ? began : frame;
			seen = true;
			PT_CHECK(!target || moving->use().target == *target);
			const auto at = moving->moved(battler);
			out = std::abs(at[0]) > std::abs(out[0]) ? at : out;
			if (folder != nullptr && (frame - *began) % 2 == 0) {
				PT_CHECK(play->scene(renderer).has_value());
				keep(folder, moving->use().away ? name + "s" : name, frame - *began, play->drawn());
			}
		} else if (seen) {
			break;
		}
	}
	play->forget();
	return seen ? std::optional(out) : std::nullopt;
}

// A foe's lunge goes down and to the left, the other way on both axes (move-pictures.md, Against the game).
void foesMove(const rom::Image &image, const fs::Tree &tree, render::Renderer &renderer) {
	constexpr std::uint16_t kSplash = 150, kFast = 30;
	constexpr std::uint32_t kSeeds = 8;	 // the Starly has Growl too
	constexpr std::uint16_t kWeedle = 13, kRage = 99;
	std::array<std::int32_t, 2> went{};
	for (std::uint32_t seed = 1; seed <= kSeeds && went[0] == 0; ++seed) {
		went = farthest(image, tree, renderer, {.wildSpecies = kStarly, .wildLevel = 3}, {turtwig(kSplash, kFast)}, seed, 1,
						std::format("foe{}", seed)).value_or(went);
	}
	PT_CHECK(went == (std::array{-14, 8}));
	std::optional<std::array<std::int32_t, 2>> stung;  // by a Weedle, whose String Shot is not drawn
	for (std::uint32_t seed = 1; seed <= kSeeds && !stung; ++seed) {
		stung = farthest(image, tree, renderer, {.wildSpecies = kWeedle, .wildLevel = 3}, {turtwig(kSplash, kFast)}, seed, 1, "f40");
	}
	PT_CHECK(stung.has_value());
	PT_CHECK(farthest(image, tree, renderer, {.wildSpecies = kStarly, .wildLevel = 3}, {turtwig(kRage, kFast)}, 1, 0, "p99") ==
			 (std::array{24, 0}));
}

// What is laid on the foes' side is drawn there, though the rules give the user as the target.
void laidMoves(const rom::Image &image, const fs::Tree &tree, render::Renderer &renderer) {
	constexpr std::uint16_t kSpikes = 191, kToxicSpikes = 390, kStealthRock = 446, kFast = 400;
	for (const std::uint16_t move : {kSpikes, kToxicSpikes, kStealthRock}) {
		PT_CHECK(farthest(image, tree, renderer, {.wildSpecies = kStarly, .wildLevel = 3}, {turtwig(move, kFast)}, 1, 0,
						  std::format("l{}", move), {}, 1).has_value());
	}
}

// The moves of an environment variable, by one side's Pokémon, in a battle where those that need something work: both
// have a Stockpile, an item used up (or one held, to trade) and HP gone, and the foe is no type that a move of these does nothing to.
void arranged(const rom::Image &image, const fs::Tree &tree, render::Renderer &renderer, const char *variable, std::uint8_t user,
			  char prefix) {
	constexpr std::uint16_t kSplash = 150, kWeedle = 13, kBerry = 155, kFast = 400, kTrick = 271, kSwitcheroo = 415, kSootheBell = 218;
	constexpr std::uint32_t kSeeds = 6;	 // one that hits
	const char *moves = std::getenv(variable);
	std::istringstream in(moves != nullptr ? moves : "");
	for (std::uint16_t move = 0; in >> move;) {
		const auto set = [&](sim::battle::BattleState &s) {
			s.stockpile.fill(1);
			s.usedItem.fill(kBerry);
			for (const std::size_t b : {0u, 1u}) {
				s.battlers[b].hp = static_cast<std::uint16_t>(s.battlers[b].maxHp / 2);
				if (move == kTrick || move == kSwitcheroo) {
					s.battlers[b].item = kSootheBell;
				}
			}
			s.battlers[1].moves = {user == 1 ? move : kSplash, 0, 0, 0};
			s.battlers[1].pp = {5, 0, 0, 0};
		};
		bool seen = false;
		for (std::uint32_t seed = 1; seed <= kSeeds && !seen; ++seed) {
			seen = farthest(image, tree, renderer, {.wildSpecies = kWeedle, .wildLevel = 10}, {turtwig(user == 0 ? move : kSplash, kFast)},
							seed, user, std::format("{}{}", prefix, move), set).has_value();
		}
		std::printf("battle_screen_test: move %u by %u, arranged: %s\n", move, user, seen ? "drawn" : "not drawn");
	}
}

constexpr std::uint16_t kPair = 368;	 // a trainer with two of level 6, as the harness has

// "B:MOVE" of an environment variable, by battler B of a double battle, all with HP gone.
void doubled(const rom::Image &image, const fs::Tree &tree, render::Renderer &renderer) {
	constexpr std::uint16_t kSplash = 150, kFast = 400, kHp = 40, kMaxHp = 60;
	constexpr std::array<std::uint16_t, 4> kSpeeds{10, 50, 9, 49};	// the foes first, as in the harness' battle
	constexpr std::uint32_t kSeeds = 6;								// one that hits
	const char *cases = std::getenv("PT_DOUBLES");
	std::istringstream in(cases != nullptr ? cases : "");
	char colon = 0;
	for (unsigned user = 0, move = 0; in >> user >> colon >> move;) {
		const auto set = [&](sim::battle::BattleState &s) {
			for (std::size_t b = 0; b < 4; ++b) {
				s.battlers[b].moves = {b == user ? static_cast<std::uint16_t>(move) : kSplash, 0, 0, 0};
				s.battlers[b].pp = {5, 0, 0, 0};
				s.battlers[b].hp = kHp;
				s.battlers[b].maxHp = kMaxHp;
				s.battlers[b].speed = kSpeeds[b];
			}
		};
		bool seen = false;
		for (std::uint32_t seed = 1; seed <= kSeeds && !seen; ++seed) {
			seen = farthest(image, tree, renderer, {.enemy1 = kPair}, {turtwig(kSplash, kFast), turtwig(kSplash, kFast - 1)}, seed,
							static_cast<std::uint8_t>(user), std::format("q{}x{}", user, move), set).has_value();
		}
		std::printf("battle_screen_test: move %u by %u of four: %s\n", move, user, seen ? "drawn" : "not drawn");
	}
}

// Substitute and then Tackle by both for some turns (battle-view.md, A substitute's doll): the doll stands from the move's
// end, steps aside for its owner's Tackle and comes back, and is gone once it breaks.
void dollStands(const rom::Image &image, const fs::Tree &tree, render::Renderer &renderer, std::uint8_t user, bool doubles = false) {
	constexpr std::uint16_t kSubstitute = 164, kTackle = 33, kSplash = 150, kHp = 60;
	constexpr int kFrames = 9000, kPicturesApart = 6, kAfterBreak = 60;
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{116, 854};
	options.party = {turtwig(user == 0 ? kSubstitute : kSplash, 400)};
	options.scripts.battle = script::BattleRequest{.wildSpecies = kStarly, .wildLevel = 3};
	if (doubles) {
		options.party = {turtwig(kSplash, 400), turtwig(kSplash, 399)};
		options.scripts.battle = script::BattleRequest{.enemy1 = kPair};
	}
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	apps::Game &g = **made;
	g.pin({.battleSeed = 1});
	PT_CHECK(g.step({}).has_value());
	bool set = false;
	const auto teach = [&](std::uint16_t users, std::uint16_t others, bool heals) {
		for (std::uint8_t b = 0; b < (doubles ? 4 : 2); ++b) {
			auto &battler = fought(g)->battlers[b];
			battler.moves = {b == user ? users : b == (user ^ 1) ? others : kSplash, 0, 0, 0};
			battler.pp = {35, 0, 0, 0};
			if (heals) {
				battler.hp = battler.maxHp = kHp;
			}
		}
	};
	play->setDrain(apps::HpDrain::Game, 0);
	const char *folder = std::getenv("PT_MOVE_PICTURES");
	std::vector<apps::Doll> states{apps::Doll::None};
	std::optional<int> began;
	int gone = 0;  // frames since it broke
	for (int frame = 0; frame < kFrames && play->active(g) && gone < kAfterBreak; ++frame) {
		if (!set && fought(g) != nullptr) {
			teach(kSubstitute, kSplash, true);
			set = true;
		}
		gone += states.size() > 1 && states.back() == apps::Doll::None ? 1 : 0;
		const bool menu = (play->screen() && play->screen()->menu != apps::BattleMenu::None) ||
						  (play->doubleScreen() && play->doubleScreen()->menu != apps::BattleMenu::None);
		if (menu && states.size() == 2 && fought(g) != nullptr) {
			teach(kTackle, kTackle, false);
		}
		PT_CHECK(play->step(g, menu ? press({input::Action::Confirm}) : input::Actions{}).has_value());
		if (doubles ? !play->doubleScreen().has_value() : !play->screen().has_value()) {
			continue;
		}
		const bool moving = doubles ? play->doubleScreen()->moving.has_value() : play->screen()->moving.has_value();
		if (const apps::Doll now = doubles ? play->doubleScreen()->dolls[user] : play->screen()->dolls[user]; now != states.back()) {
			states.push_back(now);
		}
		began = began || !moving ? began : frame;
		if (folder != nullptr && began && (frame - *began) % kPicturesApart == 0) {
			PT_CHECK(play->scene(renderer).has_value());
			keep(folder, std::format("{}{}", doubles ? "DD" : "D", user), frame - *began, play->drawn());
		}
	}
	play->forget();
	using enum apps::Doll;
	PT_CHECK(states.size() > 5 && states[1] == Stands && states[2] == Aside && states[3] == Stands && (doubles || states.back() == None));	 // a foe of four may strike the other
	std::printf("battle_screen_test: move 164's doll, by %u: %zu changes%s\n", user, states.size() - 1, doubles ? ", in a double battle" : "");
}

// Fast enough to go before the trainer's, which are of level 44.
void doublesMove(const rom::Image &image, const fs::Tree &tree, render::Renderer &renderer) {
	constexpr std::uint16_t kEmber = 52, kTackle = 33, kPoisonSting = 40, kTrainer = 687, kFast = 400;
	PT_CHECK(farthest(image, tree, renderer, {.enemy1 = kTrainer}, {turtwig(kEmber, kFast), turtwig(kTackle, kFast - 1)}, 1, 0,
					  "d52").has_value());
	PT_CHECK(farthest(image, tree, renderer, {.enemy1 = kTrainer}, {turtwig(kTackle, kFast), turtwig(kTackle, kFast - 1)}, 1, 2,
					  "d33") == (std::array{14, -8}));
	// An effect aimed from battler 2 at battler 3.
	PT_CHECK(farthest(image, tree, renderer, {.enemy1 = kTrainer}, {turtwig(kTackle, kFast), turtwig(kPoisonSting, kFast - 1)}, 1, 2,
					  "d40").has_value());
}

}  // namespace

void drawnMoves(const rom::Image &image, const fs::Tree &tree, const render::Device &device) {
	auto renderer = render::Renderer::create(device, render::Settings::accurate());
	PT_CHECK(renderer.has_value());
	constexpr std::array<std::uint16_t, 6> kFirst{33, 10, 45, 52, 43, 40};
	for (const std::uint16_t move : kFirst) {
		if (renderer) {
			drawnMove(image, tree, *renderer, move);
		}
	}
	// More moves of the player's to look at, from the environment.
	if (const char *more = std::getenv("PT_MOVES"); more != nullptr && renderer) {
		std::istringstream moves(more);
		for (std::uint16_t move = 0; moves >> move;) {
			(void)farthest(image, tree, *renderer, {.wildSpecies = kStarly, .wildLevel = 3}, {turtwig(move, 400)}, 1, 0,
						   std::format("n{}", move));
		}
	}
	if (renderer) {
		arranged(image, tree, *renderer, "PT_ARRANGED", 0, 'a');
		arranged(image, tree, *renderer, "PT_FOES", 1, 'e');
		foesMove(image, tree, *renderer);
		laidMoves(image, tree, *renderer);
		doublesMove(image, tree, *renderer);
		dollStands(image, tree, *renderer, 0);
		dollStands(image, tree, *renderer, 1);
		doubled(image, tree, *renderer);
		dollStands(image, tree, *renderer, 0, true);
		dollStands(image, tree, *renderer, 3, true);
	}
}

}  // namespace pt::battle_screen_test
