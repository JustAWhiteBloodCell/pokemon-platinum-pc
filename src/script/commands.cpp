// The meanings the engine knows, in C++ (docs/design/script-runner.md). Each names its evidence: flow is confirmed by
// the structure of every script file (game-scripts.md, Flow); the rest is read off the command's handler, and those a
// harness run has shown by changing memory are marked confirmed (tools/harness/script_commands.py; game-scripts.md,
// Variables and flags).

#include <array>
#include <format>
#include <utility>

#include "script/movement.h"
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
inline constexpr std::uint16_t bufferPlayerName = 205;
inline constexpr std::uint16_t bufferRivalName = 206;
inline constexpr std::uint16_t getGender = 333;
inline constexpr std::uint16_t getStartedIndex = 228;
inline constexpr std::uint16_t callScript = 20;
inline constexpr std::uint16_t endCalled = 21;
inline constexpr std::uint16_t getMovement = 685;
inline constexpr std::uint16_t getDoubleTrainer = 233;
inline constexpr std::uint16_t trainerMusic = 234, canFightDouble = 238;
inline constexpr std::uint16_t trainerBattle = 229, firstTrainerBattle = 239, partnerBattle = 672;
inline constexpr std::uint16_t notLost = 236, notWonOrRan = 237;
inline constexpr std::uint16_t showBoard = 54, boardRequest = 56, waitBoard = 57;
inline constexpr std::uint16_t openWindow = 51, trainerLine = 230, trainerKinds = 231, otherTrainerKinds = 232;
inline constexpr std::uint16_t move = 94;
inline constexpr std::uint16_t waitMoves = 95;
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
		m.state().windowOpen = true;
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
	// Confirmed: the player's name (205) or the rival's (206) goes into message buffer n.
	for (const auto &[command, text] : {std::pair{id::bufferPlayerName, Text::PlayerName},
									   std::pair{id::bufferRivalName, Text::RivalName}}) {
		c.set(command, [text](Machine &m) -> Result<Flow> {
			auto n = m.u8();
			if (!n) {
				return std::unexpected(n.error());
			}
			if (*n >= bufferCount) {
				return std::unexpected(Error{std::format("message buffer {} is past the {} kept", *n, bufferCount)});
			}
			m.state().buffers[*n] = text;
			return Flow::Continue;
		});
	}
	// Confirmed: the variable gets the player's gender.
	c.set(id::getGender, [](Machine &m) -> Result<Flow> {
		auto id = m.u16();
		if (!id) {
			return std::unexpected(id.error());
		}
		auto set = setVariable(m.state(), *id, m.state().gender);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	// Confirmed: the variable gets the number the event was started with, counted within its range: less 2999 below
	// 5000, less 4999 from 5000 on, in 16 bits.
	c.set(id::getStartedIndex, [](Machine &m) -> Result<Flow> {
		auto id = m.u16();
		if (!id) {
			return std::unexpected(id.error());
		}
		const std::uint16_t n = m.state().number;
		auto set = setVariable(m.state(), *id, static_cast<std::uint16_t>(n - (n < 5000 ? 2999 : 4999)));
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	// Confirmed: starts script `number` in a new context, which runs this same frame, and waits until a script runs
	// 21. Every use in the ROM names a common script (2000 or more); a zone's own number would need the zone's file,
	// which the state does not keep.
	c.set(id::callScript, [](Machine &m) -> Result<Flow> {
		auto number = m.u16();
		if (!number) {
			return std::unexpected(number.error());
		}
		if (*number < 2000) {
			return fail(std::format("script {} is a zone's own, and the zone's file is not known here", *number));
		}
		if (auto started = start(m.state(), m.files(), formats::resolveScript(*number, 0, 0)); !started) {
			return std::unexpected(started.error());
		}
		m.state().calling = true;
		m.context().until = Until::Called;
		return Flow::Yield;
	});
	// Confirmed: the first variable gets the movement code of the person present with the local id the second names
	// (looked up), or 0 if there is none.
	c.set(id::getMovement, [](Machine &m) -> Result<Flow> {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		auto who = m.u16().and_then([&](std::uint16_t operand) { return value(m.state(), operand); });
		if (!who) {
			return std::unexpected(who.error());
		}
		if (!m.input().movementOf) {
			return fail("685 asks for a person's movement, and no field answers here");
		}
		auto set = setVariable(m.state(), *out, m.input().movementOf(*who).value_or(0));
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	// Confirmed: the variable gets 1 if the trainer the event's number names (as 228 counts it) has a non-zero battle
	// kind word, else 0. Past the archive the game reads whatever its loader leaves; here that is an error.
	c.set(id::getDoubleTrainer, [](Machine &m) -> Result<Flow> {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		if (!m.input().trainerKind) {
			return fail("233 asks for a trainer's battle kind, and no trainer data is given here");
		}
		const std::uint16_t n = m.state().number;
		const auto index = static_cast<std::uint16_t>(n - (n < 5000 ? 2999 : 4999));
		const auto kind = m.input().trainerKind(index);
		if (!kind) {
			return fail(std::format("233: event number {} names trainer {}, past the trainer archive", n, index));
		}
		auto set = setVariable(m.state(), *out, *kind != 0 ? 1 : 0);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	// Confirmed: asks for the encounter music of the trainer named (looked up); the game plays the music its table
	// pairs with the trainer's class at once, and the script goes on.
	c.set(id::trainerMusic, [](Machine &m) -> Result<Flow> {
		auto trainer = m.u16().and_then([&](std::uint16_t operand) { return value(m.state(), operand); });
		if (!trainer) {
			return std::unexpected(trainer.error());
		}
		m.state().trainerMusic = *trainer;
		return Flow::Continue;
	});
	// Confirmed: the variable gets 1 if two or more of the party's Pokémon can fight (a double battle), else 0.
	c.set(id::canFightDouble, [](Machine &m) -> Result<Flow> {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		if (!m.input().fighters) {
			return fail("238 asks how many of the party can fight, and no party is given here");
		}
		auto set = setVariable(m.state(), *out, *m.input().fighters >= 2 ? 1 : 0);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	// 229, 239, 672: game-scripts.md, Commands 229, 672 and 239. Whoever runs battles ends the wait (O42).
	const auto battle = [](std::size_t named, bool partnered) {
		return [named, partnered](Machine &m) -> Result<Flow> {
			std::array<std::uint16_t, 3> t{};
			for (std::size_t i = 0; i < named; ++i) {
				auto v = m.u16().and_then([&](std::uint16_t operand) { return value(m.state(), operand); });
				if (!v) {
					return std::unexpected(v.error());
				}
				t[i] = *v;
			}
			BattleRequest r;
			if (named == 0) {
				r.enemy1 = 1;
			} else if (partnered) {
				r = {t[1], t[0], t[2]};
			} else {
				r = {t[0], m.input().partner, t[1]};
			}
			m.state().battle = r;
			m.context().until = Until::Battle;
			return Flow::Yield;
		};
	};
	c.set(id::trainerBattle, battle(2, false));
	c.set(id::partnerBattle, battle(3, true));
	c.set(id::firstTrainerBattle, battle(0, false));
	// Confirmed: the variable gets 0 if the last battle was lost or drawn (result 2 or 3), else 1.
	c.set(id::notLost, [](Machine &m) -> Result<Flow> {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		const auto r = m.state().battleResult;
		auto set = setVariable(m.state(), *out, r == 2 || r == 3 ? 0 : 1);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	// Confirmed: the variable gets 0 if the last battle was won or run from (result 1 or 4), else 1.
	c.set(id::notWonOrRan, [](Machine &m) -> Result<Flow> {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		const auto r = m.state().battleResult;
		auto set = setVariable(m.state(), *out, r == 1 || r == 4 ? 0 : 1);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	// The field plays the list (game-scripts.md, Movement lists). 0xF1 and 0xF2 are special objects, not run (O40).
	c.set(id::move, [](Machine &m) -> Result<Flow> {
		auto who = m.u16().and_then([&](std::uint16_t operand) { return value(m.state(), operand); });
		if (!who) {
			return std::unexpected(who.error());
		}
		auto offset = m.s32();
		if (!offset) {
			return std::unexpected(offset.error());
		}
		if (*who == 0xF1 || *who == 0xF2) {
			return fail(std::format("94 on object {:#x}, a special object, is not run yet", *who));
		}
		const std::int64_t start = static_cast<std::int64_t>(m.context().position) + *offset;
		const rom::Bytes file = m.file();
		MoveRequest request{*who, {}};
		for (std::int64_t at = start;; at += 4) {
			if (at < 0 || !rom::fits(file, static_cast<std::size_t>(at), 4)) {
				return fail("94: the movement list runs past the file");
			}
			const MoveStep st{rom::le16(file, static_cast<std::size_t>(at)), rom::le16(file, static_cast<std::size_t>(at) + 2)};
			if (st.action == movementEnd) {
				break;
			}
			if (!action(st.action)) {
				return fail(std::format("94: movement action {} has no known meaning", st.action));
			}
			if (request.steps.size() == movementMostSteps) {
				return fail("94: the movement list is longer than any the game has");
			}
			request.steps.push_back(st);
		}
		if (m.state().moving == 0xFF) {
			return fail("94: more movements running than the game counts");
		}
		m.state().moves.push_back(std::move(request));
		++m.state().moving;
		return Flow::Continue;
	});
	// Confirmed: waits until every movement started by 94 has ended.
	c.set(id::waitMoves, [](Machine &m) -> Result<Flow> {
		m.context().until = Until::Moved;
		return Flow::Yield;
	});
	// Confirmed: the script that 20 waits on is done with; the caller goes on (this script does not end here).
	c.set(id::endCalled, [](Machine &m) -> Result<Flow> {
		m.state().calling = false;
		return Flow::Continue;
	});
	// Confirmed: the message box closes, and the script goes on at once.
	c.set(id::closeMessage, [](Machine &m) -> Result<Flow> {
		m.state().message.reset();
		m.state().windowOpen = false;
		return Flow::Continue;
	});
	// 54, 56, 57: game-scripts.md, Signboards. Nothing draws the board yet (O46).
	c.set(id::showBoard, [](Machine &m) -> Result<Flow> {
		auto index = m.u8();
		auto style = index.and_then([&](std::uint8_t) { return m.u8(); });
		auto picture = style.and_then([&](std::uint8_t) { return m.u16(); });
		auto unused = picture.and_then([&](std::uint16_t) { return m.u16(); });
		if (!unused) {
			return std::unexpected(unused.error());
		}
		if (*style > 2) {
			return fail(std::format("54: signboard style {} is not one the scripts use", *style));
		}
		m.state().board = Board{*style, *picture, 0, 0};
		m.state().message = Message{m.context().messages, *index};
		m.context().until = Until::MessageOut;
		return Flow::Yield;
	});
	c.set(id::boardRequest, [](Machine &m) -> Result<Flow> {
		auto request = m.u8();
		if (!request) {
			return std::unexpected(request.error());
		}
		if (!m.state().board) {
			return fail("56: there is no signboard");
		}
		if (*request == 4) {
			m.state().board.reset();
			m.state().message.reset();
		} else if (*request == 2 || *request == 3) {
			m.state().board->request = *request;
			m.state().board->frames = 0;
		} else {
			return fail(std::format("56: signboard request {} has no known meaning", *request));
		}
		return Flow::Continue;
	});
	c.set(id::waitBoard, [](Machine &m) -> Result<Flow> {
		if (!m.state().board || m.state().board->request == 0) {
			return Flow::Continue;
		}
		m.context().until = Until::Board;
		return Flow::Yield;
	});
	// Confirmed: an empty window; the script does not wait.
	c.set(id::openWindow, [](Machine &m) -> Result<Flow> {
		m.state().windowOpen = true;
		return Flow::Continue;
	});
	// game-scripts.md, Command 230. A missing line is refused: the game's wait then is not explained (O45).
	c.set(id::trainerLine, [](Machine &m) -> Result<Flow> {
		auto ops = pair(m);
		if (!ops) {
			return std::unexpected(ops.error());
		}
		auto trainer = value(m.state(), ops->first);
		auto kind = value(m.state(), ops->second);
		if (!trainer || !kind) {
			return std::unexpected(!trainer ? trainer.error() : kind.error());
		}
		if (!m.input().trainerText) {
			return fail("230 asks for a trainer's line, and no trainer messages are given here");
		}
		const auto entry = m.input().trainerText(*trainer, *kind);
		if (!entry) {
			return fail(std::format("230: trainer {}, kind {}: the trainer has no line of that kind", *trainer, *kind));
		}
		m.state().message = Message{trainerBank, *entry};
		m.state().windowOpen = true;
		m.context().until = Until::MessageOut;
		return Flow::Yield;
	});
	// 231, 232: the kinds 230 shows, by single trainer, first or second of a pair (game-scripts.md).
	const auto kinds = [](std::array<std::array<std::uint16_t, 3>, 3> sets, std::uint16_t command) {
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
			const auto index = static_cast<std::uint16_t>(n - (n < 5000 ? 2999 : 4999));
			const auto kind = m.input().trainerKind(index);
			if (!kind) {
				return fail(std::format("{}: event number {} names trainer {}, past the trainer archive", command, n, index));
			}
			const auto &set = *kind == 0 ? sets[0] : n < 5000 ? sets[1] : sets[2];
			for (std::size_t i = 0; i < 3; ++i) {
				if (auto r = setVariable(m.state(), out[i], set[i]); !r) {
					return std::unexpected(r.error());
				}
			}
			return Flow::Continue;
		};
	};
	c.set(id::trainerKinds, kinds({{{0, 2, 0}, {3, 5, 6}, {7, 9, 10}}}, id::trainerKinds));
	c.set(id::otherTrainerKinds, kinds({{{0x11, 0, 0}, {0x12, 0, 6}, {0x13, 0, 10}}}, id::otherTrainerKinds));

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
