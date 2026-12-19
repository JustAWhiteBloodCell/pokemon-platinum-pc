// The Battle Factory's Frontier commands (docs/re/frontier-factory.md): the ones the engine plays, on the scene's
// work block (State::factory).

#include <algorithm>
#include <format>
#include <map>

#include "frontier/commands.h"
#include "frontier/factory.h"

namespace pt::frontier {

namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

constexpr std::uint16_t kSetUp = 92, kNewSet = 93, kCases = 103;

// 92 (x resume, x mode, x level): the work block, for the mode and level given (frontier-factory.md, The work
// block). A resumed challenge, rebuilt from the save, is not made.
Result<Flow> onSetUp(Machine &m) {
	std::array<std::uint16_t, 3> o{};
	for (std::uint16_t &v : o) {
		auto read = m.value();
		if (!read) {
			return std::unexpected(read.error());
		}
		v = *read;
	}
	const auto [resume, mode, level] = o;
	if (resume != 0) {
		return fail("92: a resumed Factory challenge is not made");
	}
	// Modes 2 and 3 have a partner and four foes, which the engine does not make yet.
	constexpr std::uint16_t kModes = 2, kLevels = 2;
	if (mode >= kModes || level >= kLevels) {
		return fail(std::format("92: mode {} and level {}", mode, level));
	}
	m.state().factory = FactoryWork{.mode = static_cast<std::uint8_t>(mode), .level = static_cast<std::uint8_t>(level)};
	return Flow::Continue;
}

// 93 (x B): with 0, a new set on the work block, drawn with the field generator (frontier-factory.md, A new set).
Result<Flow> onNewSet(Machine &m) {
	auto b = m.value();
	if (!b) {
		return std::unexpected(b.error());
	}
	if (*b != 0) {
		return fail("93: a Factory set rebuilt from the save is not made");
	}
	if (!m.state().factory) {
		return fail("93: there is no Factory work block (92 makes it)");
	}
	if (!m.input() || !m.input()->towerSets) {
		return fail("93 needs the Frontier's sets");
	}
	std::optional<std::uint32_t> &kept = m.field().fieldSeed;
	if (!kept && m.input()->fieldSeed) {
		kept = m.input()->fieldSeed;
	}
	if (!kept) {
		return fail("93 needs the field generator's state");
	}
	if (auto made = newFactorySet(*m.state().factory, *kept, *m.input()->towerSets); !made) {
		return std::unexpected(made.error());
	}
	return Flow::Continue;
}

// The type most of the foes' types are, each foe's counted once when both are the same; the first in type order on a
// tie, kNoType when no type is the foes' twice.
Result<std::uint16_t> foesType(const FactoryWork &w, std::span<const std::array<std::uint8_t, 2>> types) {
	constexpr std::uint16_t kNoType = 0xFF;
	std::map<std::uint8_t, unsigned> counts;
	for (const script::TowerFoeMon &p : w.foeMons) {
		if (p.species >= types.size()) {
			return fail(std::format("103 18: species {} has no types given", p.species));
		}
		const auto [first, second] = types[p.species];
		++counts[first];
		if (second != first) {
			++counts[second];
		}
	}
	const auto top = std::ranges::max_element(counts, {}, [](const auto &c) { return c.second; });
	return top == counts.end() || top->second <= 1 ? kNoType : std::uint16_t{top->first};
}

// 103 (b S, b A, b B, v R): case S on the work block (frontier-factory.md, 103's cases); R is written where the case
// gives a result.
Result<Flow> onCase(Machine &m) {
	std::array<std::uint8_t, 3> b{};
	for (std::uint8_t &v : b) {
		auto read = m.u8();
		if (!read) {
			return std::unexpected(read.error());
		}
		v = *read;
	}
	auto out = m.variable();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto [which, a, second] = b;
	if (!m.state().factory) {
		return fail(std::format("103 {}: there is no Factory work block (92 makes it)", which));
	}
	FactoryWork &w = *m.state().factory;
	const script::Input *input = m.input();
	constexpr std::uint16_t kMost = 9999, kSetBattles = 7, kLastPointsRow = 8, kPointsPast = 9;
	constexpr std::uint16_t kLeaderSilver = 21, kLeaderGold = 49, kSilverStreak = kLeaderSilver - 1,
							kGoldStreak = kLeaderGold - 1, kLeaderPoints = 20;
	switch (static_cast<FactoryCase>(which)) {
	case FactoryCase::Keep7:
		w.kept7 = a;
		break;
	case FactoryCase::Streak:
		**out = w.streak;
		break;
	case FactoryCase::RaiseStreak:
		w.streak = std::min<std::uint16_t>(static_cast<std::uint16_t>(w.streak + 1), kMost);
		break;
	case FactoryCase::Reset:
		m.field().screen = script::Screen::Reset;
		m.context().until = Until::Never;
		return Flow::Yield;
	case FactoryCase::NextBattle:
		**out = ++w.battle;
		break;
	case FactoryCase::FoeSpecies:
	case FactoryCase::FoeMove:
		if (a >= kFactoryTeam || second >= script::kTowerMoves) {
			return fail(std::format("103 {}: foe {}, move {}", which, a, second));
		}
		**out = which == static_cast<std::uint8_t>(FactoryCase::FoeSpecies) ? w.foeMons[a].species
																			 : w.foeMons[a].moves[second];
		break;
	case FactoryCase::FoesType: {
		auto type = foesType(w, input ? input->speciesTypes : std::span<const std::array<std::uint8_t, 2>>{});
		if (!type) {
			return std::unexpected(type.error());
		}
		**out = *type;
		break;
	}
	case FactoryCase::SetsCleared:
		**out = w.setsCleared;
		break;
	case FactoryCase::FoeLook: {
		const std::size_t at = w.battle + kSetBattles * std::size_t{a};
		if (at >= w.trainers.size() || !input || !input->towerSets || !input->classLooks ||
			w.trainers[at] >= input->towerSets->trainers.size()) {
			return fail(std::format("103 20 {} needs the trainers and the classes' looks", a));
		}
		**out = script::classLook(*input->classLooks, input->towerSets->trainers[w.trainers[at]].trainerClass);
		break;
	}
	case FactoryCase::Battle:
		**out = w.battle;
		break;
	case FactoryCase::Multi:
		**out = 0;  // 92 makes modes 0 and 1 only
		break;
	case FactoryCase::Mode:
		**out = w.mode;
		break;
	case FactoryCase::Tint:
		m.state().tint = a;
		break;
	case FactoryCase::LightsOn:
	case FactoryCase::LightsOff:
		m.state().lights = which == static_cast<std::uint8_t>(FactoryCase::LightsOn);
		break;
	case FactoryCase::LoadFoes:
		break;  // the engine reads a trainer when it needs it
	case FactoryCase::SetPoints: {
		if (!input || !input->factoryPoints) {
			return fail("103 35 needs the Factory's battle points");
		}
		**out = w.setsCleared < kLastPointsRow ? (*input->factoryPoints)[w.setsCleared] : kPointsPast;
		if (w.mode == 0 && (w.streak == kLeaderSilver || w.streak == kLeaderGold)) {
			**out = kLeaderPoints;
		}
		break;
	}
	case FactoryCase::Traded:
		w.trades = std::min<std::uint16_t>(static_cast<std::uint16_t>(w.trades + 1), kMost);
		break;
	case FactoryCase::LeaderNext:
		**out = w.mode != 0 ? 0 : w.streak == kSilverStreak ? 1 : w.streak == kGoldStreak ? 2 : 0;
		break;
	case FactoryCase::Visited:
		**out = w.visited ? 1 : 0;
		w.visited = true;
		break;
	default:
		return std::unexpected(Error{std::format("103 case {} is not played", which), kCases, true});
	}
	return Flow::Continue;
}

}  // namespace

void addFactory(Commands &c) {
	c.set(kSetUp, onSetUp);
	c.set(kNewSet, onNewSet);
	c.set(kCases, onCase);
}

}  // namespace pt::frontier
