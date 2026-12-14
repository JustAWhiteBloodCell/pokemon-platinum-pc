// The Dance's tables, tempo and judging (docs/design/contest.md, Dance): synthetic tables, and the steps a real
// contest's first two rounds judged and the computer leads' plans (tools/harness/contest_dance.py).
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "rom_fixture.h"
#include "sim/contest_dance.h"

using namespace pt;
using test::failures;

namespace {

namespace sd = sim::contest::dance;
namespace sc = sim::contest;

constexpr std::uint8_t kNormal = 0, kMaster = 3, kCool = 0, kCute = 2;

// Song s: 120 BPM, s + 2 lead steps, thresholds 2, 2, 3, 3; Normal sings song 0 (kind 0), Master song 1 (kind 1).
struct Blobs {
	std::vector<std::uint8_t> songs = std::vector<std::uint8_t>(sd::kSongs * sd::kSongRecord);
	std::vector<std::uint8_t> choice = std::vector<std::uint8_t>(std::size_t{sd::kRanks} * sc::kCategories * sd::kSongChoiceRecord);
	std::vector<std::uint8_t> kinds = std::vector<std::uint8_t>(sd::kKinds * sd::kKindRecord);
	std::vector<std::uint8_t> dancers{1, 2, 3, 4, 90, 40, 0, 0};
};

Blobs blobs() {
	Blobs b;
	for (std::size_t s = 0; s < sd::kSongs; ++s) {
		std::uint8_t *r = b.songs.data() + s * sd::kSongRecord;
		r[2] = 120;
		r[5] = static_cast<std::uint8_t>(s + 2);
		r[8] = 2, r[9] = 2, r[10] = 3, r[11] = 3;
	}
	for (std::size_t c = 0; c < sc::kCategories; ++c) {
		std::uint8_t *master = b.choice.data() + (kMaster * sc::kCategories + c) * sd::kSongChoiceRecord;
		master[0] = 1;
		master[4] = 1;
	}
	b.kinds[2] = 16;
	b.kinds[sd::kKindRecord + 2] = 12;
	return b;
}

// A lead at Master: slots of 7.5 frames, none next to another, each step 0-3 frames after its slot; and a lead of
// more steps than the slots hold is refused.
void leads(const sd::Tables &t) {
	const sd::Tempo master = sd::tempo(t, kMaster, kCool);
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		sd::DancerLcg lcg{seed};
		auto plan = sd::planLead(t, master, kMaster, 3, lcg);
		PT_CHECK(plan && plan->frames.size() == master.leadSteps && plan->directions.size() == master.leadSteps);
		if (!plan) {
			continue;
		}
		for (std::size_t i = 0; i < plan->frames.size(); ++i) {
			const int slot = plan->frames[i] * 2 / 15;
			PT_CHECK(slot > 0 && plan->directions[i] < 4);
			PT_CHECK(i == 0 || plan->frames[i] - plan->frames[i - 1] > 8);
		}
	}
	// Backups at Master answer a slot (15 frames) apart at the least, half a round later; a wrong answer's direction
	// is never the lead's.
	const std::vector<sd::Step> lead{{.frame = 15, .direction = 1, .beat = 2}, {.frame = 30, .direction = 4, .beat = 3},
									 {.frame = 75, .direction = 2, .beat = 13}};
	int wrong = 0;
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		sd::DancerLcg lcg{seed};
		const std::vector<sd::Answer> a = sd::planBackup(t, master, kMaster, 0, lead, lcg);
		PT_CHECK(a.size() == lead.size());
		for (std::size_t i = 0; i < a.size(); ++i) {
			PT_CHECK(a[i].direction >= 1 && a[i].direction <= 4 && a[i].frame >= master.roundFrames / 2);
			PT_CHECK(i == 0 || a[i].frame - a[i - 1].frame >= 14);
			wrong += a[i].direction != lead[i].direction;
		}
	}
	PT_CHECK(wrong > 0);
	sd::Tempo crowded = master;
	crowded.leadSteps = 6;
	sd::DancerLcg lcg{1};
	PT_CHECK(!sd::planLead(t, crowded, kMaster, 3, lcg));
}

