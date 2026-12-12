// Prints what play would refuse, place by place in the story's order (docs/re/story-order.md): for each
// place, its zones' wild Pokémon (every slot, with either ability) and the trainers its people battle, and
// for each the abilities, moves and held items the battle engine does not play. Then each refusal once, at
// the first place it is met: the order to play them in. Ids and counts only; the names are the order file's.
//
// usage: pt_story ROM [ORDER]     ORDER: the order file, docs/re/story-order.md by default
// Not covered: battles a script starts by itself (the rival, gym leaders, Galactic bosses), double battles'
// AI, and what a battle refuses only as it plays (a move's path, a status).
#include <cstdio>
#include <format>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "formats/encounters.h"
#include "formats/event.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "script/command_parts.h"
#include "sim/battle/data.h"
#include "sim/battle/effects.h"
#include "sim/battle/party.h"
#include "sim/wild.h"

using namespace pt;

namespace {

constexpr const char *kDefaultOrder = "docs/re/story-order.md";

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_story: %s\n", message.c_str());
	return 1;
}

// A row of the order file's table: | place id | name | badges before |.
struct Place {
	std::uint8_t id = 0;
	std::string name;
	int badges = 0;
};

std::vector<Place> readOrder(std::istream &in) {
	std::vector<Place> order;
	std::string line;
	while (std::getline(in, line)) {
		std::vector<std::string> cells;
		std::stringstream row(line);
		std::string cell;
		while (std::getline(row, cell, '|')) {
			const auto first = cell.find_first_not_of(' '), last = cell.find_last_not_of(' ');
			cells.push_back(first == std::string::npos ? "" : cell.substr(first, last - first + 1));
		}
		// "| 16 | Route 201 | 0 |" splits into "", "16", "Route 201", "0"
		const bool number = cells.size() >= 4 && !cells[1].empty() &&
		                    cells[1].find_first_not_of("0123456789") == std::string::npos;
		if (!number) {
			continue;
		}
		order.push_back({static_cast<std::uint8_t>(std::stoi(cells[1])), cells[2], std::stoi(cells[3])});
	}
	return order;
}

// What the engine refuses in `b` up front, as keys: its moves, held item and ability (the ranking's, in
// tests/battle_turn_record_test.cpp).
std::set<std::string> refusals(const sim::battle::Battler &b, const sim::battle::Data &data) {
	using namespace sim::battle;
	std::set<std::string> out;
	for (const std::uint16_t m : b.moves) {
		if (m != 0 && !played(m, data)) {
			out.insert(std::format("move {} (effect {})", m, data.moves[m].effect));
		}
	}
	if (!holdPlayed(b.item, data) || (!holdInert(b.item, data) && b.ability == kKlutz)) {
		out.insert(std::format("item {}", b.item));
	}
	if (!abilityPlayed(b, false)) {
		out.insert(std::format("ability {}", b.ability));
	}
	return out;
}

// How a wild Pokémon is met, earliest in the story first: a later way (a rod, a swarm, the radar) needs
// more.
enum class Way : std::uint8_t { Grass, Time, Surf, OldRod, GoodRod, SuperRod, Swarm, Radar };
constexpr std::array<const char *, 8> kWayNames{"grass",    "time",      "surf",  "old rod",
                                                "good rod", "super rod", "swarm", "radar"};

struct Met {
	std::uint8_t level = 0;
	Way way = Way::Grass;
};

// Each wild species of `record` once, by its earliest way and then its lowest level.
std::map<std::uint16_t, Met> wildOf(const formats::EncounterRecord &record) {
	std::map<std::uint16_t, Met> out;
	const auto add = [&](std::uint16_t species, std::uint8_t level, Way way) {
		if (species == 0 || level == 0) {
			return;
		}
		auto [at, fresh] = out.emplace(species, Met{level, way});
		if (!fresh && std::pair(way, level) < std::pair(at->second.way, at->second.level)) {
			at->second = {level, way};
		}
	};
	std::uint8_t lowest = 0xFF;
	for (const auto &slot : record.grass) {
		add(slot.species, slot.level, Way::Grass);
		if (slot.level != 0) {
			lowest = std::min(lowest, slot.level);
		}
	}
	// the time, swarm and radar species take a grass slot's level; the lowest stands for them
	const std::uint8_t level = lowest == 0xFF ? 0 : lowest;
	for (const std::uint16_t s : record.day) {
		add(s, level, Way::Time);
	}
	for (const std::uint16_t s : record.night) {
		add(s, level, Way::Time);
	}
	for (const std::uint16_t s : record.swarm) {
		add(s, level, Way::Swarm);
	}
	for (const std::uint16_t s : record.radar) {
		add(s, level, Way::Radar);
	}
	const std::array<std::pair<const formats::WaterTable *, Way>, 4> waters{
		{{&record.surf, Way::Surf}, {&record.oldRod, Way::OldRod}, {&record.goodRod, Way::GoodRod},
		 {&record.superRod, Way::SuperRod}}};
	for (const auto &[table, way] : waters) {
		for (const auto &slot : table->slots) {
			if (table->rate != 0) {
				add(slot.species, slot.minLevel, way);
			}
		}
	}
	return out;
}

