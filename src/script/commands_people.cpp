// People and the player: holding, facing, moving, placing and showing them: what the engine does for each command
// (docs/design/script-runner.md). What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <algorithm>
#include <array>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/movement.h"

namespace pt::script {

namespace {

// A movement list's entries: the action, then the count (game-scripts.md, Command 94).
constexpr std::size_t kMoveStepBytes = 4, kMoveCountAt = 2;
constexpr std::uint8_t kMostMoving = 0xFF;

// 813, 814, 818 and 825 (script-commands/800-899.md, Command 813): asks the field to show or hide the people with no
// ground, and goes on in the same frame.
Commands::Meaning groundShow(Command command, GroundShow show) {
	return [command, show](Machine &m) -> Result<Flow> {
		auto &asked = m.state().groundShows;
		if (asked.size() >= kGroundShows) {
			return fail(std::format("{}: at most {} shows of the people with no ground a frame", command, kGroundShows));
		}
		asked.push_back(show);
		return Flow::Continue;
	};
}

// 433 and 434 (script-commands/400-499.md, Commands 433 and 434): a person's id, a value. The game clears or sets bit
// 0x200 of that person's flag word, which shows or hides the person in drawing; the field is asked to. Both go on at
// once.
Commands::Meaning showPerson(Command command, bool shown) {
	return [command, shown](Machine &m) -> Result<Flow> {
		auto who = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!who) {
			return std::unexpected(who.error());
		}
		auto &asked = m.state().peopleShown;
		if (asked.size() >= kPeopleShown) {
			return fail(std::format("{}: at most {} people are shown or hidden at once", command, kPeopleShown));
		}
		asked.push_back(PersonShown{*who, shown});
		return Flow::Continue;
	};
}

// 618 (script-commands/600-699.md, Command 618): a person's id, n and t, values. The person is shown, then hidden and
// shown in turn every 2 (t + 1) frames, n times, and stays as the last left it; the script goes on (n + 1) 2 (t + 1)
// - 1 frames after this one (tools/harness/script_person_blink.py).
Result<Flow> onBlinkPerson(Machine &m) {
	constexpr std::uint16_t kFramesPerStep = 2, kLongestStep = 0x7FFE;
	auto v = values<3>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	if ((*v)[2] > kLongestStep) {
		return fail(std::format("618: phases of {} frames", (*v)[2]));
	}
	auto &asked = m.state().peopleShown;
	if (asked.size() >= kPeopleShown) {
		return fail(std::format("618: at most {} people are shown or hidden at once", kPeopleShown));
	}
	const auto phase = static_cast<std::uint16_t>(kFramesPerStep * ((*v)[2] + 1));
	asked.push_back(PersonShown{(*v)[0], true});
	m.state().blink = Blink{(*v)[0], phase, (*v)[1], false};
	m.context().until = Until::Blink;
	m.context().wait = static_cast<std::uint16_t>(phase - kFramesPerStep);
	return Flow::Yield;
}

// 283 (script-commands/200-299.md, Command 283): a zone, a warp, an x and a z tile and a facing, values; asks whoever
// keeps the save to write them as its return point, and goes on at once.
Result<Flow> onSetReturnPoint(Machine &m) {
	auto v = values<5>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	m.state().returnPoint = ReturnPoint{(*v)[0], (*v)[1], (*v)[2], (*v)[3], (*v)[4]};
	return Flow::Continue;
}

// 693 (script-commands/600-699.md, Command 693): a zone, an x and a z tile, values; asks the field to keep them as its
// escape point, and goes on at once.
Result<Flow> onSetEscapePoint(Machine &m) {
	auto v = values<3>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	m.state().escapePoint = EscapePoint{(*v)[0], (*v)[1], (*v)[2]};
	return Flow::Continue;
}

// Holds everyone, then waits until no one is mid-step. The game marks the player as still settling and clears the mark
// at its first poll; the poll that finds no one marked ends the frame (open-items.md, O34).
Result<Flow> onHoldPeople(Machine &m) {
	constexpr std::uint16_t settlingPolls = 1;
	m.state().held = true;
	m.context().until = Until::Still;
	m.context().wait = settlingPolls;
	return Flow::Yield;
}

Result<Flow> onReleasePeople(Machine &m) {
	m.state().held = false;
	return Flow::Continue;
}

// The field makes the turn: it knows who was talked to.
Result<Flow> onFacePlayer(Machine &m) {
	m.state().turnToPlayer = true;
	return Flow::Continue;
}

// 0 when no one present has the id.
Result<Flow> onGetMovement(Machine &m) {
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
}

// The field plays the list, on 0xF2 for the person with movement code 0x30 and on 0xF1 for 776's stand-in.
Result<Flow> onMove(Machine &m) {
	auto who = m.u16().and_then([&](std::uint16_t operand) { return value(m.state(), operand); });
	if (!who) {
		return std::unexpected(who.error());
	}
	auto offset = m.s32();
	if (!offset) {
		return std::unexpected(offset.error());
	}
	if (*who == kStandInObject && !m.state().standIn) {
		return fail("94 on object 0xf1 with no stand-in made (776)");
	}
	const std::int64_t start = static_cast<std::int64_t>(m.context().position) + *offset;
	const rom::Bytes file = m.file();
	MoveRequest request{*who, {}};
	for (std::int64_t at = start;; at += static_cast<std::int64_t>(kMoveStepBytes)) {
		if (at < 0 || !rom::fits(file, static_cast<std::size_t>(at), kMoveStepBytes)) {
			return fail("94: the movement list runs past the file");
		}
		const MoveStep st{rom::le16(file, static_cast<std::size_t>(at)), rom::le16(file, static_cast<std::size_t>(at) + kMoveCountAt)};
		if (st.action == kMovementEnd) {
			break;
		}
		if (!action(st.action)) {
			return fail(std::format("94: movement action {} has no known meaning", st.action));
		}
		if (request.steps.size() == kMovementMostSteps) {
			return fail("94: the movement list is longer than any the game has");
		}
		request.steps.push_back(st);
	}
	if (m.state().moving == kMostMoving) {
		return fail("94: more movements running than the game counts");
	}
	m.state().moves.push_back(std::move(request));
	++m.state().moving;
	return Flow::Continue;
}

Result<Flow> onWaitMoves(Machine &m) {
	m.context().until = Until::Moved;
	return Flow::Yield;
}

Result<Flow> onChangePlayer(Machine &m) {
	auto mask = m.u16();
	if (!mask) {
		return std::unexpected(mask.error());
	}
	m.state().playerChanges |= *mask;
	// The game goes on at its next script frame, two frames on.
	m.context().wait = 1;
	return Flow::Yield;
}

Result<Flow> onApplyPlayer(Machine &m) {
	constexpr std::uint16_t kUsualChange = 1u << 0, kHandOverChange = 1u << 8;
	const std::uint16_t changes = std::exchange(m.state().playerChanges, std::uint16_t{0});
	if ((changes & kHandOverChange) != 0) {
		m.state().handingOver = true;
	} else if ((changes & kUsualChange) != 0) {
		m.state().handingOver = false;
	}
	return Flow::Continue;
}

// 101 (script-commands/100-199.md, Command 101): the person present with that id (a value) has their flag set and goes;
// an id no one has changes nothing.
Result<Flow> onRemovePerson(Machine &m) {
	auto who = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!who) {
		return std::unexpected(who.error());
	}
	if (!m.input().flagOf) {
		return fail("101 asks for the people, and no field is given here");
	}
	if (const auto flag = m.input().flagOf(*who)) {
		if (auto set = setFlag(m.state(), *flag, true); !set) {
			return fail(std::format("101: {}", set.error().message));
		}
		m.state().removed.push_back(*who);
	}
	return Flow::Continue;
}

