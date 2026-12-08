#include "sim/battle/data.h"

#include <algorithm>
#include <format>
#include "fs/tree.h"

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

using formats::move::Move;
using formats::move::TypeTable;

}  // namespace

bool usable(const Battler &b, std::size_t slot) {
	return b.moves[slot] != 0 && b.pp[slot] > 0;
}

Result<const Move *> moveOf(const Data &data, std::uint16_t id) {
	if (id == 0 || id >= data.moves.size()) {
		return fail(std::format("battle: no move {}", id));
	}
	return &data.moves[id];
}

// The slot a battler in Bide's turns must use, the first holding a move of effect 26 (battle.md, Bide).
std::optional<std::uint8_t> bideSlot(const Battler &b, const Data &data) {
	if ((b.condition & bideTurns) == 0) {
		return std::nullopt;
	}
	for (std::uint8_t s = 0; s < 4; ++s) {
		if (b.moves[s] != 0 && b.moves[s] < data.moves.size() && data.moves[b.moves[s]].effect == effect::bide) {
			return s;
		}
	}
	return std::nullopt;
}

bool statLowering(const Move &m) {
	return m.effect == effect::lowerAttack || m.effect == effect::lowerDefence;
}

std::optional<StatChange> statChange(const Move &m) {
	// battle.md, Stat-stage moves: the effects with a stat-stage script; the numbers between them are other scripts.
	switch (m.effect) {
	case effect::raiseAttack: return StatChange{Attack, 1, true};
	case effect::raiseDefence: return StatChange{Defence, 1, true};
	case effect::raiseSpAttack: return StatChange{SpAttack, 1, true};
	case effect::raiseEvasion: return StatChange{Evasion, 1, true};
	case effect::lowerAttack: return StatChange{Attack, -1, false};
	case effect::lowerDefence: return StatChange{Defence, -1, false};
	case effect::lowerSpeed: return StatChange{Speed, -1, false};
	case effect::lowerAccuracy: return StatChange{Accuracy, -1, false};
	case effect::lowerEvasion: return StatChange{Evasion, -1, false};
	case effect::sharplyRaiseAttack: return StatChange{Attack, 2, true};
	case effect::sharplyRaiseDefence: return StatChange{Defence, 2, true};
	case effect::sharplyRaiseSpeed: return StatChange{Speed, 2, true};
	case effect::sharplyRaiseSpAttack: return StatChange{SpAttack, 2, true};
	case effect::sharplyRaiseSpDefence: return StatChange{SpDefence, 2, true};
	case effect::harshlyLowerAttack: return StatChange{Attack, -2, false};
	case effect::harshlyLowerDefence: return StatChange{Defence, -2, false};
	case effect::harshlyLowerSpeed: return StatChange{Speed, -2, false};
	case effect::harshlyLowerSpDefence: return StatChange{SpDefence, -2, false};
	case effect::defenseCurl: return StatChange{Defence, 1, true};  // Defense Curl
	case effect::calmMind: return StatChange{SpAttack, 1, true, SpDefence};  // Calm Mind
	default: return std::nullopt;
	}
}

bool damaging(const Move &m) {
	return (m.effect == effect::plainDamage || m.effect == effect::priorityDamage || m.effect == effect::paralysisChance ||
	        m.effect == effect::confusionChance || m.effect == effect::drain || m.effect == effect::flinchChance || m.effect == effect::recoil || m.effect == effect::neverMiss || m.effect == effect::poisonChance ||
	        m.effect == effect::burnChance || m.effect == effect::burnAndThaw || m.effect == effect::stomp || m.effect == effect::trap || m.effect == effect::twister ||
	        m.effect == effect::iceFang ||
	        (m.effect >= effect::lowerAttackChance && m.effect <= effect::lowerAccuracyChance)) &&
	       m.kind != 2 &&
	       m.power > 0;
}

