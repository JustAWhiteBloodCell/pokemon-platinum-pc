#pragma once

// The contest's Dance round (docs/design/contest.md, Dance): the song and its tempo, and how each step is judged.
// Each round has a lead's half, then the backups' half, in which they answer the lead's steps a half later.

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "rom/bytes.h"
#include "rom/rom.h"
#include "sim/contest.h"

namespace pt::sim::contest::dance {

inline constexpr std::uint8_t kRanks = 4, kSongs = 7, kKinds = 2, kGrades = 4;

// The songs (overlay 17, 7 records of 12 bytes): the tempo, the lead's step count and the four grading thresholds.
inline constexpr rom::CodeTable kSongTable{17, 0x17F44};
inline constexpr std::size_t kSongRecord = 12;
// The song and kind for each rank and category (overlay 17, rank-major, two u32 per cell).
inline constexpr rom::CodeTable kSongChoiceTable{17, 0x17FEC};
inline constexpr std::size_t kSongChoiceRecord = 8;
// Each kind's slots per round (overlay 17, 4 bytes per kind, the slots at +2).
inline constexpr rom::CodeTable kKindTable{17, 0x17E84};
inline constexpr std::size_t kKindRecord = 4;
// The computer dancers' reach by skill (1-4), then the chance in 100 a lead repeats its last direction, by rank.
inline constexpr rom::CodeTable kDancerTable{17, 0x19940};
inline constexpr std::size_t kDancerTableBytes = 8;

struct Song {
	std::uint16_t bpm = 0;
	std::uint8_t leadSteps = 0;
	std::array<std::uint8_t, kGrades> thresholds{};  // frames from the nearest beat, for grades 0-3
	bool operator==(const Song &) const = default;
};

struct Tables {
	std::array<Song, kSongs> songs{};
	std::array<std::array<std::uint8_t, kCategories>, kRanks> song{};  // the song of each rank and category
	std::array<std::array<std::uint8_t, kCategories>, kRanks> kind{};
	std::array<std::uint8_t, kKinds> slots{};  // step slots per round, two beats each
	std::array<std::uint8_t, 4> reach{};  // by skill: how far a computer's timing strays, before the rank scales it
	std::array<std::uint8_t, kRanks> copyChance{};  // in 100, by rank
	bool operator==(const Tables &) const = default;
};
// Reads the four tables. Fails on short tables, a song or kind past its table, a zero tempo and no slots.
[[nodiscard]] rom::Result<Tables> readTables(rom::Bytes songs, rom::Bytes choice, rom::Bytes kinds, rom::Bytes dancers);

// The fixed point the game times a round in: 1/10000 frame.
inline constexpr std::uint32_t kTimeUnit = 10000;
inline constexpr std::uint32_t kSlotTimeAtOneBpm = 18'000'000;  // a slot at 1 BPM, in kTimeUnit

// One round's timing.
struct Tempo {
	std::uint32_t slot = 0;  // in kTimeUnit
	std::uint16_t roundFrames = 0;
	std::uint8_t beats = 0;  // two per slot; the backups answer beats / 2 later
	std::uint8_t leadSteps = 0;
	std::array<std::uint8_t, kGrades> thresholds{};
	std::uint8_t kind = 0;
	bool operator==(const Tempo &) const = default;
};
[[nodiscard]] Tempo tempo(const Tables &tables, std::uint8_t rank, std::uint8_t category);

// A judged step, as the game queues it.
struct Step {
	std::uint16_t frame = 0;  // from the round's start
	std::uint8_t entrant = 0;
	std::uint8_t direction = 0;  // 1-4: up, down, left, right
	std::uint8_t grade = 0, value = 0;  // grade 0-2 and value 0-4 (kMissed)
	std::uint8_t beat = 0;
	bool operator==(const Step &) const = default;
};
inline constexpr std::uint8_t kMissed = 4;

// The beat nearest a frame (beat k at (k * slot / 2 + kTimeUnit / 2) / kTimeUnit frames, the earlier on a tie) and
// the frames between.
struct Nearest {
	std::uint8_t beat = 0, distance = 0;
	bool operator==(const Nearest &) const = default;
};
[[nodiscard]] Nearest nearestBeat(const Tempo &tempo, std::uint16_t frame);

// Judges a lead's step, or a backup's against the lead's steps of the pass (the one at the backup's beat less
// beats / 2, in the same direction, counts; another direction or no step there is kMissed).
[[nodiscard]] Step judge(const Tempo &tempo, std::uint16_t frame, std::uint8_t entrant, std::uint8_t direction,
						 std::optional<std::span<const Step>> leadSteps);

// A computer dancer's own generator: state × 0x6C078965 + 1, the high 16 bits. The stage seeds each computer's with a
// field draw at each round's start (Draws::field).
struct DancerLcg {
	std::uint32_t state = 0;
	std::uint16_t next() {
		state = state * 0x6C078965u + 1u;
		return static_cast<std::uint16_t>(state >> 16);
	}
	bool operator==(const DancerLcg &) const = default;
};

// A computer lead's steps for its round: the frame of each and its direction (0-3; the judged step's is one more).
struct LeadPlan {
	std::vector<std::uint16_t> frames;
	std::vector<std::uint8_t> directions;
	bool operator==(const LeadPlan &) const = default;
};
// Draws a computer lead's steps (re/contest.md, C8): the slots, then each step's lateness in slot order, then the
// directions. Fails when the round has too few slots for the steps.
[[nodiscard]] rom::Result<LeadPlan> planLead(const Tables &tables, const Tempo &tempo, std::uint8_t rank,
											 std::uint8_t skill, DancerLcg &lcg);

// A computer backup's answers to a lead's steps: for each, the frame it steps at (a half-round after its plan, and
// never sooner than a slot less two frames after its last) and the direction (1-4). Draws from its own generator
// (re/contest.md, C9): the plan's lateness, then a mistake roll, then on a mistake directions until one differs from
// the lead's. Off-line only: a link contest's Cute and Smart scaling is not built.
struct Answer {
	std::uint16_t frame = 0;
	std::uint8_t direction = 0;
	bool operator==(const Answer &) const = default;
};
[[nodiscard]] std::vector<Answer> planBackup(const Tables &tables, const Tempo &tempo, std::uint8_t rank,
											 std::uint8_t skill, std::span<const Step> leadSteps, DancerLcg &lcg);

// A dancer of the round: a computer, with its skill, or a human whose presses are given.
struct Dancer {
	bool computer = true;
	std::uint8_t skill = 0;
};
// A human's press in a pass: its frame and direction (1-4).
struct Press {
	std::uint8_t entrant = 0;
	std::uint16_t frame = 0;
	std::uint8_t direction = 0;
};
// One pass of a lead's turn (re/contest.md, C10): the lead's steps (planned by a computer, or a human lead's presses),
// each stepped no sooner than a slot less 2 frames after the last, then the backups' answers and the human backups'
// presses, all judged. A turn is two passes; each computer's generator runs on from one to the next, seeded at the
// turn's start by Draws::danceSeeds.
[[nodiscard]] rom::Result<std::vector<Step>> playPass(const Tables &tables, const Tempo &tempo, std::uint8_t rank,
													  std::uint8_t lead, const std::array<Dancer, kEntrants> &dancers,
													  std::array<DancerLcg, kEntrants> &lcgs,
													  std::span<const Press> presses);

// The points a step's value gives its entrant's Dance score.
[[nodiscard]] int points(std::uint8_t value);

}  // namespace pt::sim::contest::dance
