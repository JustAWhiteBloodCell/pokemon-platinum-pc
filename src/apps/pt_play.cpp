// The first playable build (docs/design/play.md): walk the player around the overworld of the player's ROM. The field's
// step is the Lua rules of scripts/field/, reloaded when a file changes; the zone is drawn around the player through
// the field camera, which follows them; warps change zones.
//  usage: pt_play [--rom ROM] [--save FILE] [--new-game] [--name NAME] [--rival NAME] [--girl] [--zone N] [--at X,Z]
// [--look N] [--rules FOLDER] [--api vulkan|opengl] [--mode accurate|enhanced]
//                [--speed N] [--steps N] [--tour] [--picture OUT.ppm [--talk] [--facing up|down|left|right]
//                [--break K,F[,L]] [--surf N] [--message B,M,P[,L] [--buffer N=C,C...]]]
//                [--bench SECONDS [--frame N] [--scale N] [--pace N] [--load-now] [--no-moments]]
//                [--software] [--hp-drain game|fast] [--hp-drain-ms N] [--mute]
//                [--keys S[-E]:K,... with --picture --talk] [--clock YYYY-MM-DDTHH:MM:SS]
//                [--incident DIR | --replay DIR] [--from STEP]
//   --rom       the player's ROM; PT_ROM by default
//   The window opens on the title, then the main menu: CONTINUE starts from --save's file, NEW GAME plays Rowan's
//   talk and starts a new game (title-screen.md, Flow; intro.md). --zone, --at, --tour and --new-game skip the title.
//   After the credits the window goes back to the title (field-menus.md, The credits).
//   --save      a battery save (the chip's bytes, or DeSmuME's .dsv): CONTINUE starts where it does, with its flags
//               and variables, which place the zones' people; --zone and --at then do not apply. SAVE writes here,
//               and the file need not exist for a new game. With a window and neither --save nor --zone, game.sav
//               in the data folder (user::dataDirectory); the Flatpak's command names its own
//   --new-game  starts a new game (docs/re/new-game.md) in the bedroom, without the title
//   --name      a new game's player's name, capitals A-Z, in place of the naming screens (docs/design/intro.md)
//   --rival     with --name, the rival's name, capitals A-Z; none by default
//   --girl      with --name, a new game's player is the girl
//   --zone      where to start, a zone of the zone table; 3 by default
//   --at        the tile to start on, from the zone's grid's top-left; the zone's first warp by default
//   --rules     the field's rules; scripts/field by default
//   --steps N   quits after N steps
//   --look N    the player's character by the look table: 0 the boy, 263 the girl; by default the save's
//   --tour      the input is a fixed walk (apps::Tour) instead of the controls
//   --picture   runs --steps steps without a window, draws the last, writes it as a PPM picture, and quits
//   --state     begins from a state pt_walk_story kept (docs/design/story-walk.md), with a new game's save under it
//   --message   with --picture: writes only the message box's picture for BANK,MESSAGE,PAGE (of pl_msg.narc), the
//               frame's transparent pixels magenta, for comparing with the game's (tools/harness/message_frame.py);
//               a fourth number draws only the page's first L letters, as lettersOf counts them
//   --buffer    with --message: message buffer N holds these character codes (hexadecimal); repeatable
//   --talk      with --picture: the player stands and presses Confirm on the first step, instead of the walk
//   --keys      with --picture and --talk: presses key K on step S (a b u d l r m: Confirm, Cancel, the pad, Menu;
//               the pad walks when no field menu is open),
//               held to step E with S-E, the field menus stepped as in play, and prints when 782's phrase screen and
//               299's autograph screen open and close
//   --pad       windowed: a virtual gamepad holds BUTTON (south, start, back, dpup...) from window poll P to L with
//               P-L:BUTTON,...; prints when the field is reached, its menu opens and closes and a battle begins and
//               ends, so a run with a gamepad alone can be checked
//   --facing    the way the player faces at the start; down by default
//   --break     with --picture: draws 670's break of kind K as it is F frames after 670, for comparing with the game's
//               (tools/harness/break_check.py); with L, one picture for each frame F to L, OUT_N.ppm for frame N
//   --bench     for R1 (docs/design/pc.md): steps on the fixed walk for that long without a window, every step drawn,
//               a picture ended after every --frame steps (10 by default, 10x at 60 pictures a second), and
//               prints one line of JSON as pt_bench does. tools/bench.py --play runs it.
//   --pace N    with --bench, steps at N times the DS's rate, not as fast as they go: stalls as a player meets them
//   --load-now  scenery is made when it is needed, not ahead on a worker thread: to measure what loading ahead saves
//   --no-moments  with --bench, the time machine takes no moments: to measure what they cost
//   --hp-drain  a battle's HP bars drain at the game's rate, or fast in a fixed time (pc.md R5); fast by default
//   --hp-drain-ms  fast's time, 250 by default
//   --continue  windowed: answers the title and main menu with CONTINUE each time they come, when there is a save
//   --stop-on-error  windowed, for work on the rules: a field step that fails stops the field until the rules'
//               files change, and a picture that cannot be drawn ends the program. Without it play goes on
//               (docs/design/play.md, After an error)
//   --clock     the game clock's start (docs/design/berries.md, The state clock). By default a window's play takes the
//               host's local time; --picture, --keys, --pad, --steps and --bench runs take 2026-01-01 12:00:00, so
//               they repeat
//   --incident  opens an incident the time machine kept (docs/design/time-machine.md) in the window, at its first
//               moment, with its inputs playing; any press of the game's takes over. SAVE writes played.sav into its
//               folder, unless --save names a file
//   --replay    plays an incident's inputs without a window and says at which moment the states first differ; exits 1
//               if they do
//   --from      with either, starts at the last moment not after this step
//   --mute      plays no audio (docs/design/play-audio.md): the talk's, the zone's music, the sounds and cries the
//               game asks for
// Controls are the player's bindings (docs/design/controls.md; pt_controls changes them). By default: arrows, WASD, a
// gamepad's pad or left stick walk, Left Shift or the west button runs; [ and ] lower and raise the speed, 1x to 10x;
// F2 shows one screen or both; F3 switches Accurate and Enhanced; F4 switches the HP drain; F5 saves the game's state
// (the field's and the scripts') in memory and F9 loads it; Escape quits.
// While a battle is on, its screen takes the place of the field (docs/design/battle-view.md, Playing): the moves of
// the walk move the menu's cursor, Confirm chooses and Cancel goes back.
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "apps/pt_play_parts.h"
#include "apps/rom_pick.h"
#include "user/directories.h"

