#include "sim/battle/data.h"
#include "sim/battle/held_items.h"

#include <algorithm>
#include <array>
#include <format>
#include "formats/dex.h"
#include "formats/item.h"
#include "fs/tree.h"

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

using formats::move::Move;
using formats::move::TypeTable;

}  // namespace

bool healBarred(const Battler &battler, std::uint16_t move) {
	return (battler.moveEffects & kHealBlocked) != 0 && std::ranges::contains(kHealBarred, move);
}

bool usable(const Battler &b, std::size_t slot) {
	return b.moves[slot] != 0 && b.pp[slot] > 0 && !healBarred(b, b.moves[slot]);
}

bool struggles(const Battler &b) {
	for (std::size_t slot = 0; slot < b.moves.size(); ++slot) {
		if (usable(b, slot)) {
			return false;
		}
	}
	return true;
}

Result<const Move *> moveOf(const Data &data, std::uint16_t id) {
	if (id == 0 || id >= data.moves.size()) {
		return fail(std::format("battle: no move {}", id));
	}
	return &data.moves[id];
}

// The condition bits that take a battler's choice from it, and the effect of the move it must use
// (battle-moves.md, Bide; Recharge). The charge lock is one bit for all its moves: `mark`, in the move-effect word, says
// which of those a battler that knows two is using.
struct Lock {
	std::uint32_t bits;
	Effect effect;
	std::uint32_t mark = 0;
};
constexpr std::uint32_t kHidingMarks = kInAir | kUnderground | kUnderwater | kVanished;
constexpr std::array<Lock, 14> kLocks{{
	{kBideTurns, Effect::Bide},
	{kRecharging, Effect::Recharge},
	{kRollLock, Effect::Rollout},
	{kUproarTurns, Effect::Uproar},
	{kRampageTurns, Effect::Rampage},
	{kChargeLock, Effect::Bounce, kInAir},
	{kChargeLock, Effect::Fly, kInAir},
	{kChargeLock, Effect::Dig, kUnderground},
	{kChargeLock, Effect::Dive, kUnderwater},
	{kChargeLock, Effect::ShadowForce, kVanished},
	{kChargeLock, Effect::SolarBeam},
	{kChargeLock, Effect::RazorWind},
	{kChargeLock, Effect::SkullBash},
	{kChargeLock, Effect::SkyAttack},
}};

bool heldByCalled(const Battler &b) {
	return b.called != 0 && std::ranges::any_of(kLocks, [&](const Lock &row) { return (b.condition & row.bits) != 0; });
}

std::uint16_t moveIn(const Battler &b, std::uint8_t slot) {
	return slot == kStruggleSlot ? raw(MoveId::Struggle) : heldByCalled(b) ? b.called : b.moves[slot];
}

// The moves that call another: the slot of one stands for the move it called.
constexpr std::array kCallers{Effect::Metronome, Effect::Copycat, Effect::Assist, Effect::MirrorMove};

std::optional<std::uint8_t> lockedSlot(const Battler &b, const Data &data) {
	if (heldByCalled(b)) {
		const auto at = std::ranges::find_if(b.moves, [&](std::uint16_t id) {
			return id < data.moves.size() && std::ranges::contains(kCallers, static_cast<Effect>(data.moves[id].effect));
		});
		return static_cast<std::uint8_t>(at == b.moves.end() ? 0 : at - b.moves.begin());
	}
	const std::uint32_t marked = b.moveEffects & kHidingMarks;
	for (const auto &[bits, effect, mark] : kLocks) {
		if ((b.condition & bits) == 0 || (bits == kChargeLock && marked != 0 && (marked & mark) == 0)) {
			continue;
		}
		for (std::uint8_t s = 0; s < 4; ++s) {
			if (b.moves[s] != 0 && b.moves[s] < data.moves.size() && data.moves[b.moves[s]].effect == effect) {
				return s;
			}
		}
	}
	return std::nullopt;
}

