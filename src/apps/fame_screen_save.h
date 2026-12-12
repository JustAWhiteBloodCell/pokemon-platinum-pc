#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/play_message.h"
#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "render/types.h"
#include "rom/rom.h"

// Command 176's save screen between the Hall of Fame and the credits (docs/design/field-menus.md, The game clear's
// save): on black, the field's message box prints bank 213's saving line with the turning clock, then the saved line.

namespace pt::apps {

inline constexpr std::uint16_t kClearSaveBank = 213;
inline constexpr std::uint16_t kClearSavingEntry = 15, kClearSavedEntry = 16, kClearUnsavedEntry = 18;
inline constexpr std::uint16_t kClearSavedSound = 0x61B;
// The clock: member 23 of graphic/pl_winframe.narc, 8 pictures of 2 x 2 tiles in the frame's colours, at the box's
// tile (30, 3), over the frame's right edge; the next picture every 16 frames.
inline constexpr std::size_t kClockMember = 23;
inline constexpr std::uint32_t kClockPictures = 8, kClockFrames = 16;

// The box's art in the player's frame style, the clock's tiles, the saving line and the line the save's result picks
// (entry 16 with the player's name in buffer 0, or entry 18 when the write failed).
struct ClearSaveArt {
	MessageArt box;
	formats::g2d::Tiles clock;
	formats::Message saving, result;
	MessageBuffers buffers;
};
[[nodiscard]] rom::Result<ClearSaveArt> readClearSaveArt(const fs::Tree &tree, const std::vector<formats::Message> &bank,
														 std::uint8_t style, bool saved,
														 const std::vector<std::uint16_t> &name);

// What the screen shows on a frame: the box (none before it opens), which line and how many of its letters, the
// clock's picture, and the fade to black (16ths).
struct ClearSaveShot {
	bool box = false, result = false;
	std::size_t letters = 0;
	std::optional<std::uint32_t> clock;
	std::uint8_t black = 0;
	bool operator==(const ClearSaveShot &) const = default;
};

class ClearSaveScreen {
public:
	// `saving` and `result` are the two lines' letters with their line breaks (lineBreaksOf); `letterFrames` the
	// player's text speed (sim::options::letterFrames).
	ClearSaveScreen(std::vector<bool> saving, std::vector<bool> result, std::uint8_t letterFrames);
	// One frame. The screen takes no keys.
	void step();
	[[nodiscard]] ClearSaveShot shot() const;
	// The sound this frame started: 0x61B once the saved line is out.
	[[nodiscard]] std::optional<std::uint16_t> sound() const;
	// The fade out has ended: the credits start.
	[[nodiscard]] bool ended() const;

private:
	MessageBox saving_, result_;
	std::uint8_t letterFrames_;
	std::uint32_t frame_ = 0;
	std::optional<std::uint32_t> savingOut_, resultOut_;  // the frames each line's last letter printed
};

// The screen's picture: black, the box at the screen's row 144 under the fade.
[[nodiscard]] render::Picture clearSavePicture(const ClearSaveArt &art, const formats::Font &font,
											   const ClearSaveShot &shot);

}  // namespace pt::apps
