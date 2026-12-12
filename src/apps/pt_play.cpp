// The first playable build (docs/design/play.md): walk the player around the overworld of the player's ROM. The field's
// step is the Lua rules of scripts/field/, reloaded when a file changes; the zone is drawn around the player through
// the field camera, which follows them; warps change zones.
//  usage: pt_play [--rom ROM] [--save FILE] [--new-game] [--name NAME] [--rival NAME] [--girl] [--zone N] [--at X,Z]
// [--look N] [--rules FOLDER] [--api vulkan|opengl] [--mode accurate|enhanced]
//                [--speed N] [--steps N] [--tour] [--picture OUT.ppm [--talk] [--facing up|down|left|right] [--break K,F[,L]] [--surf N] [--message B,M,P[,L] [--buffer N=C,C...]]] [--bench SECONDS [--frame N] [--scale N] [--pace N] [--load-now]]
//                [--software] [--hp-drain game|fast] [--hp-drain-ms N] [--mute]
//                [--keys S[-E]:K,... with --picture --talk]
//   --rom       the player's ROM; PT_ROM by default
//   The window opens on the title, then the main menu: CONTINUE starts from --save's file, NEW GAME plays Rowan's
//   talk and starts a new game (title-screen.md, Flow; intro.md). --zone, --at, --tour and --new-game skip the title.
//   --save      a battery save (the chip's bytes, or DeSmuME's .dsv): CONTINUE starts where it does, with its flags
//               and variables, which place the zones' people; --zone and --at then do not apply. SAVE writes here,
//               and the file need not exist for a new game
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
//   --hp-drain  a battle's HP bars drain at the game's rate, or fast in a fixed time (pc.md R5); fast by default
//   --hp-drain-ms  fast's time, 250 by default
//   --mute      plays no audio (docs/design/play-audio.md): the talk's, the zone's music, the sounds and cries the game asks for
// Controls are the player's bindings (docs/design/controls.md; pt_controls changes them). By default: arrows, WASD, a
// gamepad's pad or left stick walk, Left Shift or the west button runs; [ and ] lower and raise the speed, 1x to 10x;
// F2 shows one screen or both; F3 switches Accurate and Enhanced; F4 switches the HP drain; F5 saves the game's state (the field's and the
// scripts') in memory and F9 loads it; Escape quits.
// While a battle is on, its screen takes the place of the field (docs/design/battle-view.md, Playing): the moves of
// the walk move the menu's cursor, Confirm chooses and Cancel goes back.
#include <algorithm>
#include <array>
#include <bit>
#include <deque>
#include <functional>
#include <span>
#include <chrono>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "apps/battle_screen.h"
#include "apps/field_menu.h"
#include "apps/game_audio.h"
#include "apps/starter_screen.h"
#include "apps/swirl_screen.h"
#include "apps/play.h"
#include "apps/records_screen.h"
#include "apps/records_screen_frontier.h"
#include "apps/records_screen_tower.h"
#include "apps/shop_screen.h"
#include "apps/trade_screen_play.h"
#include "apps/cut_in.h"
#include "apps/intro_screen.h"
#include "apps/naming_screen.h"
#include "apps/title_screen.h"
#include "input/controls.h"
#include "input/field_input.h"
#include "platform/pacing.h"
#include "platform/window.h"
#include "sim/new_game.h"
#include "user/directories.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_play: %s\n", message.c_str());
	return 1;
}

// --keys' letters: Confirm, Cancel, the pad and Menu.
std::optional<input::Action> keyAction(char key) {
	using input::Action;
	constexpr std::array<std::pair<char, Action>, 7> kKeys{{{'a', Action::Confirm}, {'b', Action::Cancel},
															 {'u', Action::Up}, {'d', Action::Down},
															 {'l', Action::Left}, {'r', Action::Right},
															 {'m', Action::Menu}}};
	const auto found = std::ranges::find(kKeys, key, &std::pair<char, Action>::first);
	return found == kKeys.end() ? std::nullopt : std::optional{found->second};
}

