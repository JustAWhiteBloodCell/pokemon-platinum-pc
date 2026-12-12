#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "formats/g2d.h"
#include "formats/model_texture.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "rom/rom.h"

// Command 176's Hall of Fame scene (docs/design/field-menus.md, The Hall of Fame): each party member that is not an
// egg slides in behind a window with its cry and its lines, then the player and the whole party stand together until
// A or B.
namespace pt::apps {

// The scene's art: graphic/dendou_demo.narc's tiles (member 3) for its two layers, the backdrop behind each member
// (screen 0), the group's (screen 1), the frame around the window (screen 2) and the colours (member 4, rows 0-2;
// the text is row 1's colours 1 and 2).
struct FameArt {
	formats::g2d::Tiles tiles;
	formats::g2d::Screen memberBack, groupBack, frame;
	formats::g2d::Palettes colors;
};
[[nodiscard]] rom::Result<FameArt> readFameArt(const fs::Tree &tree);

// A trainer class's front picture, poketool/trgra/trfgra.narc member class x 5 (tiles) in member class x 5 + 1's
// colours: 80 x 80, colour 0 clear. The player's is class 0, or 1 for a girl.
[[nodiscard]] rom::Result<formats::Image> trainerFront(const fs::Tree &tree, std::uint16_t trainerClass);

// What the scene shows of one member: bank 351's entry 1, 2 or 3 by its gender with its species' name and level, its
// nickname above, and under the trainer's name its origin, one of entries 5-11 with a place's name in buffer 0;
// none where the engine does not know it.
struct FameMember {
	std::uint16_t species = 0;
	std::vector<std::uint16_t> nickname, speciesName;
	std::uint8_t level = 1;
	std::uint8_t gender = 0;  // 0 male, 1 female, 2 neither
	std::optional<std::uint8_t> origin;
	std::vector<std::uint16_t> place;
};
// The trainer's line under the group (entry 13): the name, the trainer id and the play time.
struct FameTrainer {
	std::vector<std::uint16_t> name;
	std::uint16_t id = 0;
	std::uint16_t hours = 0;
	std::uint8_t minutes = 0;
};

inline constexpr std::uint16_t kFameBank = 351;
inline constexpr std::size_t kFameEntries = 14;
inline constexpr std::uint16_t kFameMusic = 0x493;  // started as the scene opens

// One line of text: its letters, centred in the column from `left`, `width` wide, its top at `y`.
struct FameLine {
	std::vector<std::uint16_t> codes;
	std::int32_t left = 0, width = 0, y = 0;
	bool operator==(const FameLine &) const = default;
};
// A sprite's middle: party member `member`'s front picture.
struct FameSprite {
	std::size_t member = 0;
	std::int32_t x = 0, y = 0;
	bool operator==(const FameSprite &) const = default;
};
// The window where the backdrop and the sprites show, from left to right and top to bottom, each end not included;
// empty where an end is not past the other.
struct FameWindow {
	std::int32_t left = 0, right = 0, top = 0, bottom = 0;
	bool operator==(const FameWindow &) const = default;
	[[nodiscard]] bool empty() const { return right <= left || bottom <= top; }
};
// What the screen shows on a frame: the fade to black (16ths), which backdrop, the window, the sprites, the
// trainer's middle row (none when hidden) and the text.
struct FameShot {
	std::uint8_t black = 0;
	bool group = false;
	FameWindow window;
	std::vector<FameSprite> sprites;
	std::optional<std::int32_t> trainerY;
	std::vector<FameLine> lines;
	bool operator==(const FameShot &) const = default;
};

class FameScreen {
public:
	FameScreen(std::array<formats::Message, kFameEntries> entries, std::vector<FameMember> members,
			   std::vector<std::uint16_t> trainerName, FameTrainer trainer);
	// One frame: Confirm or Cancel ends the group scene once the party stands in it.
	void step(const input::Actions &pressed);
	[[nodiscard]] std::uint32_t frame() const { return frame_; }
	[[nodiscard]] FameShot shot() const;
	// The species whose cry the last step started.
	[[nodiscard]] std::optional<std::uint16_t> cry() const { return cry_; }
	// The fade out and the music's are done: the game saves next.
	[[nodiscard]] bool ended() const;
	[[nodiscard]] const std::vector<FameMember> &members() const { return members_; }

private:
	[[nodiscard]] std::uint32_t groupStart() const;
	[[nodiscard]] std::uint32_t groupReady() const;
	void memberShot(FameShot &shot, std::size_t member, std::uint32_t at) const;
	void groupShot(FameShot &shot, std::uint32_t at) const;
	[[nodiscard]] std::vector<FameLine> linesOf(std::size_t entry,
											   const std::array<std::vector<std::uint16_t>, 4> &buffers,
											   std::int32_t left, std::int32_t width, std::int32_t y) const;

	std::array<formats::Message, kFameEntries> entries_;
	std::vector<FameMember> members_;
	std::vector<std::uint16_t> trainerName_;
	FameTrainer trainer_;
	std::uint32_t frame_ = 0;
	std::optional<std::uint32_t> closed_;
	std::optional<std::uint16_t> cry_;
};

// The upper screen: the backdrop and the sprites inside the window, the frame around it, the text in row 1's
// colours, then the fade. `pokemon` holds each member's front picture (80 x 80), `trainer` the player's.
struct FameLook {
	const FameArt *art = nullptr;
	std::vector<const formats::Image *> pokemon;
	const formats::Image *trainer = nullptr;
	const formats::Font *font = nullptr;
};
[[nodiscard]] render::Picture famePicture(const FameLook &look, const FameScreen &screen);

}  // namespace pt::apps
