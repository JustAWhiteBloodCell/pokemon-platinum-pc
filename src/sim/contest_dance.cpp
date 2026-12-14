#include "sim/contest_dance.h"

#include <format>

namespace pt::sim::contest::dance {

namespace {

constexpr std::size_t kBpmAt = 2, kLeadStepsAt = 5, kThresholdsAt = 8, kSlotsAt = 2;
// The grade and value for each threshold a distance is within, and past the last.
constexpr std::array<std::uint8_t, kGrades + 1> kGradeOf{0, 0, 1, 1, 2};
constexpr std::uint8_t kMissedGrade = 2;
constexpr std::array<int, kMissed + 1> kPoints{2, 2, 1, 1, 0};

rom::Error tooShort(const char *what, std::size_t size, std::size_t need) {
	return rom::Error{std::format("the Dance's {} table: {} bytes, not {}", what, size, need)};
}

std::uint16_t beatFrame(const Tempo &tempo, std::uint32_t beat) {
	return static_cast<std::uint16_t>((beat * (tempo.slot / 2) + kTimeUnit / 2) / kTimeUnit);
}

}  // namespace

rom::Result<Tables> readTables(rom::Bytes songs, rom::Bytes choice, rom::Bytes kinds) {
	if (songs.size() < kSongs * kSongRecord) {
		return std::unexpected(tooShort("songs", songs.size(), kSongs * kSongRecord));
	}
	if (choice.size() < std::size_t{kRanks} * kCategories * kSongChoiceRecord) {
		return std::unexpected(tooShort("song choice", choice.size(), std::size_t{kRanks} * kCategories * kSongChoiceRecord));
	}
	if (kinds.size() < kKinds * kKindRecord) {
		return std::unexpected(tooShort("kinds", kinds.size(), kKinds * kKindRecord));
	}
	Tables out;
	for (std::size_t s = 0; s < kSongs; ++s) {
		const std::size_t at = s * kSongRecord;
		Song &song = out.songs[s];
		song.bpm = rom::le16(songs, at + kBpmAt);
		song.leadSteps = songs[at + kLeadStepsAt];
		for (std::size_t g = 0; g < kGrades; ++g) {
			song.thresholds[g] = songs[at + kThresholdsAt + g];
		}
		if (song.bpm == 0) {
			return std::unexpected(rom::Error{std::format("Dance song {}: no tempo", s)});
		}
	}
	for (std::size_t r = 0; r < kRanks; ++r) {
		for (std::size_t c = 0; c < kCategories; ++c) {
			const std::size_t at = (r * kCategories + c) * kSongChoiceRecord;
			const std::uint32_t song = rom::le32(choice, at), kind = rom::le32(choice, at + 4);
			if (song >= kSongs || kind >= kKinds) {
				return std::unexpected(rom::Error{std::format("Dance rank {} category {}: song {} kind {}", r, c, song, kind)});
			}
			out.song[r][c] = static_cast<std::uint8_t>(song);
			out.kind[r][c] = static_cast<std::uint8_t>(kind);
		}
	}
	for (std::size_t k = 0; k < kKinds; ++k) {
		out.slots[k] = kinds[k * kKindRecord + kSlotsAt];
		if (out.slots[k] == 0) {
			return std::unexpected(rom::Error{std::format("Dance kind {}: no slots", k)});
		}
	}
	return out;
}

Tempo tempo(const Tables &tables, std::uint8_t rank, std::uint8_t category) {
	const Song &song = tables.songs[tables.song[rank % kRanks][category % kCategories]];
	const std::uint8_t slots = tables.slots[tables.kind[rank % kRanks][category % kCategories]];
	Tempo t{.slot = kSlotTimeAtOneBpm / song.bpm,
			.beats = static_cast<std::uint8_t>(2 * slots),
			.leadSteps = song.leadSteps,
			.thresholds = song.thresholds};
	t.roundFrames = static_cast<std::uint16_t>((t.slot * slots + kTimeUnit / 2) / kTimeUnit);
	return t;
}

Nearest nearestBeat(const Tempo &tempo, std::uint16_t frame) {
	Nearest best{.beat = 0, .distance = 0xFF};
	for (std::uint32_t b = 0; b <= tempo.beats; ++b) {
		const int at = beatFrame(tempo, b);
		const int d = at > frame ? at - frame : frame - at;
		if (d < best.distance) {
			best = {.beat = static_cast<std::uint8_t>(b), .distance = static_cast<std::uint8_t>(d)};
		}
	}
	return best;
}

Step judge(const Tempo &tempo, std::uint16_t frame, std::uint8_t entrant, std::uint8_t direction,
		   std::optional<std::span<const Step>> leadSteps) {
	const Nearest n = nearestBeat(tempo, frame);
	Step s{.frame = frame, .entrant = entrant, .direction = direction, .beat = n.beat};
	std::uint8_t g = 0;
	while (g < kGrades && n.distance > tempo.thresholds[g]) {
		++g;
	}
	s.value = g;
	s.grade = kGradeOf[g];
	if (leadSteps) {
		const Step *answered = nullptr;
		for (const Step &lead : *leadSteps) {
			if (lead.beat + tempo.beats / 2 == n.beat) {
				answered = &lead;
			}
		}
		if (answered == nullptr || (s.grade == 0 && answered->direction != direction)) {
			s.grade = kMissedGrade;
			s.value = kMissed;
		}
	}
	return s;
}

int points(std::uint8_t value) { return value <= kMissed ? kPoints[value] : 0; }

}  // namespace pt::sim::contest::dance