// --keys: `steps` steps with `keysAt`'s presses, each pressed on its first step and held to its last, the field menus
// stepped first as in play, printing when 782's phrase screen and 299's autograph screen open and close, and the
// save's phrase and the autograph's record after.
struct KeyAt {
	std::uint64_t first = 0, last = 0;
	input::Action action{};
};
using KeysAt = std::vector<KeyAt>;
rom::Result<void> stepWithKeys(apps::Game &game, const fs::Tree &tree, const KeysAt &keysAt, std::uint64_t steps) {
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
		if (!apps::stepMenusInPlay(*menus, game, pressed, held, errors)) {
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
	return {};
}

bool writePpm(const std::string &path, const render::Picture &picture) {
	std::ofstream out(path, std::ios::binary);
	out << "P6\n" << picture.extent.width << " " << picture.extent.height << "\n255\n";
	for (std::size_t i = 0; i < picture.rgba.size(); i += 4) {
		out.write(reinterpret_cast<const char *>(&picture.rgba[i]), 3);
	}
	return static_cast<bool>(out);
}

// The newest change to the rules' files, or to their number: a reason to reload.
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

constexpr float kAspect = 4.0f / 3;  // the DS's screen

// The file's bytes replaced whole or not at all: written beside it, then renamed over it.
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

// A new game's save file, from the game's clock and the frames the title ran (new-game.md, Inputs), with the player
// on the start location's tile as the first save writes it.
rom::Result<std::vector<std::uint8_t>> newGameChip(const fs::Tree &tree, std::span<const std::uint16_t> name,
												   std::span<const std::uint16_t> rival, bool girl,
												   const apps::PlayOptions &options, std::uint32_t frames) {
	namespace ng = sim::new_game;
	auto tables = ng::readRomTables(tree);
	if (!tables) {
		return std::unexpected(tables.error());
	}
	ng::NewGame g;
	g.name.fill(0xFFFF);
	std::ranges::copy(name, g.name.begin());
	g.rivalName.fill(0xFFFF);
	std::ranges::copy(rival, g.rivalName.begin());
	g.gender = girl ? 1 : 0;
	ng::Clock clock{options.date[0], options.date[1], options.date[2], 0, options.hour, 0, 0};
	const auto days = ng::dayCount(clock);
	if (!days) {
		return std::unexpected(rom::Error{"the game clock's date is not one the game takes"});
	}
	clock.weekday = static_cast<std::uint8_t>((6 + *days) % 7);  // 2000-01-01 was a Saturday
	g.start = g.afterIntro = clock;
	g.startFrames = g.section12Frames = g.afterIntroFrames = frames;
	auto blocks = ng::newGameBlocks(*tables, g);
	if (!blocks) {
		return std::unexpected(blocks.error());
	}
	const std::vector<std::uint8_t> chip = ng::firstSaveChip(*blocks);
	auto save = formats::readSave(chip);
	if (!save) {
		return std::unexpected(save.error());
	}
	const auto word = [&](std::size_t at) {
		return static_cast<std::uint16_t>(tables->start[at] | tables->start[at + 1] << 8);
	};
	save->x = word(8);
	save->y = word(12);
	return formats::writeSave(chip, *save);
}

struct TitleChoice {
	apps::MainMenuChoice choice;
	std::uint32_t frames;  // that the title and menu ran
};

// A screen of pictures in the window: `step` runs once a DS frame with the presses since the last and says whether
// the screen is done; `picture` draws it. With `typed`, typing goes to it and the keys that type (one character, or
// Space) are not the controls'. Returns false when the player quits.
template <class Step, class Draw>
rom::Result<bool> runScreen(platform::Window &window, input::Controls &controls, const render::Settings &settings,
							Step step, Draw picture, const std::function<void(std::string_view)> &typed = {}) {
	auto renderer = render::Renderer::create(window.device(), settings);
	if (!renderer) {
		return std::unexpected(rom::Error{renderer.error().message});
	}
	const std::array<render::Vertex, 4> vertices{{{{-1, -1, 0.5f}, {255, 255, 255, 255}, {0, 0}},
												  {{1, -1, 0.5f}, {255, 255, 255, 255}, {1, 0}},
												  {{1, 1, 0.5f}, {255, 255, 255, 255}, {1, 1}},
												  {{-1, 1, 0.5f}, {255, 255, 255, 255}, {0, 1}}}};
	const std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
	// The picture drawn now and the two before it, which the device may still be reading.
	std::deque<render::Texture> textures;
	render::Picture shown;
	platform::Pacer pacer(platform::Window::now());
	for (;;) {
		for (const platform::Event &event : window.events()) {
			if (event.kind == platform::Event::Kind::Quit) {
				return false;
			}
			const bool key = event.kind == platform::Event::Kind::KeyDown || event.kind == platform::Event::Kind::KeyUp;
			if (event.kind == platform::Event::Kind::FocusLost) {
				controls.releaseAll();
			} else if (event.kind == platform::Event::Kind::Text && typed) {
				typed(event.key);
			} else if (typed && key && (event.key.size() == 1 || event.key == "Space")) {
				continue;
			} else if (const auto change = platform::change(event)) {
				controls.apply(*change);
			}
		}
		input::Actions pressed = controls.takePressed();
		if (input::has(pressed, input::Action::Quit)) {
			return false;
		}
		if (input::has(pressed, input::Action::Fullscreen)) {
			window.toggleFullscreen();
		}
		for (std::uint64_t due = pacer.due(platform::Window::now()); due > 0; --due) {
			if (step(std::exchange(pressed, {}))) {
				return true;
			}
		}
		render::Picture drawn = picture();
		if (textures.empty() || drawn.rgba != shown.rgba) {
			auto texture = renderer->makeTexture(drawn, {render::Filter::Nearest, true});
			if (!texture) {
				return std::unexpected(rom::Error{texture.error().message});
			}
			textures.push_back(std::move(*texture));
			shown = std::move(drawn);
		}
		const std::array<render::Batch, 1> batches{{{0, 6, {&textures.back(), render::Blend::None}}}};
		render::Scene scene{vertices, indices, {batches}, {}};
		if (auto ok = renderer->draw(scene); !ok) {
			return std::unexpected(rom::Error{ok.error().message});
		}
		if (auto presented = window.present(*renderer); !presented) {
			return std::unexpected(rom::Error{presented.error().message});
		}
		if (auto ended = renderer->endPicture(); !ended) {
			return std::unexpected(rom::Error{ended.error().message});
		}
		while (textures.size() > 3) {
			textures.pop_front();
		}
	}
}

// The title and the main menu in the window until CONTINUE or NEW GAME; none when the player quits.
rom::Result<std::optional<TitleChoice>> runTitle(platform::Window &window, input::Controls &controls, const fs::Tree &tree,
												 const std::optional<formats::Save> &save, const render::Settings &settings) {
	auto title = apps::readTitleArt(tree);
	auto menu = apps::readMainMenuArt(tree);
	if (!title || !menu) {
		return std::unexpected(!title ? title.error() : menu.error());
	}
	apps::TitleFlow flow;
	if (save) {
		apps::ContinueInfo info{{}, save->gender == 1, save->playHours, save->playMinutes,
								static_cast<std::uint8_t>(std::popcount(save->badges))};
		for (const std::uint16_t code : save->name) {
			if (code == 0xFFFF) {
				break;
			}
			info.player.push_back(code);
		}
		flow.menu.save = std::move(info);
	}
	apps::MainMenuChoice choice{};
	auto ran = runScreen(
		window, controls, settings,
		[&](input::Actions pressed) {
			choice = apps::stepTitleFlow(flow, pressed);
			return choice == apps::MainMenuChoice::Continue || choice == apps::MainMenuChoice::NewGame;
		},
		[&] { return apps::titleFlowPicture(*title, *menu, flow); });
	if (!ran) {
		return std::unexpected(ran.error());
	}
	return *ran ? std::optional(TitleChoice{choice, flow.frames}) : std::nullopt;
}

struct Names {
	std::vector<std::uint16_t> player, rival;
	bool girl = false;
	std::uint32_t frames = 0;  // that the talk ran
};

// The audio device and what plays on it. Audio runs at 1x on the device's clock whatever the speed: it hears the cues
// the steps leave and never holds a step (play-audio.md, Speed). Without a device it hears nothing.
class Speaker {
public:
	Speaker(const fs::Tree &tree, bool mute) {
		if (mute) {
			return;
		}
		auto made = apps::GameAudio::create(tree);
		const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, static_cast<int>(audio::kSampleRate)};
		if (!made) {
			std::fprintf(stderr, "pt_play: no audio: %s\n", made.error().message.c_str());
		} else if (!SDL_InitSubSystem(SDL_INIT_AUDIO) ||
				   (out_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr)) == nullptr) {
			std::fprintf(stderr, "pt_play: no audio device: %s\n", SDL_GetError());
		} else {
			audio_ = std::move(*made);
			SDL_ResumeAudioStreamDevice(out_);
		}
	}
	Speaker(const Speaker &) = delete;
	Speaker &operator=(const Speaker &) = delete;
	~Speaker() {
		if (out_ != nullptr) {
			SDL_DestroyAudioStream(out_);
		}
	}
	[[nodiscard]] bool on() const { return audio_.has_value(); }
	void hear(const apps::AudioCue &cue) {
		if (audio_) {
			if (auto heard = audio_->hear(cue); !heard) {
				failed(heard.error());
			}
		}
	}
	// Keeps the device about three pictures ahead.
	void feed() {
		constexpr int kAhead = static_cast<int>(audio::kSampleRate / 20) * 4;
		while (audio_ && SDL_GetAudioStreamQueued(out_) < kAhead) {
			if (auto rendered = audio_->render(chunk_); !rendered) {
				failed(rendered.error());
			}
			SDL_PutAudioStreamData(out_, chunk_.data(), static_cast<int>(chunk_.size() * sizeof(std::int16_t)));
		}
	}

