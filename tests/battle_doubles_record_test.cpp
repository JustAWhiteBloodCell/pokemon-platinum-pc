// With PT_ROM and PT_BATTLE_DOUBLES set (tools/harness/battle_doubles.py record writes the file), every
// recorded turn of the game's cases with the moves the engine plays is played from the same state and seed
// and must end the same; and the survey of the trainers' double battles.

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "record_format.h"
#include "battle_doubles.h"
#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/battle.h"

using namespace pt;
using namespace pt::sim::battle;

constexpr unsigned kLockMarkShift = 3, kLockMarks = 0x18;  // the target's move-effect word, bits 3-4
using formats::move::Move;
constexpr std::string_view kOpeningDraw = "0224c6d5";  // the caller of a turn's four opening draws

// The record battle_doubles.py writes: per case, the four battlers, then per turn the generator before it, the slots
// and targets chosen, its draws and the four battlers after.
struct Recorded {
	std::array<std::array<std::uint16_t, 4>, 2> bags{};  // battler 1's trainer's bag items, then battler 3's
	std::array<std::uint8_t, 2> bagCounts{};
	struct After {
		std::uint32_t rng = 0;
		std::array<std::uint8_t, 4> slots{}, targets{};
		std::array<Battler, 4> battlers{};
		std::uint32_t drawn = 0;  // how many draws the game made
		std::vector<std::uint8_t> passed;  // the battlers whose action a pass closed, in order
		std::uint32_t shakes = 0;  // of them a ball's
		std::vector<std::uint8_t> used;  // the battlers that used an item: a foe-pick draw with the pass right after it
		bool began = false;       // the turn's opening draws are among them
	};
	std::string name;
	std::array<std::optional<std::uint16_t>, 4> left{};  // a player battler's HP in the party after the battle
	std::vector<std::uint32_t> money;  // the player's at the case's start and end, in records made since multi battles
	std::array<Battler, 4> start{};
	std::vector<After> turns;
};

bool readBattler(std::istringstream &in, Battler &b) {
	unsigned v[40];
	for (unsigned &x : v)
		if (!(in >> x))
			return false;
	b.species = std::uint16_t(v[0]);
	b.types = {std::uint8_t(v[1]), std::uint8_t(v[2])};
	b.level = std::uint8_t(v[3]);
	b.attack = std::uint16_t(v[4]);
	b.defence = std::uint16_t(v[5]);
	b.speed = std::uint16_t(v[6]);
	b.spAttack = std::uint16_t(v[7]);
	b.spDefence = std::uint16_t(v[8]);
	b.hp = std::uint16_t(v[9]);
	b.maxHp = std::uint16_t(v[10]);
	for (std::size_t i = 0; i < 4; ++i) {
		b.moves[i] = std::uint16_t(v[11 + i]);
		b.pp[i] = std::uint8_t(v[15 + i]);
	}
	for (std::size_t i = 0; i < 8; ++i)
		b.stages[i] = std::uint8_t(v[19 + i]);
	b.ability = std::uint8_t(v[27]);
	b.status = v[28];
	b.condition = v[29];
	b.personality = v[30];
	b.ivs = v[31];
	b.experience = v[32];
	for (std::size_t i = 0; i < 6; ++i)
		b.effort[i] = std::uint8_t(v[33 + i]);
	b.trainerId = v[39];
	if (unsigned effects = 0; in >> effects)  // the move-effect word, in records made since Imprison
		b.moveEffects = effects;
	// The counter word, in records made since Magnet Rise: its bits 10-12 hold a counter the engine does not play.
	if (unsigned counters = 0; in >> counters)
		b.counters = counters & (kRiseTurns | kMimicked | kEmbargoTurns | kHealBlockTurns);
	if (unsigned item = 0; in >> item)  // the held item, in records made since the berries
		b.item = std::uint16_t(item);
	if (unsigned friendship = 0; in >> friendship)  // in records made since Frustration
		b.friendship = std::uint8_t(friendship);
	return true;
}

// The record's format (tools/harness/battle_doubles.py, FORMAT): a file of another kind or version is refused
// rather than misread.
constexpr std::string_view kFormat = "format battle_doubles 1";