// Whether the battler is between the turns of a two-turn move with `effect`.
static bool between(const Battler &b, const Data &data, Effect effect) {
	const auto slot = lockedSlot(b, data);
	if (!slot || (b.condition & kBideTurns) != 0) {
		return false;
	}
	const std::uint16_t move = moveIn(b, *slot);
	return move < data.moves.size() && data.moves[move].effect == effect;
}

bool airborne(const Battler &b, const Data &data) {
	return between(b, data, Effect::Bounce) || between(b, data, Effect::Fly);
}

bool underground(const Battler &b, const Data &data) {
	return between(b, data, Effect::Dig);
}

bool underwater(const Battler &b, const Data &data) {
	return between(b, data, Effect::Dive);
}

void comeBack(Battler &b) {
	b.condition &= ~kChargeLock;
	b.moveEffects &= ~kHidingMarks;
}

bool vanished(const Battler &b, const Data &data) {
	return between(b, data, Effect::ShadowForce);
}

namespace {

// The abilities the engine does not play (battle.md, Abilities): each has an effect the engine neither plays
// nor refuses where it acts, so a battler with one refuses the battle. Those after act only in a double
// battle (beside a partner) or with a held item, and are refused only then.
constexpr std::array kUnplayedAbilities{
	Ability::ColorChange, Ability::WonderGuard,
	Ability::Forecast,
	Ability::Download, Ability::IronFist, Ability::PoisonHeal,
	Ability::TintedLens, Ability::SlowStart, Ability::BadDreams};
constexpr std::array kPartnerAbilities{Ability::Plus, Ability::Minus};

}  // namespace

std::uint32_t statusKept(const Battler &b) {
	return b.ability == raw(Ability::NaturalCure) ? 0 : b.status & ~kToxicCounter;
}

bool abilityActsInDoubles(std::uint8_t ability) {
	constexpr std::array<Ability, 0> kSinglesOnly{};  // none now: Pressure is played in both (battle-doubles.md)
	return !std::ranges::contains(kSinglesOnly, static_cast<Ability>(ability));
}

bool abilityPlayed(const Battler &b, bool doubles) {
	const auto a = static_cast<Ability>(b.ability);
	return !std::ranges::contains(kUnplayedAbilities, a) &&
	       !(doubles && std::ranges::contains(kPartnerAbilities, a)) &&
	       !(b.item != 0 && a == Ability::Unburden);
}

bool lastResortReady(const Battler &b, std::size_t used) {
	const auto known =
	    static_cast<std::size_t>(std::ranges::find(b.moves, std::uint16_t{0}) - b.moves.begin());
	return known >= kLastResortFewest && used + 1 >= known;
}

std::size_t usedCount(const std::array<std::uint16_t, 4> &usedMoves) {
	return static_cast<std::size_t>(std::ranges::find(usedMoves, std::uint16_t{0}) - usedMoves.begin());
}

void noteUsed(std::array<std::uint16_t, 4> &usedMoves, std::uint16_t id, const Move &m) {
	const std::size_t used = usedCount(usedMoves);
	if (m.effect == Effect::LastResort || used == usedMoves.size() ||
	    std::ranges::contains(usedMoves.begin(), usedMoves.begin() + static_cast<std::ptrdiff_t>(used), id)) {
		return;
	}
	usedMoves[used] = id;
}

bool statLowering(const Move &m) {
	return m.effect == Effect::LowerAttack || m.effect == Effect::LowerDefence;
}

