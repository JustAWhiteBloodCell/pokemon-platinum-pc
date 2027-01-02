// Battles from the field: the player's choices in a battle, the Great Marsh's menu and a double battle's
// turn (battle.md, The engine's turn).

#include "sim/wild_internal.h"

#include <algorithm>
#include <format>
#include <span>

#include "formats/item.h"
#include "fs/tree.h"

namespace pt::sim::wild {
namespace {

constexpr const char *kLearnFirst = "wild: answer the question about the new move first";

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

// The battle's end: a Frontier facility's party set aside comes back as it was (frontier-scripts.md, The Frontier's
// battles).
void endBattle(State &next) {
	next.battle.reset();
	next.metIn.reset();
	next.trainer = 0;
	next.enemyMember = 0;
	next.participants = 0;
	next.shift = false;
	if (next.last == Outcome::Lost) {
		next.levelled = 0;
		next.learning.clear();
	}
	if (next.keptParty) {
		next.foughtParty = std::move(next.party);
		next.party = std::move(*next.keptParty);
		next.keptParty.reset();
		next.fighting = 0;
	}
}

// The held items of the foe's member in the battle and of those not yet sent out, and the turns so far, for who began a
// Frontier facility's battle.
void noteFoeItems(State &next, const battle::BattleState &b) {
	next.foughtTurns = b.turns;
	if (next.enemyMember < next.foughtFoeItems.size()) {
		next.foughtFoeItems[next.enemyMember] = b.battlers[1].item;
	}
	for (std::size_t k = 0; k < b.reserves; ++k) {
		if (b.reserveMember[k] < next.foughtFoeItems.size()) {
			next.foughtFoeItems[b.reserveMember[k]] = b.reserve[k].item;
		}
	}
}

// The species seen in the Pokédex, but not in a Frontier facility's battle (frontier-scripts.md, The Frontier's
// battles).
void seen(State &next, std::uint16_t species) {
	if (!next.keptParty) {
		markDex(next.dexSeen, species);
	}
}

// The trainer's `member` came in: a new foe to see, and only who stands now shares in it.
void meet(State &next, const battle::BattleState &b, std::uint8_t member) {
	next.enemyMember = member;
	seen(next, b.battlers[1].species);
	next.participants = static_cast<std::uint8_t>(1u << next.fighting);
}

// Who stands for each side after what the turn brought: the player's switch, whoever Roar or Baton Pass sent in, and the
// trainer's own switch. The foe `felled` by a move had no part of a member that came in after it (battle-moves.md,
// U-turn).
void follow(State &next, const battle::BattleState &b, const battle::Turn &turn, std::optional<std::uint8_t> switched,
            bool felled) {
	if (switched) {
		next.fighting = *switched;
		next.participants = static_cast<std::uint8_t>(next.participants | 1u << *switched);
	}
	if (turn.playerForcedIn) {
		if (const auto &fell = turn.gaveItself[0]; fell) {
			keep(next.party[next.fighting], *fell, knocked(b, next.fighting));  // Healing Wish's user
			next.party[next.fighting].friendship = fell->friendship;
		}
		// Roar or Baton Pass sent the player's member out: it keeps what it had, back on the bench.
		for (std::size_t i = 0; i < b.playerReserves; ++i) {
			if (b.playerBenchMember[i] == next.fighting) {
				keep(next.party[next.fighting], b.playerBench[i], knocked(b, next.fighting));
			}
		}
		next.fighting = *turn.playerForcedIn;
		if (!felled) {
			next.participants = static_cast<std::uint8_t>(next.participants | 1u << next.fighting);
		}
	}
	// The trainer's own switch, or one Roar forced (battle-moves.md, Roar and Whirlwind): a new foe to see and to share.
	if (const auto in = turn.enemySwitched ? turn.enemySwitched : turn.forcedIn; in) {
		meet(next, b, *in);
	}
}

// The fallen foe's experience to each member that takes a part, as the party stands (battle.md, Experience).
Result<void> shareFoe(State &next, const battle::BattleState &b, battle::Turn &turn, const World &world) {
	if (next.keptParty) {
		return {};  // a Frontier facility's battle gives none (frontier-scripts.md, The Frontier's battles)
	}
	const auto wasOut = [&](std::size_t m) { return (unsigned{next.participants} >> m & 1u) != 0; };
	battle::GainTerms terms{.out = 0, .place = b.place};
	for (std::size_t m = 0; m < next.party.size(); ++m) {
		const battle::Battler &p = next.party[m];
		const bool holds = battle::holdOf(p.item, world.battle) == battle::HoldEffect::ExpShare;
		terms.out = static_cast<std::uint8_t>(terms.out + (p.hp > 0 && wasOut(m) ? 1 : 0));
		terms.holders = static_cast<std::uint8_t>(terms.holders + (p.hp > 0 && holds ? 1 : 0));
	}
	for (std::size_t m = 0; m < next.party.size(); ++m) {
		battle::Battler &p = next.party[m];
		if (!battle::gains(p, wasOut(m), world.battle)) {
			continue;
		}
		terms.wasOut = wasOut(m);
		terms.traded = p.trainerId != next.trainerId;
		auto gained = battle::gain(p, b.battlers[1], b.kind, world.battle, terms);
		if (!gained) {
			return std::unexpected(gained.error());
		}
		if (m == next.fighting) {
			turn.gain = *gained;
		}
		if (gained->levels > 0) {
			next.levelled = static_cast<std::uint8_t>(next.levelled | 1u << m);
		}
		asksFor(next, static_cast<std::uint8_t>(m), *gained);
		turn.gains.push_back({.gain = std::move(*gained), .member = static_cast<std::uint8_t>(m)});
	}
	return {};
}

// What a level brought the fighter's entry, to the fighter still in the battle: its level, HP and stats, and the moves it
// learnt; its status, stages and conditions stay.
void rise(battle::Battler &fighter, const battle::Battler &entry, const battle::Gain &gain) {
	battle::Battler raised = gain.levels > 0 ? entry : fighter;
	raised.experience = entry.experience;
	raised.effort = entry.effort;
	raised.stages = fighter.stages;
	raised.item = fighter.item;
	raised.status = fighter.status;
	raised.condition = fighter.condition;
	raised.moveEffects = fighter.moveEffects;
	raised.counters = fighter.counters;
	raised.types = fighter.types;
	raised.ability = fighter.ability;
	raised.kindled = fighter.kindled;
	fighter = raised;
}

}  // namespace

// The Great Marsh's menu (battle.md, The Great Marsh's battle): Ball, Bait, Mud and Run, each the turn's only
// action; the battle ends with a catch (a Safari Ball's), a run, the wild Pokémon's flight or the last ball's
// miss.
using MarshItem = std::pair<Choice::Kind, battle::MarshAction>;
constexpr std::array<MarshItem, 4> kMarshMenu{{
	{Choice::Kind::Ball, battle::MarshAction::Ball},
	{Choice::Kind::Bait, battle::MarshAction::Bait},
	{Choice::Kind::Mud, battle::MarshAction::Mud},
	{Choice::Kind::Run, battle::MarshAction::Run},
}};

Result<battle::Turn> chooseMarsh(State &state, const World &world, const Choice &choice) {
	const auto *item = std::ranges::find(kMarshMenu, choice.kind, &MarshItem::first);
	if (item == kMarshMenu.end()) {
		return fail("wild: the Great Marsh's battle takes only a ball, bait, mud or a run");
	}
	State next = state;
	battle::BattleState b = *next.battle;
	auto turn = battle::step(b, battle::TurnInput{.marsh = item->second}, world.battle);
	if (!turn) {
		return std::unexpected(turn.error());
	}
	if (!b.over) {
		next.battle = std::move(b);
		state = std::move(next);
		return turn;
	}
	if (b.caught) {
		if (auto r = catchInto(next, world, b.battlers[1], battle::kSafariBall); !r) {
			return std::unexpected(r.error());
		}
	}
	// A flight and the last ball's miss end it as a run; Turn::marsh says which.
	next.last = b.caught ? Outcome::Caught : Outcome::Ran;
	next.battle.reset();
	state = std::move(next);
	return turn;
}

Result<battle::Turn> choose(State &state, const World &world, const Choice &choice) {
	if (!state.battle) {
		return fail("wild: no battle is on");
	}
	if (state.battle->marsh) {
		return chooseMarsh(state, world, choice);
	}
	if (moveWaiting(state, world.battle)) {
		return fail(kLearnFirst);
	}
	if (state.switchOffered) {
		return fail("wild: answer the question whether to switch first");
	}
	if (state.keptParty && choice.kind == Choice::Kind::Item) {
		return fail("wild: no bag in a Frontier facility's battle");
	}
	if (state.keptParty && choice.kind == Choice::Kind::Run) {
		// RUN forfeits a Frontier facility's battle, which counts as a loss (frontier-scripts.md, The Frontier's
		// battles).
		State next = state;
		next.last = Outcome::Lost;
		endBattle(next);
		state = std::move(next);
		return battle::Turn{};
	}
	const bool ball = choice.kind == Choice::Kind::Item && choice.item >= battle::kMasterBall &&
	                  choice.item <= battle::kLastBall;
	if (choice.kind == Choice::Kind::Item) {
		if (auto r = usable(state, world, choice.item, ball ? std::nullopt : std::optional{choice.member}); !r) {
			return std::unexpected(r.error());
		}
	}
	State next = state;
	battle::BattleState b = *next.battle;
	std::optional<battle::Battler> newcomer;
	std::optional<std::uint16_t> thrown, heal;
	std::optional<battle::Treated> treated;
	std::uint16_t healedNow = 0;
	if (choice.kind == Choice::Kind::Item) {
		if (auto r = bag::take(next.bag, world.itemPockets, choice.item, 1); !r) {
			return std::unexpected(r.error());
		}
		if (ball) {
			thrown = choice.item;
		} else {
			// Done as it is chosen (battle.md, Healing items): the entry now, the fighter once the enemy has chosen.
			auto done = treat(next, world, choice);
			if (!done) {
				return std::unexpected(done.error());
			}
			next.party[choice.member] = done->member;
			if (done->battle) {
				treated = battle::Treated{done->battle->battlers[0], done->battle->mist[0], choice.item};
			}
			healedNow = done->hp;
			heal = 0;
		}
	}
	if (choice.kind == Choice::Kind::Switch) {
		if (choice.member >= next.party.size() || choice.member == next.fighting || !battle::able(next.party[choice.member])) {
			return fail(std::format("wild: party member {} cannot be sent in", choice.member));
		}
		auto in = joining(next, b, choice.member, world);
		if (!in) {
			return std::unexpected(in.error());
		}
		newcomer = std::move(*in);
	}
	if (waiting(next)) {
		if (!newcomer) {
			return fail("wild: the fighter fainted: send another in first (running instead is not played, O44)");
		}
		if (auto r = battle::sendIn(b, *newcomer, world.battle); !r) {
			return std::unexpected(r.error());
		}
		next.fighting = choice.member;
		next.participants = static_cast<std::uint8_t>(next.participants | 1u << choice.member);
		next.battle = std::move(b);
		state = std::move(next);
		return battle::Turn{};
	}
	if (newcomer) {
		keep(next.party[next.fighting], b.battlers[0], knocked(b, next.fighting));
	}
	if (auto r = seatBench(next, b, world, std::array{next.fighting}); !r) {
		return std::unexpected(r.error());
	}
	const std::optional<std::uint8_t> switched = newcomer ? std::optional{choice.member} : std::nullopt;
	// Set once a foe that fell at the turn's end has given its experience, before the steps after it.
	std::optional<State> shared;
	// The same once a foe has fallen by its own Healing Wish; who came in for it may fall too (battle-moves-4.md, Healing Wish).
	std::optional<State> wished;
	const auto foeFell = [&](battle::BattleState &now, battle::Turn &soFar) -> Result<void> {
		const bool wishing = soFar.gaveItself[1] && !soFar.forcedIn;
		State risen = soFar.gaveItself[1] && !wishing && wished ? *wished : next;
		// With no step of the turn's end yet the foe fell to a move, U-turn's among them: then who came in has no part.
		follow(risen, now, soFar, switched, soFar.ends.empty());
		battle::Battler &entry = risen.party[risen.fighting];
		keep(entry, now.battlers[0], knocked(now, risen.fighting));
		if (auto r = shareFoe(risen, now, soFar, world); !r) {
			return r;
		}
		if (soFar.gain) {
			rise(now.battlers[0], entry, *soFar.gain);
		}
		(wishing ? wished : shared) = std::move(risen);
		return {};
	};
	auto turn = battle::step(
		b, battle::TurnInput{.player = {battle::Choice{.slot = choice.slot, .passTo = choice.passTo}},
		                  .enemySlot = choice.enemySlot,
		                  .run = choice.kind == Choice::Kind::Run,
		                  .switchTo = newcomer,
		                  .ball = thrown,
		                  .heal = heal,
		                  .treated = treated,
		                  .throwAt = {choice.hour, dexHas(next.dexCaught, b.battlers[1].species)},
		                  .foeFell = foeFell},
		world.battle);
	if (!turn) {
		return std::unexpected(turn.error());
	}
	// A turn played again may have lost the fall that shared (play_on.h).
	if (std::ranges::none_of(turn->ends, [](const auto &e) { return e.kind == battle::Turn::EndStep::Kind::Gains; })) {
		shared.reset();
	}
	if (shared) {
		next = *shared;
		if (turn->enemySwitched && next.enemyMember != *turn->enemySwitched) {
			meet(next, b, *turn->enemySwitched);  // it came in for one felled as it left
		}
	} else {
		if (wished && turn->gaveItself[1]) {
			next = *wished;
		}
		follow(next, b, *turn, switched, b.battlers[1].hp == 0);
	}
	if (switched && turn->leftWith[0]) {
		next.party[state.fighting].hp = *turn->leftWith[0];
	}
	if (const auto after = turn->faintFriendship[0]; after) {
		next.party[turn->leftWith[0] == 0 ? state.fighting : next.fighting].friendship = *after;
	}
	if (heal && *heal == 0) {
		turn->healed = healedNow;
	}
	if (!b.over) {
		next.battle = std::move(b);
		state = std::move(next);
		return turn;
	}
	if (next.keptParty) {
		noteFoeItems(next, b);
	}
	const battle::Battler &out = b.battlers[0];
	battle::Battler &entry = next.party[next.fighting];
	entry.hp = out.hp;
	entry.pp = out.pp;
	entry.status = battle::statusKept(out);
	entry.item = knocked(b, next.fighting) ? entry.item : out.item;
	if (b.ran) {
		next.last = Outcome::Ran;
	} else if (b.caught) {
		if (auto r = catchInto(next, world, b.battlers[1], thrown.value_or(0)); !r) {
			return std::unexpected(r.error());
		}
		next.last = Outcome::Caught;
	} else if (out.hp == 0 && (b.battlers[1].hp != 0 || !lead(next))) {
		// With both down and nobody left it is lost (battle.md, A faint at the turn's end).
		if (lead(next)) {
			next.battle = std::move(b);  // waiting for the player to send another in
			state = std::move(next);
			return turn;
		}
		next.last = Outcome::Lost;
		if (!next.keptParty) {
			turn->moneyLost = battle::moneyLost(next.party, next.badges, next.money, world.battle);
			next.money -= turn->moneyLost;
		}
	} else {
		if (!shared) {
			if (auto r = shareFoe(next, b, *turn, world); !r) {
				return std::unexpected(r.error());
			}
		}
		bool stands = false;
		while (next.trainer != 0 && b.reserves > 0 && !stands) {
			// The fighter as its gains left it, the battle's stages kept (battle.md, Fainting).
			auto fighter = joining(next, b, next.fighting, world);
			if (!fighter) {
				return std::unexpected(fighter.error());
			}
			// The trainer's pick reads the fighter as it rose (battle.md, The trainer's next Pokémon).
			fighter->stages = b.battlers[0].stages;
			b.battlers[0] = *fighter;
			auto member = battle::sendInNext(b, world.battle);
			if (!member) {
				return std::unexpected(member.error());
			}
			next.enemyMember = *member;
			seen(next, b.battlers[1].species);
			next.participants = static_cast<std::uint8_t>(1u << next.fighting);
			stands = b.battlers[1].hp > 0;
			if (!stands) {  // it fell to Spikes or the rocks, and the next comes (battle-moves-3.md, Onto what lies on a side)
				battle::Battler as = b.battlers[1];
				as.hp = static_cast<std::uint16_t>(b.arrivals[1].rocks + b.arrivals[1].pricked);
				turn->fallen.push_back({.member = *member, .as = as, .pricked = b.arrivals[1].pricked, .gains = turn->gains.size()});
				if (auto r = shareFoe(next, b, *turn, world); !r) {
					return std::unexpected(r.error());
				}
				continue;
			}
			bool another = false;
			for (std::size_t m = 0; m < next.party.size(); ++m) {
				another = another || (m != next.fighting && battle::able(next.party[m]));
			}
			next.switchOffered = next.shift && another && out.hp > 0;
			next.battle = std::move(b);
			state = std::move(next);
			return turn;
		}
		if (next.trainer != 0 && !next.keptParty) {
			auto paid = battle::prize(next.trainer, world.battle);
			if (!paid) {
				return std::unexpected(paid.error());
			}
			constexpr std::uint32_t moneyLimit = 999999;
			turn->prize = *paid * battle::prizeTimes(b, false);
			next.money = std::min(moneyLimit, next.money + turn->prize);
		}
		if (!next.keptParty) {  // not seen in a Frontier facility's battle
			battle::findItems(next.party, b.rng, world.battle);
		}
		next.last = Outcome::Won;
	}
	if (next.metIn && next.last != Outcome::Lost) {
		const battle::Battler &foe = b.battlers[1];
		roamers::battleOver(next.roamers, foe, b.caught || foe.hp == 0, *next.metIn, world.roamerWays, next.field);
	}
	radarAfter(next);
	endBattle(next);
	state = std::move(next);
	return turn;
}

Result<void> answer(State &state, const World &world, std::optional<std::uint8_t> member) {
	if (!state.switchOffered || !state.battle) {
		return fail("wild: no question whether to switch is waiting");
	}
	if (moveWaiting(state, world.battle)) {
		return fail(kLearnFirst);
	}
	State next = state;
	next.switchOffered = false;
	if (member) {
		if (*member >= next.party.size() || *member == next.fighting || !battle::able(next.party[*member])) {
			return fail(std::format("wild: party member {} cannot be sent in", *member));
		}
		auto in = joining(next, *next.battle, *member, world);
		if (!in) {
			return std::unexpected(in.error());
		}
		battle::Battler &out = next.party[next.fighting];
		out.hp = next.battle->battlers[0].hp;
		out.pp = next.battle->battlers[0].pp;
		out.status = battle::statusKept(next.battle->battlers[0]);
		out.item = knocked(*next.battle, next.fighting) ? out.item : next.battle->battlers[0].item;
		if (auto r = battle::shiftIn(*next.battle, *in, world.battle); !r) {
			return std::unexpected(r.error());
		}
		next.fighting = *member;
		next.participants = static_cast<std::uint8_t>(next.participants | 1u << *member);
	}
	state = std::move(next);
	return {};
}

// A double battle's battler back into its party entry.
void giveBack(battle::Battler &entry, const battle::Battler &out, bool back) {
	entry.level = out.level;
	entry.attack = out.attack;
	entry.defence = out.defence;
	entry.speed = out.speed;
	entry.spAttack = out.spAttack;
	entry.spDefence = out.spDefence;
	entry.hp = out.hp;
	entry.maxHp = out.maxHp;
	for (std::size_t slot = 0; slot < entry.moves.size(); ++slot) {
		// a mimicked slot keeps the party's move (battle-moves.md, Mimic)
		if ((out.counters & battle::kMimickedFirst << slot) == 0) {
			entry.moves[slot] = out.moves[slot];
			entry.pp[slot] = out.pp[slot];
			entry.ppUps[slot] = out.ppUps[slot];
		}
	}
	entry.status = battle::statusKept(out);
	entry.item = back ? entry.item : out.item;
	entry.experience = out.experience;
	entry.effort = out.effort;
	// A fallen member's entry already took its faint's friendship (battle.md, Friendship).
	if (out.hp > 0) {
		entry.friendship = out.friendship;
	}
}

Result<void> replaceDouble(State &state, const World &world, std::uint8_t member) {
	if (!state.doubles || state.doubles->replacing == battle::kNoBattler) {
		return fail("wild: no battler waits for a member to come in");
	}
	if (moveWaiting(state, world.battle)) {
		return fail(kLearnFirst);
	}
	if (member >= state.party.size() || !battle::able(state.party[member]) || member == state.doublesMembers[0] ||
	    member == state.doublesMembers[1]) {
		return fail(std::format("wild: member {} cannot come in: out, fainted or not in the party", member));
	}
	auto fighter = joining(state, *state.doubles, member, world);
	if (!fighter) {
		return std::unexpected(fighter.error());
	}
	State next = state;
	const std::uint8_t b = next.doubles->replacing;
	giveBack(next.party[next.doublesMembers[b / 2]], next.doubles->battlers[b], knocked(*next.doubles, next.doublesMembers[b / 2]));
	if (auto in = battle::replace(*next.doubles, b, *fighter, world.battle); !in) {
		return std::unexpected(in.error());
	}
	next.doublesMembers[b / 2] = member;
	next.participants = static_cast<std::uint8_t>(next.participants | 1u << member);
	state = std::move(next);
	return {};
}

namespace {

// Whether party member `m` stands on the bench of a double battle with an Exp. Share.
bool sharesFromBench(const State &state, std::size_t m, const battle::Data &data) {
	const std::size_t players = state.doubles->multi ? 1 : 2;
	const battle::Battler &p = state.party[m];
	return !std::ranges::contains(std::span(state.doublesMembers).first(players), m) && p.hp > 0 &&
	       battle::holdOf(p.item, data) == battle::HoldEffect::ExpShare;
}

// The part of the turn's foes that the bench's holders take (battle.md, Items that change the experience). Its place
// among `turn`'s gains is by foe, after the battlers' own.
Result<void> shareWithBench(State &next, battle::Turn &turn, std::uint8_t place, const battle::Data &data) {
	const battle::Kind kind = next.doubles->kind;
	for (const battle::Turn::Shared &fallen : turn.shared) {
		for (std::size_t m = 0; m < next.party.size(); ++m) {
			battle::Battler &p = next.party[m];
			if (!sharesFromBench(next, m, data) || !battle::gains(p, false, data)) {
				continue;
			}
			auto gained = battle::gain(p, fallen.foe, kind, data,
									   {.out = fallen.out, .holders = fallen.holders, .wasOut = false,
										.traded = p.trainerId != next.trainerId, .place = place});
			if (!gained) {
				return std::unexpected(gained.error());
			}
			const auto member = static_cast<std::uint8_t>(m);
			if (gained->levels > 0) {
				next.levelled = static_cast<std::uint8_t>(next.levelled | 1u << m);
			}
			asksFor(next, member, *gained);
			turn.gains.push_back({.battler = battle::kNoBattler, .gain = std::move(*gained), .member = member});
		}
	}
	return {};
}

// The members that `input`'s choices put in a double battle's places: each into its place in `input`, and the one it
// relieves back into its party entry.
Result<void> swapMembers(State &next, battle::TurnInput &input, const World &world, std::size_t players) {
	const auto before = next.doublesMembers;
	for (std::size_t k = 0; k < players; ++k) {
		const std::optional<std::uint8_t> &member = input.player[k].switchTo;
		if (!member || next.doubles->battlers[2 * k].hp == 0) {
			continue;
		}
		const auto isOut = [&](const auto &places) { return std::ranges::contains(std::span(places).first(players), *member); };
		if (*member >= next.party.size() || !battle::able(next.party[*member]) || isOut(before) || isOut(next.doublesMembers)) {
			return fail(std::format("wild: member {} cannot come in: out, fainted or not in the party", *member));
		}
		auto fighter = joining(next, *next.doubles, *member, world);
		if (!fighter) {
			return std::unexpected(fighter.error());
		}
		input.swaps[k] = std::move(*fighter);
		giveBack(next.party[next.doublesMembers[k]], next.doubles->battlers[2 * k], knocked(*next.doubles, next.doublesMembers[k]));
		next.doublesMembers[k] = *member;
		next.participants = static_cast<std::uint8_t>(next.participants | 1u << *member);
	}
	return {};
}

// Who stands in the player's places of a double battle after the moves that bring a member in; whoever left is back in its
// party entry, as it left or as its Healing Wish felled it.
void followDouble(State &next, const battle::BattleState &after, const battle::Turn &turn, const std::array<std::uint8_t, 2> &before,
                  std::size_t players) {
	const auto was = next.doublesMembers;
	const std::array now{after.playerMember, after.partnerMember};
	for (std::size_t k = 0; k < players; ++k) {
		if (const auto &fell = turn.gaveItself[2 * k]; fell) {
			giveBack(next.party[was[k]], *fell, knocked(after, was[k]));
			next.party[was[k]].friendship = fell->friendship;
		}
		for (std::size_t i = 0; i < after.playerReserves; ++i) {
			if (after.playerBenchMember[i] != was[k]) {
				continue;
			}
			battle::Battler left = after.playerBench[i];
			left.counters = was[k] == before[k] ? next.doubles->battlers[2 * k].counters : 0;  // which slots Mimic filled
			giveBack(next.party[was[k]], left, knocked(after, was[k]));
		}
		next.doublesMembers[k] = now[k];
		next.participants = static_cast<std::uint8_t>(next.participants | 1u << now[k]);
	}
}

// The bag items that `input`'s choices use in a double battle, in the order chosen, out of the bag and on their members;
// the battlers they are for change once the foes have chosen (battle-doubles.md, Items from the bag). The HP each gave.
Result<std::array<std::optional<std::uint16_t>, 2>> useItems(State &next, battle::TurnInput &input, const World &world, std::size_t players) {
	std::array<std::optional<std::uint16_t>, 2> healed{};
	State after = next;
	for (std::size_t k = 0; k < players; ++k) {
		const auto &use = input.player[k].use;
		if (!use || next.doubles->battlers[2 * k].hp == 0) {
			continue;
		}
		const bool ball = use->item >= battle::kMasterBall && use->item <= battle::kLastBall;
		if (auto r = usable(after, world, use->item, ball ? std::nullopt : std::optional{use->member}); !r) {
			return std::unexpected(r.error());
		}
		if (auto r = bag::take(after.bag, world.itemPockets, use->item, 1); !r) {
			return std::unexpected(r.error());
		}
		if (ball) {
			const std::uint8_t foe = next.doubles->battlers[1].hp > 0 ? 1 : 3;
			input.ball = use->item;
			input.throwAt = {input.throwAt.hour, dexHas(next.dexCaught, next.doubles->battlers[foe].species), foe};
			continue;
		}
		auto done = treat(after, world, {.slot = use->moveSlot, .member = use->member, .item = use->item});
		if (!done) {
			return std::unexpected(done.error());
		}
		after.party[use->member] = done->member;
		if (done->battle) {
			after.doubles = *done->battle;
			auto &gave = healed[done->battler / 2u];
			gave = static_cast<std::uint16_t>(gave.value_or(0) + done->hp);
			input.treatedAt[done->battler / 2u] = battle::Treated{done->battle->battlers[done->battler], done->battle->mist[0], use->item};
		}
		input.uses[k] = true;
	}
	next.bag = after.bag;
	next.party = after.party;
	return healed;
}

}  // namespace

Result<battle::Turn> chooseDouble(State &state, const World &world,
                                           const std::array<battle::Choice, 2> &choices, std::uint8_t hour) {
	if (!state.doubles) {
		return fail("wild: no double battle is on");
	}
	if (moveWaiting(state, world.battle)) {
		return fail(kLearnFirst);
	}
	if (state.doubles->replacing != battle::kNoBattler) {
		return fail("wild: a member must come in before the next turn");
	}
	const std::size_t players = state.doubles->multi ? 1 : 2;  // a multi battle's battler 2 is the partner's
	for (std::size_t k = 0; k < players; ++k) {
		const auto b = static_cast<std::uint8_t>(2 * k);
		if (state.doubles->battlers[b].hp != 0 && !choices[k].switchTo && !choices[k].run && !choices[k].use) {
			if (auto ok = battle::aimed(*state.doubles, b, choices[k], world.battle); !ok) {
				return std::unexpected(ok.error());
			}
		}
	}
	State next = state;
	battle::BattleState d = *next.doubles;
	battle::TurnInput input{.player = choices, .run = choices[0].run, .throwAt = {.hour = hour}};
	if (auto swapped = swapMembers(next, input, world, players); !swapped) {
		return std::unexpected(swapped.error());
	}
	const auto healed = useItems(next, input, world, players);
	if (!healed) {
		return std::unexpected(healed.error());
	}
	for (std::size_t m = 0; m < next.party.size(); ++m) {
		input.benchHolders = static_cast<std::uint8_t>(input.benchHolders + (sharesFromBench(next, m, world.battle) ? 1 : 0));
	}
	if (auto seated = seatBench(next, d, world, std::span(next.doublesMembers).first(players)); !seated) {
		return std::unexpected(seated.error());
	}
	auto turn = battle::step(d, input, world.battle);
	if (!turn) {
		return std::unexpected(turn.error());
	}
	turn->used = *healed;
	followDouble(next, d, *turn, state.doublesMembers, players);
	for (std::size_t k = 0; k < players; ++k) {
		if (turn->leftWith[k]) {
			next.party[state.doublesMembers[k]].hp = *turn->leftWith[k];
		}
		if (const auto after = turn->faintFriendship[2 * k]; after) {
			next.party[next.doublesMembers[k]].friendship = *after;
		}
	}
	for (const battle::Turn::MemberGain &g : turn->gains) {
		if (g.gain.levels > 0) {
			next.levelled = static_cast<std::uint8_t>(next.levelled | 1u << g.member);
		}
		asksFor(next, g.member, g.gain);
	}
	if (auto shared = shareWithBench(next, *turn, d.place, world.battle); !shared) {
		return std::unexpected(shared.error());
	}
	// A foe sent in at the turn's end is seen (battle-doubles.md, Multi battles: a foe's replacement).
	for (const std::uint8_t foe : {std::uint8_t{1}, std::uint8_t{3}}) {
		if (d.battlers[foe].species != next.doubles->battlers[foe].species) {
			markDex(next.dexSeen, d.battlers[foe].species);
		}
	}
	if (!d.over) {
		next.doubles = std::move(d);
		state = std::move(next);
		return turn;
	}
	for (std::size_t k = 0; k < players; ++k) {
		giveBack(next.party[next.doublesMembers[k]], d.battlers[2 * k], knocked(d, next.doublesMembers[k]));
	}
	if (d.ran) {
		next.last = Outcome::Ran;
	} else if (d.caught) {
		if (auto r = catchInto(next, world, d.battlers[input.throwAt.foe], input.ball.value_or(0)); !r) {
			return std::unexpected(r.error());
		}
		next.last = Outcome::Caught;
	} else if (d.battlers[0].hp == 0 && (d.multi || d.battlers[2].hp == 0)) {
		next.last = Outcome::Lost;
		turn->moneyLost = battle::moneyLost(next.party, next.badges, next.money, world.battle);
		next.money -= turn->moneyLost;
		next.levelled = 0;
		next.learning.clear();
	} else {
		constexpr std::uint32_t moneyLimit = 999999;
		// A multi battle pays both trainers' prizes (battle-doubles.md, Multi battles).
		for (std::uint16_t paying : {next.trainer, next.secondTrainer}) {
			if (paying == 0) {
				continue;
			}
			auto paid = battle::prize(paying, world.battle);
			if (!paid) {
				return std::unexpected(paid.error());
			}
			const std::uint32_t pays = *paid * battle::prizeTimes(d, next.secondTrainer != 0);
			turn->prize += pays;
			next.money = std::min(moneyLimit, next.money + pays);
		}
		battle::findItems(next.party, d.rng, world.battle);
		next.last = Outcome::Won;
	}
	if (d.kind == battle::Kind::Wild && next.metIn && next.last != Outcome::Lost) {
		const battle::Battler &foe = d.battlers[1];
		roamers::battleOver(next.roamers, foe, d.caught || foe.hp == 0, *next.metIn, world.roamerWays, next.field);
	}
	radar::clear(next.radar);
	next.doubles.reset();
	next.doublesMembers = {};
	next.trainer = 0;
	next.secondTrainer = 0;
	next.partner = 0;
	next.participants = 0;
	state = std::move(next);
	return turn;
}

}  // namespace pt::sim::wild
