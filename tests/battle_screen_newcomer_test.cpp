// A Pokémon that takes another's place in a single battle (docs/design/battle-view.md, Who comes in): the screen shows
// its own HP, level and name from then on, and the one before it until then.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>

#include "battle_screen.h"
#include "rom_fixture.h"
#include "sim/battle/constants.h"

using namespace pt;
using test::failures;

namespace pt::battle_screen_test {

namespace {

constexpr std::uint16_t kTackle = 33, kGrowl = 45, kRoar = 46, kUTurn = 369, kFirstFoe = 396, kSecondFoe = 387;
constexpr std::uint16_t kFoeFainted = 32;  // bank 368: the foe's trainer's Pokémon

sim::battle::BattleState trainers() { return battle(sim::battle::Kind::Trainer); }

// `side`'s battler is `b` now, from place `member` of its party.
sim::battle::BattleState with(sim::battle::BattleState s, std::size_t side, const sim::battle::Battler &b, std::uint8_t member) {
	s.battlers[side] = b;
	(side == 0 ? s.playerMember : s.enemyMember) = member;
	return s;
}

sim::battle::Battler second(std::uint16_t hp = 29) {
	return {.species = kSecondFoe, .types = {12, 12}, .level = 9, .hp = hp, .maxHp = 29, .moves = {kGrowl, 0, 0, 0}, .pp = {40, 0, 0, 0}};
}

bool shows(const apps::BattleScreen &s, std::size_t side, std::uint16_t species, std::uint8_t level, std::uint16_t hp) {
	const auto &b = s.shown.battlers[side];
	return b.species == species && b.level == level && b.hp == hp && s.drainHp[side] == std::uint32_t{hp} * 256;
}

apps::BattleScreen opened(const sim::battle::BattleState &state) {
	apps::BattleScreen s = apps::openBattle(state, data(), text(), {});
	s.beats.clear();
	return s;
}

std::size_t fainted(const apps::BattleScreen &s) {
	return static_cast<std::size_t>(std::ranges::count_if(s.beats, [](const Beat &b) { return b.kind == Beat::Kind::Line && b.entry == kFoeFainted; }));
}

// The first foe falls and the second comes in; then a hit that it stands.
void afterAFaint() {
	const auto d = data();
	const apps::Pacing pacing;
	apps::BattleScreen s = opened(trainers());
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .move = kTackle, .hit = true, .damage = 15}};
	const auto after = with(trainers(), 1, second(), 1);
	apps::playTurn(s, turn, after, std::nullopt, d, text(), pacing);
	PT_CHECK(fainted(s) == 1);
	while (fainted(s) == 1) {  // to the end of its line the fallen one is shown
		PT_CHECK(s.shown.battlers[1].species == kFirstFoe && s.shown.battlers[1].level == 3);
		(void)apps::stepBattleScreen(s, {}, pacing);
	}
	(void)runBeats(s, pacing);
	PT_CHECK(s.menu == apps::BattleMenu::Commands && shows(s, 1, kSecondFoe, 9, 29));

	s.menu = apps::BattleMenu::None;
	turn.actions = {{.battler = 0, .move = kTackle, .hit = true, .damage = 10}, {.battler = 1, .move = kGrowl, .hit = true}};
	auto hurt = after;
	hurt.battlers[1].hp = 19;
	apps::playTurn(s, turn, hurt, std::nullopt, d, text(), pacing);
	PT_CHECK(fainted(s) == 0 && std::ranges::any_of(s.beats, [](const Beat &b) { return b.entry == 3 * kGrowl + 2; }));
	(void)runBeats(s, pacing);
	PT_CHECK(shows(s, 1, kSecondFoe, 9, 19));
}

// The trainer switches: the newcomer takes the player's hit.
void theTrainerSwitches() {
	const apps::Pacing pacing;
	auto before = trainers();
	before.reserves = 1;
	before.reserve[0] = second();
	before.reserveMember[0] = 1;
	apps::BattleScreen s = opened(before);
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .move = kTackle, .hit = true, .damage = 20}};
	turn.enemySwitched = 1;
	apps::playTurn(s, turn, with(before, 1, second(9), 1), std::nullopt, data(), text(), pacing);
	PT_CHECK(fainted(s) == 0);
	bool full = false;
	while (!s.beats.empty()) {
		(void)apps::stepBattleScreen(s, {}, pacing);
		full = full || shows(s, 1, kSecondFoe, 9, 29);
	}
	PT_CHECK(full && shows(s, 1, kSecondFoe, 9, 9));

	// The newcomer falls to that hit and the third comes in.
	apps::BattleScreen third = opened(before);
	turn.actions[0].damage = 29;
	auto last = second(12);
	last.level = 5;
	apps::playTurn(third, turn, with(before, 1, last, 2), std::nullopt, data(), text(), pacing);
	PT_CHECK(fainted(third) == 1);
	(void)runBeats(third, pacing);
	PT_CHECK(shows(third, 1, kSecondFoe, 5, 12));
}

