// The engine under the keys that tools/harness/field_match.py gave the game, from the new game's first control: with
// PT_FIELD_MATCH (its record) and PT_ROM. One seed, chosen so that the field generator is the game's at first control;
// nothing writes it after that. Compared as each step of the walk ends: the tile, flags, variables, money, the party's
// size and the generator. Prints where each first parts (docs/design/story-walk.md, The match with the game).
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "apps/play.h"
#include "formats/save.h"
#include "fs/tree.h"
#include "rom_fixture.h"
#include "script/state.h"
#include "sim/new_game.h"

using namespace pt;

namespace {

constexpr std::uint32_t kHeldZ = 0xFFFF;     // the record's tile while the game loads a map
constexpr std::uint32_t kDarkAfter = 20;    // the tile goes at most this long after a warp's change of zone
constexpr std::uint32_t kUpdateBefore = 4;  // frames from the people's first update after a load to the tile's return
// The frame up to which this record is the same: near the end of Route 201's long scene (O289).
constexpr std::uint32_t kSameUpTo = 19863;
constexpr std::uint16_t kFriendshipCount = 0x404A;  // wild::State::friendshipSteps in the engine

using Name = std::array<std::uint16_t, 8>;
struct Seen {
	std::uint32_t frame = 0, zone = 0, x = 0, z = 0, generator = 0;
};
struct Step {
	std::uint32_t frame = 0;
	std::string words;
	Seen end;               // as the next step begins
	std::string data;       // the variables then the flags, in hex
	std::uint32_t money = 0, party = 0;
};
struct Key {
	std::uint32_t frame = 0;
	std::string name;
};
struct Load {
	std::uint32_t from = 0, to = 0;
};
struct Record {
	std::uint32_t generator = 0;
	Name player{}, rival{};
	std::vector<Key> keys;
	std::vector<Step> steps;
	std::vector<Load> loads;
	std::vector<std::uint32_t> reads;  // the keys are read on each and every second frame after it, to the next
};

// 8 codes of two bytes, the low one first, in hex; none if the word is another.
std::optional<Name> readName(const std::string &hex) {
	Name out{};
	if (hex.size() != out.size() * 4 || hex.find_first_not_of("0123456789abcdef") != std::string::npos) {
		return std::nullopt;
	}
	for (std::size_t k = 0; k < out.size(); ++k) {
		const auto byte = [&](std::size_t at) { return std::stoul(hex.substr(at, 2), nullptr, 16); };
		out[k] = static_cast<std::uint16_t>(byte(k * 4) | byte(k * 4 + 2) << 8);
	}
	return out;
}

std::optional<Record> readRecord(const char *file) {
	std::ifstream in(file);
	Record out;
	Seen seen;
	Step kept;  // the last data
	std::optional<std::uint32_t> changed;
	bool loading = false;
	const auto close = [&] {
		if (!out.steps.empty()) {
			Step &last = out.steps.back();
			last.end = seen;
			last.data = kept.data, last.money = kept.money, last.party = kept.party;
		}
	};
	for (std::string line; std::getline(in, line);) {
		std::istringstream words(line);
		char kind = 0;
		words >> kind;
		if (kind == 'g') {
			words >> std::hex >> out.generator;
		} else if (kind == 'n') {
			std::string player, rival;
			words >> player >> rival;
			const auto first = readName(player), second = readName(rival);
			if (!first || !second) {
				return std::nullopt;
			}
			out.player = *first, out.rival = *second;
		} else if (kind == 'k') {
			Key key;
			words >> key.frame >> key.name;
			out.keys.push_back(key);
		} else if (kind == 'o') {
			close();
			Step step;
			words >> step.frame >> std::ws;
			std::getline(words, step.words);
			out.steps.push_back(step);
		} else if (kind == 'r') {
			words >> out.reads.emplace_back();
		} else if (kind == 'm') {
			std::uint32_t frame = 0;
			words >> frame >> kept.data >> kept.money >> kept.party;
		} else if (kind == 's') {
			const std::uint32_t before = seen.zone;
			words >> seen.frame >> seen.zone >> seen.x >> seen.z >> std::hex >> seen.generator;
			if (before != 0 && before != seen.zone) {
				changed = seen.frame;
			}
			const bool none = seen.z == kHeldZ;
			if (none && !loading && changed && seen.frame - *changed > kDarkAfter) {
				changed.reset();  // a border walked over, long before
			}
			if (loading && !none && changed) {
				out.loads.push_back({*changed, seen.frame - kUpdateBefore});
				changed.reset();
			}
			loading = none;
		}
		if (!words && !words.eof()) {
			return std::nullopt;
		}
	}
	close();
	return out.steps.empty() ? std::nullopt : std::optional(out);
}

std::unique_ptr<apps::Game> newGame(const rom::Image &image, const Record &record, std::uint32_t seed) {
	const fs::Tree tree(image);
	const auto tables = sim::new_game::readRomTables(tree);
	PT_CHECK(tables.has_value());
	constexpr std::uint16_t kLetterA = 0x12B;
	const auto file = tables ? sim::new_game::newGameFile(*tables, {}, {.name = {kLetterA}}) : std::unexpected(tables.error());
	const auto save = file ? formats::readSave(*file) : std::unexpected(file.error());
	apps::PlayOptions play;
	PT_CHECK(save.has_value() && apps::startFromSave(*save, play).has_value());
	if (!save) {
		return nullptr;
	}
	play.playerName = record.player;
	play.rivalName = record.rival;
	play.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	play.saveFile = *file;
	play.newGame = play.passages = play.playOn = true;
	play.fieldSeed = seed;
	auto game = apps::Game::create(image, play);
	PT_CHECK(game.has_value() && (*game)->fieldStarted().has_value());
	return game ? std::move(*game) : nullptr;
}

bool busy(const apps::Game &g) {
	const sim::FieldState &s = g.state();
	return !g.scripts().contexts.empty() || g.box().shown || s.motion != sim::Motion::Stand || s.doorExit || s.passage;
}

// Through the opening's own scene, to first control, as the record's state was made.
void toControl(apps::Game &g) {
	constexpr int kStill = 30, kMost = 3000, kTap = 16;
	for (int k = 0, still = 0; k < kMost && still < kStill; ++k) {
		const bool running = busy(g);
		still = running ? 0 : still + 1;
		PT_CHECK(g.step({}, running && k % kTap == 0).has_value());
	}
}

class Player {
public:
	explicit Player(apps::Game &g) : g_(g) {}

