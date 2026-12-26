#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "apps/menu_window.h"
#include "apps/party_screen.h"
#include "assets/battle_art.h"
#include "formats/save.h"
#include "formats/text.h"
#include "input/controls.h"
#include "render/renderer.h"
#include "render/types.h"
#include "sim/battle/data.h"

// Command 177's screen, the Hall of Fame's records on a PC (docs/design/hall-records.md).
namespace pt::apps {

// The screen's art: graphic/dendou_pc.narc's screen (member 0), tiles (1) and colours (2), and the texts it takes from
// msgdata/pl_msg.narc: its own (bank 352), the months' names (414) and the moves' (647).
struct HallArt {
	formats::g2d::Screen back;
	formats::g2d::Tiles tiles;
	formats::g2d::Palettes colors;
	std::vector<formats::Message> texts, months, moves;
};
[[nodiscard]] rom::Result<HallArt> readHallArt(const fs::Tree &tree, std::size_t glyphs);

inline constexpr std::size_t kHallMembers = 6;  // that an entry holds
// The member under a pixel, of `count`; none off them.
[[nodiscard]] std::optional<std::size_t> hallMemberAt(std::array<int, 2> pixel, std::size_t count);

// What the screen shows: an entry (0 the newest), the chosen member, its moves instead of its names, and which parts
// are drawn while one entry follows another.
struct HallShown {
	std::size_t entry = 0, member = 0;
	bool moves = false;
	bool title = false, members = false, lines = false;
	bool operator==(const HallShown &) const = default;
};
struct HallLook {
	const HallArt *art = nullptr;
	const PartyArt *party = nullptr;  // the font and the gender signs
	const MenuArt *menu = nullptr;
	std::span<const formats::Message> species;  // the species' names
	std::span<const std::optional<assets::PokemonSprite>> sprites;
	const sim::battle::Data *data = nullptr;
};
[[nodiscard]] render::Picture hallPicture(const HallLook &look, const formats::FameEntry &entry, const HallShown &shown);

class HallRecords {
public:
	// The screen over `entries`, the newest first. Without one it closes at once.
	rom::Result<void> open(const fs::Tree &tree, std::vector<formats::FameEntry> entries, const sim::battle::Data *data,
						   std::size_t glyphs);
	void step(const input::Actions &pressed, const input::Pointer &pointer, std::vector<std::uint16_t> &sounds);
	void close() { state_.reset(); }

	[[nodiscard]] bool isOpen() const { return state_.has_value(); }
	[[nodiscard]] bool ended() const { return state_ && state_->stage == Stage::Ended; }
	[[nodiscard]] HallShown shown() const;
	// How far the picture is on its way to black, in sixteenths, and the species whose cry the last step started.
	[[nodiscard]] std::uint8_t black() const;
	[[nodiscard]] std::optional<std::uint16_t> cry() const { return state_ ? state_->cry : std::nullopt; }
	// Whether the picture changed since the last call, and the picture. `look`'s art, sprites and data are the screen's own.
	[[nodiscard]] bool changed();
	[[nodiscard]] render::Picture picture(HallLook look) const;

private:
	enum class Stage : std::uint8_t { Opening, Show, Turning, Closing, Ended };
	struct State {
		Stage stage = Stage::Opening;
		std::uint16_t frames = 0;  // since the stage began
		std::size_t entry = 0, member = 0;
		std::size_t from = 0, fromMember = 0;  // Turning: what showed before
		bool moves = false;
		std::optional<std::uint16_t> cry;
	};
	void enter(Stage stage);
	void turn(std::size_t entry, std::size_t member);
	void takeSprites(std::size_t entry);
	[[nodiscard]] std::uint16_t loadFrames() const;

	const fs::Tree *tree_ = nullptr;
	const sim::battle::Data *data_ = nullptr;
	std::optional<HallArt> art_;  // read as the screen first opens
	std::vector<formats::FameEntry> entries_;
	std::vector<std::optional<assets::PokemonSprite>> sprites_;  // the shown entry's
	std::optional<State> state_;
	std::optional<HallShown> drawn_;
};

// The screen as the field menus keep it: what it could not read, whether it has closed, and its picture.
struct HallMenus {
	HallRecords screen;
	std::optional<rom::Error> error;
	bool ended = false;
	std::shared_ptr<const render::Texture> texture;
	[[nodiscard]] std::optional<rom::Error> takeError() { return std::exchange(error, {}); }
};

}  // namespace pt::apps
