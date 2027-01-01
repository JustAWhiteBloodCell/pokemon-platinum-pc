#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <variant>
#include <vector>

#include "apps/move_pictures_particles.h"
#include "formats/move_animation.h"

// The pictures of a move's animation (docs/design/move-pictures.md): what its script does to the battlers, the
// background and the particles, frame by frame. Drawing only: nothing of it is in a saved state.
namespace pt::apps {

// A 15-bit colour mixed in, `strength` of 16.
struct MoveTint {
	std::uint16_t colour = 0;
	std::uint8_t strength = 0;
	bool operator==(const MoveTint &) const = default;
};

// Who uses the move on whom, by battler: 0 and 2 the player's side, 1 and 3 the foe's.
struct MoveUse {
	std::uint8_t attacker = 0, target = 1;
	bool doubles = false;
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
	[[nodiscard]] std::array<std::int32_t, 2> moved(std::size_t battler) const;  // dots right and down of its place
	[[nodiscard]] MoveTint tint(std::size_t battler) const { return tints_[battler]; }
	[[nodiscard]] MoveTint backdrop() const { return backdrop_; }
	void draw(formats::Image &out) const;  // the particles, over the Pokémon

private:
	// Passes before a shake or a battler's tint shows (move-pictures.md, When each shows).
	static constexpr std::int32_t kSlowLead = 3;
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
	};
	struct Fade {
		std::uint32_t who = 0;  // 0 the background
		std::int32_t gap = 0, from = 0, to = 0, hold = 0, times = 1;
		std::uint16_t colour = 0;
		bool returns = false;  // back to `from` after the hold
		std::int32_t at = 0, waits = 0, frames = 0;
		bool back = false, over = false;
	};
	using Task = std::variant<Shake, Slide, Fade>;

	void tick();
	void run();  // the script's commands up to the next wait
	bool held(const formats::move_animation::Step &step);  // whether the script waits at it
	void startTask(std::span<const std::int32_t> operands);
	void startEmitter(std::size_t at);
	bool pass(Shake &task);
	bool pass(Slide &task);
	bool pass(Fade &task);
	[[nodiscard]] std::uint32_t whoOf(std::uint32_t word) const;  // a bit for each battler
	[[nodiscard]] ParticlePlay::Vector placeOf(std::uint8_t battler) const;

	std::vector<formats::move_animation::Step> script_;
	Files files_;
	MoveUse use_;
	std::size_t at_ = 0;
	std::int32_t waits_ = 0;
	bool odd_ = false, ended_ = false;
	std::uint32_t sinceEnd_ = 0;
	std::vector<Task> tasks_;
	std::map<std::int32_t, ParticlePlay> slots_;
	struct Freed {
		ParticlePlay play;
		int steps = ParticlePlay::kShownLate;  // it is still seen
	};
	std::vector<Freed> freed_;
	std::array<std::array<std::int32_t, 2>, kBattlers> slid_{}, shaken_{};
	std::array<MoveTint, kBattlers> tints_{};
	MoveTint backdrop_{};
};

}  // namespace pt::apps