// The trainers the people of `events` battle: a script from 3000 is the trainer one past it, from 5000 the
// second of a pair (script/command_parts.h); past the trainers' count it is not a trainer's.
std::set<std::uint16_t> trainersOf(const formats::Events &events, std::size_t trainerCount) {
	std::set<std::uint16_t> out;
	for (const formats::Person &p : events.people) {
		for (const std::uint16_t first : {script::kFirstTrainerScript, script::kSecondTrainerScript}) {
			if (p.script >= first && std::size_t{p.script} - first + 1 < trainerCount) {
				out.insert(static_cast<std::uint16_t>(p.script - first + 1));
				break;
			}
		}
	}
	return out;
}

}  // namespace

int main(int argc, char **argv) {
	if (argc < 2) {
		return fail("usage: pt_story ROM [ORDER]");
	}
	std::ifstream orderFile(argc > 2 ? argv[2] : kDefaultOrder);
	if (!orderFile) {
		return fail(std::format("cannot read {}", argc > 2 ? argv[2] : kDefaultOrder));
	}
	const std::vector<Place> order = readOrder(orderFile);
	auto image = rom::Image::load(argv[1]);
	if (!image) {
		return fail(image.error().message);
	}
	auto world = sim::wild::readWorld(*image);
	if (!world) {
		return fail(world.error().message);
	}
	const fs::Tree tree(*image);
	auto size = [&](const char *path) {
		auto a = tree.archive(path);
		return a ? a->size() : 0;
	};
	const formats::ZoneLimits limits{size("fielddata/areadata/area_data.narc"),
	                                 size("fielddata/mapmatrix/map_matrix.narc"),
	                                 size("fielddata/script/scr_seq.narc"), size("msgdata/pl_msg.narc"),
	                                 size("fielddata/encountdata/pl_enc_data.narc"),
	                                 size("fielddata/eventdata/zone_event.narc")};
	const auto &arm9 = image->header().arm9;
	auto zones = formats::readZones(image->bytes().subspan(arm9.romOffset, arm9.size), limits);
	if (!zones) {
		return fail(zones.error().message);
	}
	auto zoneEvents = [&](std::size_t zone) -> std::optional<formats::Events> {
		auto bytes = tree.member("fielddata/eventdata/zone_event.narc", (*zones)[zone].events);
		auto events = bytes ? formats::readEvents(*bytes)
		                    : rom::Result<formats::Events>(std::unexpected(bytes.error()));
		return events ? std::optional(*events) : std::nullopt;
	};
	const sim::battle::Data &data = world->battle;
	// A refusal and the place it is first met: by a trainer or in grass (with the time of day), and apart
	// from those by surf, a rod, a swarm or the radar, which the story gives later.
	std::vector<std::pair<std::string, std::string>> firsts, laterFirsts;
	std::set<std::string> seen, laterSeen;
	for (const Place &place : order) {
		std::map<std::string, std::set<std::string>> found;  // a refusal, and who holds it
		std::set<std::string> early;                         // the refusals held by a trainer, or in grass
		std::size_t wild = 0, trainers = 0;
		for (std::size_t z = 0; z < world->zonePlaces.size(); ++z) {
			if (world->zonePlaces[z] != place.id) {
				continue;
			}
			const std::uint16_t r = world->zoneRecords[z];
			if (r < world->records.size() && world->records[r]) {
				for (const auto &[species, met] : wildOf(*world->records[r])) {
					++wild;
					for (const std::uint32_t personality : {0u, 1u}) {  // the first ability, then the second
						auto b = sim::battle::fixedPokemon(species, met.level, personality, 0, data);
						const std::set<std::string> keys =
							b ? refusals(*b, data) : std::set<std::string>{"no Pokémon"};
						const char *way = kWayNames[static_cast<std::size_t>(met.way)];
						for (const std::string &k : keys) {
							found[k].insert(std::format("wild {} ({})", species, way));
							if (met.way <= Way::Time) {
								early.insert(k);
							}
						}
					}
				}
			}
			if (auto events = zoneEvents(z)) {
				for (const std::uint16_t t : trainersOf(*events, data.trainers.size())) {
					++trainers;
					auto party = sim::battle::trainerParty(t, data);
					if (!party) {
						const std::string k = "no party: " + party.error().message;
						found[k].insert(std::format("trainer {}", t));
						early.insert(k);
						continue;
					}
					for (const auto &b : *party) {
						for (const std::string &k : refusals(b, data)) {
							found[k].insert(std::format("trainer {}", t));
							early.insert(k);
						}
					}
				}
			}
		}
		std::printf("%s (place %u, %d badges): %zu wild, %zu trainers%s\n", place.name.c_str(), place.id,
		            place.badges, wild, trainers, found.empty() ? ", nothing refused" : "");
		for (const auto &[k, who] : found) {
			std::string list;
			for (const std::string &w : who) {
				list += (list.empty() ? "" : ", ") + w;
			}
			std::printf("  refused %s: %s\n", k.c_str(), list.c_str());
			if (early.contains(k) && seen.insert(k).second) {
				firsts.emplace_back(k, place.name);
			} else if (!early.contains(k) && !seen.contains(k) && laterSeen.insert(k).second) {
				laterFirsts.emplace_back(k, place.name);
			}
		}
	}
	std::printf("first met by a trainer or in grass, in the story's order:\n");
	for (const auto &[k, where] : firsts) {
		std::printf("  %s at %s\n", k.c_str(), where.c_str());
	}
	std::printf("met before that only by surf, a rod, a swarm or the radar:\n");
	for (const auto &[k, where] : laterFirsts) {
		const char *also = seen.contains(k) ? " (and later by a trainer or in grass)" : "";
		std::printf("  %s at %s%s\n", k.c_str(), where.c_str(), also);
	}
	return 0;
}
