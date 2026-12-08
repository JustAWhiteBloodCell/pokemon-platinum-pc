// The meanings the engine knows, in C++ (docs/design/script-runner.md). What each command does, with its evidence, is
// in docs/re/game-scripts.md.

#include <algorithm>
#include <array>
#include <format>
#include <string_view>
#include <utility>

#include "script/movement.h"
#include "script/runner.h"

namespace pt::script {

namespace {

namespace id {
// Script command ids (game-scripts.md).
inline constexpr std::uint16_t countDown = 3;
inline constexpr std::uint16_t compareNumber = 17;
inline constexpr std::uint16_t compareVariables = 18;
inline constexpr std::uint16_t callScript = 20;
inline constexpr std::uint16_t endCalled = 21;
inline constexpr std::uint16_t setFlag = 30;
inline constexpr std::uint16_t clearFlag = 31;
inline constexpr std::uint16_t testFlag = 32;
inline constexpr std::uint16_t setFlagNamed = 34;
inline constexpr std::uint16_t setFlagAt = 35;
inline constexpr std::uint16_t clearFlagAt = 36;
inline constexpr std::uint16_t testFlagAt = 37;
inline constexpr std::uint16_t add = 38;
inline constexpr std::uint16_t subtract = 39;
inline constexpr std::uint16_t setNumber = 40;
inline constexpr std::uint16_t copy = 41;
inline constexpr std::uint16_t setValue = 42;
inline constexpr std::uint16_t showMessage = 44;
inline constexpr std::uint16_t showMessageBy = 45;
inline constexpr std::uint16_t waitKey = 48;
inline constexpr std::uint16_t waitPress = 49;
inline constexpr std::uint16_t openWindow = 51;
inline constexpr std::uint16_t closeMessage = 52;
inline constexpr std::uint16_t dropWindow = 53;
inline constexpr std::uint16_t showBoard = 54;
inline constexpr std::uint16_t buildBoard = 55;
inline constexpr std::uint16_t boardRequest = 56;
inline constexpr std::uint16_t waitBoard = 57;
inline constexpr std::uint16_t boardPage = 58;
inline constexpr std::uint16_t leaveSign = 59;
inline constexpr std::uint16_t yesNo = 62;
inline constexpr std::uint16_t setUpMenu = 64;
inline constexpr std::uint16_t setUpOwnMenu = 65;
inline constexpr std::uint16_t addOption = 66;
inline constexpr std::uint16_t showMenu = 67;
inline constexpr std::uint16_t setUpList = 68;
inline constexpr std::uint16_t addListOption = 70;
inline constexpr std::uint16_t showList = 71;
inline constexpr std::uint16_t playSound = 73;
inline constexpr std::uint16_t waitSound = 75;
inline constexpr std::uint16_t playCry = 76;
inline constexpr std::uint16_t waitCry = 77;
inline constexpr std::uint16_t playJingle = 78;
inline constexpr std::uint16_t waitJingle = 79;
inline constexpr std::uint16_t playMusic = 80;
inline constexpr std::uint16_t stopMusic = 81;
inline constexpr std::uint16_t restartMusic = 82;
inline constexpr std::uint16_t fadeMusic = 84;
inline constexpr std::uint16_t unfadeMusic = 85;
inline constexpr std::uint16_t playOnPlayer7 = 87;
inline constexpr std::uint16_t move = 94;
inline constexpr std::uint16_t waitMoves = 95;
inline constexpr std::uint16_t holdPeople = 96;
inline constexpr std::uint16_t releasePeople = 97;
inline constexpr std::uint16_t pauseMovement = 98;
inline constexpr std::uint16_t resumeMovement = 99;
inline constexpr std::uint16_t addPerson = 100;
inline constexpr std::uint16_t removePerson = 101;
inline constexpr std::uint16_t facePlayer = 104;
inline constexpr std::uint16_t playerTile = 105;
inline constexpr std::uint16_t setMovement = 109;
inline constexpr std::uint16_t giveItem = 123;
inline constexpr std::uint16_t takeItem = 124;
inline constexpr std::uint16_t bagRoom = 125;
inline constexpr std::uint16_t bagHas = 126;
inline constexpr std::uint16_t isMachine = 127;
inline constexpr std::uint16_t itemPocket = 128;
inline constexpr std::uint16_t givePokemon = 150;
inline constexpr std::uint16_t memberWithMove = 154;
inline constexpr std::uint16_t restartField = 161;
inline constexpr std::uint16_t openStarters = 180;
inline constexpr std::uint16_t takeStarter = 181;
inline constexpr std::uint16_t startFade = 188;
inline constexpr std::uint16_t waitFade = 189;
inline constexpr std::uint16_t warpPlayer = 190;
inline constexpr std::uint16_t rockClimb = 191;
inline constexpr std::uint16_t surf = 192;
inline constexpr std::uint16_t waterfall = 193;
inline constexpr std::uint16_t flash = 195;
inline constexpr std::uint16_t defog = 196;
inline constexpr std::uint16_t cutIn = 197;
inline constexpr std::uint16_t changePlayer = 203;
inline constexpr std::uint16_t applyPlayer = 204;
inline constexpr std::uint16_t bufferPlayerName = 205;
inline constexpr std::uint16_t bufferRivalName = 206;
inline constexpr std::uint16_t bufferOtherName = 207;
inline constexpr std::uint16_t bufferItem = 209;
inline constexpr std::uint16_t bufferPocket = 210;
inline constexpr std::uint16_t bufferMachineMove = 211;
inline constexpr std::uint16_t bufferNumber = 213;
inline constexpr std::uint16_t bufferMemberName = 214;
inline constexpr std::uint16_t bufferRivalStarter = 220;
inline constexpr std::uint16_t readStarter = 222;
inline constexpr std::uint16_t getStartedIndex = 228;
inline constexpr std::uint16_t trainerBattle = 229;
inline constexpr std::uint16_t trainerLine = 230;
inline constexpr std::uint16_t trainerKinds = 231;
inline constexpr std::uint16_t otherTrainerKinds = 232;
inline constexpr std::uint16_t getDoubleTrainer = 233;
inline constexpr std::uint16_t trainerMusic = 234;
inline constexpr std::uint16_t notLost = 236;
inline constexpr std::uint16_t notWonOrRan = 237;
inline constexpr std::uint16_t canFightDouble = 238;
inline constexpr std::uint16_t firstTrainerBattle = 239;
inline constexpr std::uint16_t anyVirus = 281;
inline constexpr std::uint16_t regionalSeenCount = 286;
inline constexpr std::uint16_t rivalBattle = 293;
inline constexpr std::uint16_t saveStatus = 300;
inline constexpr std::uint16_t writeSave = 301;
inline constexpr std::uint16_t recordUsed = 302;
inline constexpr std::uint16_t giveWatch = 305;
inline constexpr std::uint16_t hasWatch = 306;
inline constexpr std::uint16_t addWatchApp = 307;
inline constexpr std::uint16_t hasWatchApp = 308;
inline constexpr std::uint16_t openBadgeShop = 327;
inline constexpr std::uint16_t openShop = 328;
inline constexpr std::uint16_t getGender = 333;
inline constexpr std::uint16_t healParty = 334;
inline constexpr std::uint16_t blankScreens = 337;
inline constexpr std::uint16_t readDex = 343;
inline constexpr std::uint16_t giveDex = 344;
inline constexpr std::uint16_t readShoes = 345;
inline constexpr std::uint16_t giveShoes = 346;
inline constexpr std::uint16_t hasBadge = 347;
inline constexpr std::uint16_t readFlag961 = 352;
inline constexpr std::uint16_t setFlag961 = 353;
inline constexpr std::uint16_t clearFlag961 = 354;
inline constexpr std::uint16_t setUpDoor = 360;
inline constexpr std::uint16_t waitDoor = 361;
inline constexpr std::uint16_t freeDoor = 362;
inline constexpr std::uint16_t openDoor = 363;
inline constexpr std::uint16_t closeDoor = 364;
inline constexpr std::uint16_t partyCount = 375;
inline constexpr std::uint16_t moveTemplate = 390;
inline constexpr std::uint16_t placePerson = 391;
inline constexpr std::uint16_t setTemplateMovement = 392;
inline constexpr std::uint16_t setTemplateFacing = 393;
inline constexpr std::uint16_t moveWarp = 394;
inline constexpr std::uint16_t showClock = 397;
inline constexpr std::uint16_t hideClock = 398;
inline constexpr std::uint16_t giveReply = 399;
inline constexpr std::uint16_t pause = 400;
inline constexpr std::uint16_t partyMemberSpecies = 408;
inline constexpr std::uint16_t hatchedCount = 410;
inline constexpr std::uint16_t countFitBut = 411;
inline constexpr std::uint16_t timeOfDay = 438;
inline constexpr std::uint16_t randomBelow = 439;
inline constexpr std::uint16_t playerFacing = 445;
inline constexpr std::uint16_t addJournal = 461;
inline constexpr std::uint16_t strengthFlag = 463;
inline constexpr std::uint16_t flashFlag = 464;
inline constexpr std::uint16_t defogFlag = 465;
inline constexpr std::uint16_t nothing505 = 505;
inline constexpr std::uint16_t zoneNumber = 513;
inline constexpr std::uint16_t settleTalker = 523;
inline constexpr std::uint16_t section7Mark = 557;
inline constexpr std::uint16_t addRecord = 566;
inline constexpr std::uint16_t recordRoom = 568;
inline constexpr std::uint16_t healMachine = 571;
inline constexpr std::uint16_t wearSavingLook = 600;
inline constexpr std::uint16_t dropSavingLook = 601;
inline constexpr std::uint16_t setVolume = 643;
inline constexpr std::uint16_t pickWarps = 645;
inline constexpr std::uint16_t startBreak = 670;
inline constexpr std::uint16_t partnerBattle = 672;
inline constexpr std::uint16_t markSection12 = 674;
inline constexpr std::uint16_t isPlate = 679;
inline constexpr std::uint16_t getMovement = 685;
inline constexpr std::uint16_t countStars = 702;
inline constexpr std::uint16_t showSaveInfo = 705;
inline constexpr std::uint16_t hideSaveInfo = 706;
inline constexpr std::uint16_t resetSpecialSlot = 754;
inline constexpr std::uint16_t makeStandIn = 776;
inline constexpr std::uint16_t dropStandIn = 777;
inline constexpr std::uint16_t checkHeaps = 787;
inline constexpr std::uint16_t markSpot = 812;
inline constexpr std::uint16_t showPeople = 813;
inline constexpr std::uint16_t unshowPeople = 814;
inline constexpr std::uint16_t liftPerson = 824;
inline constexpr std::uint16_t unshowLifted = 825;
inline constexpr std::uint16_t menuFromRight = 826;
inline constexpr std::uint16_t menuFromBottom = 827;
inline constexpr std::uint16_t bufferItemWithArticle = 828;
}  // namespace id

// Event numbers: common scripts from 2000; trainers' from 3000, the second trainer of a pair's from 5000
// (game-scripts.md, Command 228).
constexpr std::uint16_t kFirstCommonScript = 2000, kFirstTrainerScript = 3000, kSecondTrainerScript = 5000;

// The event's number within its range: trainers count from 1 in each.
std::uint16_t eventIndex(std::uint16_t n) {
	return static_cast<std::uint16_t>(n - (n < kSecondTrainerScript ? kFirstTrainerScript - 1 : kSecondTrainerScript - 1));
}

// A movement list's entries: the action, then the count (game-scripts.md, Command 94).
constexpr std::size_t kMoveStepBytes = 4, kMoveCountAt = 2;
constexpr std::uint8_t kMostMoving = 0xFF;

// The saved flag 352, 353 and 354 work on, and those 463, 464 and 465 do (game-scripts.md, Commands 352, 353, 463,
// 464 and 465).
constexpr std::uint16_t kFlagOf352 = 0x961, kStrengthFlag = 0x962, kFlashFlag = 0x97A, kDefogFlag = 0x97B;

// Commands 35-37 name a flag by a value offset by this much.
inline constexpr std::uint16_t flagAtBase = 1360;

// Whether jump-if and call-if go, by condition (rows) and the last comparison (columns: less, equal, greater).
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

// Asks for sound effect `n` as the game's sound routine does (73, 812), starting it on its player when its length is
// known.
// One draw from the field generator (docs/re/rng.md, G1): the new state's high half. It goes on from an earlier draw of
// the step, and leaves the state in `fieldSeed` for whoever keeps the generator.
Result<std::uint16_t> fieldDraw(Machine &m, std::string_view command) {
	const auto from = m.state().fieldSeed ? m.state().fieldSeed : m.input().fieldSeed;
	if (!from) {
		return fail(std::format("{} needs the field's generator", command));
	}
	const std::uint32_t seed = *from * 0x41C64E6Du + 0x6073u;
	m.state().fieldSeed = seed;
	return static_cast<std::uint16_t>(seed >> 16);
}

Result<void> askSound(Machine &m, std::uint16_t n) {
	m.state().sounds.push_back(n);
	if (!m.input().soundOf) {
		return {};
	}
	auto length = m.input().soundOf(n);
	if (!length) {
		return fail(length.error().message);
	}
	if (*length) {
		return startSound(m.state(), **length);
	}
	return {};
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

	c.set(id::playSound, [](Machine &m) -> Result<Flow> {
		auto operand = m.u16();
		if (!operand) {
			return std::unexpected(operand.error());
		}
		auto n = value(m.state(), *operand);
		if (!n) {
			return std::unexpected(n.error());
		}
		if (auto asked = askSound(m, *n); !asked) {
			return std::unexpected(asked.error());
		}
		return Flow::Continue;
	});
	// 75 waits on the player its sound plays on, whatever that player plays (game-scripts.md, Commands 75, 78 and 79).
	c.set(id::waitSound, [](Machine &m) -> Result<Flow> {
		auto operand = m.u16();
		if (!operand) {
			return std::unexpected(operand.error());
		}
		auto n = value(m.state(), *operand);
		if (!n) {
			return std::unexpected(n.error());
		}
		if (!m.input().soundOf) {
			return fail("75 needs the sounds' lengths, and none are given");
		}
		auto length = m.input().soundOf(*n);
		if (!length) {
			return fail(length.error().message);
		}
		if (!*length || (*length)->player >= soundPlayers || m.state().playing[(*length)->player] == 0) {
			m.context().wait = quietSoundFrames - 1;
			return Flow::Yield;
		}
		m.context().until = Until::Sound;
		m.context().answer = (*length)->player;
		return Flow::Yield;
	});
	// 84 and 85 (game-scripts.md, Commands 84 and 85): numbers read as they are; a fade already running is kept.
	const auto fadeTo = [](Machine &m, std::uint16_t volume, std::uint16_t ticks) -> Result<Flow> {
		if (volume > fullVolume) {
			return fail(std::format("84 fades to volume {}, past {}", volume, fullVolume));
		}
		VolumeFade &f = m.state().musicVolume;
		if (f.left == 0) {
			f = VolumeFade{volumeNow(f), static_cast<std::uint8_t>(volume), ticks, ticks};
		}
		m.context().until = Until::Volume;
		return Flow::Yield;
	};
	c.set(id::fadeMusic, [fadeTo](Machine &m) -> Result<Flow> {
		auto volume = m.u16();
		auto ticks = volume.and_then([&](std::uint16_t) { return m.u16(); });
		if (!ticks) {
			return std::unexpected(ticks.error());
		}
		return fadeTo(m, *volume, *ticks);
	});
	c.set(id::unfadeMusic, [fadeTo](Machine &m) -> Result<Flow> {
		auto ticks = m.u16();
		if (!ticks) {
			return std::unexpected(ticks.error());
		}
		return fadeTo(m, fullVolume, *ticks);
	});
	// 82 (game-scripts.md, Command 82): full volume, with a running fade's countdown kept.
	c.set(id::restartMusic, [](Machine &m) -> Result<Flow> {
		ScriptState &s = m.state();
		s.musicStopped = false;
		s.musicVolume.from = s.musicVolume.to = fullVolume;
		++s.musicStarts;
		return Flow::Continue;
	});
	// 87 (game-scripts.md, Command 87): its number is read as it is, never as a variable.
	c.set(id::playOnPlayer7, [](Machine &m) -> Result<Flow> {
		constexpr std::uint8_t onlyPlayer = 7;
		auto n = m.u16();
		if (!n) {
			return std::unexpected(n.error());
		}
		if (!m.input().soundOf) {
			return fail("87 needs the sounds' lengths, and none are given");
		}
		auto length = m.input().soundOf(*n);
		if (!length) {
			return fail(length.error().message);
		}
		if (!*length || (*length)->player != onlyPlayer) {
			return Flow::Continue;
		}
		m.state().sounds.push_back(*n);
		if (auto started = startSound(m.state(), **length); !started) {
			return std::unexpected(started.error());
		}
		return Flow::Continue;
	});
	// 80 (game-scripts.md, Command 80): the sequence's number as written; only the music's player is known.
	c.set(id::playMusic, [](Machine &m) -> Result<Flow> {
		constexpr std::uint8_t musicPlayer = 1;
		auto n = m.u16();
		if (!n) {
			return std::unexpected(n.error());
		}
		if (!m.input().soundOf) {
			return fail("80 needs the sounds' players, and none are given");
		}
		auto length = m.input().soundOf(*n);
		if (!length) {
			return fail(length.error().message);
		}
		if (!*length) {
			return fail(std::format("80 names sound {}, which the archive does not have", *n));
		}
		if ((*length)->player != musicPlayer) {
			return fail(std::format("80 plays sound {} on player {}; only the music's player 1 is known", *n,
									(*length)->player));
		}
		m.state().music = *n;
		return Flow::Continue;
	});
	c.set(id::playJingle, [](Machine &m) -> Result<Flow> {
		auto n = m.u16();
		if (!n) {
			return std::unexpected(n.error());
		}
		if (!m.input().soundOf) {
			return fail("78 needs the sounds' lengths, and none are given");
		}
		auto length = m.input().soundOf(*n);
		if (!length) {
			return fail(length.error().message);
		}
		if (!*length) {
			return fail(std::format("78 names sound {}, which the archive does not have", *n));
		}
		m.state().sounds.push_back(*n);
		if (auto started = startSound(m.state(), SoundLength{jinglePlayer, (*length)->updates}); !started) {
			return std::unexpected(started.error());
		}
		m.state().jingleWait = jingleCountdown;
		m.state().musicPaused = true;
		return Flow::Continue;
	});
	c.set(id::waitJingle, [](Machine &m) -> Result<Flow> {
		if (m.state().playing[jinglePlayer] == 0) {
			const std::uint32_t countdown = std::exchange(m.state().jingleWait, 0);
			m.context().wait = static_cast<std::uint16_t>(quietSoundFrames - 1 + jingleCountFrames * countdown);
			m.context().until = Until::Resume;
			return Flow::Yield;
		}
		m.context().until = Until::Jingle;
		return Flow::Yield;
	});

	// The box says when the message is out (each page takes a press).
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
	// 45 (game-scripts.md, Command 45): 44 with the message's number in a value, of which the low byte counts.
	c.set(id::showMessageBy, [](Machine &m) -> Result<Flow> {
		auto index = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!index) {
			return std::unexpected(index.error());
		}
		m.state().message = Message{m.context().messages, static_cast<std::uint8_t>(*index)};
		m.state().windowOpen = true;
		m.context().until = Until::MessageOut;
		return Flow::Yield;
	});
	c.set(id::waitPress, [](Machine &m) -> Result<Flow> {
		m.context().until = Until::Press;
		return Flow::Yield;
	});
	// 48 waits as 49 does (game-scripts.md, Command 48).
	c.set(id::waitKey, [](Machine &m) -> Result<Flow> {
		m.context().until = Until::Press;
		return Flow::Yield;
	});
	// Holds everyone, then waits until no one is mid-step.
	c.set(id::holdPeople, [](Machine &m) -> Result<Flow> {
		m.state().held = true;
		m.context().until = Until::Still;
		return Flow::Yield;
	});
	c.set(id::releasePeople, [](Machine &m) -> Result<Flow> {
		m.state().held = false;
		return Flow::Continue;
	});
	// The field makes the turn: it knows who was talked to.
	c.set(id::facePlayer, [](Machine &m) -> Result<Flow> {
		m.state().turnToPlayer = true;
		return Flow::Continue;
	});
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
	// 207 (game-scripts.md, Command 207): a boy's other character is entry 1, a girl's entry 0.
	c.set(id::bufferOtherName, [](Machine &m) -> Result<Flow> {
		auto n = m.u8();
		if (!n) {
			return std::unexpected(n.error());
		}
		if (*n >= bufferCount) {
			return std::unexpected(Error{std::format("message buffer {} is past the {} kept", *n, bufferCount)});
		}
		m.state().buffers[*n] = Text::OtherName;
		m.state().bufferValues[*n] = m.state().gender == 0 ? 1 : 0;
		return Flow::Continue;
	});
	// 220 (game-scripts.md, Command 220): the rival's starter is the one after the player's, 387, 390, 393 and round.
	c.set(id::bufferRivalStarter, [](Machine &m) -> Result<Flow> {
		auto n = m.u8();
		if (!n) {
			return std::unexpected(n.error());
		}
		if (*n >= bufferCount) {
			return std::unexpected(Error{std::format("message buffer {} is past the {} kept", *n, bufferCount)});
		}
		auto picked = variable(m.state(), starterVariable);
		if (!picked) {
			return std::unexpected(picked.error());
		}
		m.state().buffers[*n] = Text::SpeciesName;
		m.state().bufferValues[*n] = *picked == starters[0] ? starters[1] : *picked == starters[1] ? starters[2] : starters[0];
		return Flow::Continue;
	});
	// 209-211, 213 and 828 (game-scripts.md, Commands 209 and 828, Command 210, Command 211, Command 213): a buffer (a
	// byte, never a variable) and an item, a pocket or a number (a value).
	for (const auto &[command, text] : {std::pair{id::bufferItem, Text::ItemName},
									   std::pair{id::bufferItemWithArticle, Text::ItemWithArticle},
									   std::pair{id::bufferMachineMove, Text::MachineMove},
									   std::pair{id::bufferPocket, Text::PocketName},
									   std::pair{id::bufferNumber, Text::Number}}) {
		c.set(command, [text](Machine &m) -> Result<Flow> {
			auto n = m.u8();
			if (!n) {
				return std::unexpected(n.error());
			}
			auto item = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
			if (!item) {
				return std::unexpected(item.error());
			}
			if (*n >= bufferCount) {
				return std::unexpected(Error{std::format("message buffer {} is past the {} kept", *n, bufferCount)});
			}
			m.state().buffers[*n] = text;
			m.state().bufferValues[*n] = *item;
			return Flow::Continue;
		});
	}
	c.set(id::getGender, [](Machine &m) -> Result<Flow> {
		auto id = m.u16();
		if (!id) {
			return std::unexpected(id.error());
		}
		auto set = setVariable(m.state(), *id, m.state().gender);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	c.set(id::getStartedIndex, [](Machine &m) -> Result<Flow> {
		auto id = m.u16();
		if (!id) {
			return std::unexpected(id.error());
		}
		const std::uint16_t n = m.state().number;
		auto set = setVariable(m.state(), *id, eventIndex(n));
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	// A zone's own number is refused: the state does not keep the zone's file, and the ROM names only common scripts.
	c.set(id::callScript, [](Machine &m) -> Result<Flow> {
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
	});
	// 0 when no one present has the id.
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
	// Past the trainer archive is an error: the game reads whatever its loader leaves.
	c.set(id::getDoubleTrainer, [](Machine &m) -> Result<Flow> {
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
	});
	// Whoever plays music takes the trainer and finds the music for their class.
	c.set(id::trainerMusic, [](Machine &m) -> Result<Flow> {
		auto trainer = m.u16().and_then([&](std::uint16_t operand) { return value(m.state(), operand); });
		if (!trainer) {
			return std::unexpected(trainer.error());
		}
		m.state().trainerMusic = *trainer;
		return Flow::Continue;
	});
	c.set(id::canFightDouble, [](Machine &m) -> Result<Flow> {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		if (!m.input().fighters) {
			return fail("238 asks how many of the party can fight, and no party is given here");
		}
		constexpr std::uint8_t doubleFighters = 2;
		auto set = setVariable(m.state(), *out, *m.input().fighters >= doubleFighters ? 1 : 0);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	// 229, 239, 672: whoever runs battles ends the wait (O42).
	enum class Battle : std::uint8_t { First, Trainers, Partnered };
	const auto battle = [](Battle kind) {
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
				r = {t[0], m.input().partner, t[1]};
			}
			m.state().battle = r;
			m.context().until = Until::Battle;
			return Flow::Yield;
		};
	};
	c.set(id::trainerBattle, battle(Battle::Trainers));
	// 293 (game-scripts.md, Command 293): one trainer (a value), alone; a loss lets the script go on, as for 229.
	c.set(id::rivalBattle, [](Machine &m) -> Result<Flow> {
		auto trainer = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!trainer) {
			return std::unexpected(trainer.error());
		}
		m.state().battle = BattleRequest{*trainer, 0, 0};
		m.context().until = Until::Battle;
		return Flow::Yield;
	});
	c.set(id::partnerBattle, battle(Battle::Partnered));
	c.set(id::firstTrainerBattle, battle(Battle::First));
	c.set(id::notLost, [](Machine &m) -> Result<Flow> {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		const auto r = m.state().battleResult;
		auto set = setVariable(m.state(), *out, r == battleEnd::lost || r == battleEnd::draw ? 0 : 1);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	c.set(id::notWonOrRan, [](Machine &m) -> Result<Flow> {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		const auto r = m.state().battleResult;
		auto set = setVariable(m.state(), *out, r == battleEnd::won || r == battleEnd::ran ? 0 : 1);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	// The field plays the list, on 0xF2 for the person with movement code 0x30 and on 0xF1 for 776's stand-in.
	c.set(id::move, [](Machine &m) -> Result<Flow> {
		auto who = m.u16().and_then([&](std::uint16_t operand) { return value(m.state(), operand); });
		if (!who) {
			return std::unexpected(who.error());
		}
		auto offset = m.s32();
		if (!offset) {
			return std::unexpected(offset.error());
		}
		if (*who == standInObject && !m.state().standIn) {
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
		if (m.state().moving == kMostMoving) {
			return fail("94: more movements running than the game counts");
		}
		m.state().moves.push_back(std::move(request));
		++m.state().moving;
		return Flow::Continue;
	});
	c.set(id::waitMoves, [](Machine &m) -> Result<Flow> {
		m.context().until = Until::Moved;
		return Flow::Yield;
	});
	// The caller of 20 goes on; this script does not end here.
	c.set(id::endCalled, [](Machine &m) -> Result<Flow> {
		m.state().calling = false;
		return Flow::Continue;
	});
	c.set(id::closeMessage, [](Machine &m) -> Result<Flow> {
		m.state().message.reset();
		m.state().windowOpen = false;
		return Flow::Continue;
	});
	// The box's last picture stays where it was drawn, so the message is kept for whoever draws it.
	c.set(id::dropWindow, [](Machine &m) -> Result<Flow> {
		m.state().windowOpen = false;
		return Flow::Continue;
	});
	c.set(id::countDown, [](Machine &m) -> Result<Flow> {
		auto ops = pair(m);
		if (!ops) {
			return std::unexpected(ops.error());
		}
		if (auto set = setVariable(m.state(), ops->second, ops->first); !set) {
			return fail(std::format("3: {}", set.error().message));
		}
		m.context().answer = ops->second;
		m.context().until = Until::Count;
		return Flow::Yield;
	});
	c.set(id::changePlayer, [](Machine &m) -> Result<Flow> {
		auto mask = m.u16();
		if (!mask) {
			return std::unexpected(mask.error());
		}
		m.state().playerChanges |= *mask;
		// The game goes on at its next script frame, two frames on.
		m.context().wait = 1;
		return Flow::Yield;
	});
	c.set(id::applyPlayer, [](Machine &m) -> Result<Flow> {
		if (m.state().playerChanges != 0) {
			m.state().playerChange = m.state().playerChanges;
			m.state().playerChanges = 0;
		}
		return Flow::Continue;
	});
	c.set(id::healParty, [](Machine &m) -> Result<Flow> {
		m.state().heal = true;
		return Flow::Continue;
	});
	// 347, 410, 513: an answer from what the runner is given into a variable.
	const auto given = [](std::uint16_t command, auto answer) {
		return [command, answer](Machine &m) -> Result<Flow> {
			auto got = answer(m);
			if (!got) {
				return std::unexpected(got.error());
			}
			auto target = m.u16();
			if (!target) {
				return std::unexpected(target.error());
			}
			if (auto set = setVariable(m.state(), *target, *got); !set) {
				return fail(std::format("{}: {}", command, set.error().message));
			}
			return Flow::Continue;
		};
	};
	c.set(id::hasBadge, given(id::hasBadge, [](Machine &m) -> Result<std::uint16_t> {
		auto operand = m.u16();
		auto badge = operand.and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!badge) {
			return std::unexpected(badge.error());
		}
		if (*badge >= kBadges) {
			return fail(std::format("347: there is no badge {}", *badge));
		}
		if (!m.input().badges) {
			return fail("347 asks for the badges, and no save is given here");
		}
		return static_cast<std::uint16_t>((*m.input().badges >> *badge) & 1);
	}));
	// 123-126 (game-scripts.md, Commands 123 and 124, Commands 125 and 126): an item and a count, each a value.
	const auto itemAndCount = [](Machine &m) -> Result<std::pair<std::uint16_t, std::uint16_t>> {
		auto item = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!item) {
			return std::unexpected(item.error());
		}
		auto n = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!n) {
			return std::unexpected(n.error());
		}
		return std::pair{*item, *n};
	};
	c.set(id::giveItem, given(id::giveItem, [itemAndCount](Machine &m) -> Result<std::uint16_t> {
		auto asked = itemAndCount(m);
		if (!asked) {
			return std::unexpected(asked.error());
		}
		if (!m.input().itemRoom) {
			return fail("123 asks for the bag, and no bag is given here");
		}
		auto fits = m.input().itemRoom(asked->first, asked->second, m.state().items);
		if (!fits) {
			return fail(std::format("123: {}", fits.error().message));
		}
		if (*fits) {
			m.state().items.push_back({asked->first, asked->second, false});
		}
		return static_cast<std::uint16_t>(*fits);
	}));
	c.set(id::takeItem, given(id::takeItem, [itemAndCount](Machine &m) -> Result<std::uint16_t> {
		auto asked = itemAndCount(m);
		if (!asked) {
			return std::unexpected(asked.error());
		}
		if (!m.input().itemCount) {
			return fail("124 asks for the bag, and no bag is given here");
		}
		auto held = m.input().itemCount(asked->first, m.state().items);
		if (!held) {
			return fail(std::format("124: {}", held.error().message));
		}
		const bool enough = *held && **held >= asked->second;
		if (enough) {
			m.state().items.push_back({asked->first, asked->second, true});
		}
		return static_cast<std::uint16_t>(enough);
	}));
	c.set(id::bagRoom, given(id::bagRoom, [itemAndCount](Machine &m) -> Result<std::uint16_t> {
		auto asked = itemAndCount(m);
		if (!asked) {
			return std::unexpected(asked.error());
		}
		if (!m.input().itemRoom) {
			return fail("125 asks for the bag, and no bag is given here");
		}
		auto fits = m.input().itemRoom(asked->first, asked->second, m.state().items);
		if (!fits) {
			return fail(std::format("125: {}", fits.error().message));
		}
		return static_cast<std::uint16_t>(*fits);
	}));
	c.set(id::bagHas, given(id::bagHas, [itemAndCount](Machine &m) -> Result<std::uint16_t> {
		auto asked = itemAndCount(m);
		if (!asked) {
			return std::unexpected(asked.error());
		}
		if (!m.input().itemCount) {
			return fail("126 asks for the bag, and no bag is given here");
		}
		auto held = m.input().itemCount(asked->first, m.state().items);
		if (!held) {
			return fail(std::format("126: {}", held.error().message));
		}
		return static_cast<std::uint16_t>(*held && **held >= asked->second);
	}));
	// 101 (game-scripts.md, Command 101): the person present with that id (a value) has their flag set and goes; an id
	// no one has changes nothing.
	c.set(id::removePerson, [](Machine &m) -> Result<Flow> {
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
	});
	// 180 and 181 (game-scripts.md, Commands 180 and 181): the starter screen, then its pick into starterVariable.
	c.set(id::openStarters, [](Machine &m) -> Result<Flow> {
		m.state().starterScreen = true;
		m.state().starterPick.reset();
		m.context().until = Until::Starter;
		return Flow::Yield;
	});
	c.set(id::takeStarter, [](Machine &m) -> Result<Flow> {
		if (!m.state().starterPick) {
			return fail("181 with no starter picked: the game reads a freed block there");
		}
		auto set = setVariable(m.state(), starterVariable, *m.state().starterPick);
		if (!set) {
			return std::unexpected(set.error());
		}
		m.state().starterPick.reset();
		return Flow::Continue;
	});
	// 150 (game-scripts.md, Command 150): species, level and item (values), then the variable for the result.
	c.set(id::givePokemon, [](Machine &m) -> Result<Flow> {
		std::array<std::uint16_t, 3> v{};
		for (std::uint16_t &x : v) {
			auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
			if (!got) {
				return std::unexpected(got.error());
			}
			x = *got;
		}
		auto target = m.u16();
		if (!target) {
			return std::unexpected(target.error());
		}
		if (auto known = variable(m.state(), *target); !known) {
			return fail(std::format("150: {}", known.error().message));
		}
		m.state().gift = Gift{v[0], static_cast<std::uint8_t>(v[1]), v[2]};
		m.state().giftAdded = false;
		m.context().answer = *target;
		m.context().until = Until::Gift;
		m.context().wait = giftFrames - 1;
		return Flow::Yield;
	});
	// 222 (game-scripts.md, Command 222): the variable gets starterVariable's value.
	c.set(id::readStarter, [](Machine &m) -> Result<Flow> {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		auto species = variable(m.state(), starterVariable);
		if (!species) {
			return std::unexpected(species.error());
		}
		auto set = setVariable(m.state(), *out, *species);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	// 161 (game-scripts.md, Command 161): the field map starts again after a screen.
	c.set(id::restartField, [](Machine &m) -> Result<Flow> {
		m.context().until = Until::Field;
		m.context().wait = fieldRestartFrames - 1;
		return Flow::Yield;
	});
	// 337 (game-scripts.md, Command 337).
	c.set(id::blankScreens, [](Machine &m) -> Result<Flow> {
		m.state().screensBlank = true;
		return Flow::Continue;
	});
	// 776 and 777 (game-scripts.md, Commands 776 and 777): x and z are values.
	c.set(id::makeStandIn, [](Machine &m) -> Result<Flow> {
		std::array<std::uint16_t, 2> at{};
		for (std::uint16_t &v : at) {
			auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
			if (!got) {
				return std::unexpected(got.error());
			}
			v = *got;
		}
		m.state().standIns.push_back(StandInChange{true, at[0], at[1]});
		m.state().standIn = true;
		return Flow::Continue;
	});
	c.set(id::dropStandIn, [](Machine &m) -> Result<Flow> {
		if (!m.state().standIn) {
			return fail("777 deletes 0xF1's stand-in, and none is made (776)");
		}
		m.state().standIns.push_back(StandInChange{});
		m.state().standIn = false;
		return Flow::Continue;
	});
	// 98 and 99 (game-scripts.md, Commands 98 and 99): a local id, as written.
	for (const auto &[command, paused] : {std::pair{id::pauseMovement, true}, std::pair{id::resumeMovement, false}}) {
		c.set(command, [paused](Machine &m) -> Result<Flow> {
			auto who = m.u16();
			if (!who) {
				return std::unexpected(who.error());
			}
			m.state().pauses.push_back({*who, paused});
			return Flow::Continue;
		});
	}
	// 109 (game-scripts.md, Command 109): the person present with that id (a value) takes the movement code as written.
	c.set(id::setMovement, [](Machine &m) -> Result<Flow> {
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
		if (*who == playerObject) {
			return fail("109 on the player (255) is not known");
		}
		if (!m.input().movementOf(*who)) {
			return fail(std::format("109: no one present has id {}, which is not known", *who));
		}
		m.state().movementSets.push_back({*who, *code});
		return Flow::Continue;
	});
	// 461 (game-scripts.md, Command 461): five values, the first two a kind and a parameter.
	c.set(id::addJournal, [](Machine &m) -> Result<Flow> {
		std::array<std::uint16_t, 5> v{};
		for (std::uint16_t &x : v) {
			auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
			if (!got) {
				return std::unexpected(got.error());
			}
			x = *got;
		}
		const std::uint16_t kind = v[0];
		const bool plain = kind == 16 || kind == 17 || (kind >= 36 && kind <= 40);
		const bool withParameter = kind == 18 || kind == 19 || (kind >= 21 && kind <= 26);
		if (!plain && !withParameter) {
			return Flow::Yield;
		}
		const std::uint32_t word = kind | (withParameter ? std::uint32_t{v[1]} << 16 : 0);
		constexpr std::uint32_t kindBits = 0x3F;
		auto &list = m.state().journal;
		const auto used = std::ranges::find_if(list, [](std::uint32_t w) { return (w & kindBits) == 0; });
		const std::size_t count = static_cast<std::size_t>(used - list.begin());
		if (count > 0 && list[count - 1] == word) {
			return Flow::Yield;
		}
		if (count < list.size()) {
			list[count] = word;
		} else {
			std::shift_left(list.begin(), list.end(), 1);
			list.back() = word;
		}
		return Flow::Yield;
	});
	// 566 (game-scripts.md, Command 566).
	c.set(id::addRecord, [](Machine &m) -> Result<Flow> {
		auto v = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!v) {
			return std::unexpected(v.error());
		}
		if (!m.input().date || !m.input().place) {
			return fail("566 needs the game clock's date and the zone's place");
		}
		constexpr std::uint8_t kind = 6, renewAt = 3;
		auto &list = m.state().group2;
		auto at = std::ranges::find(list, kind, &Record::kind);
		if (at != list.end() && at->count < renewAt) {
			return Flow::Continue;
		}
		if (at == list.end()) {
			at = std::ranges::find(list, std::uint8_t{0}, &Record::kind);
		}
		if (at == list.end()) {
			return fail("566 with no free entry: what the game reuses is not known (O59)");
		}
		*at = Record{kind, 0, *m.input().date, *v, *m.input().place};
		return Flow::Continue;
	});
	// 445 (game-scripts.md, Command 445).
	c.set(id::playerFacing, [](Machine &m) -> Result<Flow> {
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
	});
	// 813, 814 and 825 (game-scripts.md, Command 813): their status bit only shows people with no ground, whom the engine
	// does not hide or hold.
	const auto showBit = [](std::uint16_t command) {
		return [command](Machine &m) -> Result<Flow> {
			if (!m.input().ungrounded) {
				return fail(std::format("{} needs the field's people", command));
			}
			if (*m.input().ungrounded) {
				return fail(std::format("{} with a person who has no ground: the engine does not hide them (O61)", command));
			}
			return Flow::Continue;
		};
	};
	c.set(id::showPeople, showBit(id::showPeople));
	c.set(id::unshowPeople, showBit(id::unshowPeople));
	c.set(id::unshowLifted, showBit(id::unshowLifted));
	c.set(id::liftPerson, [](Machine &m) -> Result<Flow> {
		m.state().lift = true;
		return Flow::Continue;
	});
	// 391 (game-scripts.md, Command 391): id, x, y, z and facing, each a value.
	c.set(id::placePerson, [](Machine &m) -> Result<Flow> {
		std::array<std::uint16_t, 5> v{};
		for (std::uint16_t &x : v) {
			auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
			if (!got) {
				return std::unexpected(got.error());
			}
			x = *got;
		}
		if (v[4] >= kFacings) {
			return fail(std::format("391: facing {} is not one of the four", v[4]));
		}
		m.state().placements.push_back(Placement{v[0], v[1], v[2], v[3], static_cast<std::uint8_t>(v[4])});
		return Flow::Continue;
	});
	// 390 (game-scripts.md, Command 390): id, x and z, each a value. People already placed stay where they are.
	c.set(id::moveTemplate, [](Machine &m) -> Result<Flow> {
		std::array<std::uint16_t, 3> v{};
		for (std::uint16_t &x : v) {
			auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
			if (!got) {
				return std::unexpected(got.error());
			}
			x = *got;
		}
		m.state().templateMoves.push_back(TemplateMove{v[0], v[1], v[2]});
		return Flow::Continue;
	});
	// 645 (game-scripts.md, Command 645): a and b, each a value; draws from the field generator as the game does.
	c.set(id::pickWarps, [](Machine &m) -> Result<Flow> {
		constexpr std::array<std::array<std::uint16_t, 6>, 3> rows{{{271, 272, 273, 518, 519, 520},
																	{521, 522, 523, 524, 525, 526},
																	{527, 528, 529, 530, 531, 532}}};
		constexpr std::uint16_t aLimit = 3, bLimit = 30, aZone = 270, bZone = 268, drawZone = 269;
		constexpr std::uint16_t percent = 100, drawBelow = 25;
		constexpr std::uint16_t edgeX = 11, farX = 20, topZ = 1, bottomZ = 20;
		constexpr std::uint8_t noneKept = kWarpsChanged, edgeTopKept = 0, farKept = 1, edgeBottomKept = 2, otherKept = 3;
		std::array<std::uint16_t, 2> v{};
		for (std::uint16_t &x : v) {
			auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
			if (!got) {
				return std::unexpected(got.error());
			}
			x = *got;
		}
		const auto at = m.input().playerAt;
		if (!at) {
			return fail("645 needs the player's tile");
		}
		const auto [a, b] = v;
		std::uint16_t zone = 0;
		if (a >= aLimit) {
			zone = aZone;
		} else if (b >= bLimit) {
			zone = bZone;
		} else {
			auto first = fieldDraw(m, "645");
			if (!first) {
				return std::unexpected(first.error());
			}
			if (*first % percent < drawBelow) {
				zone = drawZone;
			} else {
				auto second = fieldDraw(m, "645");
				if (!second) {
					return std::unexpected(second.error());
				}
				zone = rows.at(a).at(*second % rows[0].size());
			}
		}
		const auto [x, z] = *at;
		const std::uint8_t edgeKept = z == topZ ? edgeTopKept : z == bottomZ ? edgeBottomKept : noneKept;
		const std::uint8_t kept = x == edgeX ? edgeKept : x == farX ? farKept : otherKept;
		for (std::uint8_t i = 0; i < kWarpsChanged; ++i) {
			if (i != kept) {
				m.state().warpChanges.push_back(WarpChange{i, zone});
			}
		}
		return Flow::Continue;
	});
	// 392 (game-scripts.md, Command 392): an id and a movement code, each a value.
	c.set(id::setTemplateMovement, [](Machine &m) -> Result<Flow> {
		std::array<std::uint16_t, 2> v{};
		for (std::uint16_t &x : v) {
			auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
			if (!got) {
				return std::unexpected(got.error());
			}
			x = *got;
		}
		m.state().templateMoves.push_back(TemplateMove{v[0], 0, 0, TemplateMove::What::Movement, v[1]});
		return Flow::Continue;
	});
	// 393 (game-scripts.md, Command 393): an id and a facing, each a value.
	c.set(id::setTemplateFacing, [](Machine &m) -> Result<Flow> {
		std::array<std::uint16_t, 2> v{};
		for (std::uint16_t &x : v) {
			auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
			if (!got) {
				return std::unexpected(got.error());
			}
			x = *got;
		}
		m.state().templateMoves.push_back(TemplateMove{v[0], 0, 0, TemplateMove::What::Facing, v[1]});
		return Flow::Continue;
	});
	// 439 (game-scripts.md, Command 439): a variable and n (a value); goes on at the next step.
	c.set(id::randomBelow, [](Machine &m) -> Result<Flow> {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		auto n = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!n) {
			return std::unexpected(n.error());
		}
		if (*n == 0) {
			return fail("439: a random number below 0");
		}
		auto drawn = fieldDraw(m, "439");
		if (!drawn) {
			return std::unexpected(drawn.error());
		}
		if (auto set = setVariable(m.state(), *out, static_cast<std::uint16_t>(*drawn % *n)); !set) {
			return std::unexpected(set.error());
		}
		m.context().until = Until::Frames;
		return Flow::Yield;
	});
	// 505 (game-scripts.md, Command 505): its value is read and nothing is done.
	c.set(id::nothing505, [](Machine &m) -> Result<Flow> {
		auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!got) {
			return std::unexpected(got.error());
		}
		return Flow::Continue;
	});
	// 100 (game-scripts.md, Command 100): an id, a value; placed after the template moves asked before it.
	c.set(id::addPerson, [](Machine &m) -> Result<Flow> {
		auto who = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!who) {
			return std::unexpected(who.error());
		}
		m.state().additions.push_back(Addition{*who, static_cast<std::uint16_t>(m.state().templateMoves.size())});
		return Flow::Continue;
	});
	// 411 (game-scripts.md, Command 411): a variable, then the slot left out (a value; 6 or more leaves none out).
	c.set(id::countFitBut, [](Machine &m) -> Result<Flow> {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		auto left = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!left) {
			return std::unexpected(left.error());
		}
		const auto fit = m.input().fitSlots;
		if (!fit) {
			return fail("411 needs the party");
		}
		std::uint16_t count = 0;
		for (std::uint16_t i = 0; i < partySlots; ++i) {
			if (i != *left && (*fit >> i & 1) != 0) {
				++count;
			}
		}
		if (auto set = setVariable(m.state(), *out, count); !set) {
			return std::unexpected(set.error());
		}
		return Flow::Continue;
	});
	// 81 (game-scripts.md, Command 81): its operand is read and not used.
	c.set(id::stopMusic, [](Machine &m) -> Result<Flow> {
		if (auto unused = m.u16(); !unused) {
			return std::unexpected(unused.error());
		}
		m.state().musicStopped = true;
		return Flow::Continue;
	});
	// 438 (game-scripts.md, Command 438): the period of the day the hour falls in.
	c.set(id::timeOfDay, [](Machine &m) -> Result<Flow> {
		constexpr std::array<std::uint8_t, 24> periods{4, 4, 4, 4, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3};
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		const auto hour = m.input().hour;
		if (!hour || *hour >= periods.size()) {
			return fail("438 needs the clock's hour");
		}
		if (auto set = setVariable(m.state(), *out, periods.at(*hour)); !set) {
			return std::unexpected(set.error());
		}
		return Flow::Continue;
	});
	// 702 (game-scripts.md, Command 702): the flag counts here, the rest from `Input::savedStars`.
	c.set(id::countStars, [](Machine &m) -> Result<Flow> {
		constexpr std::uint16_t ownFlag = 0x964, firstAnyFlag = 0x968, lastAnyFlag = 0x96C, savedMost = 3;
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		const auto saved = m.input().savedStars;
		if (!saved || *saved > savedMost) {
			return fail("702 needs the Pokédex and save sections 12 and 23 (O67)");
		}
		std::uint16_t count = *saved;
		auto own = flag(m.state(), ownFlag);
		if (!own) {
			return std::unexpected(own.error());
		}
		if (*own) {
			++count;
		}
		for (std::uint16_t n = firstAnyFlag; n <= lastAnyFlag; ++n) {
			auto set = flag(m.state(), n);
			if (!set) {
				return std::unexpected(set.error());
			}
			if (*set) {
				++count;
				break;
			}
		}
		if (auto set = setVariable(m.state(), *out, count); !set) {
			return std::unexpected(set.error());
		}
		return Flow::Continue;
	});
	// 328 (game-scripts.md, Command 328): waits until the shop is closed.
	c.set(id::openShop, [](Machine &m) -> Result<Flow> {
		auto list = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!list) {
			return std::unexpected(list.error());
		}
		if (*list >= shopLists) {
			return fail(std::format("328: shop list {} is past the game's {}", *list, shopLists));
		}
		m.state().shop = Shop{false, *list};
		m.context().until = Until::Shop;
		return Flow::Yield;
	});
	// 190 (game-scripts.md, Command 190): zone, an unused value, x, z and facing; waits until the field has warped.
	c.set(id::warpPlayer, [](Machine &m) -> Result<Flow> {
		std::array<std::uint16_t, 5> v{};
		for (std::uint16_t &x : v) {
			auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
			if (!got) {
				return std::unexpected(got.error());
			}
			x = *got;
		}
		if (v[4] >= kFacings) {
			return fail(std::format("190: facing {} is not one of the four", v[4]));
		}
		m.state().warpTo = WarpTo{v[0], v[2], v[3], static_cast<std::uint8_t>(v[4])};
		m.context().until = Until::Warp;
		return Flow::Yield;
	});
	// 327: its operand is read and not used.
	c.set(id::openBadgeShop, [](Machine &m) -> Result<Flow> {
		if (auto unused = m.u16(); !unused) {
			return std::unexpected(unused.error());
		}
		m.state().shop = Shop{true, 0};
		m.context().until = Until::Shop;
		return Flow::Yield;
	});
	// 812 (game-scripts.md, Command 812): a mask variable, then a table, x and y, each a value.
	c.set(id::markSpot, [](Machine &m) -> Result<Flow> {
		auto mask = m.u16();
		if (!mask) {
			return std::unexpected(mask.error());
		}
		std::array<std::uint16_t, 3> v{};
		for (std::uint16_t &x : v) {
			auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
			if (!got) {
				return std::unexpected(got.error());
			}
			x = *got;
		}
		using Spots = std::array<std::array<std::uint16_t, 2>, 7>;
		constexpr std::array<std::pair<std::uint16_t, Spots>, 3> tables{{
			{588, {{{4, 7}, {5, 5}, {5, 9}, {7, 7}, {9, 5}, {9, 9}, {10, 7}}}},
			{590, {{{3, 7}, {5, 7}, {7, 5}, {7, 7}, {7, 9}, {9, 7}, {11, 7}}}},
			{592, {{{5, 5}, {5, 7}, {5, 9}, {7, 7}, {9, 5}, {9, 7}, {9, 9}}}},
		}};
		constexpr std::uint16_t hitSound = 0x5CF, all = 0x7F, done = 0x104;
		const auto table = std::ranges::find(tables, v[0], &std::pair<std::uint16_t, Spots>::first);
		if (table == tables.end()) {
			return Flow::Continue;
		}
		const auto spot = std::ranges::find(table->second, std::array<std::uint16_t, 2>{v[1], v[2]});
		if (spot == table->second.end()) {
			return Flow::Continue;
		}
		if (auto asked = askSound(m, hitSound); !asked) {
			return std::unexpected(asked.error());
		}
		auto held = variable(m.state(), *mask);
		if (!held) {
			return std::unexpected(held.error());
		}
		auto now = static_cast<std::uint16_t>(*held | (1u << (spot - table->second.begin())));
		if (now == all) {
			now = done;
		}
		if (auto set = setVariable(m.state(), *mask, now); !set) {
			return std::unexpected(set.error());
		}
		return Flow::Continue;
	});
	// 568 (game-scripts.md, Command 568).
	c.set(id::recordRoom, [](Machine &m) -> Result<Flow> {
		auto kind = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		auto out = m.u16();
		if (!kind || !out) {
			return std::unexpected(!kind ? kind.error() : out.error());
		}
		constexpr std::uint8_t renewAt = 3;
		constexpr std::uint16_t lastKind = 19;
		if (*kind == 0 || *kind > lastKind) {
			return fail(std::format("568: kind {} is past the game's table", *kind));
		}
		const auto &list = m.state().group1;
		const auto same = [&](const Record &e) { return e.kind == *kind; };
		bool room = false;
		if (std::ranges::any_of(list, [&](const Record &e) { return same(e) && e.count == 0; })) {
			room = false;
		} else if (std::ranges::any_of(list, same)) {
			room = std::ranges::any_of(list, [&](const Record &e) { return same(e) && e.count >= renewAt; });
		} else {
			room = std::ranges::any_of(list, [](const Record &e) { return e.kind == 0 || e.count >= renewAt; });
		}
		std::uint16_t answer = room ? 1 : 0;
		if (room) {
			constexpr std::array<std::uint16_t, 2> unread{6, 9};
			if (std::ranges::contains(unread, *kind)) {
				return fail(std::format("568: kind {}'s own check is not known (O60)", *kind));
			}
			if (const auto at = std::ranges::find(group1Kinds, *kind); at != group1Kinds.end()) {
				answer = m.state().kindBytes[static_cast<std::size_t>(at - group1Kinds.begin())];
			}
		}
		if (auto set = setVariable(m.state(), *out, answer); !set) {
			return std::unexpected(set.error());
		}
		return Flow::Continue;
	});
	c.set(id::markSection12, [](Machine &m) -> Result<Flow> {
		constexpr std::uint16_t first = 135, second = 136;
		auto v = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!v) {
			return std::unexpected(v.error());
		}
		if (*v == first || *v == second) {
			m.state().section12Mark = true;
		}
		return Flow::Continue;
	});
	// 127, 128 and 679 (game-scripts.md, Commands 127 and 128, Command 679): an item, a value.
	c.set(id::isMachine, given(id::isMachine, [](Machine &m) -> Result<std::uint16_t> {
		constexpr std::uint16_t firstMachine = 328, lastMachine = 427;
		auto item = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!item) {
			return std::unexpected(item.error());
		}
		return static_cast<std::uint16_t>(*item >= firstMachine && *item <= lastMachine);
	}));
	c.set(id::isPlate, given(id::isPlate, [](Machine &m) -> Result<std::uint16_t> {
		constexpr std::uint16_t firstPlate = 298, lastPlate = 313;
		auto item = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!item) {
			return std::unexpected(item.error());
		}
		return static_cast<std::uint16_t>(*item >= firstPlate && *item <= lastPlate);
	}));
	c.set(id::itemPocket, given(id::itemPocket, [](Machine &m) -> Result<std::uint16_t> {
		auto item = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!item) {
			return std::unexpected(item.error());
		}
		if (!m.input().itemPocket) {
			return fail("128 asks for the item data, and none is given here");
		}
		auto pocket = m.input().itemPocket(*item);
		if (!pocket) {
			return fail(std::format("128: {}", pocket.error().message));
		}
		return std::uint16_t{*pocket};
	}));
	// 408 (game-scripts.md, Command 408): the index comes from a variable, never a number.
	c.set(id::partyMemberSpecies, given(id::partyMemberSpecies, [](Machine &m) -> Result<std::uint16_t> {
		auto index = m.u16().and_then([&](std::uint16_t o) { return variable(m.state(), o); });
		if (!index) {
			return fail(std::format("408: {}", index.error().message));
		}
		if (!m.input().partySpecies) {
			return fail("408 asks for the party, and no party is given here");
		}
		if (*index >= m.input().partySpecies->size()) {
			return fail(std::format("408 asks for party member {} of {}", *index, m.input().partySpecies->size()));
		}
		return (*m.input().partySpecies)[*index];
	}));
	// 154, 214 and 197 (game-scripts.md, Commands 154, 214 and 197).
	c.set(id::memberWithMove, [](Machine &m) -> Result<Flow> {
		auto target = m.u16();
		auto move = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!target || !move) {
			return std::unexpected(!target ? target.error() : move.error());
		}
		if (!m.input().partySpecies || !m.input().partyMoves ||
			m.input().partyMoves->size() != m.input().partySpecies->size()) {
			return fail("154 asks for the party's moves, and none are given here");
		}
		std::uint16_t slot = noMember;
		for (std::size_t i = 0; i < m.input().partyMoves->size() && slot == noMember; ++i) {
			if ((*m.input().partySpecies)[i] != 0 && std::ranges::contains((*m.input().partyMoves)[i], *move)) {
				slot = static_cast<std::uint16_t>(i);
			}
		}
		auto set = setVariable(m.state(), *target, slot);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	c.set(id::bufferMemberName, [](Machine &m) -> Result<Flow> {
		auto n = m.u8();
		auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!n || !slot) {
			return std::unexpected(!n ? n.error() : slot.error());
		}
		if (*n >= bufferCount) {
			return fail(std::format("message buffer {} is past the {} kept", *n, bufferCount));
		}
		if (!m.input().partySpecies || *slot >= m.input().partySpecies->size()) {
			return fail(std::format("214 names party slot {}, past the party", *slot));
		}
		m.state().buffers[*n] = Text::MemberName;
		m.state().bufferValues[*n] = *slot;
		return Flow::Continue;
	});
	c.set(id::cutIn, [](Machine &m) -> Result<Flow> {
		auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!slot) {
			return std::unexpected(slot.error());
		}
		if (!m.input().partySpecies || *slot >= m.input().partySpecies->size()) {
			return fail(std::format("197 shows party slot {}, past the party", *slot));
		}
		m.state().cutIn = CutIn{static_cast<std::uint8_t>(*slot), (*m.input().partySpecies)[*slot], 0};
		m.context().until = Until::Frames;
		m.context().wait = cutInFrames - 1;
		return Flow::Yield;
	});
	// 191, 192 and 193 (game-scripts.md, Commands 191, 192 and 193): a climb waits on the field, the others `frames`.
	const auto mount = [](int command, MountKind kind, std::uint16_t frames) {
		return [command, kind, frames](Machine &m) -> Result<Flow> {
			auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
			if (!slot) {
				return std::unexpected(slot.error());
			}
			if (!m.input().partySpecies || *slot >= m.input().partySpecies->size()) {
				return fail(std::format("{} on party slot {}, past the party", command, *slot));
			}
			m.state().mount = Mount{static_cast<std::uint8_t>(*slot), (*m.input().partySpecies)[*slot], 0, kind};
			if (kind == MountKind::Climb) {
				m.context().until = Until::Mount;
			} else {
				m.context().until = Until::Frames;
				m.context().wait = static_cast<std::uint16_t>(frames - 1);
			}
			return Flow::Yield;
		};
	};
	c.set(id::rockClimb, mount(id::rockClimb, MountKind::Climb, 0));
	c.set(id::surf, mount(id::surf, MountKind::Surf, mountFrames));
	c.set(id::waterfall, mount(id::waterfall, MountKind::Waterfall, waterfallFrames));
	// 195 and 196 (game-scripts.md, Commands 195 and 196).
	for (const auto command : {id::flash, id::defog}) {
		c.set(command, [](Machine &m) -> Result<Flow> {
			m.state().clearWeather = true;
			return Flow::Yield;
		});
	}
	// 670 (game-scripts.md, Command 670): the kind is a value, the variable a variable.
	c.set(id::startBreak, [](Machine &m) -> Result<Flow> {
		auto kind = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		auto done = m.u16();
		if (!kind || !done) {
			return std::unexpected(!kind ? kind.error() : done.error());
		}
		if (*kind >= breakKinds) {
			return fail(std::format("670 starts break kind {}, past the {} known", *kind, breakKinds));
		}
		if (auto set = setVariable(m.state(), *done, 0); !set) {
			return fail(std::format("670: {}", set.error().message));
		}
		m.state().breakEffect = Break{static_cast<std::uint8_t>(*kind), *done, 0};
		return Flow::Yield;
	});
	// 375 (game-scripts.md, Command 375): eggs count.
	c.set(id::partyCount, given(id::partyCount, [](Machine &m) -> Result<std::uint16_t> {
		if (!m.input().partySpecies) {
			return fail("375 asks for the party, and no party is given here");
		}
		return static_cast<std::uint16_t>(m.input().partySpecies->size());
	}));
	// 305-308 (game-scripts.md, Commands 305-308).
	c.set(id::giveWatch, [](Machine &m) -> Result<Flow> {
		if ((m.state().watch & watchGiven) != 0) {
			return fail("305 with the Pokétch given already, which held the game's script past 240 frames");
		}
		m.state().watch |= watchGiven;
		m.context().until = Until::Frames;
		m.context().wait = watchFrames - 1;
		return Flow::Yield;
	});
	c.set(id::hasWatch, given(id::hasWatch, [](Machine &m) -> Result<std::uint16_t> {
		return static_cast<std::uint16_t>((m.state().watch & watchGiven) != 0);
	}));
	c.set(id::addWatchApp, [](Machine &m) -> Result<Flow> {
		auto app = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!app) {
			return std::unexpected(app.error());
		}
		if (*app >= watchAppCount) {
			return fail(std::format("307 adds Pokétch app {}, past the {} the game keeps", *app, watchAppCount));
		}
		m.state().watchApps |= 1u << *app;
		if (*app == watchAppMarked) {
			m.state().watch |= watchAppMarkedBit;
		}
		return Flow::Continue;
	});
	c.set(id::hasWatchApp, given(id::hasWatchApp, [](Machine &m) -> Result<std::uint16_t> {
		auto app = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!app) {
			return std::unexpected(app.error());
		}
		if (*app >= watchAppCount) {
			return fail(std::format("308 reads Pokétch app {}, past the {} the game keeps", *app, watchAppCount));
		}
		return static_cast<std::uint16_t>((m.state().watchApps >> *app) & 1);
	}));
	c.set(id::regionalSeenCount, given(id::regionalSeenCount, [](Machine &m) -> Result<std::uint16_t> {
		if (!m.input().regionalSeen) {
			return fail("286 asks for the Pokédex, and none is given here");
		}
		return *m.input().regionalSeen;
	}));
	c.set(id::hatchedCount, given(id::hatchedCount, [](Machine &m) -> Result<std::uint16_t> {
		if (!m.input().hatched) {
			return fail("410 asks for the party, and no party is given here");
		}
		return std::uint16_t{*m.input().hatched};
	}));
	// 394 (game-scripts.md, Command 394): the warp, x and z, values each.
	c.set(id::moveWarp, [](Machine &m) -> Result<Flow> {
		std::array<std::uint16_t, 3> v{};
		for (std::uint16_t &out : v) {
			auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
			if (!got) {
				return std::unexpected(got.error());
			}
			out = *got;
		}
		m.state().warpMoves.push_back(WarpMove{v[0], v[1], v[2]});
		return Flow::Continue;
	});
	// 787 (game-scripts.md, Command 787): the game's heap check shows nothing, and the engine keeps no heaps.
	c.set(id::checkHeaps, [](Machine &m) -> Result<Flow> {
		auto mode = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!mode) {
			return std::unexpected(mode.error());
		}
		return Flow::Continue;
	});
	// 754 (game-scripts.md, Command 754): tag 9, the rest cleared.
	c.set(id::resetSpecialSlot, [](Machine &m) -> Result<Flow> {
		constexpr std::uint8_t tag = 9;
		std::array<std::uint8_t, specialSlotSize> slot{};
		slot[0] = tag;
		m.state().specialSlot = slot;
		return Flow::Continue;
	});
	// 302 (game-scripts.md, Command 302): the record's number as it is, then a variable; the script goes on next frame.
	c.set(id::recordUsed, [](Machine &m) -> Result<Flow> {
		constexpr std::uint16_t records = 11;
		auto x = m.u16();
		auto out = x.and_then([&](std::uint16_t) { return m.u16(); });
		if (!out) {
			return std::unexpected(out.error());
		}
		if (*x >= records) {
			return fail(std::format("302 asks for record {} of save section 14, which has {}", *x, records));
		}
		if (!m.input().usedRecords) {
			return fail("302 asks for save section 14's records, and no save gives them here");
		}
		if (auto set = setVariable(m.state(), *out, (*m.input().usedRecords >> *x) & 1); !set) {
			return std::unexpected(set.error());
		}
		return Flow::Yield;
	});
	// 281 (game-scripts.md, Command 281): eggs and fainted slots count.
	c.set(id::anyVirus, given(id::anyVirus, [](Machine &m) -> Result<std::uint16_t> {
		if (!m.input().infected) {
			return fail("281 asks for the party's virus marks, and no party is given here");
		}
		return std::uint16_t{*m.input().infected};
	}));
	// 352 and 353 (game-scripts.md, Commands 352, 353, 463, 464 and 465).
	c.set(id::readFlag961, [](Machine &m) -> Result<Flow> {
		auto target = m.u16();
		if (!target) {
			return std::unexpected(target.error());
		}
		auto on = flag(m.state(), kFlagOf352);
		if (!on) {
			return std::unexpected(on.error());
		}
		auto set = setVariable(m.state(), *target, *on ? 1 : 0);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	c.set(id::setFlag961, [](Machine &m) -> Result<Flow> {
		auto set = setFlag(m.state(), kFlagOf352, true);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	});
	// 463-465: a mode byte (0 clear, 1 set, 2 read into the variable after it) on one flag each.
	for (const auto &[command, number] : {std::pair{id::strengthFlag, kStrengthFlag}, std::pair{id::flashFlag, kFlashFlag},
										  std::pair{id::defogFlag, kDefogFlag}}) {
		c.set(command, [command, number](Machine &m) -> Result<Flow> {
			constexpr std::uint8_t setMode = 1, readMode = 2;
			auto mode = m.u8();
			if (!mode) {
				return std::unexpected(mode.error());
			}
			if (*mode < readMode) {
				auto set = setFlag(m.state(), number, *mode == setMode);
				return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
			}
			if (*mode > readMode) {
				return fail(std::format("{} has mode {}, past the 3 known", command, *mode));
			}
			auto target = m.u16();
			auto on = flag(m.state(), number);
			if (!target || !on) {
				return std::unexpected(!target ? target.error() : on.error());
			}
			auto set = setVariable(m.state(), *target, *on ? 1 : 0);
			return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
		});
	}
	c.set(id::clearFlag961, [](Machine &m) -> Result<Flow> {
		if (auto set = setOff(m, kFlagOf352); !set) {
			return std::unexpected(set.error());
		}
		return Flow::Continue;
	});
	c.set(id::zoneNumber, given(id::zoneNumber, [](Machine &m) -> Result<std::uint16_t> {
		if (!m.input().zone) {
			return fail("513 asks for the zone, and no field is given here");
		}
		return *m.input().zone;
	}));
	c.set(id::healMachine, [](Machine &m) -> Result<Flow> {
		auto operand = m.u16();
		auto balls = operand.and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!balls) {
			return std::unexpected(balls.error());
		}
		const auto count = static_cast<std::uint8_t>(*balls);
		m.state().healMachine = count;
		m.context().wait = static_cast<std::uint16_t>(healMachineFrames + healMachineBallFrames * count - 1);
		return Flow::Yield;
	});
	c.set(id::startFade, [](Machine &m) -> Result<Flow> {
		std::array<std::uint16_t, 4> ops{};
		for (auto &o : ops) {
			auto v = m.u16();
			if (!v) {
				return std::unexpected(v.error());
			}
			o = *v;
		}
		const auto [steps, stepFrames, kind, colour] = ops;
		if (steps == 0 || stepFrames == 0) {
			return fail("188: a fade needs at least one step of at least one frame");
		}
		if (kind > fadeIn) {
			return fail(std::format("188: fade kind {} is not run yet", kind));
		}
		bool white = m.state().fade && m.state().fade->white;
		if (colour == fadeWhite) {
			white = true;
		} else if (colour != fadeKeepColour) {
			white = false;
		}
		m.state().fade = Fade{kind == fadeIn, white, steps, stepFrames, 0};
		m.state().screensBlank = false;
		return Flow::Continue;
	});
	c.set(id::waitFade, [](Machine &m) -> Result<Flow> {
		if (!m.state().fade || m.state().fade->elapsed >= fadeFrames(*m.state().fade)) {
			// With no fade running the game still takes fadeTail frames.
			m.context().wait = fadeTail - 1;
			return Flow::Yield;
		}
		m.context().until = Until::Fade;
		return Flow::Yield;
	});
	c.set(id::playerTile, [](Machine &m) -> Result<Flow> {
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
	});
	// The field makes the change: it knows who was talked to.
	c.set(id::settleTalker, [](Machine &m) -> Result<Flow> {
		m.state().settleTalker = true;
		return Flow::Continue;
	});
	// 54, 56, 57: signboards. Nothing draws the board yet (O46).
	c.set(id::showBoard, [](Machine &m) -> Result<Flow> {
		auto index = m.u8();
		auto style = index.and_then([&](std::uint8_t) { return m.u8(); });
		auto picture = style.and_then([&](std::uint8_t) { return m.u16(); });
		auto unused = picture.and_then([&](std::uint16_t) { return m.u16(); });
		if (!unused) {
			return std::unexpected(unused.error());
		}
		if (*style > boardMostStyle) {
			return fail(std::format("54: signboard style {} is not one the scripts use", *style));
		}
		m.state().board = Board{*style, *picture, boardRequest::none, 0};
		m.state().message = Message{m.context().messages, *index};
		m.context().until = Until::MessageOut;
		return Flow::Yield;
	});
	// 55: a board with no message, posted as request 1 (game-scripts.md, Signboards).
	c.set(id::buildBoard, [](Machine &m) -> Result<Flow> {
		auto style = m.u8();
		auto picture = style.and_then([&](std::uint8_t) { return m.u16(); });
		if (!picture) {
			return std::unexpected(picture.error());
		}
		if (*style > builtBoardMostStyle) {
			return fail(std::format("55: signboard style {} is not one the scripts use", *style));
		}
		m.state().board = Board{*style, *picture, boardRequest::build, 0};
		return Flow::Continue;
	});
	c.set(id::boardRequest, [](Machine &m) -> Result<Flow> {
		auto request = m.u8();
		if (!request) {
			return std::unexpected(request.error());
		}
		if (!m.state().board) {
			return fail("56: there is no signboard");
		}
		if (*request == boardRequest::remove) {
			m.state().board.reset();
			m.state().message.reset();
		} else if (*request == boardRequest::close || *request == boardRequest::open) {
			m.state().board->request = *request;
			m.state().board->frames = 0;
		} else {
			return fail(std::format("56: signboard request {} has no known meaning", *request));
		}
		return Flow::Continue;
	});
	c.set(id::waitBoard, [](Machine &m) -> Result<Flow> {
		if (!m.state().board || m.state().board->request == boardRequest::none) {
			return Flow::Continue;
		}
		m.context().until = Until::Board;
		return Flow::Yield;
	});
	// 58, 59: wait for the player to read on or leave the sign; the runner writes the answer.
	const auto waitSign = [](std::uint16_t command, Until until) {
		return [command, until](Machine &m) -> Result<Flow> {
			std::optional<std::uint8_t> index;
			if (until == Until::Page) {
				auto i = m.u8();
				if (!i) {
					return std::unexpected(i.error());
				}
				index = *i;
			}
			auto answer = m.u16();
			if (!answer) {
				return std::unexpected(answer.error());
			}
			if (auto known = variable(m.state(), *answer); !known) {
				return fail(std::format("{}: {}", command, known.error().message));
			}
			if (index) {
				if (!m.state().board) {
					return fail("58: there is no signboard");
				}
				m.state().message = Message{m.context().messages, *index};
			}
			m.context().answer = *answer;
			m.context().until = until;
			return Flow::Yield;
		};
	};
	c.set(id::boardPage, waitSign(id::boardPage, Until::Page));
	c.set(id::leaveSign, waitSign(id::leaveSign, Until::Leave));
	// 64-67: the choice menu (game-scripts.md, Choice menus). 64 and 68 take the options' texts from bank 361, 65 from
	// the script's own.
	const auto setUp = [](std::uint16_t command) {
		return [command](Machine &m) -> Result<Flow> {
			std::array<std::uint8_t, 4> b{};
			for (std::uint8_t &x : b) {
				auto got = m.u8();
				if (!got) {
					return std::unexpected(got.error());
				}
				x = *got;
			}
			auto answer = m.u16();
			if (!answer) {
				return std::unexpected(answer.error());
			}
			if (auto set = setVariable(m.state(), *answer, menuAsking); !set) {
				return fail(std::format("{}: {}", command, set.error().message));
			}
			constexpr std::uint16_t choiceTexts = 361;
			const std::uint16_t bank = command == id::setUpOwnMenu ? m.context().messages : choiceTexts;
			constexpr std::uint8_t cancelBit = 1;
			m.state().menu = Menu{b[0], b[1], b[2], (b[3] & cancelBit) != 0, *answer, bank, {}, false, 0};
			return Flow::Continue;
		};
	};
	c.set(id::setUpMenu, setUp(id::setUpMenu));
	// 68, 70 and 71 (game-scripts.md, List menus): 68 sets up as 64 does, for a list.
	c.set(id::setUpList, [setUp](Machine &m) -> Result<Flow> {
		auto set = setUp(id::setUpList)(m);
		if (set) {
			m.state().menu->list = true;
		}
		return set;
	});
	c.set(id::setUpOwnMenu, setUp(id::setUpOwnMenu));
	// 826 and 827 (game-scripts.md, Commands 826 and 827): bit 0 of a byte; the script goes on at the next step.
	const auto edge = [](std::uint16_t command, bool Menu::*side) {
		return [command, side](Machine &m) -> Result<Flow> {
			auto on = m.u8();
			if (!on) {
				return std::unexpected(on.error());
			}
			if (!m.state().menu) {
				return fail(std::format("{} places a choice menu, and no 64 or 65 set one up", command));
			}
			(*m.state().menu).*side = (*on & 1) != 0;
			m.context().until = Until::Frames;
			return Flow::Yield;
		};
	};
	c.set(id::menuFromRight, edge(id::menuFromRight, &Menu::fromRight));
	c.set(id::menuFromBottom, edge(id::menuFromBottom, &Menu::fromBottom));
	// 345 and 346 (game-scripts.md, Commands 345 and 346).
	// 343 and 344 (game-scripts.md, Commands 343 and 344): the Pokédex given, section 7's byte + 0x31A.
	c.set(id::giveDex, [](Machine &m) -> Result<Flow> {
		m.state().dexGiven = true;
		return Flow::Continue;
	});
	c.set(id::readDex, given(id::readDex, [](Machine &m) -> Result<std::uint16_t> {
		return std::uint16_t{m.state().dexGiven};
	}));
	c.set(id::giveShoes, [](Machine &m) -> Result<Flow> {
		m.state().runningShoes = true;
		return Flow::Continue;
	});
	c.set(id::readShoes, given(id::readShoes, [](Machine &m) -> Result<std::uint16_t> {
		return std::uint16_t{m.state().runningShoes};
	}));
	// 643 (game-scripts.md, Command 643): a sequence and a volume, both values; the volume stops at 127.
	c.set(id::setVolume, [](Machine &m) -> Result<Flow> {
		std::array<std::uint16_t, 2> v{};
		for (std::uint16_t &x : v) {
			auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
			if (!got) {
				return std::unexpected(got.error());
			}
			x = *got;
		}
		m.state().sequenceVolume =
			SequenceVolume{v[0], static_cast<std::uint8_t>(std::min<std::uint16_t>(v[1], maxSequenceVolume))};
		return Flow::Continue;
	});
	// 360-364 (game-scripts.md, Commands 360-364): doors by their tag.
	c.set(id::setUpDoor, [](Machine &m) -> Result<Flow> {
		constexpr std::size_t firstValue = 2;  // the block's x and z are numbers; the tile's x and z values
		std::array<std::uint16_t, 4> v{};
		for (std::size_t i = 0; i < v.size(); ++i) {
			auto got = m.u16();
			if (got && i >= firstValue) {
				got = value(m.state(), *got);
			}
			if (!got) {
				return std::unexpected(got.error());
			}
			v[i] = *got;
		}
		auto tag = m.u8();
		if (!tag) {
			return std::unexpected(tag.error());
		}
		constexpr std::uint32_t blockTiles = 32;
		const std::uint32_t x = v[0] * blockTiles + v[2], z = v[1] * blockTiles + v[3];
		constexpr std::uint32_t mostTile = 0xFFFF;
		if (x > mostTile || z > mostTile) {
			return fail(std::format("360: tile ({}, {}) is past the map's reach", x, z));
		}
		if (*tag == 0 || m.state().doors.size() >= mostDoors) {
			return fail(std::format("360: tag {} with {} doors set up", *tag, m.state().doors.size()));
		}
		if (!m.input().doorAt) {
			return fail("360 looks for a door, and no field is given here");
		}
		const auto model = m.input().doorAt(static_cast<std::uint16_t>(x), static_cast<std::uint16_t>(z));
		if (model) {
			m.state().doors.push_back(Door{*tag, static_cast<std::uint16_t>(x), static_cast<std::uint16_t>(z), *model,
										   doorStill, 0});
		}
		return Flow::Continue;
	});
	const auto tagged = [](Machine &m, std::uint16_t command) -> Result<Door *> {
		auto tag = m.u8();
		if (!tag) {
			return std::unexpected(tag.error());
		}
		const auto found = std::ranges::find(m.state().doors, *tag, &Door::tag);
		if (found == m.state().doors.end()) {
			return fail(std::format("{}: no door has tag {}", command, *tag));
		}
		return &*found;
	};
	// The sound a door's open (animation 0) or close makes, by the door's model (game-scripts.md, Commands 360-364).
	const auto doorSound = [](std::uint16_t model, std::uint8_t animation) -> std::optional<std::uint16_t> {
		constexpr std::array<std::uint16_t, 6> heavy{70, 75, 298, 427, 456, 484};
		constexpr std::uint16_t sliding = 442;
		constexpr std::uint16_t heavyOpens = 1544, slidingOpens = 1492, opens = 1541, closes = 1543;
		const bool isHeavy = std::ranges::contains(heavy, model);
		if (animation == doorOpens) {
			return isHeavy ? heavyOpens : model == sliding ? slidingOpens : opens;
		}
		if (isHeavy || model == sliding) {
			return std::nullopt;
		}
		return closes;
	};
	const auto animate = [tagged, doorSound](std::uint16_t command, std::uint8_t animation) {
		return [=](Machine &m) -> Result<Flow> {
			auto door = tagged(m, command);
			if (!door) {
				return std::unexpected(door.error());
			}
			(*door)->animation = animation;
			(*door)->elapsed = 0;
			if (const auto sound = doorSound((*door)->model, animation)) {
				if (auto asked = askSound(m, *sound); !asked) {
					return std::unexpected(asked.error());
				}
			}
			return Flow::Continue;
		};
	};
	c.set(id::openDoor, animate(id::openDoor, doorOpens));
	c.set(id::closeDoor, animate(id::closeDoor, doorCloses));
	c.set(id::waitDoor, [tagged](Machine &m) -> Result<Flow> {
		auto door = tagged(m, id::waitDoor);
		if (!door) {
			return std::unexpected(door.error());
		}
		m.context().answer = (*door)->tag;
		m.context().until = Until::Door;
		return Flow::Yield;
	});
	c.set(id::freeDoor, [tagged](Machine &m) -> Result<Flow> {
		auto door = tagged(m, id::freeDoor);
		if (!door) {
			return std::unexpected(door.error());
		}
		m.state().doors.erase(m.state().doors.begin() + (*door - m.state().doors.data()));
		return Flow::Continue;
	});
	// 557 (game-scripts.md, Command 557): mode 1 sets the marks, mode 2 reads section 7's; another mode writes
	// nothing, as the game does past its error routine.
	c.set(id::section7Mark, [](Machine &m) -> Result<Flow> {
		auto mode = m.u8();
		auto target = mode.and_then([&](std::uint8_t) { return m.u16(); });
		if (!target) {
			return std::unexpected(target.error());
		}
		if (auto set = setVariable(m.state(), *target, 0); !set) {
			return fail(std::format("557: {}", set.error().message));
		}
		constexpr std::uint8_t setMode = 1, readMode = 2;
		if (*mode == setMode) {
			m.state().section7Mark = 1;
			m.state().profileMark = true;
		} else if (*mode == readMode) {
			if (auto set = setVariable(m.state(), *target, m.state().section7Mark); !set) {
				return std::unexpected(set.error());
			}
		}
		return Flow::Continue;
	});
	// 300, 301, 397-400, 600, 601, 705 and 706: the field menu's SAVE script (game-scripts.md, the SAVE script).
	c.set(id::saveStatus, given(id::saveStatus, [](Machine &m) -> Result<std::uint16_t> {
		if (!m.input().saveStatus) {
			return fail("300 asks what saving would be, and no save is given here");
		}
		return std::uint16_t{*m.input().saveStatus};
	}));
	c.set(id::writeSave, [](Machine &m) -> Result<Flow> {
		auto target = m.u16();
		if (!target) {
			return std::unexpected(target.error());
		}
		if (auto known = variable(m.state(), *target); !known) {
			return fail(std::format("301: {}", known.error().message));
		}
		m.state().saveAsked = true;
		m.state().saveWritten = false;
		m.context().answer = *target;
		m.context().until = Until::Save;
		return Flow::Yield;
	});
	c.set(id::showClock, [](Machine &m) -> Result<Flow> {
		if (!m.state().windowOpen) {
			return fail("397 puts a clock in the message box, and no message box is open");
		}
		m.state().saveClock = true;
		m.context().until = Until::Frames;
		return Flow::Yield;
	});
	c.set(id::hideClock, [](Machine &m) -> Result<Flow> {
		m.state().saveClock = false;
		return Flow::Continue;
	});
	c.set(id::giveReply, [](Machine &m) -> Result<Flow> {
		auto operand = m.u16();
		auto got = operand.and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!got) {
			return std::unexpected(got.error());
		}
		if (m.state().reply) {
			m.state().reply = *got;
		}
		return Flow::Continue;
	});
	c.set(id::pause, [](Machine &m) -> Result<Flow> {
		auto operand = m.u16();
		auto count = operand.and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!count) {
			return std::unexpected(count.error());
		}
		if (*count == 0) {
			return fail("400 0: a count of 0 is not known (O76)");
		}
		m.context().answer = *count;
		m.context().until = Until::Timer;
		return Flow::Yield;
	});
	const auto look = [](bool on) {
		return [on](Machine &m) -> Result<Flow> {
			m.state().savingLook = on;
			m.context().until = Until::Frames;
			return Flow::Yield;
		};
	};
	c.set(id::wearSavingLook, look(true));
	c.set(id::dropSavingLook, look(false));
	c.set(id::showSaveInfo, [](Machine &m) -> Result<Flow> {
		m.state().saveInfo = true;
		m.context().until = Until::Frames;
		m.context().wait = saveInfoFrames - 1;
		return Flow::Yield;
	});
	c.set(id::hideSaveInfo, [](Machine &m) -> Result<Flow> {
		m.state().saveInfo = false;
		return Flow::Continue;
	});
	c.set(id::addOption, [](Machine &m) -> Result<Flow> {
		auto entry = m.u8();
		auto option = entry.and_then([&](std::uint8_t) { return m.u8(); });
		if (!option) {
			return std::unexpected(option.error());
		}
		auto &menu = m.state().menu;
		if (!menu || menu->shown) {
			return fail("66: there is no choice menu being set up");
		}
		if (menu->options.size() >= menuMostOptions) {
			return fail(std::format("66: a choice menu holds at most {} options", menuMostOptions));
		}
		menu->options.push_back(MenuOption{*entry, *option});
		return Flow::Continue;
	});
	// 70's entry, help and value are values, of which the low bytes count.
	c.set(id::addListOption, [](Machine &m) -> Result<Flow> {
		std::array<std::uint16_t, 3> v{};
		for (std::uint16_t &x : v) {
			auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
			if (!got) {
				return std::unexpected(got.error());
			}
			x = *got;
		}
		auto &menu = m.state().menu;
		if (!menu || menu->shown || !menu->list) {
			return fail("70: there is no list menu being set up");
		}
		if (menu->options.size() >= menuMostOptions) {
			return fail(std::format("70: a list menu holds at most {} options", menuMostOptions));
		}
		const auto low = [](std::uint16_t x) { return static_cast<std::uint8_t>(x); };
		menu->options.push_back(MenuOption{low(v[0]), low(v[2]), low(v[1])});
		return Flow::Continue;
	});
	// 67 shows 64's or 65's menu, 71 68's list; both wait for the answer.
	const auto show = [](std::uint16_t command, bool list) {
		return [command, list](Machine &m) -> Result<Flow> {
			auto &menu = m.state().menu;
			if (!menu || menu->shown || menu->options.empty() || menu->list != list) {
				return fail(std::format("{}: there is no {} menu with options to show", command, list ? "list" : "choice"));
			}
			if (menu->cursor >= menu->options.size()) {
				return fail(std::format("{}: the cursor starts at {}, past the {} options", command, menu->cursor,
										menu->options.size()));
			}
			menu->shown = true;
			menu->age = 0;
			m.context().answer = menu->variable;
			m.context().until = Until::Menu;
			return Flow::Yield;
		};
	};
	c.set(id::showMenu, show(id::showMenu, false));
	c.set(id::showList, show(id::showList, true));
	c.set(id::yesNo, [](Machine &m) -> Result<Flow> {
		auto answer = m.u16();
		if (!answer) {
			return std::unexpected(answer.error());
		}
		if (auto known = variable(m.state(), *answer); !known) {
			return fail(std::format("62: {}", known.error().message));
		}
		m.state().choice = 0;
		m.context().answer = *answer;
		m.context().until = Until::Choice;
		return Flow::Yield;
	});
	c.set(id::openWindow, [](Machine &m) -> Result<Flow> {
		m.state().windowOpen = true;
		return Flow::Continue;
	});
	// A missing line is refused: the game's wait then is not explained (O45).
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
	// 231, 232: the kinds 230 shows, by single trainer, first or second of a pair.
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
	};
	c.set(id::trainerKinds, kinds({{{0, 2, 0}, {3, 5, 6}, {7, 9, 10}}}, id::trainerKinds));
	c.set(id::otherTrainerKinds, kinds({{{0x11, 0, 0}, {0x12, 0, 6}, {0x13, 0, 10}}}, id::otherTrainerKinds));

	// The second operand is unused but looked up, so a bad variable is still an error.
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
		if (!m.input().cryOf) {
			return Flow::Continue;
		}
		auto length = m.input().cryOf(*species);
		if (!length) {
			return fail(length.error().message);
		}
		if (*length) {
			if (auto started = startSound(m.state(), **length); !started) {
				return std::unexpected(started.error());
			}
		}
		return Flow::Continue;
	});
	// 77 waits for the cries' player as 75 does for a sound's (game-scripts.md, Command 77).
	c.set(id::waitCry, [](Machine &m) -> Result<Flow> {
		if (!m.input().cryOf) {
			return fail("77 needs the cries' lengths, and none are given");
		}
		if (m.state().playing[cryPlayer] == 0) {
			m.context().wait = quietSoundFrames - 1;
			return Flow::Yield;
		}
		m.context().until = Until::Sound;
		m.context().answer = cryPlayer;
		return Flow::Yield;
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
	// 34: the operand is always a variable, never a number (game-scripts.md, Variables and flags).
	c.set(id::setFlagNamed, [](Machine &m) -> Result<Flow> {
		auto n = m.u16().and_then([&](std::uint16_t v) { return variable(m.state(), v); });
		if (!n) {
			return std::unexpected(n.error());
		}
		if (auto set = setOn(m, *n); !set) {
			return std::unexpected(set.error());
		}
		return Flow::Continue;
	});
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