std::vector<Recorded> readRecord(const char *path) {
	std::vector<Recorded> out;
	std::ifstream file(path);
	std::string line;
	if (!pt::test::recordFormat(file, kFormat, path)) {
		PT_CHECK(false);
		return out;
	}
	while (std::getline(file, line)) {
		std::istringstream in(line);
		std::string word;
		in >> word;
		if (word == "case") {
			out.emplace_back();
			in >> out.back().name;
		} else if (word == "money" && !out.empty()) {
			std::uint32_t m = 0;
			in >> m;
			out.back().money.push_back(m);
		} else if (word == "battler" && !out.empty()) {
			unsigned i = 0;
			in >> i;
			PT_CHECK(i < 4 && readBattler(in, out.back().start[i & 3]));
		} else if (word == "bag" && !out.empty()) {
			unsigned foe = 0, item = 0, count = 0;
			in >> foe;
			for (std::uint16_t &slot : out.back().bags[foe / 2 & 1]) {
				in >> item;
				slot = std::uint16_t(item);
			}
			in >> count;
			out.back().bagCounts[foe / 2 & 1] = std::uint8_t(count);
		} else if (word == "turn" && !out.empty()) {
			Recorded::After a;
			std::string label;
			in >> std::hex >> a.rng >> std::dec >> label;
			for (auto &x : a.slots) {
				unsigned v = 0;
				in >> v;
				x = std::uint8_t(v);
			}
			in >> label;
			for (auto &x : a.targets) {
				unsigned v = 0;
				in >> v;
				x = std::uint8_t(v);
			}
			out.back().turns.push_back(a);
		} else if (word == "draws" && !out.empty() && !out.back().turns.empty()) {
			// "call:" marks a pass and "spent:" an item, which draw nothing.
			Recorded::After &turn = out.back().turns.back();
			std::optional<std::uint8_t> picked;
			for (std::string draw; in >> draw;) {
				constexpr std::string_view kPickDraw = "0225705b:";
				if (picked && draw.starts_with("call:")) {
					turn.used.push_back(*picked);
				}
				picked = draw.starts_with(kPickDraw) && draw.size() > kPickDraw.size()
				             ? std::optional(static_cast<std::uint8_t>(draw[kPickDraw.size()] - '0')) : std::nullopt;
				turn.drawn += !draw.starts_with("call:") && !draw.starts_with("spent:");
				turn.began |= draw.starts_with(kOpeningDraw);
				turn.shakes += draw.starts_with("0224a939:");  // battle_turns.py, SHAKE_LR
				// A pass's draws name the battler that acts: "0225b88f:2:0".
				constexpr std::string_view kPassDraw = "0225b88f:";
				if (draw.starts_with(kPassDraw) && draw.size() > kPassDraw.size()) {
					const auto who = static_cast<std::uint8_t>(draw[kPassDraw.size()] - '0');
					if (!std::ranges::contains(turn.passed, who)) {
						turn.passed.push_back(who);
					}
				}
			}
		} else if (word == "left" && !out.empty()) {
			unsigned battler = 0, hp = 0;
			PT_CHECK((in >> battler >> hp) && battler < 4);
			out.back().left[battler & 3] = std::uint16_t(hp);
		} else if (word == "end" && !out.empty() && !out.back().turns.empty()) {
			unsigned i = 0;
			in >> i;
			PT_CHECK(i < 4 && readBattler(in, out.back().turns.back().battlers[i & 3]));
		}
	}
	return out;
}

constexpr std::uint16_t kMultiPartner = 613;
constexpr std::array<std::uint16_t, 2> kMultiFoes{414, 415};
// battle_doubles.py's forest cases: Eterna Forest's pair 201 and 204 beside the companion, 608 (battle-doubles.md,
// Multi battles: a foe's replacement).
constexpr std::uint16_t kForestPartner = 608;
constexpr std::array<std::uint16_t, 2> kForestFoes{201, 204};
// battle_doubles.py's barry cases: the multi battle beside 607, a partner with six Pokémon, against 414 and 415
// (battle-doubles.md, Multi battles: the partner's replacement).
constexpr std::uint16_t kBarryPartner = 607;
// The story's battles beside a partner in Veilstone City and on the Spear Pillar (story-order.md, Trainers named by a
// variable), as battle_doubles.py's veilstone and spear cases start them.
constexpr std::uint16_t kVeilstonePartner = 624, kSpearPartner = 619;
constexpr std::array<std::uint16_t, 2> kVeilstoneFoes{848, 849}, kSpearFoes{528, 407};

// The speed of the party's first in battle_doubles.py's states, as their battles open.
constexpr std::uint32_t kOpenedSpeed = 9;

struct MultiBattle {
	std::string_view cases;  // what the names of its cases begin with
	std::array<std::uint16_t, 2> foes{};
	std::uint16_t partner = 0;
};
constexpr std::array<MultiBattle, 6> kMultiBattles{{{"multi", kMultiFoes, kMultiPartner},
                                                    {"forest", kForestFoes, kForestPartner},
                                                    {"barry", kMultiFoes, kBarryPartner},
                                                    {"veilstone", kVeilstoneFoes, kVeilstonePartner},
                                                    {"spear", kSpearFoes, kSpearPartner},
                                                    {"wild", {}, kForestPartner}}};  // two wild Pokémon, no trainers