	void frame(const std::string &key) {
		const bool a = key == "a", b = key == "b";
		sim::FieldInput in{.run = b, .shift = b && !b_, .passages = true};
		in.dx = static_cast<std::int8_t>(key == "right" ? 1 : key == "left" ? -1 : 0);
		in.dz = static_cast<std::int8_t>(key == "down" ? 1 : key == "up" ? -1 : 0);
		const bool pressed = a && !a_;
		a_ = a, b_ = b;
		g_.countFrame();
		if (g_.battle()) {
			return;  // the record ends as the battle begins
		}
		if (g_.scripts().starterScreen) {
			PT_CHECK(!pressed || g_.chooseStarter(0).has_value());
			return;
		}
		PT_CHECK(g_.step(in, pressed, a).has_value() && g_.scriptError().empty());
	}

private:
	apps::Game &g_;
	bool a_ = false, b_ = false;
};

// The flags, variables, money and party's size that differ, the game's then ours.
std::string differs(const Step &step, const apps::Game &g) {
	constexpr std::uint16_t kFirstVariable = 0x4000, kVariables = 0x120, kFlags = 0x16C * 8;
	const auto byte = [&](std::size_t n) { return std::stoul(step.data.substr(n * 2, 2), nullptr, 16); };
	std::string out;
	for (std::uint16_t n = 0; n < kVariables; ++n) {
		const auto id = static_cast<std::uint16_t>(kFirstVariable + n);
		const std::size_t theirs = byte(n * 2u) | byte(n * 2u + 1) << 8;
		const std::size_t ours = id == kFriendshipCount ? g.wild().friendshipSteps : script::variable(g.scripts(), id).value_or(0);
		out += theirs == ours ? "" : std::format(" variable {:#x} {}/{}", id, theirs, ours);
	}
	for (std::uint16_t n = 0; n < kFlags; ++n) {
		const bool theirs = (byte(kVariables * 2u + n / 8u) >> n % 8 & 1) != 0;
		out += theirs == script::flag(g.scripts(), n).value_or(!theirs) ? "" : std::format(" flag {} {}", n, int{theirs});
	}
	out += step.money == g.wild().money ? "" : std::format(" money {}/{}", step.money, g.wild().money);
	out += step.party == g.wild().party.size() ? "" : std::format(" party {}/{}", step.party, g.wild().party.size());
	return out;
}

// The generator's state one draw earlier.
std::uint32_t drawBack(std::uint32_t state) {
	constexpr std::uint32_t kAdd = 0x6073, kInverse = 0xEEB9EB65;
	return (state - kAdd) * kInverse;
}

void matches(const rom::Image &image, const Record &record) {
	const auto first = newGame(image, record, 0);
	if (!first) {
		return;
	}
	toControl(*first);
	std::uint32_t seed = record.generator;
	for (std::uint32_t at = first->wild().field.state; at != 0; at = drawBack(at)) {
		seed = drawBack(seed);
	}
	const auto game = newGame(image, record, seed);
	if (!game) {
		return;
	}
	toControl(*game);
	const apps::Game &g = *game;
	PT_CHECK(g.wild().field.state == record.generator);
	Player player(*game);
	std::size_t key = 0, read = 0, step = 0, load = 0, places = 0, same = 0, data = 0, loading = 0;
	std::string held;
	std::array<std::optional<std::string>, 3> parted;  // the place, the data, the generator
	const auto compare = [&](const Step &s, std::uint32_t f) {
		// While the game loads a map there is nothing to set beside ours, which has no load; and through a warp's fade
		// ours stands on the door already.
		if (s.end.z == kHeldZ || sim::passing(g.state()) ||
			std::ranges::any_of(record.loads, [&](const Load &l) { return l.from <= f && f <= l.to; })) {
			++loading;
			return;
		}
		const sim::FieldState &at = g.state();
		const std::string found = std::format("frame {}, {}: ", s.frame, s.words);
		const bool here = s.end.zone == at.zone && std::cmp_equal(s.end.x, at.x) && std::cmp_equal(s.end.z, at.z);
		const std::string what = differs(s, g);
		const bool drawn = s.end.generator == g.wild().field.state;
		places += here, data += what.empty(), same += drawn;
		if (!here && !parted[0]) {
			parted[0] = found + std::format("zone {} at {},{}; ours {} at {},{}", s.end.zone, s.end.x, s.end.z, at.zone, at.x, at.z);
		}
		if (!what.empty() && !parted[1]) {
			parted[1] = found + what;
		}
		if (!drawn && !parted[2]) {
			parted[2] = found + std::format("{:08x}; ours {:08x}", s.end.generator, g.wild().field.state);
		}
		if (!here || !what.empty() || !drawn) {
			std::printf("%s", found.c_str());
			std::printf(" zone %u at %u,%u/%u at %d,%d%s%s\n", s.end.zone, s.end.x, s.end.z, unsigned{at.zone}, at.x, at.z,
			            what.c_str(), drawn ? "" : " generator");
		}
		if (f <= kSameUpTo) {
			PT_CHECK(here && what.empty() && drawn);
		}
	};
	const std::uint32_t last = record.steps.back().frame;
	std::uint32_t zone = g.state().zone;
	for (std::uint32_t f = 0; f < last && !g.battle(); ++f) {
		// The engine has no load to wait for: the record's frames of one are left out (field-movement.md, A load).
		if (load < record.loads.size() && std::exchange(zone, g.state().zone) != g.state().zone) {
			f = record.loads[load++].to;
		}
		while (step + 1 < record.steps.size() && record.steps[step + 1].frame <= f) {
			compare(record.steps[step++], f);
		}
		while (key < record.keys.size() && record.keys[key].frame <= f) {
			held = record.keys[key++].name;
		}
		// The game's loop reads the keys every second frame, and a long load moves it by one (options.md).
		while (read + 1 < record.reads.size() && record.reads[read + 1] <= f) {
			++read;
		}
		if (read < record.reads.size()) {
			game->pin({.keysRead = (f + record.reads[read]) % 2 == 0});
		}
		player.frame(held);
	}
	std::printf("field_match_test: %zu steps of the walk compared, %zu more end in a load: the place the same after %zu, the flags, variables, "
	            "money and party after %zu, the generator after %zu\n", step - loading, loading, places, data, same);
	const std::array names{"place", "data", "generator"};
	for (std::size_t k = 0; k < parted.size(); ++k) {
		std::printf("field_match_test: the %s first parts: %s\n", names[k], parted[k].value_or("never").c_str());
	}
}

}  // namespace

int main() {
	const char *record = std::getenv("PT_FIELD_MATCH");
	const char *rom = std::getenv("PT_ROM");
	if (record == nullptr || rom == nullptr) {
		std::printf("field_match_test: PT_ROM or PT_FIELD_MATCH not set, nothing compared\n");
		return 0;
	}
	const auto image = rom::Image::load(rom);
	const auto read = readRecord(record);
	PT_CHECK(image.has_value() && read.has_value());
	if (image && read) {
		matches(*image, *read);
	}
	return test::failures == 0 ? 0 : 1;
}
