// Walks the Distortion World in play, from the way in to Giratina, without a window (docs/design/distortion-world.md,
// The walk): a search over the places play stands still in, trying each direction from each with A held for the
// scenes. A place includes where the boulders stand; the party is one member that knows Strength, which A on a boulder
// turns on. Each place where the story moves on (0x4055, the progress bits, a zone further down) is a milestone the
// search starts again from; a milestone it cannot leave is banned and the search goes back to the one before. It holds
// no route: play's own rules find the way each run. It ends at 0 once 0x4055 reaches the value 582's last trigger
// sets, else at 1 with where it stopped. Long: tens of minutes; not a ctest.
//
// usage: pt_walk_distortion ROM [--rules DIR] [--from ZONE,X,Z,PROGRESS] [--state FILE] [--most PLACES] [--seen] [--route]
//   --from   start there with 0x4055 at PROGRESS (default 221's way in: 573, (19, 43), 1)
//   --state  start from a state pt_walk_story kept (story-walk.md), in place of --from
//   --most   places tried before it gives up (default 60000)
//   --seen   list the places of each milestone's search as it is left, and of the last at the end
//   --route  the directions pressed from the start to the last place, a line a milestone: u, d, l and r, each with how
//            many times in a row; A is pressed after each. Also as each milestone is reached, for one it cannot leave
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "apps/play.h"
#include "script/state.h"
#include "sim/distortion.h"

using namespace pt;

