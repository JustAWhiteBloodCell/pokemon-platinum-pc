// pt_play's runs without a window (--bench and --picture), and its files.

#include <chrono>
#include <cstdio>
#include <fstream>
#include <optional>
#include <span>
#include <thread>

#include "apps/field_menu.h"
#include "apps/pt_play_parts.h"
#include "input/field_input.h"
#include "lua/rules.h"
#include "platform/pacing.h"

namespace pt::play {

bool writePpm(const std::string &path, const render::Picture &picture) {
	std::ofstream out(path, std::ios::binary);
	out << "P6\n" << picture.extent.width << " " << picture.extent.height << "\n255\n";
	for (std::size_t i = 0; i < picture.rgba.size(); i += 4) {
		out.write(reinterpret_cast<const char *>(&picture.rgba[i]), 3);
	}
	return static_cast<bool>(out);
}

std::vector<std::pair<std::filesystem::path, std::filesystem::file_time_type>> seen(const std::filesystem::path &folder) {
	std::vector<std::pair<std::filesystem::path, std::filesystem::file_time_type>> files;
	std::error_code error;
	for (std::filesystem::recursive_directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
		if (it->path().extension() == ".lua") {
			files.emplace_back(it->path(), it->last_write_time(error));
		}
	}
	std::ranges::sort(files);
	return files;
}

rom::Result<void> writeAtomically(const std::filesystem::path &path, std::span<const std::uint8_t> bytes) {
	if (path.empty()) {
		return std::unexpected(rom::Error{"no battery save to write into: start with --save"});
	}
	std::filesystem::path temporary = path;
	temporary += ".writing";
	{
		std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
		out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
		if (!out) {
			return std::unexpected(rom::Error{"cannot write " + temporary.string()});
		}
	}
	std::error_code e;
	std::filesystem::rename(temporary, path, e);
	if (e) {
		return std::unexpected(rom::Error{"cannot replace " + path.string() + ": " + e.message()});
	}
	return {};
}

namespace {

// --keys: `steps` steps with `keysAt`'s presses, each pressed on its first step and held to its last, the field menus
// stepped first as in play, printing the sounds and the cry they start, when 782's phrase screen and 299's autograph
// screen open and close, and the save's phrase and the autograph's record after. Returns the menus as they are then.
rom::Result<apps::FieldMenus> stepWithKeys(apps::Game &game, const fs::Tree &tree, const KeysAt &keysAt, std::uint64_t steps) {
	auto menus = apps::FieldMenus::create(tree);
	if (!menus) {
		return std::unexpected(menus.error());
	}
	std::vector<std::string> errors;
	bool open = false, signing = false;
	for (std::uint64_t step = 0; step < steps; ++step) {
		input::Actions pressed, held;
		for (const KeyAt &k : keysAt) {
			if (k.first == step) {
				pressed.set(static_cast<std::size_t>(k.action));
			}
			if (k.first <= step && step <= k.last) {
				held.set(static_cast<std::size_t>(k.action));
			}
		}
		if (apps::stepMenusInPlay(*menus, game, pressed, held, errors)) {
			const auto at = static_cast<unsigned long long>(step);
			for (const std::uint16_t sound : menus->sounds()) {
				std::printf("step %llu: sound 0x%X\n", at, sound);
			}
			if (const auto cry = menus->hallCry()) {
				std::printf("step %llu: the cry of species %u\n", at, *cry);
			}
		} else {
			using input::Action;
			const auto axis = [&](Action less, Action more) {
				return static_cast<std::int8_t>(input::has(held, more) - input::has(held, less));
			};
			const sim::FieldInput way{.dx = axis(Action::Left, Action::Right), .dz = axis(Action::Up, Action::Down)};
			if (auto stepped = game.step(way, input::has(pressed, Action::Confirm)); !stepped) {
				return std::unexpected(stepped.error());
			}
		}
		for (const std::string &e : std::exchange(errors, {})) {
			std::fprintf(stderr, "pt_play: %s\n", e.c_str());
		}
		if (menus->phrase().has_value() != open) {
			open = !open;
			std::printf("step %llu: the phrase screen %s\n", static_cast<unsigned long long>(step),
						open ? "opens" : "closes");
		}
		if (menus->autograph().has_value() != signing) {
			signing = !signing;
			std::printf("step %llu: the autograph screen %s\n", static_cast<unsigned long long>(step),
						signing ? "opens" : "closes");
		}
	}
	const auto &phrase = game.phrase().phrase;
	constexpr std::size_t kAutographRecord = 0x72;
	std::printf("phrase: kind %u, sentence %u, words %u %u; autograph record %u; scripts running: %zu\n", phrase[0],
				phrase[1], phrase[2], phrase[3], game.scripts().records[kAutographRecord],
				game.scripts().contexts.size());
	return menus;
}

}  // namespace

int runBench(const rom::Image &image, const fs::Tree &tree, cache::Store *cache, const Args &args, apps::Game &game) {
	const auto &api = args.api;
	const auto &settings = args.settings;
	const auto &options = args.options;
	const auto &surfShown = args.surfShown;
	const auto &software = args.software;
	const auto &loadNow = args.loadNow;
	const auto &frame = args.frame;
	const auto &benchSeconds = args.benchSeconds;
	const auto &pace = args.pace;
	apps::Tour tour;
	auto device = render::Device::create({api, software});
	if (!device) {
		return fail(device.error().message);
	}
	auto renderer = render::Renderer::create(**device, settings);
	if (!renderer) {
		return fail(renderer.error().message);
	}
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, cache, options);
	if (!drawing) {
		return fail(drawing.error().message);
	}
	(*drawing)->ahead = !loadNow;
	using Clock = std::chrono::steady_clock;
	const auto start = Clock::now();
	const auto until = start + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(benchSeconds));
	std::uint64_t steps = 0;
	std::size_t most = 0;
	// Play keeps its moments as in the window, so that the rate has their cost in it (time-machine.md).
	apps::TimeMachine machine;
	std::size_t stateBytes = 0, states = 0;
	Clock::duration inMoments{}, longestMoment{};
	// Where a step's time goes: the field's step, building the scene, the renderer's draw, the wait.
	Clock::duration inStep{}, inScene{}, inDraw{}, inWait{};
	while (Clock::now() < until) {
		for (std::uint64_t i = 0; i < frame; ++i, ++steps) {
			const auto t0 = Clock::now();
			if (auto stepped = game.step(tour.next(game.state())); !stepped) {
				return fail(stepped.error().message);
			}
			machine.record({});
			if (!args.noMoments && machine.due()) {
				const auto from = Clock::now();
				std::vector<std::uint8_t> state = game.save();
				stateBytes = std::max(stateBytes, state.size());
				machine.take(std::move(state), {game.state().zone, false, 0});
				const auto spent = Clock::now() - from;
				inMoments += spent;
				longestMoment = std::max(longestMoment, spent);
				++states;
			}
			const auto t1 = Clock::now();
			sim::FieldState shownState = game.state();
		if (surfShown) {
			shownState.ride = sim::Ride::Surf;
			shownState.frames = *surfShown;
		}
		auto scene = (*drawing)->at(shownState, kAspect, game.box());
			if (!scene) {
				return fail(scene.error().message);
			}
			const auto t2 = Clock::now();
			if (auto drawn = renderer->draw(*scene); !drawn) {
				return fail(drawn.error().message);
			}
			const auto t3 = Clock::now();
			inStep += t1 - t0;
			inScene += t2 - t1;
			inDraw += t3 - t2;
			most = std::max(most, (*drawing)->triangles());
		}
		// What a window's swap does: the picture before this one is waited for, not this one.
		const auto t4 = Clock::now();
		if (auto ended = renderer->endPicture(); !ended) {
			return fail(ended.error().message);
		}
		(*drawing)->pictureEnded();
		inWait += Clock::now() - t4;
		if (pace > 0) {
			// The measurement's own clock: the steps are not let ahead of the rate asked for.
			const auto due = start + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(
									 static_cast<double>(steps) * platform::Pacer::kCyclesPerStep / platform::Pacer::kClockHz / pace));
			std::this_thread::sleep_until(due);
		}
	}
	const double took = std::chrono::duration<double>(Clock::now() - start).count();
	const double rate = static_cast<double>(steps) / took;
	const auto perStep = [&](Clock::duration in) {
		return std::chrono::duration<double, std::milli>(in).count() / static_cast<double>(steps);
	};
	const sim::FieldState &s = game.state();
	std::printf("{\"device\": \"%s\", \"hardware\": %s, \"scale\": %u, \"layout\": \"one\", \"frame\": %llu, "
				"\"steps\": %llu, \"seconds\": %.3f, \"steps_per_second\": %.1f, \"ms_per_step\": %.4f, \"rules\": \"%s\", "
				"\"drawn\": true, \"reload_ms\": 0, \"zone\": %u, \"triangles\": %zu, \"loads\": %zu, \"stalls\": %zu, \"longest_stall_ms\": %.1f, \"longest_call_ms\": %.1f, \"people\": %zu, \"end\": [%u, %d, %d], "
				"\"moments\": {\"taken\": %zu, \"most_bytes\": %zu, \"ms_each\": %.4f, \"longest_ms\": %.4f}, "
				"\"ms_per_step_in\": {\"step\": %.4f, \"scene\": %.4f, \"draw\": %.4f, \"wait\": %.4f}}\n",
				(*device)->name().c_str(), (*device)->hardware() ? "true" : "false", settings.scale,
				static_cast<unsigned long long>(frame), static_cast<unsigned long long>(steps), took, rate, 1000 / rate,
				lua::Rules::engine(), options.zone, most, (*drawing)->loads(), (*drawing)->stalls(), (*drawing)->longestStallMs(), (*drawing)->longestCallMs(), game.state().people.size(), s.zone, s.x, s.z,
				states, stateBytes, std::chrono::duration<double, std::milli>(inMoments).count() / static_cast<double>(std::max<std::size_t>(states, 1)),
				std::chrono::duration<double, std::milli>(longestMoment).count(), perStep(inStep), perStep(inScene), perStep(inDraw), perStep(inWait));
	return 0;
}

