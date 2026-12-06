// Measures simulation steps a second with every step drawn (docs/design/pc.md R1), without a window. The stand-in
// simulation is the test pattern; the game's simulation will take its place. tools/bench.py runs it.
//
// usage: pt_bench [--api vulkan|opengl] [--software] [--scale N] [--layout one|both] [--seconds S]
//                 [--frame N] [--rules FOLDER] [--reloads N] [--no-draw]
// Prints one line of JSON. --frame: steps drawn for each picture that would be shown, after which the device is waited
// for, as a window's present would; 10 is 10x on a 60 Hz display. --rules: the step by rules in Lua from the folder,
// with the Lua this program was built against (pt_bench: Lua 5.4, pt_bench_luajit: LuaJIT). --reloads: first time
// that many reloads of the rules, each with a load of a saved state, as the development loop does them.
// --no-draw: steps only, for the cost of the step alone.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>

#include "apps/pattern_rules.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_bench: %s\n", message.c_str());
	return 1;
}

}  // namespace

int main(int argc, char **argv) {
	render::Device::Options options{.api = render::Api::Vulkan};
	render::Settings settings = render::Settings::accurate();
	double seconds = 3;
	std::uint64_t frame = 10;
	const char *folder = nullptr;
	int reloads = 0;
	bool drawing = true;
	for (int i = 1; i < argc; ++i) {
		const std::string_view arg = argv[i];
		const char *value = i + 1 < argc ? argv[i + 1] : nullptr;
		if (arg == "--software") {
			options.software = true;
		} else if (arg == "--no-draw") {
			drawing = false;
		} else if (value == nullptr) {
			return fail("unknown argument, or one without its value: " + std::string(arg));
		} else if (arg == "--api") {
			options.api = std::string_view(value) == "opengl" ? render::Api::OpenGl : render::Api::Vulkan;
			++i;
		} else if (arg == "--scale") {
			settings.scale = static_cast<std::uint32_t>(std::strtoul(value, nullptr, 10));
			settings.smooth = settings.scale > 1;
			++i;
		} else if (arg == "--layout") {
			settings.layout = std::string_view(value) == "both" ? render::Layout::Both : render::Layout::One;
			++i;
		} else if (arg == "--seconds") {
			seconds = std::strtod(value, nullptr);
			++i;
		} else if (arg == "--rules") {
			folder = value;
			++i;
		} else if (arg == "--reloads") {
			reloads = std::atoi(value);
			++i;
		} else if (arg == "--frame") {
			frame = std::max<std::uint64_t>(1, std::strtoull(value, nullptr, 10));
			++i;
		} else {
			return fail("unknown argument: " + std::string(arg));
		}
	}
	auto device = render::Device::create(options);
	if (!device) {
		return fail(device.error().message);
	}
	auto renderer = render::Renderer::create(**device, settings);
	if (!renderer) {
		return fail(renderer.error().message);
	}
	auto checker = renderer->makeTexture(apps::PatternView::checker(), {});
	if (!checker) {
		return fail(checker.error().message);
	}
	apps::PatternState state;
	apps::PatternView view;
	// A benchmark measures the host, so it reads the host's clock; the pattern never sees it.
	using Clock = std::chrono::steady_clock;
	std::optional<apps::PatternRules> rules;
	double reloadMs = 0;
	if (folder != nullptr) {
		const std::vector<std::uint8_t> saved = apps::save(apps::PatternState{1234, 5, -6});
		for (int i = 0; i <= reloads; ++i) {
			const auto began = Clock::now();
			auto loaded = apps::PatternRules::load(folder);
			if (!loaded) {
				return fail(loaded.error().message);
			}
			auto restored = apps::load(saved);
			if (!restored) {
				return fail(restored.error());
			}
			state = *restored;
			rules = std::move(*loaded);
			if (i > 0) {  // the first warms the file cache
				reloadMs += std::chrono::duration<double, std::milli>(Clock::now() - began).count() / reloads;
			}
		}
		state = {};
	}
	const auto start = Clock::now();
	const auto until = start + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
	std::uint64_t steps = 0;
	while (Clock::now() < until) {
		for (std::uint64_t i = 0; i < frame; ++i) {
			if (rules) {
				auto next = rules->step(state, {});
				if (!next) {
					return fail(next.error().message);
				}
				state = *next;
			} else {
				state = apps::step(state, {});
			}
			++steps;
			if (!drawing) {
				continue;
			}
			if (auto drawn = renderer->draw(view.scene(state, *checker)); !drawn) {
				return fail(drawn.error().message);
			}
		}
		if (auto waited = renderer->wait(); !waited) {
			return fail(waited.error().message);
		}
	}
	const double took = std::chrono::duration<double>(Clock::now() - start).count();
	const double rate = static_cast<double>(steps) / took;
	std::printf("{\"device\": \"%s\", \"hardware\": %s, \"scale\": %u, \"layout\": \"%s\", \"frame\": %llu, "
				"\"steps\": %llu, \"seconds\": %.3f, \"steps_per_second\": %.1f, \"ms_per_step\": %.4f, \"rules\": \"%s\", "
				"\"drawn\": %s, \"reload_ms\": %.3f}\n",
				(*device)->name().c_str(), (*device)->hardware() ? "true" : "false", settings.scale,
				settings.layout == render::Layout::Both ? "both" : "one", static_cast<unsigned long long>(frame),
				static_cast<unsigned long long>(steps), took, rate, 1000 / rate, rules ? lua::Rules::engine() : "C++",
				drawing ? "true" : "false", reloadMs);
	return 0;
}