void gamesTurns() {
	const char *rom = std::getenv("PT_ROM"), *path = std::getenv("PT_BATTLE_DOUBLES");
	if (rom == nullptr || path == nullptr)
		return;
	auto image = rom::Image::load(rom);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	auto d = readData(*image);
	PT_CHECK(d.has_value() && d->trainers.size() > kVeilstoneFoes[1]);
	if (!d || d->trainers.size() <= kVeilstoneFoes[1])
		return;
	std::size_t played = 0, same = 0, refused = 0, unfinished = 0, levels = 0, choices = 0, retargets = 0, spread = 0, misses = 0, criticals = 0,
	            faints = 0, threes = 0, replacements = 0, unrecordedReplacements = 0, swaps = 0, ordered = 0, items = 0,
	            paralyses = 0, fullyParalysed = 0, confused = 0, hurt = 0, drains = 0, flinches = 0, statuses = 0, residuals = 0, squeezes = 0, drops = 0, bides = 0, inflicted = 0, strikes = 0, slept = 0, frozen = 0;
	for (const Recorded &r : readRecord(path)) {
		if (r.name.starts_with("natural"))
			continue;  // their moves have effects the engine does not play
		// battle_doubles.py's multi battle: trainer 613 beside the player against 414 and 415, the player's second
		// member in reserve unless the case put it down.
		const auto known = std::ranges::find_if(kMultiBattles, [&](const MultiBattle &b) { return r.name.starts_with(b.cases); });
		const MultiBattle fight = known != kMultiBattles.end() ? *known : kMultiBattles.front();
		// The cases of a side out at the turn's end; their names say which battle.
		const bool out = r.name.starts_with("out-") || r.name.starts_with("hailed-");
		const bool multi = known != kMultiBattles.end() || (out && r.name.contains("-multi-"));
		// Two single trainers, 201 and 204, with no partner; the party has a third member.
		const bool pair = r.name.starts_with("pair") || (r.name.starts_with("fell-") && r.name.contains("-pair-")) || r.name.starts_with("out-pair");
		const bool two = multi || pair;
		const bool wild = r.name.starts_with("wild");
		const Kind kind = wild ? Kind::Wild : Kind::Trainer;
		const auto foes = pair ? kForestFoes : fight.foes;
		const std::uint16_t partner = fight.partner;
		// The partner's members after the first: its replacement comes from them.
		std::vector<Battler> partnerParty;
		if (auto p = multi ? trainerParty(partner, *d) : Result<std::vector<Battler>>(std::vector<Battler>{});
		    p && !p->empty()) {
			partnerParty.assign(p->begin() + 1, p->end());
		}
		// The foes' members after the first, from the ROM's parties: a foe's replacement comes from them.
		std::array<std::vector<Battler>, 2> foeParties;
		for (std::size_t f = 0; f < 2 && two && !wild; ++f) {
			if (auto p = trainerParty(foes[f], *d)) {
				foeParties[f].assign(p->begin() + 1, p->end());
			}
		}
		// The player's Healing Wish, Baton Pass and U-turn in the first turn, which the third member comes in by.
		const bool passes = r.name.starts_with("mine-") || (r.name.starts_with("wish-") && !r.name.starts_with("wish-nobody"));
		// The cases recorded from STATE3, with a third member (battle_doubles.py, `three`).
		const bool three = r.name.starts_with("replace") || r.name.starts_with("rocks-foes") || r.name.starts_with("spikes-foes") ||
		                   r.name.starts_with("roar-three") || r.name.starts_with("fell-") || passes ||
		                   (pair && !r.name.starts_with("pair-items-down"));
		const bool spent = r.name.starts_with("multi-lose") || out || wild;
		std::uint8_t reserves = (three || multi) && !spent ? 1 : 0;
		if (r.name.starts_with("fell-") && r.name.contains("-2-")) {
			reserves = 2;
		}
		// A roar-three case's third member, for Roar's pick: as it first comes in, found by its party's
		// maximum HP where the battlers out have the case's (battle_doubles.py, BIG).
		std::optional<Battler> third;
		for (std::size_t k = 0; k < r.turns.size() && r.name.starts_with("roar-three") && !third; ++k) {
			for (std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
				if (!third && r.turns[k].battlers[b].maxHp != r.start[b].maxHp) {
					third = r.turns[k].battlers[b];
					third->hp = third->maxHp;
				}
			}
		}
		if (const std::uint8_t b = r.name.contains("second") ? 2 : 0; passes && !r.turns.empty()) {
			const Battler &now = r.turns.front().battlers[b];
			if (now.pp[0] == r.start[b].pp[0]) {  // the user's first move has spent its PP: another stands there
				third = now;
				third->hp = r.name.starts_with("wish-") ? 5 : third->maxHp;  // battle_doubles.py, HURT
				third->status = 0;
				third->stages.fill(kNeutralStage);
				forgetEffects(*third);
			}
		}
		// What the record does not hold, from the engine's last turn: the holds, Bide's stores, Lucky Chant,
		// the screens, the last moves used, Gravity, Safeguard, Protect's counters, Taunt's, Charge's,
		// Encore's and Disable's turns, Lock-On, Future Sight, the compared speeds, the turn count, when each
		// battler came in and the moves Mirror Move reads.
		BattleState carried{.kind = kind, .count = 4};
		for (std::size_t k = 0; k < r.turns.size(); ++k) {
			const auto &want = r.turns[k];
			if (!want.began && k + 1 == r.turns.size()) {
				++unfinished;  // the recorder's A stayed on a barred move until it gave up: the game played no turn
				continue;
			}
			BattleState s{.kind = kind, .count = 4};
			s.trapper = carried.trapper;
			s.coined = carried.coined;
			s.stored = carried.stored;
			s.struckBy = carried.struckBy;
			s.aimedLast = carried.aimedLast;
			s.aimedLastBy = carried.aimedLastBy;
			s.enemyMember = carried.enemyMember;
			s.secondMember = carried.secondMember;
			s.chant = carried.chant;
			s.screens = carried.screens;
			s.used = carried.used;
			s.gravity = carried.gravity;
			s.safeguard = carried.safeguard;
			s.protects = carried.protects;
			s.taunted = carried.taunted;
			s.charged = carried.charged;
			s.encored = carried.encored;
			s.encoreSlot = carried.encoreSlot;
			s.encoreLeft = carried.encoreLeft;
			s.aimedAt = carried.aimedAt;
			s.rolls = carried.rolls;
			s.perish = carried.perish;
			s.aimedBy = carried.aimedBy;
			s.aimedType = carried.aimedType;
			s.battleLast = carried.battleLast;
			s.mirrored = carried.mirrored;
			s.stockpile = carried.stockpile;
			s.piledDefence = carried.piledDefence;
			s.piledSpDefence = carried.piledSpDefence;
			s.disabled = carried.disabled;
			s.disableLeft = carried.disableLeft;
			s.furyCuts = carried.furyCuts;
			s.tailwind = carried.tailwind;
			s.weather = carried.weather;
			s.weatherLeft = carried.weatherLeft;
			s.rocks = carried.rocks;
			s.toxicSpikes = carried.toxicSpikes;
			s.spikes = carried.spikes;
			s.locked = carried.locked;
			s.lockedBy = carried.lockedBy;
			s.foreseen = carried.foreseen;
			s.foreseenBy = carried.foreseenBy;
			s.foreseenMove = carried.foreseenMove;
			s.foreseenDamage = carried.foreseenDamage;
			s.foreseeing = carried.foreseeing;
			s.compared = carried.compared;
			s.turns = carried.turns;
			s.arrived = carried.arrived;
			s.shownAbility = carried.shownAbility;
			s.trainerItems = k == 0 ? r.bags[0] : carried.trainerItems;
			s.trainerItemCount = r.bagCounts[0];
			s.secondItems = k == 0 ? r.bags[1] : carried.secondItems;
			s.secondItemCount = r.bagCounts[1];
			s.battlers = k == 0 ? r.start : r.turns[k - 1].battlers;
			// The record's Lock-On marks are carried in `locked` (battle-moves.md, Lock-On).
			for (Battler &b : s.battlers)
				b.moveEffects &= ~kLockMarks;
			if (k == 0)
				noteSpeeds(s);  // the sorts as the battle opens
			// These cases write battler 0's speed after them, so the first choice still reads its own (battle-moves.md, Gyro Ball).
			if (k == 0 && (r.name.starts_with("spear") || r.name.starts_with("veilstone")))
				s.compared[0] = kOpenedSpeed;
			s.rng.state = want.rng;
			s.aiFlags = wild ? 0 : d->trainers[two ? foes[0] : 368].aiFlags;
			if (two) {
				s.multi = multi;
				s.twoTrainers = pair;
				s.partnerFlags = multi ? d->trainers[partner].aiFlags : 0;
				s.secondFlags = wild ? 0 : d->trainers[foes[1]].aiFlags;
				if (k == 0) {
					for (std::size_t i = 0; i < foeParties[0].size() && i < s.reserve.size(); ++i) {
						s.reserve[s.reserves] = foeParties[0][i];
						s.reserveMember[s.reserves++] = std::uint8_t(i + 1);
					}
					for (std::size_t i = 0; i < foeParties[1].size() && i < s.secondReserve.size(); ++i) {
						s.secondReserve[s.secondReserves] = foeParties[1][i];
						s.secondReserveMember[s.secondReserves++] = std::uint8_t(i + 1);
					}
					for (std::size_t i = 0; i < partnerParty.size() && i < s.partnerReserve.size(); ++i) {
						s.partnerReserve[s.partnerReserves] = partnerParty[i];
						s.partnerReserveMember[s.partnerReserves++] = std::uint8_t(i + 1);
					}
				} else {
					s.reserves = carried.reserves;
					s.reserve = carried.reserve;
					s.reserveMember = carried.reserveMember;
					s.secondReserves = carried.secondReserves;
					s.secondReserve = carried.secondReserve;
					s.secondReserveMember = carried.secondReserveMember;
					s.partnerReserves = carried.partnerReserves;
					s.partnerReserve = carried.partnerReserve;
					s.partnerReserveMember = carried.partnerReserveMember;
				}
			}
			s.playerId = r.start[0].trainerId;
			s.playerReserves = reserves;
			if (r.name.starts_with("forest-beatup-own")) {  // the party's second, a copy of the first, strikes too
				s.playerBench[0] = r.start[0];
				s.playerBenchMember[0] = 1;
				s.playerReserves = 1;
				s.playerParty = 2;
			}
			if (third && k == 0) {
				s.playerBench[0] = *third;
				s.playerBenchMember[0] = 2;
				s.playerMember = 0;
				s.partnerMember = 1;
				s.playerParty = 3;
			} else if (third) {
				s.playerReserves = carried.playerReserves;
				s.playerBench = carried.playerBench;
				s.playerBenchMember = carried.playerBenchMember;
				s.playerMember = carried.playerMember;
				s.partnerMember = carried.partnerMember;
				s.playerParty = carried.playerParty;
			}
			std::uint8_t down = 0;
			for (std::uint8_t b = 0; b < 4; ++b)
				down += s.battlers[b].hp == 0;
			threes += down == 1;
			const std::array<std::uint16_t, 4> was{s.battlers[0].hp, s.battlers[1].hp, s.battlers[2].hp, s.battlers[3].hp};
			// A foe's target is not compared in Bide's turns or recharging, where the game's record keeps an
			// old one (battle-moves.md, Bide; Recharge), nor for Metronome, Copycat or Assist, which pick
			// their own and write it there (battle-moves.md, Metronome; Copycat; battle-moves-2.md,
			// Assist).
			const auto aimless = [&](std::uint8_t b) {
				const std::uint16_t chosen = s.battlers[b].moves[want.slots[b] % 4];
				const bool calls = chosen < d->moves.size() &&
				                   std::ranges::contains(std::array{raw(Effect::Metronome), raw(Effect::Copycat),
				                                                    raw(Effect::Assist)},
				                                         d->moves[chosen].effect);
				return (s.battlers[b].condition & (kBideTurns | kRecharging)) != 0 || calls;
			};
			const std::array<bool, 4> locked{false, aimless(1), false, aimless(3)};
			// The partner's Metronome: the record holds the target of the move it called.
			const std::uint16_t partners = s.battlers[2].moves[want.slots[2] % 4];
			const bool partnerCalls = partners < d->moves.size() && d->moves[partners].effect == Effect::Metronome;
			TurnInput input{.player = {Choice{want.slots[0], want.targets[0]},
			                           multi ? Choice{} : Choice{want.slots[2], want.targets[2]}}};
			if (passes && k == 0) {
				input.player[0].passTo = input.player[1].passTo = 2;
			}
			const bool laid = r.name.contains("rocks") || r.name.contains("layer") || r.name.contains("wall");  // in the first turn, the switch in the second
			if (k == (laid ? 1u : 0u) && r.name.starts_with("pair-swap-")) {
				// The third member, and the fourth in the `both` cases, as they came in: whole, their stages neutral;
				// they do not act in the turn.
				const bool both = r.name.contains("both"), second = r.name.contains("second");
				for (const std::size_t place : {std::size_t{0}, std::size_t{1}}) {
					if (!both && second != (place == 1)) {
						continue;
					}
					Battler in = want.battlers[2 * place];
					in.hp = in.maxHp;
					in.status = 0;
					in.stages.fill(kNeutralStage);
					input.swaps[place] = in;
					++swaps;
				}
			}
			if (r.name.starts_with("pair-item-")) {
				// A Potion by each battler the record names (battle-doubles.md, Items from the bag). In the first turn for its
				// user, or for battler 2 by 0 in `other`; later the recorder's A repeats the bag, on the first member.
				constexpr std::uint16_t kPotionHeals = 20;
				for (const std::uint8_t b : want.used) {
					const std::size_t to = k > 0 ? 0 : r.name.contains("other") ? 1 : b / 2u;
					input.uses[b / 2u] = true;
					Treated treated = input.treatedAt[to].value_or(Treated{.battler = s.battlers[2 * to], .mist = s.mist[0]});
					treated.battler.hp = std::min<std::uint16_t>(treated.battler.maxHp, static_cast<std::uint16_t>(treated.battler.hp + kPotionHeals));
					input.treatedAt[to] = treated;
					++items;
				}
			}
			if (k >= 1 && r.name.starts_with("wild-ball-")) {
				// A ball at the last wild one, in every turn after the first where the record throws one.
				if (want.shakes > 0) {
					input.ball = r.name.contains("-1-") ? std::uint16_t{1} : std::uint16_t{4};
					input.throwAt.foe = s.battlers[1].hp > 0 ? 1 : 3;
					++items;
				}
			}
			auto t = step(s, input, *d);
			carried = s;
			++played;
			if (!t) {
				++refused;
				std::printf("battle_doubles_test: %s turn %zu refused: %s\n", r.name.c_str(), k + 1,
				            t.error().message.c_str());
				continue;
			}
			bool ok = true;
			std::string why;
			if (input.ball && *input.ball != 1) {
				// Every draw but a failed last one is a shake; a Master Ball catches whatever they are.
				const std::uint32_t shakes = t->thrown ? t->thrown->shakes + (t->thrown->shakes < 4 ? 1u : 0u) : 0u;
				if (shakes != want.shakes) {
					ok = false;
					const Battler &foe = s.battlers[input.throwAt.foe];
					why += std::format(" {} shake draws for {} (species {}, hp {}/{}, status {}, caught {});", shakes, want.shakes, foe.species,
					                   foe.hp, foe.maxHp, foe.status, t->thrown && t->thrown->caught);
				}
			}
			if (input.swaps[0] && input.swaps[1]) {
				std::vector<std::uint8_t> order = want.passed;
				std::erase_if(order, [](std::uint8_t b) { return b % 2 == 1; });
				++ordered;
				if (t->switchOrder != order) {
					ok = false;
					why += std::format(" battler {} switched first;", t->switchOrder.empty() ? 9 : t->switchOrder[0]);
				}
			}
			// A player battler down after the turn and standing in the record was replaced; the member is the record's.
			// The harness records no multi battle turn after a replacement (open item O106): the member is not in the record.
			// With both down the second waits after the first.
			const bool unrecorded = s.replacing != 4 && k + 1 == r.turns.size() && want.battlers[s.replacing].hp == 0;
			unrecordedReplacements += unrecorded;
			while (ok && s.replacing != 4 && !unrecorded) {
				++replacements;
				reserves -= 1;
				// The harness's third member comes in at full HP (battle_doubles.py): before what lies there, it
				// had all.
				Battler member = want.battlers[s.replacing];
				if (s.rocks[s.replacing % kSides] || s.spikes[s.replacing % kSides] != 0) {
					member.hp = member.maxHp;
				}
				if (auto in = replace(s, s.replacing, member, *d); !in) {
					ok = false;
					why += " replacement refused: " + in.error().message + ";";
				}
			}
			// Beside a ball the game notes battler 0 for a move at both, which hits both all the same.
			const auto spreadAtBall = [&](std::uint8_t e) {
				return input.ball && d->moves[s.battlers[e].moves[want.slots[e] % 4]].target == raw(Target::BothFoes);
			};
			for (std::uint8_t e : {std::uint8_t{1}, std::uint8_t{3}}) {
				if (was[e] > 0 && t->trainerItem[e] == 0 && !t->switchedIn[e]) {
					++choices;
					// a battler that struggles keeps the word's first slot
					const std::uint8_t slot = t->enemy[e / 2].slot == kStruggleSlot ? std::uint8_t{0} : t->enemy[e / 2].slot;
					if (slot != want.slots[e] || (!locked[e] && !spreadAtBall(e) && t->enemy[e / 2].target != want.targets[e])) {
						ok = false;
						why += std::format(" enemy {} chose {}>{} for {}>{};", e, t->enemy[e / 2].slot,
						                   t->enemy[e / 2].target, want.slots[e], want.targets[e]);
					}
				}
			}
			const bool beaten = s.battlers[0].hp == 0 && (multi || s.battlers[2].hp == 0);
			if (out && s.over) {
				// The draws up to the end, who won by the money, and what the player's battlers have left. The draws after
				// a hit that ends the battle are not measured, so only a fall at the turn's end compares them.
				const bool atEnd = !t->ends.empty() && t->ends.back().hp == 0;
				pt::sim::Lcg end{want.rng};
				for (std::uint32_t i = 0; i < want.drawn; ++i)
					end.next();
				if (atEnd && s.rng.state != end.state) {
					ok = false;
					why += std::format(" generator {:08x} for {:08x} after the end;", s.rng.state, end.state);
				}
				if (r.money.size() == 2 && beaten != (r.money[1] < r.money[0])) {
					ok = false;
					why += std::format(" {} for {};", beaten ? "lost" : "won", beaten ? "won" : "lost");
				}
				for (std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}})
					if (r.left[b] && *r.left[b] != s.battlers[b].hp) {
						ok = false;
						why += std::format(" battler {} left {} HP for {};", b, s.battlers[b].hp, *r.left[b]);
					}
			}
			if (!wild && s.over && !beaten && r.money.size() == 2) {
				// A win pays both foes' prizes (battle-doubles.md, Multi battles), or the one trainer's twice (battle.md, Prize money).
				constexpr std::uint16_t kOne = 368;
				auto one = prize(two ? foes[0] : kOne, *d), other = two ? prize(foes[1], *d) : Result<std::uint32_t>{0u};
				const std::uint32_t pays = one && other ? (*one + *other) * prizeTimes(s, two) : 0;
				if (r.money[1] - r.money[0] != pays) {
					ok = false;
					why += std::format(" prize {} for {};", pays, r.money[1] - r.money[0]);
				}
			}
			if (multi && was[2] > 0 && !t->switchedIn[2]) {
				++choices;
				if (partnerCalls && t->partner) {
					const auto called = std::ranges::find_if(t->actions, [&](const Action &a) {
						return a.battler == 2 && a.move != partners;
					});
					t->partner->target = called != t->actions.end() ? called->target : t->partner->target;
				}
				if (!t->partner || t->partner->slot != want.slots[2] || t->partner->target != want.targets[2]) {
					ok = false;
					why += std::format(" partner chose {}>{} for {}>{};", t->partner ? t->partner->slot : 9,
					                   t->partner ? t->partner->target : 9, want.slots[2], want.targets[2]);
				}
			}
			// After the battle the record's battlers are memory the game has freed: only that it ended is compared.
			if (s.over && k + 1 < r.turns.size()) {
				ok = false;
				why += " over before the record's last turn;";
			}
			for (std::uint8_t b = 0; b < 4 && !s.over; ++b) {
				// The game keeps a Lock-On's turns in bits 3-4 of the target's move-effect word; the engine keeps
				// them in `locked` (battle-moves.md, Lock-On).
				Battler got = s.battlers[b];
				got.moveEffects |= std::uint32_t{s.locked[b]} << kLockMarkShift;
				const Battler &end = want.battlers[b];
				if (!(got == end)) {
					ok = false;
					why += std::format(" battler {}:{};", b, fields(got, end));
				}
			}
			for (std::uint8_t b = 0; b < 4; ++b)
				faints += was[b] > 0 && s.battlers[b].hp == 0;
			for (const auto &g : t->gains)
				levels += g.gain.levels;
			if (!s.over && k + 1 < r.turns.size() && s.rng.state != r.turns[k + 1].rng) {
				ok = false;
				why += std::format(" generator {:08x} for {:08x};", s.rng.state, r.turns[k + 1].rng);
			}
			for (const Action &a : t->actions) {
				retargets += a.move == 33 && a.target != want.targets[a.battler];
				spread += a.move != 33;
				misses += !a.hit;
				criticals += a.critical;
				paralyses += a.paralysedTarget;
				confused += a.confusedTarget;
				drains += a.drained > 0;
				statuses += a.statusTarget;
				drops += a.lowered;
				bides += a.move == 117 && a.damage > 0;
				inflicted += a.inflicted;
				strikes += a.strikes;
			}
			for (std::uint16_t lost : t->residual)
				residuals += lost > 0;
			for (std::uint16_t lost : t->squeezed)
				squeezes += lost > 0;
			for (bool f : t->fullyParalysed)
				fullyParalysed += f;
			for (bool h : t->hurtItself)
				hurt += h;
			for (bool f : t->flinched)
				flinches += f;
			for (bool z : t->slept)
				slept += z;
			for (bool z : t->frozen)
				frozen += z;
			same += ok;
			if (!ok)
				std::printf("battle_doubles_test: %s turn %zu differs:%s\n", r.name.c_str(), k + 1, why.c_str());
		}
	}
	std::printf("battle_doubles_test: %zu recorded choices without a turn\n", unfinished);
	std::printf("battle_doubles_test: %zu of %zu recorded turns the same, %zu refused; %zu levels gained, "
	            "%zu enemy choices, %zu "
	            "retargets, %zu spread hits, %zu misses, %zu critical hits, %zu faints, %zu turns with a battler down, "
	            "%zu replacements (%zu not recorded), %zu switches (%zu turns with the order of two), %zu items, %zu kParalysed, %zu fully kParalysed, %zu confused, %zu hurt in confusion, %zu drains, %zu flinch chances passed, %zu kBurned or kPoisoned, %zu losses to poison or a burn, %zu to a hold, %zu stat drops by chance, %zu Bide releases, %zu put to sleep, kParalysed or confused by a status move, %zu strikes of multi-hit moves, %zu turns asleep, %zu turns frozen\n",
	            same, played, refused, levels, choices, retargets, spread, misses, criticals, faints, threes,
	            replacements, unrecordedReplacements, swaps, ordered, items, paralyses, fullyParalysed, confused, hurt, drains, flinches, statuses, residuals, squeezes, drops, bides, inflicted, strikes, slept, frozen);
	PT_CHECK(played > 0 && same == played);
}

