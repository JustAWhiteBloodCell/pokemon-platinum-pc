#include "apps/time_machine_memory.h"

#include <cstddef>
#include <utility>

namespace pt::apps {

namespace {

// The version, the entry, the three bags' places, then the battle (all 0 out of one) and the panel, in save()'s order.
constexpr std::uint8_t kVersion = 1;
constexpr std::size_t kBagBytes = 2 * kPocketCount + 1;
constexpr std::size_t kBattleBytes = 1 + 1 + 1 + 4 + 1;
constexpr std::size_t kPanelBytes = 1 + 1 + 1 + 4 + 4 + 1;
constexpr std::size_t kBytes = 1 + 1 + 3 * kBagBytes + kBattleBytes + kPanelBytes;
constexpr std::uint8_t kHitSaid = 1, kHalfSaid = 2, kLastSaid = 4, kLastHalfSaid = 8, kAllSaid = 0xF;
constexpr std::uint8_t kPlaces = 4;  // of the commands and of the moves

void put32(std::vector<std::uint8_t> &out, std::uint32_t v) {
	for (int shift = 0; shift < 32; shift += 8) {
		out.push_back(static_cast<std::uint8_t>(v >> shift));
	}
}

void put(std::vector<std::uint8_t> &out, const PocketMemory &m) {
	for (const PocketPlace &p : m.places) {
		out.push_back(p.scroll);
		out.push_back(p.row);
	}
	out.push_back(m.pocket);
}

}  // namespace

std::vector<std::uint8_t> PlayMemory::save() const {
	std::vector<std::uint8_t> out{kVersion, std::to_underlying(entry)};
	put(out, bag);
	put(out, shop);
	put(out, battleBag);
	const BattleCursors b = battle.value_or(BattleCursors{});
	const TrainerLines::Said &said = b.said;
	out.push_back(battle ? 1 : 0);
	out.push_back(b.command);
	out.push_back(b.move);
	put32(out, said.hits);
	out.push_back(static_cast<std::uint8_t>((said.hit ? kHitSaid : 0) | (said.half ? kHalfSaid : 0) |
											(said.last ? kLastSaid : 0) | (said.lastHalf ? kLastHalfSaid : 0)));
	out.push_back(panel.shown ? 1 : 0);
	out.push_back(panel.button);
	out.push_back(std::to_underlying(panel.roulette.phase));
	put32(out, panel.roulette.angle);
	put32(out, panel.roulette.speed);
	out.push_back(panel.roulette.delay);
	return out;
}

rom::Result<PlayMemory> PlayMemory::load(std::span<const std::uint8_t> bytes) {
	const auto fail = [](const char *why) { return std::unexpected(rom::Error{std::string("what the screens remember: ") + why}); };
	if (bytes.size() != kBytes || bytes[0] != kVersion) {
		return fail("of another version, or cut off");
	}
	std::size_t at = 1;
	const auto next = [&] { return bytes[at++]; };
	const auto next32 = [&] {
		std::uint32_t v = 0;
		for (int shift = 0; shift < 32; shift += 8) {
			v |= std::uint32_t{next()} << shift;
		}
		return v;
	};
	PlayMemory out;
	const std::uint8_t entry = next();
	bool good = entry <= std::to_underlying(FieldEntry::Retire);
	out.entry = static_cast<FieldEntry>(entry);
	for (PocketMemory *m : {&out.bag, &out.shop, &out.battleBag}) {
		for (PocketPlace &p : m->places) {  // openPocketScreen fits each place to its list
			p.scroll = next();
			p.row = next();
		}
		m->pocket = next();
		good = good && m->pocket < kPocketCount;
	}
	const std::uint8_t inBattle = next();
	BattleCursors b;
	b.command = next();
	b.move = next();
	b.said.hits = next32();
	const std::uint8_t said = next();
	b.said.hit = (said & kHitSaid) != 0;
	b.said.half = (said & kHalfSaid) != 0;
	b.said.last = (said & kLastSaid) != 0;
	b.said.lastHalf = (said & kLastHalfSaid) != 0;
	good = good && inBattle <= 1 && b.command < kPlaces && b.move < kPlaces && said <= kAllSaid;
	if (inBattle == 1) {
		out.battle = b;
	}
	const std::uint8_t shown = next();
	out.panel.shown = shown == 1;
	out.panel.button = next();
	const std::uint8_t phase = next();
	out.panel.roulette.phase = static_cast<Roulette::Phase>(phase);
	out.panel.roulette.angle = next32();
	out.panel.roulette.speed = next32();
	out.panel.roulette.delay = next();
	good = good && shown <= 1 && phase <= std::to_underlying(Roulette::Phase::Braking) &&
		   out.panel.roulette.angle < kRouletteTurn && out.panel.roulette.speed <= kRouletteTopSpeed;
	if (!good) {
		return fail("a value is out of range");
	}
	return out;
}

}  // namespace pt::apps
