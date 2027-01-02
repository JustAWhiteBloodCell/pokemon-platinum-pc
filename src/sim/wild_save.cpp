// Battles from the field: the battle part of the save: writing it and reading it back.

#include "sim/wild_internal.h"

#include <algorithm>
#include <format>

#include "formats/item.h"
#include "fs/tree.h"

namespace pt::sim::wild {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

}  // namespace

constexpr std::array<std::uint8_t, 4> kMagic{'P', 'T', 'W', 'S'};
constexpr std::uint32_t kVersion = 44;
constexpr unsigned kShiftBit = 1, kOfferedBit = 2;  // the save's style byte

void put(std::vector<std::uint8_t> &out, std::uint64_t v, int bytes) {
	for (int i = 0; i < bytes; ++i) {
		out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
	}
}

// FNV-1a: catches damage, not tampering.
std::uint32_t checksum(std::span<const std::uint8_t> bytes) {
	std::uint32_t h = 2166136261u;
	for (std::uint8_t b : bytes) {
		h = (h ^ b) * 16777619u;
	}
	return h;
}

// Reads with bounds: each read past the end sets `cut` and gives 0.
struct Reader {
	std::span<const std::uint8_t> in;
	std::size_t at = 0;
	bool cut = false;
	std::uint64_t get(int bytes) {
		if (in.size() - at < static_cast<std::size_t>(bytes)) {
			cut = true;
			return 0;
		}
		std::uint64_t v = 0;
		for (int i = 0; i < bytes; ++i) {
			v |= std::uint64_t{in[at++]} << (8 * i);
		}
		return v;
	}
};

