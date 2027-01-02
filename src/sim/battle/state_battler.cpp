// A battler as bytes, in a battle's state and in a party kept beside one.
#include <algorithm>

#include "sim/battle/state.h"
#include "sim/battle/state_bytes.h"

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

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
	for (std::uint32_t word : {b.status, b.condition, b.moveEffects, b.counters, b.experience}) {
		put(out, word, 4);
	}
	put(out, b.called, 2);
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
	for (std::uint32_t *word : {&b.status, &b.condition, &b.moveEffects, &b.counters, &b.experience}) {
		*word = static_cast<std::uint32_t>(get(bytes, at, 4));
	}
	b.called = static_cast<std::uint16_t>(get(bytes, at, 2));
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

}  // namespace pt::sim::battle
