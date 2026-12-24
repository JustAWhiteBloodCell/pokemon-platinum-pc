// Prints what play would refuse, place by place in the story's order (docs/re/story-order.md): for each
// place, its zones' wild Pokémon (every slot, with either ability) and the trainers its people battle, and
// for each the abilities (a trainer's in its team's own weather too), moves and held items the battle engine does not
// play. Then each refusal once, at the first place it is met: the order to play them in. Ids and counts only.
// usage: pt_story ROM [ORDER]     ORDER: the order file, docs/re/story-order.md by default
// Trainers: those a place's people battle, and those its zones' scripts battle by themselves (the rival, gym
// leaders, Galactic bosses). Scripts: the commands its zones' script files reach, walked from every entry through
// every jump and call, and through the scripts of other files a 20 calls by number, that play's command table has
// no meaning for, that need an input play leaves empty, or that give the map block a kind the field does not make;
// and for a 708, the Battle Frontier commands of its scene's file that the Frontier engine has none
// for (frontier-scripts.md). Not covered: scripted wild battles, double battles' AI, a battle command whose trainer is a
// variable, a script called by a variable, and what a battle or a script refuses only as it plays (a move's path, a
// status, a command's operands).
#include <algorithm>
#include <cstdio>
#include <format>
#include <functional>
#include <fstream>
#include <optional>
#include <ranges>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "formats/encounters.h"
#include "formats/event.h"
#include "formats/frontier_script.h"
#include "formats/gamescript.h"
#include "apps/story_frontier.h"
#include "frontier/engine.h"
#include "script/tower.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "script/command_ids.h"
#include "script/command_parts.h"
#include "script/runner.h"
#include "script/state_requests.h"
#include "sim/battle/ai.h"
#include "sim/battle/data.h"
#include "sim/battle/effects.h"
#include "sim/battle/party.h"
#include "sim/field.h"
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
// tests/battle_turn_record_test.cpp), and those it measures only in the other kind of battle than `doubles`.
// A trainer's battle kind for a double battle (formats/trainer.h).
constexpr std::uint8_t kDoubleKind = 2;

// Effects play refuses as they act in nearly every trainer battle with them, counted as refused up front there:
// Perish Song's faint of both battlers at once (open-items.md O238). A wild battle's is played.
constexpr std::array kRefusedAsTheyAct{sim::battle::raw(sim::battle::Effect::PerishSong)};

std::set<std::string> refusals(const sim::battle::Battler &b, const sim::battle::Data &data, bool doubles,
                               bool wild = false) {
	using namespace sim::battle;
	std::set<std::string> out;
	const char *battle = doubles ? "a double" : "a single";
	for (const std::uint16_t m : b.moves) {
		if (m != 0 && (!played(m, data) || (!wild && std::ranges::contains(kRefusedAsTheyAct, data.moves[m].effect)))) {
			out.insert(std::format("move {} (effect {})", m, data.moves[m].effect));
		} else if (m != 0 && !playedIn(m, data, doubles)) {
			out.insert(std::format("move {} (effect {}) in {} battle", m, data.moves[m].effect, battle));
		}
	}
	if (!holdPlayed(b.item, data) || (!holdInert(b.item, data) && b.ability == kKlutz)) {
		out.insert(std::format("item {}", b.item));
	}
	if (!abilityPlayed(b, doubles)) {
		out.insert(std::format("ability {}", b.ability));
	} else if (doubles && !abilityActsInDoubles(b.ability)) {
		out.insert(std::format("ability {} in a double battle", b.ability));
	}
	return out;
}

