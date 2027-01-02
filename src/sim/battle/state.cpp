#include "sim/battle/state.h"

#include <algorithm>
#include <format>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

}  // namespace

namespace {

constexpr std::array<std::uint8_t, 4> kMagic{'P', 'T', 'B', 'S'};

}  // namespace

namespace {

constexpr std::uint32_t kVersion = 74;
// The byte for who fights beside whom: BattleState::multi, BattleState::twoTrainers, else 0.
constexpr std::uint8_t kMultiKind = 1, kTwoTrainersKind = 2;

}  // namespace

namespace {

void put(std::vector<std::uint8_t> &out, std::uint64_t v, int bytes) {
	for (int i = 0; i < bytes; ++i) {
		out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
	}
}

}  // namespace

namespace {

std::uint64_t get(std::span<const std::uint8_t> in, std::size_t &at, int bytes) {
	std::uint64_t v = 0;
	for (int i = 0; i < bytes; ++i) {
		v |= std::uint64_t{in[at++]} << (8 * i);
	}
	return v;
}

}  // namespace

namespace {

// FNV-1a: catches damage, not tampering.
std::uint32_t checksum(std::span<const std::uint8_t> bytes) {
	std::uint32_t h = 2166136261u;
	for (std::uint8_t b : bytes) {
		h = (h ^ b) * 16777619u;
	}
	return h;
}

}  // namespace

namespace {

constexpr std::size_t kSize = 1 + 4 + 4 + 1 + 1 + 4 * kBattlerBytes + 4 + 4 + 1 + 4 + 4 + 1 + 4 + 1 + 1 + 1 + 4 + 1 + 1 +
                              5 * (kBattlerBytes + 1) + 1 + 2 + 1 + 1 + 1 + 4 + 4 * 2 + 4 + 2 + 4 * 2 + 4 * 6 + 2 + 4 * 4 + 4 * 4 + 2 + 2 * 2 + 4 * 2 + 1 + 2 + 4 + 4 + 4 +
                              4 + 4 * 2 + 4 + 4 + 4 + 4 + 2 + 4 * 3 + 4 * 3 + 4 + 2 + 2 + 2 +
                              1 + 2 + 1 + 1 + 1 + 1 + 4 * 2 + 1 + 5 * (kBattlerBytes + 1) + 1 + 1 + 1 + 2 +
                              4 * 2 + 4 * 4 * 2 + 4 * 2 + 1 + 1 + 5 * (kBattlerBytes + 1) + 4 * 2 + 4 * 4 * 2 + 2 + 4 * 2 + 4 + 1 + 1 + 5 * (kBattlerBytes + 1) + 1 + 4 +
                              4 * 3 + 4 * 2 + 1 + 4 * 2 + 2 + 4 + 1 + 4 + 4 + 4 + 4 +
                              4 * 2 * 2 + 2 + 4 * (3 * 2 + 4);  // the last the arrivals

}  // namespace

void saveBattler(std::vector<std::uint8_t> &out, const Battler &b) {
	put(out, b.species, 2);
	out.insert(out.end(), b.types.begin(), b.types.end());
	put(out, b.level, 1);
	for (std::uint16_t v : {b.attack, b.defence, b.speed, b.spAttack, b.spDefence}) {
		put(out, v, 2);
	}
	put(out, b.hp, 2);
	put(out, b.maxHp, 2);
	for (std::uint16_t m : b.moves) {
		put(out, m, 2);
	}
	out.insert(out.end(), b.pp.begin(), b.pp.end());
	out.insert(out.end(), b.ppUps.begin(), b.ppUps.end());
	out.insert(out.end(), b.stages.begin(), b.stages.end());
	put(out, b.personality, 4);
	put(out, b.ivs, 4);
	put(out, b.item, 2);
	put(out, b.ability, 1);
	put(out, b.kindled ? 1 : 0, 1);
	for (std::uint32_t word : {b.status, b.condition, b.moveEffects, b.counters, std::uint32_t{b.called}, b.experience}) {
		put(out, word, 4);
	}
	out.insert(out.end(), b.effort.begin(), b.effort.end());
	put(out, b.trainerId, 4);
	for (std::uint16_t ch : b.nickname) {
		put(out, ch, 2);
	}
	put(out, b.friendship, 1);
	put(out, b.egg ? 1 : 0, 1);
	put(out, b.form, 1);
	put(out, b.ball, 1);
	put(out, b.eggPlace, 2);
}

