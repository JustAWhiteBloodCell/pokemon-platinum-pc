#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "apps/ball_capsules.h"

// Command 169's screen in play (docs/design/ball-capsules.md): the grid, the editor, the preview and SET's party screen,
// one at a time on the one screen.
namespace pt::apps {

class Game;

// What the screen asks of the game (Game::capsules), in the order given. The seals picked up are the screen's until
// CONFIRM, so a state kept while a capsule is edited loses none.
struct OpenCapsules {};
struct SetCapsule {
	std::size_t capsule = 0, member = 0;
};
struct RemoveCapsule {
	std::size_t capsule = 0;
};
struct ShiftCapsules {
	std::size_t one = 0, other = 0;
};
struct ConfirmCapsule {
	sim::capsules::Edit edit;
	std::array<std::uint8_t, formats::kSealKinds> counts{};
};
struct SortCapsule {
	sim::capsules::Edit edit;
};
struct CloseCapsules {};
struct CapsuleAsk {
	std::variant<OpenCapsules, SetCapsule, RemoveCapsule, ShiftCapsules, ConfirmCapsule, SortCapsule, CloseCapsules> what;
};

struct CapsuleInput {
	const input::Actions &pressed, &held;
	const input::Pointer &pointer;
	std::vector<std::uint16_t> &sounds;
};

class CapsuleScreen {
public:
	enum class Stage : std::uint8_t { Grid, Menu, Says, Shift, Party, PartyAsk, PartySet, Edit, QuitIt, Preview, Ended };

	void open();
	void close() { state_.reset(); }
	void step(const Game &game, const CapsuleInput &in);
	[[nodiscard]] std::vector<CapsuleAsk> takeAsks() { return std::exchange(asks_, {}); }

	[[nodiscard]] bool isOpen() const { return state_.has_value(); }
	[[nodiscard]] Stage stage() const { return state_->stage; }
	[[nodiscard]] std::uint8_t black() const;  // how far on the way to black, in sixteenths
	[[nodiscard]] std::size_t cursor() const { return state_->cursor; }
	[[nodiscard]] std::uint8_t member() const { return state_->member; }
	[[nodiscard]] std::uint16_t partyFrames() const { return state_->partyFrames; }
	[[nodiscard]] bool partyAgain() const { return state_->again; }
	[[nodiscard]] std::size_t row() const { return state_->row; }
	[[nodiscard]] const sim::capsules::Edit &edit() const { return state_->edit; }
	[[nodiscard]] const std::array<std::uint8_t, formats::kSealKinds> &counts() const { return state_->counts; }
	// The grid's and the editor's as they show; the icons are the caller's to fill. The preview's size, in 256ths.
	[[nodiscard]] CapsuleGrid grid(const Game &game) const;
	[[nodiscard]] CapsuleEditor editor() const;
	[[nodiscard]] int previewSize() const;

private:
	struct State {
		Stage stage = Stage::Grid;
		std::optional<Stage> to;    // behind the black
		std::uint16_t fade = 0;     // frames since the way out began
		std::uint32_t frames = 0;   // since the stage began
		std::size_t cursor = 0, first = 0, row = 0;
		std::vector<CapsuleEntry> rows;
		CapsuleEntry says = CapsuleEntry::Which;
		std::uint8_t member = 0;
		std::uint16_t partyFrames = 0;
		bool again = false;
		sim::capsules::Edit edit, opened;
		std::array<std::uint8_t, formats::kSealKinds> counts{}, countsBefore{};
		std::vector<std::uint8_t> kinds;  // the seals in the list
		std::size_t page = 0;
		std::optional<std::size_t> held;  // the place of the seal under the pen
		bool byMouse = false;             // the button holds it
		std::array<int, 2> pen{40, 40};
		bool penShown = false;
		std::optional<CapsuleEntry> refused;
		std::optional<CapsuleButton> pressed;
		std::uint8_t pressedFrames = 0;
		std::optional<sim::capsules::Edit> unsorted;  // a changed CONFIRM's, until the grid's next move
	};
	void enter(Stage stage);
	void go(Stage stage);
	void sortNow();
	void stepGrid(const Game &game, const CapsuleInput &in);
	void stepMenu(const Game &game, const CapsuleInput &in);
	void stepParty(const Game &game, const CapsuleInput &in);
	void stepPartyAsk(const CapsuleInput &in);
	void stepEdit(const CapsuleInput &in);
	void stepQuit(const CapsuleInput &in);
	void stepPreview(const CapsuleInput &in);
	void startEdit(const Game &game);
	void grab(const CapsuleInput &in, bool byMouse);
	void drop(const CapsuleInput &in);
	void press(CapsuleButton button, const CapsuleInput &in);
	void finish();

	std::optional<State> state_;
	std::vector<CapsuleAsk> asks_;
};

// The screen as the field menus keep it.
struct CapsuleMenus {
	CapsuleScreen screen;
	std::optional<CapsuleArt> art;  // read as the screen first opens
	std::optional<rom::Error> error;
	bool ended = false;  // closed; the script's screen is still open
	CapsuleGrid grid;  // as the last step left it, and its members' species, 0 for none
	std::array<std::uint16_t, formats::kBallCapsules> members{};
	std::optional<assets::PokemonSprite> sprite;  // the preview's
	std::shared_ptr<const render::Texture> texture;
	[[nodiscard]] std::optional<rom::Error> takeError() { return std::exchange(error, {}); }
};

}  // namespace pt::apps
