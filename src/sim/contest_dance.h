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
	bool operator==(const Tables &) const = default;
};
// Reads the three tables. Fails on short tables, a song or kind past its table, a zero tempo and no slots.
[[nodiscard]] rom::Result<Tables> readTables(rom::Bytes songs, rom::Bytes choice, rom::Bytes kinds);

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

// Judges a lead's step, or a backup's against the lead's steps of the round (those at the backup's beat less
// beats / 2 with the same direction count; another direction or no step there is kMissed).
[[nodiscard]] Step judge(const Tempo &tempo, std::uint16_t frame, std::uint8_t entrant, std::uint8_t direction,
						 std::optional<std::span<const Step>> leadSteps);

// The points a step's value gives its entrant's Dance score.
[[nodiscard]] int points(std::uint8_t value);

}  // namespace pt::sim::contest::dance
