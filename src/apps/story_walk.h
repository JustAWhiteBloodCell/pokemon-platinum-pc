#pragma once

#include <array>
#include <compare>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "apps/play.h"
#include "rom/rom.h"
#include "sim/battle/data.h"
#include "sim/field_motion.h"

// Plays the story without a window (docs/design/story-walk.md): it holds a direction and A as a player does, picks
// moves in battles by a fixed rule and answers the screens a script opens. It changes the game only by what a player can
// do. Ways are searched on a second game, the scout, which gets a copy of the state; what the scout does is thrown away.
namespace pt::apps {

struct StoryWalkOptions {
	std::filesystem::path rules = "scripts/field";
	std::uint32_t seed = 1;     // the field generator's state at the new game; nothing writes it after that
	// A game save that keep() left, to go on from as CONTINUE does, in place of a new game. With no .run file beside it the
	// generators begin at `seed` again.
	std::filesystem::path save{};
	std::uint8_t starter = 0;   // the ball picked, 0-2
	std::size_t places = 12000;  // the most places one search looks at
	int searches = 400;  // the most of one order: battles and people on the way make it search again
	std::function<void(const std::string &)> say;  // a line of the walk's log; may be empty
};

// Something play passed over by a simpler way than the game's, and the zone it was in.
struct PassedOver {
	std::uint16_t zone = 0;
	std::string what;
	auto operator<=>(const PassedOver &) const = default;
};

struct WalkTally {
	std::uint64_t steps = 0;  // frames of the field and turns of battles
	std::uint32_t battles = 0, doubles = 0, lost = 0, ran = 0, nursed = 0;
	// Steps onto tiles that meet wild Pokémon, the battles they began, and how many the encounter rule gives on average
	// for those same steps: about as many, or something picks the walk's luck.
	std::uint32_t grassSteps = 0, met = 0;
	double metExpected = 0;
	std::set<std::uint8_t> places;  // entered, by the ids of docs/re/story-order.md
};

// How an order ended. Weak: the party needs the nurse. Lost: a battle was lost and the player woke elsewhere.
enum class WalkEnd : std::uint8_t { Done, Weak, Lost };

struct WalkSpot {
	std::uint16_t zone = 0;
	std::int32_t x = 0, z = 0;
	sim::Facing facing = sim::Facing::Up;
	bool operator==(const WalkSpot &) const = default;
};

class StoryWalk {
	// A key only create() can make, for make_unique.
	struct Made {
		explicit Made() = default;
	};

public:
	explicit StoryWalk(Made) {}
	using Ended = rom::Result<WalkEnd>;

	// A new game, begun as pt_play begins one: battles play on past rules not measured, warps take their time, and
	// evolutions are played.
	[[nodiscard]] static rom::Result<std::unique_ptr<StoryWalk>> create(const rom::Image &image,
																	   const StoryWalkOptions &options);

	const Game &game() const { return *game_; }
	const WalkTally &tally() const { return tally_; }
	const std::set<PassedOver> &passedOver() const { return passedOver_; }

