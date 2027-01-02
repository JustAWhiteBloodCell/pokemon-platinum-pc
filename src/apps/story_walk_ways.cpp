// The walk's ways (docs/design/story-walk.md, Ways): the scout tries each direction from each tile it can stand on, by
// play's own rules, and the walk follows what it found.
#include <algorithm>
#include <functional>
#include <format>
#include <limits>
#include <queue>
#include <tuple>
#include <vector>

#include "apps/story_walk.h"
#include "sim/field_poison.h"

namespace pt::apps {
namespace {

using sim::Facing;

constexpr std::array kWays{Facing::Up, Facing::Down, Facing::Left, Facing::Right};
constexpr int kMostLeaves = 3;  // of a zone by one door or edge, on the way to one zone
constexpr int kOneEdge = 16;    // tiles: ways out this near each other, in one line, are one
constexpr int kScoutHold = 16, kScoutFrames = 240;  // frames a direction is held, and a step may take with its warp
// Motions that end on the tile ahead or the same one: no ice, ledge, slope, push tile or boulder.
constexpr std::array kPlain{sim::Motion::Stand, sim::Motion::Turn, sim::Motion::Walk, sim::Motion::Run};
constexpr int kScoutTold = 1200;  // frames for the message of a member hurt by poison
constexpr std::uint32_t kScoutSeed = 0x5C007;
// Scripts from here on are common ones (game-scripts.md); trainers on the way start one of them each time.
constexpr std::uint16_t kFirstCommonScript = 2000;
// What a move clears out of the way, by its look, and the move: a rock (Rock Smash) and a tree (Cut).
struct Cleared {
	std::uint16_t look, move;
};
constexpr std::array kCleared{Cleared{85, 249}, Cleared{86, 15}};
constexpr int kClearTries = 2;
constexpr int kStepHold = 40;  // frames the pad is held for it at most
constexpr int kHolds = 3;  // of a direction for one step: the first may only turn the player or ask for Strength
constexpr std::uint16_t kBoulder = 84;  // a person's look
constexpr int kZoneScriptTries = 3, kCommonScriptTries = 20;

sim::FieldInput pad(Facing way) {
	switch (way) {
	case Facing::Up: return {.dz = -1};
	case Facing::Down: return {.dz = 1};
	case Facing::Left: return {.dx = -1};
	case Facing::Right: return {.dx = 1};
	}
	return {};
}

}  // namespace

StoryWalk::Place StoryWalk::placeOf(const Game &game) {
	const sim::FieldState &s = game.state();
	return {s.x, s.z, s.y, s.onBridge};
}

rom::Result<void> StoryWalk::hold(Facing way) {
	bool moving = false;
	for (int k = 0; k < kScoutFrames; ++k) {
		const bool held = !moving && k < kScoutHold;
		if (auto done = frame(held ? pad(way) : sim::FieldInput{}, false, false); !done) {
			return done;
		}
		const sim::Motion motion = game_->state().motion;
		moving = moving || (motion != sim::Motion::Stand && motion != sim::Motion::Turn);
		if (!held && !busy()) {
			break;
		}
		if (!game_->scripts().contexts.empty() || game_->battle() || game_->doubles() ||
			sim::distortion::busy(game_->state().distortionField)) {
			break;  // settle() plays it
		}
	}
	return {};
}

StoryWalk::ScoutEnd StoryWalk::scoutStep(Facing way) {
	Game &g = *scout_;
	const std::uint16_t zone = g.state().zone;
	bool moving = false;
	for (int k = 0; k < kScoutFrames; ++k) {
		const bool held = !moving && k < kScoutHold;
		if (!g.step(held ? pad(way) : sim::FieldInput{})) {
			return ScoutEnd::Nowhere;
		}
		if (g.battle() || g.doubles()) {
			// The scout only asks where a step leads. Leaving starts the field again, with its level scripts.
			if (!g.leaveBattle()) {
				return ScoutEnd::Nowhere;
			}
			for (int still = 0; still < kScoutFrames && !g.scripts().contexts.empty(); ++still) {
				if (!g.step({})) {
					return ScoutEnd::Nowhere;
				}
			}
			return g.scripts().contexts.empty() ? ScoutEnd::Stands : ScoutEnd::Nowhere;
		}
		const sim::FieldState &s = g.state();
		moving = moving || (s.motion != sim::Motion::Stand && s.motion != sim::Motion::Turn);
		if (s.zone != zone) {
			return ScoutEnd::Stands;
		}
		if (g.scripts().number == sim::poison::kScript && !g.scripts().contexts.empty()) {
			// A member at its last HP from poison stops the step wherever it is: no end of the way.
			for (int told = 0; told < kScoutTold && !(g.scripts().contexts.empty() && !g.box().shown); ++told) {
				if (!g.step({}, told % 2 == 0, false)) {
					return ScoutEnd::Nowhere;
				}
			}
			return g.scripts().contexts.empty() && g.state().zone == zone ? ScoutEnd::Stands : ScoutEnd::Nowhere;
		}
		if (!g.scripts().contexts.empty()) {
			return ScoutEnd::Script;
		}
		if (s.motion == sim::Motion::Bump) {
			return ScoutEnd::Stands;  // it ends where it began
		}
		plain_ = plain_ && std::ranges::contains(kPlain, s.motion);
		if (!held && s.motion == sim::Motion::Stand && !s.doorExit && !s.passage && !s.liftRide && s.scripted.empty()) {
			return ScoutEnd::Stands;
		}
	}
	return ScoutEnd::Nowhere;
}

// A zone of two parts looks like one: without the count the walk goes out and in by the same door for ever.
bool StoryWalk::leftOften(std::uint16_t zone, const Place &at, Facing way) const {
	const bool alongX = way == Facing::Up || way == Facing::Down;
	return std::ranges::count_if(left_, [&](const Left &l) {
			   const std::int32_t along = alongX ? l.by.x - at.x : l.by.z - at.z, across = alongX ? l.by.z - at.z : l.by.x - at.x;
			   return l.zone == zone && l.way == way && across == 0 && std::abs(along) <= kOneEdge;
		   }) >= kMostLeaves;
}

rom::Result<StoryWalk::Found> StoryWalk::search(const Aim &aim) {
	struct From {
		Place before;
		Facing way;
		int steps = 0;
	};
	// Places to try next, the nearest to the aim by steps so far and tiles to go first, the earliest found of those alike.
	struct Next {
		int whole = 0, left = 0;
		std::size_t found = 0;
		Place at;
		bool operator>(const Next &o) const { return std::tie(whole, left, found) > std::tie(o.whole, o.left, o.found); }
	};
	const std::uint16_t zone = game_->state().zone;
	const Place start = placeOf(*game_);
	plain_ = true;
	std::map<Place, std::optional<From>> from{{start, std::nullopt}};
	std::map<Place, std::vector<std::uint8_t>> states{{start, game_->save()}};
	// The tiles the aim is taken from, where they are known; with none, all places are alike and the search goes outward.
	std::vector<std::array<std::int32_t, 2>> toward;
	if (aim.tile) {
		toward.push_back(*aim.tile);
	} else if (const auto known = aim.zone ? edges_.find({zone, *aim.zone}) : edges_.end(); known != edges_.end()) {
		toward.assign(known->second.begin(), known->second.end());
	}
	const auto tilesLeft = [&](const Place &at) {
		int least = toward.empty() ? 0 : std::numeric_limits<int>::max();
		for (const auto &[x, z] : toward) {
			least = std::min(least, std::abs(x - at.x) + std::abs(z - at.z));
		}
		return least;
	};
	std::priority_queue<Next, std::vector<Next>, std::greater<>> open;
	open.push({0, 0, 0, start});
	const auto movesTo = [&](Place at) {
		std::vector<Move> moves;
		for (auto f = from.at(at); f; f = from.at(f->before)) {
			moves.push_back({f->way, at});
			at = f->before;
		}
		std::ranges::reverse(moves);
		return moves;
	};
	Found found;
	if (aim.tile && start.x == (*aim.tile)[0] && start.z == (*aim.tile)[1]) {
		found.goal = Way{};
		return found;
	}
	while (!open.empty() && from.size() < options_.places) {
		const Place at = open.top().at;
		open.pop();
		const int steps = from.at(at) ? from.at(at)->steps + 1 : 1;
		const std::vector<std::uint8_t> state = std::move(states.at(at));
		states.erase(at);
		for (const Facing way : kWays) {
			// Where steps only walk, one toward a place found before leads there. Not so the first place: no step led onto it
			// yet, and it may be a warp's tile or a trigger's.
			const sim::FieldInput ahead = pad(way);
			const Place next{at.x + ahead.dx, at.z + ahead.dz, at.y, at.onBridge};
			if (plain_ && next != start && from.contains(next)) {
				continue;
			}
			if (auto loaded = scout_->load(state); !loaded) {
				return std::unexpected(rom::Error{"the scout: " + loaded.error().message});
			}
			// Its own draws, never the real game's to come: a way is not picked for the battles it would miss.
			scout_->pin({.field = kScoutSeed, .steps = std::uint8_t{0}});
			const ScoutEnd end = scoutStep(way);
			if (end == ScoutEnd::Nowhere) {
				continue;
			}
			const std::uint16_t now = scout_->state().zone;
			const Place to = placeOf(*scout_);
			if (now != zone) {
				edges_[{zone, now}].insert({at.x, at.z});
				ways_[zone].insert(now);
				if (aim.zone == now && !leftOften(zone, at, way)) {
					found.goal = Way{movesTo(at), way, 0};
					return found;
				}
				continue;
			}
			const bool aimed = aim.tile && to.x == (*aim.tile)[0] && to.z == (*aim.tile)[1];
			if (end == ScoutEnd::Script) {
				Way there{movesTo(at), way, scout_->scripts().number};
				if (aimed) {
					found.goal = std::move(there);
					return found;
				}
				found.scripts.push_back(std::move(there));
				continue;
			}
			if (from.contains(to)) {
				continue;
			}
			from.emplace(to, From{at, way, steps});
			if (aimed) {
				found.goal = Way{movesTo(to), std::nullopt, 0};
				return found;
			}
			states.emplace(to, scout_->save());
			const int left = tilesLeft(to);
			open.push({steps + left, left, from.size(), to});
		}
	}
	for (const sim::Person &person : game_->state().people) {
		const auto cleared = std::ranges::find(kCleared, person.look, &Cleared::look);
		if (cleared == kCleared.end() || !std::ranges::any_of(game_->wild().party, [&](const sim::battle::Battler &member) {
				return std::ranges::contains(member.moves, cleared->move);
			})) {
			continue;
		}
		for (const Facing way : kWays) {
			const sim::FieldInput to = pad(way);
			const auto beside = std::ranges::find_if(from, [&](const auto &f) {
				return f.first.x + to.dx == person.x && f.first.z + to.dz == person.z;
			});
			if (beside != from.end()) {
				found.barriers.push_back({person.id, Way{movesTo(beside->first), way, 0}});
				break;
			}
		}
	}
	return found;
}

StoryWalk::Ended StoryWalk::follow(const Way &way) {
	const std::uint16_t zone = game_->state().zone;
	followed_ = false;
	for (const Move &move : way.moves) {
		if (auto held = hold(move.way); !held) {
			return std::unexpected(held.error());
		}
		// On the bike straight on, as a rider does: with the pad let go, Cycling Road pulls it down off the way
		// (field-movement.md, The bicycle).
		if (game_->state().ride == sim::Ride::Bike && !busy() && game_->state().zone == zone &&
			game_->state().x == move.to.x && game_->state().z == move.to.z) {
			continue;
		}
		const bool stopped = busy();
		const auto end = settle();
		if (!end || *end != WalkEnd::Done) {
			return end;
		}
		const Place at = placeOf(*game_);
		if (stopped || game_->state().zone != zone || at.x != move.to.x || at.z != move.to.z) {
			return WalkEnd::Done;
		}
	}
	followed_ = true;
	return way.last ? step(*way.last) : WalkEnd::Done;
}

StoryWalk::Ended StoryWalk::tryAnother(const Found &found, const std::string &why) {
	const std::uint16_t zone = game_->state().zone;
	for (const auto &[person, way] : found.barriers) {
		if (int &tries = hit_[{zone, person}]; tries < kClearTries) {
			if (const auto went = follow(way); !went || *went != WalkEnd::Done || !followed_) {
				return went;  // a wild battle on the way is no try: the next search comes back to it
			}
			++tries;
			const auto started = tap();
			return started ? settle() : std::unexpected(started.error());
		}
	}
	const Place at = placeOf(*game_);
	// Of those left, the one entered least from its tile, then the nearest: the nearest alone may undo the one before
	// it, as the way out of a forest sends away the companion who joined at its entrance.
	const auto tileOf = [&](const Way &way) {
		const Place from = way.moves.empty() ? at : way.moves.back().to;
		return std::tuple{zone, from.x, from.z, way.last};
	};
	const Way *next = nullptr;
	for (const Way &way : found.scripts) {
		const int most = way.script < kFirstCommonScript ? kZoneScriptTries : kCommonScriptTries;
		if (tried_[{zone, way.script}] < most && (next == nullptr || entered_[tileOf(way)] < entered_[tileOf(*next)])) {
			next = &way;
		}
	}
	if (next != nullptr) {
		++tried_[{zone, next->script}];
		++entered_[tileOf(*next)];
		say(std::format("  into script {} of zone {} from {},{}", next->script, zone, at.x, at.z));
		return follow(*next);
	}
	return std::unexpected(rom::Error{std::format("{} from zone {} at {},{}", why, zone, at.x, at.z)});
}

std::uint16_t StoryWalk::nextZone(std::uint16_t to, const std::set<std::uint16_t> &closed) const {
	const std::uint16_t here = game_->state().zone;
	std::map<std::uint16_t, std::uint16_t> before{{here, here}};
	std::deque<std::uint16_t> open{here};
	while (!open.empty() && !before.contains(to)) {
		const std::uint16_t at = open.front();
		open.pop_front();
		if (const auto next = ways_.find(at); next != ways_.end()) {
			for (const std::uint16_t zone : next->second) {
				if ((at != here || !closed.contains(zone)) && before.emplace(zone, at).second) {
					open.push_back(zone);
				}
			}
		}
	}
	if (!before.contains(to)) {
		return to;  // no way known: a search of this zone may show one
	}
	std::uint16_t hop = to;
	while (before.at(hop) != here) {
		hop = before.at(hop);
	}
	return hop;
}

void StoryWalk::setWay(std::uint16_t from, std::uint16_t to, std::optional<WalkSpot> exit) {
	ways_[from].insert(to);
	if (exit) {
		exits_[{from, to}] = *exit;
	}
}

void StoryWalk::setPush(const WalkSpot &spot, std::uint16_t to) {
	ways_[spot.zone].insert(to);
	if (auto &spots = pushes_[{spot.zone, to}]; !std::ranges::contains(spots, spot)) {
		spots.push_back(spot);
	}
}

StoryWalk::Ended StoryWalk::pushOn(std::uint16_t to) {
	const std::vector<WalkSpot> spots = pushes_.at({game_->state().zone, to});
	for (const WalkSpot &spot : spots) {
		const auto there = toTile(spot.x, spot.z);
		if (!there) {
			break;  // from past the boulders: the search goes on from here, and tells what it cannot reach
		}
		if (*there != WalkEnd::Done) {
			return there;
		}
		auto went = step(spot.facing);
		const sim::FieldState &s = game_->state();
		const sim::FieldInput ahead = pad(spot.facing);
		if (went && *went == WalkEnd::Done && s.x == spot.x && s.z == spot.z &&
			!script::flag(game_->scripts(), sim::strengthFlag).value_or(false) &&
			std::ranges::any_of(s.people, [&](const sim::Person &p) {
				return p.look == kBoulder && p.x == s.x + ahead.dx && p.z == s.z + ahead.dz;
			})) {
			went = press();  // the boulder asks whether to use Strength
			went = went && *went == WalkEnd::Done ? step(spot.facing) : went;
		}
		if (!went || *went != WalkEnd::Done) {
			return went;
		}
	}
	return WalkEnd::Done;
}

StoryWalk::Ended StoryWalk::toZone(std::uint16_t zone) {
	tried_.clear();
	hit_.clear();
	entered_.clear();
	left_.clear();
	std::optional<std::uint16_t> pushed;  // the zone whose boulders are out of the way
	for (int k = 0; k < options_.searches; ++k) {
		if (game_->state().zone == zone) {
			return WalkEnd::Done;
		}
		// A search that fails has seen all it can reach here: another way, perhaps learnt from it, may lead round.
		std::set<std::uint16_t> closed;
		std::uint16_t hop = nextZone(zone, closed);
		if (gates_.contains(hop) && game_->state().ride == sim::Ride::Walk) {
			if (const auto on = ride(); !on || *on != WalkEnd::Done) {
				return on;
			}
		}
		if (const std::uint16_t here = game_->state().zone; pushes_.contains({here, hop}) && pushed != here) {
			pushed = here;
			if (const auto on = pushOn(hop); !on || *on != WalkEnd::Done) {
				return on;
			}
			continue;
		}
		if (const auto exit = exits_.find({game_->state().zone, hop}); exit != exits_.end()) {
			const WalkSpot by = exit->second;
			auto left = toTile(by.x, by.z);
			left = left && *left == WalkEnd::Done ? step(by.facing) : left;
			if (!left || *left != WalkEnd::Done) {
				return left;
			}
			continue;
		}
		auto found = search({.zone = hop});
		// A rock or a tree that a move clears, or a trainer who looks across the way, comes before the way round: that
		// may lead back over a ledge.
		const auto barred = [&](const Found &by) {
			const std::uint16_t here = game_->state().zone;
			return std::ranges::any_of(by.barriers, [&](const auto &b) { return hit_[{here, b.first}] < kClearTries; }) ||
				   (std::ranges::contains(by.scripts, sim::kSightScript, &Way::script) &&
					tried_[{here, sim::kSightScript}] < kCommonScriptTries);
		};
		while (found && !found->goal && !barred(*found) && closed.insert(hop).second) {
			hop = nextZone(zone, closed);
			if (!closed.contains(hop)) {
				found = search({.zone = hop});
			}
		}
		if (!found) {
			return std::unexpected(found.error());
		}
		const std::uint16_t was = game_->state().zone;
		const Place by = found->goal && !found->goal->moves.empty() ? found->goal->moves.back().to : placeOf(*game_);
		const auto end = found->goal ? follow(*found->goal) : tryAnother(*found, std::format("no way to zone {}", zone));
		if (found->goal && found->goal->last && game_->state().zone != was) {
			left_.push_back({was, by, *found->goal->last});
		}
		if (!end || *end != WalkEnd::Done) {
			return end;
		}
	}
	const sim::FieldState &at = game_->state();
	return std::unexpected(rom::Error{std::format("zone {} is not reached after {} searches, from zone {} at {},{}", zone,
												  options_.searches, at.zone, at.x, at.z)});
}

StoryWalk::Ended StoryWalk::toTile(std::int32_t x, std::int32_t z) {
	tried_.clear();
	hit_.clear();
	entered_.clear();
	const std::uint16_t zone = game_->state().zone;
	for (int k = 0; k < options_.searches; ++k) {
		if (game_->state().zone != zone) {
			return std::unexpected(rom::Error{std::format("the way to {},{} left zone {}", x, z, zone)});
		}
		if (game_->state().x == x && game_->state().z == z) {
			return WalkEnd::Done;
		}
		auto found = search({.tile = std::array{x, z}});
		if (!found) {
			return std::unexpected(found.error());
		}
		const bool script = found->goal && found->goal->last;  // the tile starts a script, which may move the player on
		const auto end = found->goal ? follow(*found->goal) : tryAnother(*found, std::format("no way to {},{}", x, z));
		// A battle or a scene on the way ends it before the tile: search again.
		if (!end || *end != WalkEnd::Done || (script && followed_)) {
			return end;
		}
	}
	return std::unexpected(rom::Error{std::format("{},{} is not reached after {} searches", x, z, options_.searches)});
}

StoryWalk::Ended StoryWalk::step(Facing way) {
	if (auto held = hold(way); !held) {
		return std::unexpected(held.error());
	}
	return settle();
}

StoryWalk::Ended StoryWalk::go(Facing way, int steps) {
	// What a step may change: the player's place, a boulder's, the word a sunk one marks, or the story's counter as a
	// person is talked to.
	const auto place = [&] {
		const sim::FieldState &s = game_->state();
		std::vector<std::int32_t> out{s.zone, s.x, s.y, s.z, static_cast<std::int32_t>(s.distortion),
									  script::variable(game_->scripts(), sim::kProgressVariable).value_or(0)};
		for (const sim::Person &p : s.people) {
			if (p.look == kBoulder) {
				out.insert(out.end(), {p.x, p.z});
			}
		}
		return out;
	};
	for (int k = 0; k < steps; ++k) {
		const auto from = place();
		for (int hold = 0; hold < kHolds && place() == from; ++hold) {
			// Let go at the first change: held on, the pad would begin the next step.
			for (int held = 0; held < kStepHold && place() == from && game_->scripts().contexts.empty() &&
							   !sim::distortion::busy(game_->state().distortionField); ++held) {
				if (const auto done = frame(pad(way), false, false); !done) {
					return std::unexpected(done.error());
				}
			}
			if (const auto ended = settle(); !ended || *ended != WalkEnd::Done) {
				return ended;
			}
			const sim::FieldState &s = game_->state();
			const sim::FieldInput ahead = pad(way);
			if (std::ranges::none_of(s.people, [&](const sim::Person &p) {
					return !p.hidden && p.x == s.x + ahead.dx && p.z == s.z + ahead.dz;
				})) {
				continue;  // A at an empty tile may start more than the way needs: Surf, on 577's void
			}
			if (const auto started = tap(); !started) {
				return std::unexpected(started.error());
			}
			if (const auto ended = settle(); !ended || *ended != WalkEnd::Done) {
				return ended;
			}
		}
		if (place() == from) {
			return std::unexpected(rom::Error{std::format("nothing changes that way from {},{} of zone {}, step {} of {}", from[1],
														  from[3], from[0], k + 1, steps)});
		}
	}
	return WalkEnd::Done;
}

}  // namespace pt::apps
