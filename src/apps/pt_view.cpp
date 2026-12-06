// Opens the window and shows the stand-in simulation, the test pattern, paced at one DS frame a step.
//
// usage: pt_view [--api vulkan|opengl] [--speed N] [--steps N] [--mode accurate|enhanced] [--layout one|both]
//   --steps N  quits after N steps, for a quick look
// Keys: arrows move the triangle (the pattern's input); 1 to 9 and 0 set the speed to 1x to 10x, [ and ] lower and
// raise it; F2 shows one screen or both; F3 switches Accurate and Enhanced; F5 saves the pattern's state in memory and
// F9 loads it back; Escape quits.
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "apps/pattern.h"
#include "platform/pacing.h"
#include "platform/window.h"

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

}  // namespace

int main(int argc, char **argv) {
	render::Api api = render::Api::Automatic;
	render::Settings settings = render::Settings::accurate();
	int speed = 1;
	std::uint64_t quitAfter = 0;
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
	platform::Pacer pacer(platform::Window::now(), speed);
	// What the title says, measured over half a second.
	std::uint64_t shownSince = platform::Window::now(), stepsSince = 0, picturesSince = 0;
	const std::uint64_t started = shownSince;
	std::vector<std::uint8_t> saved;  // F5
	std::uint64_t steps = 0;          // run here, whatever F9 loads
	bool left = false, right = false, up = false, down = false;
	std::uint64_t pictures = 0;
	for (bool running = true; running;) {
		for (const platform::Event &event : (*window)->events()) {
			if (event.kind == platform::Event::Kind::Quit) {
				running = false;
			}
			const std::string &key = event.key;
			const bool held = event.kind == platform::Event::Kind::KeyDown;
			for (auto &[name, flag] : {std::pair<const char *, bool &>{"Left", left}, {"Right", right}, {"Up", up}, {"Down", down}}) {
				if (key == name && event.kind != platform::Event::Kind::Quit) {
					flag = held;
				}
			}
			if (!held) {
				continue;
			}
			const std::uint64_t now = platform::Window::now();
			if (key == "Escape") {
				running = false;
			} else if (key.size() == 1 && key[0] >= '0' && key[0] <= '9') {
				pacer.setSpeed(key[0] == '0' ? 10 : key[0] - '0', now);
			} else if (key == "F5" && !event.repeat) {
				saved = apps::save(state);
			} else if (key == "F9" && !event.repeat && !saved.empty()) {
				auto loaded = apps::load(saved);
				if (!loaded) {
					return fail(loaded.error());
				}
				state = *loaded;
			} else if (key == "]" || key == "[") {
				pacer.setSpeed(pacer.speed() + (key == "]" ? 1 : -1), now);
			} else if ((key == "F2" || key == "F3") && !event.repeat) {
				// Render settings only: the pattern goes on as it was.
				if (key == "F2") {
					settings.layout = settings.layout == render::Layout::One ? render::Layout::Both : render::Layout::One;
				} else {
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
		}
		// Every step is drawn, however many there are for this picture (R1).
		const std::uint64_t due = pacer.due(platform::Window::now());
		const apps::PatternInput input{(right ? 1 : 0) - (left ? 1 : 0), (down ? 1 : 0) - (up ? 1 : 0)};
		for (std::uint64_t i = 0; i < due && running; ++i) {
			state = apps::step(state, input);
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
		const std::uint64_t now = platform::Window::now();
		if (now - shownSince >= 500'000'000) {
			const double seconds = static_cast<double>(now - shownSince) / 1e9;
			char title[256];
			std::snprintf(title, sizeof title, "pokemon-platinum-pc test pattern  %s  %dx  %.0f steps/s  %.0f fps  %s  %s",
						  (*window)->device().name().c_str(), pacer.speed(), static_cast<double>(stepsSince) / seconds,
						  static_cast<double>(picturesSince) / seconds,
						  settings.scale == 1 ? "Accurate" : "Enhanced",
						  settings.layout == render::Layout::Both ? "both screens" : "one screen");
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