using namespace pt;
using namespace pt::play;

namespace pt::play {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_play: %s\n", message.c_str());
	return 1;
}

}  // namespace pt::play

namespace {

// The host's local time as the game clock's start (--clock's default in a window): the input D7 allows, read once.
// Outside the years the clock keeps (2000-2099), the default start is kept.
void hostClock(apps::PlayOptions &options) {
	constexpr int kFirstYear = 2000, kLastYear = 2099, kTmYear = 1900;
	const std::time_t now = std::time(nullptr);
	std::tm local{};
#ifdef _WIN32
	const bool read = localtime_s(&local, &now) == 0;
#else
	const bool read = localtime_r(&now, &local) != nullptr;
#endif
	const int year = local.tm_year + kTmYear;
	if (!read || year < kFirstYear || year > kLastYear) {
		return;
	}
	options.date = {static_cast<std::uint8_t>(year - kFirstYear), static_cast<std::uint8_t>(local.tm_mon + 1),
					static_cast<std::uint8_t>(local.tm_mday)};
	options.hour = static_cast<std::uint8_t>(local.tm_hour);
	options.minute = static_cast<std::uint8_t>(local.tm_min);
	options.second = static_cast<std::uint8_t>(std::min(local.tm_sec, 59));  // a leap second as 59
}

// Where Linux mounts SD cards and USB drives; the Steam Deck's cards are here (apps::romFolders).
constexpr const char *kRemovableMedia = "/run/media";
// The save's name in the data folder when none is given.
constexpr const char *kSaveFile = "game.sav";

rom::Result<std::vector<std::uint8_t>> bytesOf(const std::string &path) {
	std::ifstream file(path, std::ios::binary);
	std::vector<std::uint8_t> bytes(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>{});
	if (!file && !file.eof()) {
		return std::unexpected(rom::Error{"cannot read " + path});
	}
	return bytes;
}

// The battery save in `path`, if there is one: the save and its bytes.
rom::Result<std::optional<std::pair<formats::Save, std::vector<std::uint8_t>>>> readSaveFile(const std::string &path) {
	if (path.empty() || !std::filesystem::exists(path)) {
		return std::nullopt;
	}
	auto bytes = bytesOf(path);
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	auto read = formats::readSave(*bytes);
	if (!read) {
		return std::unexpected(rom::Error{path + ": " + read.error().message});
	}
	if (read->fallback != formats::SaveFallback::None) {
		std::fprintf(stderr, "pt_play: %s: the newest save is damaged or not whole; an older one is loaded\n", path.c_str());
	}
	return std::pair{std::move(*read), std::move(*bytes)};
}

}  // namespace

