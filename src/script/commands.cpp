// Flow, comparisons, variables and flags: what the engine does for each command (docs/design/script-runner.md).
// What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <algorithm>
#include <array>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/movement.h"

namespace pt::script {

namespace {

// The saved flags 463, 464 and 465 work on (script-commands/300-399.md, Commands 352, 353, 463, 464 and 465).
constexpr std::uint16_t kStrengthFlag = 0x962, kFlashFlag = 0x97A, kDefogFlag = 0x97B;

// Commands 35-37 name a flag by a value offset by this much.
inline constexpr std::uint16_t kFlagAtBase = 1360;

// Whether jump-if and call-if go, by condition (rows) and the last comparison (columns: less, equal, greater).
constexpr std::uint8_t kConditions[6][3] = {
	{1, 0, 0},  // 0: less
	{0, 1, 0},  // 1: equal
	{0, 0, 1},  // 2: greater
	{1, 1, 0},  // 3: less or equal
	{0, 1, 1},  // 4: greater or equal
	{1, 0, 1},  // 5: not equal
};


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

Result<Flow> onEnd(Machine &) { return Flow::End; }

Result<Flow> onJump(Machine &m) {
	auto r = m.s32();
	if (!r) {
		return std::unexpected(r.error());
	}
	auto j = m.jump(*r);
	return j ? Result<Flow>(Flow::Continue) : std::unexpected(j.error());
}

Result<Flow> onCall(Machine &m) {
	auto r = m.s32();
	if (!r) {
		return std::unexpected(r.error());
	}
	auto j = m.call(*r);
	return j ? Result<Flow>(Flow::Continue) : std::unexpected(j.error());
}

Result<Flow> onBack(Machine &m) {
	auto j = m.back();
	return j ? Result<Flow>(Flow::Continue) : std::unexpected(j.error());
}

Result<Flow> onJumpIf(Machine &m) { return conditional(m, false); }

Result<Flow> onCallIf(Machine &m) { return conditional(m, true); }

Result<Flow> onGetStartedIndex(Machine &m) {
	auto id = m.u16();
	if (!id) {
		return std::unexpected(id.error());
	}
	const std::uint16_t n = m.state().number;
	auto set = setVariable(m.state(), *id, eventIndex(n));
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// A zone's own number is refused: the state does not keep the zone's file, and the ROM names only common scripts.
Result<Flow> onCallScript(Machine &m) {
	auto number = m.u16();
	if (!number) {
		return std::unexpected(number.error());
	}
	if (*number < kFirstCommonScript) {
		return fail(std::format("script {} is a zone's own, and the zone's file is not known here", *number));
	}
	if (auto started = start(m.state(), m.files(), formats::resolveScript(*number, 0, 0)); !started) {
		return std::unexpected(started.error());
	}
	m.state().calling = true;
	m.context().until = Until::Called;
	return Flow::Yield;
}

// The caller of 20 goes on; this script does not end here.
Result<Flow> onEndCalled(Machine &m) {
	m.state().calling = false;
	return Flow::Continue;
}

// 439 and 440 (script-commands/400-499.md, Commands 439 and 440): a variable and n (a value); goes on at the next step.
Commands::Meaning randomBelow(Command command) {
	return [command](Machine &m) -> Result<Flow> {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		auto n = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!n) {
			return std::unexpected(n.error());
		}
		if (*n == 0) {
			return fail(std::format("{}: a random number below 0", command));
		}
		auto drawn = fieldDraw(m, std::format("{}", command));
		if (!drawn) {
			return std::unexpected(drawn.error());
		}
		if (auto set = setVariable(m.state(), *out, static_cast<std::uint16_t>(*drawn % *n)); !set) {
			return std::unexpected(set.error());
		}
		m.context().until = Until::Frames;
		return Flow::Yield;
	};
}

// 658 (script-commands/600-699.md, Command 658): a chance P (a byte), then a variable; one field draw r % 101 gives 1
// when r <= P, else 0, so P 100 or more always gives 1. The script goes on at once.
Result<Flow> onPercentRoll(Machine &m) {
	constexpr std::uint16_t kFaces = 101;
	auto p = m.u8();
	auto out = p ? m.u16() : std::unexpected(p.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	auto drawn = fieldDraw(m, "658");
	if (!drawn) {
		return std::unexpected(drawn.error());
	}
	const bool hit = *drawn % kFaces <= *p;
	if (auto set = setVariable(m.state(), *out, hit ? 1 : 0); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 592 (script-commands/500-599.md, Command 592): no operands; two field draws, the second of which variable 0x403C
// keeps (the game writes both halves of their word there), and 0x403D is not written. 635 (600-699.md, Command 635):
// variable 0x4041 = one draw % 98 + 2. Both go on at once.
Result<Flow> onDrawWeekSeed(Machine &m) {
	constexpr std::uint16_t kKept = 0x403C;
	auto first = fieldDraw(m, "592");
	auto second = first ? fieldDraw(m, "592") : first;
	if (!second) {
		return std::unexpected(second.error());
	}
	if (auto set = setVariable(m.state(), kKept, *second); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

Result<Flow> onDrawLottery(Machine &m) {
	constexpr std::uint16_t kPicked = 0x4041, kSpan = 98, kLeast = 2;
	auto drawn = fieldDraw(m, "635");
	if (!drawn) {
		return std::unexpected(drawn.error());
	}
	if (auto set = setVariable(m.state(), kPicked, static_cast<std::uint16_t>(*drawn % kSpan + kLeast)); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 735 (script-commands/700-799.md, Command 735): a variable; one field draw's low four bits, 0-15. The script goes on
// at once.
Result<Flow> onFieldNibble(Machine &m) {
	constexpr std::uint16_t kLowBits = 0xF;
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto drawn = fieldDraw(m, "735");
	if (!drawn) {
		return std::unexpected(drawn.error());
	}
	if (auto set = setVariable(m.state(), *out, static_cast<std::uint16_t>(*drawn & kLowBits)); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 651 (script-commands/600-699.md, Command 651): N (a byte), then a variable; 1 when event variable kFirstTargeted + N
// holds its target, else 0. The game takes N 4 past its table; the engine refuses it. The script goes on at once.
Result<Flow> onAtTarget(Machine &m) {
	constexpr std::uint16_t kFirstTargeted = 0x4043;
	constexpr std::array<std::uint16_t, 4> kTargets{4617, 4370, 4387, 4355};
	auto n = m.u8();
	auto out = n ? m.u16() : std::unexpected(n.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	if (*n >= kTargets.size()) {
		return fail(std::format("651 with {}: the targets are 0-{}", *n, kTargets.size() - 1));
	}
	auto held = variable(m.state(), static_cast<std::uint16_t>(kFirstTargeted + *n));
	if (!held) {
		return std::unexpected(held.error());
	}
	if (auto set = setVariable(m.state(), *out, *held == kTargets[*n] ? 1 : 0); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 614 (script-commands/600-699.md, Command 614): clears event flag kCleared614; the script goes on at once.
Result<Flow> onClearFlag614(Machine &m) {
	constexpr std::uint16_t kCleared614 = 0x97C;
	if (auto cleared = setFlag(m.state(), kCleared614, false); !cleared) {
		return std::unexpected(cleared.error());
	}
	return Flow::Continue;
}

// 582 (script-commands/500-599.md, Command 582): a variable gets kAnswer, whatever the state.
Result<Flow> onAlwaysTwelve(Machine &m) {
	constexpr std::uint16_t kAnswer = 12;
	auto target = m.u16();
	if (!target) {
		return std::unexpected(target.error());
	}
	auto set = setVariable(m.state(), *target, kAnswer);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 93 (script-commands/500-599.md, Command 93): no operands. The game loads sound scene 0x3F, which plays nothing by
// itself; the engine reads each sound as it starts, and the script goes on at the next frame.
Result<Flow> onSoundScene93(Machine &m) {
	m.context().until = Until::Frames;
	return Flow::Yield;
}

// 801 (script-commands/800-899.md, Commands 801 and 802): a value, only 0. The game runs the Distortion World's
// effect of that number in its map code; the engine makes no such effect (O178), and the script goes on at the next
// frame.
Result<Flow> onDistortionEffect(Machine &m) {
	auto effect = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!effect) {
		return std::unexpected(effect.error());
	}
	if (*effect != 0) {
		return fail(std::format("801: effect {} is not 0, the only one the game has", *effect));
	}
	m.context().until = Until::Frames;
	return Flow::Yield;
}

// 336 (script-commands/300-399.md, Command 336): no operands. The game ends the link's work, which play never has, and
// the script goes on kFrames later (tools/harness/script_link_end.py).
Result<Flow> onEndLink(Machine &m) {
	constexpr std::uint16_t kFrames = 3;
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(kFrames - 1);
	return Flow::Yield;
}

// 794 (script-commands/500-599.md, Command 794): a species (a value), marked seen in the Pokédex by play; the script
// goes on kFrames later.
Result<Flow> onMarkSeen(Machine &m) {
	constexpr std::uint16_t kFrames = 3;
	auto species = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!species) {
		return std::unexpected(species.error());
	}
	if (*species == 0 || *species > kLastSpecies) {
		return fail(std::format("794: species {} is not one of 1-{}", *species, kLastSpecies));
	}
	m.state().seenSpecies.push_back(*species);
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(kFrames - 1);
	return Flow::Yield;
}

// 520 (script-commands/500-599.md, Commands 520 and 521): a species and a gender (values); the species' picture shows
// in a window and is marked seen, and the script goes on kFrames later (the game's picture load). 521 (no operands)
// closes the window and goes on at the next frame.
Result<Flow> onShowPicture(Machine &m) {
	constexpr std::uint16_t kFrames = 7;
	auto species = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	auto gender = species.and_then([&](std::uint16_t) { return m.u16(); }).and_then([&](std::uint16_t o) {
		return value(m.state(), o);
	});
	if (!gender) {
		return std::unexpected(gender.error());
	}
	if (*species == 0 || *species > kLastSpecies || *gender > kLastPictureGender) {
		return fail(std::format("520: species {} with gender {} has no picture", *species, *gender));
	}
	m.state().picture = SpeciesPicture{*species, static_cast<std::uint8_t>(*gender)};
	m.state().seenSpecies.push_back(*species);
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(kFrames - 1);
	return Flow::Yield;
}

Result<Flow> onClosePicture(Machine &m) {
	if (!m.state().picture) {
		return fail("521 closes a picture window, and none is open");
	}
	m.state().picture.reset();
	m.context().until = Until::Frames;
	m.context().wait = 0;
	return Flow::Yield;
}

// 505 (script-commands/500-599.md, Command 505): its value is read and nothing is done. 335 (Command 335) has no
// operands and does nothing.
Result<Flow> onNothing505(Machine &m) {
	auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!got) {
		return std::unexpected(got.error());
	}
	return Flow::Continue;
}

// 438 (script-commands/400-499.md, Command 438): the period of the day the hour falls in.
Result<Flow> onTimeOfDay(Machine &m) {
	constexpr std::array<std::uint8_t, 24> kPeriods{4, 4, 4, 4, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3};
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto hour = m.input().hour;
	if (!hour || *hour >= kPeriods.size()) {
		return fail("438 needs the clock's hour");
	}
	if (auto set = setVariable(m.state(), *out, kPeriods.at(*hour)); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 564 and 616 (script-commands/500-599.md, Commands 564 and 616): the clock's weekday (0 Sunday) and hour, into a
// variable.
Result<std::uint16_t> weekdayAnswer(Machine &m) {
	if (!m.input().date) {
		return fail("564 needs the clock's date");
	}
	return std::uint16_t{(*m.input().date)[0]};
}

Result<std::uint16_t> hourAnswer(Machine &m) {
	if (!m.input().hour) {
		return fail("616 needs the clock's hour");
	}
	return std::uint16_t{*m.input().hour};
}

// 756 (script-commands/700-799.md, Command 756): four variables. All four start as kNoPick; the first gets a pick of
// eight from kFirstPicks, the next two picks of nine that differ from the earlier ones (the ninth is none), and the
// last a pick of six from kSecondPicks (the sixth is none); each pick draws the field generator until it is done, at
// most kPickTries times. Goes on at once.
Result<Flow> onDrawPicks(Machine &m) {
	constexpr std::array<std::uint16_t, 9> kFirstPicks{0x7E, 0x7F, 0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x01};
	constexpr std::array<std::uint16_t, 5> kSecondPicks{0x8D, 0x8E, 0x8F, 0x90, 0x91};
	constexpr std::uint16_t kNoPick = 0xFFF, kFirstOfEight = 7;
	constexpr int kPickTries = 8;
	std::array<std::uint16_t, 4> out{};
	for (std::uint16_t &o : out) {
		auto id = m.u16();
		if (!id) {
			return std::unexpected(id.error());
		}
		o = *id;
		if (auto set = setVariable(m.state(), o, kNoPick); !set) {
			return std::unexpected(set.error());
		}
	}
	// A pick of `count`, where count - 1 is none, avoiding `avoid`; none after kPickTries draws.
	const auto pick = [&m](std::uint16_t count, std::initializer_list<std::uint16_t> avoid) -> Result<std::uint16_t> {
		const std::uint16_t none = count - 1;
		for (int i = 0; i < kPickTries; ++i) {
			auto drawn = fieldDraw(m, "756");
			if (!drawn) {
				return std::unexpected(drawn.error());
			}
			const auto d = static_cast<std::uint16_t>(*drawn % count);
			if (d == none || std::ranges::find(avoid, d) == avoid.end()) {
				return d;
			}
		}
		return none;
	};
	auto first = fieldDraw(m, "756");
	if (!first) {
		return std::unexpected(first.error());
	}
	const auto a = static_cast<std::uint16_t>(*first & kFirstOfEight);
	auto b = pick(kFirstPicks.size(), {a});
	if (!b) {
		return std::unexpected(b.error());
	}
	auto c = pick(kFirstPicks.size(), {a, *b});
	if (!c) {
		return std::unexpected(c.error());
	}
	auto d = pick(kSecondPicks.size() + 1, {});
	if (!d) {
		return std::unexpected(d.error());
	}
	const std::array<std::optional<std::uint16_t>, 4> got{
		kFirstPicks[a], *b < kFirstPicks.size() - 1 ? std::optional{kFirstPicks[*b]} : std::nullopt,
		*c < kFirstPicks.size() - 1 ? std::optional{kFirstPicks[*c]} : std::nullopt,
		*d < kSecondPicks.size() ? std::optional{kSecondPicks[*d]} : std::nullopt};
	for (std::size_t i = 0; i < out.size(); ++i) {
		if (got[i]) {
			if (auto set = setVariable(m.state(), out[i], *got[i]); !set) {
				return std::unexpected(set.error());
			}
		}
	}
	return Flow::Continue;
}

// 758 (script-commands/700-799.md, Command 758): values A and B, then a variable; with no Nintendo Wi-Fi Connection
// settings saved, which play never has, the variable gets 0, no app opens, and the script goes on at the next step
// (O173).
Result<Flow> onWifiApp(Machine &m) {
	for (int operand = 0; operand < 2; ++operand) {
		if (auto v = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); }); !v) {
			return std::unexpected(v.error());
		}
	}
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (auto set = setVariable(m.state(), *out, 0); !set) {
		return std::unexpected(set.error());
	}
	m.context().until = Until::Frames;
	return Flow::Yield;
}

// 803 (script-commands/800-899.md, Command 803): 1 when two minutes have passed since the field system's stamp (+
// 0xC4), which is 0 as found and which no command is known to write (O171).
Result<std::uint16_t> clockPassedAnswer(Machine &m) {
	constexpr std::uint64_t kClockStamp = 0, kPassedSeconds = 120;
	if (!m.input().clockSeconds) {
		return fail("803 needs the clock");
	}
	return std::uint16_t{*m.input().clockSeconds - kClockStamp >= kPassedSeconds};
}

// 787 (script-commands/700-799.md, Command 787): the game's heap check shows nothing, and the engine keeps no heaps.
Result<Flow> onCheckHeaps(Machine &m) {
	auto mode = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!mode) {
		return std::unexpected(mode.error());
	}
	return Flow::Continue;
}

// 352 and 353 (script-commands/300-399.md, Commands 352, 353, 463, 464 and 465), and 358 and 359 (Commands 358 and
// 359): one reads its flag into a variable, the other sets it.
Commands::Meaning readFlag(std::uint16_t number) {
	return [number](Machine &m) -> Result<Flow> {
		auto target = m.u16();
		if (!target) {
			return std::unexpected(target.error());
		}
		auto on = flag(m.state(), number);
		if (!on) {
			return std::unexpected(on.error());
		}
		auto set = setVariable(m.state(), *target, *on ? 1 : 0);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	};
}

Commands::Meaning raiseFlag(std::uint16_t number) {
	return [number](Machine &m) -> Result<Flow> {
		auto set = setFlag(m.state(), number, true);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	};
}

// A variable against a plain number (the second operand is not looked up), and a variable against a variable.
Result<Flow> onCompareNumber(Machine &m) {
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
}

Result<Flow> onCompareVariables(Machine &m) {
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
}

Result<Flow> onSetFlag(Machine &m) { return onFlag(m, 0, false, setOn); }

Result<Flow> onClearFlag(Machine &m) { return onFlag(m, 0, false, setOff); }

Result<Flow> onTestFlag(Machine &m) { return onFlag(m, 0, false, test); }

Result<Flow> onSetFlagAt(Machine &m) { return onFlag(m, kFlagAtBase, true, setOn); }

// 34: the operand is always a variable, never a number (game-scripts.md, Variables and flags).
Result<Flow> onSetFlagNamed(Machine &m) {
	auto n = m.u16().and_then([&](std::uint16_t v) { return variable(m.state(), v); });
	if (!n) {
		return std::unexpected(n.error());
	}
	if (auto set = setOn(m, *n); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

Result<Flow> onClearFlagAt(Machine &m) { return onFlag(m, kFlagAtBase, true, setOff); }

Result<Flow> onTestFlagAt(Machine &m) { return onFlag(m, kFlagAtBase, true, test); }

// Arithmetic wraps at 16 bits, as the handlers store a halfword.
Result<Flow> onAdd(Machine &m) { return update(m, value, [](int a, int b) { return a + b; }); }

Result<Flow> onSubtract(Machine &m) { return update(m, value, [](int a, int b) { return a - b; }); }

Result<Flow> onSetNumber(Machine &m) { return update(m, number, [](int, int b) { return b; }); }

Result<Flow> onCopy(Machine &m) { return update(m, variable, [](int, int b) { return b; }); }

Result<Flow> onSetValue(Machine &m) { return update(m, value, [](int, int b) { return b; }); }

// 60 (script-commands/000-099.md, Command 60): no operands. In a zone whose place (the header's +0x12) is not 0, the
// field menu opens when the script ends; elsewhere nothing changes.
Result<Flow> onMenuAfter(Machine &m) {
	if (!m.input().place) {
		return std::unexpected(Error{"60 needs the zone's place"});
	}
	if (*m.input().place != 0) {
		m.state().menuAfter = true;
	}
	return Flow::Continue;
}

// 537 (script-commands/500-599.md, Command 537): a value, which variable 0x403B takes.
Result<Flow> onSetVariable403B(Machine &m) {
	constexpr std::uint16_t kTarget = 0x403B;
	auto v = values<1>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	auto set = setVariable(m.state(), kTarget, (*v)[0]);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

Commands::Meaning lowerFlag(std::uint16_t number) {
	return [number](Machine &m) -> Result<Flow> {
		if (auto set = setOff(m, number); !set) {
			return std::unexpected(set.error());
		}
		return Flow::Continue;
	};
}

// 463-465: a mode byte (0 clear, 1 set, 2 read into the variable after it) on one flag each.
Commands::Meaning moveFlag(Command command, std::uint16_t number) {
	return [command, number](Machine &m) -> Result<Flow> {
		constexpr std::uint8_t kSetMode = 1, kReadMode = 2;
		auto mode = m.u8();
		if (!mode) {
			return std::unexpected(mode.error());
		}
		if (*mode < kReadMode) {
			auto set = setFlag(m.state(), number, *mode == kSetMode);
			return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
		}
		if (*mode > kReadMode) {
			return fail(std::format("{} has mode {}, past the 3 known", command, *mode));
		}
		auto target = m.u16();
		auto on = flag(m.state(), number);
		if (!target || !on) {
			return std::unexpected(!target ? target.error() : on.error());
		}
		auto set = setVariable(m.state(), *target, *on ? 1 : 0);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	};
}

}  // namespace

void addFlowCommands(Commands &c) {
	using formats::command::back;
	using formats::command::call;
	using formats::command::callIf;
	using formats::command::end;
	using formats::command::jump;
	using formats::command::jumpIf;
	// 0 (game-scripts.md, Flow): does nothing, and the script goes on in the same frame (tools/harness/script_nop.py).
	c.set(Command::Nothing, [](Machine &) -> Result<Flow> { return Flow::Continue; });
	c.set(end, onEnd);
	c.set(jump, onJump);
	c.set(call, onCall);
	c.set(back, onBack);
	c.set(jumpIf, onJumpIf);
	c.set(callIf, onCallIf);
	c.set(Command::GetStartedIndex, onGetStartedIndex);
	c.set(Command::CallScript, onCallScript);
	c.set(Command::EndCalled, onEndCalled);
	c.set(Command::RandomBelow, randomBelow(Command::RandomBelow));
	c.set(Command::RandomBelowToo, randomBelow(Command::RandomBelowToo));
	c.set(Command::PercentRoll, onPercentRoll);
	c.set(Command::FieldNibble, onFieldNibble);
	c.set(Command::DrawWeekSeed, onDrawWeekSeed);
	c.set(Command::DrawLottery, onDrawLottery);
	c.set(Command::AtTarget, onAtTarget);
	c.set(Command::ClearFlag614, onClearFlag614);
	c.set(Command::Nothing505, onNothing505);
	c.set(Command::AlwaysTwelve, onAlwaysTwelve);
	c.set(Command::SoundScene93, onSoundScene93);
	c.set(Command::DistortionEffect, onDistortionEffect);
	// 802 (script-commands/800-899.md, Commands 801 and 802): no operands; the game ends 801's effect in its map code
	// (O178), and the script goes on in the same frame.
	c.set(Command::DistortionEffectEnd, [](Machine &) -> Result<Flow> { return Flow::Continue; });
	c.set(Command::MarkSeen, onMarkSeen);
	c.set(Command::ShowPicture, onShowPicture);
	c.set(Command::ClosePicture, onClosePicture);
	c.set(Command::EndLink, onEndLink);
	c.set(Command::Nothing335, [](Machine &) -> Result<Flow> { return Flow::Continue; });
	c.set(Command::TimeOfDay, onTimeOfDay);
	c.set(Command::Weekday, given(Command::Weekday, weekdayAnswer));
	c.set(Command::Hour, given(Command::Hour, hourAnswer));
	c.set(Command::ClockPassed, given(Command::ClockPassed, clockPassedAnswer));
	c.set(Command::WifiApp, onWifiApp);
	c.set(Command::DrawPicks, onDrawPicks);
	c.set(Command::CheckHeaps, onCheckHeaps);
	c.set(Command::ReadCompanion, readFlag(kCompanionFlag));
	c.set(Command::SetCompanion, raiseFlag(kCompanionFlag));
	c.set(Command::ReadFame, readFlag(kFameFlag));
	c.set(Command::SetFame, raiseFlag(kFameFlag));
	c.set(Command::StrengthFlag, moveFlag(Command::StrengthFlag, kStrengthFlag));
	c.set(Command::FlashFlag, moveFlag(Command::FlashFlag, kFlashFlag));
	c.set(Command::DefogFlag, moveFlag(Command::DefogFlag, kDefogFlag));
	c.set(Command::ClearCompanion, lowerFlag(kCompanionFlag));
	c.set(Command::MenuAfter, onMenuAfter);
	c.set(Command::SetVariable403B, onSetVariable403B);

	c.set(Command::ReadStepMark, readFlag(kStepMarkFlag));
	c.set(Command::SetStepMark, raiseFlag(kStepMarkFlag));
	c.set(Command::ClearStepMark, lowerFlag(kStepMarkFlag));
	c.set(Command::CompareNumber, onCompareNumber);
	c.set(Command::CompareVariables, onCompareVariables);
	c.set(Command::SetFlag, onSetFlag);
	c.set(Command::ClearFlag, onClearFlag);
	c.set(Command::TestFlag, onTestFlag);
	c.set(Command::SetFlagAt, onSetFlagAt);
	c.set(Command::SetFlagNamed, onSetFlagNamed);
	c.set(Command::ClearFlagAt, onClearFlagAt);
	c.set(Command::TestFlagAt, onTestFlagAt);
	c.set(Command::Add, onAdd);
	c.set(Command::Subtract, onSubtract);
	c.set(Command::SetNumber, onSetNumber);
	c.set(Command::Copy, onCopy);
	c.set(Command::SetValue, onSetValue);
}

Commands Commands::engine() {
	Commands c;
	addFlowCommands(c);
	addSoundCommands(c);
	addTextCommands(c);
	addMenuCommands(c);
	addBufferCommands(c);
	addMoneyCommands(c);
	addPeopleCommands(c);
	addFieldCommands(c);
	addMapCommands(c);
	addTvCommands(c);
	addGroupCommands(c);
	addLinkCommands(c);
	addTvSetCommands(c);
	addUndergroundCommands(c);
	addChatotCommands(c);
	addDexCommands(c);
	addTutorCommands(c);
	addContestCommands(c);
	addPartyCommands(c);
	addRibbonCommands(c);
	addGiftCommands(c);
	addShopCommands(c);
	addKeyCommands(c);
	addSaveCommands(c);
	addFrontierCommands(c);
	addFacilityCommands(c);
	addPointsCommands(c);
	addTowerCommands(c);
	addRecordCommands(c);
	addBattleCommands(c);
	addBerryCommands(c);
	addHoneyCommands(c);
	addDayCareCommands(c);
	return c;
}

}  // namespace pt::script
