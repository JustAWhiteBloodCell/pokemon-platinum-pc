#pragma once

// What pt_play's files share: its arguments, the title and Rowan's talk, the audio, the runs without a window, and the
// play in the window.

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "apps/battle_screen.h"
#include "apps/game_audio.h"
#include "apps/play.h"
#include "apps/title_screen.h"
#include "cache/store.h"
#include "input/controls.h"
#include "platform/window.h"
#include "render/renderer.h"

namespace pt::play {

inline constexpr float kAspect = 4.0f / 3;  // the DS's screen

// The girl's look in the look table (docs/design/play.md, People).
inline constexpr std::uint16_t kGirlLook = 263;

int fail(const std::string &message);

// --keys: a press on step `first`, held to step `last`.
struct KeyAt {
	std::uint64_t first = 0, last = 0;
	input::Action action{};
};
using KeysAt = std::vector<KeyAt>;

// What the command line asked for (pt_play.cpp's usage).
struct Args {
	render::Api api = render::Api::Automatic;
	render::Settings settings = render::Settings::accurate();
	apps::PlayOptions options;
	std::string romPath, picture, savePath;
	std::optional<script::Break> breakShown;
	std::optional<std::uint64_t> surfShown;  // the picture's player surfing, this many steps in
	std::optional<std::uint16_t> breakLast;
	std::vector<std::uint16_t> newName, newRival;
	bool newGame = false, girl = false, placed = false, lookGiven = false;
	std::optional<std::array<std::uint16_t, 3>> messageAsked;  // bank, message, page
	std::optional<std::size_t> messageLetters;
	apps::MessageBuffers buffers;
	bool software = false, touring = false, loadNow = false, talk = false, mute = false;
	bool continuing = false;  // --continue
	KeysAt keysAt;  // --keys
	std::vector<platform::Window::PadPress> padPresses;  // --pad
	int speed = 1;
	std::uint64_t quitAfter = 0, frame = 10;
	double benchSeconds = 0, pace = 0;
	apps::HpDrain hpDrain = apps::HpDrain::Fast;
	std::uint64_t drainMs = 250;
};

// The arguments, or what is wrong with them.
rom::Result<Args> parseArgs(int argc, char **argv);

// --message: the box's picture alone into --picture.
int writeMessage(const fs::Tree &tree, const Args &args);

bool writePpm(const std::string &path, const render::Picture &picture);

// The file's bytes replaced whole or not at all: written beside it, then renamed over it.
rom::Result<void> writeAtomically(const std::filesystem::path &path, std::span<const std::uint8_t> bytes);

// The newest change to the rules' files, or to their number: a reason to reload.
std::vector<std::pair<std::filesystem::path, std::filesystem::file_time_type>> seen(const std::filesystem::path &folder);

// A new game's save file, from the game's clock and the frames the title ran (new-game.md, Inputs), with the player
// on the start location's tile as the first save writes it.
rom::Result<std::vector<std::uint8_t>> newGameChip(const fs::Tree &tree, std::span<const std::uint16_t> name,
												   std::span<const std::uint16_t> rival, bool girl,
												   const apps::PlayOptions &options, std::uint32_t frames);

struct TitleChoice {
	apps::MainMenuChoice choice;
	std::uint32_t frames;  // that the title and menu ran
};

// The title and the main menu in the window until CONTINUE or NEW GAME; none when the player quits.
rom::Result<std::optional<TitleChoice>> runTitle(platform::Window &window, input::Controls &controls, const fs::Tree &tree,
												 const std::optional<formats::Save> &save, const render::Settings &settings);

struct Names {
	std::vector<std::uint16_t> player, rival;
	bool girl = false;
	std::uint32_t frames = 0;  // that the talk ran
};

// The audio device and what plays on it. Audio runs at 1x on the device's clock whatever the speed: it hears the cues
// the steps leave and never holds a step (play-audio.md, Speed). Without a device it hears nothing.
class Speaker {
public:
	Speaker(const fs::Tree &tree, bool mute);
	Speaker(const Speaker &) = delete;
	Speaker &operator=(const Speaker &) = delete;
	~Speaker();
	[[nodiscard]] bool on() const { return audio_.has_value(); }
	void hear(const apps::AudioCue &cue);
	// Keeps the device about three pictures ahead.
	void feed();

private:
	void failed(const rom::Error &e);
	std::optional<apps::GameAudio> audio_;
	SDL_AudioStream *out_ = nullptr;
	std::vector<std::int16_t> chunk_ = std::vector<std::int16_t>(2 * 512);
	std::string error_;
};

// Rowan's talk, with the naming screen for each name (docs/design/intro.md); none when the player quits.
rom::Result<std::optional<Names>> runIntro(platform::Window &window, input::Controls &controls, const fs::Tree &tree,
										   const render::Settings &settings, Speaker &speaker);

// The runs without a window: --bench's measure and --picture's.
int runBench(const rom::Image &image, const fs::Tree &tree, cache::Store *cache, const Args &args, apps::Game &game);
int runPicture(const rom::Image &image, const fs::Tree &tree, cache::Store *cache, Args &args, apps::Game &game);

// How the play in the window ended: the player quit, it failed (and said why), or the credits ended and the game
// goes back to the title.
enum class Ended : std::uint8_t { Quit, Failed, Title };

struct InWindow {
	platform::Window &window;
	input::Controls &controls;
	Speaker &speaker;
	bool padding = false;  // --pad: the field, its menu and battles are printed as they start
};

Ended runWindow(InWindow in, const rom::Image &image, const fs::Tree &tree, cache::Store *cache, Args &args,
				apps::Game &game);

}  // namespace pt::play