void tables() {
	Blobs b = blobs();
	auto t = sd::readTables(b.songs, b.choice, b.kinds, b.dancers);
	PT_CHECK(t.has_value());
	if (!t) {
		return;
	}
	const sd::Tempo normal = sd::tempo(*t, kNormal, kCool);
	PT_CHECK(normal.slot == 150000 && normal.roundFrames == 240 && normal.beats == 32 && normal.leadSteps == 2);
	PT_CHECK((normal.thresholds == std::array<std::uint8_t, 4>{2, 2, 3, 3}));
	const sd::Tempo master = sd::tempo(*t, kMaster, kCute);
	PT_CHECK(master.roundFrames == 180 && master.beats == 24 && master.leadSteps == 3);
	// Short tables, a song past the table, no tempo, no slots.
	PT_CHECK(!sd::readTables(rom::Bytes(b.songs).first(b.songs.size() - 1), b.choice, b.kinds, b.dancers));
	PT_CHECK(!sd::readTables(b.songs, rom::Bytes(b.choice).first(8), b.kinds, b.dancers));
	PT_CHECK(!sd::readTables(b.songs, b.choice, rom::Bytes(b.kinds).first(4), b.dancers));
	Blobs bad = blobs();
	bad.choice[0] = sd::kSongs;
	PT_CHECK(!sd::readTables(bad.songs, bad.choice, bad.kinds, bad.dancers));
	bad = blobs();
	bad.songs[2] = 0;
	PT_CHECK(!sd::readTables(bad.songs, bad.choice, bad.kinds, bad.dancers));
	bad = blobs();
	bad.kinds[2] = 0;
	PT_CHECK(!sd::readTables(bad.songs, bad.choice, bad.kinds, bad.dancers));
	PT_CHECK(!sd::readTables(b.songs, b.choice, b.kinds, rom::Bytes(b.dancers).first(7)));
	PT_CHECK(t->reach[3] == 4 && t->copyChance[1] == 40);
	leads(*t);
}

// Beats every 7.5 frames at 120 BPM: beat k at (75000k + 5000) / 10000, the earlier beat on a tie.
void beats() {
	const sd::Tempo t{.slot = 150000, .roundFrames = 240, .beats = 32, .leadSteps = 3, .thresholds = {2, 2, 3, 3}};
	PT_CHECK((sd::nearestBeat(t, 63) == sd::Nearest{8, 3}));
	PT_CHECK((sd::nearestBeat(t, 130) == sd::Nearest{17, 2}));  // beat 17 at 128
	PT_CHECK((sd::nearestBeat(t, 133) == sd::Nearest{18, 2}));
	PT_CHECK((sd::nearestBeat(t, 214) == sd::Nearest{28, 4}));  // 210 and 218: the earlier
	PT_CHECK(sd::points(0) == 2 && sd::points(3) == 1 && sd::points(sd::kMissed) == 0);
}

// The steps a Normal cool contest judged in its first two rounds, entrant 3 leading: frame, entrant, direction,
// grade, value, beat, and whether a lead step.
struct Seen {
	std::uint16_t frame;
	std::uint8_t entrant, direction, grade, value, beat;
	bool lead;
};
constexpr std::array<std::array<Seen, 12>, 2> kSeen{{
	{{{17, 3, 2, 0, 0, 2, true},
	  {31, 3, 2, 0, 0, 4, true},
	  {63, 3, 3, 1, 2, 8, true},
	  {130, 2, 2, 2, 4, 17, false},
	  {133, 0, 4, 2, 4, 18, false},
	  {138, 1, 2, 1, 2, 18, false},
	  {149, 2, 2, 0, 0, 20, false},
	  {152, 1, 2, 0, 0, 20, false},
	  {165, 0, 4, 2, 4, 22, false},
	  {179, 1, 3, 0, 0, 24, false},
	  {180, 2, 3, 0, 0, 24, false},
	  {197, 0, 4, 2, 4, 26, false}}},
	{{{33, 3, 2, 1, 2, 4, true},
	  {48, 3, 2, 1, 2, 6, true},
	  {91, 3, 1, 0, 0, 12, true},
	  {148, 2, 2, 0, 0, 20, false},
	  {150, 0, 4, 2, 4, 20, false},
	  {151, 1, 2, 0, 0, 20, false},
	  {166, 2, 2, 0, 0, 22, false},
	  {168, 1, 2, 1, 2, 22, false},
	  {182, 0, 4, 2, 4, 24, false},
	  {207, 2, 1, 1, 2, 28, false},
	  {214, 0, 4, 2, 4, 28, false},
	  {214, 1, 1, 2, 4, 28, false}}},
}};
// Each entrant's score after round 1, as the game kept it.
constexpr std::array<int, sc::kEntrants> kAfterRound1{0, 5, 4, 5};

void replaysTheGame(const sd::Tempo &t) {
	std::array<int, sc::kEntrants> score{};
	for (std::size_t r = 0; r < kSeen.size(); ++r) {
		std::vector<sd::Step> leads;
		for (const Seen &s : kSeen[r]) {
			const sd::Step got = s.lead ? sd::judge(t, s.frame, s.entrant, s.direction, std::nullopt)
										: sd::judge(t, s.frame, s.entrant, s.direction, leads);
			const sd::Step want{s.frame, s.entrant, s.direction, s.grade, s.value, s.beat};
			if (got != want) {
				std::printf("round %zu frame %u entrant %u: grade %u value %u beat %u, the game %u %u %u\n", r + 1,
							s.frame, s.entrant, got.grade, got.value, got.beat, s.grade, s.value, s.beat);
			}
			PT_CHECK(got == want);
			if (s.lead) {
				leads.push_back(got);
			}
			score[s.entrant] += sd::points(got.value);
		}
		if (r == 0) {
			PT_CHECK(score == kAfterRound1);
		}
	}
}

