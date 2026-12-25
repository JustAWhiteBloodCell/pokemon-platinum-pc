// The time machine in play with the player's ROM (docs/design/time-machine.md): out of a battle to the field before it,
// and from there into the battle left behind.
#include "apps/time_machine_play.h"
#include "battle_screen.h"
#include "formats/save.h"
#include "rom_fixture.h"
#include "sim/new_game.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

using namespace pt;
using apps::TimePlay;
using battle_screen_test::press;
using input::Action;

namespace {

constexpr int kFieldSteps = 200, kMostBattleSteps = 20000;
constexpr std::uint64_t kStepNs = 1'000'000'000 / apps::kPlayStepsPerSecond;

// One step of play as the window makes it: the battle has it, or the field.
void step(apps::Game &g, apps::BattlePlay &battle, TimePlay &time, const input::Actions &pressed, std::int8_t dx = 0) {
	apps::StepInput in;
	in.pressed = pressed;
	time.record(in);
	// The clock only goes on, back in time too: a Fast HP bar runs by it.
	static std::uint64_t clock = 0;
	clock += kStepNs;
	if (battle.active(g)) {
		PT_CHECK(battle.step(g, pressed, clock));
		time.stepped(g, battle.atChoice());
	} else {
		g.pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
		PT_CHECK(g.step({.dx = dx}));
		time.stepped(g, true);
	}
}

// Confirms through the battle until it is over; the steps it took.
int fight(apps::Game &g, apps::BattlePlay &battle, TimePlay &time) {
	int steps = 0;
	for (; steps < kMostBattleSteps && battle.active(g); ++steps) {
		const bool asking = battle.screen() && battle.screen()->menu != apps::BattleMenu::None;
		step(g, battle, time, asking ? press({Action::Confirm}) : input::Actions{});
	}
	return steps;
}

void write(const std::string &path, const render::Picture &picture) {
	if (std::FILE *f = std::fopen(path.c_str(), "wb")) {
		std::fprintf(f, "P6 %u %u 255\n", picture.extent.width, picture.extent.height);
		for (std::size_t i = 0; i < picture.rgba.size(); i += render::kRgbaBytes) {
			std::fwrite(&picture.rgba[i], 1, 3, f);
		}
		std::fclose(f);
	}
}

// The chosen moment drawn on a software device, with the panel; into PT_TIME_PICTURES when that is set.
bool drawn(TimePlay &time, const render::Device &device, const rom::Image &image, const fs::Tree &tree,
		   const apps::PlayOptions &options, const std::string &name) {
	constexpr float kAspect = 4.0f / 3;
	auto renderer = render::Renderer::create(device, render::Settings::accurate());
	auto field = renderer ? apps::PlayDrawing::create(*renderer, image, tree, nullptr, options)
						  : std::unexpected(rom::Error{"no renderer"});
	PT_CHECK(renderer.has_value() && field.has_value());
	if (!renderer || !field || time.shown() == nullptr) {
		return false;
	}
	bool right = false;
	auto fight = time.battleScene(*renderer);
	auto scene = fight ? std::move(*fight) : (*field)->at(time.shown()->state(), kAspect, time.shown()->box());
	if (scene) {
		auto bare = renderer->render(*scene);
		auto paneled = renderer->render(time.over(*renderer, *scene));
		right = bare && paneled && bare->rgba != paneled->rgba;
		if (const char *folder = std::getenv("PT_TIME_PICTURES"); folder != nullptr && paneled) {
			write(std::string(folder) + "/" + name + ".ppm", *paneled);
		}
	}
	time.forget();
	return right;
}

void play(const rom::Image &image, const render::Device &device, const std::filesystem::path &data) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	options.party = {{.species = 387, .level = 6, .attack = 14, .defence = 13, .speed = 9, .spAttack = 11, .spDefence = 13,
					  .hp = 23, .maxHp = 23, .moves = {33, 110, 0, 0}, .pp = {35, 40, 0, 0}}};
	const fs::Tree tree(image);
	auto made = apps::Game::create(image, options);
	auto battle = apps::BattlePlay::create(image, tree);
	auto time = TimePlay::create(image, tree, data, options);
	PT_CHECK(made && battle && time);
	if (!made || !battle || !time) {
		return;
	}
	apps::Game &g = **made;
	for (int i = 0; i < kFieldSteps; ++i) {
		step(g, *battle, *time, {});
	}
	for (int i = 0; i < 60 && !battle->active(g); ++i) {
		step(g, *battle, *time, {}, 1);
	}
	PT_CHECK(battle->active(g));
	for (int i = 0; i < kMostBattleSteps && !battle->atChoice(); ++i) {
		step(g, *battle, *time, {});
	}
	const auto from = std::chrono::steady_clock::now();
	const auto inBattle = g.save();
	const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - from;
	const auto moments = time->machine().moments();
	PT_CHECK(moments.size() >= 4 && moments.back().place.battle && *moments.back().state == inBattle);