namespace {

// The roaming Pokémon and the zone of the battle the field met.
void saveRoamers(std::vector<std::uint8_t> &out, const State &s) {
	put(out, s.roamers.present, 2);
	put(out, s.roamers.previous, 2);
	for (const roamers::Roamer &r : s.roamers.each) {
		put(out, r.zone, 2);
		put(out, r.ivs, 4);
		put(out, r.personality, 4);
		put(out, r.species, 2);
		put(out, r.hp, 2);
		put(out, r.level, 1);
		put(out, r.status, 1);
		put(out, r.active ? 1 : 0, 1);
		put(out, r.entry, 1);
	}
	put(out, s.metIn ? 1 : 0, 1);
	put(out, s.metIn.value_or(0), 2);
}

void saveRadar(std::vector<std::uint8_t> &out, const State &s) {
	put(out, s.radar.charge, 1);
	for (const radar::Best &best : s.radar.best) {
		put(out, best.species, 2);
		put(out, best.length, 2);
	}
	put(out, s.radar.active ? 1 : 0, 1);
	put(out, s.radar.chain.length, 2);
	put(out, s.radar.chain.species, 2);
	put(out, s.radar.chain.level, 1);
	put(out, s.radar.chain.kind, 1);
	put(out, s.radar.chain.place, 1);
	for (const radar::Patch &p : s.radar.patches) {
		put(out, static_cast<std::uint32_t>(p.x), 4);
		put(out, static_cast<std::uint32_t>(p.z), 4);
		put(out, p.kind, 1);
		put(out, (p.counts ? 1u : 0u) | (p.goesOn ? 2u : 0u) | (p.shiny ? 4u : 0u), 1);
	}
	put(out, s.radar.shaking, 2);
	put(out, s.onPatch ? 1 : 0, 1);
}

Result<void> loadRadar(Reader &r, State &s) {
	s.radar.charge = static_cast<std::uint8_t>(r.get(1));
	for (radar::Best &best : s.radar.best) {
		best.species = static_cast<std::uint16_t>(r.get(2));
		best.length = static_cast<std::uint16_t>(r.get(2));
	}
	const auto active = r.get(1);
	s.radar.active = active == 1;
	s.radar.chain.length = static_cast<std::uint16_t>(r.get(2));
	s.radar.chain.species = static_cast<std::uint16_t>(r.get(2));
	s.radar.chain.level = static_cast<std::uint8_t>(r.get(1));
	s.radar.chain.kind = static_cast<std::uint8_t>(r.get(1));
	s.radar.chain.place = static_cast<std::uint8_t>(r.get(1));
	bool sound = active <= 1 && s.radar.charge <= radar::kFullCharge && s.radar.chain.kind <= 1 &&
				 s.radar.chain.place < radar::kBestChains;
	for (radar::Patch &p : s.radar.patches) {
		p.x = static_cast<std::int32_t>(static_cast<std::uint32_t>(r.get(4)));
		p.z = static_cast<std::int32_t>(static_cast<std::uint32_t>(r.get(4)));
		p.kind = static_cast<std::uint8_t>(r.get(1));
		const auto marks = r.get(1);
		p.counts = (marks & 1u) != 0;
		p.goesOn = (marks & 2u) != 0;
		p.shiny = (marks & 4u) != 0;
		sound = sound && p.kind <= 1 && marks < 8;
	}
	s.radar.shaking = static_cast<std::uint16_t>(r.get(2));
	const auto onPatch = r.get(1);
	s.onPatch = onPatch == 1;
	if (!sound || onPatch > 1) {
		return fail("the wild state has a damaged Poké Radar");
	}
	return {};
}

Result<void> loadRoamers(Reader &r, State &s) {
	s.roamers.present = static_cast<std::uint16_t>(r.get(2));
	s.roamers.previous = static_cast<std::uint16_t>(r.get(2));
	for (roamers::Roamer &one : s.roamers.each) {
		one.zone = static_cast<std::uint16_t>(r.get(2));
		one.ivs = static_cast<std::uint32_t>(r.get(4));
		one.personality = static_cast<std::uint32_t>(r.get(4));
		one.species = static_cast<std::uint16_t>(r.get(2));
		one.hp = static_cast<std::uint16_t>(r.get(2));
		one.level = static_cast<std::uint8_t>(r.get(1));
		one.status = static_cast<std::uint8_t>(r.get(1));
		const auto active = r.get(1);
		one.active = active == 1;
		one.entry = static_cast<std::uint8_t>(r.get(1));
		if (active > 1 || !roamers::sound(one)) {
			return fail("the wild state has a damaged roaming Pokémon");
		}
	}
	const auto met = r.get(1);
	const auto zone = static_cast<std::uint16_t>(r.get(2));
	if (met > 1) {
		return fail("the wild state has a damaged battle's zone");
	}
	if (met == 1) {
		s.metIn = zone;
	}
	return {};
}

// The boxes: the current box, then each slot's kind (SlotKind) and what it holds.
enum class SlotKind : std::uint8_t { Empty, Saved, Pokemon };

void saveBoxes(std::vector<std::uint8_t> &out, const boxes::Boxes &b) {
	put(out, b.current, 1);
	for (const boxes::Slot &slot : b.slots) {
		if (const auto *saved = std::get_if<boxes::Saved>(&slot)) {
			put(out, static_cast<std::uint8_t>(SlotKind::Saved), 1);
			put(out, saved->slot, 2);
		} else if (const auto *pokemon = std::get_if<battle::Battler>(&slot)) {
			put(out, static_cast<std::uint8_t>(SlotKind::Pokemon), 1);
			battle::saveBattler(out, *pokemon);
		} else {
			put(out, static_cast<std::uint8_t>(SlotKind::Empty), 1);
		}
	}
}

// Refused: a slot of another kind, a save's slot past the boxes or held twice.
Result<void> loadBoxes(Reader &r, boxes::Boxes &b) {
	b.current = static_cast<std::uint8_t>(r.get(1));
	std::array<bool, boxes::kSlotCount> held{};
	for (std::size_t i = 0; i < boxes::kSlotCount && !r.cut; ++i) {
		const auto kind = r.get(1);
		if (kind == static_cast<std::uint8_t>(SlotKind::Saved)) {
			const auto from = static_cast<std::uint16_t>(r.get(2));
			if (from >= boxes::kSlotCount || held[from]) {
				return fail("the wild state's boxes hold a save's slot twice or past the last");
			}
			held[from] = true;
			b.slots[i] = boxes::Saved{from};
		} else if (kind == static_cast<std::uint8_t>(SlotKind::Pokemon) && !r.cut) {
			auto pokemon = battle::loadBattler(r.in, r.at);
			if (!pokemon) {
				return std::unexpected(pokemon.error());
			}
			b.slots[i] = *pokemon;
		} else if (kind != static_cast<std::uint8_t>(SlotKind::Empty)) {
			return fail("the wild state has a box slot of another kind");
		}
	}
	return {};
}

// The members with a move that waits, the members to check for evolution, the one that evolves (a byte says whether) and the evolutions made.
void saveEvolutions(std::vector<std::uint8_t> &out, const State &s) {
	put(out, s.learning.size(), 1);
	for (const Learning &l : s.learning) {
		put(out, l.member, 1);
		put(out, l.place.level, 1);
		put(out, l.place.entry, 1);
	}
	put(out, s.levelled, 1);
	const evolution::Evolving e = s.evolving.value_or(evolution::Evolving{});
	put(out, s.evolving ? 1 : 0, 1);
	put(out, e.member, 1);
	put(out, e.from, 2);
	put(out, e.to, 2);
	put(out, e.method, 1);
	put(out, e.changed ? 1 : 0, 1);
	put(out, e.nextMove, 2);
	put(out, e.asked ? 1 : 0, 1);
	put(out, e.asked.value_or(0), 2);
	put(out, s.evolved.size(), 2);
	for (const evolution::Evolved &made : s.evolved) {
		put(out, made.personality, 4);
		put(out, made.trainerId, 4);
		put(out, made.from, 2);
		put(out, made.to, 2);
		put(out, made.copy ? 1 : 0, 1);
	}
}

Result<void> loadEvolutions(Reader &r, State &s) {
	const auto learning = r.get(1);
	for (std::uint64_t i = 0; i < learning && !r.cut; ++i) {
		Learning l;
		l.member = static_cast<std::uint8_t>(r.get(1));
		l.place.level = static_cast<std::uint8_t>(r.get(1));
		l.place.entry = static_cast<std::uint8_t>(r.get(1));
		if (l.member >= s.party.size() || std::ranges::contains(s.learning, l.member, &Learning::member)) {
			return fail("the wild state has a damaged move to learn");
		}
		s.learning.push_back(l);
	}
	s.levelled = static_cast<std::uint8_t>(r.get(1));
	const auto on = r.get(1);
	evolution::Evolving e;
	e.member = static_cast<std::uint8_t>(r.get(1));
	e.from = static_cast<std::uint16_t>(r.get(2));
	e.to = static_cast<std::uint16_t>(r.get(2));
	e.method = static_cast<std::uint8_t>(r.get(1));
	const auto changed = r.get(1);
	e.nextMove = static_cast<std::uint16_t>(r.get(2));
	const auto asked = r.get(1);
	const auto move = static_cast<std::uint16_t>(r.get(2));
	e.changed = changed == 1;
	if (asked == 1) {
		e.asked = move;
	}
	if (on > 1 || changed > 1 || asked > 1 || (on == 0 && e != evolution::Evolving{}) ||
	    (on == 1 && (e.member >= s.party.size() || s.battle || s.doubles || (e.asked && !e.changed))) ||
	    s.levelled >> partyLimit != 0) {
		return fail("the wild state has a damaged evolution");
	}
	if (on == 1) {
		s.evolving = e;
	}
	const auto made = r.get(2);
	for (std::uint64_t i = 0; i < made && !r.cut; ++i) {
		evolution::Evolved v;
		v.personality = static_cast<std::uint32_t>(r.get(4));
		v.trainerId = static_cast<std::uint32_t>(r.get(4));
		v.from = static_cast<std::uint16_t>(r.get(2));
		v.to = static_cast<std::uint16_t>(r.get(2));
		const auto copy = r.get(1);
		if (copy > 1) {
			return fail("the wild state has a damaged evolution");
		}
		v.copy = copy == 1;
		s.evolved.push_back(v);
	}
	return {};
}

// The rod in the water: a byte says whether, then its fields, then a byte for the Pokémon hooked and its battler.
void saveCast(std::vector<std::uint8_t> &out, const std::optional<fishing::Cast> &cast) {
	put(out, cast ? 1 : 0, 1);
	if (!cast) {
		return;
	}
	put(out, static_cast<std::uint8_t>(cast->rod), 1);
	put(out, static_cast<std::uint8_t>(cast->stage), 1);
	put(out, static_cast<std::uint8_t>(cast->end), 1);
	put(out, cast->frames, 2);
	put(out, cast->wait, 2);
	put(out, cast->hooked ? 1 : 0, 1);
	if (cast->hooked) {
		battle::saveBattler(out, *cast->hooked);
	}
}

Result<void> loadCast(Reader &r, std::optional<fishing::Cast> &cast) {
	const auto on = r.get(1);
	if (on > 1) {
		return fail("the wild state has a damaged cast");
	}
	if (on == 0) {
		return {};
	}
	const auto rod = r.get(1), stage = r.get(1), end = r.get(1);
	fishing::Cast c;
	c.frames = static_cast<std::uint16_t>(r.get(2));
	c.wait = static_cast<std::uint16_t>(r.get(2));
	const auto hooked = r.get(1);
	if (rod >= fishing::kRods || stage > static_cast<std::uint8_t>(fishing::Stage::Packing) ||
	    end > static_cast<std::uint8_t>(fishing::End::Landed) || hooked > 1) {
		return fail("the wild state has a damaged cast");
	}
	c.rod = static_cast<fishing::Rod>(rod);
	c.stage = static_cast<fishing::Stage>(stage);
	c.end = static_cast<fishing::End>(end);
	if (hooked == 1 && !r.cut) {
		auto b = battle::loadBattler(r.in, r.at);
		if (!b) {
			return std::unexpected(b.error());
		}
		c.hooked = *b;
	}
	cast = c;
	return {};
}

}  // namespace