std::optional<StatChange> statChange(const Move &m) {
	// battle.md, Stat-stage moves: the effects with a stat-stage script; the numbers between them are other scripts.
	switch (static_cast<Effect>(m.effect)) {
	case Effect::RaiseAttack: return StatChange{Attack, 1, true};
	case Effect::RaiseDefence: return StatChange{Defence, 1, true};
	case Effect::RaiseSpAttack: return StatChange{SpAttack, 1, true};
	case Effect::RaiseEvasion: return StatChange{Evasion, 1, true};
	case Effect::Minimize: return StatChange{Evasion, 1, true};
	case Effect::LowerAttack: return StatChange{Attack, -1, false};
	case Effect::LowerDefence: return StatChange{Defence, -1, false};
	case Effect::LowerSpeed: return StatChange{Speed, -1, false};
	case Effect::LowerAccuracy: return StatChange{Accuracy, -1, false};
	case Effect::LowerEvasion: return StatChange{Evasion, -1, false};
	case Effect::SharplyRaiseAttack: return StatChange{Attack, 2, true};
	case Effect::SharplyRaiseDefence: return StatChange{Defence, 2, true};
	case Effect::SharplyRaiseSpeed: return StatChange{Speed, 2, true};
	case Effect::SharplyRaiseSpAttack: return StatChange{SpAttack, 2, true};
	case Effect::SharplyRaiseSpDefence: return StatChange{SpDefence, 2, true};
	case Effect::HarshlyLowerAttack: return StatChange{Attack, -2, false};
	case Effect::HarshlyLowerDefence: return StatChange{Defence, -2, false};
	case Effect::HarshlyLowerSpeed: return StatChange{Speed, -2, false};
	case Effect::HarshlyLowerSpDefence: return StatChange{SpDefence, -2, false};
	case Effect::Captivate: return StatChange{SpAttack, -2, false};
	case Effect::DefenseCurl: return StatChange{Defence, 1, true};  // Defense Curl
	case Effect::CosmicPower: return StatChange{Defence, 1, true, SpDefence};  // Cosmic Power
	case Effect::CalmMind: return StatChange{SpAttack, 1, true, SpDefence};  // Calm Mind
	case Effect::DragonDance: return StatChange{Attack, 1, true, Speed};    // Dragon Dance
	case Effect::Tickle: return StatChange{Attack, -1, false, Defence};
	default: return std::nullopt;
	}
}

bool lowersByChance(const Move &m) {
	return m.effect >= raw(Effect::LowerAttackChance) && m.effect <= raw(Effect::LowerAccuracyChance);
}

// The effects of moves that deal the formula's damage once, with what follows the hit (battle.md, Damage).
constexpr std::array kDamagingEffects{
    Effect::PlainDamage, Effect::PriorityDamage, Effect::ParalysisChance, Effect::ConfusionChance, Effect::Drain,
    Effect::FlinchChance, Effect::Recoil,       Effect::RecoilThird, Effect::FlareBlitz, Effect::HeadSmash, Effect::Surf,     Effect::LowerOwnDefences, Effect::Superpower, Effect::Facade, Effect::HammerArm, Effect::NeverMiss,
    Effect::VitalThrow, Effect::FireFang, Effect::ThunderFang, Effect::PoisonFang, Effect::CrossPoison, Effect::TriAttack, Effect::OneHitKnockOut,
    Effect::PoisonChance, Effect::BurnChance,   Effect::BurnAndThaw,     Effect::Stomp,           Effect::Trap,
    Effect::Twister,      Effect::IceFang,        Effect::CrashOnMiss,     Effect::Pursuit,         Effect::GyroBall,
    Effect::FakeOut,      Effect::RaiseAllChance, Effect::WakeUpSlap,   Effect::WeightPower, Effect::RaiseAttackChance, Effect::HighCritical,
    Effect::Earthquake, Effect::Revenge, Effect::SuckerPunch, Effect::Recharge, Effect::FreezeChance, Effect::Flail,
    Effect::SkyUppercut,
    Effect::Gust, Effect::Magnitude, Effect::Rage, Effect::HiddenPower, Effect::Selfdestruct, Effect::Rollout, Effect::SpitUp, Effect::Return, Effect::Frustration,
    Effect::FalseSwipe, Effect::RapidSpin, Effect::Snore, Effect::Thief, Effect::Thunder, Effect::Blizzard,
    Effect::Payback, Effect::Assurance, Effect::BrickBreak, Effect::Bounce, Effect::Dig, Effect::Dive, Effect::Fly, Effect::ShadowForce, Effect::DreamEater, Effect::FuryCutter, Effect::BugBite,
    Effect::KnockOff, Effect::UTurn, Effect::BeatUp,
    Effect::Chatter, Effect::Uproar, Effect::Rampage, Effect::Brine, Effect::Spout, Effect::Punishment, Effect::RaiseDefenceChance,
    Effect::Whirlpool, Effect::SpAttackFall, Effect::WringOut, Effect::SolarBeam, Effect::RazorWind, Effect::SkullBash, Effect::SkyAttack, Effect::LastResort,
    Effect::RaiseSpAttackChance, Effect::NaturalGift,
};