// 776 and 777 (script-commands/700-799.md, Commands 776 and 777): x and z are values. 776 and 102
// (script-commands/700-799.md, Commands 776 and 777, 102 and 103): the stand-in on a tile (two values); 102 also puts
// the camera on it.
Commands::Meaning makeStandIn(bool camera) {
	return [camera](Machine &m) -> Result<Flow> {
		auto read = values<2>(m);
		if (!read) {
			return std::unexpected(read.error());
		}
		const std::array<std::uint16_t, 2> at = *read;
		m.state().standIns.push_back(StandInChange{true, at[0], at[1], camera});
		m.state().standIn = true;
		return Flow::Continue;
	};
}

// 777 and 103: the stand-in deleted; the camera is back on the player in either case.
Commands::Meaning dropStandIn(Command command) {
	return [command](Machine &m) -> Result<Flow> {
		if (!m.state().standIn) {
			return fail(std::format("{} deletes 0xF1's stand-in, and none is made (776 or 102)", command));
		}
		m.state().standIns.push_back(StandInChange{});
		m.state().standIn = false;
		return Flow::Continue;
	};
}

// 445 (script-commands/400-499.md, Command 445).
Result<Flow> onPlayerFacing(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (!m.input().facing) {
		return fail("445 needs the player's facing");
	}
	if (auto set = setVariable(m.state(), *out, *m.input().facing); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

Result<Flow> onLiftPerson(Machine &m) {
	m.state().lift = true;
	return Flow::Continue;
}

// 617 (script-commands/600-699.md, Command 617): a person's id, the cycles, the degrees a step and the sizes on x and
// z, each a value. The shake starts for whoever draws the person, and the script goes on in its last step's frame.
// The game's endless shakes (no cycles or no speed) and speeds whose angles are not all multiples of kShakeSpeedUnit
// are refused.
Result<Flow> onShakePerson(Machine &m) {
	auto read = values<5>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const auto [person, cycles, speed, x, z] = *read;
	if (cycles == 0 || speed == 0 || speed % kShakeSpeedUnit != 0) {
		return fail(std::format("617 shakes {} cycles of {} degrees: not measured", cycles, speed));
	}
	const PersonShake shake{person, cycles, speed, x, z};
	if (shakeFrames(shake) > std::numeric_limits<std::uint16_t>::max()) {
		return fail(std::format("617 shakes for {} frames", shakeFrames(shake)));
	}
	m.state().personShake = shake;
	m.context().wait = static_cast<std::uint16_t>(shakeFrames(shake) - 1);
	m.context().until = Until::Frames;
	return Flow::Yield;
}

// 817 (script-commands/800-899.md, Commands 817 and 818).
Result<Flow> onRaisePeople(Machine &m) {
	m.state().raise = true;
	return Flow::Continue;
}

// 396 (script-commands/500-599.md, Command 396): id and facing, each a value. The person (255 the player) turns at
// once, for the field to make; the script goes on in the same frame.
Result<Flow> onTurnAtOnce(Machine &m) {
	auto read = values<2>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const auto [id, facing] = *read;
	if (facing >= kFacings) {
		return fail(std::format("396: facing {} is not one of the four", facing));
	}
	m.state().turns.push_back(Turn{id, static_cast<std::uint8_t>(facing)});
	return Flow::Continue;
}

// 391 (script-commands/300-399.md, Command 391): id, x, y, z and facing, each a value.
Result<Flow> onPlacePerson(Machine &m) {
	auto read = values<5>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 5> v = *read;
	if (v[4] >= kFacings) {
		return fail(std::format("391: facing {} is not one of the four", v[4]));
	}
	m.state().placements.push_back(Placement{v[0], v[1], v[2], v[3], static_cast<std::uint8_t>(v[4])});
	return Flow::Continue;
}

// 390 (script-commands/300-399.md, Command 390): id, x and z, each a value. People already placed stay where they are.
Result<Flow> onMoveTemplate(Machine &m) {
	auto read = values<3>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 3> v = *read;
	m.state().templateMoves.push_back(TemplateMove{v[0], v[1], v[2]});
	return Flow::Continue;
}

// 392 (script-commands/300-399.md, Command 392): an id and a movement code, each a value.
Result<Flow> onSetTemplateMovement(Machine &m) {
	auto read = values<2>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 2> v = *read;
	m.state().templateMoves.push_back(TemplateMove{v[0], 0, 0, TemplateMove::What::Movement, v[1]});
	return Flow::Continue;
}

// 393 (script-commands/300-399.md, Command 393): an id and a facing, each a value.
Result<Flow> onSetTemplateFacing(Machine &m) {
	auto read = values<2>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 2> v = *read;
	m.state().templateMoves.push_back(TemplateMove{v[0], 0, 0, TemplateMove::What::Facing, v[1]});
	return Flow::Continue;
}

// 100 (script-commands/100-199.md, Command 100): an id, a value; placed after the template moves asked before it.
Result<Flow> onAddPerson(Machine &m) {
	auto who = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!who) {
		return std::unexpected(who.error());
	}
	m.state().additions.push_back(Addition{*who, static_cast<std::uint16_t>(m.state().templateMoves.size())});
	return Flow::Continue;
}

// 785 and 786 (script-commands/700-799.md, Commands 785 and 786): a local id, a value; the field adds or removes the
// person of the zone's own list. Both go on in the same frame.
Commands::Meaning changeListed(Command command, bool remove) {
	return [command, remove](Machine &m) -> Result<Flow> {
		auto who = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!who) {
			return std::unexpected(who.error());
		}
		auto &listed = m.state().listedPeople;
		if (listed.size() >= kListedPeople) {
			return fail(std::format("{}: the game keeps at most {} listed people", command, kListedPeople));
		}
		listed.push_back(ListedPerson{*who, remove});
		return Flow::Continue;
	};
}

