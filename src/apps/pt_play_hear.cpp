// What each step of pt_play's window asks to be heard: the field's cues, and the sounds, cries and music of the screen
// that had the step.

#include <array>
#include <span>

#include "apps/legend_drawing.h"
#include "apps/pt_play_hear.h"
#include "apps/swirl_screen.h"

namespace pt::play {

apps::AudioCue cueOf(apps::AudioCues &cues, const apps::Game &game, const HeardScreens &s, const Stepped &did) {
	const script::ScriptState &told = game.scripts();
	const bool swirlSound = told.screen == script::Screen::Overlay121 &&
							told.screenFrames == apps::kSwirlSoundFrame;
	static constexpr std::array<std::uint16_t, 1> kSwirl{apps::kSwirlSound};
	const auto more = did.trade      ? std::span<const std::uint16_t>(s.trade.sounds())
					  : s.starter       ? std::span<const std::uint16_t>(s.starter->sounds)
					  : swirlSound    ? std::span<const std::uint16_t>(kSwirl)
					  : did.menu   ? std::span<const std::uint16_t>(s.menus.sounds())
					  : did.battle ? std::span<const std::uint16_t>(s.battle.sounds())
					  : did.evolution ? std::span<const std::uint16_t>(s.evolution.sounds())
					  : did.shop   ? std::span<const std::uint16_t>(s.shop.sounds())
					  : did.records ? std::span<const std::uint16_t>(s.records.sounds())
					  : did.tower   ? std::span<const std::uint16_t>(s.tower.sounds())
					  : did.frontier ? std::span<const std::uint16_t>(s.frontierRecord.sounds())
									  : std::span<const std::uint16_t>();
	const auto shown = !did.battle || !s.battle.active(game) ? apps::BattleShown::None
					   : s.battle.won()                         ? apps::BattleShown::Won
															   : apps::BattleShown::Fighting;
	apps::AudioCue cue = cues.next(game, did.field, more, shown);
	if (did.field && told.legend) {
		cue.panned = apps::legendSounds(*told.legend);
	}
	if (s.starter && s.starter->cry) {
		cue.cries.push_back(*s.starter->cry);
	}
	if (did.menu && s.menus.hatchCry()) {
		cue.cries.push_back(*s.menus.hatchCry());
	}
	if (did.menu && s.menus.hallCry()) {
		cue.cries.push_back(*s.menus.hallCry());
	}
	if (s.menus.credits()) {
		cue.battle = apps::kCreditsMusic;
	}
	if (s.menus.clearSave()) {
		cue.paused = true;  // no music between the Hall of Fame's and the credits'
	}
	if (s.menus.fame()) {
		// The Hall of Fame's music holds the field's (field-menus.md, The Hall of Fame).
		cue.battle = apps::kFameMusic;
		if (did.menu && s.menus.fameCry()) {
			cue.cries.push_back(*s.menus.fameCry());
		}
	}
	if (did.trade) {
		// The demo's music holds the field's, as a battle's does.
		cue.battle = s.trade.screen()->music;
		cue.cries.insert(cue.cries.end(), s.trade.cries().begin(), s.trade.cries().end());
	}
	if (did.evolution && s.evolution.screen()) {
		// The scene's music holds the field's; none plays once B has stopped it.
		cue.battle = s.evolution.music();
		cue.paused = cue.paused || !cue.battle;
		cue.cries.insert(cue.cries.end(), s.evolution.cries().begin(), s.evolution.cries().end());
	}
	if (did.battle) {
		apps::AudioCues::addBattleCries(game, s.battle.cries(), cue);
		cue.lowHp = s.battle.lowHp();
		cue.panned.insert(cue.panned.end(), s.battle.panned().begin(), s.battle.panned().end());
		cue.stoppedSounds.insert(cue.stoppedSounds.end(), s.battle.stopped().begin(), s.battle.stopped().end());
	}
	return cue;
}

}  // namespace pt::play