std::uint8_t genderOf(const Battler &b, const Data &data) {
	if (b.species >= data.species.size()) {
		return formats::kGenderless;
	}
	return formats::genderOf(data.species[b.species].genderRatio, b.personality);
}

Genders gendersOf(const Battler &attacker, const Battler &defender, const Data &data) {
	return {genderOf(attacker, data), genderOf(defender, data)};
}

bool attracted(const Battler &one, const Battler &other, const Data &data) {
	const std::uint8_t a = genderOf(one, data), b = genderOf(other, data);
	return a != formats::kGenderless && b != formats::kGenderless && a != b;
}

bool damaging(const Move &m) {
	const bool damagingEffect = std::ranges::any_of(kDamagingEffects, [&](Effect e) { return m.effect == e; });
	return (damagingEffect || lowersByChance(m)) && m.kind != raw(MoveKind::Status) && m.power > 0;
}

Result<std::vector<std::uint16_t>> readUncallable(rom::Bytes overlay, std::size_t at) {
	std::vector<std::uint16_t> out;
	for (std::size_t i = 0; i <= kUncallableMost; ++i) {
		const std::size_t from = at + 2 * i;
		if (!rom::fits(overlay, from, 2)) {
			return fail("battle: Metronome's list runs past the overlay");
		}
		const auto v = static_cast<std::uint16_t>(overlay[from] | overlay[from + 1] << 8);
		if (v == kListEnd) {
			return out;
		}
		if (v != kListGap) {
			out.push_back(v);
		}
	}
	return fail("battle: Metronome's list has no end mark");
}

Result<Finds> readFinds(rom::Bytes overlay) {
	Finds out;
	const auto fits = [&](std::uint32_t at, std::size_t bytes) { return rom::fits(overlay, at, bytes); };
	if (!fits(kFindChancesOffset, out.chances.size()) || !fits(kHoneyChancesOffset, out.honey.size()) ||
	    !fits(kCommonFindsOffset, 2 * out.common.size()) || !fits(kRareFindsOffset, 2 * out.rare.size())) {
		return fail("battle: the tables of items found lie outside the type table's overlay");
	}
	std::copy_n(overlay.begin() + kFindChancesOffset, out.chances.size(), out.chances.begin());
	std::copy_n(overlay.begin() + kHoneyChancesOffset, out.honey.size(), out.honey.begin());
	const auto items = [&](std::uint32_t at, auto &into) {
		for (std::size_t k = 0; k < into.size(); ++k) {
			into[k] = static_cast<std::uint16_t>(overlay[at + 2 * k] | overlay[at + 2 * k + 1] << 8);
		}
	};
	items(kCommonFindsOffset, out.common);
	items(kRareFindsOffset, out.rare);
	return out;
}

