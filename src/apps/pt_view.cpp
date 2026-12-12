// Opens the window and shows the stand-in simulation, the test pattern, paced at one DS frame a step.
//
// usage: pt_view [--api vulkan|opengl] [--speed N] [--steps N] [--mode accurate|enhanced] [--layout one|both]
//                [--rules FOLDER] [--save-at N]
//   --steps N       quits after N steps, for a quick look
//   --rules FOLDER  steps by the rules in Lua there (docs/design/scripting.md), and reloads them when a file changes:
//                   the last saved state is loaded with them, so the change shows from the same moment
//   --save-at N     saves the state at step N, as F5 does
// Controls are the player's bindings (docs/design/controls.md; pt_controls changes them). By default: arrows, WASD, a
// gamepad's pad or left stick move the triangle (the pattern's input); [ and ] lower and raise the speed, 1x to 10x;
// F2 shows one screen or both; F3 switches Accurate and Enhanced; F5 saves the pattern's state in memory and F9 reloads
// the rules, if any, and loads that state; Escape quits.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "apps/pattern_rules.h"
#include "platform/pacing.h"
#include "input/controls.h"
#include "platform/window.h"
#include "user/directories.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_view: %s\n", message.c_str());
	return 1;
}

// A renderer and what it made, which go before it.
struct Drawing {
	render::Renderer renderer;
	std::optional<render::Texture> checker;
};

std::expected<Drawing, render::Error> makeDrawing(const render::Device &device, const render::Settings &settings) {
	auto renderer = render::Renderer::create(device, settings);
	if (!renderer) {
		return std::unexpected(renderer.error());
	}
	Drawing drawing{std::move(*renderer), std::nullopt};
	auto checker = drawing.renderer.makeTexture(apps::PatternView::checker(), {});
	if (!checker) {
		return std::unexpected(checker.error());
	}
	drawing.checker = std::move(*checker);
	return drawing;
}

// The rules' files as last seen: a change to any of them, or one more or less, is a reason to reload.
struct Seen {
	std::vector<std::pair<std::filesystem::path, std::filesystem::file_time_type>> files;
	bool operator==(const Seen &) const = default;

	static Seen of(const std::filesystem::path &folder) {
		Seen seen;
		std::error_code error;
		for (std::filesystem::recursive_directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
			if (it->path().extension() == ".lua") {
				seen.files.emplace_back(it->path(), it->last_write_time(error));
			}
		}
		std::ranges::sort(seen.files);
		return seen;
	}
	// When the newest file was written, by the file system's clock.
	std::filesystem::file_time_type newest() const {
		std::filesystem::file_time_type latest = std::filesystem::file_time_type::min();
		for (const auto &file : files) {
			latest = std::max(latest, file.second);
		}
		return latest;
	}
};

}  // namespace