private:
	void failed(const rom::Error &e) {
		if (e.message != error_) {
			error_ = e.message;
			std::fprintf(stderr, "pt_play: audio: %s\n", e.message.c_str());
		}
	}
	std::optional<apps::GameAudio> audio_;
	SDL_AudioStream *out_ = nullptr;
	std::vector<std::int16_t> chunk_ = std::vector<std::int16_t>(2 * 512);
	std::string error_;
};


// Rowan's talk, with the naming screen for each name (docs/design/intro.md); none when the player quits.
rom::Result<std::optional<Names>> runIntro(platform::Window &window, input::Controls &controls, const fs::Tree &tree,
										   const render::Settings &settings, Speaker &speaker) {
	auto art = apps::readIntroArt(tree);
	if (!art) {
		return std::unexpected(art.error());
	}
	Names names;
	apps::IntroTalk talk = apps::startTalk();
	std::string pending;  // typed since the last frame
	window.setTextInput(true);
	auto ran = runScreen(
		window, controls, settings,
		[&](input::Actions pressed) {
			++names.frames;
			for (const char c : std::exchange(pending, {})) {
				const auto code = apps::typedCode(static_cast<unsigned char>(c));
				if (code && talk.naming) {
					apps::typeNaming(talk.namingScreen, *code);
				}
			}
			apps::stepTalk(talk, pressed, *art, controls.held());
			speaker.hear(apps::talkCue(talk));
			speaker.feed();
			return talk.done;
		},
		[&] { return apps::talkPicture(*art, talk); }, [&](std::string_view text) { pending += text; });
	window.setTextInput(false);
	if (!ran || !*ran) {
		return ran ? rom::Result<std::optional<Names>>(std::nullopt) : std::unexpected(ran.error());
	}
	names.player = std::move(talk.player);
	names.rival = std::move(talk.rival);
	names.girl = talk.girl;
	return names;
}

}  // namespace

// The girl's look in the look table (docs/design/play.md, People).
constexpr std::uint16_t kGirlLook = 263;

