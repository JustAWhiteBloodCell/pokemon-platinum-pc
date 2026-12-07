#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <vector>

#include "apps/battle_view.h"
#include "apps/play.h"
#include "formats/text.h"
#include "input/controls.h"
#include "render/renderer.h"
#include "sim/battle.h"
#include "sim/wild.h"

// The battle as the player sees and drives it in play (docs/design/battle-view.md, Playing): the turn's messages and
// HP drains paced over frames, then the command menu, whose choice goes to Game::choose. Reads the battle; never
// changes it.
namespace pt::apps {

// The banks of msgdata/pl_msg.narc a battle shows, the font and the message box's art.
struct BattleText {
	formats::Font font;
	MessageArt box;
	std::vector<formats::Message> battle;   // bank 368
	std::vector<formats::Message> moveUse;  // bank 0: a move's use, three a move
	std::vector<formats::Message> species;  // bank 412
	std::vector<formats::Message> moves;    // bank 648
	std::vector<formats::Message> types;    // bank 624
};
inline constexpr std::uint16_t kMoveUseMessages = 0, kMoveNames = 648, kTypeNames = 624;
[[nodiscard]] rom::Result<BattleText> readBattleText(const fs::Tree &tree);

// Frames the game takes, measured on one turn of the wild battle (battle-view.md, Playing).
struct Pacing {
	std::uint32_t letter = 4;    // a message's letters come out one at a time
	std::uint32_t hold = 50;     // a message stays once it is out
	std::uint32_t move = 125;    // a move's message and its animation
	std::uint32_t drainStep = 2; // the HP bar moves one step
	std::uint32_t afterDrain = 24;
	std::uint32_t waited = 150;  // a line that ends in the wait for the player stays this long unless pressed
	std::uint32_t faint = 106;   // the fainting Pokémon's drop, before its line
	std::uint32_t sendOut = 173; // the player's Pokémon coming out, after its line
	std::uint32_t expStep = 1;   // the EXP bar moves one pixel
};

// How an HP bar drains (pc.md R5): at the DS's rate, a step every few frames as Pacing says, or in a fixed time of
// the wall clock whatever the amount. Drawing only: the battle's HP is set at once either way.
enum class HpDrain : std::uint8_t { Game, Fast };
struct DrainClock {
	HpDrain mode = HpDrain::Game;
	std::uint64_t fastNs = 250'000'000;  // Fast's time
	std::uint64_t now = 0;               // the wall clock in nanoseconds; Fast only
};

// One thing the screen shows for a while.
struct Beat {
	enum class Kind : std::uint8_t { Line, Drain, Wait, Exp, Level };
	Kind kind = Kind::Line;
	std::uint16_t bank = 0, entry = 0;  // Line: the message
	std::uint8_t side = 0;              // Line: whose name buffer 0 holds; Drain: whose HP
	std::uint16_t hp = 0;               // Drain: the HP it ends at
	std::uint32_t frames = 0;           // Line and Wait: how long
	std::uint32_t out = 0;              // Line: when its letters are out; from then Confirm or Cancel ends it
	std::uint32_t number = 0;           // Line: what buffer 1 holds; Exp: the player's total it fills to
	bool operator==(const Beat &) const = default;
};

enum class BattleMenu : std::uint8_t { None, Commands, Moves };

struct BattleScreen {
	sim::battle::BattleState shown;            // what is drawn: HP as drained so far
	std::array<std::uint32_t, 2> drainHp{};    // the HP drawn, in 1/256
	std::deque<Beat> beats;
	std::uint32_t beatFrame = 0;
	std::optional<std::uint64_t> drainStart;   // Fast: when the drain began, and from what HP (1/256)
	std::uint32_t drainFrom = 0;
	std::optional<Beat> line;                  // the message the box shows
	BattleMenu menu = BattleMenu::None;
	std::uint8_t command = 0, move = 0;        // the cursor: Fight, Bag, Pokémon, Run in rows of two; moves the same
	bool notice = false;                       // the box says a command is not there yet
	bool ending = false;                       // the battle is over once the beats are shown
	bool done = false;                         // and they are
	// From the ROM's data at the start: the player's moves' types and full PP, each side's gender (none: genderless).
	std::array<std::uint8_t, 4> moveTypes{};
	std::array<std::uint8_t, 4> maxPp{};
	std::array<std::optional<bool>, 2> female{};
	// The player's: the experience drawn, and the totals of its growth rate by level (none: no EXP bar).
	std::uint32_t exp = 0;
	std::optional<formats::ExperienceTable> growth;
	bool traded = false;  // its original trainer is not the player: the boosted experience line
};

// A battler's gender by its species' ratio and its personality's low byte (battle-view.md, Playing): none for 255,
// female for 254, male for 0, else female when the byte is below the ratio.
[[nodiscard]] std::optional<bool> isFemale(const sim::battle::Battler &battler, const sim::battle::Data &data);

// The screen for a battle that has begun: the wild Pokémon appears, the player sends theirs out, then the menu.
[[nodiscard]] BattleScreen openBattle(const sim::battle::BattleState &state, const sim::battle::Data &data,
									 const BattleText &text, const Pacing &pacing);
// One frame. Returns the player's choice when the menu takes one; the caller plays it and calls playTurn.
[[nodiscard]] std::optional<sim::wild::Choice> stepBattleScreen(BattleScreen &screen, const input::Actions &pressed,
																const Pacing &pacing, const DrainClock &clock = {});
// A Fast drain's bar as at `clock.now`, for a picture between steps; the drain still ends in a step.
void showDrain(BattleScreen &screen, const DrainClock &clock);
// The turn just played, as beats: each move's message, its HP drain, a critical hit, its effectiveness or a miss, a
// faint; after a win, the experience gained, the EXP bar filling and each level reached; then the menu, or the end of
// the battle by `outcome`. `after` is the battle after the turn, none if it ended.
void playTurn(BattleScreen &screen, const sim::battle::Turn &turn, const std::optional<sim::battle::BattleState> &after,
			  std::optional<sim::wild::Outcome> outcome, const sim::battle::Data &data, const BattleText &text,
			  const Pacing &pacing);

// A battler's name in character codes: its nickname, or its species' name when it has none (a foe).
[[nodiscard]] std::vector<std::uint16_t> battlerName(const sim::battle::Battler &battler, const BattleText &text);
// The screen's picture: the battle art (background, platforms and sprites, from `art`), the HP boxes as drained, the
// message box with the line shown or the menu's question, and the menu.
[[nodiscard]] render::Picture battleScreenPicture(const BattleScreen &screen, const BattleArt &art,
												  const assets::HpBoxArt &boxes, const BattleText &text);

// The battle in pt_play's window: opens a BattleScreen when Game's battle begins, steps it a frame at a time, plays the
// menu's choices through Game::choose, and draws the screen's picture over the whole screen. The battle's place is not
// known in play, so the background and platforms are kBackground's and kPlatformKind's (O41).
class BattlePlay {
public:
	static constexpr std::uint16_t kBackground = 0;
	static constexpr std::uint8_t kPlatformKind = 2;

