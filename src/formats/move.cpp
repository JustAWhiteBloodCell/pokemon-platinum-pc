#include "formats/move.h"

#include <set>
#include <string>
#include <utility>

namespace pt::formats::move {

namespace {

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

}  // namespace

Result<Move> readMove(Bytes r) {
	if (r.size() != recordSize) {
		return fail("move: a record of " + std::to_string(r.size()) + " bytes, not 16");
	}
	Move m;
	m.effect = rom::le16(r, 0);
	m.kind = r[2];
	m.power = r[3];
	m.type = r[4];
	m.accuracy = r[5];
	m.pp = r[6];
	m.effectChance = r[7];
	m.target = rom::le16(r, 8);
	m.priority = static_cast<std::int8_t>(r[10]);
	m.flags = r[11];
	m.contestEffect = r[12];
	m.contestKind = r[13];
	if (m.kind > 2 || m.type >= typeCount || m.accuracy > 100 || m.effectChance > 100 || rom::le16(r, 14) != 0 ||
		(m.target & (m.target - 1)) != 0) {
		return fail("move: a field out of its range");
	}
	return m;
}

Result<TypeTable> readTypeTable(Bytes b, std::size_t at) {
	TypeTable t;
	bool split = false;
	for (;; at += 3) {
		if (!rom::fits(b, at, 3)) {
			return fail("type table: no end mark");
		}
		if (b[at] == 0xFF && b[at + 1] == 0xFF) {
			break;
		}
		if (b[at] == 0xFE && b[at + 1] == 0xFE) {
			if (split) {
				return fail("type table: two split marks");
			}
			split = true;
			t.split = t.rows.size();
			continue;
		}
		const TypeRow row{b[at], b[at + 1], b[at + 2]};
		if (row.attacker >= typeCount || row.defender >= typeCount || (row.factor != 0 && row.factor != 5 && row.factor != 20)) {
			return fail("type table: a row out of range");
		}
		t.rows.push_back(row);
	}
	if (!split) {
		t.split = t.rows.size();
	}
	std::set<std::pair<int, int>> pairs;
	for (const TypeRow &row : t.rows) {
		if (!pairs.insert({row.attacker, row.defender}).second) {
			return fail("type table: a pair twice");
		}
	}
	return t;
}

}  // namespace pt::formats::move
