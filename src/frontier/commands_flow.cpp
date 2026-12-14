// The Frontier engine's flow, variables and comparisons, and the field's event variables (frontier-scripts.md, Flow
// and Variables).

#include <format>
#include <string>
#include <utility>

#include "frontier/commands.h"

namespace pt::frontier {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

// Which comparison results pass condition b of 11 and 14 (frontier-scripts.md, Flow): less, equal, greater, at most,
// at least, not equal.
enum class Condition : std::uint8_t { Less, Equal, Greater, AtMost, AtLeast, NotEqual };
constexpr std::uint8_t kConditions = 6;

Result<bool> passes(std::uint8_t b, Compared c) {
	if (b >= kConditions) {
		return fail(std::format("condition {} past the last, {}", b, kConditions - 1));
	}
	switch (static_cast<Condition>(b)) {
	case Condition::Less:
		return c == Compared::Less;
	case Condition::Equal:
		return c == Compared::Equal;
	case Condition::Greater:
		return c == Compared::Greater;
	case Condition::AtMost:
		return c != Compared::Greater;
	case Condition::AtLeast:
		return c != Compared::Less;
	case Condition::NotEqual:
		return c != Compared::Equal;
	}
	return false;
}

Compared compare(std::uint16_t a, std::uint16_t b) {
	return a < b ? Compared::Less : a == b ? Compared::Equal : Compared::Greater;
}

Result<Flow> onNothing(Machine &) {
	return Flow::Continue;
}

Result<Flow> onEnd(Machine &) {
	return Flow::End;
}

// 2: the script ends, and the Frontier screen closes with it.
Result<Flow> onClose(Machine &m) {
	m.state().closed = true;
	return Flow::End;
}

// 6 v h: v := h. 7 v v: the first := the second. 8 v x: add. 9 v x: subtract. Both wrap at 16 bits.
Result<Flow> onSet(Machine &m) {
	auto v = m.variable();
	auto h = v ? m.u16() : Result<std::uint16_t>{};
	if (!v || !h) {
		return std::unexpected(!v ? v.error() : h.error());
	}
	**v = *h;
	return Flow::Continue;
}

Result<Flow> onCopy(Machine &m) {
	auto to = m.variable();
	auto from = to ? m.variable() : Result<std::uint16_t *>{};
	if (!to || !from) {
		return std::unexpected(!to ? to.error() : from.error());
	}
	**to = **from;
	return Flow::Continue;
}

template <bool kAdd> Result<Flow> onArithmetic(Machine &m) {
	auto v = m.variable();
	auto x = v ? m.value() : Result<std::uint16_t>{};
	if (!v || !x) {
		return std::unexpected(!v ? v.error() : x.error());
	}
	**v = static_cast<std::uint16_t>(kAdd ? **v + *x : **v - *x);
	return Flow::Continue;
}

// 10 W, 12 W.
Result<Flow> onJump(Machine &m) {
	auto w = m.s32();
	if (!w) {
		return std::unexpected(w.error());
	}
	if (auto j = m.jump(*w); !j) {
		return std::unexpected(j.error());
	}
	return Flow::Continue;
}

Result<Flow> onCall(Machine &m) {
	auto w = m.s32();
	if (!w) {
		return std::unexpected(w.error());
	}
	if (auto c = m.call(*w); !c) {
		return std::unexpected(c.error());
	}
	return Flow::Continue;
}

Result<Flow> onBack(Machine &m) {
	if (auto b = m.back(); !b) {
		return std::unexpected(b.error());
	}
	return Flow::Continue;
}

// 11 b W, 14 b W: jump or call when the last comparison passes b.
template <bool kCall> Result<Flow> onIf(Machine &m) {
	auto b = m.u8();
	auto w = b ? m.s32() : Result<std::int32_t>{};
	if (!b || !w) {
		return std::unexpected(!b ? b.error() : w.error());
	}
	auto pass = passes(*b, m.context().compared);
	if (!pass) {
		return std::unexpected(pass.error());
	}
	if (*pass) {
		if (auto r = kCall ? m.call(*w) : m.jump(*w); !r) {
			return std::unexpected(r.error());
		}
	}
	return Flow::Continue;
}

// 32 x h: x against the number h. 33 x x: two values.
template <bool kTwoValues> Result<Flow> onCompare(Machine &m) {
	auto a = m.value();
	auto b = a ? (kTwoValues ? m.value() : m.u16()) : Result<std::uint16_t>{};
	if (!a || !b) {
		return std::unexpected(!a ? a.error() : b.error());
	}
	m.context().compared = compare(*a, *b);
	return Flow::Continue;
}

// 61 h x: the field's event variable h := x. 62 h v: v := the field's event variable h.
Result<Flow> onSetEventVariable(Machine &m) {
	auto h = m.u16();
	auto x = h ? m.value() : Result<std::uint16_t>{};
	if (!h || !x) {
		return std::unexpected(!h ? h.error() : x.error());
	}
	if (auto set = script::setVariable(m.field(), *h, *x); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

Result<Flow> onGetEventVariable(Machine &m) {
	auto h = m.u16();
	auto v = h ? m.variable() : Result<std::uint16_t *>{};
	if (!h || !v) {
		return std::unexpected(!h ? h.error() : v.error());
	}
	auto got = script::variable(m.field(), *h);
	if (!got) {
		return std::unexpected(got.error());
	}
	**v = *got;
	return Flow::Continue;
}

// 64 v: v := the player's object, 0x61 for a female player and 0 for a male one (frontier-scripts.md, Commands).
constexpr std::uint16_t kFemaleObject = 0x61;

Result<Flow> onPlayerObject(Machine &m) {
	auto v = m.variable();
	if (!v) {
		return std::unexpected(v.error());
	}
	**v = m.field().gender != 0 ? kFemaleObject : 0;
	return Flow::Continue;
}

}  // namespace

void addFlow(Commands &c) {
	c.set(command::kNothing, onNothing);
	c.set(command::kEnd, onEnd);
	c.set(command::kClose, onClose);
	c.set(command::kSet, onSet);
	c.set(command::kCopy, onCopy);
	c.set(command::kAdd, onArithmetic<true>);
	c.set(command::kSubtract, onArithmetic<false>);
	c.set(command::kJump, onJump);
	c.set(command::kJumpIf, onIf<false>);
	c.set(command::kCall, onCall);
	c.set(command::kBack, onBack);
	c.set(command::kCallIf, onIf<true>);
	c.set(command::kCompare, onCompare<false>);
	c.set(command::kCompareValues, onCompare<true>);
	c.set(command::kSetEventVariable, onSetEventVariable);
	c.set(command::kGetEventVariable, onGetEventVariable);
	c.set(command::kPlayerObject, onPlayerObject);
}

}  // namespace pt::frontier