// With PT_ROM: what each trainer of battle kind 2 uses that a double battle does not play (battle-doubles.md,
// Double battles: the ROM's trainers).
// With PT_ROM and PT_BATTLE_OPENINGS set (tools/harness/battle_openings.py writes the file), each recorded opening of a
// battle is played from the same battlers and generator: its generator, stages, abilities and weather after it.
void gamesOpenings() {
	const char *rom = std::getenv("PT_ROM"), *path = std::getenv("PT_BATTLE_OPENINGS");
	if (rom == nullptr || path == nullptr) {
		return;
	}
	auto image = rom::Image::load(rom);
	PT_CHECK(image.has_value());
	auto data = image ? readData(*image) : std::unexpected(image.error());
	std::ifstream file(path);
	PT_CHECK(data.has_value() && pt::test::recordFormat(file, "format battle_openings 1", path));
	if (!data) {
		return;
	}
	std::string line, name;
	BattleState s;
	std::uint32_t expected = 0;
	int same = 0, differ = 0;
	bool matches = true;
	while (std::getline(file, line)) {
		std::istringstream in(line);
		std::string word;
		in >> word;
		std::size_t b = 0;
		Battler after;
		if (word == "opening") {
			in >> name;
			s = {.kind = Kind::Trainer, .count = std::uint8_t(name.starts_with("single-") ? 2 : 4), .rng = {}};
		} else if (word == "battler") {
			PT_CHECK(in >> b && b < 4 && readBattler(in, s.battlers[b]));
		} else if (word == "rng") {
			in >> std::hex >> s.rng.state >> expected;
			openBattle(s, *data);
			matches = s.rng.state == expected;
		} else if (word == "end") {
			PT_CHECK(in >> b && b < 4 && readBattler(in, after));
			matches = matches && s.battlers[b].stages == after.stages && s.battlers[b].ability == after.ability;
		} else if (word == "weather") {
			std::uint32_t weather = 0;
			in >> weather;
			// two bits a weather: one for a move's, one for an ability's (battle-moves-3.md, Sandstorm; Rain Dance)
			const Weather up = (weather & 0x03) != 0   ? Weather::Rain
			                   : (weather & 0x0C) != 0 ? Weather::Sand
			                   : (weather & 0x30) != 0 ? Weather::Sun
			                   : (weather & 0xC0) != 0 ? Weather::Hail
			                                           : Weather::None;
			matches = matches && up == s.weather;
			if (matches) {
				++same;
			} else {
				++differ;
				std::printf("battle_doubles_test: opening %s differs: rng %08x for %08x\n", name.c_str(), s.rng.state, expected);
			}
		}
	}
	std::printf("battle_doubles_test: openings: %d the same, %d differ\n", same, differ);
	PT_CHECK(differ == 0 && same > 0);
}

