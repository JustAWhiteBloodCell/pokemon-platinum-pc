#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "apps/move_pictures_motion.h"
#include "apps/move_pictures_particles.h"
#include "formats/move_animation.h"
#include "rom/rom.h"

// The pictures of a move's animation (docs/design/move-pictures.md): what its script does to the battlers, the
// background and the particles, frame by frame. Drawing only: nothing of it is in a saved state.
namespace pt::apps {

// A 15-bit colour mixed in, `strength` of 16.
struct MoveTint {
	std::uint16_t colour = 0;
	std::uint8_t strength = 0;
	bool operator==(const MoveTint &) const = default;
};

// How far a battler is turned, clockwise, of a turn's 65536, and the point it turns about, dots right of its middle.
struct MoveTurn {
	std::int32_t angle = 0, about = 0;
	bool operator==(const MoveTurn &) const = default;
};

// Frames a script waits at a 66 from its cry's start, by the frames its wave lasts and its mode (move-pictures.md,
// Cries); `frames` 0 for a length not known: as most do.
[[nodiscard]] std::uint32_t cryHold(double frames, std::uint8_t mode);

// Frames each of the archive's sequences lasts, 0 for one not known, and infinity for one that does not end; may be none.
using SoundFrames = std::function<double(std::uint16_t)>;

// Where a move's emitters stand by battler and kind of place, and which way one battler lies from another, in the
// effects' units (docs/re/particles.md, Places and ways). Rows 0 and 1 are a single battle's battlers, 2-5 a double's.
struct MoveTables {
	static constexpr std::size_t kRows = 6, kKinds = 12, kWays = 8;
	using Vector = ParticlePlay::Vector;
	std::array<std::array<Vector, kKinds>, kRows> places{};
	using FromTo = std::array<std::array<Vector, kRows>, kRows>;
	std::array<FromTo, kWays> ways{};  // in the ROM's order
	FromTo across{};				   // DIRECTION 6's, which has lists of its own
};
// From the overlay's bytes, as the ROM stores them, and from the ROM.
[[nodiscard]] rom::Result<MoveTables> readMoveTables(rom::Bytes overlay);
[[nodiscard]] rom::Result<MoveTables> readMoveTables(const rom::Image &image);

// Who uses the move on whom, by battler: 0 and 2 the player's side, 1 and 3 the foe's.
struct MoveUse {
	std::uint8_t attacker = 0, target = 1;
	bool doubles = false;
	std::uint32_t lead = 0;    // frames the game's opening commands wait before the script's first picture
	double cryFrames = 0;      // the attacker's cry's length, or 0 (cryHold)
	std::shared_ptr<const MoveTables> tables{};  // none: every place is the battler's own, and no emitter turns
	SoundFrames sounds{};      // the script ends once its own are over
	bool keepsHpBoxes = true;  // or they are gone while it plays (the move's flags, formats::move)
	bool away = false;		   // the attacker is not seen as it starts: it strikes back from where it went
};

class MovePictures {
public:
	static constexpr std::size_t kBattlers = 4;
	using Files = std::map<std::uint32_t, std::shared_ptr<const formats::particles::Effect>>;

	// The particle files a script loads, by member of formats::particles::kMoveArchive.
	[[nodiscard]] static std::vector<std::uint32_t> filesOf(std::span<const formats::move_animation::Step> script);
	// Whether every command of the script is played here; any other move keeps its sounds only.
	[[nodiscard]] static bool whole(std::span<const formats::move_animation::Step> script);

	// How long each wait for the pictures holds a whole script, which is played to its end for it; none if it has not
	// ended after kLongest frames.
	[[nodiscard]] static std::vector<formats::move_animation::PictureWait> waitsOf(
		const std::vector<formats::move_animation::Step> &script, const Files &files);
	static constexpr std::uint32_t kLongest = 1200;

	MovePictures(std::vector<formats::move_animation::Step> script, Files files, MoveUse use);

