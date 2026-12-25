// The honey trees' commands: what the engine does for each (script-commands/200-299.md, Commands 295-298). The tree is
// the one of the player's zone.

#include <format>
#include <utility>

#include "script/command_parts.h"

namespace pt::script {

namespace {

// The game record 297 counts.
constexpr std::uint16_t kHoneyRecord = 7;

// The zone's tree and the rules; an error where there is none, as the game stops there.
Result<const HoneyInput *> treeHere(Machine &m, Command command) {
	const auto &honey = m.input().honey;
	if (!honey || honey->tree >= formats::honeyTrees) {
		return fail(std::format("{} in a zone that has no honey tree", command));
	}
	return &*honey;
}

// The field generator's state as the script's draws left it.
Result<std::uint32_t> fieldGenerator(Machine &m, Command command) {
	const auto seed = m.state().fieldSeed ? m.state().fieldSeed : m.input().fieldSeed;
	return seed ? Result<std::uint32_t>(*seed) : fail(std::format("{} needs the field's generator", command));
}

// 295: no operands; honey on the tree. Goes on at once.
Result<Flow> onSlatherHoney(Machine &m) {
	auto honey = treeHere(m, Command::SlatherHoney);
	if (!honey) {
		return std::unexpected(honey.error());
	}
	auto field = fieldGenerator(m, Command::SlatherHoney);
	if (!field) {
		return std::unexpected(field.error());
	}
	(*honey)->slather(m.state().honey, *field);
	m.state().fieldSeed = *field;
	return Flow::Continue;
}

// 296: a variable, which gets the tree's state. Goes on at once.
Result<Flow> onHoneyTreeState(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto honey = treeHere(m, Command::HoneyTreeState);
	if (!honey) {
		return std::unexpected(honey.error());
	}
	auto set = setVariable(m.state(), *out, (*honey)->look(m.state().honey.trees[(*honey)->tree]));
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 297: no operands; the tree's Pokémon battles as 701's, and the tree is bare whatever the end.
Result<Flow> onHoneyTreeBattle(Machine &m) {
	auto honey = treeHere(m, Command::HoneyTreeBattle);
	if (!honey) {
		return std::unexpected(honey.error());
	}
	auto field = fieldGenerator(m, Command::HoneyTreeBattle);
	if (!field) {
		return std::unexpected(field.error());
	}
	formats::HoneyTree &tree = m.state().honey.trees[(*honey)->tree];
	const auto met = (*honey)->meet(tree, *field);
	if (!met) {
		return fail(std::format("{}: {}", Command::HoneyTreeBattle, met.error().message));
	}
	m.state().fieldSeed = *field;
	tree.minutes = 0;
	if (m.state().stillTree == (*honey)->tree) {
		m.state().stillTree.reset();
	}
	if (auto counted = addToRecord(m, std::to_underlying(Command::HoneyTreeBattle), kHoneyRecord, 1); !counted) {
		return std::unexpected(counted.error());
	}
	BattleRequest wild;
	wild.wildSpecies = met->species;
	wild.wildLevel = met->level;
	m.state().battle = wild;
	m.context().until = Until::Battle;
	return Flow::Yield;
}

// 298: no operands; the tree stops shaking, which the engine does not draw (O251). Goes on at once.
Result<Flow> onStillHoneyTree(Machine &m) {
	auto honey = treeHere(m, Command::StillHoneyTree);
	if (!honey) {
		return std::unexpected(honey.error());
	}
	m.state().stillTree = (*honey)->tree;
	return Flow::Continue;
}

}  // namespace

void addHoneyCommands(Commands &c) {
	c.set(Command::SlatherHoney, onSlatherHoney);
	c.set(Command::HoneyTreeState, onHoneyTreeState);
	c.set(Command::HoneyTreeBattle, onHoneyTreeBattle);
	c.set(Command::StillHoneyTree, onStillHoneyTree);
}

}  // namespace pt::script
