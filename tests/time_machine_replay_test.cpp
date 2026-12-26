// Incidents played again with the player's ROM (docs/design/time-machine.md, Finding the fix): a walk with a battle, the
// menus, a state loaded and play's own ways out of an error; a trainer's battle; a double battle; and the mart. Each is
// recorded as the window records it; then the inputs alone must give every moment again, from the first moment and from
// later ones. And what the screens remember, as bytes.
#include "apps/incident_replay.h"
#include "apps/menu_window.h"
#include "apps/time_machine_memory.h"
#include "apps/time_machine_play.h"
#include "rom_fixture.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <utility>

using namespace pt;
using input::Action;
using play::PlaySteps;

namespace {

constexpr int kMostSteps = 20000;

input::Actions only(Action a) { return input::Actions{}.set(static_cast<std::size_t>(a)); }

void memory() {
	apps::PlayMemory m;
	m.entry = apps::FieldEntry::Save;
	m.bag.pocket = 3;
	m.bag.places[3] = {2, 5};
	m.shop.pocket = 1;
	m.battleBag.places[7] = {9, 8};
	m.battle = apps::BattleCursors{1, 2, {.hits = 300, .half = true, .lastHalf = true}};
	m.panel = {true, 4, {apps::Roulette::Phase::Stopping, 0xABCD, 0x1234, 6}};
	const auto bytes = m.save();
	const auto read = apps::PlayMemory::load(bytes);
	PT_CHECK(read && *read == m);
	const auto fresh = apps::PlayMemory::load(apps::PlayMemory{}.save());
	PT_CHECK(fresh && *fresh == apps::PlayMemory{} && !fresh->battle);
	for (std::size_t n = 0; n < bytes.size(); ++n) {
		PT_CHECK(!apps::PlayMemory::load(std::span(bytes).first(n)));
		auto changed = bytes;
		changed[n] ^= 0xFF;
		const auto got = apps::PlayMemory::load(changed);
		PT_CHECK(!got || *got != m);
	}
}

apps::PlayOptions walkOptions() {
	apps::PlayOptions out;
	out.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	out.zone = 342;
	out.at = std::array<std::int32_t, 2>{115, 854};
	out.facing = sim::Facing::Right;
	out.party = {{.species = 387, .level = 6, .attack = 14, .defence = 13, .speed = 9, .spAttack = 11, .spDefence = 13,
				  .hp = 23, .maxHp = 23, .moves = {33, 110, 0, 0}, .pp = {35, 40, 0, 0}}};
	out.passages = out.playOn = out.contestScreen = out.evolutionScene = true;
	return out;
}

// Play as the window makes it, without the window.
struct Player {
	std::unique_ptr<apps::Game> game;
	std::unique_ptr<apps::TimePlay> time;
	std::optional<PlaySteps> steps;
	apps::StarterText text;
	std::uint8_t speed = 1;
	std::uint16_t drainMs = apps::kDrainMs;
	input::Pointer mouse;  // the next step's