	[[nodiscard]] Ended toZone(std::uint16_t zone);  // by the ways known, or found by a search of the zone
	[[nodiscard]] Ended toTile(std::int32_t x, std::int32_t z);
	[[nodiscard]] Ended step(sim::Facing way);
	// `steps` of them, with A after each that ends before someone: a boulder or a person to talk to. For the Distortion World, whose
	// walls, lifts and boulders the searches do not know: a step there may change the height alone.
	[[nodiscard]] Ended go(sim::Facing way, int steps);
	[[nodiscard]] Ended press();  // A, then whatever it starts, to its end
	[[nodiscard]] Ended talk(std::uint16_t person);
	[[nodiscard]] Ended wait(std::uint32_t frames);
	// The party's leader to `level` in the grass at `grass`.
	[[nodiscard]] Ended train(std::uint8_t level);
	// In that grass until the party has one of `species`: `ball` is thrown at the first met, with no blow before. A species
	// already in the party is enough.
	[[nodiscard]] Ended catchOne(std::uint16_t ball, const std::vector<std::uint16_t> &species);
	// The next mart's clerk sells the walk `item`, until the bag has `count`.
	void setWish(std::uint16_t item, std::uint16_t count) { wish_ = {item, count}; }
	// To the nurse and healed; an error if the party is not whole after it.
	[[nodiscard]] Ended heal();
	// Whether the zone is one of the League's rooms, whose doors shut behind the player.
	[[nodiscard]] static bool inLeague(std::uint16_t zone);
	// The medicine the walk uses from now on: on its leader by mend(), until whole or none is left, and when the
	// leader is weak in a trainer's battle.
	void setMedicine(std::uint16_t item) { medicine_ = item; }
	void setOnward(bool onward) { onward_ = onward; }  // true: no trip to the nurse, however weak the party
	[[nodiscard]] Ended mend();
	[[nodiscard]] Ended revive(std::uint16_t item);  // each member that has fainted, while the bag has the item
	void setNurse(const WalkSpot &nurse) { nurse_ = nurse; }
	void setGrass(const WalkSpot &grass) { grass_ = grass; }
	void forgetGrass() { grass_.reset(); }  // no training from now on
	bool hasNurse() const { return nurse_.has_value(); }
	bool hasGrass() const { return grass_.has_value(); }
	// USE on a TM or HM. Refused, as ride() is, without the item in the bag: the menu would not offer it.
	[[nodiscard]] rom::Result<void> teach(std::uint16_t item, std::uint8_t member, std::uint8_t slot);
	// On the Bicycle by its button, if not on it already.
	[[nodiscard]] Ended ride();
	// The walk gets on the Bicycle before it enters `zone`, whose guard lets no one through on foot.
	void setGate(std::uint16_t zone) { gates_.insert(zone); }
	// A way from one zone to the next, as the town map shows it, before the walk has seen it; with `exit`, by that tile
	// and the step past it, whatever zone that enters: a house that joins two parts of one road leads on to `to`.
	void setWay(std::uint16_t from, std::uint16_t to, std::optional<WalkSpot> exit = std::nullopt);
	// From zone `spot.zone` to `to`, a boulder to push with Strength from that tile; more are pushed in the order given.
	// A search finds no such way itself: a push moves the boulder and not the player.
	void setPush(const WalkSpot &spot, std::uint16_t to);
	// Whether a lost battle could be made good from here: from where it would wake the player to the grass where the walk
	// trains, to the nurse, and back to this zone or to `next`, where the way goes on. Tried on the game itself, which is
	// then put back, tally, ways and all.
	[[nodiscard]] rom::Result<void> canTrain(std::optional<std::uint16_t> next = std::nullopt);
	// How good the move in a slot is against this foe, the most the best; 0 for one that does nothing, less for none.
	// `trainers`: the foe is a trainer's.
	double score(const sim::battle::Battler &user, const sim::battle::Battler &foe, std::size_t slot, bool trainers) const;
	[[nodiscard]] bool onlyForGhosts(const sim::battle::Battler &user, std::size_t slot) const;
	bool touches(const sim::battle::Battler &user, const sim::battle::Battler &foe) const;  // with a move, by its type
	// Under a third of the party's HP is left.
	bool weak() const;

	// The state; the game save (the same name with .sav), whose format stays; and in text (.run) what neither holds: the
	// generators, the tally and the ways known. For a later run to go on from. Where the game cannot be saved, the log says
	// why. goOn() needs the walk made from the same save, if any.
	[[nodiscard]] rom::Result<void> keep(const std::filesystem::path &file) const;
	[[nodiscard]] rom::Result<void> goOn(const std::filesystem::path &file);

private:
	// The .run file beside `file`; `generators` takes its generators too. No such file changes nothing.
	[[nodiscard]] rom::Result<void> readRun(const std::filesystem::path &file, bool generators);
	struct Place {
		std::int32_t x = 0, z = 0, y = 0;
		bool onBridge = false;
		auto operator<=>(const Place &) const = default;
	};
	struct Move {
		sim::Facing way = sim::Facing::Up;
		Place to{};
	};
	// A search's end: the moves to the goal, or to the tile before a zone's edge, warp or script.
	struct Way {
		std::vector<Move> moves;
		std::optional<sim::Facing> last{};  // the step past the moves, over the edge or into the script
		std::uint16_t script = 0;           // what that step starts, when it is a script's
	};
	struct Found {
		std::optional<Way> goal;
		std::vector<Way> scripts;  // where a step starts a script, the nearest first
		// Rocks and trees that a member's move clears away, by person, and how to face each.
		std::vector<std::pair<std::uint16_t, Way>> barriers;
	};
	struct Aim {
		std::optional<std::uint16_t> zone{};
		std::optional<std::array<std::int32_t, 2>> tile{};
	};
	enum class ScoutEnd : std::uint8_t { Stands, Script, Nowhere };