int runPicture(const rom::Image &image, const fs::Tree &tree, cache::Store *cache, Args &args, apps::Game &game) {
	auto &api = args.api;
	auto &settings = args.settings;
	auto &options = args.options;
	auto &picture = args.picture;
	auto &breakShown = args.breakShown;
	auto &surfShown = args.surfShown;
	auto &breakLast = args.breakLast;
	auto &software = args.software;
	auto &talk = args.talk;
	auto &keysAt = args.keysAt;
	auto &quitAfter = args.quitAfter;
	apps::Tour tour;
	auto device = render::Device::create({api, software});
	if (!device) {
		return fail(device.error().message);
	}
	auto renderer = render::Renderer::create(**device, settings);
	if (!renderer) {
		return fail(renderer.error().message);
	}
	std::optional<apps::FieldMenus> menus;  // after the device, which must outlive the textures the menus keep
	if (!keysAt.empty()) {
		auto keyed = stepWithKeys(game, tree, keysAt, quitAfter);
		if (!keyed) {
			return fail(keyed.error().message);
		}
		menus.emplace(std::move(*keyed));
	}
	for (std::uint64_t step = 0; keysAt.empty() && step < quitAfter; ++step) {
		if (auto stepped = talk ? game.step({}, step == 0) : game.step(tour.next(game.state())); !stepped) {
			return fail(stepped.error().message);
		}
	}
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, cache, options);
	if (!drawing) {
		return fail(drawing.error().message);
	}
	// With a range of break frames, one picture each, its frame before the name's extension.
	const std::uint16_t first = breakShown ? breakShown->elapsed : 0, last = breakLast.value_or(first);
	for (std::uint16_t shown = first; shown <= last; ++shown) {
		if (breakShown) {
			breakShown->elapsed = shown;
		}
		(*drawing)->showBreak(breakShown);
		(*drawing)->showShake(game.scripts().personShake);
		(*drawing)->showLift(game.state().lift);
		(*drawing)->showSail(game.scripts().sail);
		(*drawing)->showGymModels(game.gymModels());
		(*drawing)->showFloating(game.floating());
		(*drawing)->showBackdrop(game.backdrop());
		(*drawing)->showPoison(game.poisonShake());
		(*drawing)->setBelow(game.zonesBelow());
		(*drawing)->showBadges(game.wild().badges);
		(*drawing)->showTrees(game.shakingTrees());
		(*drawing)->showSwitches(game.scripts().waterLevel, game.scripts().waterMove);
		(*drawing)->showGarden(game.garden().patches);
		(*drawing)->showWatering(game.scripts().watering);
		sim::FieldState shownState = game.state();
		if (surfShown) {
			shownState.ride = sim::Ride::Surf;
			shownState.frames = *surfShown;
		}
		// With --keys, what the menus show lies over the field, as in the window.
		std::span<const apps::PlayDrawing::Overlay> over;
		if (menus) {
			const apps::UseFade fade = game.useFade();
			auto overlays = menus->overlays(*renderer, game.scripts(), game.box(), fade.white, fade.black,
											sim::passageCover(shownState));
			if (!overlays) {
				return fail(overlays.error().message);
			}
			over = *overlays;
		}
		const bool board = menus && apps::FieldMenus::boardShown(game.scripts(), game.box());
		auto scene = (*drawing)->at(shownState, kAspect, board ? apps::MessageBox{} : game.box(), over);
		if (!scene) {
			return fail(scene.error().message);
		}
		auto drawn = renderer->render(*scene);
		if (!drawn) {
			return fail(drawn.error().message);
		}
		std::string path = picture;
		if (breakLast) {
			const std::size_t dot = path.rfind('.');
			path.insert(dot == std::string::npos ? path.size() : dot, "_" + std::to_string(shown));
		}
		if (!writePpm(path, *drawn)) {
			return fail("cannot write " + path);
		}
	}
	const sim::FieldState &s = game.state();
	std::printf("zone %u, tile %d,%d, %zu triangles\n", s.zone, s.x, s.z, (*drawing)->triangles());
	return 0;
}

}  // namespace pt::play