// The abilities of `team` refused in a weather that one of its own moves or abilities sets, as keys.
std::set<std::string> weatherRefusals(const std::vector<sim::battle::Battler> &team, const sim::battle::Data &data,
                                      bool doubles) {
	using namespace sim::battle;
	std::set<Weather> weathers;
	for (const Battler &b : team) {
		weathers.insert(weatherBroughtBy(b.ability));
		std::ranges::for_each(b.moves, [&](auto m) { weathers.insert(weatherSetBy(data.moves[m].effect)); });
	}
	std::set<std::string> out;
	for (const Weather w : weathers) {
		for (const Battler &b : team | std::views::filter([&](auto &x) { return weatherRefused(w, x.ability, doubles); })) {
			out.insert(std::format("ability {} in weather {}", b.ability, static_cast<int>(w)));
		}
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

// The trainers a zone's own script battles by itself (229, 672 and 239; script-commands/200-299.md and
// 600-699.md): each operand below the variables (0x4000) is a trainer, and 239's is the first trainer. An
// operand that is a variable, which the script sets as it runs (the rival by the starter), is counted apart.
struct ScriptBattles {
	std::set<std::uint16_t> trainers;
	std::set<std::uint16_t> multi;     // 672's foes and partner, and 229's two foes
	std::set<std::uint16_t> partners;  // 672's first operand
	std::size_t fromVariables = 0;
	bool companion = false;  // 353 sets the companion: the place's trainers fight in pairs beside it
	std::set<std::uint16_t> companions;  // the trainers 40 puts in the companion's variable, 0x403F
};

// Whether a person can stand beside the sign at (x, z) to read it: a tile next to it on the zone's grid, not blocked
// (permission bit 15) and not barred (behaviour 0xFF), as the sight test reads them (trainer-sight.md, The sight test).
// A sign no such tile touches is never read (events.md, Script numbers: zone 45's sign 45).
constexpr std::int64_t kBlockedBit = 0x8000, kBehaviour = 0xFF, kNoEntry = 0xFF;
rom::Result<bool> readable(sim::FieldWorld &field, std::uint16_t zone, std::int32_t x, std::int32_t z) {
	constexpr std::array<std::pair<std::int32_t, std::int32_t>, 4> kBeside{{{0, -1}, {0, 1}, {-1, 0}, {1, 0}}};
	for (const auto &[dx, dz] : kBeside) {
		auto p = field.permission(zone, x + dx, z + dz);
		if (!p) {
			return std::unexpected(p.error());
		}
		if (*p != sim::FieldWorld::none && (*p & kBlockedBit) == 0 && (*p & kBehaviour) != kNoEntry) {
			return true;
		}
	}
	return false;
}

// The commands a zone's scripts reach that play's table has no meaning for (game-scripts.md, the command count):
// every command walked from the zone file's entries, from the scripts its events and level scripts name, and from
// each script another file holds that a reached 20 calls by a number below the variables, walked from its entry
// alone. Each is named "script command N"; a script file that does not read, or an entry past its file's, is named as
// such. The commands play's answers leave unreached are not counted.
// The Battle Frontier's scene table: overlay 104 at 0x116B4 (frontier-scripts.md, Scenes).
constexpr rom::CodeTable kFrontierScenes{104, 0x116B4};

class ScriptScan {
	// Reached only past a link, which play's answers to 242, 243, 569 and 675 never give (game-scripts.md, The link
	// desks with no link): 515, the walk to the Colosseum, and 163, a Wi-Fi friend's. Reached only after Pal Park's
	// catching game, which needs six Pokémon moved from another game (story-order.md, Pal Park): 597 and 598. The
	// Battle Tower's link messages, 481 and 482, reached only past 242 or 243 giving 2 or in mode 3, which follows
	// them (script-commands/400-499.md, Commands 481 and 482).
	static constexpr std::array<std::uint16_t, 6> kUnreached{515, 163, 597, 598, 481, 482};
	// Commands whose handler fails for want of an input play's scriptInput leaves empty (script/runner.h, Input):
	// each is named "script command N needs Input::X".
	struct Needs {
		std::uint16_t command;
		const char *input;
	};
	static constexpr std::array kEmptyInputs{Needs{522, "seekerTrainers"}};

public:
	using Member = std::function<std::optional<std::vector<std::uint8_t>>(std::uint16_t file)>;
	// The refusals of Battle Frontier scene K (frontier-scripts.md, Scenes).
	using Scene = std::function<std::set<std::string>(std::uint8_t scene)>;
	ScriptScan(const script::Commands &commands, Member member, Scene scene)
		: commands_(commands), member_(std::move(member)), scene_(std::move(scene)) {}

	std::set<std::string> refusals(std::uint16_t zoneFile, std::uint16_t zoneMessages,
	                               const std::set<std::uint16_t> &numbers) {
		std::set<std::string> out;
		std::vector<formats::ScriptRef> todo;
		for (const std::uint16_t number : numbers) {
			todo.push_back(formats::resolveScript(number, zoneFile, zoneMessages));
		}
		const Walked *zone = walked(zoneFile);
		if (zone == nullptr) {
			out.insert(std::format("script file {} that does not read", zoneFile));
			return out;
		}
		for (std::uint16_t e = 0; e < zone->script.entries.size(); ++e) {
			todo.push_back({zoneFile, zoneMessages, e});
		}
		std::set<std::pair<std::uint16_t, std::uint16_t>> seen;
		while (!todo.empty()) {
			const formats::ScriptRef ref = todo.back();
			todo.pop_back();
			if (!seen.emplace(ref.file, ref.entry).second) {
				continue;
			}
			const Walked *w = walked(ref.file);
			if (w == nullptr) {
				out.insert(std::format("script file {} that does not read", ref.file));
				continue;
			}
			if (ref.entry >= w->script.entries.size()) {
				out.insert(std::format("missing script: file {} has no entry {}", ref.file, ref.entry));
				continue;
			}
			for (const formats::Command &c : reached(*w, w->script.entries[ref.entry])) {
				if (commands_.find(c.id) == nullptr && !std::ranges::contains(kUnreached, c.id)) {
					out.insert(std::format("script command {}", c.id));
				}
				// 477's cases the engine does not play yet, by its first operand (script-commands/400-499.md).
				if (c.id == std::to_underlying(script::Command::Tower) && c.length >= 2 &&
					!script::towerCaseMade(rom::le16(w->bytes, c.offset + 2))) {
					out.insert(std::format("script command 477 case {:#x}", rom::le16(w->bytes, c.offset + 2)));
				}
				if (auto n = std::ranges::find(kEmptyInputs, c.id, &Needs::command); n != kEmptyInputs.end()) {
					out.insert(std::format("script command {} needs Input::{}", c.id, n->input));
				}
				if (c.id == std::to_underlying(script::Command::StartFrontier) && c.length >= 1) {
					out.merge(scene_(w->bytes[c.offset + 2]));
				}
				if (c.id == std::to_underlying(script::Command::CallScript) && c.length >= 2) {
					const std::uint16_t number = rom::le16(w->bytes, c.offset + 2);
					if (number < formats::firstVariable) {
						todo.push_back(formats::resolveScript(number, zoneFile, zoneMessages));
					}
				}
			}
		}
		return out;
	}

private:
	struct Walked {
		std::vector<std::uint8_t> bytes;
		formats::ScriptFile script;
	};

	const Walked *walked(std::uint16_t file) {
		auto [it, added] = files_.try_emplace(file);
		if (added) {
			if (auto bytes = member_(file)) {
				if (auto script = formats::readScriptFile(*bytes)) {
					it->second = Walked{std::move(*bytes), std::move(*script)};
				}
			}
		}
		return it->second ? &*it->second : nullptr;
	}

	// The commands reached from offset `from`: each in turn, and each jump's, call's or start's target, until an end,
	// a return or a jump (as readScriptFile walks).
	static std::vector<formats::Command> reached(const Walked &w, std::size_t from) {
		namespace cmd = formats::command;
		constexpr std::size_t kTargetBytes = 4;
		std::vector<formats::Command> out;
		std::set<std::size_t> done;
		std::vector<std::size_t> todo{from};
		while (!todo.empty()) {
			std::size_t o = todo.back();
			todo.pop_back();
			while (done.insert(o).second) {
				const auto it = w.script.commands.find(o);
				if (it == w.script.commands.end()) {
					break;
				}
				const formats::Command &c = it->second;
				out.push_back(c);
				const bool branches = c.id == cmd::jump || c.id == cmd::jumpIf || c.id == cmd::call ||
				                      c.id == cmd::callIf || c.id == cmd::start;
				if (branches && c.length >= kTargetBytes) {
					const std::size_t next = o + 2 + c.length;
					const auto rel = static_cast<std::int32_t>(rom::le32(w.bytes, next - kTargetBytes));
					todo.push_back(static_cast<std::size_t>(static_cast<std::int64_t>(next) + rel));
				}
				if (c.id == cmd::end || c.id == cmd::back || c.id == cmd::jump) {
					break;
				}
				o += 2 + c.length;
			}
		}
		return out;
	}

	const script::Commands &commands_;
	Member member_;
	Scene scene_;
	std::map<std::uint16_t, std::optional<Walked>> files_;
};

// The trainers a battle names by a variable, by zone script file and variable, each set by command 40 in a branch
// by the player's gender and starter or by a choice (story-order.md, Trainers named by a variable). Every one is a
// trainer the battle may have, so each is required.
struct NamedBy {
	std::uint16_t file, variable;
	std::uint16_t first, last;  // the trainers first to last
	std::array<std::uint16_t, 1> also;  // and one more, or 0
};
constexpr std::array<NamedBy, 6> kNamedBy{{{2, 0x8004, 613, 618, {0}},
                                           {136, 0x8004, 621, 626, {0}},
                                           {236, 0x8004, 619, 620, {607}},
                                           {454, 0x8007, 892, 893, {0}},
                                           {201, 0x8004, 923, 925, {0}},
                                           {1101, 0x4005, 853, 865, {0}}}};

// The trainers kNamedBy gives a battle in `fileNumber` naming `variable`, each only where a command 40 of the file
// puts it there; none for a variable not listed.
std::set<std::uint16_t> namedBy(const formats::ScriptFile &script, rom::Bytes file, std::uint16_t fileNumber,
                                std::uint16_t variable) {
	std::set<std::uint16_t> out;
	const auto entry = std::ranges::find_if(kNamedBy, [&](const NamedBy &n) {
		return n.file == fileNumber && n.variable == variable;
	});
	if (entry == kNamedBy.end()) {
		return out;
	}
	for (const auto &[at, command] : script.commands) {
		if (command.id != static_cast<std::uint16_t>(script::Command::SetNumber) || at + 6 > file.size() ||
		    (file[at + 2] | file[at + 3] << 8) != variable) {
			continue;
		}
		const auto t = static_cast<std::uint16_t>(file[at + 4] | file[at + 5] << 8);
		if ((t >= entry->first && t <= entry->last) || std::ranges::contains(entry->also, t)) {
			out.insert(t);
		}
	}
	return out;
}

ScriptBattles scriptBattlesOf(rom::Bytes file, std::uint16_t fileNumber, std::size_t trainerCount) {
	constexpr std::uint16_t kFirstVariable = 0x4000;
	ScriptBattles out;
	auto script = formats::readScriptFile(file);
	if (!script) {
		return out;
	}
	for (const auto &[at, command] : script->commands) {
		std::size_t operands = 0;
		if (command.id == static_cast<std::uint16_t>(script::Command::TrainerBattle)) {
			operands = 2;
		} else if (command.id == static_cast<std::uint16_t>(script::Command::PartnerBattle)) {
			operands = 3;
		} else if (command.id == static_cast<std::uint16_t>(script::Command::FirstTrainerBattle)) {
			out.trainers.insert(script::kFirstTrainer);
		} else if (command.id == static_cast<std::uint16_t>(script::Command::SetCompanion)) {
			out.companion = true;
		} else if (command.id == static_cast<std::uint16_t>(script::Command::SetNumber) && at + 6 <= file.size()) {
			constexpr std::uint16_t kCompanionVariable = 0x403F;
			const auto var = static_cast<std::uint16_t>(file[at + 2] | file[at + 3] << 8);
			const auto value = static_cast<std::uint16_t>(file[at + 4] | file[at + 5] << 8);
			if (var == kCompanionVariable && value != 0 && value < trainerCount) {
				out.companions.insert(value);
			}
		}
		std::set<std::uint16_t> met;  // the trainers this command names
		for (std::size_t i = 0; i < operands; ++i) {
			const std::size_t o = at + 2 + 2 * i;
			if (o + 2 > file.size()) {
				break;
			}
			const auto v = static_cast<std::uint16_t>(file[o] | file[o + 1] << 8);
			const auto named = v < kFirstVariable ? std::set{v} : namedBy(*script, file, fileNumber, v);
			out.fromVariables += named.empty() ? 1u : 0u;
			for (const std::uint16_t t : named) {
				if (t == 0 || t >= trainerCount) {
					continue;
				}
				out.trainers.insert(t);
				met.insert(t);
				if (operands == 3 && i == 0) {
					out.partners.insert(t);
				}
			}
		}
		// 672's fight together, and 229's when it names two (battle-doubles.md, Two single trainers).
		if (operands == 3 || met.size() == 2) {
			out.multi.insert(met.begin(), met.end());
		}
	}
	return out;
}

// What play refuses of a trainer itself (battle.md, The trainer's items; battle-doubles.md, Multi battles): bag
// items in a double or multi battle, or one it does not play, a multi battle's partner's not looked at.
std::set<std::string> trainerRefusals(const formats::trainer::Trainer &trainer, bool multi, bool partner,
                                      const sim::battle::Data &data) {
	std::set<std::string> out;
	const bool items = std::ranges::any_of(trainer.items, [](std::uint16_t item) { return item != 0; });
	if (items && ((multi && !partner) || trainer.battleKind == kDoubleKind)) {
		out.insert("trainer bag items in a double or multi battle");
	}
	for (const std::uint16_t item : partner ? std::array<std::uint16_t, 4>{} : trainer.items) {
		if (item != 0 && !sim::battle::trainerItemPlayed(item, data)) {
			out.insert(std::format("trainer bag item {}", item));
		}
	}
	return out;
}

// What the trainer AI refuses of each party member under the trainer's flags (battle.md, The enemy's choice):
// its choice against a plain target, a Turtwig with the member's level and stats but half its speed, so their
// speeds never tie, and Tackle; it has one ability, so no guess draws. A refusal that needs a particular target
// is not seen; one per member, the first the scoring meets.
std::set<std::string> aiRefusals(std::uint16_t trainer, bool partner, const sim::battle::Data &data) {
	constexpr std::uint16_t kTurtwig = 387, kTackle = 33;
	constexpr std::uint8_t kTacklePp = 35;
	using sim::battle::raw;
	std::set<std::string> out;
	auto party = sim::battle::trainerParty(trainer, data);
	if (!party) {
		return out;
	}
	// Flag 0 guesses a two-ability target's ability, which the plain target below lacks. A multi battle's partner
	// aims at the foes, which the story's grunts' Pokémon mostly are: an effect the guess does not walk is refused.
	if (partner && (data.trainers[trainer].aiFlags & 1u) != 0) {
		for (const sim::battle::Battler &member : *party) {
			for (const std::uint16_t move : member.moves) {
				if (move == 0 || move >= data.moves.size()) {
					continue;
				}
				const std::uint16_t effect = data.moves[move].effect;
				if (!sim::battle::abilityGuessWalked(effect)) {
					out.insert(std::format("AI flags {:#x}: the partner AI's ability guess with a move of effect {} "
					                       "is not measured",
					                       data.trainers[trainer].aiFlags, effect));
				}
			}
		}
	}
	for (const sim::battle::Battler &member : *party) {
		sim::battle::BattleState s;
		s.kind = sim::battle::Kind::Trainer;
		s.aiFlags = data.trainers[trainer].aiFlags;
		s.battlers[1] = member;
		sim::battle::Battler &plain = s.battlers[0];
		plain = member;
		plain.species = kTurtwig;
		plain.types = {raw(sim::battle::Type::Grass), raw(sim::battle::Type::Grass)};
		plain.ability = raw(sim::battle::Ability::Overgrow);
		plain.speed = member.speed / 2;
		plain.item = 0;
		plain.status = 0;
		plain.moves = {kTackle, 0, 0, 0};
		plain.pp = {kTacklePp, 0, 0, 0};
		sim::battle::noteSpeeds(s);  // the speeds stored as the battle opens, as begin() does (Gyro Ball)
		if (auto r = sim::battle::chooseEnemy(s, data); !r) {
			std::string why = r.error().message;
			constexpr std::string_view kPrefix = "battle: ";
			if (why.starts_with(kPrefix)) {
				why.erase(0, kPrefix.size());
			}
			out.insert(std::format("AI flags {:#x}: {}", s.aiFlags, why));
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
	auto fieldSource = sim::romFieldSource(*image);
	if (!fieldSource) {
		return fail(fieldSource.error().message);
	}
	sim::FieldWorld field(std::move(*fieldSource));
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
	const script::Commands commands = script::Commands::engine();
	const frontier::Commands frontierCommands = frontier::Commands::engine();
	const auto scenes = rom::codeAt(*image, kFrontierScenes, formats::frontier::kSceneCount * formats::frontier::kSceneStride);
	auto frontierScene = [&](std::uint8_t k) { return story::frontierRefusals(k, scenes, tree, frontierCommands); };
	ScriptScan scan(
		commands,
		[&](std::uint16_t f) -> std::optional<std::vector<std::uint8_t>> {
			auto bytes = tree.member("fielddata/script/scr_seq.narc", f);
			return bytes ? std::optional(std::vector<std::uint8_t>(bytes->begin(), bytes->end())) : std::nullopt;
		},
		frontierScene);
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
	std::set<std::uint16_t> storyTrainers, storyRefused;  // every trainer met in the story, and those refused
	for (const Place &place : order) {
		std::map<std::string, std::set<std::string>> found;  // a refusal, and who holds it
		std::set<std::string> early;                         // the refusals held by a trainer, or in grass
		std::size_t wild = 0, trainers = 0, unknown = 0;
		std::set<std::uint16_t> battled;  // every trainer met here, once
		std::set<std::uint16_t> multi;     // those met in a multi battle
		std::set<std::uint16_t> partners;  // and of them, the player's partners
		bool companion = false;            // whether the companion walks with the player here
		std::set<std::uint16_t> companions;  // the trainers it may be
		std::vector<std::pair<std::uint16_t, Met>> wildMet;
		for (std::size_t z = 0; z < world->zonePlaces.size(); ++z) {
			if (world->zonePlaces[z] != place.id) {
				continue;
			}
			const std::uint16_t r = world->zoneRecords[z];
			if (r < world->records.size() && world->records[r]) {
				for (const auto &[species, met] : wildOf(*world->records[r])) {
					++wild;
					wildMet.emplace_back(species, met);
				}
			}
			std::set<std::uint16_t> numbers;  // the scripts the zone's events and level scripts name
			if (auto events = zoneEvents(z)) {
				for (const std::uint16_t t : trainersOf(*events, data.trainers.size())) {
					battled.insert(t);
				}
				for (const auto &p : events->people) {
					numbers.insert(p.script);
				}
				for (const auto &sign : events->signs) {
					auto read = readable(field, static_cast<std::uint16_t>(z), static_cast<std::int32_t>(sign.x),
					                     static_cast<std::int32_t>(sign.z));
					if (!read) {
						return fail(read.error().message);
					}
					if (*read) {
						numbers.insert(sign.script);
					}
				}
				for (const auto &t : events->triggers) {
					numbers.insert(t.script);
				}
			}
			if (auto level = tree.member("fielddata/script/scr_seq.narc", (*zones)[z].levelScript)) {
				if (auto table = formats::readLevelScripts(*level)) {
					constexpr std::uint8_t kRowsType = 1;
					for (const auto &e : table->entries) {
						if (e.type != kRowsType) {
							numbers.insert(static_cast<std::uint16_t>(e.value));
						}
					}
					for (const auto &row : table->rows) {
						numbers.insert(row.script);
					}
				}
			}
			numbers.erase(0);
			numbers.erase(formats::Person::noScript);
			if (auto file = tree.member("fielddata/script/scr_seq.narc", (*zones)[z].script)) {
				for (const std::string &k : scan.refusals((*zones)[z].script, (*zones)[z].messages, numbers)) {
					found[k].insert(std::format("zone {}", z));
					early.insert(k);
				}
				const ScriptBattles b = scriptBattlesOf(*file, (*zones)[z].script, data.trainers.size());
				battled.insert(b.trainers.begin(), b.trainers.end());
				multi.insert(b.multi.begin(), b.multi.end());
				partners.insert(b.partners.begin(), b.partners.end());
				companion = companion || b.companion;
				companions.insert(b.companions.begin(), b.companions.end());
				unknown += b.fromVariables;
			}
		}
		// Beside the companion (battle-doubles.md, Command 229 under the companion), two trainers who see the player
		// together fight as a multi battle with it, which play brings together and plays (play_companion_test.cpp).
		if (companion) {
			multi.insert(battled.begin(), battled.end());
		}
		// The wild Pokémon, two at a time beside the companion (battle-doubles.md), else one.
		for (const auto &[species, met] : wildMet) {
			for (const std::uint32_t personality : {0u, 1u}) {  // the first ability, then the second
				auto b = sim::battle::fixedPokemon(species, met.level, personality, 0, data);
				const std::set<std::string> keys =
					b ? refusals(*b, data, companion, true) : std::set<std::string>{"no Pokémon"};
				const char *way = kWayNames[static_cast<std::size_t>(met.way)];
				for (const std::string &k : keys) {
					found[k].insert(std::format("wild {} ({})", species, way));
					if (met.way <= Way::Time) {
						early.insert(k);
					}
				}
			}
		}
		// The companion fights beside the player: its party, its being one Pokémon, and its AI.
		for (const std::uint16_t t : companions) {
			std::set<std::string> refused = aiRefusals(t, true, data);
			refused.merge(trainerRefusals(data.trainers[t], true, true, data));
			if (auto party = sim::battle::trainerParty(t, data)) {
				std::ranges::for_each(*party, [&](const auto &b) { refused.merge(refusals(b, data, true)); });
			}
			for (const std::string &k : refused) {
				found[k].insert(std::format("companion {}", t));
				early.insert(k);
			}
		}
		for (const std::uint16_t t : battled) {
			++trainers;
			storyTrainers.insert(t);
			std::set<std::string> own = trainerRefusals(data.trainers[t], multi.contains(t), partners.contains(t), data);
			own.merge(aiRefusals(t, partners.contains(t), data));
			const bool doubles = multi.contains(t) || data.trainers[t].battleKind == kDoubleKind;
			auto party = sim::battle::trainerParty(t, data);
			own.merge(party ? weatherRefusals(*party, data, doubles) : std::set<std::string>{});
			for (const std::string &k : own) {
				found[k].insert(std::format("trainer {}", t));
				early.insert(k);
				storyRefused.insert(t);
			}
			if (!party) {
				storyRefused.insert(t);
				const std::string k = "no party: " + party.error().message;
				found[k].insert(std::format("trainer {}", t));
				early.insert(k);
				continue;
			}
			for (const auto &b : *party) {
				for (const std::string &k : refusals(b, data, doubles)) {
					found[k].insert(std::format("trainer {}", t));
					early.insert(k);
					storyRefused.insert(t);
				}
			}
		}
		const std::string unread =
			unknown == 0 ? "" : std::format(" ({} named by a variable, not read)", unknown);
		// A trainer not read (a variable kNamedBy does not list) may need anything: the place is not counted as
		// clear.
		if (unknown != 0) {
			found["a battle's trainer named by a variable, not read"].insert("the zone's script");
		}
		std::printf("%s (place %u, %d badges): %zu wild, %zu trainers%s%s\n", place.name.c_str(), place.id,
		            place.badges, wild, trainers, unread.c_str(), found.empty() ? ", nothing refused" : "");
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
	// Every trainer of the ROM on its own (no multi battle), and the story's, with nothing refused up front.
	// A trainer with no party is not counted (battle.md, Coverage).
	std::size_t clean = 0, counted = 0;
	for (std::uint16_t t = 1; t < data.trainers.size(); ++t) {
		auto party = sim::battle::trainerParty(t, data);
		if (!party || party->empty()) {
			continue;
		}
		++counted;
		std::set<std::string> own = trainerRefusals(data.trainers[t], false, false, data);
		own.merge(aiRefusals(t, false, data));
		own.merge(weatherRefusals(*party, data, data.trainers[t].battleKind == kDoubleKind));
		for (const auto &b : *party) {
			own.merge(refusals(b, data, data.trainers[t].battleKind == kDoubleKind));
		}
		clean += own.empty();
	}
	std::printf("trainers with nothing refused up front, AI flags included: %zu of %zu; in the story: %zu of %zu\n",
	            clean, counted, storyTrainers.size() - storyRefused.size(), storyTrainers.size());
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
