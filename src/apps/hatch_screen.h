#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/menu_window.h"
#include "apps/play.h"
#include "assets/battle_art.h"
#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "rom/rom.h"

// Command 428's scene (docs/design/field-menus.md, The hatch scene): the egg shakes, cracks and breaks in a white
// flash, the Pokémon appears with its cry, and the player is asked whether to nickname it.
namespace pt::apps {

// One of the egg's four shakes, from overlay 119's tables (field-menus.md, The hatch scene): the egg's steps in x and
// y and its scale, one entry every kHatchTickFrames; each list ends where the table's does.
struct HatchShake {
	std::vector<std::int16_t> xs, ys;
	std::vector<float> scaleX, scaleY;
};
inline constexpr std::size_t kHatchShakes = 4;

// The scene's art: egg_data.narc's background (BG3) and its colours, the egg's and the streaks' sprites, and the
// shakes.
struct HatchArt {
	formats::g2d::Tiles backTiles;
	formats::g2d::Screen backScreen;
	formats::g2d::Palettes backColors;
	formats::g2d::Cells eggCells, streakCells;
	formats::g2d::Animations eggAnimations, streakAnimations;
	formats::g2d::Tiles eggTiles, streakTiles;
	formats::g2d::Palettes eggColors, streakColors;
	std::array<HatchShake, kHatchShakes> shakes;
};
[[nodiscard]] rom::Result<HatchArt> readHatchArt(const rom::Image &image, const fs::Tree &tree);

// The field ticks every other frame: the egg moves and the colours fade by ticks.
inline constexpr std::uint32_t kHatchTickFrames = 2;
// Sounds and the frames after 428 they start on (tools/harness/menu_hatch.py): four shakes, the egg breaking, the
// cry. The fanfare after the cry (O108) is not played.
inline constexpr std::uint16_t kHatchShakeSound = 0x714, kHatchBreakSound = 0x707;
inline constexpr std::array<std::uint32_t, 4> kHatchShakeSoundFrames{97, 123, 159, 211};
inline constexpr std::uint32_t kHatchBreakFrame = 273, kHatchCryFrame = 424;
// The sound of an answer to the nickname question.
inline constexpr std::uint16_t kHatchAnswerSound = 0x5DC;

// What the scene shows `frame` frames after 428, up to the cry: the fade from black (16ths), the white flash (16ths
// toward white) and the Pokémon's own, the egg (its animation, its top left's offset and its scale), the streaks' rows
// and which are shown, and whether the Pokémon and the message window are shown.
struct HatchShot {
	std::uint8_t black = 0, white = 0;
	bool egg = true;
	std::uint8_t eggAnimation = 0;
	std::int32_t eggX = 0, eggY = 0;
	float scaleX = 1, scaleY = 1;
	std::uint8_t pokemonWhite = 0;
	bool topStreak = true, bottomStreak = true;
	std::int32_t streakTop = 0, streakBottom = 0;
	bool pokemon = false, window = false;
	bool operator==(const HatchShot &) const = default;
};
[[nodiscard]] HatchShot hatchShotAt(const std::array<HatchShake, kHatchShakes> &shakes, std::uint32_t frame);

// The scene as the player goes through it: its frames, then the two messages (bank 357's entries 0 and 1, buffer 0
// the species' name) at the text speed, the YES/NO list (entries 2 and 3), the answer and the fade to black.
inline constexpr std::uint16_t kHatchBank = 357;
inline constexpr std::array<std::uint16_t, 4> kHatchEntries{0, 1, 2, 3};
class HatchScreen {
public:
	// `letterFrames`, the frames a letter takes at the player's text speed; `name`, the species' name.
	HatchScreen(std::array<formats::Message, 4> entries, std::vector<std::uint16_t> name, std::uint8_t letterFrames);
	// One frame, with the presses: Up and Down move the list's cursor, Confirm answers, Cancel answers NO.
	void step(const input::Actions &pressed, const input::Actions &held);
	[[nodiscard]] std::uint32_t frame() const { return frame_; }
	[[nodiscard]] HatchShot shot(const std::array<HatchShake, kHatchShakes> &shakes) const;
	// The sounds the last step started, and whether it started the cry.
	[[nodiscard]] const std::vector<std::uint16_t> &sounds() const { return sounds_; }
	[[nodiscard]] bool cried() const { return cried_; }
	// The message shown (0 or 1) and its letters printed; none before the cry.
	[[nodiscard]] std::optional<std::uint8_t> message() const { return message_; }
	[[nodiscard]] std::size_t letters() const { return box_.letters; }
	// The list's cursor while it is open (0 YES).
	[[nodiscard]] std::optional<std::uint8_t> list() const { return list_; }
	// The answer once given, and whether the scene has ended (the fade to black is done): YES then opens the naming
	// screen.
	[[nodiscard]] std::optional<bool> answer() const { return answer_; }
	[[nodiscard]] bool ended() const;
	[[nodiscard]] const std::array<formats::Message, 4> &entries() const { return entries_; }
	[[nodiscard]] const MessageBuffers &buffers() const { return buffers_; }

private:
	std::array<formats::Message, 4> entries_;
	MessageBuffers buffers_;
	std::uint8_t letterFrames_ = 1;
	std::uint32_t frame_ = 0;
	MessageBox box_;
	std::optional<std::uint8_t> message_, list_;
	std::optional<bool> answer_;
	std::uint32_t answeredAt_ = 0;
	std::vector<std::uint16_t> sounds_;
	bool cried_ = false;
};

// The scene's upper screen: the background, the egg or the streaks, the Pokémon's front sprite at (128, 96) lowered
// by its blank rows, the message window, the list, then the white flash and the fade.
struct HatchLook {
	const HatchArt *art = nullptr;
	const assets::PokemonSprite *pokemon = nullptr;
	const formats::Font *font = nullptr;
	const MessageArt *text = nullptr;
	const MenuArt *menu = nullptr;
};
[[nodiscard]] render::Picture hatchPicture(const HatchLook &look, const HatchScreen &screen);

}  // namespace pt::apps