Result<Battler> loadBattler(std::span<const std::uint8_t> bytes, std::size_t &at) {
	if (at > bytes.size() || bytes.size() - at < kBattlerBytes) {
		return fail("a battler is cut off");
	}
	Battler b;
	const auto byte = [&] { return static_cast<std::uint8_t>(get(bytes, at, 1)); };
	b.species = static_cast<std::uint16_t>(get(bytes, at, 2));
	std::ranges::generate(b.types, byte);
	b.level = static_cast<std::uint8_t>(get(bytes, at, 1));
	for (std::uint16_t *v : {&b.attack, &b.defence, &b.speed, &b.spAttack, &b.spDefence}) {
		*v = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	b.hp = static_cast<std::uint16_t>(get(bytes, at, 2));
	b.maxHp = static_cast<std::uint16_t>(get(bytes, at, 2));
	for (std::uint16_t &m : b.moves) {
		m = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	std::ranges::generate(b.pp, byte);
	for (std::uint8_t &ups : b.ppUps) {
		ups = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (ups > kPpUpsMost) {
			return fail("a battler has more than 3 PP Ups");
		}
	}
	for (std::uint8_t &st : b.stages) {
		st = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (st > kMaxStage) {
			return fail("a battler has a stage above 12");
		}
	}
	b.personality = static_cast<std::uint32_t>(get(bytes, at, 4));
	b.ivs = static_cast<std::uint32_t>(get(bytes, at, 4));
	b.item = static_cast<std::uint16_t>(get(bytes, at, 2));
	b.ability = byte();
	const std::uint8_t kindled = byte();
	b.kindled = kindled == 1;
	for (std::uint32_t *word : {&b.status, &b.condition, &b.moveEffects, &b.counters}) {
		*word = static_cast<std::uint32_t>(get(bytes, at, 4));
	}
	b.called = static_cast<std::uint16_t>(get(bytes, at, 4));
	b.experience = static_cast<std::uint32_t>(get(bytes, at, 4));
	std::ranges::generate(b.effort, byte);
	b.trainerId = static_cast<std::uint32_t>(get(bytes, at, 4));
	for (std::uint16_t &ch : b.nickname) {
		ch = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	b.friendship = static_cast<std::uint8_t>(get(bytes, at, 1));
	const auto egg = get(bytes, at, 1);
	if (egg > 1 || kindled > 1) {
		return fail("a battler's egg or Flash Fire byte is not 0 or 1");
	}
	b.egg = egg == 1;
	b.form = static_cast<std::uint8_t>(get(bytes, at, 1));
	if (b.form > kFormMost) {
		return fail("a battler's form is past 31");
	}
	b.ball = static_cast<std::uint8_t>(get(bytes, at, 1));
	b.eggPlace = static_cast<std::uint16_t>(get(bytes, at, 2));
	if (b.hp > b.maxHp) {
		return fail("a battler has more HP than its maximum");
	}
	return b;
}

std::vector<std::uint8_t> save(const BattleState &s) {
	std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
	out.reserve(kSize);
	put(out, kVersion, 4);
	put(out, static_cast<std::uint8_t>(s.kind), 1);
	put(out, s.count, 1);
	for (const Battler &b : s.battlers) {
		saveBattler(out, b);
	}
	put(out, s.rng.state, 4);
	put(out, s.aiFlags, 4);
	put(out, s.multi ? kMultiKind : s.twoTrainers ? kTwoTrainersKind : 0, 1);
	put(out, s.partnerFlags, 4);
	put(out, s.secondFlags, 4);
	put(out, s.criticals ? 1 : 0, 1);
	put(out, s.turns, 4);
	put(out, s.over ? 1 : 0, 1);
	put(out, s.ran ? 1 : 0, 1);
	put(out, s.caught ? 1 : 0, 1);
	put(out, s.playerId, 4);
	put(out, s.escapes, 1);
	put(out, s.reserves, 1);
	for (std::size_t i = 0; i < s.reserve.size(); ++i) {
		saveBattler(out, s.reserve[i]);
		put(out, s.reserveMember[i], 1);
	}
	put(out, s.enemyMember, 1);
	put(out, s.enemyParty, 1);
	for (std::size_t i = 0; i < s.playerBench.size(); ++i) {
		saveBattler(out, s.playerBench[i]);
		put(out, s.playerBenchMember[i], 1);
	}
	put(out, s.playerMember, 1);
	put(out, s.partnerMember, 1);
	put(out, s.playerParty, 1);
	put(out, s.lastMove, 2);
	put(out, s.lastMoveUnknown ? 1 : 0, 1);
	put(out, s.foeHpSeen, 2), put(out, s.coined ? 1 : 0, 1);
	put(out, s.playerReserves, 1);
	put(out, s.replacing, 1);
	for (std::uint8_t t : s.trapper) {
		put(out, t, 1);
	}
	for (std::uint16_t move : s.trapMove) {
		put(out, move, 2);
	}
	for (std::uint16_t v : s.stored) {
		put(out, v, 2);
	}
	for (std::uint8_t b : s.struckBy) {
		put(out, b, 1);
	}
	for (std::uint8_t v : s.chant) {
		put(out, v, 1);
	}
	for (std::size_t b = 0; b < s.locked.size(); ++b) {
		put(out, s.locked[b], 1);
		put(out, s.lockedBy[b], 1);
	}
	for (std::size_t b = 0; b < s.foreseen.size(); ++b) {
		put(out, s.foreseen[b], 1);
		put(out, s.foreseenBy[b], 1);
		put(out, s.foreseenMove[b], 2);
		put(out, s.foreseenDamage[b], 2);
	}
	for (bool side : s.foreseeing) {
		put(out, side ? 1 : 0, 1);
	}
	for (const auto *const words : {&s.arrived, &s.compared}) {
		std::ranges::for_each(*words, [&](std::uint32_t word) { put(out, word, 4); });
	}
	for (std::size_t i = 0; i < 2 * kDoubleCount; ++i) {
		put(out, i < kDoubleCount ? s.claw[i] : s.chosen[i - kDoubleCount], 2);
	}
	std::ranges::for_each(s.followed, [&](std::uint8_t user) { put(out, user, 1); });
	std::ranges::for_each(s.knocked, [&](std::uint8_t places) { put(out, places, 1); });
	for (const auto &side : s.screens) {
		for (std::uint8_t left : side) {
			put(out, left, 1);
		}
	}
	for (std::uint16_t move : s.used) {
		put(out, move, 2);
	}
	put(out, s.gravity, 1);
	for (std::uint8_t left : s.safeguard) {
		put(out, left, 1);
	}
	for (std::uint8_t uses : s.protects) {
		put(out, uses, 1);
	}
	for (std::uint8_t left : s.taunted) {
		put(out, left, 1);
	}
	for (std::uint8_t left : s.charged) {
		put(out, left, 1);
	}
	for (std::size_t b = 0; b < s.encored.size(); ++b) {
		put(out, s.encored[b], 2);
		put(out, s.encoreSlot[b], 1);
		put(out, s.encoreLeft[b], 1);
	}
	for (std::uint8_t target : s.aimedAt) {
		put(out, target, 1);
	}
	for (std::uint8_t left : s.rolls) {
		put(out, left, 1);
	}
	put(out, s.battleLast, 2);
	for (std::size_t b = 0; b < s.stockpile.size(); ++b) {
		put(out, s.stockpile[b], 1);
		put(out, s.piledDefence[b], 1);
		put(out, s.piledSpDefence[b], 1);
	}
	for (std::size_t b = 0; b < s.disabled.size(); ++b) {
		put(out, s.disabled[b], 2);
		put(out, s.disableLeft[b], 1);
	}
	for (std::uint8_t cuts : s.furyCuts) {
		put(out, cuts, 1);
	}
	for (std::uint8_t left : s.perish) {
		put(out, left, 1);
	}
	for (std::uint8_t left : s.tailwind) {
		put(out, left, 1);
	}
	put(out, static_cast<std::uint8_t>(s.weather), 1);
	put(out, s.weatherLeft, 1);
	for (bool side : s.rocks) {
		put(out, side ? 1 : 0, 1);
	}
	for (std::uint8_t layers : s.toxicSpikes) {
		put(out, layers, 1);
	}
	for (std::uint16_t item : s.usedItem) {
		put(out, item, 2);
	}
	for (const auto &moves : s.usedMoves) {
		for (std::uint16_t move : moves) {
			put(out, move, 2);
		}
	}
	put(out, s.marsh ? 1 : 0, 1);
	put(out, s.balls, 2);
	put(out, s.marshCatch, 1);
	put(out, s.marshFlee, 1);
	put(out, s.fleeing ? 1 : 0, 1);
	put(out, s.roamer ? 1 : 0, 1);
	for (std::uint16_t move : s.mirrored) {
		put(out, move, 2);
	}
	for (std::uint16_t item : s.trainerItems) {
		put(out, item, 2);
	}
	put(out, s.trainerItemCount, 1);
	for (std::uint16_t item : s.secondItems) {
		put(out, item, 2);
	}
	put(out, s.secondItemCount, 1);
	put(out, s.secondReserves, 1);
	for (std::size_t i = 0; i < s.secondReserve.size(); ++i) {
		saveBattler(out, s.secondReserve[i]);
		put(out, s.secondReserveMember[i], 1);
	}
	put(out, s.secondMember, 1);
	put(out, s.partnerReserves, 1);
	for (std::size_t i = 0; i < s.partnerReserve.size(); ++i) {
		saveBattler(out, s.partnerReserve[i]);
		put(out, s.partnerReserveMember[i], 1);
	}
	for (std::size_t b = 0; b < s.aimedLast.size(); ++b) {
		put(out, s.aimedLast[b], 2);
		put(out, s.aimedLastBy[b], 1);
	}
	for (std::size_t b = 0; b < s.aimedBy.size(); ++b) {
		put(out, s.aimedBy[b], 2);
		put(out, s.aimedType[b], 1);
	}
	for (const auto &moves : s.seen) {
		for (std::uint16_t move : moves) {
			put(out, move, 2);
		}
	}
	for (std::uint8_t ability : s.shownAbility) {
		put(out, ability, 1);
	}
	for (std::uint8_t ability : s.ownAbility) {
		put(out, ability, 1);
	}
	for (bool came : s.cameInTurn) {
		put(out, came ? 1 : 0, 1);
	}
	for (std::uint8_t battler : s.speedOrder) {
		put(out, battler, 1);
	}
	for (const Arrival &a : s.arrivals) {
		for (const std::uint16_t v : {a.species, a.rocks, a.told}) {
			put(out, v, 2);
		}
		for (const std::uint8_t v : {std::to_underlying(a.spikes), a.traced, a.tracedFrom, a.ability}) {
			put(out, v, 1);
		}
	}
	for (std::uint8_t left : s.mist) {
		put(out, left, 1);
	}
	for (std::uint16_t hp : s.substitute) {
		put(out, hp, 2);
	}
	for (std::uint8_t left : s.wish) {
		put(out, left, 1);
	}
	put(out, s.terrain, 1);
	put(out, s.place, 1);
	put(out, checksum(out), 4);
	return out;
}

namespace {

// A single battle's part of the state: escapes, the trainer's reserves, the last move.
Result<void> loadSingle(std::span<const std::uint8_t> bytes, std::size_t &at, BattleState &s, std::uint32_t &unknown) {
	s.escapes = static_cast<std::uint8_t>(get(bytes, at, 1));
	s.reserves = static_cast<std::uint8_t>(get(bytes, at, 1));
	for (std::size_t i = 0; i < s.reserve.size(); ++i) {
		auto read = loadBattler(bytes, at);
		if (!read) {
			return std::unexpected(read.error());
		}
		s.reserve[i] = *read;
		s.reserveMember[i] = static_cast<std::uint8_t>(get(bytes, at, 1));
	}
	s.enemyMember = static_cast<std::uint8_t>(get(bytes, at, 1));
	s.enemyParty = static_cast<std::uint8_t>(get(bytes, at, 1));
	for (std::size_t i = 0; i < s.playerBench.size(); ++i) {
		auto read = loadBattler(bytes, at);
		if (!read) {
			return std::unexpected(read.error());
		}
		s.playerBench[i] = *read;
		s.playerBenchMember[i] = static_cast<std::uint8_t>(get(bytes, at, 1));
	}
	s.playerMember = static_cast<std::uint8_t>(get(bytes, at, 1));
	s.partnerMember = static_cast<std::uint8_t>(get(bytes, at, 1));
	s.playerParty = static_cast<std::uint8_t>(get(bytes, at, 1));
	s.lastMove = static_cast<std::uint16_t>(get(bytes, at, 2));
	unknown = static_cast<std::uint32_t>(get(bytes, at, 1));
	s.foeHpSeen = static_cast<std::uint16_t>(get(bytes, at, 2)), s.coined = get(bytes, at, 1) != 0;
	if (s.reserves > s.reserve.size()) {
		return fail("the battle state has more reserves than a party holds");
	}
	return {};
}

// A double battle's part of the state: the replacement, holds, Bide's stores, Lucky Chant, Lock-On and Future Sight.
Result<void> loadDouble(std::span<const std::uint8_t> bytes, std::size_t &at, BattleState &s) {
	s.playerReserves = static_cast<std::uint8_t>(get(bytes, at, 1));
	s.replacing = static_cast<std::uint8_t>(get(bytes, at, 1));
	for (std::uint8_t &t : s.trapper) {
		t = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (t > kNoBattler) {
			return fail(std::format("the battle state names battler {} as a trapper", t));
		}
	}
	for (std::uint16_t &move : s.trapMove) {
		move = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	for (std::uint16_t &v : s.stored) {
		v = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	for (std::uint8_t &b : s.struckBy) {
		b = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (b > kNoBattler) {
			return fail(std::format("the battle state names battler {} as a Bide's last attacker", b));
		}
	}
	for (std::uint8_t &v : s.chant) {
		v = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (v > kChantTurns) {
			return fail("the battle state has a Lucky Chant past 5 turns");
		}
	}
	for (std::size_t b = 0; b < s.locked.size(); ++b) {
		s.locked[b] = static_cast<std::uint8_t>(get(bytes, at, 1));
		s.lockedBy[b] = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (s.locked[b] > kLockTurns || s.lockedBy[b] > kNoBattler) {
			return fail(std::format("the battle state has a damaged Lock-On on battler {}", b));
		}
	}
	for (std::size_t b = 0; b < s.foreseen.size(); ++b) {
		s.foreseen[b] = static_cast<std::uint8_t>(get(bytes, at, 1));
		s.foreseenBy[b] = static_cast<std::uint8_t>(get(bytes, at, 1));
		s.foreseenMove[b] = static_cast<std::uint16_t>(get(bytes, at, 2));
		s.foreseenDamage[b] = static_cast<std::uint16_t>(get(bytes, at, 2));
		if (s.foreseen[b] > kForeseeTurns || s.foreseenBy[b] > kNoBattler) {
			return fail(std::format("the battle state has a damaged Future Sight on slot {}", b));
		}
	}
	for (bool &side : s.foreseeing) {
		const auto v = get(bytes, at, 1);
		if (v > 1) {
			return fail("the battle state has a damaged Future Sight mark");
		}
		side = v == 1;
	}
	for (auto *const words : {&s.arrived, &s.compared}) {
		for (std::uint32_t &word : *words) {
			word = static_cast<std::uint32_t>(get(bytes, at, 4));
		}
	}
	for (std::size_t i = 0; i < 2 * kDoubleCount; ++i) {
		(i < kDoubleCount ? s.claw[i] : s.chosen[i - kDoubleCount]) = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	for (std::uint8_t &user : s.followed) {
		user = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (user >= kDoubleCount && user != kNoBattler) {
			return fail(std::format("the battle state has a Follow Me user {}", user));
		}
	}
	std::ranges::generate(s.knocked, [&] { return static_cast<std::uint8_t>(get(bytes, at, 1)); });
	for (auto &side : s.screens) {
		for (std::uint8_t &left : side) {
			left = static_cast<std::uint8_t>(get(bytes, at, 1));
			if (left > kScreenTurns + kLongerTurns) {
				return fail("the battle state has a screen past 8 turns");
			}
		}
	}
	for (std::uint16_t &move : s.used) {
		move = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	s.gravity = static_cast<std::uint8_t>(get(bytes, at, 1));
	if (s.gravity > kGravityTurns) {
		return fail("the battle state has Gravity past 5 turns");
	}
	for (std::uint8_t &left : s.safeguard) {
		left = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (left > kSafeguardTurns) {
			return fail("the battle state has Safeguard past 5 turns");
		}
	}
	for (std::uint8_t &uses : s.protects) {
		uses = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (uses >= kProtectOdds.size()) {
			return fail("the battle state has Protect used past 3 times in a row");
		}
	}
	for (std::uint8_t &left : s.taunted) {
		left = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (left > kTauntMost) {
			return fail("the battle state has Taunt past 5 turns");
		}
	}
	for (std::uint8_t &left : s.charged) {
		left = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (left > kChargeTurns) {
			return fail("the battle state has Charge past 2 turns");
		}
	}
	for (std::size_t b = 0; b < s.encored.size(); ++b) {
		s.encored[b] = static_cast<std::uint16_t>(get(bytes, at, 2));
		s.encoreSlot[b] = static_cast<std::uint8_t>(get(bytes, at, 1));
		s.encoreLeft[b] = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (s.encoreSlot[b] >= Battler{}.moves.size() || s.encoreLeft[b] > kEncoreMost) {
			return fail("the battle state has an Encore past its slots or 7 turns");
		}
	}
	for (std::uint8_t &target : s.aimedAt) {
		target = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (target >= kDoubleCount) {
			return fail(std::format("the battle state has a last target {}", target));
		}
	}
	for (std::uint8_t &left : s.rolls) {
		left = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (left >= kRolloutUses) {
			return fail("the battle state has Rollout with 5 or more uses left");
		}
	}
	s.battleLast = static_cast<std::uint16_t>(get(bytes, at, 2));
	for (std::size_t b = 0; b < s.stockpile.size(); ++b) {
		s.stockpile[b] = static_cast<std::uint8_t>(get(bytes, at, 1));
		s.piledDefence[b] = static_cast<std::uint8_t>(get(bytes, at, 1));
		s.piledSpDefence[b] = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (s.stockpile[b] > kStockpileMost || s.piledDefence[b] > s.stockpile[b] || s.piledSpDefence[b] > s.stockpile[b]) {
			return fail("the battle state has a Stockpile count past 3 or below its stages");
		}
	}
	for (std::size_t b = 0; b < s.disabled.size(); ++b) {
		s.disabled[b] = static_cast<std::uint16_t>(get(bytes, at, 2));
		s.disableLeft[b] = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (s.disableLeft[b] > kDisableMost || (s.disabled[b] == 0 && s.disableLeft[b] != 0)) {
			return fail("the battle state has Disable's count past 6, or a count with no move");
		}
	}
	for (std::uint8_t &cuts : s.furyCuts) {
		cuts = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (cuts > kFuryMost) {
			return fail("the battle state has Fury Cutter's count past 4");
		}
	}
	for (std::uint8_t &left : s.perish) {
		left = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (left > kPerishStart) {
			return fail("the battle state has Perish Song's count past 3");
		}
	}
	for (std::uint8_t &left : s.tailwind) {
		left = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (left > kTailwindTurns) {
			return fail("the battle state has Tailwind past 3 turn ends");
		}
	}
	const auto weather = get(bytes, at, 1);
	s.weatherLeft = static_cast<std::uint8_t>(get(bytes, at, 1));
	if (weather > static_cast<std::uint8_t>(Weather::Hail) ||
	    (s.weatherLeft > kWeatherTurns + kLongerTurns && s.weatherLeft != kWeatherEndless) ||
	    (weather == 0) != (s.weatherLeft == 0)) {
		return fail("the battle state has an unknown weather, or a weather's count past 8 and not endless, "
		            "or without it");
	}
	s.weather = static_cast<Weather>(weather);
	for (bool &side : s.rocks) {
		const auto v = get(bytes, at, 1);
		if (v > 1) {
			return fail("the battle state has a damaged Stealth Rock mark");
		}
		side = v == 1;
	}
	for (std::uint8_t &layers : s.toxicSpikes) {
		layers = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (layers > kToxicSpikesMost) {
			return fail("the battle state has more Toxic Spikes layers than two");
		}
	}
	for (std::uint16_t &item : s.usedItem) {
		item = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	for (auto &moves : s.usedMoves) {
		for (std::uint16_t &move : moves) {
			move = static_cast<std::uint16_t>(get(bytes, at, 2));
		}
	}
	const auto marsh = get(bytes, at, 1);
	s.balls = static_cast<std::uint16_t>(get(bytes, at, 2));
	s.marshCatch = static_cast<std::uint8_t>(get(bytes, at, 1));
	s.marshFlee = static_cast<std::uint8_t>(get(bytes, at, 1));
	const auto fleeing = get(bytes, at, 1), roamer = get(bytes, at, 1);
	if (marsh > 1 || fleeing > 1 || roamer > 1 || s.marshCatch > kMarshMost || s.marshFlee > kMarshMost) {
		return fail("the battle state has a damaged Great Marsh part");
	}
	s.marsh = marsh == 1;
	s.fleeing = fleeing == 1;
	s.roamer = roamer == 1;
	for (std::uint16_t &move : s.mirrored) {
		move = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	for (std::uint16_t &item : s.trainerItems) {
		item = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	s.trainerItemCount = static_cast<std::uint8_t>(get(bytes, at, 1));
	for (std::uint16_t &item : s.secondItems) {
		item = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	s.secondItemCount = static_cast<std::uint8_t>(get(bytes, at, 1));
	s.secondReserves = static_cast<std::uint8_t>(get(bytes, at, 1));
	for (std::size_t i = 0; i < s.secondReserve.size(); ++i) {
		auto read = loadBattler(bytes, at);
		if (!read) {
			return std::unexpected(read.error());
		}
		s.secondReserve[i] = *read;
		s.secondReserveMember[i] = static_cast<std::uint8_t>(get(bytes, at, 1));
	}
	s.secondMember = static_cast<std::uint8_t>(get(bytes, at, 1));
	if (s.secondReserves > s.secondReserve.size()) {
		return fail("the battle state has more second-foe reserves than a party holds");
	}
	s.partnerReserves = static_cast<std::uint8_t>(get(bytes, at, 1));
	for (std::size_t i = 0; i < s.partnerReserve.size(); ++i) {
		auto read = loadBattler(bytes, at);
		if (!read) {
			return std::unexpected(read.error());
		}
		s.partnerReserve[i] = *read;
		s.partnerReserveMember[i] = static_cast<std::uint8_t>(get(bytes, at, 1));
	}
	if (s.partnerReserves > s.partnerReserve.size()) {
		return fail("the battle state has more partner reserves than a party holds");
	}
	for (std::size_t b = 0; b < s.aimedLast.size(); ++b) {
		s.aimedLast[b] = static_cast<std::uint16_t>(get(bytes, at, 2));
		s.aimedLastBy[b] = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (s.aimedLastBy[b] >= s.battlers.size()) {
			return fail("the battle state's last move was used by no battler");
		}
	}
	for (std::size_t b = 0; b < s.aimedBy.size(); ++b) {
		s.aimedBy[b] = static_cast<std::uint16_t>(get(bytes, at, 2));
		s.aimedType[b] = static_cast<std::uint8_t>(get(bytes, at, 1));
	}
	for (auto &moves : s.seen) {
		for (std::uint16_t &move : moves) {
			move = static_cast<std::uint16_t>(get(bytes, at, 2));
		}
	}
	for (auto *abilities : {&s.shownAbility, &s.ownAbility}) {
		for (std::uint8_t &ability : *abilities) {
			ability = static_cast<std::uint8_t>(get(bytes, at, 1));
		}
	}
	for (bool &came : s.cameInTurn) {
		came = get(bytes, at, 1) != 0;
	}
	for (std::uint8_t &battler : s.speedOrder) {
		battler = static_cast<std::uint8_t>(get(bytes, at, 1));
	}
	for (Arrival &a : s.arrivals) {
		for (std::uint16_t *v : {&a.species, &a.rocks, &a.told}) {
			*v = static_cast<std::uint16_t>(get(bytes, at, 2));
		}
		a.spikes = static_cast<SpikesMet>(get(bytes, at, 1));
		for (std::uint8_t *v : {&a.traced, &a.tracedFrom, &a.ability}) {
			*v = static_cast<std::uint8_t>(get(bytes, at, 1));
		}
		if (a.spikes > SpikesMet::KeptOff || (a.tracedFrom != kNoBattler && a.tracedFrom >= s.battlers.size())) {
			return fail("the battle state has an arrival that cannot be");
		}
	}
	for (std::uint8_t &left : s.mist) {
		left = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (left > kMistTurns) {
			return fail("the battle state has Mist past 5 turns");
		}
	}
	for (std::uint16_t &hp : s.substitute) {
		hp = static_cast<std::uint16_t>(get(bytes, at, 2));
	}
	for (std::uint8_t &left : s.wish) {
		left = static_cast<std::uint8_t>(get(bytes, at, 1));
		if (left > kWishTurns) {
			return fail("the battle state has a Wish past 2 turns");
		}
	}
	s.terrain = static_cast<std::uint8_t>(get(bytes, at, 1));
	s.place = static_cast<std::uint8_t>(get(bytes, at, 1));
	if (s.replacing != 0 && s.replacing != 2 && s.replacing != kNoBattler) {
		return fail(std::format("the battle state has battler {} waiting for a member", s.replacing));
	}
	return {};
}

}  // namespace

Result<BattleState> load(std::span<const std::uint8_t> bytes) {
	if (bytes.size() != kSize || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) {
		return fail("not a battle state");
	}
	std::size_t at = bytes.size() - 4;
	if (get(bytes, at, 4) != checksum(bytes.first(bytes.size() - 4))) {
		return fail("the battle state is damaged");
	}
	at = 4;
	if (get(bytes, at, 4) != kVersion) {
		return fail("a battle state of another version");
	}
	BattleState s;
	const auto kind = get(bytes, at, 1);
	if (kind > 1) {
		return fail("the battle state has an unknown kind");
	}
	s.kind = static_cast<Kind>(kind);
	s.count = static_cast<std::uint8_t>(get(bytes, at, 1));
	if (s.count != 2 && s.count != 4) {
		return fail(std::format("the battle state has {} battlers", s.count));
	}
	for (Battler &b : s.battlers) {
		auto read = loadBattler(bytes, at);
		if (!read) {
			return std::unexpected(read.error());
		}
		b = *read;
	}
	s.rng.state = static_cast<std::uint32_t>(get(bytes, at, 4));
	s.aiFlags = static_cast<std::uint32_t>(get(bytes, at, 4));
	const auto multi = get(bytes, at, 1);
	s.partnerFlags = static_cast<std::uint32_t>(get(bytes, at, 4));
	s.secondFlags = static_cast<std::uint32_t>(get(bytes, at, 4));
	const auto criticals = get(bytes, at, 1);
	s.turns = static_cast<std::uint32_t>(get(bytes, at, 4));
	const auto over = get(bytes, at, 1);
	const auto ran = get(bytes, at, 1);
	const auto caught = get(bytes, at, 1);
	s.playerId = static_cast<std::uint32_t>(get(bytes, at, 4));
	std::uint32_t unknown = 0;
	if (auto r = loadSingle(bytes, at, s, unknown); !r) {
		return std::unexpected(r.error());
	}
	if (auto r = loadDouble(bytes, at, s); !r) {
		return std::unexpected(r.error());
	}
	if (criticals > 1 || multi > kTwoTrainersKind || (multi != 0 && s.count != 4) || over > 1 || ran > 1 ||
	    caught > 1 || unknown > 1 || (ran == 1 && over == 0) ||
	    (caught == 1 && (over == 0 || ran == 1))) {
		return fail("the battle state has a damaged flag");
	}
	s.criticals = criticals == 1;
	s.multi = multi == kMultiKind;
	s.twoTrainers = multi == kTwoTrainersKind;
	if (std::ranges::any_of(s.speedOrder, [&](std::uint8_t b) { return b >= s.battlers.size(); })) {
		return fail("the battle state sorts a battler it does not have");
	}
	if ((s.secondReserves != 0 && !twoFoes(s)) || (s.partnerReserves != 0 && !s.multi)) {
		return fail("the battle state has a second foe's or a partner's reserves outside a multi battle");
	}
	s.over = over == 1;
	s.ran = ran == 1;
	s.caught = caught == 1;
	s.lastMoveUnknown = unknown == 1;
	return s;
}

}  // namespace pt::sim::battle