	// `during`: what goes wrong within the step.
	void step(const input::Actions &pressed, const input::Actions &held = {}, const std::function<void()> &during = {}) {
		const apps::StepInput in{.held = held, .pressed = pressed, .pointer = std::exchange(mouse, {}),
								 .confirm = input::has(pressed, Action::Confirm),
								 .stoodStill = !steps->fieldHadStep(), .speed = speed, .drainMs = drainMs};
		time->record(in);
		const auto did = steps->step(*game, in, text);
		PT_CHECK(did.has_value());
		if (!did) {
			return;
		}
		if (during) {
			during();
		}
		time->stepped(*game, steps->whole(*game, *did), [&] { return steps->memory(*game); });
		steps->keepGood(*game);
	}
	void wait(int n) {
		for (int i = 0; i < n; ++i) {
			step({});
		}
	}
	// Up and down the grass until a wild Pokémon comes.
	void walkIntoBattle() {
		for (int i = 0; i < kMostSteps && !steps->battle->active(*game); ++i) {
			step({}, only(i / 60 % 2 == 0 ? Action::Right : Action::Left));
		}
		PT_CHECK(steps->battle->active(*game));
	}
	// A click at a pixel of the DS's picture.
	void click(int x, int y) {
		mouse = {std::array{(static_cast<float>(x) + 0.5f) / 256, (static_cast<float>(y) + 0.5f) / 192}, true, true, true};
		step({});
	}
	void untilChoice() {
		for (int i = 0; i < kMostSteps && steps->battle->active(*game) && !steps->battle->atChoice(); ++i) {
			step({});
		}
	}
};

std::optional<Player> begin(const rom::Image &image, const fs::Tree &tree, const std::filesystem::path &data,
							const apps::PlayOptions &options) {
	Player out;
	auto game = apps::Game::create(image, options);
	auto time = apps::TimePlay::create(image, tree, data, options);
	auto text = apps::readStarterText(tree);
	PT_CHECK(game && time && text);
	if (!game || !time || !text) {
		return std::nullopt;
	}
	out.game = std::move(*game);
	out.time = std::make_unique<apps::TimePlay>(std::move(*time));
	out.text = *text;
	auto steps = PlaySteps::create(image, tree, nullptr, {},
								   {.tell = [](const std::string &, play::WentOn) {},
									.write = [](std::span<const std::uint8_t>) { return rom::Result<void>{}; },
									.replaced = [g = out.game.get(), t = out.time.get()] { t->replaced(*g); }});
	PT_CHECK(steps.has_value());
	if (!steps) {
		return std::nullopt;
	}
	out.steps.emplace(std::move(*steps));
	return out;
}

// What the player keeps now from the time machine's screen.
rom::Result<apps::Incident> incidentOf(Player &p, const std::filesystem::path &data) {
	(void)p.time->step(*p.game, only(Action::Rewind));
	(void)p.time->step(*p.game, only(Action::Item));
	const auto incidents = apps::listIncidents(apps::incidentsFolder(data));
	return incidents.empty() ? std::unexpected(rom::Error{"no incident"}) : apps::readIncident(incidents.front());
}

// The walk, and all that a record must hold. Its incident.
rom::Result<apps::Incident> recorded(const rom::Image &image, const fs::Tree &tree, const std::filesystem::path &data) {
	auto made = begin(image, tree, data, walkOptions());
	if (!made) {
		return std::unexpected(rom::Error{"no game"});
	}
	Player &p = *made;
	p.wait(90);
	const auto quick = p.game->save();
	// The first battle: the second move by the cursor, which the next turn's menu keeps. Its bars drain at three rates.
	p.walkIntoBattle();
	p.untilChoice();
	p.step(only(Action::Confirm));
	p.step(only(Action::Right));
	p.step(only(Action::Confirm));
	p.untilChoice();
	const bool kept = p.steps->battle->screen() && p.steps->battle->screen()->move == 1;
	PT_CHECK(kept);
	p.wait(70);  // a moment at this choice
	p.speed = 4;
	p.step(only(Action::Confirm));
	p.step(only(Action::Confirm));
	p.untilChoice();
	p.drainMs = 0;
	for (int i = 0; i < kMostSteps && p.steps->battle->active(*p.game); ++i) {
		const auto &screen = p.steps->battle->screen();
		const bool asks = screen && screen->menu != apps::BattleMenu::None;
		p.step(!asks ? input::Actions{} : screen->menu == apps::BattleMenu::Moves && screen->move == 1 ? only(Action::Left)
																									 : only(Action::Confirm));
	}
	PT_CHECK(!p.steps->battle->active(*p.game));
	p.speed = 1;
	p.drainMs = 40;
	p.wait(120);
	// The field menu, whose cursor starts next time where it was.
	p.step(only(Action::Menu));
	PT_CHECK(p.steps->menus.menu().has_value());
	p.step(only(Action::Down));
	p.step(only(Action::Confirm));
	p.wait(30);
	for (int i = 0; i < 600 && !p.steps->fieldHadStep(); ++i) {
		p.step(i % 20 == 0 ? only(Action::Cancel) : input::Actions{});
	}
	PT_CHECK(p.steps->fieldHadStep() && p.steps->menus.memory().first != apps::FieldEntry::Pokemon);
	p.wait(120);
	// SAVE from the menu, and the mouse alone in its script: clicks turn the message's pages, then one takes NO.
	p.step(only(Action::Menu));
	for (int i = 0; i < 10 && p.steps->menus.menu() &&
					p.steps->menus.menu()->entries[p.steps->menus.menu()->cursor] != apps::FieldEntry::Save; ++i) {
		p.step(only(Action::Down));
	}
	p.step(only(Action::Confirm));
	const auto asks = [&] { return p.game->scripts().choice.has_value(); };
	for (int i = 0; i < 600 && !asks(); ++i) {
		i % 30 == 29 ? p.click(100, 170) : p.step({});
	}
	PT_CHECK(asks() && p.game->scripts().choice == 0);
	p.click(apps::kYesNoAt[0] + 20, apps::kYesNoAt[1] + 8 + 16 + 3);
	p.wait(5);
	PT_CHECK(!asks());
	for (int i = 0; i < 600 && !p.game->scripts().contexts.empty(); ++i) {
		i % 30 == 29 ? p.click(100, 170) : p.step({});
	}
	PT_CHECK(p.game->scripts().contexts.empty());
	p.wait(120);
	// F9 between two steps; an error within a step; a battle left after its picture failed.
	PT_CHECK(p.game->load(quick));
	p.steps->replaced(*p.game);
	p.wait(100);
	p.step({}, only(Action::Left));
	p.wait(30);
	p.step({}, {}, [&] { p.steps->goBack(*p.game, "an error the test makes"); });
	p.wait(70);
	p.walkIntoBattle();
	p.untilChoice();
	p.wait(10);
	p.steps->leaveBattle(*p.game, "an error the test makes");
	PT_CHECK(!p.steps->battle->active(*p.game));
	p.wait(130);
	PT_CHECK(p.time->machine().replacements().size() == 3);
	return incidentOf(p, data);
}

// Plays it from the moment at `from`, in a game and screens of its own; the replay, done.
std::optional<play::Replay> replayed(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &options,
									 const apps::Incident &incident, std::uint64_t from) {
	auto game = apps::Game::create(image, options);
	auto text = apps::readStarterText(tree);
	auto steps = PlaySteps::create(image, tree, nullptr, {},
								   {.tell = [](const std::string &, play::WentOn) {},
									.write = [](std::span<const std::uint8_t>) { return rom::Result<void>{}; },
									.replaced = [] {}});
	PT_CHECK(game && text && steps);
	if (!game || !text || !steps) {
		return std::nullopt;
	}
	play::Replay replay(incident);
	PT_CHECK(replay.start(**game, *steps, from) && replay.exact());
	while (!replay.done() && !replay.difference()) {
		if (!steps->step(**game, *replay.input(), *text) || !replay.stepped(**game, *steps)) {
			PT_CHECK(false);
			return std::nullopt;
		}
	}
	return replay;
}

// From the first moment, from each in a battle, and from every eighth, every later moment is the same.
void sameFrom(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &options, const apps::Incident &incident,
			  const char *name) {
	const auto &moments = incident.moments;
	std::size_t starts = 0;
	for (std::size_t i = 0; i + 1 < moments.size(); ++i) {
		if (i % 8 != 0 && !moments[i].moment.place.battle) {
			continue;
		}
		++starts;
		const auto replay = replayed(image, tree, options, incident, moments[i].moment.step);
		PT_CHECK(replay && !replay->forgot() && !replay->difference() && replay->same() == moments.size() - 1 - i);
		if (replay && replay->difference()) {
			std::printf("%s: from step %llu%s: differs at %llu, byte %zu\n", name, static_cast<unsigned long long>(moments[i].moment.step),
						moments[i].moment.place.battle ? " in battle" : "",
						static_cast<unsigned long long>(replay->difference()->step), replay->difference()->at);
		}
	}
	std::printf("time_machine_replay_test: %s: %zu moments over %llu steps, the same from %zu of them\n", name, moments.size(),
				static_cast<unsigned long long>(incident.inputs.end() - incident.inputs.first()), starts);
}

// Whether a replay from some moment goes wrong when the moments do not hold what the screens remember.
bool forgettingShows(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &options, apps::Incident incident) {
	for (std::size_t i = 0; i + 1 < incident.moments.size(); ++i) {
		incident.moments[i].moment.memory.clear();
		const auto forgetful = replayed(image, tree, options, incident, incident.moments[i].moment.step);
		PT_CHECK(forgetful && forgetful->forgot());
		if (forgetful && forgetful->difference()) {
			return true;
		}
	}
	return false;
}

apps::PlayOptions battleOptions(std::uint16_t trainer) {
	apps::PlayOptions out = walkOptions();
	const sim::battle::Battler strong{.species = 387, .level = 40, .attack = 90, .defence = 200, .speed = 90, .spAttack = 60,
									  .spDefence = 200, .hp = 300, .maxHp = 300, .moves = {33, 110, 0, 0}, .pp = {35, 40, 0, 0}};
	out.party = {strong, strong, strong};
	out.scripts.battle = script::BattleRequest{.enemy1 = trainer};
	return out;
}

// The battle to its end. At the first turns' choices the cursor rests on another command for a moment, and in turn the
// first and the second move are taken. `played` turns came before.
void fight(Player &p, int played = 0) {
	constexpr int kSlowTurns = 6, kIdle = 40;
	int turns = 0, idle = 0;
	for (int i = 0; i < kMostSteps && p.steps->battle->active(*p.game); ++i) {
		const auto &one = p.steps->battle->screen();
		const auto &two = p.steps->battle->doubleScreen();
		const apps::BattleMenu menu = one ? one->menu : two ? two->menu : apps::BattleMenu::None;
		if (p.steps->battle->atChoice() && turns < kSlowTurns) {
			p.step(only(Action::Right));
			p.wait(70);
			p.step(only(Action::Left));
			p.step(only(Action::Confirm));
			if (++turns % 2 == 0) {
				p.step(only(Action::Right));
			}
			p.step(only(Action::Confirm));
		} else if (menu == apps::BattleMenu::Question && one && one->answerCursor == 0) {
			p.step(only(Action::Down));  // no other member
		} else if (menu == apps::BattleMenu::Members) {
			p.step(only(Action::Down));  // the third member: the first has fallen, the second is out
			p.step(only(Action::Confirm));
		} else if (menu != apps::BattleMenu::None) {
			p.step(only(Action::Confirm));
		} else {
			p.step(++idle % kIdle == 0 ? only(Action::Confirm) : input::Actions{});
		}
	}
	PT_CHECK(played + turns > 1);
	PT_CHECK(!p.steps->battle->active(*p.game));
	PT_CHECK(p.game->wild().last == sim::wild::Outcome::Won);
	p.wait(130);
}

// The window after TimePlay::Did::Went: every screen beside the game is made afresh.
bool afresh(Player &p, const rom::Image &image, const fs::Tree &tree) {
	auto steps = PlaySteps::create(image, tree, nullptr, {},
								   {.tell = [](const std::string &, play::WentOn) {},
									.write = [](std::span<const std::uint8_t>) { return rom::Result<void>{}; },
									.replaced = [] {}});
	PT_CHECK(steps.has_value());
	if (!steps) {
		return false;
	}
	p.steps.emplace(std::move(*steps));
	p.steps->resume(*p.game);
	if (const auto memory = p.time->takeMemory(); !memory.empty()) {
		PT_CHECK(p.steps->remember(*p.game, memory));
	}
	return true;
}

// The time machine's screen while a battle starts, `into` steps after it began: cancel goes on with the start, confirm
// goes to the field before it. What was left behind offers that field too: play cannot start from the middle of a start.
void whileItStarts(const rom::Image &image, const fs::Tree &tree, const std::filesystem::path &data, int into) {
	using Did = apps::TimePlay::Did;
	auto p = begin(image, tree, data, walkOptions());
	if (!p) {
		return;
	}
	p->wait(120);
	p->walkIntoBattle();
	p->wait(into);
	PT_CHECK(p->steps->battle->active(*p->game) && !p->steps->battle->atChoice());
	const auto starting = p->game->save();
	PT_CHECK(p->time->step(*p->game, only(Action::Rewind)) == Did::Has && p->time->open());
	(void)p->time->step(*p->game, only(Action::Cancel));
	PT_CHECK(!p->time->open() && p->game->save() == starting && p->steps->battle->active(*p->game));
	p->step({});

	(void)p->time->step(*p->game, only(Action::Rewind));
	const auto moment = p->time->machine().moments().back();
	PT_CHECK(!moment.place.battle && p->time->step(*p->game, only(Action::Confirm)) == Did::Went);
	if (!afresh(*p, image, tree)) {
		return;
	}
	PT_CHECK(p->game->save() == *moment.state && !p->steps->battle->active(*p->game));
	p->walkIntoBattle();
	p->untilChoice();
	PT_CHECK(p->steps->battle->atChoice() && p->steps->battle->screen() && p->steps->battle->screen()->beats.empty());

	(void)p->time->step(*p->game, only(Action::Rewind));
	(void)p->time->step(*p->game, only(Action::Down));
	PT_CHECK(p->time->screen() && p->time->screen()->source == 1);
	PT_CHECK(p->time->step(*p->game, only(Action::Confirm)) == Did::Went);
	if (!afresh(*p, image, tree)) {
		return;
	}
	PT_CHECK(p->game->save() == *moment.state && !p->steps->battle->active(*p->game));
	p->walkIntoBattle();
	p->untilChoice();
	fight(*p);
}

// The first trainer of a single battle with a line for the first hit: it is said once, which only the screen knows.
void trainersBattle(const rom::Image &image, const fs::Tree &tree, const std::filesystem::path &data) {
	constexpr std::uint16_t kTrainers = 928;
	auto any = apps::Game::create(image, walkOptions());
	PT_CHECK(any.has_value());
	for (std::uint16_t t = 1; any && t < kTrainers; ++t) {
		if (!(*any)->trainerLine(t, std::to_underlying(apps::TrainerSays::HitOnce))) {
			continue;
		}
		const apps::PlayOptions options = battleOptions(t);
		auto p = begin(image, tree, data, options);
		if (!p) {
			return;
		}
		p->step({});
		if (!p->game->battle()) {
			continue;
		}
		fight(*p);
		const auto incident = incidentOf(*p, data);
		PT_CHECK(incident.has_value());
		if (incident) {
			sameFrom(image, tree, options, *incident, ("trainer " + std::to_string(t)).c_str());
			PT_CHECK(forgettingShows(image, tree, options, *incident));
		}
		return;
	}
	PT_CHECK(false);  // no such trainer
}

void doubleBattle(const rom::Image &image, const fs::Tree &tree, const std::filesystem::path &data) {
	constexpr std::uint16_t kDoubleTrainer = 112;
	apps::PlayOptions options = battleOptions(kDoubleTrainer);
	options.party[0].hp = 1;  // a member comes in for it
	for (auto &member : options.party) {
		member.attack = 5;  // so the battle takes more than a turn
	}
	auto p = begin(image, tree, data, options);
	if (!p) {
		return;
	}
	p->step({});
	PT_CHECK(p->game->doubles().has_value());
	fight(*p);
	const auto incident = incidentOf(*p, data);
	PT_CHECK(incident.has_value());
	if (incident) {
		sameFrom(image, tree, options, *incident, "a double battle");
		PT_CHECK(forgettingShows(image, tree, options, *incident));
	}
}

// The first turn of a double battle switches battler 0 for the third member, by the buttons: the record holds no choice, and
// a replay over the switch comes to the same state.
void doubleSwitch(const rom::Image &image, const fs::Tree &tree, const std::filesystem::path &data) {
	constexpr std::uint16_t kDoubleTrainer = 112;
	const apps::PlayOptions options = battleOptions(kDoubleTrainer);
	auto p = begin(image, tree, data, options);
	if (!p) {
		return;
	}
	p->step({});
	p->untilChoice();
	const auto &screen = p->steps->battle->doubleScreen();
	PT_CHECK(p->steps->battle->atChoice() && screen.has_value());
	if (!screen) {
		return;
	}
	p->wait(70);  // a moment at this choice
	p->step(only(Action::Down));
	p->step(only(Action::Confirm));
	PT_CHECK(screen->menu == apps::BattleMenu::Members);
	p->step(only(Action::Down));  // the third member
	p->step(only(Action::Confirm));
	PT_CHECK(screen->menu == apps::BattleMenu::Commands && screen->asking == 2);
	for (int i = 0; i < 3 && p->game->doubles() && p->game->wild().doublesMembers[0] == 0; ++i) {
		p->step(only(Action::Confirm));  // Fight, its first move, the foe
	}
	PT_CHECK(p->game->doubles() && p->game->wild().doublesMembers[0] == 2);
	p->untilChoice();
	p->wait(70);
	fight(*p, 1);
	const auto incident = incidentOf(*p, data);
	PT_CHECK(incident.has_value());
	if (incident) {
		sameFrom(image, tree, options, *incident, "a switch in a double battle");
	}
}

// The mart twice, the second time by a state loaded: SELL opens where the bag's list stood, on the second item.
void mart(const rom::Image &image, const fs::Tree &tree, const std::filesystem::path &data) {
	constexpr std::uint16_t kEscapeRope = 78, kRepel = 79;
	apps::PlayOptions options = walkOptions();
	options.bag[static_cast<std::size_t>(formats::Pocket::items)] = {{kEscapeRope, 1}, {kRepel, 1}};
	options.scripts.shop = script::Shop{.byBadges = true};
	auto p = begin(image, tree, data, options);
	if (!p) {
		return;
	}
	const auto atTheMart = p->game->save();
	const auto leave = [&] {
		for (int i = 0; i < 20 && p->game->scripts().shop; ++i) {
			p->step(only(Action::Cancel));
		}
		PT_CHECK(!p->game->scripts().shop);
		p->wait(130);
	};
	const auto press = [&](std::initializer_list<Action> keys) {
		for (const Action a : keys) {
			p->step(only(a));
		}
	};
	press({Action::Down, Action::Confirm, Action::Down, Action::Cancel});
	leave();
	PT_CHECK(p->game->load(atTheMart));
	p->steps->replaced(*p->game);
	press({Action::Down, Action::Confirm, Action::Confirm, Action::Confirm, Action::Confirm});
	const auto &items = p->game->wild().bag[static_cast<std::size_t>(formats::Pocket::items)];
	PT_CHECK(items.size() == 1 && items[0].item == kEscapeRope && p->game->wild().money > 0);
	leave();
	const auto incident = incidentOf(*p, data);
	PT_CHECK(incident.has_value());
	if (incident) {
		sameFrom(image, tree, options, *incident, "the mart");
		PT_CHECK(forgettingShows(image, tree, options, *incident));
	}
}

void playAgain(const rom::Image &image, const std::filesystem::path &data) {
	const fs::Tree tree(image);
	auto made = recorded(image, tree, data);
	PT_CHECK(made.has_value());
	if (!made) {
		std::printf("%s\n", made.error().message.c_str());
		return;
	}
	const apps::Incident &incident = *made;
	const apps::PlayOptions options = walkOptions();
	sameFrom(image, tree, options, incident, "a walk");

	// It can tell: without the states that replaced play's, and with one step's input changed.
	apps::Incident less = incident;
	less.replaced.clear();
	const auto without = replayed(image, tree, options, less, 0);
	PT_CHECK(without && without->difference() && !incident.replaced.empty() &&
			 without->difference()->step >= incident.replaced.front().step);
	apps::Incident other = incident;
	other.inputs.startAt(incident.inputs.first());
	for (std::uint64_t n = incident.inputs.first(); n < incident.inputs.end(); ++n) {
		apps::StepInput in = *incident.inputs.at(n);
		if (n == incident.inputs.first() + 40) {
			in.held = only(Action::Right);
		}
		other.inputs.push(in);
	}
	const auto changed = replayed(image, tree, options, other, 0);
	PT_CHECK(changed && changed->difference() && changed->difference()->step > incident.inputs.first() + 40);

	PT_CHECK(forgettingShows(image, tree, options, incident));

	// A state of another version, and no battery save to start from.
	apps::Incident old = incident;
	old.moments.front().moment.state = std::make_shared<const std::vector<std::uint8_t>>(100, std::uint8_t{0xFF});
	auto game = apps::Game::create(image, options);
	auto steps = PlaySteps::create(image, tree, nullptr, {}, {});
	PT_CHECK(game && steps);
	if (game && steps) {
		PT_CHECK(!play::Replay(old).start(**game, *steps));
		old.startSave = {1};  // the caller has made the game from it
		play::Replay inexact(old);
		PT_CHECK(inexact.start(**game, *steps) && !inexact.exact() && inexact.step() == incident.inputs.first());
	}
}

}  // namespace

int main() {
	memory();
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::puts("time_machine_replay_test: PT_ROM not set, only the bytes were tested");
		return test::finish("time_machine_replay_test");
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	const auto data = std::filesystem::temp_directory_path() / "pt-time-machine-replay-test";
	std::filesystem::remove_all(data);
	if (image) {
		const fs::Tree tree(*image);
		playAgain(*image, data / "walk");
		whileItStarts(*image, tree, data / "way-in", 30);
		whileItStarts(*image, tree, data / "opening", 230);
		trainersBattle(*image, tree, data / "trainer");
		doubleBattle(*image, tree, data / "double");
		doubleSwitch(*image, tree, data / "double-switch");
		mart(*image, tree, data / "mart");
	}
	std::filesystem::remove_all(data);
	return test::finish("time_machine_replay_test");
}