	// The screen opens at the newest moment, the battle's; the oldest is in the field.
	PT_CHECK(time->step(g, press({Action::Rewind})) == TimePlay::Did::Has && time->open());
	PT_CHECK(time->shown() != nullptr && time->shown()->save() == inBattle &&
			 drawn(*time, device, image, tree, options, "battle"));
	for (std::size_t i = 1; i < moments.size(); ++i) {
		PT_CHECK(time->step(g, press({Action::Left})) == TimePlay::Did::Has);
	}
	PT_CHECK(time->screen()->at == 0 && time->shown() != nullptr && time->shown()->save() == *moments.front().state);
	PT_CHECK(drawn(*time, device, image, tree, options, "field"));
	PT_CHECK(g.save() == inBattle);  // looking changes nothing
	PT_CHECK(time->step(g, press({Action::Confirm})) == TimePlay::Did::Went && !time->open());
	PT_CHECK(g.save() == *moments.front().state && !g.battle() && time->machine().step() == moments.front().step);
	std::printf("time_machine_play_test: %zu moments, %zu bytes in the field, %zu in a battle, saved in %.3f ms\n", moments.size(),
				moments.front().state->size(), inBattle.size(), took.count());

	// What was left behind is an incident with every moment, and its start as a battery save.
	const auto kept = apps::listIncidents(apps::incidentsFolder(data));
	PT_CHECK(kept.size() == 1);
	auto incident = kept.empty() ? std::unexpected(rom::Error{"no incident"}) : apps::readIncident(kept.front());
	PT_CHECK(incident && incident->moments.size() >= moments.size() && *incident->moments.back().moment.state == inBattle &&
			 incident->moments.back().whole);

	// Back into it, with the battle's screen made afresh as the window makes it: the battle goes on to its end.
	auto fresh = apps::BattlePlay::create(image, tree);
	PT_CHECK(fresh.has_value());
	(void)time->step(g, press({Action::Rewind}));
	(void)time->step(g, press({Action::Down}));
	PT_CHECK(time->screen() && time->screen()->source == 1 && !time->screen()->moments.empty());
	PT_CHECK(time->step(g, press({Action::Confirm})) == TimePlay::Did::Went);
	PT_CHECK(g.save() == inBattle && g.battle());
	if (!fresh || !g.battle()) {
		return;
	}
	fresh->resume();
	PT_CHECK(fresh->step(g, {}) && fresh->atChoice() && g.save() == inBattle);
	const int steps = fight(g, *fresh, *time);
	PT_CHECK(steps < kMostBattleSteps && !fresh->active(g) && g.wild().last == sim::wild::Outcome::Won);

	// With no folder nothing can be kept: the first confirm says so and stays, the second goes back.
	auto alone = TimePlay::create(image, tree, std::nullopt, options);
	PT_CHECK(alone.has_value());
	if (!alone) {
		return;
	}
	step(g, *fresh, *alone, {});
	const auto then = g.save();
	for (int i = 0; i < 5; ++i) {
		step(g, *fresh, *alone, {});
	}
	(void)alone->step(g, press({Action::Rewind}));
	PT_CHECK(alone->step(g, press({Action::Confirm})) == TimePlay::Did::Has && alone->open() && !alone->screen()->notice.empty());
	PT_CHECK(alone->shown() != nullptr && alone->shown()->save() == then);
	PT_CHECK(alone->step(g, press({Action::Confirm})) == TimePlay::Did::Went && g.save() == then);
}

