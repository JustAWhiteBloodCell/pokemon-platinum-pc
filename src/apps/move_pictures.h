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

#include "apps/move_pictures_background.h"
#include "apps/move_pictures_copies.h"
#include "apps/move_pictures_poses.h"
#include "apps/move_pictures_doubles.h"
#include "apps/move_pictures_flat.h"
#include "apps/move_pictures_water.h"
#include "apps/move_pictures_motion.h"
#include "apps/move_pictures_particles.h"
#include "formats/move_animation.h"
#include "rom/rom.h"

// The pictures of a move's animation (docs/design/move-pictures.md): what its script does to the battlers, the
// background and the particles, frame by frame. Drawing only: nothing of it is in a saved state.
namespace pt::apps {

// How far a battler is turned, clockwise, of a turn's 65536, and the point it turns about, dots right of its middle.
struct MoveTurn {
	std::int32_t angle = 0, about = 0, lower = 0;
	bool operator==(const MoveTurn &) const = default;
};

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
	MoveBackgrounds backgrounds{};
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
	bool noShadows = false;	   // the Pokémon's are gone while it plays (the same flags)
	bool keepsHpBoxes = true;  // or they are gone while it plays (the move's flags, formats::move)
	std::map<std::int32_t, std::array<BackgroundPlay::Picture, 2>> backgrounds{};  // the script's, by number, and a foe's own
	BackgroundPlay::Picture shine{};  // the stripes of task 83, for a script with it
	std::map<FlatFiles, std::shared_ptr<const FlatArt>> flats{};  // the script's flat pictures
	std::array<std::array<std::int32_t, 2>, 4> middles{};		   // of the battlers' pictures on the screen, for those
	std::uint8_t told = 0;	   // Magnitude's number
	bool away = false;		   // the attacker is not seen as it starts: it strikes back from where it went
	bool goes = false;		   // or it goes there: the script alone says when it is out of sight
};

[[nodiscard]] constexpr bool foes(std::uint8_t battler) { return battler % 2 == 1; }

class MovePictures {
public:
	// Frames from a move's line being out to its script's time 0: for each opening it begins with, or where a script has none.
	static constexpr std::uint32_t kLead = 10, kShortLead = 2;
	[[nodiscard]] static std::uint32_t leadOf(std::span<const formats::move_animation::Step> script);
	static constexpr std::size_t kBattlers = 4, kWords = 10;  // those a script keeps for its tasks
	using Files = std::map<std::uint32_t, std::shared_ptr<const formats::particles::Effect>>;

