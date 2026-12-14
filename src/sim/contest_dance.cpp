#include "sim/contest_dance.h"

#include <algorithm>
#include <format>

namespace pt::sim::contest::dance {

namespace {

constexpr std::size_t kBpmAt = 2, kLeadStepsAt = 5, kThresholdsAt = 8, kSlotsAt = 2;
// The grade and value for each threshold a distance is within, and past the last.
constexpr std::array<std::uint8_t, kGrades + 1> kGradeOf{0, 0, 1, 1, 2};
constexpr std::uint8_t kMissedGrade = 2;
constexpr std::array<int, kMissed + 1> kPoints{2, 2, 1, 1, 0};
constexpr std::size_t kCopyChanceAt = 4;
constexpr std::uint8_t kUltra = 2, kDirections = 4, kHundred = 100;
// How late a step may land: a quarter slot for kind 0, a sixth for kind 1.
constexpr std::array<std::uint32_t, kKinds> kLatenessDivisor{4, 6};
// The odd-slot draw at Ultra and Master: its low byte under this starts the slot over.
constexpr std::uint8_t kOddSlotKeep = 0x80;
// The mistake chance's terms (re/contest.md, C9): a skill's awkward direction, a change of direction, a change of beat
// parity, and a long gap.
constexpr std::array<std::uint8_t, 4> kAwkwardDirection{1, 2, 4, 3};  // by skill; 4 never comes up for skill 2's
constexpr int kAwkward = 3, kTurn = 8, kOffBeat = 2, kLongGap = 5, kLongGapBeats = 8;
// Frames a backup waits after a step: a slot less this.
constexpr std::uint32_t kCooldownLess = 2;

// A backup's reach by rank: ×2 at Normal and Great, ×1.5 at Ultra, ×1 at Master (truncated).
int backupScale(int x, std::uint8_t rank) {
	if (rank < kUltra) {
		return 2 * x;
	}
	return rank == kUltra ? x + x / 2 : x;
}

int mistakeChance(std::uint8_t skill, std::span<const Step> leads, std::size_t i, std::uint8_t rank) {
	const Step &lead = leads[i];
	int m = lead.direction == kAwkwardDirection[skill % kAwkwardDirection.size()] ? kAwkward : 0;
	if (i > 0) {
		const Step &before = leads[i - 1];
		m += before.direction != 0 && before.direction != lead.direction ? kTurn : 0;
		m += before.beat % 2 != lead.beat % 2 ? kOffBeat : 0;
		m += lead.beat - before.beat >= kLongGapBeats ? kLongGap : 0;
	}
	return backupScale(m, rank);
}

rom::Error tooShort(const char *what, std::size_t size, std::size_t need) {
	return rom::Error{std::format("the Dance's {} table: {} bytes, not {}", what, size, need)};
}

std::uint16_t beatFrame(const Tempo &tempo, std::uint32_t beat) {
	return static_cast<std::uint16_t>((beat * (tempo.slot / 2) + kTimeUnit / 2) / kTimeUnit);
}

}  // namespace

rom::Result<Tables> readTables(rom::Bytes songs, rom::Bytes choice, rom::Bytes kinds, rom::Bytes dancers) {
	if (dancers.size() < kDancerTableBytes) {
		return std::unexpected(tooShort("dancers", dancers.size(), kDancerTableBytes));
	}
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
	std::copy_n(dancers.begin(), out.reach.size(), out.reach.begin());
	std::copy_n(dancers.begin() + kCopyChanceAt, out.copyChance.size(), out.copyChance.begin());
	return out;
}

Tempo tempo(const Tables &tables, std::uint8_t rank, std::uint8_t category) {
	const Song &song = tables.songs[tables.song[rank % kRanks][category % kCategories]];
	const std::uint8_t slots = tables.slots[tables.kind[rank % kRanks][category % kCategories]];
	Tempo t{.slot = kSlotTimeAtOneBpm / song.bpm,
			.beats = static_cast<std::uint8_t>(2 * slots),
			.leadSteps = song.leadSteps,
			.thresholds = song.thresholds,
			.kind = tables.kind[rank % kRanks][category % kCategories]};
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
		if (answered == nullptr || answered->direction != direction) {
			s.grade = kMissedGrade;
			s.value = kMissed;
		}
	}
	return s;
}