// What play keeps by itself: after an error, once for the same one, and after a stop that was not its end.
void byItself(const rom::Image &image, const std::filesystem::path &data) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	const fs::Tree tree(image);
	const auto tables = sim::new_game::readRomTables(tree);
	constexpr std::uint16_t kLetterA = 0x12B;
	auto file = tables ? sim::new_game::newGameFile(*tables, {}, {.name = {kLetterA}}) : std::unexpected(tables.error());
	auto save = file ? formats::readSave(*file) : std::unexpected(file.error());
	PT_CHECK(save.has_value());
	if (!save) {
		return;
	}
	options.startSave = *save;  // what a save writes into: the player stands at the place above
	options.saveFile = *file;
	auto made = apps::Game::create(image, options);
	auto battle = apps::BattlePlay::create(image, tree);
	auto time = TimePlay::create(image, tree, data, options);
	PT_CHECK(made && battle && time);
	if (!made || !battle || !time) {
		return;
	}
	apps::Game &g = **made;
	const auto folder = apps::incidentsFolder(data);
	const auto steps = [&](int count) {
		for (int i = 0; i < count; ++i) {
			step(g, *battle, *time, {});
		}
	};
	time->wrong("before watch");
	steps(2);
	time->finishWriting();
	PT_CHECK(apps::listIncidents(folder).empty());

	time->watch(g);
	steps(90);
	time->wrong("the test's error");
	time->wrong("another at the same step");
	steps(1);
	const auto then = g.save();
	time->finishWriting();
	auto kept = apps::listIncidents(folder);
	PT_CHECK(kept.size() == 1 && apps::madeByPlay(kept.front()));
	auto incident = kept.empty() ? std::unexpected(rom::Error{"no incident"}) : apps::readIncident(kept.front());
	PT_CHECK(incident && incident->why == "an error: the test's error" && *incident->moments.back().moment.state == then);
	PT_CHECK(incident && !incident->romHash.empty() && incident->rulesHash == apps::hashFolder(g.rules()));
	const auto its = incident ? formats::readSave(incident->startSave) : std::unexpected(rom::Error{"none"});
	PT_CHECK(its && its->zone == 342);
	time->wrong("the test's error");
	steps(1);
	time->wrong("a third, too soon after the first");
	steps(1);
	time->finishWriting();
	PT_CHECK(apps::listIncidents(folder).size() == 1);

	// The program stops here, with no left(): the next one offers it, and nothing is pressed for that.
	steps(30);
	const std::uint64_t stopped = time->machine().step();
	time->finishWriting();
	time = TimePlay::create(image, tree, data, options);
	PT_CHECK(time.has_value());
	if (!time) {
		return;
	}
	time->watch(g);
	kept = apps::listIncidents(folder);
	PT_CHECK(kept.size() == 2);
	std::optional<apps::Incident> crashed;
	for (const auto &path : kept) {
		if (auto read = apps::readIncident(path); read && read->inputs.end() == stopped) {
			crashed = std::move(*read);
		}
	}
	PT_CHECK(crashed.has_value());
	PT_CHECK(time->step(g, {}) == TimePlay::Did::Has && time->open() && time->screen()->source != 0 && !time->screen()->notice.empty());
	PT_CHECK(crashed && time->shown() != nullptr && time->shown()->save() == *crashed->moments.back().moment.state);
	PT_CHECK(time->step(g, press({Action::Confirm})) == TimePlay::Did::Went);
	PT_CHECK(crashed && g.save() == *crashed->moments.back().moment.state);
	PT_CHECK(apps::listIncidents(folder).size() == 2);  // no step was played: nothing is left behind

	// Play that ends well leaves nothing to offer.
	steps(70);
	time->left();
	time = TimePlay::create(image, tree, data, options);
	PT_CHECK(time.has_value());
	if (time) {
		time->watch(g);
		PT_CHECK(time->step(g, {}) == TimePlay::Did::Nothing && apps::listIncidents(folder).size() == 2);
	}
}

}  // namespace

int main() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::puts("time_machine_play_test: PT_ROM not set, nothing to run");
		return 0;
	}
	auto image = rom::Image::load(path);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	PT_CHECK(image.has_value() && device.has_value());
	const auto data = std::filesystem::temp_directory_path() / "pt-time-machine-play-test";
	std::filesystem::remove_all(data);
	if (image && device) {
		play(*image, **device, data);
		byItself(*image, data / "by-itself");
	}
	std::filesystem::remove_all(data);
	return test::finish("time_machine_play_test");
}