namespace {

// The story's counter and its value once 582's last trigger has played (distortion-world.md, The story's chain), and
// the way in: 221's warp puts the player in 573 on its grid's (19, 43), facing down, with the counter at 1.
constexpr std::uint16_t kProgress = 0x4055, kStart = 1, kGoal = 13, kZone = 573;
constexpr std::int32_t kStartX = 19, kStartZ = 43;
// Frames a direction is held at most, and frames a step's aftermath (a script, a sequence, a ride) may take, A held
// and tapped every kTap frames for the scenes' messages.
constexpr int kHold = 40, kSettle = 20000, kTap = 8;
constexpr std::size_t kMostPlaces = 60000;
constexpr std::uint8_t kNoRegion = 0xFF;
// The party's one member: a Pokémon that knows Strength, as the player's must to move the boulders, strong enough
// that Strength wins 581's battle with Cyrus.
constexpr std::uint16_t kMemberSpecies = 387, kMemberLevel = 100, kMemberStat = 999, kTackle = 33, kStrength = 70;
constexpr std::uint8_t kStrengthSlot = 1, kTacklePp = 35, kStrengthPp = 15;
constexpr std::uint8_t kAllBadges = 0xFF;
// The progress word's bits by how far on they are (boulder-holes.md): 579's scenes set bits 10-12 (and 13-15, which
// a filled hole clears again); a boulder sunk in 579 moves from bit k to 3 + k; a filled hole sets 6-8 and clears
// 3 + k. Weighted so each of those adds one, and a boulder lost through a hole (back to bit k) takes one away.
constexpr std::uint32_t kSceneBits = 0x1C00, kSunkBits = 0x38, kFilledBits = 0x1C0;
// The three scenes and the three boulders sunk. Before that, neither 580 nor a hole filled there is further on than
// 579, as its holes want all three.
constexpr int kAllSunk = 6;
constexpr std::uint16_t kHolesZone = 580;
// The zones in the order the story goes down them (distortion-world.md, Lifts).
constexpr std::array<std::uint16_t, 9> kChain{573, 574, 575, 576, 577, 579, 580, 581, 582};

struct Place {
	std::uint16_t zone;
	std::int32_t x, y, z;
	std::uint8_t plane, region;
	std::uint32_t bits;
	std::uint16_t lifts, progress;
	std::vector<std::array<std::int32_t, 2>> boulders;  // the tiles of the zone's boulders, in the people's order
	auto operator<=>(const Place &) const = default;
};

std::uint16_t progressOf(const apps::Game &g) { return script::variable(g.scripts(), kProgress).value_or(0); }

Place placeOf(const apps::Game &g) {
	const sim::FieldState &s = g.state();
	Place p{s.zone,
			s.x,
			s.y,
			s.z,
			static_cast<std::uint8_t>(s.distortionField.plane),
			s.distortionField.region.value_or(kNoRegion),
			s.distortion,
			s.distortionField.liftBits,
			progressOf(g),
			{}};
	for (const sim::Person &person : s.people) {
		if (person.look == sim::boulderLook) {
			p.boulders.push_back({person.x, person.z});
		}
	}
	return p;
}

// How far on the story is: the counter, then the progress bits set, then the zone's place in the chain.
std::tuple<int, int, int> scoreOf(const Place &p) {
	const auto at = std::ranges::find(kChain, p.zone);
	const int filled = std::popcount(p.bits & kFilledBits);
	const int sunk = std::popcount(p.bits & kSceneBits) + std::popcount(p.bits & kSunkBits) + filled;
	const bool all = sunk >= kAllSunk;
	return {p.progress, sunk + (all ? filled : 0), static_cast<int>(at - kChain.begin()) - (p.zone == kHolesZone && !all ? 1 : 0)};
}

void say(const char *what, const Place &p) {
	std::printf("pt_walk_distortion: %s zone %d (%d, %d, %d) plane %d: 0x4055 = %d, bits 0x%x, lifts 0x%x\n", what,
				p.zone, p.x, p.y / sim::FieldWorld::kTileUnits, p.z, p.plane, p.progress, p.bits, p.lifts);
}

bool still(const apps::Game &g) {
	return g.state().motion == sim::Motion::Stand && !g.state().push && !g.state().fall && g.scripts().contexts.empty() &&
		   !sim::distortion::busy(g.state().distortionField) && !g.wild().battle;
}

// What play answered a step it refused, each answer once: a refusal is a fault, a wall is not.
void refused(const rom::Error &error, const Place &at) {
	static std::set<std::string> told;
	if (told.insert(error.message).second) {
		say(("refused (" + error.message + ") in").c_str(), at);
	}
}

// Steps with no direction, A held and tapped, until play stands still; a battle is fought with Strength. False on an
// error or no end.
bool settle(apps::Game &g) {
	for (int k = 0; k < kSettle; ++k) {
		if (g.wild().battle && progressOf(g) >= kGoal) {
			return true;  // Giratina's, where the walk ends
		}
		if (g.wild().battle) {
			if (const auto chosen = g.choose(sim::wild::Choice{.slot = kStrengthSlot}); !chosen) {
				refused(chosen.error(), placeOf(g));
				return false;
			}
			continue;
		}
		if (k > 1 && still(g)) {
			return true;
		}
		if (const auto stepped = g.step(sim::FieldInput{}, k % kTap == 0, true); !stepped) {
			refused(stepped.error(), placeOf(g));
			return false;
		}
	}
	say("no end of what began in", placeOf(g));
	return false;
}

// A direction held until the place changes or something starts, then settled.
bool go(apps::Game &g, std::int8_t dx, std::int8_t dz) {
	const Place from = placeOf(g);
	for (int k = 0; k < kHold; ++k) {
		if (const auto stepped = g.step(sim::FieldInput{.dx = dx, .dz = dz}); !stepped) {
			refused(stepped.error(), from);
			return false;
		}
		if (placeOf(g) != from || !g.scripts().contexts.empty() || sim::distortion::busy(g.state().distortionField)) {
			break;
		}
	}
	return settle(g);
}

// A place the search goes on from, and the ways it took there since the milestone before it.
struct Reached {
	std::vector<std::uint8_t> save;
	std::string ways;
};
struct Milestone {
	Place place;
	Reached reached;
};

// "uuul" as "u3 l".
std::string shortened(const std::string &ways) {
	std::string out;
	for (std::size_t i = 0; i < ways.size();) {
		const std::size_t end = std::min(ways.find_first_not_of(ways[i], i), ways.size());
		out += (out.empty() ? "" : " ") + std::string(1, ways[i]) + (end - i > 1 ? std::to_string(end - i) : "");
		i = end;
	}
	return out;
}

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_walk_distortion: %s\n", message.c_str());
	return 2;
}

}  // namespace

