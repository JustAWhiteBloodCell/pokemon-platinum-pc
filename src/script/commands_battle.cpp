// Trainer battles and their results: what the engine does for each command (docs/design/script-runner.md).
// What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <algorithm>
#include <array>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/movement.h"
#include "script/score.h"

namespace pt::script {

namespace {

// 229, 239, 672: whoever runs battles ends the wait (O42).
enum class Battle : std::uint8_t { First, Trainers, Partnered };

Commands::Meaning battle(Battle kind) {
	return [kind](Machine &m) -> Result<Flow> {
		std::array<std::uint16_t, 3> t{};
		const std::size_t named = kind == Battle::First ? 0 : kind == Battle::Trainers ? 2 : t.size();
		for (std::size_t i = 0; i < named; ++i) {
			auto v = m.u16().and_then([&](std::uint16_t operand) { return value(m.state(), operand); });
			if (!v) {
				return std::unexpected(v.error());
			}
			t[i] = *v;
		}
		BattleRequest r;
		if (kind == Battle::First) {
			r.enemy1 = kFirstTrainer;
		} else if (kind == Battle::Partnered) {
			r = {t[1], t[0], t[2]};
		} else {
			r = {t[0], travellingPartner(m.state()), t[1]};
		}
		m.state().battle = r;
		m.context().until = Until::Battle;
		return Flow::Yield;
	};
}

// 231, 232: the kinds 230 shows, by single trainer, first or second of a pair.
Commands::Meaning kinds(std::array<std::array<std::uint16_t, 3>, 3> sets, Command command) {
	return [sets, command](Machine &m) -> Result<Flow> {
		std::array<std::uint16_t, 3> out{};
		for (auto &o : out) {
			auto v = m.u16();
			if (!v) {
				return std::unexpected(v.error());
			}
			o = *v;
		}
		if (!m.input().trainerKind) {
			return fail(std::format("{} asks for a trainer's battle kind, and no trainer data is given here", command));
		}
		const std::uint16_t n = m.state().number;
		const std::uint16_t index = eventIndex(n);
		const auto kind = m.input().trainerKind(index);
		if (!kind) {
			return fail(std::format("{}: event number {} names trainer {}, past the trainer archive", command, n, index));
		}
		const auto &set = *kind == 0 ? sets[0] : n < kSecondTrainerScript ? sets[1] : sets[2];
		for (std::size_t i = 0; i < out.size(); ++i) {
			if (auto r = setVariable(m.state(), out[i], set[i]); !r) {
				return std::unexpected(r.error());
			}
		}
		return Flow::Continue;
	};
}

// Past the trainer archive is an error: the game reads whatever its loader leaves.
Result<Flow> onGetDoubleTrainer(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (!m.input().trainerKind) {
		return fail("233 asks for a trainer's battle kind, and no trainer data is given here");
	}
	const std::uint16_t n = m.state().number;
	const std::uint16_t index = eventIndex(n);
	const auto kind = m.input().trainerKind(index);
	if (!kind) {
		return fail(std::format("233: event number {} names trainer {}, past the trainer archive", n, index));
	}
	auto set = setVariable(m.state(), *out, *kind != 0 ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// Whoever plays music takes the trainer and finds the music for their class.
Result<Flow> onTrainerMusic(Machine &m) {
	auto trainer = m.u16().and_then([&](std::uint16_t operand) { return value(m.state(), operand); });
	if (!trainer) {
		return std::unexpected(trainer.error());
	}
	m.state().trainerMusic = *trainer;
	return Flow::Continue;
}

Result<Flow> onCanFightDouble(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (!m.input().fighters) {
		return fail("238 asks how many of the party can fight, and no party is given here");
	}
	constexpr std::uint8_t kDoubleFighters = 2;
	auto set = setVariable(m.state(), *out, *m.input().fighters >= kDoubleFighters ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 293 (script-commands/200-299.md, Command 293): one trainer (a value), alone; a loss lets the script go on, as for 229.
Result<Flow> onRivalBattle(Machine &m) {
	auto trainer = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!trainer) {
		return std::unexpected(trainer.error());
	}
	m.state().battle = BattleRequest{*trainer, 0, 0};
	m.context().until = Until::Battle;
	return Flow::Yield;
}

// 701 and 792 (script-commands/700-799.md, Commands 701 and 792): a wild Pokémon's species and level (values; the
// level's low byte). The result goes to battleResult, for 236; a loss neither heals nor whites out: the script runs
// 235. 792's marks on the foe are not modelled (O165).
Result<Flow> onWildBattle(Machine &m) {
	auto read = values<2>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	constexpr std::uint16_t kLevelByte = 0xFF;
	BattleRequest wild;
	wild.wildSpecies = (*read)[0];
	wild.wildLevel = static_cast<std::uint8_t>((*read)[1] & kLevelByte);
	m.state().battle = wild;
	m.context().until = Until::Battle;
	return Flow::Yield;
}

// 292 (script-commands/200-299.md, Command 292) is 701 as the engine models battles.

// 793 (script-commands/700-799.md, Command 793): 701's operands and battle, with the foe in Giratina's Origin form.
Result<Flow> onOriginBattle(Machine &m) {
	auto begun = onWildBattle(m);
	if (begun && m.state().battle) {
		m.state().battle->wildForm = kOriginForm;
	}
	return begun;
}

// 503 (script-commands/500-599.md, Command 503): a variable, then a party slot (a value). A member poisoned (or badly)
// with exactly 1 HP: its cure is asked (ScriptState::cures) and the variable gets 1; else 0 and nothing changes.
Result<Flow> onCurePoison(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!slot) {
		return std::unexpected(slot.error());
	}
	const auto &ends = m.input().partyPoisonEnds;
	if (!ends) {
		return fail("503 asks for the party, and no party is given here");
	}
	if (*slot >= ends->size()) {
		return fail(std::format("503 reads party slot {} of {}", *slot, ends->size()));
	}
	const bool cured = (*ends)[*slot] != 0 && (static_cast<unsigned>(m.state().cures) >> *slot & 1u) == 0;
	if (cured) {
		m.state().cures = static_cast<std::uint8_t>(m.state().cures | 1u << *slot);
	}
	if (auto set = setVariable(m.state(), *out, cured ? 1 : 0); !set) {
		return fail(std::format("503: {}", set.error().message));
	}
	return Flow::Continue;
}

// 235 (script-commands/200-299.md, Command 235): after a lost scripted battle, the game's white-out, which replaces the
// script. 331 (300-399.md, Command 331), field poison's when nobody is left, is the same: no money is taken.
Result<Flow> onWhiteOut(Machine &m) {
	m.state().whiteOut = true;
	return Flow::Yield;
}

// 700 (script-commands/700-799.md, Command 700): 0 when the last battle ended in a catch (battleEnd::kCaught), else 1;
// the script goes on in the next frame.
Result<Flow> onNotCaught(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (auto set = setVariable(m.state(), *out, m.state().battleResult == battleEnd::kCaught ? 0 : 1); !set) {
		return std::unexpected(set.error());
	}
	m.context().until = Until::Frames;
	m.context().wait = 0;
	return Flow::Yield;
}

// 788 (script-commands/700-799.md, Command 788): the last battle's end (`battleResult`) into a variable; the script
// goes on in the next frame.
Result<Flow> onLastBattleEnd(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (auto set = setVariable(m.state(), *out, static_cast<std::uint16_t>(m.state().battleResult)); !set) {
		return std::unexpected(set.error());
	}
	m.context().until = Until::Frames;
	m.context().wait = 0;
	return Flow::Yield;
}

Result<Flow> onNotLost(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto r = m.state().battleResult;
	auto set = setVariable(m.state(), *out, r == battleEnd::kLost || r == battleEnd::kDraw ? 0 : 1);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

Result<Flow> onNotWonOrCaught(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto r = m.state().battleResult;
	auto set = setVariable(m.state(), *out, r == battleEnd::kWon || r == battleEnd::kCaught ? 0 : 1);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// The sighting in slot `slot`, or why there is none (Commands 182-185).
Result<ScriptState::Sighting *> sighting(Machine &m, std::uint16_t slot, Command command) {
	if (slot >= kSightSlots || !m.state().sightings[slot]) {
		return fail(std::format("{}: no trainer saw the player in slot {}", command, slot));
	}
	return &*m.state().sightings[slot];
}

// 294 (script-commands/200-299.md, Command 294): no operands; the game plays the catching demonstration, a battle that
// changes nothing the script or the save keeps. It is not played: the script goes on at once (O207).
Result<Flow> onCatchingDemo(Machine &) { return Flow::Continue; }

// 182 (script-commands/100-199.md, Commands 182-185): a slot (a value). The field walks that trainer to the player.
Result<Flow> onStartApproach(Machine &m) {
	auto slot = values<1>(m);
	if (!slot) {
		return std::unexpected(slot.error());
	}
	auto seen = sighting(m, (*slot)[0], Command::StartApproach);
	if (!seen) {
		return std::unexpected(seen.error());
	}
	(*seen)->walking = true;
	return Flow::Continue;
}

// 183: a slot (a value) and a variable, which gets 1 once that trainer's walk is over (or none was started), else 0.
// It always waits a frame, so the script polls it.
Result<Flow> onApproachDone(Machine &m) {
	auto slot = values<1>(m);
	if (!slot) {
		return std::unexpected(slot.error());
	}
	auto target = m.u16();
	if (!target) {
		return std::unexpected(target.error());
	}
	const std::uint16_t n = (*slot)[0];
	const bool walking = n < kSightSlots && m.state().sightings[n] && m.state().sightings[n]->walking;
	auto set = setVariable(m.state(), *target, walking ? 0 : 1);
	return set ? Result<Flow>(Flow::Yield) : std::unexpected(set.error());
}

// 184: a variable, which gets slot 0's kind (SightKind).
Result<Flow> onSightKindOf(Machine &m) {
	auto target = m.u16();
	if (!target) {
		return std::unexpected(target.error());
	}
	auto seen = sighting(m, 0, Command::SightKindOf);
	if (!seen) {
		return std::unexpected(seen.error());
	}
	auto set = setVariable(m.state(), *target, static_cast<std::uint16_t>((*seen)->kind));
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 185: a slot (a value) and a variable, which gets that slot's trainer.
Result<Flow> onSightTrainer(Machine &m) {
	auto slot = values<1>(m);
	if (!slot) {
		return std::unexpected(slot.error());
	}
	auto target = m.u16();
	if (!target) {
		return std::unexpected(target.error());
	}
	auto seen = sighting(m, (*slot)[0], Command::SightTrainer);
	if (!seen) {
		return std::unexpected(seen.error());
	}
	auto set = setVariable(m.state(), *target, (*seen)->trainer);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 155 (script-commands/100-199.md, Command 155): a trainer (a value) and a variable, which gets the team the
// talked-to trainer fights: 0 unless their movement code is kRematchMovement, else the row's word for the first level
// whose trainer is not beaten, stepped back past unset gates.
Result<Flow> onRematchTrainer(Machine &m) {
	constexpr std::uint16_t kRematchMovement = 0x31, kBeatenFlags = 0x550, kFirstGate = 0x97F;
	constexpr std::uint16_t kNoTeam = 0xFFFF, kRowEnd = 0;
	auto trainer = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	auto target = trainer.and_then([&](std::uint16_t) { return m.u16(); });
	if (!target) {
		return std::unexpected(target.error());
	}
	const auto &movement = m.input().talkerMovement;
	if (!movement) {
		return fail("155 asks the talked-to person's movement, and no one was talked to");
	}
	std::uint16_t team = 0;
	const auto &rows = m.input().rematchRows;
	if (*movement == kRematchMovement && rows.empty()) {
		return fail("155 asks the rematch table, and none is given here");
	}
	const auto row = std::ranges::find(rows, *trainer, [](const RematchRow &r) { return r[0]; });
	if (*movement == kRematchMovement && row != rows.end()) {
		std::size_t level = kRematchWords - 1;
		for (std::size_t w = 1; w < kRematchWords; ++w) {
			if ((*row)[w] == kRowEnd) {
				level = w - 1;
				break;
			}
			if ((*row)[w] == kNoTeam) {
				continue;
			}
			auto beaten = flag(m.state(), static_cast<std::uint16_t>(kBeatenFlags + (*row)[w]));
			if (!beaten) {
				return std::unexpected(beaten.error());
			}
			if (!*beaten) {
				level = w;
				break;
			}
		}
		if (level > 0) {
			auto gate = flag(m.state(), static_cast<std::uint16_t>(kFirstGate + level - 1));
			if (!gate) {
				return std::unexpected(gate.error());
			}
			if (!*gate) {
				--level;
				while (level > 0 && (*row)[level] == kNoTeam) {
					--level;
				}
			}
		}
		team = (*row)[level];
	}
	auto set = setVariable(m.state(), *target, team);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

}  // namespace

std::uint16_t travellingPartner(const ScriptState &state) {
	constexpr std::uint16_t kPartnerVariable = 0x403F;
	const bool companion = flag(state, kCompanionFlag).value_or(false);
	return companion ? variable(state, kPartnerVariable).value_or(0) : 0;
}

void addBattleCommands(Commands &c) {
	c.set(Command::RematchTrainer, onRematchTrainer);
	c.set(Command::StartApproach, onStartApproach);
	c.set(Command::CatchingDemo, onCatchingDemo);
	c.set(Command::ApproachDone, onApproachDone);
	c.set(Command::SightKindOf, onSightKindOf);
	c.set(Command::SightTrainer, onSightTrainer);
	c.set(Command::LastBattleEnd, onLastBattleEnd);
	c.set(Command::GetDoubleTrainer, onGetDoubleTrainer);
	c.set(Command::TrainerMusic, onTrainerMusic);
	c.set(Command::CanFightDouble, onCanFightDouble);
	c.set(Command::TrainerBattle, battle(Battle::Trainers));
	c.set(Command::RivalBattle, onRivalBattle);
	c.set(Command::WildBattle, onWildBattle);
	c.set(Command::WildBattle292, onWildBattle);
	c.set(Command::SpecialWildBattle, onWildBattle);
	c.set(Command::OriginBattle, onOriginBattle);
	c.set(Command::PartnerBattle, battle(Battle::Partnered));
	c.set(Command::FirstTrainerBattle, battle(Battle::First));
	c.set(Command::WhiteOut, onWhiteOut);
	c.set(Command::WhiteOutField, onWhiteOut);
	c.set(Command::CurePoison, onCurePoison);
	c.set(Command::NotLost, onNotLost);
	c.set(Command::NotWonOrCaught, onNotWonOrCaught);
	c.set(Command::NotCaught, onNotCaught);
	c.set(Command::TrainerKinds, kinds({{{0, 2, 0}, {3, 5, 6}, {7, 9, 10}}}, Command::TrainerKinds));
	c.set(Command::OtherTrainerKinds, kinds({{{0x11, 0, 0}, {0x12, 0, 6}, {0x13, 0, 10}}}, Command::OtherTrainerKinds));
}

}  // namespace pt::script