Result<Flow> onPlayerTile(Machine &m) {
	auto ops = pair(m);
	if (!ops) {
		return std::unexpected(ops.error());
	}
	if (!m.input().playerAt) {
		return fail("105 asks for the player's tile, and no field is given here");
	}
	const auto [x, z] = *m.input().playerAt;
	auto set = setVariable(m.state(), ops->first, x).and_then([&] { return setVariable(m.state(), ops->second, z); });
	if (!set) {
		return fail(std::format("105: {}", set.error().message));
	}
	return Flow::Continue;
}

// 791 (script-commands/700-799.md, Command 791): three variables get the player's tile x, height in whole tiles (the
// grid height halved toward zero, as a u16) and tile z.
Result<Flow> onPlayerPlace(Machine &m) {
	constexpr std::int32_t kHalvesATile = 2;
	std::array<std::uint16_t, 3> out{};
	for (std::uint16_t &o : out) {
		auto id = m.u16();
		if (!id) {
			return std::unexpected(id.error());
		}
		o = *id;
	}
	if (!m.input().playerAt || !m.input().playerGridHeight) {
		return fail("791 asks for the player's tile and height, and no field is given here");
	}
	const auto [x, z] = *m.input().playerAt;
	const auto height = static_cast<std::uint16_t>(*m.input().playerGridHeight / kHalvesATile);
	auto set = setVariable(m.state(), out[0], x)
				   .and_then([&] { return setVariable(m.state(), out[1], height); })
				   .and_then([&] { return setVariable(m.state(), out[2], z); });
	if (!set) {
		return fail(std::format("791: {}", set.error().message));
	}
	return Flow::Continue;
}