std::vector<std::uint8_t> save(const State &s) {
	std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
	put(out, kVersion, 4);
	put(out, battle::kStateVersion, 4);  // the party's battlers go by it
	put(out, s.field.state, 4);
	put(out, s.steps, 1);
	put(out, s.repel, 1);
	saveRoamers(out, s);
	saveRadar(out, s);
	put(out, s.friendshipSteps, 2);
	put(out, s.party.size(), 1);
	for (const battle::Battler &b : s.party) {
		battle::saveBattler(out, b);
	}
	if (s.battle) {
		const std::vector<std::uint8_t> b = battle::save(*s.battle);
		put(out, b.size(), 4);
		out.insert(out.end(), b.begin(), b.end());
	} else {
		put(out, 0, 4);
	}
	put(out, s.fighting, 1);
	put(out, s.battleSeed ? 1 : 0, 1);
	put(out, s.battleSeed.value_or(0), 4);
	put(out, s.last ? static_cast<std::uint8_t>(*s.last) : 0, 1);
	put(out, s.trainer, 2);
	put(out, s.secondTrainer, 2);
	put(out, s.partner, 2);
	put(out, s.trainerId, 4);
	put(out, s.participants, 1);
	put(out, s.money, 4);
	put(out, s.badges, 1);
	put(out, s.respawn, 2);
	put(out, s.enemyMember, 1);
	for (const auto &pocket : s.bag) {
		put(out, pocket.size(), 2);
		for (const formats::ItemSlot &slot : pocket) {
			put(out, slot.item, 2);
			put(out, slot.count, 2);
		}
	}
	saveBoxes(out, s.boxes);
	put(out, s.caught.size(), 2);
	for (const Catch &k : s.caught) {
		put(out, k.personality, 4);
		put(out, k.ball, 2);
		put(out, k.place, 1);
		put(out, k.terrain ? 1 : 0, 1);
		put(out, k.terrain.value_or(0), 1);
		put(out, k.level, 1);
		put(out, k.eggPlace ? 1 : 0, 1);
		put(out, k.eggPlace.value_or(0), 2);
	}
	put(out, s.traded.size(), 2);
	for (const trade::Traded &t : s.traded) {
		put(out, t.personality, 4);
		for (std::uint16_t ch : t.trainerName) {
			put(out, ch, 2);
		}
		put(out, t.trainerGender, 1);
		put(out, t.language, 1);
		put(out, t.level, 1);
		out.insert(out.end(), t.contest.begin(), t.contest.end());
	}
	for (const DexBits *bits : {&s.dexCaught, &s.dexSeen}) {
		for (const std::uint8_t b : *bits) {
			put(out, b, 1);
		}
	}
	put(out, s.playTime.hours, 2);
	put(out, s.playTime.minutes, 1);
	put(out, s.playTime.seconds, 1);
	put(out, s.playTime.cycles, 4);
	put(out, s.battlePlace, 1);
	put(out, s.battleTerrain ? 1 : 0, 1);
	put(out, s.battleTerrain.value_or(0), 1);
	if (s.doubles) {
		const std::vector<std::uint8_t> d = battle::save(*s.doubles);
		put(out, d.size(), 4);
		out.insert(out.end(), d.begin(), d.end());
	} else {
		put(out, 0, 4);
	}
	put(out, s.doublesMembers[0], 1);
	put(out, s.doublesMembers[1], 1);
	put(out, (s.shift ? kShiftBit : 0u) | (s.switchOffered ? kOfferedBit : 0u), 1);
	// The party a Frontier battle set aside: its size + 1, 0 for none.
	put(out, s.keptParty ? s.keptParty->size() + 1 : 0, 1);
	for (const battle::Battler &b : s.keptParty.value_or(std::vector<battle::Battler>{})) {
		battle::saveBattler(out, b);
	}
	put(out, s.foughtParty.size(), 1);
	for (const battle::Battler &b : s.foughtParty) {
		battle::saveBattler(out, b);
	}
	for (const std::uint16_t item : s.foughtFoeItems) {
		put(out, item, 2);
	}
	put(out, s.foughtTurns, 4);
	saveEvolutions(out, s);
	saveCast(out, s.cast);
	put(out, checksum(out), 4);
	return out;
}