int main(int argc, char **argv) {
	render::Api api = render::Api::Automatic;
	render::Settings settings = render::Settings::accurate();
	apps::PlayOptions options;
	options.zone = 3;
	std::string romPath = std::getenv("PT_ROM") != nullptr ? std::getenv("PT_ROM") : "";
	std::string picture, savePath;
	std::optional<script::Break> breakShown;
	std::optional<std::uint64_t> surfShown;  // the picture's player surfing, this many steps in
	std::optional<std::uint16_t> breakLast;
	std::vector<std::uint16_t> newName, newRival;
	bool newGame = false, girl = false, placed = false, lookGiven = false;
	std::optional<std::array<std::uint16_t, 3>> messageAsked;  // bank, message, page
	std::optional<std::size_t> messageLetters;
	apps::MessageBuffers buffers;
	bool software = false, touring = false, loadNow = false, talk = false, mute = false;
	KeysAt keysAt;  // --keys
	std::vector<platform::Window::PadPress> padPresses;  // --pad
	int speed = 1;
	std::uint64_t quitAfter = 0, frame = 10;
	double benchSeconds = 0, pace = 0;
	apps::HpDrain hpDrain = apps::HpDrain::Fast;
	std::uint64_t drainMs = 250;
	for (int i = 1; i < argc; ++i) {
		const std::string_view arg = argv[i];
		if (arg == "--software") {
			software = true;
			continue;
		}
		if (arg == "--talk") {
			talk = true;
			continue;
		}
		if (arg == "--tour") {
			touring = true;
			placed = true;
			continue;
		}
		if (arg == "--new-game") {
			newGame = true;
			continue;
		}
		if (arg == "--girl") {
			girl = true;
			continue;
		}
		if (arg == "--mute") {
			mute = true;
			continue;
		}
		if (arg == "--load-now") {
			loadNow = true;
			continue;
		}
		if (i + 1 >= argc) {
			return fail(std::string(arg) + " needs a value");
		}
		const std::string value = argv[++i];
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--save") {
			savePath = value;
		} else if (arg == "--name" || arg == "--rival") {
			auto &codes = arg == "--name" ? newName : newRival;
			codes.clear();
			for (const char c : value) {
				if (c < 'A' || c > 'Z' || codes.size() == 7) {
					return fail(std::string(arg) + " takes 1 to 7 capitals A-Z");
				}
				codes.push_back(static_cast<std::uint16_t>(0x12B + (c - 'A')));  // text.md, Characters
			}
		} else if (arg == "--zone") {
			placed = true;
			options.zone = static_cast<std::uint16_t>(std::strtoul(value.c_str(), nullptr, 10));
		} else if (arg == "--at") {
			placed = true;
			const auto comma = value.find(',');
			if (comma == std::string::npos) {
				return fail("--at takes X,Z");
			}
			options.at = std::array<std::int32_t, 2>{std::atoi(value.substr(0, comma).c_str()), std::atoi(value.substr(comma + 1).c_str())};
		} else if (arg == "--facing") {
			const std::array<std::string_view, 4> ways{"up", "down", "left", "right"};
			const auto way = std::ranges::find(ways, value);
			if (way == ways.end()) {
				return fail("--facing takes up, down, left or right");
			}
			options.facing = static_cast<sim::Facing>(way - ways.begin());
		} else if (arg == "--look") {
			options.look = static_cast<std::uint16_t>(std::strtoul(value.c_str(), nullptr, 10));
			lookGiven = true;
		} else if (arg == "--rules") {
			options.rules = value;
		} else if (arg == "--api") {
			api = value == "opengl" ? render::Api::OpenGl : render::Api::Vulkan;
		} else if (arg == "--mode") {
			settings = value == "enhanced" ? render::Settings::enhanced() : render::Settings::accurate();
		} else if (arg == "--speed") {
			speed = std::atoi(value.c_str());
		} else if (arg == "--steps") {
			quitAfter = std::strtoull(value.c_str(), nullptr, 10);
		} else if (arg == "--picture") {
			picture = value;
		} else if (arg == "--keys") {
			for (std::size_t at = 0; at < value.size();) {
				const std::size_t comma = std::min(value.find(',', at), value.size());
				const std::string key = value.substr(at, comma - at);
				const std::size_t colon = key.find(':');
				const auto action = colon == std::string::npos || colon + 2 != key.size()
										? std::nullopt
										: keyAction(key[colon + 1]);
				if (!action) {
					return fail("--keys takes STEP[-LAST]:KEY,... with KEY one of a b u d l r m");
				}
				const std::string steps = key.substr(0, colon);
				const std::size_t dash = steps.find('-');
				const std::uint64_t first = std::strtoull(steps.c_str(), nullptr, 10);
				const std::uint64_t last =
					dash == std::string::npos ? first : std::strtoull(steps.c_str() + dash + 1, nullptr, 10);
				if (last < first) {
					return fail("--keys: a key held to a step before its first");
				}
				keysAt.push_back({first, last, *action});
				at = comma + 1;
			}
		} else if (arg == "--pad") {
			for (std::size_t at = 0; at < value.size();) {
				const std::size_t comma = std::min(value.find(',', at), value.size());
				const std::string press = value.substr(at, comma - at);
				const std::size_t colon = press.find(':');
				if (colon == std::string::npos || colon + 1 == press.size()) {
					return fail("--pad takes POLL[-LAST]:BUTTON,... with BUTTON a gamepad button's name");
				}
				const std::string polls = press.substr(0, colon);
				const std::size_t dash = polls.find('-');
				const std::uint64_t first = std::strtoull(polls.c_str(), nullptr, 10);
				const std::uint64_t last =
					dash == std::string::npos ? first : std::strtoull(polls.c_str() + dash + 1, nullptr, 10);
				if (last < first) {
					return fail("--pad: a button held to a poll before its first");
				}
				padPresses.push_back({first, last, press.substr(colon + 1)});
				at = comma + 1;
			}
		} else if (arg == "--break") {
			const std::size_t comma = value.find(','), second = value.find(',', comma + 1);
			if (comma == std::string::npos) {
				return fail("--break takes KIND,FRAME[,LAST]");
			}
			breakShown = script::Break{static_cast<std::uint8_t>(std::strtoul(value.substr(0, comma).c_str(), nullptr, 10)), 0,
									   static_cast<std::uint16_t>(std::strtoul(value.substr(comma + 1).c_str(), nullptr, 10))};
			if (second != std::string::npos) {
				breakLast = static_cast<std::uint16_t>(std::strtoul(value.substr(second + 1).c_str(), nullptr, 10));
			}
		} else if (arg == "--surf") {
			surfShown = std::strtoull(value.c_str(), nullptr, 10);
		} else if (arg == "--message") {
			std::array<std::uint16_t, 3> asked{};
			std::size_t at = 0;
			for (std::size_t part = 0; part < 3; ++part) {
				const std::size_t comma = value.find(',', at);
				asked[part] = static_cast<std::uint16_t>(std::strtoul(value.substr(at, comma - at).c_str(), nullptr, 10));
				if (comma == std::string::npos && part < 2) {
					return fail("--message takes BANK,MESSAGE,PAGE");
				}
				at = comma + 1;
				if (part == 2 && comma != std::string::npos) {
					messageLetters = std::strtoull(value.substr(at).c_str(), nullptr, 10);
				}
			}
			messageAsked = asked;
		} else if (arg == "--buffer") {
			const std::size_t equals = value.find('=');
			const unsigned long n = std::strtoul(value.substr(0, equals).c_str(), nullptr, 10);
			if (equals == std::string::npos || n >= buffers.size()) {
				return fail("--buffer takes N=CODE,CODE... with N below " + std::to_string(buffers.size()));
			}
			for (std::size_t at = equals + 1; at < value.size();) {
				const std::size_t comma = std::min(value.find(',', at), value.size());
				buffers[n].push_back(static_cast<std::uint16_t>(std::strtoul(value.substr(at, comma - at).c_str(), nullptr, 16)));
				at = comma + 1;
			}
		} else if (arg == "--hp-drain") {
			if (value != "game" && value != "fast") {
				return fail("--hp-drain takes game or fast");
			}
			hpDrain = value == "game" ? apps::HpDrain::Game : apps::HpDrain::Fast;
		} else if (arg == "--hp-drain-ms") {
			drainMs = std::strtoull(value.c_str(), nullptr, 10);
		} else if (arg == "--bench") {
			benchSeconds = std::strtod(value.c_str(), nullptr);
		} else if (arg == "--pace") {
			pace = std::strtod(value.c_str(), nullptr);
		} else if (arg == "--frame") {
			frame = std::max<std::uint64_t>(1, std::strtoull(value.c_str(), nullptr, 10));
		} else if (arg == "--scale") {
			settings.scale = static_cast<std::uint32_t>(std::clamp(std::atoi(value.c_str()), 1, 8));
		} else {
			return fail("unknown argument: " + std::string(arg));
		}
	}
	if (romPath.empty()) {
		return fail("give the ROM: --rom or PT_ROM");
	}
	auto image = rom::Image::load(romPath);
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
	if (messageAsked) {
		// The box's picture alone, its transparent frame pixels magenta: for comparing with the game's.
		const auto [bank, index, page] = *messageAsked;
		auto fonts = tree.archive("graphic/pl_font.narc");
		auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
		auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
		auto banks = tree.archive("msgdata/pl_msg.narc");
		auto bankFile = banks ? banks->member(bank) : std::unexpected(banks.error());
		auto messages = font && bankFile ? formats::readBank(*bankFile, font->glyphs.size())
										 : std::unexpected(font ? bankFile.error() : font.error());
		auto art = apps::readMessageArt(tree);
		if (!messages || !art) {
			return fail(!messages ? messages.error().message : art.error().message);
		}
		if (index >= messages->size() || page >= apps::pagesOf((*messages)[index])) {
			return fail("no such message or page in bank " + std::to_string(bank));
		}
		if (picture.empty()) {
			return fail("--message writes to --picture OUT.ppm");
		}
		render::Picture box = apps::messagePicture((*messages)[index], page, *font, *art, buffers, {},
														 messageLetters.value_or(std::numeric_limits<std::size_t>::max()));
		for (std::size_t i = 0; i < box.rgba.size(); i += 4) {
			if (box.rgba[i + 3] == 0) {
				box.rgba[i] = box.rgba[i + 2] = 255;  // magenta: no 15-bit colour of the game is shown as exactly this
			}
		}
		return writePpm(picture, box) ? 0 : fail("cannot write " + picture);
	}
	std::optional<formats::Save> save;
	std::vector<std::uint8_t> saveBytes;
	if (!savePath.empty() && std::filesystem::exists(savePath)) {
		std::ifstream file(savePath, std::ios::binary);
		saveBytes.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
		if (!file && !file.eof()) {
			return fail("cannot read " + savePath);
		}
		auto read = formats::readSave(saveBytes);
		if (!read) {
			return fail(savePath + ": " + read.error().message);
		}
		save = std::move(*read);
	} else if (!savePath.empty() && placed) {
		return fail("cannot read " + savePath + ": there is no such file");
	}

	// The window and the controls come before the game, which the title decides.
	const bool windowed = picture.empty() && benchSeconds <= 0;
	bool padding = false;  // --pad: the field, its menu and battles are printed as they start
	const bool titled = windowed && !placed && !newGame;
	if (newGame && !windowed && newName.empty()) {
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
		auto made = platform::Window::create("pokemon-platinum-pc", {1024, 768}, api);
		if (!made) {
			return fail(made.error().message);
		}
		window = std::move(*made);
		if (!padPresses.empty()) {
			if (auto played = window->playPad(std::move(padPresses)); !played) {
				return fail(played.error().message);
			}
			padding = true;
		}
	}
	std::uint32_t titleFrames = 0;
	Speaker speaker(tree, mute);
	if (titled) {
		auto chosen = runTitle(*window, *controls, tree, save, settings);
		if (!chosen) {
			return fail(chosen.error().message);
		}
		if (!*chosen) {
			return 0;  // quit on the title
		}
		newGame = (*chosen)->choice == apps::MainMenuChoice::NewGame;
		titleFrames = (*chosen)->frames;
	}
	if (newGame && newName.empty()) {
		auto named = runIntro(*window, *controls, tree, settings, speaker);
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
		auto chip = newGameChip(tree, newName, newRival, girl, options, titleFrames);
		auto read = chip ? formats::readSave(*chip) : std::unexpected(chip.error());
		if (!read) {
			return fail("new game: " + read.error().message);
		}
		save = std::move(*read);
		saveBytes = std::move(*chip);
	}
	if (save && save->gender == 1 && !lookGiven) {
		options.look = kGirlLook;
	}
	if (save) {
		if (auto started = apps::startFromSave(*save, options); !started) {
			return fail(savePath + ": " + started.error().message);
		}
		options.saveFile = saveBytes;
	}
	apps::Tour tour;
	auto game = apps::Game::create(*image, options);
	if (!game) {
		return fail(game.error().message);
	}

	if (benchSeconds > 0) {
		auto device = render::Device::create({api, software});
		if (!device) {
			return fail(device.error().message);
		}
		auto renderer = render::Renderer::create(**device, settings);
		if (!renderer) {
			return fail(renderer.error().message);
		}
		auto drawing = apps::PlayDrawing::create(*renderer, *image, tree, cache, options);
		if (!drawing) {
			return fail(drawing.error().message);
		}
		(*drawing)->ahead = !loadNow;
		using Clock = std::chrono::steady_clock;
		const auto start = Clock::now();
		const auto until = start + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(benchSeconds));
		std::uint64_t steps = 0;
		std::size_t most = 0;
		// Where a step's time goes: the field's step, building the scene, the renderer's draw, the wait.
		Clock::duration inStep{}, inScene{}, inDraw{}, inWait{};
		while (Clock::now() < until) {
			for (std::uint64_t i = 0; i < frame; ++i, ++steps) {
				const auto t0 = Clock::now();
				if (auto stepped = (*game)->step(tour.next((*game)->state())); !stepped) {
					return fail(stepped.error().message);
				}
				const auto t1 = Clock::now();
				sim::FieldState shownState = (*game)->state();
			if (surfShown) {
				shownState.ride = sim::Ride::Surf;
				shownState.frames = *surfShown;
			}
			auto scene = (*drawing)->at(shownState, kAspect, (*game)->box());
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
		const sim::FieldState &s = (*game)->state();
		std::printf("{\"device\": \"%s\", \"hardware\": %s, \"scale\": %u, \"layout\": \"one\", \"frame\": %llu, "
					"\"steps\": %llu, \"seconds\": %.3f, \"steps_per_second\": %.1f, \"ms_per_step\": %.4f, \"rules\": \"%s\", "
					"\"drawn\": true, \"reload_ms\": 0, \"zone\": %u, \"triangles\": %zu, \"loads\": %zu, \"stalls\": %zu, \"longest_stall_ms\": %.1f, \"longest_call_ms\": %.1f, \"people\": %zu, \"end\": [%u, %d, %d], "
					"\"ms_per_step_in\": {\"step\": %.4f, \"scene\": %.4f, \"draw\": %.4f, \"wait\": %.4f}}\n",
					(*device)->name().c_str(), (*device)->hardware() ? "true" : "false", settings.scale,
					static_cast<unsigned long long>(frame), static_cast<unsigned long long>(steps), took, rate, 1000 / rate,
					lua::Rules::engine(), options.zone, most, (*drawing)->loads(), (*drawing)->stalls(), (*drawing)->longestStallMs(), (*drawing)->longestCallMs(), (*game)->state().people.size(), s.zone, s.x, s.z,
					perStep(inStep), perStep(inScene), perStep(inDraw), perStep(inWait));
		return 0;
	}

	if (!picture.empty()) {
		if (auto keyed = keysAt.empty() ? rom::Result<void>{} : stepWithKeys(**game, tree, keysAt, quitAfter); !keyed) {
			return fail(keyed.error().message);
		}
		for (std::uint64_t step = 0; keysAt.empty() && step < quitAfter; ++step) {
			if (auto stepped = talk ? (*game)->step({}, step == 0) : (*game)->step(tour.next((*game)->state())); !stepped) {
				return fail(stepped.error().message);
			}
		}
		auto device = render::Device::create({api, software});
		if (!device) {
			return fail(device.error().message);
		}
		auto renderer = render::Renderer::create(**device, settings);
		if (!renderer) {
			return fail(renderer.error().message);
		}
		auto drawing = apps::PlayDrawing::create(*renderer, *image, tree, cache, options);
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
			(*drawing)->showLift((*game)->state().lift);
			sim::FieldState shownState = (*game)->state();
			if (surfShown) {
				shownState.ride = sim::Ride::Surf;
				shownState.frames = *surfShown;
			}
			auto scene = (*drawing)->at(shownState, kAspect, (*game)->box());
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
		const sim::FieldState &s = (*game)->state();
		std::printf("zone %u, tile %d,%d, %zu triangles\n", s.zone, s.x, s.z, (*drawing)->triangles());
		return 0;
	}

	// The drawing goes before the renderer whose textures it holds.
	std::optional<render::Renderer> renderer;
	std::unique_ptr<apps::PlayDrawing> drawing;
	std::unique_ptr<apps::StarterDrawing> starterDrawing;
	std::unique_ptr<apps::SwirlDrawing> swirlDrawing;  // made at 800's first picture
	std::optional<apps::StarterScreen> starter;  // from 180 until the pick
	auto battle = apps::BattlePlay::create(*image, tree);
	if (!battle) {
		return fail(battle.error().message);
	}
	battle->setDrain(hpDrain, drainMs * 1'000'000);
	std::vector<std::uint16_t> playerName;
	for (const std::uint16_t code : options.playerName) {
		if (code == 0xFFFF) {
			break;
		}
		playerName.push_back(code);
	}
	battle->setPlayerName(playerName);
	auto menus = apps::FieldMenus::create(tree, std::move(playerName), &battle->data());
	if (!menus) {
		return fail(menus.error().message);
	}
	auto shop = apps::ShopPlay::create(tree);
	if (!shop) {
		return fail(shop.error().message);
	}
	auto records = apps::RecordsPlay::create(tree);
	if (!records) {
		return fail(records.error().message);
	}
	auto frontierRecord = apps::FrontierRecordPlay::create(tree);
	if (!frontierRecord) {
		return fail(frontierRecord.error().message);
	}
	auto tower = apps::TowerRecordPlay::create(tree);
	if (!tower) {
		return fail(tower.error().message);
	}
	auto trade = apps::TradePlay::create(tree, cache);
	if (!trade) {
		return fail(trade.error().message);
	}
	auto cutIn = apps::CutInPlay::create(*image, tree);
	if (!cutIn) {
		return fail(cutIn.error().message);
	}
	const auto makeDrawing = [&]() -> rom::Result<void> {
		battle->forget();
		menus->forget();
		shop->forget();
		records->forget();
		tower->forget();
		frontierRecord->forget();
		trade->forget();
		cutIn->forget();
		drawing.reset();
		starterDrawing.reset();
		swirlDrawing.reset();
		renderer.reset();
		auto made = render::Renderer::create(window->device(), settings);
		if (!made) {
			return std::unexpected(rom::Error{made.error().message});
		}
		renderer.emplace(std::move(*made));
		auto play = apps::PlayDrawing::create(*renderer, *image, tree, cache, options);
		if (!play) {
			return std::unexpected(play.error());
		}
		drawing = std::move(*play);
		auto starterMade = apps::StarterDrawing::create(*renderer, tree, cache);
		if (!starterMade) {
			return std::unexpected(starterMade.error());
		}
		starterDrawing = std::move(*starterMade);
		return {};
	};
	if (auto made = makeDrawing(); !made) {
		return fail(made.error().message);
	}

	// The field with the scripts' menus over it; the board takes the message box's place.
	const auto fieldScene = [&]() -> rom::Result<render::Scene> {
		const apps::Game &g = **game;
		// Both screens only the black backdrop (script-commands/300-399.md, Command 337); and the map closed by 504
		// until 161, where the game would show what the script opens next (O135).
		if (g.scripts().screensBlank || g.scripts().fieldClosed) {
			return render::Scene{};
		}
		if (starter) {
			return starterDrawing->scene(*starter, kAspect);
		}
		if (g.scripts().screen == script::Screen::Overlay121) {
			// 800's swirl has the top screen until the runner ends it (field-menus.md, The swirl).
			const apps::SwirlShot shot = apps::swirlAt(g.scripts().screenFrames);
			if (!shot.shown) {
				return render::Scene{};
			}
			if (!swirlDrawing) {
				auto made = apps::SwirlDrawing::create(*renderer, tree, cache);
				if (!made) {
					return std::unexpected(made.error());
				}
				swirlDrawing = std::move(*made);
			}
			return swirlDrawing->scene(shot);
		}
		if (trade->screen()) {
			return trade->scene(*renderer);  // the trade demo has the whole screen (trade.md, In play)
		}
		drawing->wearSavingLook(g.scripts().savingLook);
		drawing->showDoors(g.scripts().doors);
		drawing->showPropAnimation(g.scripts().propAnimation);
		drawing->showWalkways(g.scripts().walkways);
		drawing->showLift(g.state().lift);
		drawing->showBreak(g.scripts().breakEffect);
		if (records->open() || tower->open() || frontierRecord->open()) {
			// The records screens draw their own pictures over the field.
			auto overlays = records->open() ? records->overlays(*renderer, g)
							: tower->open() ? tower->overlays(*renderer, g)
											: frontierRecord->overlays(*renderer, g);
			if (!overlays) {
				return std::unexpected(overlays.error());
			}
			return drawing->at(g.state(), kAspect, apps::MessageBox{}, *overlays);
		}
		if (shop->open()) {
			// The mart draws its own lines.
			auto overlays = shop->overlays(*renderer, g);
			if (!overlays) {
				return std::unexpected(overlays.error());
			}
			return drawing->at(g.state(), kAspect, apps::MessageBox{}, *overlays);
		}
		const apps::UseFade fade = g.useFade();
		auto overlays = menus->overlays(*renderer, g.scripts(), g.box(), fade.white, fade.black);
		if (!overlays) {
			return std::unexpected(overlays.error());
		}
		const std::optional<script::CutIn> &shown = g.scripts().cutIn;
		const auto &party = g.wild().party;
		const bool female = shown && shown->slot < party.size() &&
							apps::isFemale(party[shown->slot], battle->data()).value_or(false);
		auto band = cutIn->overlay(*renderer, shown, g.scripts().gender == 1, female);
		if (!band) {
			return std::unexpected(band.error());
		}
		std::vector<apps::PlayDrawing::Overlay> all;
		if (*band) {
			all.push_back(**band);
		}
		all.insert(all.end(), overlays->begin(), overlays->end());
		return drawing->at(g.state(), kAspect, apps::FieldMenus::boardShown(g.scripts(), g.box()) ? apps::MessageBox{} : g.box(),
						   all);
	};
	// The field's cues: the zones' music, and the trainers' classes for battles.
	std::optional<apps::AudioCues> cues;
	if (speaker.on()) {
		if (auto tunes = apps::zoneMusic(tree); tunes) {
			cues.emplace(std::move(*tunes), &battle->data());
		} else {
			std::fprintf(stderr, "pt_play: no field music: %s\n", tunes.error().message.c_str());
		}
	}
	platform::Pacer pacer(platform::Window::now(), speed);
	std::vector<std::uint8_t> saved = (*game)->save();
	auto files = seen((*game)->rules());
	std::uint64_t lastLook = platform::Window::now(), steps = 0;
	bool broken = false;  // the rules failed: the field waits until they are fixed
	bool confirm = false;  // pressed, for the next step: a picture with no step keeps it
	std::string scriptError;
	std::vector<std::string> menuErrors;
	using input::Action;
	bool typing = false;  // 187's naming screen is open: typing goes to it, as in the opening's
	bool menuShown = false, battleShown = false;
	if (padding) {
		std::printf("pt_play --pad: the field at poll %llu, zone %u\n", static_cast<unsigned long long>(window->polls()),
					unsigned{(*game)->state().zone});
	}
	for (bool running = true; running;) {
		if (padding && menus->menu().has_value() != menuShown) {
			menuShown = !menuShown;
			std::printf("pt_play --pad: the field menu %s at poll %llu\n", menuShown ? "opens" : "closes",
						static_cast<unsigned long long>(window->polls()));
		}
		if (padding && battle->active(**game) != battleShown) {
			battleShown = !battleShown;
			std::printf("pt_play --pad: a battle %s at poll %llu\n", battleShown ? "begins" : "ends",
						static_cast<unsigned long long>(window->polls()));
		}
		if (const bool naming = menus->naming().has_value(); naming != typing) {
			window->setTextInput(naming);
			typing = naming;
		}
		for (const platform::Event &event : window->events()) {
			const bool key = event.kind == platform::Event::Kind::KeyDown || event.kind == platform::Event::Kind::KeyUp;
			if (event.kind == platform::Event::Kind::Quit) {
				running = false;
			} else if (event.kind == platform::Event::Kind::FocusLost) {
				controls->releaseAll();
			} else if (typing && event.kind == platform::Event::Kind::Text) {
				for (const char c : event.key) {
					if (const auto code = apps::typedCode(static_cast<unsigned char>(c))) {
						menus->type(*code);
					}
				}
			} else if (typing && key && (event.key.size() == 1 || event.key == "Space")) {
				continue;
			} else if (const auto change = platform::change(event)) {
				controls->apply(*change);
			}
		}
		const input::Actions pressed = controls->takePressed();
		confirm = confirm || input::has(pressed, Action::Confirm);
		if (input::has(pressed, Action::Quit)) {
			running = false;
		}
		if (input::has(pressed, Action::Fullscreen)) {
			window->toggleFullscreen();
		}
		if (input::has(pressed, Action::Faster) || input::has(pressed, Action::Slower)) {
			pacer.setSpeed(pacer.speed() + (input::has(pressed, Action::Faster) ? 1 : 0) - (input::has(pressed, Action::Slower) ? 1 : 0),
						   platform::Window::now());
		}
		if (input::has(pressed, Action::Drain)) {
			// Drawing only: the battle's state is the same with either (pc.md R5).
			battle->setDrain(battle->drain() == apps::HpDrain::Fast ? apps::HpDrain::Game : apps::HpDrain::Fast, drainMs * 1'000'000);
		}
		if (input::has(pressed, Action::Save)) {
			saved = (*game)->save();
		}
		if (input::has(pressed, Action::Load)) {
			if (auto loaded = (*game)->load(saved); !loaded) {
				std::fprintf(stderr, "pt_play: the saved state: %s\n", loaded.error().message.c_str());
			}
		}
		if (input::has(pressed, Action::Screens) || input::has(pressed, Action::Mode)) {
			// Render settings only: the field goes on as it was.
			if (input::has(pressed, Action::Screens)) {
				settings.layout = settings.layout == render::Layout::One ? render::Layout::Both : render::Layout::One;
			}
			if (input::has(pressed, Action::Mode)) {
				const render::Layout layout = settings.layout;
				settings = settings.scale == 1 ? render::Settings::enhanced() : render::Settings::accurate();
				settings.layout = layout;
			}
			if (auto made = makeDrawing(); !made) {
				return fail(made.error().message);
			}
		}
		if (platform::Window::now() - lastLook >= 250'000'000) {
			lastLook = platform::Window::now();
			if (auto now = seen((*game)->rules()); now != files) {
				files = std::move(now);
				if (auto reloaded = (*game)->reload(); !reloaded) {
					std::fprintf(stderr, "pt_play: the rules did not load; fix them and save: %s\n", reloaded.error().message.c_str());
				} else {
					std::fprintf(stderr, "pt_play: rules reloaded\n");
					broken = false;
				}
			}
		}
		// Every step is drawn, however many there are for this picture (R1).
		const std::uint64_t due = broken ? 0 : pacer.due(platform::Window::now());
		const sim::FieldInput input = input::fieldInput(controls->held());
		input::Actions battlePressed = pressed;  // the menu takes a press once, on the picture's first step
		for (std::uint64_t i = 0; i < due && running; ++i) {
			(*game)->countFrame();
			bool fieldStepped = false, menuStepped = false, battleStepped = false, shopStepped = false;
			bool recordsStepped = false, towerStepped = false, frontierStepped = false;
			// Opened by 180; a state loaded without it closes it.
			if (starter.has_value() != (*game)->scripts().starterScreen) {
				starter = (*game)->scripts().starterScreen ? std::optional<apps::StarterScreen>(apps::StarterScreen{}) : std::nullopt;
			}
			if (starter) {
				// The starter screen has the frame: the field and its scripts wait (starter-screen.md, In play).
				confirm = false;
				apps::stepStarter(*starter, std::exchange(battlePressed, {}), starterDrawing->text());
				if (starter->stage == apps::StarterStage::Done) {
					if (auto chosen = (*game)->chooseStarter(starter->cursor); !chosen) {
						std::fprintf(stderr, "pt_play: %s\n", chosen.error().message.c_str());
					}
					starter.reset();
				}
			} else if (battle->active(**game)) {
				// The battle has the frame: the field waits (pc.md R2, R3).
				confirm = false;
				battleStepped = true;
				if (auto stepped = battle->step(**game, std::exchange(battlePressed, {}), platform::Window::now()); !stepped) {
					std::fprintf(stderr, "pt_play: %s\n", stepped.error().message.c_str());
				}
			} else if (auto shopped = shop->step(**game, battlePressed); !shopped || *shopped) {
				// The mart has the frame: the field waits.
				if (!shopped) {
					std::fprintf(stderr, "pt_play: %s\n", shopped.error().message.c_str());
				}
				battlePressed = {};
				confirm = false;
				shopStepped = true;
			} else if (frontierRecord->step(**game, battlePressed)) {
				// The Battle Frontier's record has the frame: the field and 712's script wait.
				battlePressed = {};
				confirm = false;
				frontierStepped = true;
			} else if (tower->step(**game, battlePressed)) {
				// The Battle Tower's record has the frame: the field and 473's script wait.
				battlePressed = {};
				confirm = false;
				towerStepped = true;
			} else if (records->step(**game, battlePressed)) {
				// The records screen has the frame: the field and 437's script wait.
				battlePressed = {};
				confirm = false;
				recordsStepped = true;
			} else if (apps::stepMenusInPlay(*menus, **game, std::exchange(battlePressed, {}), controls->held(), menuErrors)) {
				// The field menu has the frame: the field waits.
				confirm = false;
				menuStepped = true;
				for (const std::string &e : std::exchange(menuErrors, {})) {
					std::fprintf(stderr, "pt_play: %s\n", e.c_str());
				}
			} else if (auto stepped = [&] {
						   // Y uses the registered item before the field's step, on the picture's first step.
						   if (i == 0 && !touring && input::has(pressed, Action::Item)) {
							   if (auto used = (*game)->pressItem(); !used) {
								   std::fprintf(stderr, "pt_play: Y: %s\n", used.error().message.c_str());
							   }
						   }
						   return (*game)->step(touring ? tour.next((*game)->state()) : input, std::exchange(confirm, false),
												input::has(controls->held(), Action::Confirm));
					   }();
					   !stepped) {
				std::fprintf(stderr, "pt_play: the rules failed; fix them and save: %s\n", stepped.error().message.c_str());
				broken = true;
				break;
			} else {
				fieldStepped = true;
				if ((*game)->scripts().saveAsked) {
					// The save script's 301: the file is written at once, where the game holds its loop for the write.
					auto bytes = (*game)->saveBytes();
					auto written = bytes ? writeAtomically(savePath, *bytes) : std::unexpected(bytes.error());
					if (!written) {
						std::fprintf(stderr, "pt_play: the game was not saved: %s\n", written.error().message.c_str());
					}
					(*game)->saveFinished(written ? std::optional(std::move(*bytes)) : std::nullopt);
				}
			}
			// 553's demo follows the request the step left (trade.md, In play).
			auto traded = trade->step(**game);
			if (!traded) {
				std::fprintf(stderr, "pt_play: %s\n", traded.error().message.c_str());
			}
			const bool tradeShown = traded && *traded;
			if (cues) {
				const script::ScriptState &told = (*game)->scripts();
				const bool swirlSound = told.screen == script::Screen::Overlay121 &&
										told.screenFrames == apps::kSwirlSoundFrame;
				static constexpr std::array<std::uint16_t, 1> kSwirl{apps::kSwirlSound};
				const auto more = tradeShown      ? std::span<const std::uint16_t>(trade->sounds())
								  : starter       ? std::span<const std::uint16_t>(starter->sounds)
								  : swirlSound    ? std::span<const std::uint16_t>(kSwirl)
								  : menuStepped   ? std::span<const std::uint16_t>(menus->sounds())
								  : battleStepped ? std::span<const std::uint16_t>(battle->sounds())
								  : shopStepped   ? std::span<const std::uint16_t>(shop->sounds())
								  : recordsStepped ? std::span<const std::uint16_t>(records->sounds())
								  : towerStepped   ? std::span<const std::uint16_t>(tower->sounds())
								  : frontierStepped ? std::span<const std::uint16_t>(frontierRecord->sounds())
												  : std::span<const std::uint16_t>();
				apps::AudioCue cue = cues->next(**game, fieldStepped, more);
				if (starter && starter->cry) {
					cue.cries.push_back(*starter->cry);
				}
				if (menuStepped && menus->hatchCry()) {
					cue.cries.push_back(*menus->hatchCry());
				}
				if (menus->credits()) {
					cue.battle = apps::kCreditsMusic;
				}
				if (menus->fame()) {
					// The Hall of Fame's music holds the field's (field-menus.md, The Hall of Fame).
					cue.battle = apps::kFameMusic;
					if (menuStepped && menus->fameCry()) {
						cue.cries.push_back(*menus->fameCry());
					}
				}
				if (tradeShown) {
					// The demo's music holds the field's, as a battle's does.
					cue.battle = trade->screen()->music;
					cue.cries.insert(cue.cries.end(), trade->cries().begin(), trade->cries().end());
				}
				if (battleStepped) {
					cue.cries.insert(cue.cries.end(), battle->cries().begin(), battle->cries().end());
					cue.panned.insert(cue.panned.end(), battle->panned().begin(), battle->panned().end());
				}
				speaker.hear(cue);
			}
			auto scene = battle->active(**game) && battle->drawable() ? battle->scene(*renderer, platform::Window::now())
																	   : fieldScene();
			if (!scene) {
				return fail(scene.error().message);
			}
			if (auto drawn = renderer->draw(*scene); !drawn) {
				return fail(drawn.error().message);
			}
			if ((*game)->scriptError() != scriptError) {
				scriptError = (*game)->scriptError();
				std::fprintf(stderr, "pt_play: a script stopped and was dropped: %s\n", scriptError.c_str());
			}
			++steps;
			running = quitAfter == 0 || steps < quitAfter;
		}
		if (due == 0) {
			// Nothing stepped: the picture still shows where the player is, as after a reload.
			auto scene = battle->active(**game) && battle->drawable() ? battle->scene(*renderer, platform::Window::now())
																	   : fieldScene();
			if (!scene) {
				return fail(scene.error().message);
			}
			if (auto drawn = renderer->draw(*scene); !drawn) {
				return fail(drawn.error().message);
			}
		}
		speaker.feed();
		if (auto shown = window->present(*renderer); !shown) {
			return fail(shown.error().message);
		}
		if (auto ended = renderer->endPicture(); !ended) {
			return fail(ended.error().message);
		}
		drawing->pictureEnded();
		starterDrawing->pictureEnded();
		battle->pictureEnded();
		menus->pictureEnded();
		shop->pictureEnded();
		records->pictureEnded();
		tower->pictureEnded();
		frontierRecord->pictureEnded();
		trade->pictureEnded();
		cutIn->pictureEnded();
		const sim::FieldState &s = (*game)->state();
		window->setTitle("pokemon-platinum-pc  zone " + std::to_string(s.zone) + "  " + std::to_string(s.x) + "," +
							std::to_string(s.z) + "  " + std::to_string(pacer.speed()) + "x  " +
							std::to_string(drawing->triangles()) + " triangles" + (battle->drain() == apps::HpDrain::Fast ? "" : "  HP drain: game") + (broken ? "  rules failed" : "") +
							(scriptError.empty() ? "" : "  script stopped: " + scriptError));
	}
	return 0;
}