	void frame();  // one of the DS's
	[[nodiscard]] bool ended() const { return ended_; }
	[[nodiscard]] std::uint32_t sinceEnd() const { return sinceEnd_; }  // frames
	[[nodiscard]] bool hidesHpBoxes() const;
	[[nodiscard]] const MoveUse &use() const { return use_; }
	[[nodiscard]] std::array<std::int32_t, 2> moved(std::size_t battler) const;  // dots right and down of its place
	// How wide and how high it is drawn, of 256, its feet staying where they are.
	[[nodiscard]] std::pair<std::uint32_t, std::uint32_t> stretched(std::size_t battler) const { return stretched_[battler]; }
	[[nodiscard]] MoveTint tint(std::size_t battler) const { return tints_[battler]; }
	// Whether the script has it hidden or shown; none: it has not touched that.
	[[nodiscard]] std::optional<bool> hidden(std::size_t battler) const { return hidden_[battler]; }
	[[nodiscard]] MoveTurn turned(std::size_t battler) const { return turned_[battler]; }
	[[nodiscard]] std::int32_t ground() const { return ground_; }  // dots the background and the platforms are right of their places
	[[nodiscard]] MoveTint backdrop() const { return backdrop_; }
	void draw(formats::Image &out) const;  // the particles, on a layer with the Pokémon solid (BattleStage::over)

private:
	// Passes before a shake or a battler's tint shows (move-pictures.md, When each shows).
	static constexpr std::int32_t kSlowLead = 3;
	static constexpr std::int32_t kFullStretch = 256;  // a battler's own width or height
	struct Shake {
		std::int32_t x = 0, y = 0, gap = 0, times = 0;
		std::uint32_t who = 0;
		std::int32_t part = 0, waits = kSlowLead;
	};
	struct Slide {
		std::int32_t passes = 0, done = -1;  // its first pass moves nothing
		std::uint32_t who = 0;
		std::int32_t x = 0, y = 0;
		std::array<std::array<std::int32_t, 2>, kBattlers> from{};
		bool bySide = false;  // a foe's Pokémon goes the other way, whoever attacks
	};
	struct Stretch {
		std::uint32_t who = 0;
		std::array<std::int32_t, 2> to{};  // across and down, of kFullStretch
		std::int32_t out = 1, hold = 0, back = 1;  // passes
		std::int32_t done = 0;
	};
	struct Fade {
		std::uint32_t who = 0;  // 0 the background
		std::int32_t gap = 0, from = 0, to = 0, hold = 0, times = 1;
		std::uint16_t colour = 0;
		bool returns = false;  // back to `from` after the hold
		std::int32_t at = 0, waits = 0, frames = 0;
		bool back = false, over = false;
	};
	struct Tilting {
		std::size_t battler = 0;
		std::int32_t side = 1;  // -1 to the left first
		std::int32_t done = 0;
	};
	struct Quaking {
		std::int32_t done = 0;
	};
	struct Travel {  // of an emitter, which has its path (ParticlePlay::follow)
		std::int32_t passes = 0;
	};
	using Task = std::variant<Shake, Slide, Stretch, Fade, Tilting, Quaking, Travel>;

	void tick();
	void run();  // the script's commands up to the next wait
	bool held(const formats::move_animation::Step &step);  // whether the script waits at it
	void startSound(const formats::move_animation::Step &step);
	void startTask(std::span<const std::int32_t> operands);
	void startEmitter(std::size_t at);
	bool pass(Shake &task);
	bool pass(Slide &task);
	bool pass(Stretch &task);
	bool pass(Fade &task);
	bool pass(Tilting &task);
	bool pass(Quaking &task);
	static bool pass(Travel &task) { return --task.passes < 0; }
	void startPath(std::span<const std::int32_t> operands);
	[[nodiscard]] std::uint32_t whoOf(std::uint32_t word) const;  // a bit for each battler
	[[nodiscard]] ParticlePlay::Vector placeOf(std::uint8_t battler) const;
	[[nodiscard]] std::size_t rowOf(std::uint8_t battler) const;  // of MoveTables

	std::vector<formats::move_animation::Step> script_;
	Files files_;
	MoveUse use_;
	std::size_t at_ = 0;
	std::int32_t waits_ = 0;
	bool odd_ = false, ended_ = false;
	std::uint32_t sinceEnd_ = 0, frames_ = 0;
	std::uint32_t cryTicks_ = 0;  // left of the cry the script waits for
	double soundsOver_ = 0;       // the frame its last sound ends at
	std::optional<std::uint32_t> atEnd_;  // the frame its last command was reached at
	std::vector<Task> tasks_;
	std::map<std::int32_t, ParticlePlay> slots_;
	struct Freed {
		ParticlePlay play;
		int steps = ParticlePlay::kShownLate;  // it is still seen
	};
	std::vector<Freed> freed_;
	std::array<std::array<std::int32_t, 2>, kBattlers> slid_{}, shaken_{};
	std::array<MoveTurn, kBattlers> turned_{};
	std::array<std::int32_t, kBattlers> tilted_{};  // dots down
	struct Hide {  // nothing the script waits for
		std::uint32_t who = 0;
		bool hidden = false;
		std::int32_t waits = 1;
	};
	std::vector<Hide> hides_;  // asked for and not yet seen
	std::array<std::optional<bool>, kBattlers> hidden_{};
	std::int32_t ground_ = 0;
	struct Kept {
		std::int32_t slot = 0;
		std::uint32_t id = 0;
	};
	std::map<std::int32_t, Kept> kept_;  // emitters, by the number a task calls them by
	std::array<std::pair<std::uint32_t, std::uint32_t>, kBattlers> stretched_ = [] {
		std::array<std::pair<std::uint32_t, std::uint32_t>, kBattlers> own;
		own.fill({kFullStretch, kFullStretch});
		return own;
	}();
	std::array<MoveTint, kBattlers> tints_{};
	MoveTint backdrop_{};
};

}  // namespace pt::apps
