// pt_play --replay and --incident (docs/design/time-machine.md, Finding the fix).

#include <array>
#include <cstdio>
#include <filesystem>

#include "apps/incident_replay.h"
#include "apps/pt_play_parts.h"
#include "cache/sha256.h"
#include "formats/save.h"

namespace pt::play {

namespace {

// Steps as fast as they go, with no window and nothing written, and says where the states part.
int runReplay(const rom::Image &image, const fs::Tree &tree, cache::Store *cache, const Args &args,
			  const apps::Incident &incident, apps::Game &game) {
	auto text = apps::readStarterText(tree);
	auto steps = PlaySteps::create(image, tree, cache, {},
								   {.tell = [](const std::string &error, WentOn) { std::printf("told: %s\n", error.c_str()); },
									.write = [](std::span<const std::uint8_t>) { return rom::Result<void>{}; },
									.replaced = [] {}});
	if (!text || !steps) {
		return fail(text ? steps.error().message : text.error().message);
	}
	Replay replay(incident);
	if (auto started = replay.start(game, *steps, args.fromStep); !started) {
		return fail(started.error().message);
	}
	if (!replay.exact()) {
		std::printf("not exact: the states are of another version, so it starts from the battery save, with no battle, no "
					"script in the middle and other random numbers\n");
	}
	if (replay.forgot()) {
		std::printf("the menus' cursors start afresh, which may differ: %s\n", replay.forgot()->c_str());
	}
	const std::uint64_t first = replay.step();
	std::string scriptError;
	while (!replay.done()) {
		const std::uint64_t at = replay.step();
		const bool differed = replay.difference().has_value();
		auto did = steps->step(game, *replay.input(), *text);
		if (!did) {
			return fail("step " + std::to_string(at) + ": " + did.error().message);
		}
		if (game.scriptError() != scriptError) {
			scriptError = game.scriptError();
			std::printf("step %llu: a script was dropped: %s\n", static_cast<unsigned long long>(at), scriptError.c_str());
		}
		if (auto done = replay.stepped(game, *steps); !done) {
			return fail(done.error().message);
		}
		if (const auto &d = replay.difference(); d && !differed) {
			std::printf("DIFFERS at step %llu: byte %zu of %zu (%zu kept); equal until step %llu\n",
						static_cast<unsigned long long>(d->step), d->at, d->bytes, d->kept,
						static_cast<unsigned long long>(d->lastSame));
		}
	}
	const sim::FieldState &s = game.state();
	std::printf("steps %llu to %llu, %zu moments equal%s; ends in zone %u, tile %d,%d%s\n",
				static_cast<unsigned long long>(first), static_cast<unsigned long long>(replay.step()), replay.same(),
				replay.difference() ? ", then not" : "", unsigned{s.zone}, s.x, s.z,
				game.battle() || game.doubles() ? ", in a battle" : "");
	return replay.difference() ? 1 : 0;
}

}  // namespace

int runIncident(const rom::Image &image, const fs::Tree &tree, cache::Store *cache, Args &args,
				const std::function<int(apps::Game &, Replay &)> &inWindow) {
	const std::filesystem::path folder = args.incident.empty() ? args.replay : args.incident;
	auto incident = apps::readIncident(folder);
	if (!incident) {
		return fail(incident.error().message);
	}
	if (incident->romHash != cache::hex(cache::sha256(image.bytes()))) {
		return fail("the incident was made with another ROM");
	}
	std::printf("pt_play: %s; made by %s\n", incident->why.c_str(), incident->engine.c_str());
	for (const std::string &note : incident->notes) {
		std::printf("  %s\n", note.c_str());
	}
	if (incident->startSave.empty()) {
		// Play began at a place given (--zone), with no save: the first moment's place, until its state is loaded.
		const auto field = apps::Game::fieldOf(*incident->moments.front().moment.state);
		if (!field) {
			return fail("the incident has no battery save, and its states are of another version: " + field.error().message);
		}
		args.options.zone = field->zone;
		args.options.at = std::array<std::int32_t, 2>{field->x, field->z};
	} else {
		auto save = formats::readSave(incident->startSave);
		auto started = save ? apps::startFromSave(*save, args.options) : std::unexpected(save.error());
		if (!started) {
			return fail("the incident's battery save: " + started.error().message);
		}
		args.options.saveFile = incident->startSave;
		if (save->gender == 1 && !args.lookGiven) {
			args.options.look = kGirlLook;
		}
	}
	playedInWindow(args.options);
	auto game = apps::Game::create(image, args.options);
	if (!game) {
		return fail(game.error().message);
	}
	if (incident->rulesHash != apps::hashFolder((*game)->rules())) {
		std::printf("pt_play: the rules have changed since\n");
	}
	if (args.incident.empty()) {
		return runReplay(image, tree, cache, args, *incident, **game);
	}
	if (args.savePath.empty()) {
		args.savePath = (folder / "played.sav").string();  // SAVE does not touch the player's own file
	}
	Replay replay(*incident);
	return inWindow(**game, replay);
}

}  // namespace pt::play