int main(int argc, char **argv) {
	std::setvbuf(stdout, nullptr, _IOLBF, 0);
	if (argc < 2) {
		return fail("usage: pt_walk_distortion ROM [--rules DIR] [--from ZONE,X,Z,PROGRESS] [--state FILE] "
					"[--most PLACES] [--seen] [--route]");
	}
	auto image = rom::Image::load(argv[1]);
	if (!image) {
		return fail(image.error().message);
	}
	apps::PlayOptions options;
	options.rules = "scripts/field";
	options.zone = kZone;
	options.at = std::array<std::int32_t, 2>{kStartX, kStartZ};
	options.facing = sim::Facing::Down;
	options.badges = kAllBadges;
	sim::battle::Battler member;
	member.species = kMemberSpecies;
	member.level = kMemberLevel;
	member.hp = member.maxHp = kMemberStat;
	member.attack = member.defence = member.speed = member.spAttack = member.spDefence = kMemberStat;
	member.moves = {kTackle, kStrength, 0, 0};
	member.pp = {kTacklePp, kStrengthPp, 0, 0};
	options.party = {member};
	std::uint16_t progress = kStart;
	std::size_t most = kMostPlaces;
	bool listSeen = false, tellRoute = false;
	std::string kept;
	for (int i = 2; i < argc; ++i) {
		const std::string_view arg = argv[i];
		const char *value = i + 1 < argc ? argv[i + 1] : "";
		if (arg == "--rules") {
			options.rules = value;
			++i;
		} else if (arg == "--from") {
			int zone = 0, x = 0, z = 0, v = 0;
			if (std::sscanf(value, "%d,%d,%d,%d", &zone, &x, &z, &v) != 4) {
				return fail("--from wants ZONE,X,Z,PROGRESS");
			}
			options.zone = static_cast<std::uint16_t>(zone);
			options.at = std::array<std::int32_t, 2>{x, z};
			progress = static_cast<std::uint16_t>(v);
			++i;
		} else if (arg == "--state") {
			kept = value;
			++i;
		} else if (arg == "--most") {
			most = std::strtoul(value, nullptr, 10);
			++i;
		} else if (arg == "--seen") {
			listSeen = true;
		} else if (arg == "--route") {
			tellRoute = true;
		} else {
			return fail("unknown option " + std::string(arg));
		}
	}
	if (auto set = script::setVariable(options.scripts, kProgress, progress); !set) {
		return fail(set.error().message);
	}
	auto game = apps::Game::create(*image, options);
	if (!game) {
		return fail(game.error().message);
	}
	apps::Game &g = **game;
	if (!kept.empty()) {
		std::ifstream file(kept, std::ios::binary);
		const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
		if (const auto loaded = g.load(bytes); !file || !loaded) {
			return fail(kept + ": " + (loaded ? "cannot be read" : loaded.error().message));
		}
	}
	if (!settle(g)) {
		return fail("play does not stand still at the start");
	}
	struct Way {
		std::int8_t dx, dz;
		char name;
	};
	constexpr std::array<Way, 4> kWays{{{0, -1, 'u'}, {0, 1, 'd'}, {-1, 0, 'l'}, {1, 0, 'r'}}};
	say("starts in", placeOf(g));
	std::vector<Milestone> milestones{{placeOf(g), {g.save(), ""}}};
	std::set<Place> banned;
	std::deque<Reached> queue{{milestones.back().reached.save, ""}};
	std::set<Place> seen{milestones.back().place};
	std::size_t tried = 0;
	// A state kept after a battle lost to Giratina starts at the goal's value: there the way down is the search.
	const auto done = [](const Place &p) { return p.progress >= kGoal && p.zone == kChain.back(); };
	while (!done(milestones.back().place) && tried < most) {
		if (queue.empty()) {
			if (milestones.size() < 2) {
				break;
			}
			if (listSeen) {
				for (const Place &p : seen) {
					say("seen", p);
				}
			}
			banned.insert(milestones.back().place);
			milestones.pop_back();
			say("back to", milestones.back().place);
			queue = {{milestones.back().reached.save, ""}};
			seen = {milestones.back().place};
		}
		const Reached here = std::move(queue.front());
		queue.pop_front();
		for (const auto &[dx, dz, name] : kWays) {
			if (auto loaded = g.load(here.save); !loaded) {
				return fail(loaded.error().message);
			}
			++tried;
			if (!go(g, dx, dz)) {
				continue;
			}
			const Place p = placeOf(g);
			if (banned.contains(p) || !seen.insert(p).second) {
				continue;
			}
			if (scoreOf(p) > scoreOf(milestones.back().place)) {
				std::printf("pt_walk_distortion: after %zu places:\n", tried);
				say("on to", p);
				milestones.push_back({p, {g.save(), here.ways + name}});
				if (tellRoute) {
					std::printf("way there: %s\n", shortened(here.ways + name).c_str());
				}
				queue = {{g.save(), ""}};
				seen = {p};
				break;  // the other directions lead on from the place before, whose way is behind this milestone
			}
			queue.push_back({g.save(), here.ways + name});
		}
	}
	const Place &last = milestones.back().place;
	say(done(last) ? "reached Giratina in" : "stopped in", last);
	std::printf("pt_walk_distortion: %zu places tried, %zu milestones\n", tried, milestones.size());
	if (listSeen) {
		for (const Place &p : seen) {
			say("seen", p);
		}
	}
	if (tellRoute) {
		for (std::size_t i = 1; i < milestones.size(); ++i) {
			const auto &[place, reached] = milestones[i];
			std::printf("route to zone %d (%d, %d), 0x4055 = %d: %s\n", place.zone, place.x, place.z, place.progress,
						shortened(reached.ways).c_str());
		}
	}
	return done(last) ? 0 : 1;
}