void trainersSurvey() {
	const char *rom = std::getenv("PT_ROM");
	if (rom == nullptr)
		return;
	auto image = rom::Image::load(rom);
	auto d = image ? readData(*image) : Result<Data>(std::unexpected(Error{"no ROM"}));
	PT_CHECK(d.has_value());
	if (!d)
		return;
	std::map<std::string, int> blockers;
	int doubles = 0, playable = 0;
	for (std::uint16_t t = 1; t < d->trainers.size(); ++t) {
		if (d->trainers[t].battleKind != 2)
			continue;
		++doubles;
		auto party = trainerParty(t, *d);
		std::set<std::string> why;
		if (!party) {
			why.insert(party.error().message);
		} else {
			if (party->size() != 2)
				why.insert("not two Pokémon");
			for (const Battler &b : *party) {
				for (std::uint16_t m : b.moves) {
					if (m == 0)
						continue;
					if (auto ok = played(m, *d); !ok)
						why.insert(std::format("effect {}", d->moves[m].effect));
				}
				if (b.item != 0)
					why.insert("a held item");
			}
			if (why.empty()) {  // the AI's first choices, against two plain stand-ins
				BattleState st{.kind = Kind::Trainer, .count = 4};
				st.battlers = {fighter(9), (*party)[0], fighter(9), (*party)[1]};
				st.aiFlags = d->trainers[t].aiFlags;
				noteSpeeds(st);  // the sorts as the battle opens
				for (std::uint8_t e : {std::uint8_t{1}, std::uint8_t{3}}) {
					if (auto c = chooseEnemy(st, e, *d); !c)
						why.insert(c.error().message);
				}
			}
		}
		for (const std::string &w : why)
			++blockers[w];
		playable += why.empty();
		std::string list;
		for (const std::string &w : why)
			list += " " + w + ";";
		std::printf("battle_doubles_test: trainer %u flags %#x:%s\n", t, d->trainers[t].aiFlags,
		            why.empty() ? " plays" : list.c_str());
	}
	std::printf("battle_doubles_test: %d trainers of battle kind 2, %d with only what is played\n", doubles, playable);
	for (const auto &[w, n] : blockers)
		std::printf("battle_doubles_test:   %3d %s\n", n, w.c_str());
}