// The field makes the change: it knows who was talked to.
Result<Flow> onSettleTalker(Machine &m) {
	m.state().settleTalker = true;
	return Flow::Continue;
}

// 109 (script-commands/100-199.md, Command 109): the person present with that id (a value) takes the movement code as
// written.
Result<Flow> onSetMovement(Machine &m) {
	auto who = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!who) {
		return std::unexpected(who.error());
	}
	auto code = m.u16();
	if (!code) {
		return std::unexpected(code.error());
	}
	if (!m.input().movementOf) {
		return fail("109 asks for the people, and no field is given here");
	}
	if (*who == kPlayerObject) {
		return fail("109 on the player (255) is not known");
	}
	if (!m.input().movementOf(*who)) {
		return fail(std::format("109: no one present has id {}, which is not known", *who));
	}
	m.state().movementSets.push_back({*who, *code});
	return Flow::Continue;
}

// 108 (script-commands/100-199.md, Command 108): a local id (a value) and a byte, 1 to keep the person when the player
// walks into another zone, 0 to let them go with it.
Result<Flow> onKeepPerson(Machine &m) {
	auto who = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!who) {
		return std::unexpected(who.error());
	}
	auto kept = m.u8();
	if (!kept) {
		return std::unexpected(kept.error());
	}
	m.state().keeps.push_back({*who, *kept != 0});
	return Flow::Continue;
}