	static Place placeOf(const Game &game);
	bool busy() const;
	// Walks in the grass at `grass_`, healed when weak, until `done` holds; `what` names it in an error.
	template <class Done>
	[[nodiscard]] Ended inGrass(const Done &done, const std::string &what);
	[[nodiscard]] rom::Result<void> shop();  // buys the wish, if any, and closes the mart
	[[nodiscard]] rom::Result<void> holds(std::uint16_t item) const;  // an error if the bag has none
	void say(const std::string &line) const;
	void note(const std::string &what);
	[[nodiscard]] rom::Result<void> frame(const sim::FieldInput &input, bool confirm, bool held);
	[[nodiscard]] rom::Result<bool> answerScreen();  // true: it had the frame
	[[nodiscard]] rom::Result<void> fight();
	std::string toldTurn(const sim::wild::Choice &choice) const;
	[[nodiscard]] rom::Result<void> fightDouble();
	[[nodiscard]] rom::Result<void> evolve();
	void battleEnded();
	void countGrass(std::uint8_t stepsBefore);
	std::optional<std::uint8_t> slotFor(const sim::battle::Battler &member, std::uint16_t move) const;
	double worth(const sim::battle::Battler &user, std::uint16_t move) const;
	[[nodiscard]] Ended settle();
	[[nodiscard]] rom::Result<bool> tap();  // A for a frame; whether it started anything
	[[nodiscard]] rom::Result<void> hold(sim::Facing way);
	ScoutEnd scoutStep(sim::Facing way);
	bool leftOften(std::uint16_t zone, const Place &at, sim::Facing way) const;
	[[nodiscard]] rom::Result<Found> search(const Aim &aim);
	// Along a way; Done also where something moved the player off it, for the caller to search again.
	[[nodiscard]] Ended follow(const Way &way);
	// With no way: clears a rock or tree beside the tiles reached if a member can, else goes into the nearest script
	// not yet tried too often; none left is an error with `why`.
	[[nodiscard]] Ended tryAnother(const Found &found, const std::string &why);
	// setPush()'s boulders on the way from this zone to `to`, as far as their tiles are reached.
	[[nodiscard]] Ended pushOn(std::uint16_t to);
	// The next zone on the shortest known way to `to`, not through `closed` from here; `to` itself with none known.
	std::uint16_t nextZone(std::uint16_t to, const std::set<std::uint16_t> &closed) const;

	StoryWalkOptions options_;
	std::unique_ptr<Game> game_, scout_;
	WalkTally tally_;
	std::set<PassedOver> passedOver_;
	std::map<std::uint16_t, std::set<std::uint16_t>> ways_;  // by zone, the zones it leads to, as seen or crossed
	// By the zones from and to, the tiles a search saw a step lead over from: where a later one looks first.
	std::map<std::pair<std::uint16_t, std::uint16_t>, std::set<std::array<std::int32_t, 2>>> edges_;
	bool plain_ = true;  // search()'s: no step of it did more than walk a tile
	std::map<std::pair<std::uint16_t, std::uint16_t>, int> tried_;  // by zone and script, in this order
	std::map<std::pair<std::uint16_t, std::uint16_t>, int> hit_;    // by zone and barrier, the same
	bool followed_ = false;  // the last way was walked to its end
	// By zone, the tile a script was entered from, and the way: how often, in this order.
	std::map<std::tuple<std::uint16_t, std::int32_t, std::int32_t, std::optional<sim::Facing>>, int> entered_;
	struct Left {
		std::uint16_t zone = 0;
		Place by{};  // the tile before the door or the edge
		sim::Facing way = sim::Facing::Up;
	};
	std::vector<Left> left_;  // toZone()'s: where it has left a zone
	std::optional<WalkSpot> nurse_, grass_;
	std::set<std::uint16_t> gates_;
	std::map<std::pair<std::uint16_t, std::uint16_t>, WalkSpot> exits_;  // setWay()'s, by the zones from and to
	std::map<std::pair<std::uint16_t, std::uint16_t>, std::vector<WalkSpot>> pushes_;  // setPush()'s, the same
	std::optional<std::array<std::uint16_t, 2>> wish_;  // an item and how many the bag is to have
	bool onward_ = false;
	std::uint16_t medicine_ = 0;            // none until setMedicine
	std::uint16_t ball_ = 0;                // thrown at a wild one of prey_
	std::vector<std::uint16_t> prey_;
	std::string lastScriptError_;
	std::optional<script::Message> lastShown_;
	std::map<std::array<std::uint32_t, 4>, double> chances_;  // countGrass's, by what the rule reads
	bool lost_ = false;     // a battle was lost and settle() has not told it yet
	bool healing_ = false;  // on the way to the nurse, being weak ends nothing
};

}  // namespace pt::apps