int main(int argc, char **argv) {
	render::Api api = render::Api::Automatic;
	render::Settings settings = render::Settings::accurate();
	int speed = 1;
	std::uint64_t quitAfter = 0, saveAt = 0;
	std::optional<std::filesystem::path> folder;
	for (int i = 1; i + 1 < argc; i += 2) {
		const std::string_view arg = argv[i], value = argv[i + 1];
		if (arg == "--api") {
			api = value == "opengl" ? render::Api::OpenGl : render::Api::Vulkan;
		} else if (arg == "--speed") {
			speed = std::atoi(argv[i + 1]);
		} else if (arg == "--mode") {
			const render::Layout layout = settings.layout;
			settings = value == "enhanced" ? render::Settings::enhanced() : render::Settings::accurate();
			settings.layout = layout;
		} else if (arg == "--layout") {
			settings.layout = value == "both" ? render::Layout::Both : render::Layout::One;
		} else if (arg == "--rules") {
			folder = std::filesystem::path(value);
		} else if (arg == "--save-at") {
			saveAt = std::strtoull(argv[i + 1], nullptr, 10);
		} else if (arg == "--steps") {
			quitAfter = std::strtoull(argv[i + 1], nullptr, 10);
		} else {
			return fail("unknown argument: " + std::string(arg));
		}
	}
	if (argc % 2 == 0) {
		return fail("an argument without its value");
	}
	auto window = platform::Window::create("pokemon-platinum-pc", {1024, 768}, api);
	if (!window) {
		return fail(window.error().message);
	}
	auto drawing = makeDrawing((*window)->device(), settings);
	if (!drawing) {
		return fail(drawing.error().message);
	}
	apps::PatternState state;
	apps::PatternView view;
	std::optional<apps::PatternRules> rules;
	Seen seen;
	if (folder) {
		seen = Seen::of(*folder);
		auto loaded = apps::PatternRules::load(*folder);
		if (!loaded) {
			return fail(loaded.error().message);
		}
		rules = std::move(*loaded);
	}
	bool broken = false;  // the rules failed a step: nothing runs until they are fixed
	std::uint64_t lastLook = platform::Window::now();
	// After a reload, to say how long from the file's change to the picture that shows it.
	std::optional<std::filesystem::file_time_type> edited;
	platform::Pacer pacer(platform::Window::now(), speed);
	// What the title says, measured over half a second.
	std::uint64_t shownSince = platform::Window::now(), stepsSince = 0, picturesSince = 0;
	const std::uint64_t started = shownSince;
	std::vector<std::uint8_t> saved;  // F5, or --save-at
	// Rules again from the files, and the saved state with them. A failure keeps what ran before.
	const auto reload = [&] {
		const auto began = std::chrono::steady_clock::now();
		if (folder) {
			auto loaded = apps::PatternRules::load(*folder);
			if (!loaded) {
				std::fprintf(stderr, "pt_view: rules kept as they were: %s\n", loaded.error().message.c_str());
				return;
			}
			rules = std::move(*loaded);
			broken = false;
		}
		if (!saved.empty()) {
			if (auto loaded = apps::load(saved)) {
				state = *loaded;
			}
		}
		std::fprintf(stderr, "pt_view: reloaded%s in %.1f ms\n", saved.empty() ? "" : " with the saved state",
					 std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
	};
	std::uint64_t steps = 0;          // run here, whatever F9 loads
	// The player's bindings; a file that does not parse is reported and the defaults used, so no one is locked out.
	input::Bindings bindings = input::Bindings::defaults();
	if (const auto config = user::configDirectory(user::processEnvironment())) {
		if (auto loaded = input::loadBindings(input::bindingsPath(*config))) {
			bindings = std::move(*loaded);
		} else {
			std::fprintf(stderr, "pt_view: default controls used: %s\n", loaded.error().message.c_str());
		}
	}
	input::Controls controls(std::move(bindings));
	std::uint64_t pictures = 0;
	for (bool running = true; running;) {
		for (const platform::Event &event : (*window)->events()) {
			if (event.kind == platform::Event::Kind::Quit) {
				running = false;
			} else if (event.kind == platform::Event::Kind::FocusLost) {
				controls.releaseAll();
			} else if (const auto change = platform::change(event)) {
				controls.apply(*change);
			}
		}
		const input::Actions pressed = controls.takePressed();
		using input::Action;
		if (input::has(pressed, Action::Quit)) {
			running = false;
		}
		if (input::has(pressed, Action::Fullscreen)) {
			(*window)->toggleFullscreen();
		}
		if (input::has(pressed, Action::Faster) || input::has(pressed, Action::Slower)) {
			pacer.setSpeed(pacer.speed() + (input::has(pressed, Action::Faster) ? 1 : 0) - (input::has(pressed, Action::Slower) ? 1 : 0),
							platform::Window::now());
		}
		if (input::has(pressed, Action::Save)) {
			saved = apps::save(state);
		}
		if (input::has(pressed, Action::Load)) {
			reload();
		}
		if (input::has(pressed, Action::Screens) || input::has(pressed, Action::Mode)) {
			// Render settings only: the pattern goes on as it was.
			if (input::has(pressed, Action::Screens)) {
				settings.layout = settings.layout == render::Layout::One ? render::Layout::Both : render::Layout::One;
			}
			if (input::has(pressed, Action::Mode)) {
				const render::Layout layout = settings.layout;
				settings = settings.scale == 1 ? render::Settings::enhanced() : render::Settings::accurate();
				settings.layout = layout;
			}
			drawing = std::unexpected(render::Error{"replaced"});  // the old one goes first
			drawing = makeDrawing((*window)->device(), settings);
			if (!drawing) {
				return fail(drawing.error().message);
			}
		}
		if (folder && platform::Window::now() - lastLook >= 250'000'000) {
			lastLook = platform::Window::now();
			if (Seen now = Seen::of(*folder); now != seen) {
				seen = std::move(now);
				reload();
				edited = seen.newest();
			}
		}
		// Every step is drawn, however many there are for this picture (R1).
		const std::uint64_t due = broken ? 0 : pacer.due(platform::Window::now());
		const input::Actions held = controls.held();
		const auto axis = [&](Action less, Action more) {
			return (input::has(held, more) ? 1 : 0) - (input::has(held, less) ? 1 : 0);
		};
		const apps::PatternInput input{axis(Action::Left, Action::Right), axis(Action::Up, Action::Down)};
		for (std::uint64_t i = 0; i < due && running; ++i) {
			if (rules) {
				auto next = rules->step(state, input);
				if (!next) {
					std::fprintf(stderr, "pt_view: the rules failed; fix them and save: %s\n", next.error().message.c_str());
					broken = true;
					break;
				}
				state = *next;
			} else {
				state = apps::step(state, input);
			}
			if (saveAt != 0 && state.steps == saveAt) {
				saved = apps::save(state);
			}
			if (auto drawn = drawing->renderer.draw(view.scene(state, *drawing->checker)); !drawn) {
				return fail(drawn.error().message);
			}
			++steps;
			running = quitAfter == 0 || steps < quitAfter;
		}
		stepsSince += due;
		if (auto shown = (*window)->present(drawing->renderer); !shown) {
			return fail(shown.error().message);
		}
		++picturesSince;
		++pictures;
		if (edited) {
			std::fprintf(stderr, "pt_view: %.0f ms from the change of the file to the picture\n",
						 std::chrono::duration<double, std::milli>(std::filesystem::file_time_type::clock::now() - *edited).count());
			edited.reset();
		}
		const std::uint64_t now = platform::Window::now();
		if (now - shownSince >= 500'000'000) {
			const double seconds = static_cast<double>(now - shownSince) / 1e9;
			char title[256];
			std::snprintf(title, sizeof title, "pokemon-platinum-pc test pattern  %s  %dx  %.0f steps/s  %.0f fps  %s  %s  %s",
						  (*window)->device().name().c_str(), pacer.speed(), static_cast<double>(stepsSince) / seconds,
						  static_cast<double>(picturesSince) / seconds,
						  settings.scale == 1 ? "Accurate" : "Enhanced",
						  settings.layout == render::Layout::Both ? "both screens" : "one screen",
						  !rules ? "C++ step" : broken ? "rules FAILED" : lua::Rules::engine());
			(*window)->setTitle(title);
			shownSince = now;
			stepsSince = picturesSince = 0;
		}
	}
	const double seconds = static_cast<double>(platform::Window::now() - started) / 1e9;
	std::printf("%llu steps and %llu pictures in %.2f s: %.1f steps and %.1f pictures a second, %llu steps dropped\n",
				static_cast<unsigned long long>(steps), static_cast<unsigned long long>(pictures), seconds,
				static_cast<double>(steps) / seconds, static_cast<double>(pictures) / seconds,
				static_cast<unsigned long long>(pacer.dropped()));
	return 0;
}
