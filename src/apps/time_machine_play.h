#pragma once

// The time machine in pt_play's window (docs/design/time-machine.md): it records what each step is given, takes the
// moments, and works the screen that goes back. The window asks it, and gives it only what it holds itself.

#include <cstdint>
#include <deque>
#include <filesystem>
#include <utility>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "apps/battle_screen.h"
#include "apps/incident.h"
#include "apps/play.h"
#include "apps/play_drawing.h"
#include "apps/time_machine.h"
#include "apps/time_machine_screen.h"
#include "render/renderer.h"

namespace pt::apps {

class TimePlay {
public:
	// `data`: the player's data folder; none, and going back works but nothing left behind is kept.
	[[nodiscard]] static rom::Result<TimePlay> create(const rom::Image &image, const fs::Tree &tree,
													  std::optional<std::filesystem::path> data, const PlayOptions &options);

	// A step is about to run with `in`.
	void record(const StepInput &in) { machine_.record(in); }
	// The step has run. `whole`: the game's state, with what `memory` gives, brings play back from here.
	void stepped(const Game &game, bool whole, const std::function<std::vector<std::uint8_t>()> &memory = {});
	// The game's state was replaced outside a step's rules: loaded, or play's own way out of an error.
	void replaced(const Game &game) { machine_.replaced(game.save()); }
	// Play starts at step `step` of an incident.
	void startAt(std::uint64_t step) { machine_.startAt(step); }
	// The game was saved to the disk.
	void saved() { ++saves_; }
	// A notice or a script's error, for the incident's text; the last few are kept.
	void note(const std::string &text);

	[[nodiscard]] bool open() const { return screen_.has_value(); }
	enum class Did : std::uint8_t { Nothing, Has, Went };
	// The picture's presses: opens the screen on the rewind action, or steps it. Has: the screen has the presses, and
	// play waits. Went: `game` is at the moment chosen, and every screen beside it must start afresh.
	Did step(Game &game, const input::Actions &pressed);
	// What the chosen moment looks like: a game of its own, loaded from it; none when there is no moment.
	[[nodiscard]] const Game *shown() const { return showing_ ? viewer_.get() : nullptr; }
	// The shown moment's battle, when it is in one.
	[[nodiscard]] std::optional<rom::Result<render::Scene>> battleScene(render::Renderer &renderer);
	// `scene` with the panel over it. It views this object until the next call.
	[[nodiscard]] render::Scene over(render::Renderer &renderer, const render::Scene &scene);
	void pictureEnded();
	// Lets go of its textures, before the renderer goes.
	void forget();

	[[nodiscard]] const TimeMachine &machine() const { return machine_; }
	[[nodiscard]] const std::optional<TimeScreen> &screen() const { return screen_; }

	// What the screens remembered at the moment play went to (Moment::memory); empty when it is not known.
	[[nodiscard]] std::vector<std::uint8_t> takeMemory() { return std::exchange(memory_, {}); }

	// The save-state keys' state (F5 and F9), which outlives the window's screens.
	std::vector<std::uint8_t> quick;

private:
	TimePlay(const rom::Image &image, const fs::Tree &tree, formats::Font font) : image_(&image), tree_(&tree), font_(std::move(font)) {}
	void openScreen();
	void source();   // puts the moments of the screen's source in
	void showMoment();  // loads the chosen moment into the viewer
	// Writes what is left behind: play's moments from step `from` on, and now.
	[[nodiscard]] rom::Result<std::filesystem::path> leave(const Game &game, std::uint64_t from, const std::string &why);
	[[nodiscard]] bool goBack(Game &game);

	const rom::Image *image_;
	const fs::Tree *tree_;
	formats::Font font_;
	std::vector<std::vector<std::uint16_t>> places_;  // each zone's name, in character codes
	PlayOptions options_;
	std::optional<std::filesystem::path> folder_;  // the incidents'
	std::shared_future<std::string> romHash_;      // made beside play: it takes a while
	std::uint32_t saves_ = 0;
	std::deque<std::string> notes_;
	TimeMachine machine_;
	std::vector<std::uint8_t> memory_;
	std::optional<TimeScreen> screen_;
	std::vector<std::filesystem::path> incidents_;
	bool unkept_ = false;  // what is left behind could not be written, and the player was told: the next confirm goes
	std::unique_ptr<Game> viewer_;  // made as the screen first opens
	std::optional<BattlePlay> battle_;  // the viewer's, made at the first moment in a battle
	bool showing_ = false, inBattle_ = false;
	std::deque<render::Texture> textures_;  // the panel now and the two before it, which the device may still read
	render::Picture panel_;
	std::vector<render::Vertex> vertices_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
};

}  // namespace pt::apps