// The computer backups' generator words before each pass's first answer (entrants 1 and 2), from the harness.
constexpr std::array<std::array<std::uint32_t, 2>, 2> kBackupSeeds{{{0x348E, 0xFCAE}, {0x6AD8F660, 0x0D11C780}}};
constexpr std::uint8_t kComputerSkill = 3;

void replaysTheBackups(const sd::Tables &t, const sd::Tempo &normal) {
	for (std::size_t r = 0; r < kSeen.size(); ++r) {
		std::vector<sd::Step> leads;
		for (const Seen &s : kSeen[r]) {
			if (s.lead) {
				leads.push_back(sd::judge(normal, s.frame, s.entrant, s.direction, std::nullopt));
			}
		}
		for (std::uint8_t k = 1; k <= 2; ++k) {
			sd::DancerLcg lcg{kBackupSeeds[r][k - 1u]};
			const std::vector<sd::Answer> got = sd::planBackup(t, normal, kNormal, kComputerSkill, leads, lcg);
			std::vector<sd::Answer> want;
			for (const Seen &s : kSeen[r]) {
				if (!s.lead && s.entrant == k) {
					want.push_back({s.frame, s.direction});
				}
			}
			if (got != want) {
				std::printf("pass %zu entrant %u: first answer at %u, the game's %u\n", r + 1, k,
							got.empty() ? 0 : got[0].frame, want.empty() ? 0 : want[0].frame);
			}
			PT_CHECK(got == want);
		}
	}
}

// The leads the harness saw at Normal (song 0): the dancer's generator before, its skill, the frames and directions
// it planned, and the generator after.
struct SeenLead {
	std::uint32_t seed;
	std::uint8_t skill;
	std::array<std::uint16_t, 3> frames;
	std::array<std::uint8_t, 3> directions;
	std::uint32_t after;
};
constexpr std::array<SeenLead, 4> kSeenLeads{{
	{0x14f, 3, {17, 31, 63}, {1, 1, 2}, 0x446e79a4},
	{0x1cc3, 3, {45, 61, 93}, {3, 3, 1}, 0xcc653489},
	{0xb61e, 3, {18, 78, 108}, {1, 1, 3}, 0x27d387ef},
	{0x0, 0, {33, 78, 105}, {1, 1, 1}, 0xdddd8657},
}};

void replaysTheLeads(const sd::Tables &t, const sd::Tempo &normal) {
	for (const SeenLead &seen : kSeenLeads) {
		sd::DancerLcg lcg{seen.seed};
		auto plan = sd::planLead(t, normal, kNormal, seen.skill, lcg);
		PT_CHECK(plan.has_value());
		if (!plan) {
			continue;
		}
		const bool same = std::ranges::equal(plan->frames, seen.frames) &&
						  std::ranges::equal(plan->directions, seen.directions) && lcg.state == seen.after;
		if (!same) {
			std::printf("lead from %#x: frames %u %u %u, the game's %u %u %u\n", seen.seed, plan->frames[0],
						plan->frames[1], plan->frames[2], seen.frames[0], seen.frames[1], seen.frames[2]);
		}
		PT_CHECK(same);
	}
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("contest_dance_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	auto songs = rom::codeAt(*image, sd::kSongTable, sd::kSongs * sd::kSongRecord);
	auto choice = rom::codeAt(*image, sd::kSongChoiceTable, std::size_t{sd::kRanks} * sc::kCategories * sd::kSongChoiceRecord);
	auto kinds = rom::codeAt(*image, sd::kKindTable, sd::kKinds * sd::kKindRecord);
	auto dancers = rom::codeAt(*image, sd::kDancerTable, sd::kDancerTableBytes);
	PT_CHECK(songs && choice && kinds && dancers);
	if (!songs || !choice || !kinds || !dancers) {
		return;
	}
	auto t = sd::readTables(*songs, *choice, *kinds, *dancers);
	PT_CHECK(t.has_value());
	if (!t) {
		return;
	}
	// What the harness read at a Normal contest's Dance: slot, round length, lead steps and thresholds.
	const sd::Tempo normal = sd::tempo(*t, kNormal, kCool);
	PT_CHECK(normal.slot == 150000 && normal.roundFrames == 240 && normal.leadSteps == 3 && normal.beats == 32);
	PT_CHECK((normal.thresholds == std::array<std::uint8_t, 4>{2, 2, 3, 3}));
	std::printf("contest_dance_test: the player's ROM: Normal round %u frames\n", normal.roundFrames);
	replaysTheGame(normal);
	replaysTheLeads(*t, normal);
	replaysTheBackups(*t, normal);
}

}  // namespace

int main() {
	tables();
	beats();
	playersRom();
	return test::finish("contest_dance_test");
}