Result<State> load(std::span<const std::uint8_t> bytes) {
	if (bytes.size() < kMagic.size() + 8 || !std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) {
		return fail("not a wild state");
	}
	Reader r{bytes.first(bytes.size() - 4), kMagic.size()};
	Reader sum{bytes, bytes.size() - 4};
	if (sum.get(4) != checksum(bytes.first(bytes.size() - 4))) {
		return fail("the wild state is damaged");
	}
	if (r.get(4) != kVersion || r.get(4) != battle::kStateVersion) {
		return fail("a wild state of another version");
	}
	State s;
	s.field.state = static_cast<std::uint32_t>(r.get(4));
	s.steps = static_cast<std::uint8_t>(r.get(1));
	s.repel = static_cast<std::uint8_t>(r.get(1));
	if (auto roamed = loadRoamers(r, s); !roamed) {
		return std::unexpected(roamed.error());
	}
	if (auto shaken = loadRadar(r, s); !shaken) {
		return std::unexpected(shaken.error());
	}
	s.friendshipSteps = static_cast<std::uint16_t>(r.get(2));
	const auto members = r.get(1);
	if (members > partyLimit) {
		return fail("the wild state's party has more than six");
	}
	for (std::uint64_t i = 0; i < members && !r.cut; ++i) {
		auto b = battle::loadBattler(r.in, r.at);
		if (!b) {
			return std::unexpected(b.error());
		}
		s.party.push_back(*b);
	}
	const auto battleSize = r.get(4);
	if (battleSize > 0 && !r.cut) {
		if (battleSize > r.in.size() - r.at) {
			return fail("the wild state's battle is cut off");
		}
		auto b = battle::load(r.in.subspan(r.at, battleSize));
		if (!b) {
			return std::unexpected(b.error());
		}
		s.battle = *b;
		r.at += battleSize;
	}
	s.fighting = static_cast<std::uint8_t>(r.get(1));
	const auto pinned = r.get(1);
	const auto seed = static_cast<std::uint32_t>(r.get(4));
	const auto last = r.get(1);
	s.trainer = static_cast<std::uint16_t>(r.get(2));
	s.secondTrainer = static_cast<std::uint16_t>(r.get(2));
	s.partner = static_cast<std::uint16_t>(r.get(2));
	s.trainerId = static_cast<std::uint32_t>(r.get(4));
	s.participants = static_cast<std::uint8_t>(r.get(1));
	s.money = static_cast<std::uint32_t>(r.get(4));
	s.badges = static_cast<std::uint8_t>(r.get(1));
	s.respawn = static_cast<std::uint16_t>(r.get(2));
	s.enemyMember = static_cast<std::uint8_t>(r.get(1));
	for (std::size_t p = 0; p < formats::pocketCount && !r.cut; ++p) {
		const auto slots = r.get(2);
		if (slots > formats::pocketSlots[p]) {
			return fail("the wild state's bag has a pocket over its size");
		}
		for (std::uint64_t i = 0; i < slots && !r.cut; ++i) {
			const auto item = static_cast<std::uint16_t>(r.get(2));
			s.bag[p].push_back({item, static_cast<std::uint16_t>(r.get(2))});
		}
	}
	if (auto boxed = loadBoxes(r, s.boxes); !boxed) {
		return std::unexpected(boxed.error());
	}
	const auto catches = r.get(2);
	if (catches > partyLimit + boxes::kSlotCount) {
		return fail("the wild state has more catches than room");
	}
	bool badCatch = false;
	for (std::uint64_t i = 0; i < catches && !r.cut; ++i) {
		Catch k;
		k.personality = static_cast<std::uint32_t>(r.get(4));
		k.ball = static_cast<std::uint16_t>(r.get(2));
		k.place = static_cast<std::uint8_t>(r.get(1));
		const auto known = r.get(1);
		const auto terrain = static_cast<std::uint8_t>(r.get(1));
		k.level = static_cast<std::uint8_t>(r.get(1));
		const auto egg = r.get(1);
		const auto eggPlace = static_cast<std::uint16_t>(r.get(2));
		badCatch = badCatch || known > 1 || egg > 1;
		if (egg == 1) {
			k.eggPlace = eggPlace;
		}
		if (known == 1) {
			k.terrain = terrain;
		}
		s.caught.push_back(k);
	}
	const std::uint64_t trades = r.get(2);
	for (std::uint64_t i = 0; i < trades && !r.cut; ++i) {
		trade::Traded t;
		t.personality = static_cast<std::uint32_t>(r.get(4));
		for (std::uint16_t &ch : t.trainerName) {
			ch = static_cast<std::uint16_t>(r.get(2));
		}
		t.trainerGender = static_cast<std::uint8_t>(r.get(1));
		t.language = static_cast<std::uint8_t>(r.get(1));
		t.level = static_cast<std::uint8_t>(r.get(1));
		for (std::uint8_t &c : t.contest) {
			c = static_cast<std::uint8_t>(r.get(1));
		}
		s.traded.push_back(t);
	}
	for (DexBits *bits : {&s.dexCaught, &s.dexSeen}) {
		for (std::uint8_t &b : *bits) {
			b = static_cast<std::uint8_t>(r.get(1));
		}
	}
	s.playTime.hours = static_cast<std::uint16_t>(r.get(2));
	s.playTime.minutes = static_cast<std::uint8_t>(r.get(1));
	s.playTime.seconds = static_cast<std::uint8_t>(r.get(1));
	s.playTime.cycles = static_cast<std::uint32_t>(r.get(4));
	if (s.playTime.cycles >= cyclesPerSecond) {
		return fail("the wild state's play time has a second's cycles or more");
	}
	s.battlePlace = static_cast<std::uint8_t>(r.get(1));
	const auto battleKnown = r.get(1);
	const auto battleTerrain = static_cast<std::uint8_t>(r.get(1));
	if (badCatch || battleKnown > 1) {
		return fail("the wild state has a damaged terrain or egg byte");
	}
	if (battleKnown == 1) {
		s.battleTerrain = battleTerrain;
	}
	const auto doublesSize = r.get(4);
	if (doublesSize > 0 && !r.cut) {
		if (doublesSize > r.in.size() - r.at) {
			return fail("the wild state's double battle is cut off");
		}
		auto d = battle::load(r.in.subspan(r.at, doublesSize));
		if (!d) {
			return std::unexpected(d.error());
		}
		s.doubles = *d;
		r.at += doublesSize;
	}
	s.doublesMembers = {static_cast<std::uint8_t>(r.get(1)), static_cast<std::uint8_t>(r.get(1))};
	const auto style = r.get(1);
	s.shift = (style & kShiftBit) != 0;
	s.switchOffered = (style & kOfferedBit) != 0;
	if (const auto kept = r.get(1); kept > partyLimit + 1) {
		return fail("the wild state's party set aside has more than six");
	} else if (kept != 0) {
		s.keptParty.emplace();
		for (std::uint64_t i = 1; i < kept && !r.cut; ++i) {
			auto b = battle::loadBattler(r.in, r.at);
			if (!b) {
				return std::unexpected(b.error());
			}
			s.keptParty->push_back(*b);
		}
	}
	const auto fought = r.get(1);
	if (fought > partyLimit) {
		return fail("the wild state's copies of a Frontier battle are more than six");
	}
	for (std::uint64_t i = 0; i < fought && !r.cut; ++i) {
		auto b = battle::loadBattler(r.in, r.at);
		if (!b) {
			return std::unexpected(b.error());
		}
		s.foughtParty.push_back(*b);
	}
	for (std::uint16_t &item : s.foughtFoeItems) {
		item = static_cast<std::uint16_t>(r.get(2));
	}
	s.foughtTurns = static_cast<std::uint32_t>(r.get(4));
	if (auto evolutions = loadEvolutions(r, s); !evolutions) {
		return std::unexpected(evolutions.error());
	}
	if (auto rod = loadCast(r, s.cast); !rod) {
		return std::unexpected(rod.error());
	}
	if (r.cut || r.at != r.in.size()) {
		return fail("the wild state is cut off or too long");
	}
	if (pinned > 1 || (last != 0 && last != 1 && last != 2 && last != 4 && last != 8) || (s.battle && s.fighting >= s.party.size()) || (s.trainer != 0 && !s.battle && !s.doubles) || ((s.secondTrainer != 0 || s.partner != 0) && !s.doubles) ||
	    (s.battle && s.doubles) ||
	    (s.doubles && (s.doublesMembers[0] >= s.party.size() || s.doublesMembers[1] >= s.party.size())) ||
	    s.boxes.current >= boxes::kBoxCount || style > (kShiftBit | kOfferedBit) ||
	    (s.switchOffered && (!s.shift || !s.battle)) || (s.keptParty && !s.battle)) {
		return fail("the wild state has a damaged field");
	}
	if (pinned == 1) {
		s.battleSeed = seed;
	}
	if (last != 0) {
		s.last = static_cast<Outcome>(last);
	}
	return s;
}

}  // namespace pt::sim::wild