// Roar by either side: who is sent out is shown with its own HP, and the player's EXP bar and moves are its own.
void roared() {
	const apps::Pacing pacing;
	auto d = data();
	d.moves[kRoar].effect = std::to_underlying(sim::battle::Effect::Roar);
	apps::BattleScreen s = opened(trainers());
	sim::battle::Turn turn;
	turn.actions = {{.battler = 1, .move = kTackle, .hit = true, .damage = 3}, {.battler = 0, .move = kRoar, .hit = true}};
	turn.forcedIn = 1;
	auto after = with(trainers(), 1, second(), 1);
	after.battlers[0].hp = 20;
	apps::playTurn(s, turn, after, std::nullopt, d, text(), pacing);
	(void)runBeats(s, pacing);
	PT_CHECK(shows(s, 1, kSecondFoe, 9, 29) && shows(s, 0, 387, 6, 20));

	apps::BattleScreen mine = opened(trainers());
	turn.actions = {{.battler = 0, .move = kTackle, .hit = true, .damage = 4}, {.battler = 1, .move = kRoar, .hit = true}};
	turn.forcedIn.reset();
	turn.playerForcedIn = 2;
	auto in = second(17);
	in.experience = 730;
	after = with(trainers(), 0, in, 2);
	after.battlers[1].hp = 11;
	apps::playTurn(mine, turn, after, std::nullopt, d, text(), pacing);
	mine.enteringLooks = apps::fighterLooks(in, d, false);
	PT_CHECK(shows(mine, 0, 387, 6, 23));
	(void)runBeats(mine, pacing);
	PT_CHECK(shows(mine, 0, kSecondFoe, 9, 17) && shows(mine, 1, kFirstFoe, 3, 11));
	PT_CHECK(mine.exp == 730 && mine.maxPp[0] == 40);
}

// A foe's U-turn, then the player's hit on the one that came in.
void turnedBack() {
	const apps::Pacing pacing;
	auto d = data();
	d.moves[kUTurn].effect = std::to_underlying(sim::battle::Effect::UTurn);
	auto before = trainers();
	before.reserves = 1;
	before.reserve[0] = second();
	before.reserveMember[0] = 1;
	apps::BattleScreen s = opened(before);
	sim::battle::Turn turn;
	turn.actions = {{.battler = 1, .move = kUTurn, .hit = true, .damage = 3}, {.battler = 0, .move = kTackle, .hit = true, .damage = 20}};
	turn.forcedIn = 1;
	auto after = with(before, 1, second(9), 1);
	after.battlers[0].hp = 20;
	apps::playTurn(s, turn, after, std::nullopt, d, text(), pacing);
	PT_CHECK(fainted(s) == 0);
	const auto in = std::ranges::find(s.beats, Beat::Kind::Enter, &Beat::kind);
	const auto drain = std::ranges::find_if(s.beats, [](const Beat &b) { return b.kind == Beat::Kind::Drain && b.side == 1; });
	PT_CHECK(in < drain && drain != s.beats.end() && drain->hp == 9);
	(void)runBeats(s, pacing);
	PT_CHECK(shows(s, 1, kSecondFoe, 9, 9) && shows(s, 0, 387, 6, 20));
}

// HP lost to something the screen does not draw yet, as poison: at the turn's end the bar is right.
void settled() {
	const apps::Pacing pacing;
	apps::BattleScreen s = opened(trainers());
	auto after = trainers();
	after.battlers[0].hp = 21;
	apps::playTurn(s, {}, after, std::nullopt, data(), text(), pacing);
	(void)runBeats(s, pacing);
	PT_CHECK(shows(s, 0, 387, 6, 21) && shows(s, 1, kFirstFoe, 3, 15));
}

