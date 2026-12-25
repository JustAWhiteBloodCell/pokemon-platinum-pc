#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/play_message.h"
#include "formats/text.h"
#include "input/controls.h"

// The battle's questions about a move that a level brings to a Pokémon that knows four (battle-view.md, A fifth move):
// its lines, YES or NO, and the list to forget one from.
namespace pt::apps {

inline constexpr std::size_t kLearnMoves = 4;
inline constexpr std::size_t kLearnRows = kLearnMoves + 1;  // the list: the four known, then the new one

// The battle bank's entries (battle.md, A fifth move). A question's two buttons follow it.
enum class LearnLine : std::uint16_t {
	WantsMove = 1178,
	KnowsFour = 1179,
	DeleteAsk = 1180,
	Which = 1183,
	StopTrying = 1184,
	GiveUpAsk = 1185,
	NotLearnt = 1188,
	Poof = 1189,
	Forgot = 1190,
	And = 1191,
	Learnt = 1192,
};

struct MoveQuestion {
	std::vector<std::uint16_t> name, move;  // the member's and the new move's, in character codes
	std::array<std::vector<std::uint16_t>, kLearnMoves> known;
	std::array<bool, kLearnRows> hidden{};  // by row: an HM's move, which the list does not take

	LearnLine line = LearnLine::WantsMove;
	std::uint16_t page = 0;
	std::uint32_t frame = 0;             // of the page
	std::optional<std::uint8_t> answer;  // the cursor on a question's buttons, 0 YES, once its line is out
	std::optional<std::uint8_t> row;     // the cursor in the list, while it is open
	std::optional<std::uint8_t> slot;    // the move picked to forget
	// The answer, on the step that puts up its line, for the caller to take: a slot, or none for the move given up.
	std::optional<std::optional<std::uint8_t>> answered;
	bool done = false;
};

// How long a line's page stays once it is up: `out` until its letters are out, from when a press ends it, and `frames`
// in all.
struct LearnTime {
	std::uint32_t out = 0, frames = 0;
};
// One frame. `pages` and `time` are those of the line shown.
void stepLearn(MoveQuestion &question, const input::Actions &pressed, std::uint16_t pages, LearnTime time);

// The buffers of the line shown, and of a question's buttons.
[[nodiscard]] MessageBuffers learnBuffers(const MoveQuestion &question);
[[nodiscard]] MessageBuffers learnButtonBuffers(const MoveQuestion &question);

}  // namespace pt::apps
