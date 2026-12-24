#pragma once

// The time machine's screen (docs/design/time-machine.md, What the player gets): which moment is chosen, its line of
// text, and the panel over the moment's picture. What a choice does is the caller's (time_machine_play.h).

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "apps/time_machine.h"
#include "formats/text.h"
#include "input/controls.h"
#include "render/types.h"

namespace pt::apps {

struct TimeScreen {
	// The moments to go back to, the oldest first: play's own, or those of an incident.
	std::vector<Moment> moments;
	std::size_t at = 0;
	std::uint64_t now = 0;    // the step play, or the incident, stands at
	std::uint32_t saves = 0;  // how often the game has been saved to the disk by then
	std::size_t source = 0;   // 0: play's own moments; n: the n-th newest incident
	std::size_t sources = 1;
	std::string notice;       // in place of the keys: what went wrong
};

enum class TimeAsk : std::uint8_t {
	None,
	Close,   // back to now
	Go,      // to the chosen moment
	Keep,    // an incident of now, and play goes on
	Source,  // `source` changed: the caller puts in its moments
};

// One step of the screen. Left and right go to the moment before and after, L and R ten at once; down goes to an older
// incident's moments and up back towards play's own; confirm goes back to the moment, item keeps an incident, cancel or
// the screen's own action closes.
[[nodiscard]] TimeAsk stepTimeScreen(TimeScreen &screen, const input::Actions &pressed);

// "3 min 20 s ago": only letters, digits and spaces, which are what the font is known to have.
[[nodiscard]] std::string agoWords(std::uint64_t steps);

// The panel, along the bottom of the DS's screen.
inline constexpr render::Extent kTimePanel{256, 50};
[[nodiscard]] render::Picture timePanel(const formats::Font &font, const TimeScreen &screen, std::span<const std::uint16_t> place);

}  // namespace pt::apps
