#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "apps/story_walk.h"
#include "rom/rom.h"

// The story as a list of goals (docs/design/story-walk.md, The goal list), and the run through it.
namespace pt::apps {

// When an order is played.
enum class StoryWhen : std::uint8_t {
	Always,
	First,  // once, and only until a battle of the goal is lost: the way out of a place the loss takes the player from
	Again,  // only after one: the way back to where the goal began
};
// An order's or a condition's word, by its place in the table of its kind (story_goals.cpp), and its numbers.
struct StoryWord {
	std::size_t kind = 0;
	std::vector<std::int32_t> numbers;
	StoryWhen when = StoryWhen::Always;  // an order's
};

struct StoryGoal {
	std::size_t line = 0;       // in the list, for messages
	std::uint16_t stretch = 0;  // counted from 1
	std::vector<StoryWord> until;  // all must hold; none: the orders' end is enough
	std::vector<StoryWord> orders;
};

// Refused with the line's number: an unknown word, a missing or extra number, a number out of range, an order before
// the first goal, and a list with no goal.
[[nodiscard]] rom::Result<std::vector<StoryGoal>> readStoryGoals(std::string_view text);

struct StoryRunOptions {
	std::size_t first = 0;              // the goal to begin with
	std::uint16_t lastStretch = 0xFFFF;
	std::function<rom::Result<void>(std::size_t goal)> reached;  // after each goal
	// Set: before each goal the walk tries whether a battle lost on its way could be made good (StoryWalk::canTrain), and
	// this hears where it could not.
	std::function<void(std::size_t goal, const std::string &why)> untrained;
};
struct StoryRunEnd {
	std::size_t goals = 0;     // reached, the first ones skipped included
	std::uint16_t stretch = 0;  // the last one played to its end
	std::string stopped;       // why it went no further; empty at the list's end
};
[[nodiscard]] StoryRunEnd runStory(StoryWalk &walk, const std::vector<StoryGoal> &goals, const StoryRunOptions &options);

}  // namespace pt::apps