namespace {

// Every move record (moves.md).
Result<void> readMoves(const fs::Tree &tree, Data &data) {
	auto archive = tree.archive("poketool/waza/pl_waza_tbl.narc");
	if (!archive) {
		return std::unexpected(archive.error());
	}
	data.moves.resize(archive->size());
	for (std::size_t i = 1; i < archive->size(); ++i) {  // member 0 is no move
		auto bytes = archive->member(i);
		auto m = bytes ? formats::move::readMove(*bytes) : Result<Move>(std::unexpected(bytes.error()));
		if (!m) {
			return fail(std::format("move {}: {}", i, m.error().message));
		}
		data.moves[i] = *m;
	}
	return {};
}


// The type table's overlay: the type table and the loss rates; the prize rates once the classes are known.
Result<rom::Bytes> readOverlay(const rom::Image &image, Data &data) {
	const auto &overlays = image.overlays();
	const auto ov = std::find_if(overlays.begin(), overlays.end(), [](const rom::Overlay &o) {
		return o.id == formats::move::kTypeTableOverlay;
	});
	if (ov == overlays.end() || ov->compressed) {
		return fail("battle: the type table's overlay is missing or compressed");
	}
	auto code = image.file(ov->fileId);
	if (!code) {
		return std::unexpected(code.error());
	}
	auto types = formats::move::readTypeTable(*code, formats::move::kTypeTableOffset);
	if (!types) {
		return std::unexpected(types.error());
	}
	data.types = std::move(*types);
	if (!rom::fits(*code, kLossRatesOffset, data.lossRates.size())) {
		return fail("battle: the loss rates lie outside the type table's overlay");
	}
	std::copy_n(code->begin() + kLossRatesOffset, data.lossRates.size(), data.lossRates.begin());
	auto uncallable = readUncallable(*code, kUncallableOffset);
	if (!uncallable) {
		return std::unexpected(uncallable.error());
	}
	data.uncallable = std::move(*uncallable);
	if (!rom::fits(*code, kCamouflageOffset, data.camouflage.size())) {
		return fail("battle: Camouflage's types lie outside the type table's overlay");
	}
	std::copy_n(code->begin() + kCamouflageOffset, data.camouflage.size(), data.camouflage.begin());
	auto finds = readFinds(*code);
	if (!finds) {
		return std::unexpected(finds.error());
	}
	data.finds = *finds;
	return *code;
}

// The species' weights from the Pokédex's lists (pokedex.md).
Result<void> readWeights(const fs::Tree &tree, Data &data) {
	auto archive = tree.archive("application/zukanlist/zkn_data/zukan_data.narc");
	if (!archive) {
		return std::unexpected(archive.error());
	}
	std::vector<rom::Bytes> members;
	for (std::size_t i = 0; i < archive->size(); ++i) {
		auto member = archive->member(i);
		if (!member) {
			return std::unexpected(member.error());
		}
		members.push_back(*member);
	}
	auto lists = formats::dex::readLists(members);
	if (!lists) {
		return fail("zukan_data.narc: " + lists.error().message);
	}
	data.weights = std::move(lists->weight);
	return {};
}

// Species, learnsets and growth tables (species.md).
Result<void> readSpecies(const fs::Tree &tree, Data &data) {
	auto personal = tree.archive("poketool/personal/pl_personal.narc");
	auto learnsets = tree.archive("poketool/personal/wotbl.narc");
	auto items = tree.archive("itemtool/itemdata/pl_item_data.narc");
	if (!personal || !learnsets || !items) {
		return std::unexpected(!personal ? personal.error() : !learnsets ? learnsets.error() : items.error());
	}
	constexpr std::size_t kSpeciesCount = 494;  // 0 and 1-493 (species.md)
	if (personal->size() < kSpeciesCount || learnsets->size() < kSpeciesCount) {
		return fail("battle: fewer species records or learnsets than species");
	}
	data.species.resize(kSpeciesCount);
	data.learnsets.resize(kSpeciesCount);
	for (std::size_t i = 1; i < kSpeciesCount; ++i) {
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
	return readWeights(tree, data);
}

// Trainers and their parties (trainers.md). Returns the number of trainer classes.
Result<std::uint8_t> readTrainers(const fs::Tree &tree, Data &data) {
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
	return classes;
}

// The tables by trainer class: genders in the ARM9 code, prize rates in the type table's overlay.
Result<void> readClassTables(const rom::Image &image, rom::Bytes overlay, std::uint8_t classes,
                             Data &data) {
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size() ||
	    !rom::fits(image.bytes().subspan(arm9.romOffset, arm9.size), kClassGendersOffset, classes)) {
		return fail("battle: the trainer class table lies outside the ARM9 code");
	}
	const auto table = image.bytes().subspan(arm9.romOffset + kClassGendersOffset, classes);
	data.classGenders.assign(table.begin(), table.end());
	if (!rom::fits(overlay, kPrizeRatesOffset, classes)) {
		return fail("battle: the prize rates lie outside the type table's overlay");
	}
	const auto rates = overlay.subspan(kPrizeRatesOffset, classes);
	data.prizeRates.assign(rates.begin(), rates.end());
	return {};
}

// Each item's hold effect and parameter (items.md; battle-moves.md, Held items), through the ARM9 item table.
Result<void> readHolds(const rom::Image &image, const fs::Tree &tree, Data &data) {
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size()) {
		return fail("battle: the ARM9 code lies outside the ROM");
	}
	auto items = tree.archive("itemtool/itemdata/pl_item_data.narc");
	if (!items) {
		return std::unexpected(items.error());
	}
	auto table = formats::item::readTable(image.bytes().subspan(arm9.romOffset, arm9.size), items->size());
	if (!table) {
		return std::unexpected(table.error());
	}
	for (const std::uint16_t record : *table) {
		auto bytes = items->member(record);
		auto item = bytes ? formats::item::readItem(*bytes) : Result<formats::item::Item>(std::unexpected(bytes.error()));
		if (!item) {
			return fail(std::format("battle: item record {}: {}", record, item.error().message));
		}
		data.holds.push_back({item->holdEffect, item->holdParameter});
		data.gifts.push_back({item->naturalPower, item->naturalType.value_or(0)});
		data.partyUse.push_back(item->partyUse ? item->partyParameters : std::array<std::uint8_t, 18>{});
	}
	return {};
}

}  // namespace