// 98 and 99 (script-commands/000-099.md, Commands 98 and 99): a local id, as written.
Commands::Meaning pauseBy(bool paused) {
	return [paused](Machine &m) -> Result<Flow> {
		auto who = m.u16();
		if (!who) {
			return std::unexpected(who.error());
		}
		m.state().pauses.push_back({*who, paused});
		return Flow::Continue;
	};
}

}  // namespace

void addPeopleCommands(Commands &c) {
	c.set(Command::HoldPeople, onHoldPeople);
	c.set(Command::ReleasePeople, onReleasePeople);
	c.set(Command::FacePlayer, onFacePlayer);
	c.set(Command::GetMovement, onGetMovement);
	c.set(Command::Move, onMove);
	c.set(Command::WaitMoves, onWaitMoves);
	c.set(Command::ChangePlayer, onChangePlayer);
	c.set(Command::ApplyPlayer, onApplyPlayer);
	c.set(Command::RemovePerson, onRemovePerson);
	c.set(Command::AddListedPerson, changeListed(Command::AddListedPerson, false));
	c.set(Command::RemoveListedPerson, changeListed(Command::RemoveListedPerson, true));
	c.set(Command::MakeStandIn, makeStandIn(false));
	c.set(Command::DropStandIn, dropStandIn(Command::DropStandIn));
	c.set(Command::MakeFocus, makeStandIn(true));
	c.set(Command::DropFocus, dropStandIn(Command::DropFocus));
	c.set(Command::PauseMovement, pauseBy(true));
	c.set(Command::KeepPerson, onKeepPerson);
	c.set(Command::ResumeMovement, pauseBy(false));
	c.set(Command::SetMovement, onSetMovement);
	c.set(Command::PlayerFacing, onPlayerFacing);
	c.set(Command::ClearPersonBit, showPerson(Command::ClearPersonBit, true));
	c.set(Command::SetPersonBit, showPerson(Command::SetPersonBit, false));
	c.set(Command::SetEscapePoint, onSetEscapePoint);
	c.set(Command::SetReturnPoint, onSetReturnPoint);
	c.set(Command::BlinkPerson, onBlinkPerson);
	c.set(Command::PlayerPlace, onPlayerPlace);
	c.set(Command::ShowPeople, groundShow(Command::ShowPeople, GroundShow::ShowAll));
	c.set(Command::UnshowPeople, groundShow(Command::UnshowPeople, GroundShow::HideAll));
	c.set(Command::UnshowLifted, groundShow(Command::UnshowLifted, GroundShow::HideLifted));
	c.set(Command::LiftPerson, onLiftPerson);
	c.set(Command::ShakePerson, onShakePerson);
	c.set(Command::RaisePeople, onRaisePeople);
	c.set(Command::UnshowRaised, groundShow(Command::UnshowRaised, GroundShow::HideAll));
	c.set(Command::PlacePerson, onPlacePerson);
	c.set(Command::TurnAtOnce, onTurnAtOnce);
	c.set(Command::MoveTemplate, onMoveTemplate);
	c.set(Command::SetTemplateMovement, onSetTemplateMovement);
	c.set(Command::SetTemplateFacing, onSetTemplateFacing);
	c.set(Command::AddPerson, onAddPerson);
	c.set(Command::PlayerTile, onPlayerTile);
	c.set(Command::SettleTalker, onSettleTalker);
}

}  // namespace pt::script
