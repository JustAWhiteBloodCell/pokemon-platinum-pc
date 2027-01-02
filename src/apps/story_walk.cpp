#include "apps/story_walk.h"

#include <algorithm>
#include <array>
#include <format>
#include <fstream>
#include <iterator>
#include <sstream>

#include "fs/tree.h"
#include "sim/battle/party.h"
#include "sim/encounter.h"
#include "sim/new_game.h"
#include "sim/wild.h"

namespace pt::apps {
namespace {

using rom::Error;
using rom::Result;
using sim::Facing;

constexpr std::uint16_t kCapitalA = 0x12B;    // the player's name (text.md, Characters)
constexpr int kTap = 8;                       // A goes down once in these frames, and is held for the text
constexpr int kUp = 2;                        // but up for the last of them: some scenes read the keys every second frame
constexpr int kSettleFrames = 60000;          // a scene's most
constexpr int kStill = 4;                     // frames with nothing going on that end a scene
constexpr int kTalkTries = 40;                // the person may walk off
constexpr int kTrainSteps = 30000, kDrySteps = 400;  // steps in the grass in all, and without one battle
constexpr int kTrainingTries = 5;  // of the way to the grass, which a lost battle or a scene can break off
constexpr std::uint32_t kWeakPart = 3;        // weak() with less than 1 of this many parts of the HP
constexpr std::uint32_t kChanceSeed = 1;
constexpr int kChanceDraws = 100000;
constexpr std::uint16_t kBicycle = 450;       // the item
constexpr std::uint16_t kSendoffSpring = 267;  // the zone
// The League's zones behind its hall: the lift to the Elite Four's first room, and the Hall of Fame.
constexpr std::uint16_t kFirstLeagueRoom = 176, kHallOfFame = 187;
constexpr std::string_view kRunFile = ".run";  // beside a kept state

struct Beside {
	std::int32_t dx, dz;  // from the person to the player
	Facing way;           // the player's, to face them
};
constexpr std::array<Beside, 4> kBeside{
	{{0, 1, Facing::Up}, {0, -1, Facing::Down}, {1, 0, Facing::Left}, {-1, 0, Facing::Right}}};

Result<std::vector<std::uint8_t>> bytesOf(const std::filesystem::path &file) {
	std::ifstream in(file, std::ios::binary);
	std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	return bytes.empty() ? std::unexpected(Error{"cannot read " + file.string()}) : Result<std::vector<std::uint8_t>>(bytes);
}

}  // namespace

Result<std::unique_ptr<StoryWalk>> StoryWalk::create(const rom::Image &image, const StoryWalkOptions &options) {
	const bool goesOn = !options.save.empty();
	Result<std::vector<std::uint8_t>> file;
	if (goesOn) {
		file = bytesOf(options.save);
	} else {
		const fs::Tree tree(image);
		auto tables = sim::new_game::readRomTables(tree);
		file = tables ? sim::new_game::newGameFile(*tables, {}, {.name = {kCapitalA}}) : std::unexpected(tables.error());
	}
	auto save = file ? formats::readSave(*file) : std::unexpected(file.error());
	if (!save) {
		return std::unexpected(Error{(goesOn ? options.save.string() : "the new game's file") + ": " + save.error().message});
	}
	PlayOptions play;
	play.rules = options.rules;
	if (auto started = startFromSave(*save, play); !started) {
		return std::unexpected(started.error());
	}
	play.saveFile = *file;
	play.newGame = !goesOn;
	play.passages = true;
	play.evolutionScene = true;
	play.playOn = true;
	play.fieldSeed = options.seed;
	if (goesOn) {
		// The clock goes on from the save's last reading: year, month, day, weekday, hour, minute, second.
		const auto &r = save->clock.reading;
		play.date = {r[0], r[1], r[2]};
		play.hour = r[4];
		play.minute = r[5];
		play.second = r[6];
	}
	auto walk = std::make_unique<StoryWalk>(Made{});
	walk->options_ = options;
	auto scout = Game::create(image, play);
	if (!scout) {
		return std::unexpected(scout.error());
	}
	walk->scout_ = std::move(*scout);
	play.passedOver = [at = walk.get()](const std::string &what) { at->note(what); };
	auto game = Game::create(image, play);
	if (!game) {
		return std::unexpected(game.error());
	}
	walk->game_ = std::move(*game);
	if (auto started = walk->game_->fieldStarted(); !started) {
		return std::unexpected(started.error());
	}
	if (goesOn) {
		if (auto read = walk->readRun(options.save, true); !read) {
			return std::unexpected(read.error());
		}
	}
	return walk;
}

void StoryWalk::say(const std::string &line) const {
	if (options_.say) {
		options_.say(line);
	}
}

void StoryWalk::note(const std::string &what) {
	const PassedOver passed{game_ ? game_->state().zone : std::uint16_t{0}, what};
	if (passedOver_.insert(passed).second) {
		say(std::format("  passed over in zone {}: {}", passed.zone, passed.what));
	}
}

bool StoryWalk::busy() const {
	const Game &g = *game_;
	const sim::FieldState &s = g.state();
	return !g.scripts().contexts.empty() || g.scripts().screen || g.box().shown || g.battle() || g.doubles() || g.wild().evolving ||
		   g.moveWaiting() || s.motion != sim::Motion::Stand || s.doorExit || s.passage || s.bagSlide || s.liftRide ||
		   !s.scripted.empty() || s.push || s.fall || sim::distortion::busy(s.distortionField);
}

bool StoryWalk::weak() const {
	std::uint32_t hp = 0, most = 0;
	for (const auto &member : game_->wild().party) {
		if (!member.egg) {
			hp += member.hp;
			most += member.maxHp;
		}
	}
	return hp * kWeakPart < most;
}

void StoryWalk::battleEnded() {
	const auto last = game_->wild().last;
	lost_ = lost_ || last == sim::wild::Outcome::Lost;
	tally_.lost += last == sim::wild::Outcome::Lost ? 1u : 0u;
	tally_.ran += last == sim::wild::Outcome::Ran ? 1u : 0u;
}

// The chance is the engine's own gate, drawn many times from a generator of this function's.
void StoryWalk::countGrass(std::uint8_t stepsBefore) {
	const auto check = game_->encounterHere();
	if (!check) {
		return;
	}
	++tally_.grassSteps;
	const auto [known, fresh] =
		chances_.try_emplace({stepsBefore, check->rate, check->general, check->water ? 1u : 0u}, 0.0);
	if (fresh) {
		sim::Lcg own{kChanceSeed};
		int passed = 0;
		for (int k = 0; k < kChanceDraws; ++k) {
			std::uint8_t steps = stepsBefore;
			passed += (check->water ? sim::waterGate : sim::grassGate)(own, steps, check->rate, check->general) ? 1 : 0;
		}
		known->second = static_cast<double>(passed) / kChanceDraws;
	}
	tally_.metExpected += known->second;
}

// Each screen a script or a battle holds the field for, and what the walk answers.
Result<bool> StoryWalk::answerScreen() {
	Game &g = *game_;
	const auto answered = [](Result<void> done) -> Result<bool> {
		return done ? Result<bool>(true) : std::unexpected(done.error());
	};
	if (const auto move = g.moveWaiting()) {
		const auto &wild = g.wild();
		return answered(g.learnMove(slotFor(wild.party.at(wild.learning.front().member), *move)));
	}
	if (g.wild().switchOffered) {
		return answered(g.answer(std::nullopt));
	}
	if (g.battle() || g.doubles()) {
		auto fought = g.doubles() ? fightDouble() : fight();
		if (fought && !g.battle() && !g.doubles()) {
			battleEnded();
		}
		return answered(std::move(fought));
	}
	if (g.wild().evolving) {
		return answered(evolve());
	}
	const script::ScriptState &s = g.scripts();
	if (s.starterScreen) {
		return answered(g.chooseStarter(options_.starter));
	}
	if (s.partyScreen) {
		return answered(g.choosePartyMember(std::uint8_t{0}));
	}
	if (s.naming && !s.naming->closed) {
		return answered(g.nameMember({}));
	}
	if (s.shop) {
		return answered(shop());
	}
	if (s.goodsShop) {
		note("a shop closed, nothing bought");
		g.closeGoodsShop();
		return true;
	}
	if (s.saveAsked) {
		auto bytes = g.saveBytes();
		if (!bytes) {
			note("the game was not saved: " + bytes.error().message);
		}
		g.saveFinished(bytes ? std::optional(std::move(*bytes)) : std::nullopt);
		return true;
	}
	if (s.screen == script::Screen::TownMapView) {
		return answered(g.closeTownMapView());
	}
	if (s.screen == script::Screen::Hatch) {
		return answered(g.closeHatch({}));  // no nickname
	}
	return false;
}

Result<void> StoryWalk::frame(const sim::FieldInput &input, bool confirm, bool held) {
	++tally_.steps;
	game_->countFrame();
	auto answered = answerScreen();
	if (!answered) {
		return std::unexpected(answered.error());
	}
	if (*answered) {
		return {};
	}
	const sim::FieldState &at = game_->state();
	const std::array before{std::int32_t{at.zone}, at.x, at.z};
	const std::uint8_t stepsBefore = game_->wild().steps;
	if (auto done = game_->step(input, confirm, held); !done) {
		note("step: " + done.error().message);
		if (auto past = game_->stepPast(input); !past) {
			return past;
		}
	}
	if (at.zone != before[0]) {
		say(std::format("  zone {} at {},{}", at.zone, at.x, at.z));
	}
	if (game_->box().shown != lastShown_) {
		lastShown_ = game_->box().shown;
		if (lastShown_) {
			say(std::format("    message {}:{} of script {}, zone {} at {},{}", lastShown_->bank, lastShown_->index, game_->scripts().number,
							at.zone, at.x, at.z));
		}
	}
	if (game_->scriptError() != lastScriptError_) {
		lastScriptError_ = game_->scriptError();
		note(std::format("script {} dropped: {}", game_->scripts().number, lastScriptError_));
	}
	if (const std::uint8_t place = game_->placeHere(); place != 0) {
		tally_.places.insert(place);
	}
	if (at.zone != before[0] && !lost_) {
		// Most ways lead back; one that does not is found closed when it is needed.
		const auto from = static_cast<std::uint16_t>(before[0]);
		ways_[from].insert(at.zone);
		ways_[at.zone].insert(from);
	}
	if (at.zone == before[0] && (at.x != before[1] || at.z != before[2])) {
		countGrass(stepsBefore);
	}
	if (game_->battle() || game_->doubles()) {
		++tally_.battles;
		tally_.doubles += game_->doubles() ? 1u : 0u;
		tally_.met += game_->wild().trainer == 0 && game_->wild().metIn ? 1u : 0u;
		const auto &wild = game_->wild();
		if (wild.trainer != 0) {
			say(std::format("  battle with trainer {} in zone {}", wild.trainer, game_->state().zone));
		}
		if (game_->doubles()) {
			say(std::format("  a double battle: second trainer {}, partner {}", wild.secondTrainer, wild.partner));
		}
	}
	return {};
}

bool StoryWalk::inLeague(std::uint16_t zone) { return zone >= kFirstLeagueRoom && zone <= kHallOfFame; }

StoryWalk::Ended StoryWalk::settle() {
	int still = 0;
	for (int k = 0; k < kSettleFrames; ++k) {
		// The Hall of Fame's entry, the credits and the title never go back to the script: the story is over.
		if (game_->scripts().screen == script::Screen::GameClear) {
			say("  the game is cleared");
			return WalkEnd::Done;
		}
		if (!busy() && ++still >= kStill) {
			if (std::exchange(lost_, false)) {
				say(std::format("  lost; awake in zone {}", game_->state().zone));
				return WalkEnd::Lost;
			}
			// No way leads to a nurse from the Distortion World but the story's own, nor from Sendoff Spring behind it
			// but over its lake. In the League the doors shut behind the player.
			const std::uint16_t zone = game_->state().zone;
			const bool inside = zone >= sim::distortion::kFirstZone && zone <= sim::distortion::kLastZone;
			const bool cutOff = inside || inLeague(zone) || zone == kSendoffSpring;
			return weak() && !healing_ && !onward_ && nurse_ && !cutOff ? WalkEnd::Weak : WalkEnd::Done;
		}
		const bool running = busy();
		still = running ? 0 : still;
		if (auto done = frame({}, running && k % kTap == 0, running && k % kTap < kTap - kUp); !done) {
			return std::unexpected(done.error());
		}
	}
	const script::ScriptState &s = game_->scripts();
	std::string battle;
	if (game_->battle()) {
		battle = std::format(", a battle in turn {}", game_->battle()->turns);
		for (const auto &b : game_->battle()->battlers) {
			battle += std::format(", species {} level {} HP {}/{} moves", b.species, b.level, b.hp, b.maxHp);
			for (std::size_t slot = 0; slot < b.moves.size(); ++slot) {
				battle += std::format(" {}:{}", b.moves[slot], b.pp[slot]);
			}
		}
	}
	return std::unexpected(Error{std::format("script {} still runs after {} frames, screen {}{}", s.number, kSettleFrames,
											 s.screen ? static_cast<int>(*s.screen) : -1, battle)});
}

Result<bool> StoryWalk::tap() {
	bool started = false;
	for (const bool down : {true, false}) {
		if (auto done = frame({}, down, down); !done) {
			return std::unexpected(done.error());
		}
		started = started || busy();
	}
	return started;
}

StoryWalk::Ended StoryWalk::press() {
	const auto started = tap();
	if (!started) {
		return std::unexpected(started.error());
	}
	if (!*started) {
		const sim::FieldState &s = game_->state();
		for (const sim::Person &p : s.people) {
			say(std::format("    person {} of look {} at {},{}", p.id, p.look, p.x, p.z));
		}
		return std::unexpected(Error{std::format("A starts nothing in zone {} at {},{} facing {}", s.zone, s.x, s.z,
												 static_cast<int>(s.facing))});
	}
	return settle();
}

StoryWalk::Ended StoryWalk::wait(std::uint32_t frames) {
	for (std::uint32_t k = 0; k < frames; ++k) {
		if (auto done = frame({}, false, false); !done) {
			return std::unexpected(done.error());
		}
	}
	return settle();
}

StoryWalk::Ended StoryWalk::talk(std::uint16_t person) {
	std::string why = std::format("person {} is not in zone {}", person, game_->state().zone);
	for (int k = 0; k < kTalkTries; ++k) {
		const auto &people = game_->state().people;
		const auto who = std::ranges::find(people, person, &sim::Person::id);
		if (who == people.end()) {
			break;
		}
		const std::int32_t px = who->x, pz = who->z;
		for (const Beside &side : kBeside) {
			const auto went = toTile(px + side.dx, pz + side.dz);
			if (!went) {
				why = went.error().message;
				continue;
			}
			if (*went != WalkEnd::Done) {
				return went;
			}
			const auto turned = step(side.way);
			if (!turned || *turned != WalkEnd::Done) {
				return turned;
			}
			const auto now = std::ranges::find(game_->state().people, person, &sim::Person::id);
			if (now != game_->state().people.end() && now->x == px && now->z == pz && game_->state().facing == side.way) {
				const auto started = tap();
				if (!started) {
					return std::unexpected(started.error());
				}
				if (*started) {
					return settle();
				}
			}
			break;  // they moved, or set off as A went down: look again
		}
	}
	return std::unexpected(Error{std::format("no talk with person {}: {}", person, why)});
}

StoryWalk::Ended StoryWalk::heal() {
	if (!nurse_) {
		return std::unexpected(Error{"no nurse is known"});
	}
	const WalkSpot nurse = *nurse_;
	healing_ = true;
	const auto went = [&]() -> Ended {
		if (const auto to = toZone(nurse.zone); !to || *to != WalkEnd::Done) {
			return to;
		}
		if (const auto to = toTile(nurse.x, nurse.z); !to || *to != WalkEnd::Done) {
			return to;
		}
		if (const auto turned = step(nurse.facing); !turned || *turned != WalkEnd::Done) {
			return turned;
		}
		return press();
	}();
	healing_ = false;
	if (!went || *went != WalkEnd::Done) {
		return went;
	}
	++tally_.nursed;
	const bool whole = std::ranges::all_of(game_->wild().party, [](const auto &m) { return m.egg || m.hp == m.maxHp; });
	return whole ? Ended(WalkEnd::Done) : std::unexpected(Error{"the nurse did not heal the party"});
}

template <class Done>
StoryWalk::Ended StoryWalk::inGrass(const Done &done, const std::string &what) {
	if (done()) {
		return WalkEnd::Done;
	}
	if (!grass_) {
		return std::unexpected(Error{"no grass is known to train in"});
	}
	const WalkSpot grass = *grass_;
	int dry = 0;
	for (int k = 0; k < kTrainSteps && !done(); ++k) {
		const std::uint32_t before = tally_.battles;
		const auto went = [&]() -> Ended {
			if (const auto to = toZone(grass.zone); !to || *to != WalkEnd::Done) {
				return to;
			}
			if (game_->state().x != grass.x || game_->state().z != grass.z) {
				return toTile(grass.x, grass.z);
			}
			return step(grass.facing);
		}();
		if (!went) {
			return went;
		}
		if (*went != WalkEnd::Done) {
			if (const auto healed = heal(); !healed) {
				return healed;
			}
		}
		dry = tally_.battles == before ? dry + 1 : 0;
		if (dry > kDrySteps) {
			return std::unexpected(Error{std::format("no battle in {} steps at {},{} of zone {}", kDrySteps, grass.x,
													 grass.z, grass.zone)});
		}
	}
	return done() ? Ended(WalkEnd::Done) : std::unexpected(Error{std::format("{} in {} steps", what, kTrainSteps)});
}

StoryWalk::Ended StoryWalk::train(std::uint8_t level) {
	level = std::min(level, sim::battle::kTopLevel);
	return inGrass([&] { return !game_->wild().party.empty() && game_->wild().party.front().level >= level; },
				   std::format("level {} is not reached", level));
}

StoryWalk::Ended StoryWalk::catchOne(std::uint16_t ball, const std::vector<std::uint16_t> &species) {
	ball_ = ball;
	prey_ = species;
	const auto caught = inGrass(
		[&] {
			return std::ranges::any_of(game_->wild().party, [&](const sim::battle::Battler &member) {
				return !member.egg && std::ranges::contains(species, member.species);
			});
		},
		"none is caught");
	prey_.clear();
	return caught;
}

Result<void> StoryWalk::shop() {
	Result<void> done;
	if (const auto wish = std::exchange(wish_, std::nullopt); !wish) {
		note("a shop closed, nothing bought");
	} else if (const auto held = sim::bag::count(game_->wild().bag, game_->itemPockets(), (*wish)[0]); !held) {
		done = std::unexpected(held.error());
	} else if (*held < (*wish)[1]) {
		// As many as the money is enough for.
		const std::uint32_t price = std::max<std::uint32_t>(game_->prices()[(*wish)[0]], 1);
		const auto most = std::min<std::uint32_t>((*wish)[1] - *held, game_->wild().money / price);
		if (const auto sold = most != 0 ? game_->buy((*wish)[0], static_cast<std::uint16_t>(most)) : Result<bool>(false); !sold) {
			done = std::unexpected(sold.error());
		}
	}
	game_->closeShop();
	return done;
}

Result<void> StoryWalk::canTrain(std::optional<std::uint16_t> next) {
	if (!nurse_ || !grass_) {
		return {};  // too early in the story to train
	}
	const std::vector<std::uint8_t> before = game_->save();
	const std::uint16_t from = game_->state().zone;
	const WalkTally tally = tally_;
	const std::set<PassedOver> passed = passedOver_;
	const auto ways = ways_;  // what the check learns the walk must not know
	Result<void> out;
	for (int k = 0; k < kTrainingTries; ++k) {
		const auto went = [&]() -> Ended {
			if (auto woke = game_->wakeAsAfterLoss(); !woke) {
				return std::unexpected(woke.error());
			}
			if (const auto to = settle(); !to || *to != WalkEnd::Done) {
				return to;
			}
			if (const auto to = toZone(grass_->zone); !to || *to != WalkEnd::Done) {
				return to;
			}
			if (const auto to = toTile(grass_->x, grass_->z); !to || *to != WalkEnd::Done) {
				return to;
			}
			if (const auto to = heal(); !to || *to != WalkEnd::Done) {
				return to;
			}
			const auto back = toZone(from);
			if (!back && next && *next != from) {
				say("  the check: " + back.error().message);
				return toZone(*next);
			}
			return back;
		}();
		out = went ? Result<void>{} : std::unexpected(went.error());
		if (!went || *went == WalkEnd::Done) {
			break;
		}
		out = std::unexpected(Error{"the way to the grass was broken off each time"});
	}
	tally_ = tally;
	passedOver_ = passed;
	ways_ = ways;
	if (auto back = game_->load(before); !back) {
		return back;
	}
	return out;
}

Result<void> StoryWalk::holds(std::uint16_t item) const {
	const auto held = sim::bag::count(game_->wild().bag, game_->itemPockets(), item);
	if (!held) {
		return std::unexpected(held.error());
	}
	return *held != 0 ? Result<void>{} : std::unexpected(Error{std::format("the bag has no item {}", item)});
}

Result<void> StoryWalk::teach(std::uint16_t item, std::uint8_t member, std::uint8_t slot) {
	if (auto held = holds(item); !held) {
		return held;
	}
	return game_->teachMachine(member, item, slot);
}

StoryWalk::Ended StoryWalk::revive(std::uint16_t item) {
	for (std::size_t m = 0; m < game_->wild().party.size() && holds(item); ++m) {
		const auto &member = game_->wild().party[m];
		if (member.egg || member.hp != 0) {
			continue;
		}
		if (auto used = game_->useMedicine(static_cast<std::uint8_t>(m), item); !used) {
			return std::unexpected(used.error());
		}
	}
	return WalkEnd::Done;
}

StoryWalk::Ended StoryWalk::mend() {
	const auto &party = game_->wild().party;
	while (!party.empty() && party.front().hp != 0 && party.front().hp < party.front().maxHp && holds(medicine_)) {
		if (auto used = game_->useMedicine(0, medicine_); !used) {
			return std::unexpected(used.error());
		}
	}
	return WalkEnd::Done;
}

StoryWalk::Ended StoryWalk::ride() {
	if (game_->state().ride == sim::Ride::Bike) {
		return WalkEnd::Done;
	}
	if (const auto held = holds(kBicycle); !held) {
		return std::unexpected(held.error());
	}
	if (const auto check = game_->checkBike(); !check || *check != sim::BikeCheck::Allowed) {
		return std::unexpected(
			check ? Error{std::format("the Bicycle is refused in zone {} (check {})", game_->state().zone, static_cast<int>(*check))}
				  : check.error());
	}
	if (auto used = game_->useBike(); !used) {
		return std::unexpected(used.error());
	}
	return settle();
}

Result<void> StoryWalk::keep(const std::filesystem::path &file) const {
	const auto write = [](const std::filesystem::path &to, const std::vector<std::uint8_t> &bytes) {
		std::ofstream out(to, std::ios::binary);
		out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
		return static_cast<bool>(out);
	};
	const std::filesystem::path save = std::filesystem::path(file).replace_extension(".sav");
	bool written = write(file, game_->save());
	if (const auto saved = game_->saveBytes(); saved) {
		written = write(save, *saved) && written;
	} else {
		say("  no game save here: " + saved.error().message);
	}
	std::ofstream run(std::filesystem::path(file).replace_extension(kRunFile));
	const Game::Generators drawn = game_->generators();
	run << "field " << drawn.field << "\nsteps " << unsigned{drawn.steps} << "\ntwister " << drawn.twister.at();
	for (const std::uint32_t w : drawn.twister.words()) {
		run << ' ' << w;
	}
	const WalkTally &t = tally_;
	run << std::format("\ntally {} {} {} {} {} {} {} {} {}\n", t.steps, t.battles, t.doubles, t.lost, t.ran, t.nursed,
					   t.grassSteps, t.met, t.metExpected);
	for (const std::uint8_t place : t.places) {
		run << "place " << unsigned{place} << '\n';
	}
	for (const PassedOver &passed : passedOver_) {
		run << "passed " << passed.zone << ' ' << passed.what << '\n';
	}
	for (const auto &[from, zones] : ways_) {
		for (const std::uint16_t to : zones) {
			run << "way " << from << ' ' << to << '\n';
		}
	}
	written = written && run.flush();
	return written ? Result<void>{} : std::unexpected(Error{"cannot write " + file.string()});
}

Result<void> StoryWalk::goOn(const std::filesystem::path &file) {
	const auto bytes = bytesOf(file);
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	if (auto loaded = game_->load(*bytes); !loaded) {
		return loaded;
	}
	return readRun(file, false);  // the state holds its generators
}

Result<void> StoryWalk::readRun(const std::filesystem::path &file, bool generators) {
	const std::filesystem::path from = std::filesystem::path(file).replace_extension(kRunFile);
	std::ifstream in(from);
	if (!in) {
		say("  no " + from.string() + ": the generators begin at the seed, the counts at 0");
		return {};
	}
	const auto refuse = [&](std::string_view line) {
		return std::unexpected(Error{std::format("{}: cannot read {}", from.string(), line.substr(0, line.find(' ')))});
	};
	Game::Generators drawn = game_->generators();
	WalkTally tally;
	std::set<PassedOver> passed;
	auto ways = ways_;
	for (std::string line; std::getline(in, line);) {
		std::istringstream words(line);
		std::string name;
		unsigned small = 0;
		words >> name;
		if (name == "field") {
			words >> drawn.field;
		} else if (name == "steps") {
			words >> small;
			drawn.steps = static_cast<std::uint8_t>(small);
		} else if (name == "twister") {
			std::size_t at = 0;
			std::array<std::uint32_t, sim::Twister::kWords> state{};
			words >> at;
			for (std::uint32_t &w : state) {
				words >> w;
			}
			drawn.twister = sim::Twister(state, at);
		} else if (name == "tally") {
			words >> tally.steps >> tally.battles >> tally.doubles >> tally.lost >> tally.ran >> tally.nursed >>
				tally.grassSteps >> tally.met >> tally.metExpected;
		} else if (name == "place") {
			words >> small;
			tally.places.insert(static_cast<std::uint8_t>(small));
		} else if (name == "passed") {
			PassedOver one;
			words >> one.zone >> std::ws;
			std::getline(words, one.what);
			passed.insert(std::move(one));
		} else if (name == "way") {
			std::uint16_t a = 0, b = 0;
			words >> a >> b;
			ways[a].insert(b);
		} else {
			return refuse(line);
		}
		if (words.fail()) {
			return refuse(line);
		}
	}
	if (generators) {
		game_->goOnWith(drawn);
	}
	tally_ = tally;
	passedOver_ = std::move(passed);
	ways_ = std::move(ways);
	return {};
}

}  // namespace pt::apps
