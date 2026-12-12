// Save section 17's group records, command 541: what the engine does for each of its modes
// (docs/design/script-runner.md).
// What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <format>

#include "script/command_parts.h"

namespace pt::script {

namespace {

// 541's modes (script-commands/500-599.md, Command 541).
enum class GroupMode : std::uint16_t { InUse, IsJoined, BufferGroup, BufferLeader, EnterName, Join, Make };
constexpr GroupMode kLastGroupMode = GroupMode::Make;
// Mode 6's word: one step of the second LCG from the id.
constexpr std::uint32_t kGroupWordMul = 0x6C078965, kGroupWordAdd = 1;

// Mode 1's test: the names, the gender, the byte and the id; not the word.
bool sameGroup(const GroupRecord &a, const GroupRecord &b) {
	return a.group == b.group && a.leader == b.leader && a.gender == b.gender && a.version == b.version && a.id == b.id;
}

Result<std::uint16_t> record(Machine &m) {
	auto at = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!at) {
		return std::unexpected(at.error());
	}
	if (*at >= kGroupRecords) {
		return fail(std::format("541 names group record {}, past the {} kept", *at, kGroupRecords));
	}
	return *at;
}

// Modes 0 and 1: a record, then a variable.
Result<Flow> answer(Machine &m, bool joined) {
	auto at = record(m);
	auto out = at.and_then([&](std::uint16_t) { return m.u16(); });
	if (!out) {
		return std::unexpected(out.error());
	}
	const GroupRecords &groups = *m.state().groups;
	const GroupRecord &g = groups[*at];
	const bool yes = joined ? sameGroup(g, groups[1]) : groupInUse(g);
	auto set = setVariable(m.state(), *out, yes ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// Modes 2 and 3: a record, then a buffer (a value).
Result<Flow> buffer(Machine &m, Text kind) {
	auto at = record(m);
	auto n = at.and_then([&](std::uint16_t) { return m.u16(); }).and_then([&](std::uint16_t o) {
		return value(m.state(), o);
	});
	if (!n) {
		return std::unexpected(n.error());
	}
	if (*n >= bufferCount) {
		return fail(std::format("message buffer {} is past the {} kept", *n, bufferCount));
	}
	m.state().buffers[*n] = kind;
	m.state().bufferValues[*n] = *at;
	return Flow::Continue;
}

// Mode 4: a variable, 1 until the name entry gives 0 or 2 (groupNamed).
Result<Flow> enterName(Machine &m) {
	constexpr std::uint16_t kNotNamed = 1;
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (auto set = setVariable(m.state(), *out, kNotNamed); !set) {
		return std::unexpected(set.error());
	}
	m.state().screenFrames = 0;
	m.state().screen = Screen::GroupName;
	m.state().screenVariable = *out;
	m.context().until = Until::Screen;
	return Flow::Yield;
}

// Mode 5: a record, which record 1 becomes.
Result<Flow> join(Machine &m) {
	auto at = record(m);
	if (!at) {
		return std::unexpected(at.error());
	}
	GroupRecords &groups = *m.state().groups;
	groups[1] = groups[*at];
	return Flow::Continue;
}

// Mode 6: record 0 gets the player as its leader and a new id; record 1 becomes its copy.
Result<Flow> make(Machine &m) {
	const auto &name = m.input().playerName;
	const auto &id = m.input().groupId;
	if (!name || !id) {
		return fail("541's mode 6 needs the player's name and a draw");
	}
	GroupRecords &groups = *m.state().groups;
	GroupRecord &own = groups[0];
	own.leader = *name;
	own.gender = m.state().gender;
	own.version = kGroupVersion;
	own.id = *id;
	own.word = *id * kGroupWordMul + kGroupWordAdd;
	groups[1] = own;
	return Flow::Continue;
}

// 541 (script-commands/500-599.md, Command 541): a mode (a raw u16), then the mode's operands. A mode past the last
// does nothing.
Result<Flow> onGroups(Machine &m) {
	auto mode = m.u16();
	if (!mode) {
		return std::unexpected(mode.error());
	}
	if (*mode > static_cast<std::uint16_t>(kLastGroupMode)) {
		return Flow::Continue;
	}
	if (!m.state().groups) {
		return fail("541 needs the group records");
	}
	switch (static_cast<GroupMode>(*mode)) {
	case GroupMode::InUse:
		return answer(m, false);
	case GroupMode::IsJoined:
		return answer(m, true);
	case GroupMode::BufferGroup:
		return buffer(m, Text::GroupName);
	case GroupMode::BufferLeader:
		return buffer(m, Text::GroupLeader);
	case GroupMode::EnterName:
		return enterName(m);
	case GroupMode::Join:
		return join(m);
	case GroupMode::Make:
		return make(m);
	}
	return Flow::Continue;
}

}  // namespace

void addGroupCommands(Commands &c) { c.set(Command::Groups, onGroups); }

}  // namespace pt::script