Result<Data> readData(const rom::Image &image) {
	const fs::Tree tree(image);
	auto archive = tree.archive("poketool/waza/pl_waza_tbl.narc");
	if (!archive) {
		return std::unexpected(archive.error());
	}
	Data data;
	data.moves.resize(archive->size());
	for (std::size_t i = 1; i < archive->size(); ++i) {  // member 0 is no move
		auto bytes = archive->member(i);
		auto m = bytes ? formats::move::readMove(*bytes) : Result<Move>(std::unexpected(bytes.error()));
		if (!m) {
			return fail(std::format("move {}: {}", i, m.error().message));
		}
		data.moves[i] = *m;
	}
	const auto &overlays = image.overlays();
	const auto ov = std::find_if(overlays.begin(), overlays.end(), [](const rom::Overlay &o) {
		return o.id == formats::move::typeTableOverlay;
	});
	if (ov == overlays.end() || ov->compressed) {
		return fail("battle: the type table's overlay is missing or compressed");
	}
	auto code = image.file(ov->fileId);
	if (!code) {
		return std::unexpected(code.error());
	}
	auto types = formats::move::readTypeTable(*code, formats::move::typeTableAddress - ov->ramAddress);
	if (!types) {
		return std::unexpected(types.error());
	}
	data.types = std::move(*types);
	if (lossRatesAddress < ov->ramAddress || !rom::fits(*code, lossRatesAddress - ov->ramAddress, data.lossRates.size())) {
		return fail("battle: the loss rates lie outside the type table's overlay");
	}
	std::copy_n(code->begin() + (lossRatesAddress - ov->ramAddress), data.lossRates.size(), data.lossRates.begin());
	auto personal = tree.archive("poketool/personal/pl_personal.narc");
	auto learnsets = tree.archive("poketool/personal/wotbl.narc");
	auto items = tree.archive("itemtool/itemdata/pl_item_data.narc");
	if (!personal || !learnsets || !items) {
		return std::unexpected(!personal ? personal.error() : !learnsets ? learnsets.error() : items.error());
	}
	constexpr std::size_t speciesCount = 494;  // 0 and 1-493 (species.md)
	if (personal->size() < speciesCount || learnsets->size() < speciesCount) {
		return fail("battle: fewer species records or learnsets than species");
	}
	data.species.resize(speciesCount);
	data.learnsets.resize(speciesCount);
	for (std::size_t i = 1; i < speciesCount; ++i) {
		auto p = personal->member(i);
		auto record = p ? formats::readSpecies(*p, items->size()) : Result<formats::SpeciesRecord>(std::unexpected(p.error()));
		auto l = learnsets->member(i);
		auto learned = l ? formats::readLearnset(*l, data.moves.size())
		                 : Result<std::vector<formats::LearnedMove>>(std::unexpected(l.error()));
		if (!record || !learned) {
			return fail(std::format("species {}: {}", i, (!record ? record.error() : learned.error()).message));
		}
		data.species[i] = *record;
		data.learnsets[i] = std::move(*learned);
	}
	auto growth = tree.archive("poketool/personal/pl_growtbl.narc");
	if (!growth) {
		return std::unexpected(growth.error());
	}
	for (std::size_t i = 0; i < growth->size(); ++i) {
		auto m = growth->member(i);
		auto table = m ? formats::readExperienceTable(*m) : Result<formats::ExperienceTable>(std::unexpected(m.error()));
		if (!table) {
			return fail(std::format("growth table {}: {}", i, table.error().message));
		}
		data.growth.push_back(*table);
	}
	auto records = tree.archive("poketool/trainer/trdata.narc");
	auto parties = tree.archive("poketool/trainer/trpoke.narc");
	if (!records || !parties) {
		return std::unexpected(!records ? records.error() : parties.error());
	}
	if (records->size() != parties->size()) {
		return fail("battle: the trainer and party archives differ in size");
	}
	std::uint8_t classes = 0;
	for (std::size_t i = 0; i < records->size(); ++i) {
		auto r = records->member(i);
		auto t = r ? formats::trainer::readTrainer(*r) : Result<formats::trainer::Trainer>(std::unexpected(r.error()));
		auto p = parties->member(i);
		auto party = t && p ? formats::trainer::readParty(*p, *t)
		                    : Result<std::vector<formats::trainer::Member>>(std::unexpected(Error{"unread"}));
		if (!t || !party) {
			return fail(std::format("trainer {}: {}", i, (!t ? t.error() : party.error()).message));
		}
		classes = std::max<std::uint8_t>(classes, static_cast<std::uint8_t>(t->trainerClass + 1));
		data.trainers.push_back(*t);
		data.parties.push_back(std::move(*party));
	}
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size() || classGendersAddress < arm9.ramAddress ||
	    !rom::fits(image.bytes().subspan(arm9.romOffset, arm9.size), classGendersAddress - arm9.ramAddress, classes)) {
		return fail("battle: the trainer class table lies outside the ARM9 code");
	}
	const auto table = image.bytes().subspan(arm9.romOffset + (classGendersAddress - arm9.ramAddress), classes);
	data.classGenders.assign(table.begin(), table.end());
	if (prizeRatesAddress < ov->ramAddress || !rom::fits(*code, prizeRatesAddress - ov->ramAddress, classes)) {
		return fail("battle: the prize rates lie outside the type table's overlay");
	}
	const auto rates = code->subspan(prizeRatesAddress - ov->ramAddress, classes);
	data.prizeRates.assign(rates.begin(), rates.end());
	return data;
}

}  // namespace pt::sim::battle
