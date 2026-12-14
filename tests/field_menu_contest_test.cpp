// 257's contest screen in play (docs/design/contest.md, The screens): the menus open it as 257 waits, the player
// plays Visual, the Dance's passes, Acting's turns and the results with the keys, and play plays the same stage from
// what the screen hands back.

#include <algorithm>
#include <string>

#include "field_menu.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace pt::field_menu_test {

namespace {

namespace sc = sim::contest;

apps::PlayOptions contestOptions() {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 117;
	options.contestScreen = true;
	sim::battle::Battler lead{.species = 387, .level = 10, .hp = 30, .maxHp = 30};
	lead.moves = {33, 45, 0, 0};
	options.party = {lead};
	options.scripts.fieldSeed = 0x1234;
	options.scripts.screen = script::Screen::ContestStage;
	script::ScriptState::Contest contest;
	contest.mode = 2;
	contest.entrants = {0, 2, 5};
	options.scripts.contest = contest;
	return options;
}

}  // namespace

void contestInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	auto game = apps::Game::create(image, contestOptions());
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	std::vector<std::string> errors;
	const auto press = [&](std::optional<input::Action> a) {
		input::Actions pressed;
		if (a) {
			pressed.set(static_cast<std::size_t>(*a));
		}
		return apps::stepMenusInPlay(*menus, **game, pressed, pressed, errors);
	};
	// With the screen, play waits for it: the stage is not played at once.
	PT_CHECK((*game)->step({}).has_value() && (*game)->scripts().screen == script::Screen::ContestStage);
	PT_CHECK(press(std::nullopt) && menus->contest() && menus->contest()->part() == apps::ContestPart::Visual);
	std::optional<sc::StageResult> seen;
	int turns = 0, passes = 0;
	for (int frames = 0; frames < 20000 && menus->contest(); ++frames) {
		const apps::ContestScreen &screen = *menus->contest();
		std::optional<input::Action> a;
		switch (screen.part()) {
		case apps::ContestPart::Dance:
			// A step every 30 frames, the direction going round.
			if (screen.passFrame() % 30 == 15) {
				constexpr std::array kWays{input::Action::Up, input::Action::Down, input::Action::Left, input::Action::Right};
				a = kWays[(screen.passFrame() / 30) % kWays.size()];
			}
			break;
		case apps::ContestPart::ActingMove:
			// The second move after the first, as the first may not be shown twice running.
			a = screen.moveSlot() == screen.stage().acting().turn % 2 ? input::Action::Confirm : input::Action::Down;
			if (screen.moveSlot() == 1 && screen.stage().acting().turn % 2 == 0) {
				a = input::Action::Up;
			}
			break;
		case apps::ContestPart::ActingJudge:
			a = screen.judge() < turns % 3   ? input::Action::Right
				: screen.judge() > turns % 3 ? input::Action::Left
											 : input::Action::Confirm;
			if (a == input::Action::Confirm) {
				++turns;
			}
			break;
		case apps::ContestPart::DanceSeen:
			++passes;
			a = input::Action::Confirm;
			break;
		case apps::ContestPart::Results:
			seen = screen.stage().result();
			a = input::Action::Confirm;
			break;
		default:
			a = input::Action::Confirm;
			break;
		}
		PT_CHECK(press(a));
	}
	PT_CHECK(errors.empty() && !menus->contest() && passes == 8 && turns == 4 && seen);
	for (const std::string &e : errors) {
		std::printf("contest in play: %s\n", e.c_str());
	}
	const auto &contest = (*game)->scripts().contest;
	PT_CHECK(contest && contest->places && seen && *contest->places == seen->places &&
			 !(*game)->scripts().screen);
	if (seen) {
		std::printf("field_menu_test: the contest by keys: totals %d %d %d %d, places %u %u %u %u\n", seen->totals[0],
					seen->totals[1], seen->totals[2], seen->totals[3], seen->places[0], seen->places[1], seen->places[2],
					seen->places[3]);
	}
}

}  // namespace pt::field_menu_test