namespace pt::play {

void playedInWindow(apps::PlayOptions &options) {
	options.passages = true;
	options.playOn = true;  // no battle stops at a rule not measured (sim/battle/play_on.h)
	options.contestScreen = true;  // the field menus open it
	options.evolutionScene = true;
}

}  // namespace pt::play

int main(int argc, char **argv) {
	auto parsed = parseArgs(argc, argv);
	if (!parsed) {
		return fail(parsed.error().message);
	}
	Args &args = *parsed;
	// With a window and no ROM given, the remembered one or the player's pick (docs/design/release.md).
	if (args.romPath.empty() && args.picture.empty() && args.benchSeconds <= 0) {
		const user::Environment environment = user::processEnvironment();
		const char *home = environment("HOME");
		auto picked = apps::pickRom(user::configDirectory(environment),
		                            home ? apps::romFolders(home, kRemovableMedia) : std::vector<std::filesystem::path>{});
		if (!picked) {
			return fail(picked.error());
		}
		args.romPath = picked->string();
	}
	if (args.romPath.empty()) {
		return fail("give the ROM: --rom or PT_ROM");
	}
	// With a window, the player's own save file unless one is named, so that SAVE has somewhere to write and the next
	// run offers CONTINUE (docs/design/release.md, The sandbox).
	const bool ofIncident = !args.incident.empty() || !args.replay.empty();
	if (args.savePath.empty() && !args.placed && !ofIncident && args.picture.empty() && args.benchSeconds <= 0) {
		if (const auto data = user::dataDirectory(user::processEnvironment())) {
			std::error_code made;
			std::filesystem::create_directories(*data, made);
			if (made) {
				return fail("cannot make the data folder " + data->string() + ": " + made.message());
			}
			args.savePath = (*data / kSaveFile).string();
		}
	}
	auto image = rom::Image::load(args.romPath);
	if (!image) {
		return fail(image.error().message);
	}
	const fs::Tree tree(*image);
	std::optional<cache::Store> store;
	if (auto folder = user::cacheDirectory(user::processEnvironment())) {
		if (auto opened = cache::Store::open(*folder / "assets")) {
			store = std::move(*opened);
		}
	}
	cache::Store *cache = store ? &*store : nullptr;
	if (args.messageAsked) {
		return writeMessage(tree, args);
	}
	if (args.placed && !args.savePath.empty() && !std::filesystem::exists(args.savePath)) {
		return fail("cannot read " + args.savePath + ": there is no such file");
	}

	// The window and the controls come before the game, which the title decides.
	const bool windowed = args.picture.empty() && args.benchSeconds <= 0 && args.replay.empty();
	bool padding = false;  // --pad: the field, its menu and battles are printed as they start
	bool titled = windowed && !args.placed && !args.newGame;
	if (args.newGame && !windowed && args.newName.empty()) {
		return fail("a new game without a window needs --name NAME: the naming screen asks for it in the window");
	}
	std::unique_ptr<platform::Window> window;
	std::optional<input::Controls> controls;
	if (windowed) {
		input::Bindings bindings = input::Bindings::defaults();
		if (const auto config = user::configDirectory(user::processEnvironment())) {
			if (auto loaded = input::loadBindings(input::bindingsPath(*config))) {
				bindings = std::move(*loaded);
			} else {
				std::fprintf(stderr, "pt_play: default controls used: %s\n", loaded.error().message.c_str());
			}
		}
		controls.emplace(std::move(bindings));
		auto made = platform::Window::create("PT Engine", {1024, 768}, args.api);
		if (!made) {
			return fail(made.error().message);
		}
		window = std::move(*made);
		if (!args.padPresses.empty()) {
			if (auto played = window->playPad(std::move(args.padPresses)); !played) {
				return fail(played.error().message);
			}
			padding = true;
			std::setvbuf(stdout, nullptr, _IOLBF, 0);  // each line as it comes, for whatever reads the run's output
		}
	}
	// The runs without a window play nothing, so they open no audio device.
	Speaker speaker(tree, args.mute || !windowed);
	// Play in the window from `game` on; again each time the time machine went back.
	const auto playOn = [&](apps::Game &game, Replay *replay) -> rom::Result<Ended> {
		auto time = apps::TimePlay::create(*image, tree, user::dataDirectory(user::processEnvironment()), args.options);
		if (!time) {
			return std::unexpected(time.error());
		}
		// The runs of a test or an incident keep nothing by themselves and offer nothing.
		const bool watched = replay == nullptr && !padding && args.quitAfter == 0;
		if (watched) {
			time->watch(game);
		}
		Ended ended = Ended::WentBack;
		while (ended == Ended::WentBack) {
			ended = runWindow({*window, *controls, speaker, *time, padding, std::exchange(replay, nullptr)}, *image, tree, cache, args,
							  game);
		}
		if (watched && ended != Ended::Failed) {
			time->left();
		}
		return ended;
	};
	if (ofIncident) {
		return runIncident(*image, tree, cache, args, [&](apps::Game &game, Replay &replay) {
			const auto ended = playOn(game, &replay);
			return ended ? (*ended == Ended::Failed ? 1 : 0) : fail(ended.error().message);
		});
	}
	const apps::PlayOptions asked = args.options;
	// Each time round, a game from the title, a new game or the save; the credits' end comes back to the title with the
	// save as it is then (field-menus.md, The credits).
	for (;;) {
		args.options = asked;
		auto saved = readSaveFile(args.savePath);
		if (!saved) {
			return fail(saved.error().message);
		}
		std::optional<formats::Save> save;
		std::vector<std::uint8_t> saveBytes;
		if (*saved) {
			save = std::move((*saved)->first);
			saveBytes = std::move((*saved)->second);
		}
		std::uint32_t titleFrames = 0;
		bool newGame = args.newGame;
		if (padding) {
			std::printf("pt_play --pad: the title at poll %llu\n", static_cast<unsigned long long>(window->polls()));
		}
		if (titled && args.continuing && save) {
			newGame = false;  // --continue: CONTINUE, as the title and main menu would give it
		} else if (titled) {
			auto chosen = runTitle(*window, *controls, tree, save, args.settings, speaker);
			if (!chosen) {
				return fail(chosen.error().message);
			}
			if (!*chosen) {
				return 0;  // quit on the title
			}
			newGame = (*chosen)->choice == apps::MainMenuChoice::NewGame;
			titleFrames = (*chosen)->frames;
			if (padding) {
				std::printf("pt_play --pad: %s at poll %llu\n", newGame ? "NEW GAME" : "CONTINUE",
							static_cast<unsigned long long>(window->polls()));
			}
		}
		std::vector<std::uint16_t> newName = args.newName, newRival = args.newRival;
		bool girl = args.girl;
		if (newGame && newName.empty()) {
			auto named = runIntro(*window, *controls, tree, args.settings, speaker);
			if (!named) {
				return fail(named.error().message);
			}
			if (!*named) {
				return 0;  // quit on the naming screen
			}
			newName = std::move((*named)->player);
			newRival = std::move((*named)->rival);
			girl = (*named)->girl;
			titleFrames += (*named)->frames;
		}
		if (newGame) {
			auto chip = newGameChip(tree, newName, newRival, girl, args.options, titleFrames);
			auto read = chip ? formats::readSave(*chip) : std::unexpected(chip.error());
			if (!read) {
				return fail("new game: " + read.error().message);
			}
			save = std::move(*read);
			saveBytes = std::move(*chip);
		}
		if (save && save->gender == 1 && !args.lookGiven) {
			args.options.look = kGirlLook;
		}
		if (save) {
			if (auto started = apps::startFromSave(*save, args.options); !started) {
				return fail(args.savePath + ": " + started.error().message);
			}
			args.options.saveFile = saveBytes;
		}
		args.options.newGame = newGame;
		playedInWindow(args.options);
		args.options.evolutionScene = args.picture.empty() && args.benchSeconds == 0;  // the window shows it
		if (!args.clockGiven && args.picture.empty() && args.keysAt.empty() && args.padPresses.empty() &&
			args.quitAfter == 0 && args.benchSeconds == 0) {
			hostClock(args.options);
		}
		auto game = apps::Game::create(*image, args.options);
		if (!game) {
			return fail(game.error().message);
		}
		if (!args.statePath.empty()) {
			const auto bytes = bytesOf(args.statePath);
			if (auto loaded = bytes ? (*game)->load(*bytes) : std::unexpected(bytes.error()); !loaded) {
				return fail(args.statePath + ": " + loaded.error().message);
			}
		}
		if (args.benchSeconds > 0) {
			return runBench(*image, tree, cache, args, **game);
		}
		if (!args.picture.empty()) {
			return runPicture(*image, tree, cache, args, **game);
		}
		const auto ended = playOn(**game, nullptr);
		if (!ended) {
			return fail(ended.error().message);
		}
		if (*ended != Ended::Title) {
			return *ended == Ended::Failed ? 1 : 0;
		}
		if (padding) {
			std::printf("pt_play --pad: the credits end at poll %llu\n", static_cast<unsigned long long>(window->polls()));
		}
		titled = true;
	}
}