rom::Result<LeadPlan> planLead(const Tables &tables, const Tempo &tempo, std::uint8_t rank, std::uint8_t skill,
							   DancerLcg &lcg) {
	const bool fine = rank >= kUltra;  // half slots, none next to another
	const std::uint32_t usable = fine ? tempo.beats / 2u : tempo.beats / 4u;
	const std::uint32_t slot = fine ? tempo.slot / 2 : tempo.slot;
	const std::uint32_t room = fine ? (usable - 1) / 2 : usable - 1;  // slot 0 is never used
	if (tempo.leadSteps > room) {
		return std::unexpected(rom::Error{std::format("a Dance lead of {} steps in {} slots", tempo.leadSteps, usable)});
	}
	std::vector<bool> used(usable);
	for (std::uint8_t i = 0; i < tempo.leadSteps;) {
		const std::uint32_t s = lcg.next() % usable;
		if (s == 0 || used[s]) {
			continue;
		}
		if (fine) {
			if (used[s - 1] || (s + 1 < usable && used[s + 1])) {
				continue;
			}
			if (s % 2 == 1 && (lcg.next() & 0xFF) < kOddSlotKeep) {
				continue;
			}
		}
		used[s] = true;
		++i;
	}
	const std::uint32_t late = (tempo.slot / kLatenessDivisor[tempo.kind % kKinds] + kTimeUnit / 2) / kTimeUnit;
	const int multiplied = tables.reach[skill % tables.reach.size()];
	const std::array<int, kRanks> scaled{multiplied * 2, multiplied, multiplied / 2, multiplied / 3};
	const int reach = scaled[rank % kRanks];
	LeadPlan plan;
	for (std::uint32_t s = 1; s < usable; ++s) {
		if (!used[s]) {
			continue;
		}
		const int base = static_cast<int>((s * slot + kTimeUnit / 2) / kTimeUnit);
		int t = std::max(0, base + lcg.next() % (reach + 2) - (reach / 2 + 1));
		// Early or too late lands at the slot's last frame.
		if (t < base || static_cast<std::uint32_t>(t - base) >= late) {
			t = base + static_cast<int>(late) - 1;
		}
		plan.frames.push_back(static_cast<std::uint16_t>(t));
	}
	if (tempo.leadSteps == 0) {
		return plan;
	}
	plan.directions.push_back(static_cast<std::uint8_t>(lcg.next() % kDirections));
	for (std::uint8_t i = 1; i < tempo.leadSteps; ++i) {
		const bool last = i + 1 == tempo.leadSteps;
		if (!last && lcg.next() % kHundred < tables.copyChance[rank % kRanks]) {
			plan.directions.push_back(plan.directions.back());
		} else {
			plan.directions.push_back(static_cast<std::uint8_t>(lcg.next() % kDirections));
		}
	}
	return plan;
}

std::vector<Answer> planBackup(const Tables &tables, const Tempo &tempo, std::uint8_t rank, std::uint8_t skill,
							   std::span<const Step> leadSteps, DancerLcg &lcg) {
	const int reach = backupScale(tables.reach[skill % tables.reach.size()], rank);
	const int half = tempo.roundFrames / 2;
	const int cooldown = static_cast<int>(tempo.slot / kTimeUnit - kCooldownLess);
	std::vector<Answer> out;
	for (std::size_t i = 0; i < leadSteps.size(); ++i) {
		const Step &lead = leadSteps[i];
		const int base = static_cast<int>((lead.beat * (tempo.slot / 2) + kTimeUnit / 2) / kTimeUnit);
		const int planned = std::max(0, base + lcg.next() % (reach + 2) - (reach / 2 + 1));
		Answer a{.direction = lead.direction};
		if (lcg.next() % kHundred < reach + mistakeChance(skill, leadSteps, i, rank)) {
			do {
				a.direction = static_cast<std::uint8_t>(lcg.next() % kDirections + 1);
			} while (a.direction == lead.direction);
		}
		a.frame = static_cast<std::uint16_t>(
			out.empty() ? planned + half : std::max(planned + half, out.back().frame + cooldown + 1));
		out.push_back(a);
	}
	return out;
}

rom::Result<std::vector<Step>> playPass(const Tables &tables, const Tempo &tempo, std::uint8_t rank, std::uint8_t lead,
										 const std::array<Dancer, kEntrants> &dancers,
										 std::array<DancerLcg, kEntrants> &lcgs, std::span<const Press> presses) {
	if (lead >= kEntrants) {
		return std::unexpected(rom::Error{std::format("a Dance pass led by entrant {}", lead)});
	}
	std::vector<Step> leads;
	if (dancers[lead].computer) {
		auto plan = planLead(tables, tempo, rank, dancers[lead].skill, lcgs[lead]);
		if (!plan) {
			return std::unexpected(plan.error());
		}
		const int wait = static_cast<int>(tempo.slot / kTimeUnit - kCooldownLess) + 1;
		int last = -wait;
		for (std::size_t i = 0; i < plan->frames.size(); ++i) {
			last = std::max<int>(plan->frames[i], last + wait);
			leads.push_back(judge(tempo, static_cast<std::uint16_t>(last), lead,
								  static_cast<std::uint8_t>(plan->directions[i] + 1), std::nullopt));
		}
	} else {
		for (const Press &p : presses) {
			if (p.entrant == lead) {
				leads.push_back(judge(tempo, p.frame, lead, p.direction, std::nullopt));
			}
		}
	}
	std::vector<Step> out = leads;
	for (std::uint8_t k = 0; k < kEntrants; ++k) {
		if (k == lead) {
			continue;
		}
		if (dancers[k].computer) {
			for (const Answer &a : planBackup(tables, tempo, rank, dancers[k].skill, leads, lcgs[k])) {
				out.push_back(judge(tempo, a.frame, k, a.direction, leads));
			}
			continue;
		}
		for (const Press &p : presses) {
			if (p.entrant == k) {
				out.push_back(judge(tempo, p.frame, k, p.direction, leads));
			}
		}
	}
	return out;
}

int points(std::uint8_t value) { return value <= kMissed ? kPoints[value] : 0; }

}  // namespace pt::sim::contest::dance