// A double battle: a foe Roar brought in and HP no beat took are the battle's once the turn's beats are done.
void inADouble() {
	const auto d = data();
	const apps::Pacing pacing;
	auto before = trainers();
	before.count = 4;
	before.battlers[2] = before.battlers[0];
	before.battlers[3] = before.battlers[1];
	apps::DoubleScreen s = apps::openDouble(before, d);
	s.beats.clear();
	s.menu = apps::BattleMenu::None;
	sim::battle::Turn turn;
	turn.actions = {{.battler = 0, .move = kTackle, .hit = true, .damage = 4}};
	turn.forcedIn = 1;
	auto after = before;
	after.battlers[1] = second();
	after.battlers[2].hp = 20;
	apps::playDoubleTurn(s, turn, after, d, text(), pacing);
	PT_CHECK(s.shown.battlers[1].species == kFirstFoe && s.shown.battlers[1].level == 3);
	for (int frames = 0; frames < 10000 && !s.beats.empty(); ++frames) {
		(void)apps::stepDoubleScreen(s, {}, d, pacing);
	}
	for (std::size_t b = 0; b < 4; ++b) {
		const auto &is = after.battlers[b], &shown = s.shown.battlers[b];
		PT_CHECK(shown.species == is.species && shown.level == is.level && shown.hp == is.hp && s.drainHp[b] == std::uint32_t{is.hp} * 256);
	}
}

// The picture last drawn, into PT_BATTLE_PICTURES when that is set.
void keep(apps::BattlePlay &play, const render::Device &device, const std::string &name) {
	const char *folder = std::getenv("PT_BATTLE_PICTURES");
	auto renderer = render::Renderer::create(device, render::Settings::accurate());
	if (folder == nullptr || !renderer || !play.scene(*renderer)) {
		return;
	}
	const render::Picture &picture = play.drawn();
	if (std::FILE *f = std::fopen((std::string(folder) + "/" + name + ".ppm").c_str(), "wb")) {
		std::fprintf(f, "P6 %u %u 255\n", picture.extent.width, picture.extent.height);
		for (std::size_t i = 0; i < picture.rgba.size(); i += render::kRgbaBytes) {
			std::fwrite(&picture.rgba[i], 1, 3, f);
		}
		std::fclose(f);
	}
	play.forget();
}

}  // namespace

bool shownAsInGame(const apps::BattlePlay &play, const apps::Game &game) {
	if (!play.screen() || play.screen()->menu != apps::BattleMenu::Commands || !game.battle()) {
		return true;
	}
	bool same = true;
	for (std::size_t side = 0; side < 2; ++side) {
		const auto &b = game.battle()->battlers[side];
		same = same && shows(*play.screen(), side, b.species, b.level, b.hp);
	}
	return same;
}

void newcomers() {
	afterAFaint();
	theTrainerSwitches();
	roared();
	turnedBack();
	settled();
	inADouble();
}

// Trainer 247's two Pokémon, each felled in several hits.
void newcomerInPlay(const rom::Image &image, const fs::Tree &tree, const render::Device &device) {
	constexpr std::uint16_t kTrainer = 247;
	constexpr int kMostFrames = 40000;
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.party = {{.species = 387, .level = 20, .attack = 20, .defence = 200, .speed = 90, .spAttack = 20, .spDefence = 200,
					  .hp = 300, .maxHp = 300, .moves = {kTackle, 0, 0, 0}, .pp = {35, 0, 0, 0}}};
	options.scripts.battle = script::BattleRequest{.enemy1 = kTrainer};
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
	int turns = 0, wrong = 0, lines = 0, standing = 0;
	std::optional<std::uint16_t> last;
	for (int frames = 0; frames < kMostFrames && play->active(g); ++frames) {
		const auto &screen = play->screen();
		const bool asks = screen && screen->menu != apps::BattleMenu::None;
		if (asks && screen->menu == apps::BattleMenu::Commands) {
			const auto &foe = g.battle()->battlers[1];
			wrong += shownAsInGame(*play, g) ? 0 : 1;
			standing += g.wild().enemyMember == 1 && foe.hp < foe.maxHp ? 1 : 0;
			keep(*play, device, "turn" + std::to_string(turns++) + "-menu");
		}
		if (!play->step(g, asks ? press({Action::Confirm}) : input::Actions{})) {
			PT_CHECK(false);
			break;
		}
		const std::optional<std::uint16_t> line = play->screen() && play->screen()->line
													  ? std::optional(play->screen()->line->entry)
													  : std::nullopt;
		if (line != last && line == kFoeFainted) {
			++lines;
			keep(*play, device, "turn" + std::to_string(turns) + "-fainted");
		}
		last = line;
	}
	std::printf("battle_screen_test: trainer %u: %d turns, %d menus with a wrong HP, name or level, %d \"fainted\" lines, "
				"%d turns with the second one hurt\n", kTrainer, turns, wrong, lines, standing);
	PT_CHECK(g.wild().last == sim::wild::Outcome::Won && wrong == 0 && lines == 2 && standing > 0);
}

}  // namespace pt::battle_screen_test
