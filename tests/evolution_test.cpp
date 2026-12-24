// Evolution after a battle (docs/re/evolution.md) on species, moves and a bag built here: each method's rule, the
// members taken in order, what the change writes, the moves offered, the item and the copy at the end, and the saved
// state. With PT_ROM, the cases of tools/harness/evolution_battle.py on the ROM's data.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <vector>

#include "rom_fixture.h"
#include "sim/battle/data.h"
#include "sim/battle/party.h"
#include "sim/evolution.h"

using namespace pt;
using namespace pt::sim;
using battle::Battler;
using evolution::Method;

namespace {

constexpr std::uint16_t kYoung = 1, kGrown = 2, kShed = 3, kOther = 4;
constexpr std::uint16_t kStone = 7, kHeldItem = 9;  // items: one that prevents it, one a method asks for
constexpr std::uint16_t kKnown = 10, kNew = 11, kAlsoNew = 12, kLater = 13;
constexpr evolution::Moment kNoon{5, 12}, kLate{5, 22};
constexpr std::uint8_t kLevel = 20;

wild::World world() {
	wild::World w;
	battle::Data &d = w.battle;
	d.moves.resize(20);
	for (std::size_t m = 0; m < d.moves.size(); ++m) {
		d.moves[m].pp = static_cast<std::uint8_t>(m);
	}
	d.species.resize(5);
	d.learnsets.resize(5);
	for (std::size_t s = 1; s < d.species.size(); ++s) {
		const auto base = static_cast<std::uint8_t>(30 * s);
		d.species[s].baseStats = {base, base, base, base, base, base};
		d.species[s].types = {static_cast<std::uint8_t>(s), static_cast<std::uint8_t>(s)};
		d.species[s].abilities = {static_cast<std::uint8_t>(10 * s), static_cast<std::uint8_t>(10 * s + 1)};
		d.species[s].genderRatio = 127;
	}
	d.learnsets[kGrown] = {{kLevel - 1, kLater}, {kLevel, kKnown}, {kLevel, kNew}, {kLevel, kAlsoNew}};
	d.holds.resize(20);
	d.holds[kStone] = {evolution::kNoEvolutionHold, 0};
	w.itemPockets.assign(20, 0);
	return w;
}

evolution::Rules rules(Method method, std::uint16_t parameter = 0) {
	evolution::Rules r;
	r.species.resize(5);
	r.species[kYoung] = {{static_cast<std::uint16_t>(method), parameter, kGrown}};
	return r;
}

Battler member(const wild::World &w) {
	Battler b;
	b.species = kYoung;
	b.level = kLevel;
	b.moves = {kKnown, 0, 0, 0};
	b.pp = {5, 0, 0, 0};
	b.nickname = {1, 2, 0xFFFF};
	battle::setStats(b, w.battle.species[kYoung]);
	b.hp = static_cast<std::uint16_t>(b.maxHp - 3);
	return b;
}

bool evolves(const evolution::Rules &r, const Battler &b, evolution::Moment when = kNoon, std::uint8_t beauty = 0) {
	const std::array party{b};
	return evolution::due(r, world().battle, party, 0, beauty, when).has_value();
}

void methods() {
	const wild::World w = world();
	Battler b = member(w);
	PT_CHECK(evolves(rules(Method::Level, kLevel), b) && evolves(rules(Method::Level, kLevel - 1), b));
	PT_CHECK(!evolves(rules(Method::Level, kLevel + 1), b));
	PT_CHECK(evolves(rules(Method::LevelAndCopy, kLevel), b) && !evolves(rules(Method::LevelAndCopy, kLevel + 1), b));

	b.friendship = evolution::kFriendshipNeeded - 1;
	PT_CHECK(!evolves(rules(Method::Friendship), b));
	b.friendship = evolution::kFriendshipNeeded;
	PT_CHECK(evolves(rules(Method::Friendship), b));
	for (std::uint8_t hour = 0; hour < 24; ++hour) {
		const bool night = hour >= 20 || hour < 4;
		PT_CHECK(evolves(rules(Method::FriendshipByDay), b, {5, hour}) == !night);
		PT_CHECK(evolves(rules(Method::FriendshipByNight), b, {5, hour}) == night);
	}

	struct Lean {
		std::uint16_t attack, defence;
		Method method;
	};
	for (const Lean &l : {Lean{9, 8, Method::LevelAttackAbove}, Lean{8, 8, Method::LevelAttackEqual},
						  Lean{7, 8, Method::LevelAttackBelow}}) {
		b.attack = l.attack;
		b.defence = l.defence;
		for (const Method m : {Method::LevelAttackAbove, Method::LevelAttackEqual, Method::LevelAttackBelow}) {
			PT_CHECK(evolves(rules(m, kLevel), b) == (m == l.method) && !evolves(rules(m, kLevel + 1), b));
		}
	}
	for (std::uint32_t high = 0; high < 20; ++high) {
		b.personality = high << 16 | 3;
		PT_CHECK(evolves(rules(Method::LevelPersonalityLow, kLevel), b) == (high % 10 < 5));
		PT_CHECK(evolves(rules(Method::LevelPersonalityHigh, kLevel), b) == (high % 10 >= 5));
	}
	PT_CHECK(!evolves(rules(Method::Beauty, 170), b, kNoon, 169) && evolves(rules(Method::Beauty, 170), b, kNoon, 170));

	b.personality = 126;  // below the ratio
	PT_CHECK(evolves(rules(Method::LevelFemale, kLevel), b) && !evolves(rules(Method::LevelMale, kLevel), b));
	b.personality = 127;
	PT_CHECK(!evolves(rules(Method::LevelFemale, kLevel), b) && evolves(rules(Method::LevelMale, kLevel), b));

	PT_CHECK(!evolves(rules(Method::HoldingByDay, kHeldItem), b));
	b.item = kHeldItem;
	PT_CHECK(evolves(rules(Method::HoldingByDay, kHeldItem), b) && !evolves(rules(Method::HoldingByDay, kHeldItem), b, kLate));
	PT_CHECK(!evolves(rules(Method::HoldingByNight, kHeldItem), b) && evolves(rules(Method::HoldingByNight, kHeldItem), b, kLate));
	b.item = kStone;
	PT_CHECK(!evolves(rules(Method::Level, kLevel), b));
	b.item = 0;
	PT_CHECK(evolves(rules(Method::KnowsMove, kKnown), b) && !evolves(rules(Method::KnowsMove, kNew), b));

	Battler beside = b;
	beside.species = kOther;
	const std::array two{b, beside};
	PT_CHECK(evolution::due(rules(Method::BesideSpecies, kOther), w.battle, two, 0, 0, kNoon));
	PT_CHECK(!evolves(rules(Method::BesideSpecies, kOther), b));

	for (const Method m : {Method::MagneticPlace, Method::MossPlace, Method::IcePlace}) {
		evolution::Rules r = rules(m);
		PT_CHECK(!evolves(r, b));
		r.places[3] = {kNoon.zone, static_cast<std::uint16_t>(m)};
		PT_CHECK(evolves(r, b));
		r.places[3].value += 1;
		PT_CHECK(!evolves(r, b));
	}
	for (const Method m : {Method::None, Method::Trade, Method::TradeHolding, Method::Item, Method::Copy,
						   Method::ItemMale, Method::ItemFemale}) {
		PT_CHECK(!evolves(rules(m), b));
	}
	PT_CHECK(!evolves(rules(static_cast<Method>(evolution::kMethods)), b));  // past the methods

	// The first entry that holds wins, whatever its method; an egg and a species past the rules have none.
	evolution::Rules both = rules(Method::Level, kLevel);
	both.species[kYoung].push_back({static_cast<std::uint16_t>(Method::Friendship), 0, kOther});
	const std::array one{b};
	PT_CHECK(evolution::due(both, w.battle, one, 0, 0, kNoon)->target == kGrown);
	both.species[kYoung][0].parameter = kLevel + 1;
	PT_CHECK(evolution::due(both, w.battle, one, 0, 0, kNoon)->target == kOther);
	PT_CHECK(!evolution::due(both, w.battle, one, 1, 0, kNoon));
	b.egg = true;
	PT_CHECK(!evolves(rules(Method::Level, kLevel), b));
	b.egg = false;
	b.species = 90;
	PT_CHECK(!evolves(rules(Method::Level, kLevel), b));
}

// An item used on a member: only the three item methods, for that item, whatever the member holds.
void items() {
	const wild::World w = world();
	wild::State s;
	s.party.assign(2, member(w));
	s.party[1].item = kStone;
	s.party[1].personality = 127;  // male
	const auto begins = [&](Method m, std::uint16_t item) {
		s.evolving.reset();
		return evolution::beginWithItem(s, rules(m, kHeldItem), w.battle, 1, item);
	};
	PT_CHECK(begins(Method::Item, kHeldItem) && s.evolving->member == 1 && s.evolving->to == kGrown);
	PT_CHECK(!evolution::stoppable(*s.evolving) && evolution::stoppable({.method = 4, .asked = {}}));
	const wild::State held = s;
	PT_CHECK(!evolution::beginWithItem(s, rules(Method::Item, kHeldItem), w.battle, 0, kHeldItem) && s == held);
	PT_CHECK(!begins(Method::Item, kHeldItem + 1) && !begins(Method::HoldingByDay, kHeldItem));
	PT_CHECK(begins(Method::ItemMale, kHeldItem) && !begins(Method::ItemFemale, kHeldItem));
	s.party[1].personality = 126;
	PT_CHECK(!begins(Method::ItemMale, kHeldItem) && begins(Method::ItemFemale, kHeldItem));
	s.evolving.reset();
	PT_CHECK(!evolution::beginWithItem(s, rules(Method::Item, 0), w.battle, 1, 0));
	PT_CHECK(!evolution::beginWithItem(s, rules(Method::Item, kHeldItem), w.battle, 2, kHeldItem));
	s.party[1].egg = true;
	PT_CHECK(!evolution::beginWithItem(s, rules(Method::Item, kHeldItem), w.battle, 1, kHeldItem));
}

// Members 0 and 2 levelled: each is taken once, lowest first, and one stopped is not asked again.
void inOrder() {
	const wild::World w = world();
	const evolution::Rules r = rules(Method::Level, kLevel);
	wild::State s;
	s.party.assign(3, member(w));
	s.levelled = 0b101;
	PT_CHECK(evolution::begin(s, r, w.battle, {}, kNoon));
	PT_CHECK(s.evolving && s.evolving->member == 0 && s.evolving->from == kYoung && s.evolving->to == kGrown);
	PT_CHECK(s.levelled == 0b100);
	const wild::State held = s;
	PT_CHECK(evolution::begin(s, r, w.battle, {}, kNoon) && s == held);  // one at a time
	evolution::stop(s);
	PT_CHECK(s.party == held.party);
	PT_CHECK(evolution::begin(s, r, w.battle, {}, kNoon) && s.evolving->member == 2 && s.levelled == 0);
	evolution::stop(s);
	PT_CHECK(!evolution::begin(s, r, w.battle, {}, kNoon) && !s.evolving);
	// Beauty comes by member.
	s.levelled = 0b110;
	const std::array<std::uint8_t, 3> beauties{255, 0, 200};
	PT_CHECK(evolution::begin(s, rules(Method::Beauty, 170), w.battle, beauties, kNoon) && s.evolving->member == 2);
}

void changes() {
	const wild::World w = world();
	const evolution::Rules r = rules(Method::HoldingByDay, kHeldItem);
	wild::State s;
	s.party = {member(w)};
	s.party[0].personality = 1;  // odd: the second ability
	s.party[0].item = kHeldItem;
	s.levelled = 1;
	PT_CHECK(!evolution::change(s, w.battle, {}, false));  // nobody evolves yet
	PT_CHECK(evolution::begin(s, r, w.battle, {}, kNoon));
	PT_CHECK(!evolution::offer(s, w.battle) && !evolution::finish(s, r, w, {}));  // it has not changed
	const std::uint16_t oldMax = s.party[0].maxHp;
	PT_CHECK(evolution::change(s, w.battle, {}, false));
	PT_CHECK(!evolution::change(s, w.battle, {}, false));  // once
	const Battler &b = s.party[0];
	Battler plain = b;
	battle::setStats(plain, w.battle.species[kGrown]);
	PT_CHECK(b.species == kGrown && b.ability == 21 && b.types[0] == kGrown && b.attack == plain.attack);
	PT_CHECK(b.maxHp > oldMax && b.hp == b.maxHp - 3);
	PT_CHECK(b.nickname == decltype(b.nickname){});
	PT_CHECK((s.dexCaught[0] >> (kGrown - 1) & 1) == 1 && (s.dexSeen[0] >> (kGrown - 1) & 1) == 1);
	PT_CHECK(evolution::firstSpecies(s.evolved, b) == kYoung && !evolution::isCopy(s.evolved, b));

	// The known move is passed over, the two others at the level take the empty slots; another level's is not offered.
	using Offered = std::optional<evolution::Offer>;
	PT_CHECK(evolution::offer(s, w.battle).value() == Offered(evolution::Offer{kNew, true}));
	PT_CHECK(evolution::offer(s, w.battle).value() == Offered(evolution::Offer{kAlsoNew, true}));
	PT_CHECK(evolution::offer(s, w.battle).value() == Offered());
	PT_CHECK((b.moves == std::array<std::uint16_t, 4>{kKnown, kNew, kAlsoNew, 0}) && b.pp[1] == kNew && b.pp[0] == 5);
	PT_CHECK(b.item == kHeldItem);
	PT_CHECK(evolution::finish(s, r, w, {}));
	PT_CHECK(!s.evolving && s.party[0].item == 0 && s.party.size() == 1);

	// With a nickname of its own, it keeps it.
	wild::State named;
	named.party = {member(w)};
	named.levelled = 1;
	PT_CHECK(evolution::begin(named, rules(Method::Level, kLevel), w.battle, {}, kNoon));
	PT_CHECK(evolution::change(named, w.battle, {}, true));
	PT_CHECK(named.party[0].nickname == member(w).nickname);
}

void fourMoves() {
	const wild::World w = world();
	wild::State s;
	s.party = {member(w)};
	s.party[0].moves = {1, 2, 3, 4};
	s.levelled = 1;
	PT_CHECK(evolution::begin(s, rules(Method::Level, kLevel), w.battle, {}, kNoon));
	PT_CHECK(evolution::change(s, w.battle, {}, false));
	PT_CHECK(!evolution::answer(s, w.battle, 0));  // no question yet
	auto asked = evolution::offer(s, w.battle);
	PT_CHECK(asked && *asked && **asked == (evolution::Offer{kKnown, false}));
	PT_CHECK(!evolution::offer(s, w.battle) && !evolution::finish(s, rules(Method::Level), w, {}));  // it waits
	auto loaded = wild::load(wild::save(s));
	PT_CHECK(loaded && *loaded == s);
	PT_CHECK(!evolution::answer(s, w.battle, 4));
	PT_CHECK(evolution::answer(s, w.battle, std::nullopt));  // given up: the next move all the same
	PT_CHECK((s.party[0].moves == std::array<std::uint16_t, 4>{1, 2, 3, 4}));
	asked = evolution::offer(s, w.battle);
	PT_CHECK(asked && *asked && (*asked)->move == kNew && evolution::answer(s, w.battle, 2));
	PT_CHECK((s.party[0].moves == std::array<std::uint16_t, 4>{1, 2, kNew, 4}) && s.party[0].pp[2] == kNew);
}

wild::State shedding(const wild::World &w, std::size_t members, std::uint16_t balls) {
	wild::State s;
	s.party.assign(members, member(w));
	s.party[0].item = kHeldItem;
	s.party[0].status = 8;
	if (balls > 0) {
		s.bag[0] = {{battle::kPokeBall, balls}};
	}
	s.levelled = 1;
	return s;
}

void copies() {
	const wild::World w = world();
	evolution::Rules r = rules(Method::LevelAndCopy, kLevel);
	r.species[kYoung].push_back({static_cast<std::uint16_t>(Method::Copy), kLevel, kShed});
	struct Case {
		std::size_t members;
		std::uint16_t balls;
		bool copied;
	};
	for (const Case &c : {Case{1, 2, true}, Case{5, 1, true}, Case{1, 0, false}, Case{6, 2, false}}) {
		wild::State s = shedding(w, c.members, c.balls);
		PT_CHECK(evolution::begin(s, r, w.battle, {}, kNoon) && evolution::change(s, w.battle, {}, true));
		PT_CHECK(evolution::finish(s, r, w, {}));
		PT_CHECK(s.party.size() == c.members + (c.copied ? 1 : 0) && s.party[0].item == kHeldItem);
		const std::uint16_t left = s.bag[0].empty() ? 0 : s.bag[0][0].count;
		PT_CHECK(left == c.balls - (c.copied ? 1 : 0));
		PT_CHECK((s.dexCaught[0] >> (kShed - 1) & 1) == (c.copied ? 1 : 0));
		if (!c.copied) {
			continue;
		}
		const Battler &copy = s.party.back();
		PT_CHECK(copy.species == kShed && copy.item == 0 && copy.status == 0 && copy.ball == battle::kPokeBall);
		PT_CHECK(copy.nickname == decltype(copy.nickname){} && copy.moves == s.party[0].moves);
		PT_CHECK(evolution::isCopy(s.evolved, copy) && !evolution::isCopy(s.evolved, s.party[0]));
		PT_CHECK(evolution::firstSpecies(s.evolved, copy) == kYoung);
		auto loaded = wild::load(wild::save(s));
		PT_CHECK(loaded && *loaded == s);
	}
}

// Species that evolves twice: its first is found through both.
void lineage() {
	Battler b;
	b.species = kOther;
	b.personality = 6;
	const std::vector<evolution::Evolved> made{{6, 0, kYoung, kGrown}, {7, 0, kShed, kOther}, {6, 0, kGrown, kOther}};
	PT_CHECK(evolution::firstSpecies(made, b) == kYoung);
	b.trainerId = 1;
	PT_CHECK(evolution::firstSpecies(made, b) == kOther);
}

void damaged() {
	const wild::World w = world();
	wild::State s;
	s.party = {member(w)};
	s.evolving = evolution::Evolving{.member = 1, .from = kYoung, .to = kGrown, .method = 4, .asked = {}};
	PT_CHECK(!wild::load(wild::save(s)));  // past the party
	s.evolving->member = 0;
	PT_CHECK(wild::load(wild::save(s)));
	s.evolving->asked = kNew;
	PT_CHECK(!wild::load(wild::save(s)));  // a move asked before the change
	s.evolving.reset();
	s.levelled = 0x40;
	PT_CHECK(!wild::load(wild::save(s)));  // a seventh member
	auto bytes = wild::save(s);
	bytes.resize(bytes.size() - 5);
	PT_CHECK(!wild::load(bytes));
}

// tools/harness/evolution_battle.py's cases: the member as the win left it, then the species, stats and moves seen.
struct Seen {
	const char *name;
	std::uint16_t species, level;
	std::uint32_t personality = 0;
	std::uint8_t friendship = 75;
	std::uint16_t item = 0;
	std::uint8_t hour = 12;
	std::uint16_t zone = 342;
	std::uint8_t beauty = 0;
	std::uint32_t ivs = 0;
	std::uint16_t becomes = 0;  // 0: it stays
	std::array<std::uint16_t, 6> stats{};  // the maximum HP, attack, defence, speed, special attack, special defence
	std::uint8_t ability = 0;
};
constexpr std::uint32_t kAttackIv = 31u << 5, kDefenceIv = 31u << 10;

void onRom(const rom::Image &image) {
	const auto w = wild::readWorld(image);
	const auto forms = form::readRecords(image);
	PT_CHECK(w && forms);
	if (!w || !forms) {
		return;
	}
	const auto r = evolution::readRules(image, w->battle.species.size());
	PT_CHECK(r);
	if (!r) {
		std::printf("%s\n", r.error().message.c_str());
		return;
	}
	const std::vector<Seen> cases{
		{.name = "level", .species = 387, .level = 18, .becomes = 388, .stats = {55, 37, 35, 17, 24, 28}, .ability = 65},
		{.name = "level-below", .species = 387, .level = 17},
		{.name = "everstone", .species = 387, .level = 18, .item = 229},
		{.name = "ability-even", .species = 403, .level = 15, .becomes = 404, .stats = {43, 30, 19, 23, 23, 19}, .ability = 79},
		{.name = "ability-odd", .species = 403, .level = 15, .personality = 0x7D, .becomes = 404, .stats = {43, 30, 19, 23, 23, 19}, .ability = 22},
		{.name = "beauty-169", .species = 349, .level = 30, .beauty = 169},
		{.name = "beauty-170", .species = 349, .level = 30, .beauty = 170, .becomes = 350},
		{.name = "friend-219", .species = 42, .level = 30, .friendship = 219},
		{.name = "friend-220", .species = 42, .level = 30, .friendship = 220, .becomes = 169},
		{.name = "eevee-19", .species = 133, .level = 20, .friendship = 242, .hour = 19, .becomes = 196},
		{.name = "eevee-20", .species = 133, .level = 20, .friendship = 242, .hour = 20, .becomes = 197},
		{.name = "eevee-3", .species = 133, .level = 20, .friendship = 242, .hour = 3, .becomes = 197},
		{.name = "eevee-4", .species = 133, .level = 20, .friendship = 242, .hour = 4, .becomes = 196},
		{.name = "above", .species = 236, .level = 20, .ivs = kAttackIv, .becomes = 106},
		{.name = "below", .species = 236, .level = 20, .ivs = kDefenceIv, .becomes = 107},
		{.name = "equal", .species = 236, .level = 20, .becomes = 237},
		{.name = "above-19", .species = 236, .level = 19, .ivs = kAttackIv},
		{.name = "high-4", .species = 265, .level = 7, .personality = 0x00040000, .becomes = 266},
		{.name = "high-5", .species = 265, .level = 7, .personality = 0x00050000, .becomes = 268},
		{.name = "male", .species = 412, .level = 20, .personality = 0xFF, .becomes = 414},
		{.name = "female", .species = 412, .level = 20, .becomes = 413},
		{.name = "combee-male", .species = 415, .level = 21, .personality = 0xFF},
		{.name = "combee-female", .species = 415, .level = 21, .becomes = 416},
		{.name = "oval-day", .species = 440, .level = 10, .item = 110, .becomes = 113, .stats = {70, 6, 6, 15, 12, 26}, .ability = 30},
		{.name = "oval-night", .species = 440, .level = 10, .item = 110, .hour = 22},
		{.name = "fang-day", .species = 207, .level = 30, .item = 327},
		{.name = "fang-night", .species = 207, .level = 30, .item = 327, .hour = 22, .becomes = 472, .stats = {85, 62, 80, 62, 32, 50}, .ability = 52},
		{.name = "claw-night", .species = 215, .level = 30, .item = 326, .hour = 22, .becomes = 461, .stats = {82, 77, 44, 80, 32, 56}, .ability = 46},
		{.name = "traded", .species = 64, .level = 40},
		{.name = "zone-203", .species = 133, .level = 20, .zone = 203, .becomes = 470},
		{.name = "zone-385", .species = 133, .level = 20, .zone = 385, .becomes = 471},
		{.name = "zone-207", .species = 82, .level = 40, .zone = 207, .becomes = 462, .stats = {106, 61, 97, 53, 109, 77}, .ability = 42},
		{.name = "zone-343", .species = 82, .level = 40, .zone = 343},
		{.name = "shed", .species = 290, .level = 20, .becomes = 291, .stats = {54, 41, 23, 69, 25, 25}, .ability = 3},
	};
	for (const Seen &c : cases) {
		Battler b;
		b.species = c.species;
		b.level = static_cast<std::uint8_t>(c.level);
		b.personality = c.personality;
		b.friendship = c.friendship;
		b.item = c.item;
		b.ivs = c.ivs;
		b.moves = {33, 0, 0, 0};
		battle::setStats(b, w->battle.species[c.species]);
		b.hp = b.maxHp;
		wild::State s;
		s.party = {b};
		s.levelled = 1;
		const std::array<std::uint8_t, 1> beauties{c.beauty};
		const bool evolved = evolution::begin(s, *r, w->battle, beauties, {c.zone, c.hour});
		bool same = evolved == (c.becomes != 0) && (!evolved || s.evolving->to == c.becomes);
		if (evolved && same) {
			PT_CHECK(evolution::change(s, w->battle, *forms, false));
			const Battler &now = s.party[0];
			const std::array<std::uint16_t, 6> stats{now.maxHp, now.attack, now.defence, now.speed, now.spAttack, now.spDefence};
			same = c.stats == decltype(c.stats){} || (stats == c.stats && now.hp == now.maxHp && now.ability == c.ability);
		}
		if (!same) {
			std::printf("evolution: %s differs\n", c.name);
		}
		PT_CHECK(same);
	}
	// The shed cases: three moves learnt at the level, and a copy with 1 HP.
	Battler b;
	b.species = 290;
	b.level = 20;
	b.moves = {33, 104, 0, 0};
	battle::setStats(b, w->battle.species[290]);
	b.hp = b.maxHp;
	wild::State s;
	s.party = {b};
	s.levelled = 1;
	s.bag[w->itemPockets[battle::kPokeBall]] = {{battle::kPokeBall, 1}};
	PT_CHECK(evolution::begin(s, *r, w->battle, {}, {342, 12}) && evolution::change(s, w->battle, *forms, false));
	for (auto next = evolution::offer(s, w->battle); next && *next; next = evolution::offer(s, w->battle)) {
		PT_CHECK((*next)->learnt);
	}
	std::array<std::uint16_t, 4> moves = s.party[0].moves;
	std::ranges::sort(moves);
	PT_CHECK((moves == std::array<std::uint16_t, 4>{33, 103, 104, 210}));
	PT_CHECK(evolution::finish(s, *r, *w, *forms) && s.party.size() == 2);
	const Battler &copy = s.party.back();
	PT_CHECK(copy.species == 292 && copy.maxHp == 1 && copy.hp == 1 && copy.ability == 25 && copy.speed == 21);
	std::printf("evolution_test: %zu harness cases\n", cases.size());
}

}  // namespace

int main() {
	methods();
	items();
	inOrder();
	changes();
	fourMoves();
	copies();
	lineage();
	damaged();
	if (const char *path = std::getenv("PT_ROM")) {
		const auto image = rom::Image::load(path);
		PT_CHECK(image);
		if (image) {
			onRom(*image);
		}
	} else {
		std::printf("evolution_test: PT_ROM not set, the player's ROM not read\n");
	}
	return pt::test::finish("evolution_test");
}
