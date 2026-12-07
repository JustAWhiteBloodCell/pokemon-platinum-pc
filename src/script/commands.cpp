// The meanings the engine knows, in C++ (docs/design/script-runner.md). Each names its evidence: flow is confirmed by
// the structure of every script file (game-scripts.md, Flow); the rest is read off the command's handler, and those a
// harness run has shown by changing memory are marked confirmed (tools/harness/script_commands.py; game-scripts.md,
// Variables and flags).

#include <format>
#include <utility>

#include "script/runner.h"

namespace pt::script {

namespace {

namespace id {
inline constexpr std::uint16_t playSound = 73;
inline constexpr std::uint16_t showMessage = 44;
inline constexpr std::uint16_t playCry = 76;
inline constexpr std::uint16_t waitPress = 49;
inline constexpr std::uint16_t closeMessage = 52;
inline constexpr std::uint16_t holdPeople = 96;
inline constexpr std::uint16_t releasePeople = 97;
inline constexpr std::uint16_t facePlayer = 104;
inline constexpr std::uint16_t compareNumber = 17;
inline constexpr std::uint16_t compareVariables = 18;
inline constexpr std::uint16_t setFlag = 30;
inline constexpr std::uint16_t clearFlag = 31;
inline constexpr std::uint16_t testFlag = 32;
inline constexpr std::uint16_t setFlagAt = 35;
inline constexpr std::uint16_t clearFlagAt = 36;
inline constexpr std::uint16_t testFlagAt = 37;
inline constexpr std::uint16_t add = 38;
inline constexpr std::uint16_t subtract = 39;
inline constexpr std::uint16_t setNumber = 40;
inline constexpr std::uint16_t copy = 41;
inline constexpr std::uint16_t setValue = 42;
}  // namespace id

// Commands 35-37 name a flag by a value offset by this much (likely: read off their handlers).
inline constexpr std::uint16_t flagAtBase = 1360;

// Whether jump-if and call-if go, by condition (rows) and the last comparison (columns: less, equal, greater). Read
// from the game's table beside the command table (likely).
constexpr std::uint8_t kConditions[6][3] = {
	{1, 0, 0},  // 0: less
	{0, 1, 0},  // 1: equal
	{0, 0, 1},  // 2: greater
	{1, 1, 0},  // 3: less or equal
	{0, 1, 1},  // 4: greater or equal
	{1, 0, 1},  // 5: not equal
};

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

Compare compare(std::uint16_t a, std::uint16_t b) {
	return a < b ? Compare::Less : a == b ? Compare::Equal : Compare::Greater;
}

Result<bool> condition(Machine &m, std::uint8_t which) {
	if (which >= std::size(kConditions)) {
		return fail(std::format("condition {} has no meaning", which));
	}
	return kConditions[which][static_cast<std::size_t>(m.context().compare)] == 1;
}

Result<Flow> conditional(Machine &m, bool isCall) {
	auto which = m.u8();
	auto relative = m.s32();
	if (!which || !relative) {
		return std::unexpected(which ? relative.error() : which.error());
	}
	auto go = condition(m, *which);
	if (!go) {
		return std::unexpected(go.error());
	}
	if (*go) {
		auto r = isCall ? m.call(*relative) : m.jump(*relative);
		if (!r) {
			return std::unexpected(r.error());
		}
	}
	return Flow::Continue;
}

// Two 2-byte operands, in order.
Result<std::pair<std::uint16_t, std::uint16_t>> pair(Machine &m) {
	auto a = m.u16();
	auto b = m.u16();
	if (!a || !b) {
		return std::unexpected(a ? b.error() : a.error());
	}
	return std::pair{*a, *b};
}

// Variable `first` gets f(its value, the second operand as `second` turns it).
template <class Second, class Combine> Result<Flow> update(Machine &m, Second second, Combine combine) {
	auto ops = pair(m);
	if (!ops) {
		return std::unexpected(ops.error());
	}
	auto old = variable(m.state(), ops->first);
	auto operand = second(m.state(), ops->second);
	if (!old || !operand) {
		return std::unexpected(old ? operand.error() : old.error());
	}
	auto set = setVariable(m.state(), ops->first, static_cast<std::uint16_t>(combine(*old, *operand)));
	if (!set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

Result<std::uint16_t> number(const ScriptState &, std::uint16_t operand) { return operand; }

template <class Flag> Result<Flow> onFlag(Machine &m, std::uint16_t base, bool throughValue, Flag act) {
	auto operand = m.u16();
	if (!operand) {
		return std::unexpected(operand.error());
	}
	auto n = throughValue ? value(m.state(), *operand) : Result<std::uint16_t>(*operand);
	if (!n) {
		return std::unexpected(n.error());
	}
	auto r = act(m, static_cast<std::uint16_t>(*n + base));
	if (!r) {
		return std::unexpected(r.error());
	}
	return Flow::Continue;
}

Result<void> setOn(Machine &m, std::uint16_t f) { return setFlag(m.state(), f, true); }
Result<void> setOff(Machine &m, std::uint16_t f) { return setFlag(m.state(), f, false); }
Result<void> test(Machine &m, std::uint16_t f) {
	auto on = flag(m.state(), f);
	if (!on) {
		return std::unexpected(on.error());
	}
	// The handler stores the flag where comparisons go: 1 if set, else 0.
	m.context().compare = *on ? Compare::Equal : Compare::Less;
	return {};
}

}  // namespace

Commands Commands::engine() {
	Commands c;
	using formats::command::back;
	using formats::command::call;
	using formats::command::callIf;
	using formats::command::end;
	using formats::command::jump;
	using formats::command::jumpIf;

	c.set(end, [](Machine &) -> Result<Flow> { return Flow::End; });
	c.set(jump, [](Machine &m) -> Result<Flow> {
		auto r = m.s32();
		if (!r) {
			return std::unexpected(r.error());
		}
		auto j = m.jump(*r);
		return j ? Result<Flow>(Flow::Continue) : std::unexpected(j.error());
	});
	c.set(call, [](Machine &m) -> Result<Flow> {
		auto r = m.s32();
		if (!r) {
			return std::unexpected(r.error());
		}
		auto j = m.call(*r);
		return j ? Result<Flow>(Flow::Continue) : std::unexpected(j.error());
	});
	c.set(back, [](Machine &m) -> Result<Flow> {
		auto j = m.back();
		return j ? Result<Flow>(Flow::Continue) : std::unexpected(j.error());
	});
	c.set(jumpIf, [](Machine &m) { return conditional(m, false); });
	c.set(callIf, [](Machine &m) { return conditional(m, true); });

	// Confirmed: the value (looked up) is what the game's sound routine is asked to play.
	c.set(id::playSound, [](Machine &m) -> Result<Flow> {
		auto operand = m.u16();
		if (!operand) {
			return std::unexpected(operand.error());
		}
		auto n = value(m.state(), *operand);
		if (!n) {
			return std::unexpected(n.error());
		}
		m.state().sounds.push_back(*n);
		return Flow::Continue;
	});

	// Confirmed: the byte is the message the game's text routine is given, from the script's own bank, and the
	// script goes on only once the message is all out (each page takes a press; the box says when).
	c.set(id::showMessage, [](Machine &m) -> Result<Flow> {
		auto index = m.u8();
		if (!index) {
			return std::unexpected(index.error());
		}
		m.state().message = Message{m.context().messages, *index};
		m.context().until = Until::MessageOut;
		return Flow::Yield;
	});
	// Confirmed: the script goes on at the next press of A.
	c.set(id::waitPress, [](Machine &m) -> Result<Flow> {
		m.context().until = Until::Press;
		return Flow::Yield;
	});
	// Confirmed: the player's and the people's records get the hold bit (0x40). The wait for steps under way to end is
	// likely (read by the explainer, the handler waits), not yet run.
	c.set(id::holdPeople, [](Machine &m) -> Result<Flow> {
		m.state().held = true;
		m.context().until = Until::Still;
		return Flow::Yield;
	});
	// Confirmed: the hold bit is cleared; the script goes on at once.
	c.set(id::releasePeople, [](Machine &m) -> Result<Flow> {
		m.state().held = false;
		return Flow::Continue;
	});
	// Confirmed: the person talked to turns to face the player, and the script goes on in the same frame. The turn is
	// the field's to make.
	c.set(id::facePlayer, [](Machine &m) -> Result<Flow> {
		m.state().turnToPlayer = true;
		return Flow::Continue;
	});
	// Confirmed: the message box closes, and the script goes on at once.
	c.set(id::closeMessage, [](Machine &m) -> Result<Flow> {
		m.state().message.reset();
		return Flow::Continue;
	});

	// Confirmed: the species (looked up) is what the game's cry routine is given; the second operand is read and not
	// used (looked up, so a bad variable is still an error).
	c.set(id::playCry, [](Machine &m) -> Result<Flow> {
		auto ops = pair(m);
		if (!ops) {
			return std::unexpected(ops.error());
		}
		auto species = value(m.state(), ops->first);
		auto unused = value(m.state(), ops->second);
		if (!species || !unused) {
			return std::unexpected(species ? unused.error() : species.error());
		}
		m.state().cries.push_back(*species);
		return Flow::Continue;
	});

	// A variable against a plain number (the second operand is not looked up), and a variable against a variable.
	c.set(id::compareNumber, [](Machine &m) -> Result<Flow> {
		auto ops = pair(m);
		if (!ops) {
			return std::unexpected(ops.error());
		}
		auto a = variable(m.state(), ops->first);
		if (!a) {
			return std::unexpected(a.error());
		}
		m.context().compare = compare(*a, ops->second);
		return Flow::Continue;
	});
	c.set(id::compareVariables, [](Machine &m) -> Result<Flow> {
		auto ops = pair(m);
		if (!ops) {
			return std::unexpected(ops.error());
		}
		auto a = variable(m.state(), ops->first);
		auto b = variable(m.state(), ops->second);
		if (!a || !b) {
			return std::unexpected(a ? b.error() : a.error());
		}
		m.context().compare = compare(*a, *b);
		return Flow::Continue;
	});

	c.set(id::setFlag, [](Machine &m) { return onFlag(m, 0, false, setOn); });
	c.set(id::clearFlag, [](Machine &m) { return onFlag(m, 0, false, setOff); });
	c.set(id::testFlag, [](Machine &m) { return onFlag(m, 0, false, test); });
	c.set(id::setFlagAt, [](Machine &m) { return onFlag(m, flagAtBase, true, setOn); });
	c.set(id::clearFlagAt, [](Machine &m) { return onFlag(m, flagAtBase, true, setOff); });
	c.set(id::testFlagAt, [](Machine &m) { return onFlag(m, flagAtBase, true, test); });

	// Arithmetic wraps at 16 bits, as the handlers store a halfword.
	c.set(id::add, [](Machine &m) { return update(m, value, [](int a, int b) { return a + b; }); });
	c.set(id::subtract, [](Machine &m) { return update(m, value, [](int a, int b) { return a - b; }); });
	c.set(id::setNumber, [](Machine &m) { return update(m, number, [](int, int b) { return b; }); });
	c.set(id::copy, [](Machine &m) { return update(m, variable, [](int, int b) { return b; }); });
	c.set(id::setValue, [](Machine &m) { return update(m, value, [](int, int b) { return b; }); });
	return c;
}

}  // namespace pt::script
