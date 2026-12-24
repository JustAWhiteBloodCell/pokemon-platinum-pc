#pragma once

#include <array>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include "script/command_ids.h"
#include "script/runner.h"

// What the files of script commands share (commands*.cpp; docs/design/script-runner.md).
namespace pt::script {

// Event numbers: common scripts from 2000; trainers' from 3000, the second trainer of a pair's from 5000
// (script-commands/200-299.md, Command 228).
constexpr std::uint16_t kFirstCommonScript = 2000, kFirstTrainerScript = 3000, kSecondTrainerScript = 5000;

// The event's number within its range: trainers count from 1 in each.
std::uint16_t eventIndex(std::uint16_t n);

std::unexpected<Error> fail(std::string what);

// Two 2-byte operands, in order.
Result<std::pair<std::uint16_t, std::uint16_t>> pair(Machine &m);

// One draw from the field generator (docs/re/rng.md, G1): the new state's high half. It goes on from an earlier draw of
// the step, and leaves the state in `fieldSeed` for whoever keeps the generator.
Result<std::uint16_t> fieldDraw(Machine &m, std::string_view command);

// Whether section 12's store (the Underground goods) has a byte at 0 after the bytes 131 put there this step.
Result<bool> storeHasRoom(Machine &m, Command command);

// Asks for sound effect `n` as the game's sound routine does (73, 812), starting it on its player when its length is
// known.
Result<void> askSound(Machine &m, std::uint16_t n);

// `count` operands, each a value (a variable works in its place).
template <std::size_t count> Result<std::array<std::uint16_t, count>> values(Machine &m) {
	std::array<std::uint16_t, count> v{};
	for (std::uint16_t &x : v) {
		auto got = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!got) {
			return std::unexpected(got.error());
		}
		x = *got;
	}
	return v;
}

// 347, 410, 513 and others: an answer from what the runner is given into a variable.
template <class Answer> Commands::Meaning given(Command command, Answer answer) {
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
}

// Game record `id` gains `amount`, the sum taken in 32 bits, up to its cap; `command` names the asker
// (commands_records.cpp).
Result<Flow> addToRecord(Machine &m, std::uint16_t command, std::uint16_t id, std::uint32_t amount);
// The same on a state and its input, for the Battle Frontier's commands too; `who` names the asker.
Result<void> addToRecord(ScriptState &s, const Input &in, std::string_view who, std::uint16_t id, std::uint32_t amount);
// Score event `event`'s points join the trainer score, up to kScoreMax; `command` names the asker.
Result<Flow> addScoreEvent(Machine &m, std::uint16_t command, std::uint16_t event);
Result<void> addScoreEvent(ScriptState &s, const Input &in, std::string_view who, std::uint16_t event);

// Each file's commands, put in `c`.
void addFlowCommands(Commands &c);
void addSoundCommands(Commands &c);
void addTextCommands(Commands &c);
void addMenuCommands(Commands &c);
void addBufferCommands(Commands &c);
void addMoneyCommands(Commands &c);
void addPeopleCommands(Commands &c);
void addFieldCommands(Commands &c);
void addMapCommands(Commands &c);
void addTvCommands(Commands &c);
void addGroupCommands(Commands &c);
void addLinkCommands(Commands &c);
void addTvSetCommands(Commands &c);
void addUndergroundCommands(Commands &c);
void addChatotCommands(Commands &c);
void addDexCommands(Commands &c);
void addTutorCommands(Commands &c);
void addContestCommands(Commands &c);
// The tutor's moves of `group` that party member `slot` can learn and does not know, in the table's order
// (script-commands/700-799.md, Commands 741 and 743-747), or a failure naming `command`.
Result<std::vector<std::uint16_t>> tutorMovesFor(Machine &m, std::uint16_t slot, std::uint16_t group,
												 std::uint16_t command);
void addPartyCommands(Commands &c);
void addRibbonCommands(Commands &c);
void addGiftCommands(Commands &c);
void addShopCommands(Commands &c);
void addKeyCommands(Commands &c);
void addSaveCommands(Commands &c);
void addFrontierCommands(Commands &c);
void addFacilityCommands(Commands &c);
// The Hall's, Castle's and Arcade's last streak of a kind of battle (0-2) made 0 with its bit, and the Castle's points
// and ranks: 721, 725 and 732, and 716, 722 and 729 in mode 3 (commands_frontier.cpp).
void clearHallStreak(FrontierClears &clears, std::uint16_t kind);
void clearCastleStreak(FrontierClears &clears, std::uint16_t kind);
void clearArcadeStreak(FrontierClears &clears, std::uint16_t kind);
void addPointsCommands(Commands &c);
void addTowerCommands(Commands &c);
void addRecordCommands(Commands &c);
void addBattleCommands(Commands &c);
void addBerryCommands(Commands &c);
void addHoneyCommands(Commands &c);
void addDayCareCommands(Commands &c);

}  // namespace pt::script
