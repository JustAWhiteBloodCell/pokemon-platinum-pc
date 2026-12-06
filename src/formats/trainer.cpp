#include "formats/trainer.h"

#include <string>
#include <utility>

namespace pt::formats::trainer {

namespace {

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

}  // namespace

Result<Trainer> readTrainer(Bytes r) {
	if (r.size() != recordSize) {
		return fail("trainer: a record of " + std::to_string(r.size()) + " bytes, not 20");
	}
	if (r[0] > 3 || r[2] != 0 || r[3] > 6 || (r[16] != 0 && r[16] != 2) || r[17] != 0 || r[18] != 0 || r[19] != 0) {
		return fail("trainer: a field out of its range");
	}
	Trainer t;
	t.partyMoves = (r[0] & 1) != 0;
	t.partyItems = (r[0] & 2) != 0;
	t.trainerClass = r[1];
	t.count = r[3];
	for (std::size_t k = 0; k < 4; ++k) {
		t.items[k] = rom::le16(r, 4 + 2 * k);
	}
	t.aiFlags = rom::le32(r, 12);
	t.battleKind = r[16];
	return t;
}

Result<std::vector<Member>> readParty(Bytes p, const Trainer &t) {
	const std::size_t entry = std::size_t{8} + (t.partyItems ? 2u : 0u) + (t.partyMoves ? 8u : 0u);
	const std::size_t size = std::size_t{t.count == 0 ? 1u : t.count} * entry;
	if (p.size() != size + (4 - size % 4) % 4) {
		return fail("party: " + std::to_string(p.size()) + " bytes for " + std::to_string(t.count) + " entries of " +
					std::to_string(entry));
	}
	std::vector<Member> out;
	for (std::size_t k = 0; k < t.count; ++k) {
		const std::size_t at = k * entry;
		Member m;
		m.difficulty = p[at];
		m.byte1 = p[at + 1];
		m.level = rom::le16(p, at + 2);
		const std::uint16_t species = rom::le16(p, at + 4);
		m.species = species & 0x3FF;
		m.form = static_cast<std::uint8_t>(species >> 10);
		std::size_t next = at + 6;
		if (t.partyItems) {
			m.item = rom::le16(p, next);
			next += 2;
		}
		if (t.partyMoves) {
			std::array<std::uint16_t, 4> moves{};
			for (std::size_t j = 0; j < 4; ++j) {
				moves[j] = rom::le16(p, next + 2 * j);
			}
			m.moves = moves;
			next += 8;
		}
		m.last = rom::le16(p, next);
		if (m.level < 1 || m.level > 100 || m.species < 1 || m.species > 493) {
			return fail("party: member " + std::to_string(k) + " has a level or species out of range");
		}
		out.push_back(m);
	}
	return out;
}

}  // namespace pt::formats::trainer
