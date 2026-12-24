// What play hands 565, the TV set: the programme of the clock's quarter hour and the MT's next draws
// (docs/re/script-commands/500-599.md, Command 565).

#include "apps/play.h"

namespace pt::apps {

void Game::giveTv(script::Input &told) {
	const sim::clock::Moment &now = clock_.last;
	const std::size_t slot = script::tv::slotAt(now.weekday, now.hour, now.minute);
	const std::uint8_t programme = tv_.programme[slot];
	told.tv = script::Input::TvNow{programme, tv_.group[programme - 1], static_cast<std::uint16_t>(slot)};
	sim::Twister ahead = twister_;
	for (std::uint32_t &draw : mainDraws_) {
		draw = ahead.next();
	}
	told.mainDraws = mainDraws_;
}

}  // namespace pt::apps