	[[nodiscard]] static rom::Result<BattlePlay> create(const rom::Image &image, const fs::Tree &tree);
	// Whether the battle has the frame: Game has one, or the last one's messages are still shown.
	[[nodiscard]] bool active(const Game &game) const { return screen_.has_value() || game.battle().has_value(); }
	// One frame: opens the screen if a battle began, steps it, and plays a choice. When Game refuses a choice, the menu
	// stays up and the error is returned.
	[[nodiscard]] rom::Result<void> step(Game &game, const input::Actions &pressed, std::uint64_t now = 0);
	// The frame's scene: the screen's picture over the whole screen. Its texture is the renderer's; forget() lets go of
	// it before the renderer goes.
	[[nodiscard]] rom::Result<render::Scene> scene(render::Renderer &renderer, std::uint64_t now = 0);
	void pictureEnded();
	void forget();
	void setDrain(HpDrain mode, std::uint64_t fastNs) { drain_.mode = mode, drain_.fastNs = fastNs; }
	[[nodiscard]] HpDrain drain() const { return drain_.mode; }
	[[nodiscard]] const std::optional<BattleScreen> &screen() const { return screen_; }
	// The picture the last scene drew.
	[[nodiscard]] const render::Picture &drawn() const { return drawn_; }

private:
	BattlePlay(const fs::Tree &tree, sim::battle::Data data, BattleText text, assets::HpBoxArt boxes,
			   assets::PlatformTables tables)
		: tree_(&tree), data_(std::move(data)), text_(std::move(text)), boxes_(std::move(boxes)), tables_(tables) {}

	const fs::Tree *tree_;
	sim::battle::Data data_;
	BattleText text_;
	assets::HpBoxArt boxes_;
	assets::PlatformTables tables_;
	Pacing pacing_;
	DrainClock drain_{.mode = HpDrain::Fast};
	std::optional<BattleScreen> screen_;
	BattleArt art_;
	render::Picture drawn_;
	std::shared_ptr<const render::Texture> texture_;
	// Textures replaced in this picture and the one before: the device may still read them.
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
	std::array<render::Vertex, 4> vertices_{};
	std::array<std::uint32_t, 6> indices_{0, 1, 2, 0, 2, 3};
	std::array<render::Batch, 1> batches_{};
};

}  // namespace pt::apps