HoldEffect holdOf(std::uint16_t item, const Data &data) {
	return item != 0 && item < data.holds.size() ? static_cast<HoldEffect>(data.holds[item][0]) : HoldEffect::None;
}

bool holdPlayed(std::uint16_t item, const Data &data) {
	if (item == 0) {
		return true;
	}
	if (item >= data.holds.size()) {
		return false;
	}
	using enum HoldEffect;
	// Those that act outside a battle alone: on friendship, encounters and evolution.
	constexpr std::array kElsewhere{SootheBell, CleanseTag, Everstone, DragonScale, UpGrade, Protector, Electirizer, Magmarizer, DubiousDisc, ReaperCloth};
	return std::ranges::contains(std::array{None, HealFlat, HealShare, ExpShare, LuckyEgg, CureParalysis, CureSleep, CurePoison,
	                                        CureBurn, CureFreeze, CureConfusion, CureAll},
	                             holdOf(item, data)) || std::ranges::contains(kElsewhere, holdOf(item, data)) || heldActs(holdOf(item, data));
}

bool ghostly(const Battler &b) {
	return std::ranges::contains(b.types, raw(Type::Ghost));
}

bool selfAimed(const Battler &b, const formats::move::Move &m) {
	return m.effect == Effect::Curse && !ghostly(b);
}

bool holdInert(std::uint16_t item, const Data &data) {
	return item == 0 || (item < data.holds.size() && static_cast<HoldEffect>(data.holds[item][0]) == HoldEffect::None);
}

Result<Data> readData(const rom::Image &image) {
	const fs::Tree tree(image);
	Data data;
	if (auto r = readMoves(tree, data); !r) {
		return std::unexpected(r.error());
	}
	auto overlay = readOverlay(image, data);
	if (!overlay) {
		return std::unexpected(overlay.error());
	}
	if (auto r = readSpecies(tree, data); !r) {
		return std::unexpected(r.error());
	}
	auto classes = readTrainers(tree, data);
	if (!classes) {
		return std::unexpected(classes.error());
	}
	if (auto r = readClassTables(image, *overlay, *classes, data); !r) {
		return std::unexpected(r.error());
	}
	if (auto r = readHolds(image, tree, data); !r) {
		return std::unexpected(r.error());
	}
	return data;
}

}  // namespace pt::sim::battle