	// The particle files a script loads, by member of formats::particles::kMoveArchive.
	[[nodiscard]] static std::vector<std::uint32_t> filesOf(std::span<const formats::move_animation::Step> script);
	// The numbers of the backgrounds it shows (MoveTables::backgrounds).
	[[nodiscard]] static std::vector<std::int32_t> backgroundsOf(std::span<const formats::move_animation::Step> script);
	// The files of the flat pictures it shows (MoveUse::flats).
	[[nodiscard]] static std::vector<FlatFiles> flatsOf(std::span<const formats::move_animation::Step> script);
	// Whether it has task 83, which needs MoveUse::shine.
	[[nodiscard]] static bool shines(std::span<const formats::move_animation::Step> script);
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
	[[nodiscard]] bool hidesShadows() const;
	[[nodiscard]] const MoveUse &use() const { return use_; }
	[[nodiscard]] std::array<std::int32_t, 2> moved(std::size_t battler) const;  // dots right and down of its place
	[[nodiscard]] bool bringsDoll() const { return doll_; }	 // the attacker's picture is its substitute's from here on
	// How wide and how high it is drawn, of 256, its feet staying where they are.
	[[nodiscard]] std::pair<std::uint32_t, std::uint32_t> stretched(std::size_t battler) const {
		const auto [wide, high] = stretched_[battler];
		const FlatUser user = battler == use_.attacker ? flat_.user() : FlatUser{};
		return {wide * user.wide / kFullStretch, high * user.high / kFullStretch};
	}
	// Whether its picture's middle stays where it is, and not its feet.
	[[nodiscard]] bool stretchedAboutMiddle(std::size_t battler) const {
		const FlatUser user = battler == use_.attacker ? flat_.user() : FlatUser{};
		return aboutMiddle_[battler] || (user != FlatUser{} && !user.onFoot);
	}
	[[nodiscard]] MoveTint tint(std::size_t battler) const { return tints_[battler]; }
	// Whether the script has it hidden or shown; none: it has not touched that.
	[[nodiscard]] std::optional<bool> hidden(std::size_t battler) const {
		return doubles_.hides(battler) || copies_.hides(battler) ? true : hidden_[battler];
	}
	[[nodiscard]] std::vector<PokemonDouble> doubles() const;  // the last one on top
	[[nodiscard]] std::vector<FlatPlay::Picture> flats() const { return flat_.pictures(); }	 // over the particles
	[[nodiscard]] std::uint8_t flash() const { return flat_.flash(); }  // white over all but those, of 16
	[[nodiscard]] std::optional<Shine> shine() const { return shineAt(shinePass_); }	// over the user
	[[nodiscard]] MoveTurn turned(std::size_t battler) const { return turned_[battler]; }
	[[nodiscard]] std::int32_t sunk(std::size_t battler) const { return sunk_[battler]; }  // dots it is in the ground
	[[nodiscard]] std::optional<std::int32_t> risen(std::size_t battler) const { return risen_[battler]; }	// or out of it
	[[nodiscard]] std::int32_t ground() const { return ground_; }  // dots the background and the platforms are right of their places
	[[nodiscard]] bool grey() const { return grey_; }			   // those two without their colours
	[[nodiscard]] std::int32_t shut() const { return shut_; }	   // dots from each side closed over those
	// A change's fade; else a 33's: the battle's background and the move's own have one each.
	[[nodiscard]] MoveTint backdrop() const {
		const MoveTint fade = background_.tint();
		return fade.strength != 0 ? fade : background_.picture() != nullptr ? ownBackdrop_ : backdrop_;
	}
	[[nodiscard]] const WaterPlay &water() const { return water_; }
	[[nodiscard]] const BackgroundPlay &background() const { return background_; }
	void draw(formats::Image &out) const;  // the particles, on a layer with the Pokémon solid (BattleStage::over)

private:
	// Passes before a shake or a battler's tint shows (move-pictures.md, When each shows).
	static constexpr std::int32_t kSlowLead = 3;
	static constexpr std::int32_t kOwnLead = 2;	 // and the colour of the move's own background
	static constexpr std::int32_t kTickFrames = 2;		// of the script
	static constexpr std::int32_t kDotBits = 12, kDotParts = 1 << kDotBits;	 // of a dot, or of a 256th of a size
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
		bool inParts = false;  // a pass's way is cut to parts of a dot first, and its place down to a whole one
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
		bool overOwn = false;  // the move's own background's, not the battle's
		std::int32_t at = 0, waits = 0, frames = 0;
		bool back = false, over = false;
	};
	struct Tilting {
		std::size_t battler = 0;
		std::int32_t side = 1;  // -1 to the left first
		std::int32_t done = 0;
	};
	struct Flailing {  // task 27
		std::size_t battler = 0;
		bool hit = false;  // goes to the side and back, and does not turn
		std::int32_t done = 0;
	};
	struct Growing {  // task 31
		std::size_t battler = 0;
		std::int32_t done = 0;
	};
	struct Shutting {  // task 41
		std::int32_t done = 0;
	};
	struct Startled {  // task 43
		std::size_t battler = 0;
		std::int32_t done = 0;
	};
	struct Blinking {  // task 50
		std::size_t battler = 0;
		std::int32_t times = 1, done = 0;
	};
	struct Nudging {  // task 51
		std::uint32_t who = 0;
		std::int32_t x = 0, done = 0;
	};
	struct Sinking {  // task 67
		std::size_t battler = 0;
		std::int32_t gap = 1;  // passes a step
		bool rises = false;
		std::int32_t done = 0;
	};
	struct Quaking {
		std::int32_t done = 0;
	};
	struct Ringing {
		std::uint32_t who = 0;
		std::int32_t turns = 1, passes = 1;  // of one turn
		std::int32_t done = -1;
	};
	struct Circling {  // task 10
		std::uint32_t who = 0;
		std::int32_t turns = 1, passes = 1;	 // of one turn
		std::int32_t done = 0;
	};
	struct Darkening {	// task 18
		std::size_t battler = 0;
		std::int32_t done = 0;
	};
	struct Posing {
		PoseKind kind = PoseKind::Pecked;
		std::size_t battler = 0;
		std::int32_t done = 0;
	};
	struct Throwing {  // task 30
		std::int32_t done = 0;
	};
	struct Travel {  // of an emitter, which has its path (ParticlePlay::follow)
		std::int32_t passes = 0;
	};
	struct GroundShake {};	// BackgroundPlay's
	struct Wave {};			// its too
	struct Shining {};		// shinePass_ counts it
	using Task = std::variant<Shake, Slide, Stretch, Fade, Tilting, Flailing, Growing, Shutting, Startled, Blinking, Nudging, Sinking,
							  Quaking, Ringing, Circling, Darkening, Posing, Throwing, Travel, GroundShake, Wave, Shining>;

	[[nodiscard]] bool showsStage() const;	// from just after its first command to just after its end
	void tick();
	void run();  // the script's commands up to the next wait
	bool held(const formats::move_animation::Step &step);  // whether the script waits at it
	void startSound(const formats::move_animation::Step &step);
	[[nodiscard]] bool tasksBusy() const { return !tasks_.empty() || doubles_.busy() || copies_.busy() || flat_.busy() || water_.busy(); }
	[[nodiscard]] std::int32_t scrollsBack() const;	 // -1 for a foe's background that turns its way
	void pose(PoseKind kind, std::uint8_t battler) { tasks_.push_back(Posing{.kind = kind, .battler = battler % kBattlers}); }
	void startTask(std::span<const std::int32_t> operands);
	void showBackground(std::span<const std::int32_t> operands);
	void startEmitter(std::size_t at);
	bool pass(Shake &task);
	bool pass(Slide &task);
	bool pass(Stretch &task);
	bool pass(Fade &task);
	bool pass(Tilting &task);
	bool pass(Flailing &task);
	bool pass(Growing &task);
	bool pass(Shutting &task);
	bool pass(Startled &task);
	bool pass(Blinking &task);
	bool pass(Nudging &task);
	bool pass(Sinking &task);
	bool pass(Quaking &task);
	bool pass(Ringing &task);
	bool pass(Circling &task);
	bool pass(Darkening &task);
	bool pass(Posing &task);
	bool pass(Throwing &task);
	static bool pass(Travel &task) { return --task.passes < 0; }
	bool pass(GroundShake &) const { return !background_.shakes(); }
	bool pass(Wave &) const { return !background_.waves(); }
	bool pass(Shining &) { return ++shinePass_ >= kShinePasses; }
	void startFlat(FlatKind kind, std::span<const std::int32_t> operands);
	void startWater(WaterKind kind, std::int32_t background);
	void startMagnitude();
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
	bool doll_ = false;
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
	std::array<std::array<std::int32_t, 2>, kBattlers> slid_{}, shaken_{}, ringed_{}, ringNext_{};	// a ring's place is seen a pass later
	std::array<MoveTurn, kBattlers> turned_{};
	std::array<std::int32_t, kBattlers> tilted_{};  // dots down
	std::array<std::int32_t, kBattlers> sunk_{};
	std::array<std::optional<std::int32_t>, kBattlers> risen_{};
	struct Hide {  // nothing the script waits for
		std::uint32_t who = 0;
		bool hidden = false;
		std::int32_t waits = 1;
	};
	std::vector<Hide> hides_;  // asked for and not yet seen
	std::array<std::optional<bool>, kBattlers> hidden_{};
	std::int32_t ground_ = 0, shut_ = 0;
	bool grey_ = false, greyNext_ = false;	// seen a pass later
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
	std::array<bool, kBattlers> aboutMiddle_{};	 // that is stretched so
	std::array<MoveTint, kBattlers> tints_{};
	MoveTint backdrop_{}, ownBackdrop_{};
	std::array<std::int32_t, kWords> words_{};
	BackgroundPlay background_;
	DoublePlay doubles_;
	CopyPlay copies_;
	FlatPlay flat_;
	WaterPlay water_;
	std::int32_t shinePass_ = 0;
};

}  // namespace pt::apps
