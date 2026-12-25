// Map blocks and the map's moving parts (the tram, the boat, walkways, lifts, props and the gym): what the engine
// does for each command (docs/design/script-runner.md).

#include <algorithm>
#include <array>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/movement.h"

namespace pt::script {

namespace {

// 369, 372 and 367 (script-commands/300-399.md, Commands 369, 367 and 372): the map block is zeroed and given a kind.
// 369's is kind 2, kept as `hearthomeBlock` for the dark rooms' sight, its lift down; 372's kind 4, kept as
// `veilstoneBlock` for the bags' push. 367's is the Pastoria Gym's, with the water at kStartingWaterLevel. Save
// section 10's map block, emptied: no kind holds it.
void emptyMapBlock(ScriptState &s) {
	s.liftUp = false;
	s.hearthomeBlock = false;
	s.veilstoneBlock = false;
	s.waterLevel.reset();
	s.waterMove.reset();
	s.rideLift.reset();
	s.tramStop.reset();
	s.tramRide.reset();
	s.walkways.reset();
	s.mapBlockBits.reset();
}

Result<Flow> onZeroMapBlock(Machine &m) {
	emptyMapBlock(m.state());
	return Flow::Continue;
}

Result<Flow> onSetHearthomeBlock(Machine &m) {
	emptyMapBlock(m.state());
	m.state().hearthomeBlock = true;
	return Flow::Continue;
}

Result<Flow> onSetVeilstoneBlock(Machine &m) {
	emptyMapBlock(m.state());
	m.state().veilstoneBlock = true;
	return Flow::Continue;
}

Result<Flow> onResetWater(Machine &m) {
	emptyMapBlock(m.state());
	m.state().waterLevel = kStartingWaterLevel;
	return Flow::Continue;
}

// 371 (script-commands/300-399.md, Command 371): no operands. The map block is emptied and given kind 3, its data word
// 0 the ROM's table as bits (Input::mapBlockBits).
Result<Flow> onSetMapBlockBits(Machine &m) {
	if (!m.input().mapBlockBits) {
		return fail("371 asks for the ROM's table of bits, and none is given here");
	}
	emptyMapBlock(m.state());
	m.state().mapBlockBits = *m.input().mapBlockBits;
	return Flow::Continue;
}

// 525 (script-commands/500-599.md, Command 525): a mode byte and a variable. Modes 0 and 4 start effect 0 or 4 and give
// 0; 1 and 6 give 1 and end it once its frames are past, else 0. The script goes on at the next step. The ROM uses no
// other mode, and they are refused (2, 3, 5, 7-9 start or free effects not run here; above 9 the game halts).
Result<Flow> onScreenEffect(Machine &m) {
	enum Mode : std::uint8_t { StartZero = 0, PollZero = 1, StartFour = 4, PollFour = 6 };
	auto mode = m.u8();
	auto out = mode ? m.u16() : std::unexpected(mode.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	auto &effect = m.state().screenEffect;
	std::uint16_t result = 0;
	switch (*mode) {
	case StartZero:
	case StartFour:
		effect = ScreenEffect{*mode, 0};
		break;
	case PollZero:
	case PollFour: {
		const std::uint8_t kind = *mode == PollZero ? StartZero : StartFour;
		const std::uint16_t frames = kind == StartZero ? kEffectZeroFrames : kEffectFourFrames;
		if (effect && effect->kind == kind && effect->elapsed >= frames) {
			effect.reset();
			result = 1;
		}
		break;
	}
	default:
		return fail(std::format("525: mode {} is not used by the ROM and not run here", *mode));
	}
	if (auto set = setVariable(m.state(), *out, result); !set) {
		return std::unexpected(set.error());
	}
	m.context().until = Until::Frames;
	m.context().wait = 0;
	return Flow::Yield;
}

// 526 (script-commands/500-599.md, Commands 526 and 528): no operands. A map block of another kind becomes the tram's,
// at stop kStartingTramStop; the tram's own block is kept.
Result<Flow> onSetUpTram(Machine &m) {
	if (!m.state().tramStop) {
		emptyMapBlock(m.state());
		m.state().tramStop = kStartingTramStop;
	}
	return Flow::Continue;
}

// 528: a stop, as written, then a variable, which gets kAtStop if the tram is at the stop, else kNotAtStop.
Result<Flow> onTramAt(Machine &m) {
	constexpr std::uint16_t kAtStop = 5, kNotAtStop = 6;
	auto stop = m.u16();
	auto out = m.u16();
	if (!stop || !out) {
		return std::unexpected(!stop ? stop.error() : out.error());
	}
	if (!m.state().tramStop) {
		return fail("528: the map block holds no tram");
	}
	auto set = setVariable(m.state(), *out, *stop == *m.state().tramStop ? kAtStop : kNotAtStop);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 527 (script-commands/500-599.md, Command 527): a variable holding the stop asked for, then a mode as written: 3 the
// tram alone, 4 with the player aboard. The stop changes at once by kNextStop, which leaves the stop the tram is at
// even when asked for it; the script waits until the field has made the ride.
Result<Flow> onRideTram(Machine &m) {
	constexpr std::uint16_t kAlone = 3, kAboard = 4;
	// The next stop by the stop the tram is at and the one asked for (0, 1, or any other).
	constexpr std::array<std::array<std::uint8_t, kTramStops>, kTramStops> kNextStop{{{2, 1, 2}, {0, 2, 2}, {0, 1, 1}}};
	auto asked = m.u16().and_then([&](std::uint16_t o) { return variable(m.state(), o); });
	auto mode = asked ? m.u16() : std::unexpected(asked.error());
	if (!mode) {
		return std::unexpected(mode.error());
	}
	if (*mode != kAlone && *mode != kAboard) {
		return fail(std::format("527 with mode {}: only 3 and 4 are known", *mode));
	}
	if (!m.state().tramStop) {
		return fail("527: the map block holds no tram");
	}
	const std::uint8_t from = *m.state().tramStop;
	const std::uint8_t to = kNextStop[from][std::min<std::uint16_t>(*asked, kTramStops - 1)];
	m.state().tramStop = to;
	m.state().tramRide = TramRide{from, to, *mode == kAboard};
	m.context().until = Until::TramRide;
	return Flow::Yield;
}

// 573 (script-commands/500-599.md, Command 573): a kind and a facing, each a byte, then a zone, x and z as written. The
// script waits until the field has made the trip and left the player there. A kind that moves a prop (2 or 3) with that
// prop not near the player makes the game call its error routine: nothing moves, and the script goes on in the next
// frame.
Result<Flow> onSail(Machine &m) {
	constexpr std::uint8_t kFirstPropKind = 2;
	auto kind = m.u8();
	auto facing = kind ? m.u8() : std::unexpected(kind.error());
	auto zone = facing ? m.u16() : std::unexpected(facing.error());
	auto x = zone ? m.u16() : std::unexpected(zone.error());
	auto z = x ? m.u16() : std::unexpected(x.error());
	if (!z) {
		return std::unexpected(z.error());
	}
	if (*kind >= kSailKinds || *facing >= kFacings) {
		return fail(std::format("573 with kind {} and facing {}: only kinds 0-3 and facings 0-3 are known", *kind, *facing));
	}
	if (*kind >= kFirstPropKind) {
		if (!m.input().sailProps) {
			return fail("573 needs to know whether its prop is near the player");
		}
		if ((*m.input().sailProps >> *kind & 1) == 0) {
			m.context().until = Until::Frames;
			m.context().wait = 0;
			return Flow::Yield;
		}
	}
	m.state().sail = Sail{*kind, *facing, *zone, *x, *z};
	m.context().until = Until::Sail;
	return Flow::Yield;
}

// 373 (script-commands/300-399.md, Commands 373 and 374): a room, 0 to 2. The map block becomes the room's walkways, at
// the room's starting rotation, or at 0 with the player on the room's row kHomeZ.
Result<Flow> onSetUpWalkways(Machine &m) {
	constexpr std::array<std::uint8_t, kWalkwayRooms> kStartingRotation{2, 1, 0};
	constexpr std::array<std::uint16_t, kWalkwayRooms> kHomeZ{14, 21, 25};
	auto room = m.u8();
	if (!room) {
		return std::unexpected(room.error());
	}
	if (*room >= kWalkwayRooms) {
		return fail(std::format("373 names room {}; the game stops", *room));
	}
	if (!m.input().playerAt) {
		return fail("373 asks for the player's tile, and no field is given here");
	}
	emptyMapBlock(m.state());
	const bool home = (*m.input().playerAt)[1] == kHomeZ[*room];
	m.state().walkways = Walkways{*room, home ? std::uint8_t{0} : kStartingRotation[*room]};
	return Flow::Continue;
}

// 374: a turn, 0 to 2: a quarter turn on (0), a quarter turn back (1) or a half turn (2). The rotation changes at
// once, sound kWalkwayTurnSound is asked for, the turn starts for the drawing, and the script goes on when it ends.
Result<Flow> onTurnWalkways(Machine &m) {
	constexpr std::array<std::uint8_t, kWalkwayTurns> kSteps{1, kRotations - 1, 2};
	auto turn = m.u8();
	if (!turn) {
		return std::unexpected(turn.error());
	}
	if (*turn >= kSteps.size()) {
		return fail(std::format("374 turns by {}; the game stops", *turn));
	}
	auto &walkways = m.state().walkways;
	if (!walkways) {
		return fail("374: the map block holds no walkways");
	}
	walkways->rotation = static_cast<std::uint8_t>((walkways->rotation + kSteps[*turn]) % kRotations);
	walkways->turn = WalkwayTurn{*turn, 0};
	if (auto sound = askSound(m, kWalkwayTurnSound); !sound) {
		return std::unexpected(sound.error());
	}
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(walkwayTurnFrames(*turn) - 1);
	return Flow::Yield;
}

// 368 (script-commands/300-399.md, Command 368): the switch on the player's tile sets the Pastoria Gym's water level at
// once and holds the script while the switches turn and the water moves there (WaterMove), with its sound
// (Until::Water). No switch holds it kNoSwitchFrames. Nothing draws the switches' turn yet (O115).
Result<Flow> onPressWaterSwitch(Machine &m) {
	constexpr std::uint16_t kNoSwitchFrames = 2;
	const auto &here = m.input().waterSwitch;
	if (!here) {
		return fail("368: no field to find a switch in");
	}
	auto &level = m.state().waterLevel;
	if (!level) {
		return fail("368: the map block holds no water level");
	}
	const auto found = std::ranges::find(kWaterSwitches, std::uint32_t{*here});
	std::uint16_t frames = kNoSwitchFrames;
	if (found != kWaterSwitches.end()) {
		const auto target = static_cast<std::uint8_t>(found - kWaterSwitches.begin());
		frames = waterMoveFrames(*level, target);
		const bool moves = waterSteps(*level, target) != 0;
		m.state().waterMove = WaterMove{*level, 0};
		level = target;
		if (moves) {
			m.context().until = Until::Water;
			m.context().wait = kWaterSoundMargin - 1;
			m.context().answer = static_cast<std::uint16_t>(frames - 2 * kWaterSoundMargin);
			return Flow::Yield;
		}
	}
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(frames - 1);
	return Flow::Yield;
}
// 522 (script-commands/500-599.md, Command 522): the Vs. Seeker's check, a variable for the answer. Under a full charge
// (variable 0x4033) it gives kNotCharged; full, with no trainer near (Input::seekerTrainers 0) it gives kNobodyNear and
// the charge stays. Either way the script waits kFrames. Trainers near would react, which is not made (O175), so 522
// fails then, and with no count given.
Result<Flow> onVsSeeker(Machine &m) {
	constexpr std::uint16_t kCharge = 0x4033, kFull = 100, kNotCharged = 1, kNobodyNear = 2, kFrames = 7;
	auto target = m.u16();
	if (!target) {
		return std::unexpected(target.error());
	}
	auto charge = variable(m.state(), kCharge);
	if (!charge) {
		return std::unexpected(charge.error());
	}
	std::uint16_t answer = kNotCharged;
	if (*charge >= kFull) {
		const auto &near = m.input().seekerTrainers;
		if (!near) {
			return fail("522 asks for the trainers near the player, and no field is given here");
		}
		if (*near != 0) {
			return fail("522: trainers near would react, which is not made (O175)");
		}
		answer = kNobodyNear;
	}
	if (auto set = setVariable(m.state(), *target, answer); !set) {
		return std::unexpected(set.error());
	}
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(kFrames - 1);
	return Flow::Yield;
}

// 603: no operands. The zone's lift, at floor 0 if the player arrived at its row's z, else at floor 1.
Result<Flow> onSetUpLift(Machine &m) {
	const auto &zone = m.input().zone;
	const auto &at = m.input().playerAt;
	if (!zone || !at) {
		return fail("603 asks for the zone and the player's tile, and no field is given here");
	}
	const auto row = std::ranges::find(kLifts, *zone, &LiftRow::zone);
	if (row == kLifts.end()) {
		return fail(std::format("603: zone {} has no lift", *zone));
	}
	emptyMapBlock(m.state());
	const auto floor = static_cast<std::uint8_t>((*at)[1] == row->belowZ ? 0 : 1);
	m.state().rideLift = ScriptState::Lift{static_cast<std::uint8_t>(row - kLifts.begin()), floor,
										   !(row->league && floor == 1)};
	return Flow::Continue;
}

// 605 (script-commands/600-699.md, Command 605): a variable, which gets 1 when the lift 603 set up can ride, else 0.
// The game calls its error routine and reads 0 when the map block holds no lift; the engine fails there.
Result<Flow> onLiftMovable(Machine &m) {
	auto target = m.u16();
	if (!target) {
		return std::unexpected(target.error());
	}
	const auto &lift = m.state().rideLift;
	if (!lift) {
		return fail("605 reads a lift, and the map block holds none");
	}
	auto set = setVariable(m.state(), *target, lift->movable ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 604: no operands. The lift rides to its other floor, which it takes at once, and the script waits kRideFrames and
// kStepFrames a step, a step 1 unit (2 the League's); the League's lift at floor 1 stays and the script waits
// kStayFrames.
Result<Flow> onRideLift(Machine &m) {
	constexpr std::uint16_t kStayFrames = 2, kRideFrames = 6, kStepFrames = 2, kLeagueStep = 2;
	auto &lift = m.state().rideLift;
	if (!lift) {
		return fail("604 rides a lift, and the map block holds none");
	}
	const LiftRow &row = kLifts[lift->row];
	std::uint16_t frames = kStayFrames;
	if (!row.league || lift->floor == 0) {
		const std::uint16_t units = row.height[1] - row.height[0], steps = row.league ? units / kLeagueStep : units;
		frames = static_cast<std::uint16_t>(kRideFrames + steps * kStepFrames);
		lift->floor = static_cast<std::uint8_t>(1 - lift->floor);
	}
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(frames - 1);
	return Flow::Yield;
}

// 332 (script-commands/300-399.md, Command 332): the respawn id (a value; a variable works in its place), written as it
// is.
Result<Flow> onSetRespawn(Machine &m) {
	auto read = values<1>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	m.state().respawnGiven = (*read)[0];
	return Flow::Continue;
}

// 717 (script-commands/700-799.md, Command 717): no operands. The drawn weather becomes effect 26; the script yields a
// frame.
Result<Flow> onDrawWeather(Machine &m) {
	constexpr std::uint8_t kEffect = 26;
	m.state().drawnWeather = kEffect;
	return Flow::Yield;
}

// 671 (script-commands/600-699.md, Command 671): a shake K (0 or 1) of the camera with sound 1749. The script waits the
// shake's frames from kShakeFrames; nothing shakes the camera yet (O116).
Result<Flow> onShake(Machine &m) {
	constexpr std::array<std::uint16_t, 2> kShakeFrames{131, 297};
	constexpr std::uint16_t kShakeSound = 1749;
	auto read = values<1>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::uint16_t shake = (*read)[0];
	if (shake >= kShakeFrames.size()) {
		return fail(std::format("671: shake {} of {}", shake, kShakeFrames.size()));
	}
	if (auto asked = askSound(m, kShakeSound); !asked) {
		return std::unexpected(asked.error());
	}
	m.context().until = Until::Frames;
	m.context().wait = kShakeFrames[shake] - 1;
	return Flow::Yield;
}

// 572 (script-commands/500-599.md, Command 572): an animation A (0 or 1) and a set B (values; their low bytes) for the
// zone's prop of model 0x1F2, kept in `propAnimation` for whoever draws it. The script waits `propAnimationFrames(B)`;
// a set of 0, whose end sound would start before the first, is refused.
Result<Flow> onPropAnimation(Machine &m) {
	constexpr std::uint16_t kLowByte = 0xFF, kAnimations = 2;
	auto read = values<2>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const auto animation = static_cast<std::uint8_t>((*read)[0] & kLowByte);
	if (animation >= kAnimations) {
		return fail(std::format("572: animation {} of a prop that has {}", animation, kAnimations));
	}
	const auto set = static_cast<std::uint8_t>((*read)[1] & kLowByte);
	if (set == 0) {
		return fail("572: a prop animation of set 0");
	}
	m.state().propAnimation = PropAnimation{animation, set, 0};
	m.context().until = Until::Frames;
	m.context().wait = propAnimationFrames(set) - 1;
	return Flow::Yield;
}

// 602 (script-commands/600-699.md, Command 602): a value, whose low byte V the game's prop animation takes (the
// League's level script gives the party's size): V balls, V 0 counted as 1 and more than kLeagueBalls as
// kLeagueBalls (ScriptState::leagueProp). The script waits as the game does in the room of its one use, until a frame
// before the balls go; elsewhere the game goes on at once, the engine as there (O180).
Result<Flow> onLeagueProp(Machine &m) {
	constexpr std::uint16_t kLowByte = 0xFF;
	auto read = values<1>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const auto balls = static_cast<std::uint8_t>(std::clamp<int>((*read)[0] & kLowByte, 1, kLeagueBalls));
	m.state().leagueProp = LeagueProp{balls, 0};
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(leaguePropFrames(balls) - 2);
	return Flow::Yield;
}

// 606 (script-commands/600-699.md, Commands 606 and 607): no operands. Starts the zone prop's looping animation, unless
// one has started already; the script goes on at once.
Result<Flow> onStartPropRounds(Machine &m) {
	if (!m.state().propRounds) {
		m.state().propRounds = PropRounds{0, false, m.input().zone};
	}
	return Flow::Continue;
}

// 607: no operands. Waits for the end of the animation's first round at least kPropRoundMargin frames off and parks it
// there, or kPropParkedFrames once it is parked.
Result<Flow> onParkPropRounds(Machine &m) {
	auto &rounds = m.state().propRounds;
	if (!rounds) {
		return fail("607 with no animation that 606 started");
	}
	std::uint32_t frames = kPropParkedFrames;
	if (!rounds->parked) {
		const std::uint32_t from = rounds->elapsed + kPropRoundMargin;
		std::uint32_t end = kPropFirstRound;
		if (from > end) {
			end += (from - end + kPropRound - 1) / kPropRound * kPropRound;
		}
		frames = end - rounds->elapsed;
		rounds->parked = true;
	}
	m.context().until = Until::Frames;
	m.context().wait = static_cast<std::uint16_t>(frames - 1);
	return Flow::Yield;
}

// 713 (script-commands/700-799.md, Commands 713 and 714): the game zeroes the gym's saved count, and the gym's set-up,
// which runs after it on every entry, copies kGymTurnVariable over it. The engine keeps only the variable, so nothing
// changes.
Result<Flow> onResetGym(Machine &) { return Flow::Continue; }

// 714: the next turn of the Eterna Gym, which the field shows; at the last turn, one pass and nothing else.
Result<Flow> onTurnGym(Machine &m) {
	auto count = variable(m.state(), kGymTurnVariable);
	if (!count) {
		return std::unexpected(count.error());
	}
	if (*count >= kGymTurns) {
		m.context().wait = 1;
		return Flow::Yield;
	}
	const auto next = static_cast<std::uint8_t>(*count + 1);
	if (auto set = setVariable(m.state(), kGymTurnVariable, next); !set) {
		return std::unexpected(set.error());
	}
	m.state().gymTurn = next;
	m.context().until = Until::GymTurn;
	return Flow::Yield;
}

// 370 (script-commands/300-399.md, Command 369): no operands. The Hearthome lift rides up when the player stands at
// height 0, else down, and the lift's byte (`liftUp`) is written as it starts. The game moves the player and the lift
// 1.0 a step to 160.0 or 0 and goes on when they arrive; the engine reads the grid height for the player's (0 below
// one half tile), makes no ride (O110) and goes on at the next frame.
Result<Flow> onRideLift370(Machine &m) {
	const std::optional<std::int32_t> height = m.input().playerGridHeight;
	if (!height) {
		return fail("370 asks for the player's height, and no field is given here");
	}
	m.state().liftUp = *height == 0;
	m.context().until = Until::Frames;
	return Flow::Yield;
}

}  // namespace

void moveWater(ScriptState &state) {
	if (!state.waterMove || !state.waterLevel) {
		return;
	}
	if (++state.waterMove->elapsed >= waterMoveFrames(state.waterMove->from, *state.waterLevel)) {
		state.waterMove.reset();
	}
}

void moveBalls(ScriptState &state) {
	if (state.leagueProp && ++state.leagueProp->elapsed >= leaguePropFrames(state.leagueProp->balls)) {
		state.leagueProp.reset();
	}
	if (!state.healMachine) {
		return;
	}
	HealMachine &heal = *state.healMachine;
	const std::uint8_t before = healBallsShown(heal);
	if (++heal.elapsed >= healMachineFrames(heal.balls)) {
		state.healMachine.reset();
	} else if (healBallsShown(heal) > before) {
		state.sounds.push_back(kHealBallSound);
	}
}

void addMapCommands(Commands &c) {
	c.set(Command::SetRespawn, onSetRespawn);
	c.set(Command::DrawWeather, onDrawWeather);
	c.set(Command::PropAnimation, onPropAnimation);
	c.set(Command::LeagueProp, onLeagueProp);
	c.set(Command::StartPropRounds, onStartPropRounds);
	c.set(Command::ParkPropRounds, onParkPropRounds);
	c.set(Command::Shake, onShake);
	c.set(Command::ResetWater, onResetWater);
	c.set(Command::PressWaterSwitch, onPressWaterSwitch);
	c.set(Command::VsSeeker, onVsSeeker);
	c.set(Command::SetUpLift, onSetUpLift);
	c.set(Command::RideLift, onRideLift);
	c.set(Command::LiftMovable, onLiftMovable);
	c.set(Command::SetBagsBlock, onSetVeilstoneBlock);
	c.set(Command::SetMapBlockBits, onSetMapBlockBits);
	c.set(Command::ScreenEffect, onScreenEffect);
	c.set(Command::SetUpTram, onSetUpTram);
	c.set(Command::TramAt, onTramAt);
	c.set(Command::RideTram, onRideTram);
	c.set(Command::Sail, onSail);
	c.set(Command::SetUpWalkways, onSetUpWalkways);
	c.set(Command::TurnWalkways, onTurnWalkways);
	c.set(Command::ResetGym, onResetGym);
	c.set(Command::ResetLift, onSetHearthomeBlock);
	c.set(Command::RideHearthomeLift, onRideLift370);
	c.set(Command::SetMapKindTen, onZeroMapBlock);  // kind 10 holds no state the engine keeps
	c.set(Command::TurnGym, onTurnGym);
}

}  // namespace pt::script
