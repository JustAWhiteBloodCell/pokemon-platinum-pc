#include "script/state_parts.h"

#include <algorithm>
#include <format>
#include <utility>

#include "formats/sound.h"
#include "script/interview.h"
#include "script/movement.h"
#include "script/runner.h"

namespace pt::script::state_parts {

namespace {

void putJournal(std::vector<std::uint8_t> &out, const formats::JournalPage &p) {
	for (const std::uint8_t b : {p.year, p.month, p.weekday, p.day, p.pokemonKind, p.pokemonLook}) {
		put(out, b, 1);
	}
	for (const std::uint16_t w : {p.zone, p.pokemonSpecies, p.trainer, p.trainerZone}) {
		put(out, w, 2);
	}
	for (const formats::JournalDeed &d : p.deeds) {
		put(out, d.kind, 1);
		put(out, d.second, 2);
		put(out, d.value, 2);
	}
	for (const std::uint8_t b : p.link) {
		put(out, b, 1);
	}
}

void getJournal(Reader &r, formats::JournalPage &p) {
	for (std::uint8_t *b : {&p.year, &p.month, &p.weekday, &p.day, &p.pokemonKind, &p.pokemonLook}) {
		*b = static_cast<std::uint8_t>(r.get(1));
	}
	for (std::uint16_t *w : {&p.zone, &p.pokemonSpecies, &p.trainer, &p.trainerZone}) {
		*w = static_cast<std::uint16_t>(r.get(2));
	}
	for (formats::JournalDeed &d : p.deeds) {
		d.kind = static_cast<std::uint8_t>(r.get(1));
		d.second = static_cast<std::uint16_t>(r.get(2));
		d.value = static_cast<std::uint16_t>(r.get(2));
	}
	for (std::uint8_t &b : p.link) {
		b = static_cast<std::uint8_t>(r.get(1));
	}
}

void saveLegend(std::vector<std::uint8_t> &out, const LegendRun &run) {
	put(out, run.part, 1);
	put(out, run.frame, 4);
	put(out, run.taken, 1);
	put(out, run.over ? 1 : 0, 1);
	put(out, run.spriteFrame, 4);
	for (const LegendSprite &s : run.sprites) {
		put(out, static_cast<std::uint32_t>(s.x), 4);
		put(out, static_cast<std::uint32_t>(s.y), 4);
		put(out, static_cast<std::uint8_t>(s.mode), 1);
		put(out, s.orbit, 2);
		put(out, s.angle, 2);
		put(out, s.counter, 1);
		put(out, s.size[0], 1);
		put(out, s.size[1], 1);
		put(out, s.target, 1);
	}
}

// Play checks that the scene can be so (sim::legendValid).
Result<LegendRun> loadLegend(Reader &r) {
	LegendRun run;
	run.part = static_cast<std::uint8_t>(r.get(1));
	run.frame = static_cast<std::uint32_t>(r.get(4));
	run.taken = static_cast<std::uint8_t>(r.get(1));
	const auto over = r.get(1);
	if (over > 1) {
		return fail("763's scene has a bad mark for its message");
	}
	run.over = over == 1;
	run.spriteFrame = static_cast<std::uint32_t>(r.get(4));
	for (LegendSprite &s : run.sprites) {
		s.x = static_cast<std::int32_t>(r.get(4));
		s.y = static_cast<std::int32_t>(r.get(4));
		s.mode = static_cast<LegendSpriteMode>(r.get(1));
		s.orbit = static_cast<std::uint16_t>(r.get(2));
		s.angle = static_cast<std::uint16_t>(r.get(2));
		s.counter = static_cast<std::uint8_t>(r.get(1));
		s.size[0] = static_cast<std::uint8_t>(r.get(1));
		s.size[1] = static_cast<std::uint8_t>(r.get(1));
		s.target = static_cast<std::uint8_t>(r.get(1));
	}
	return run;
}

void saveInterview(std::vector<std::uint8_t> &out, const ScriptState &s) {
	put(out, s.interview ? 1 : 0, 1);
	if (s.interview) {
		put(out, static_cast<std::uint8_t>(s.interview->part), 1);
		put(out, s.interview->topic, 1);
		put(out, s.interview->frame, 2);
		put(out, s.interview->confirmed ? 1 : 0, 1);
		for (const std::uint16_t word : s.interview->phrase) {
			put(out, word, 2);
		}
	}
	put(out, s.interviewPhrases ? 1 : 0, 1);
	for (const InterviewPhrase &phrase : s.interviewPhrases.value_or(InterviewPhrases{})) {
		for (const std::uint16_t word : phrase) {
			put(out, word, 2);
		}
	}
}

Result<void> loadInterview(Reader &r, ScriptState &s) {
	const auto open = r.get(1);
	if (open > 1) {
		return fail("the script state has a bad mark for 165's interview");
	}
	if (open == 1) {
		InterviewRun run;
		run.part = static_cast<InterviewPart>(r.get(1));
		run.topic = static_cast<std::uint8_t>(r.get(1));
		run.frame = static_cast<std::uint16_t>(r.get(2));
		const auto confirmed = r.get(1);
		run.confirmed = confirmed == 1;
		for (std::uint16_t &word : run.phrase) {
			word = static_cast<std::uint16_t>(r.get(2));
		}
		if (confirmed > 1 || !interview::valid(run)) {
			return fail("165's interview is in no state it can be in");
		}
		s.interview = run;
	}
	const auto kept = r.get(1);
	if (kept > 1) {
		return fail("the script state has a bad mark for 165's phrases");
	}
	InterviewPhrases phrases{};
	for (InterviewPhrase &phrase : phrases) {
		for (std::uint16_t &word : phrase) {
			word = static_cast<std::uint16_t>(r.get(2));
		}
	}
	if (kept == 1) {
		s.interviewPhrases = phrases;
	}
	return {};
}

}  // namespace

void saveScreens(std::vector<std::uint8_t> &out, const ScriptState &s) {
	put(out, s.fade ? 1 : 0, 1);
	const Fade fade = s.fade.value_or(Fade{});
	put(out, fade.in ? 1 : 0, 1);
	put(out, fade.white ? 1 : 0, 1);
	put(out, fade.steps, 2);
	put(out, fade.stepFrames, 2);
	put(out, fade.elapsed, 4);
	put(out, s.heal ? 1 : 0, 1);
	put(out, s.tvSlot, 2);
	for (const std::uint8_t item : s.tvShown) {
		put(out, item, 1);
	}
	put(out, s.tvWatched ? 1 : 0, 1);
	put(out, s.mainDraws, 1);
	put(out, s.cures, 1);
	put(out, s.poisonSteps, 2);
	put(out, s.playerChanges, 2);
	put(out, s.handingOver ? 1 : 0, 1);
	put(out, s.healMachine ? 1 : 0, 1);
	put(out, s.healMachine ? s.healMachine->balls : 0, 1);
	put(out, s.healMachine ? s.healMachine->elapsed : 0, 2);
	for (const std::uint32_t left : s.playing) {
		put(out, left, 4);
	}
	put(out, s.soundCycles, 4);
	put(out, s.jingleWait, 1);
	put(out, s.musicPaused ? 1 : 0, 1);
	put(out, s.musicStopped ? 1 : 0, 1);
	put(out, s.music ? 1 : 0, 1);
	put(out, s.music.value_or(0), 2);
	put(out, s.musicOver ? 1 : 0, 1);
	put(out, s.musicOver.value_or(0), 2);
	put(out, s.heldMusic, 2);
	put(out, s.slopeRide ? 1 : 0, 1);
	put(out, s.section12Mark ? 1 : 0, 1);
	for (const auto *bits : {&s.frontierClears.records, &s.frontierClears.ones}) {
		for (const std::uint8_t cleared : *bits) {
			put(out, cleared, 1);
		}
	}
	for (const std::uint8_t bits : {s.frontierClears.factory, s.frontierClears.factorySet, s.frontierClears.hall,
									s.frontierClears.castle, s.frontierClears.castleSet,
									s.frontierClears.castleVisited, s.frontierClears.arcade, s.frontierClears.arcadeSet}) {
		put(out, bits, 1);
	}
	for (const std::optional<std::uint16_t> &v : s.frontierClears.values) {
		put(out, v ? 1 : 0, 1);
		put(out, v.value_or(0), 2);
	}
	put(out, s.lift ? 1 : 0, 1);
	put(out, s.raise ? 1 : 0, 1);
	put(out, s.groundShows.size(), 1);
	for (const GroundShow g : s.groundShows) {
		put(out, static_cast<std::uint8_t>(g), 1);
	}
	putJournal(out, s.journal);
	put(out, s.mapWins, 1);
	put(out, s.martBought, 1);
	put(out, s.martSold, 1);
	for (const std::uint8_t k : s.kindBytes) {
		put(out, k, 1);
	}
	for (const auto *group : {&s.group1, &s.group2}) {
		for (const Record &e : *group) {
			put(out, e.kind, 1);
			put(out, e.count, 1);
			for (const std::uint8_t d : e.date) {
				put(out, d, 1);
			}
			put(out, e.value, 2);
			put(out, e.place, 1);
			put(out, e.gender, 1);
			put(out, e.language, 1);
			put(out, e.version, 1);
			for (const std::uint16_t c : e.name) {
				put(out, c, 2);
			}
			put(out, e.answer, 2);
		}
	}
	put(out, s.musicVolume.from, 1);
	put(out, s.musicVolume.to, 1);
	put(out, s.musicVolume.ticks, 2);
	put(out, s.musicVolume.left, 2);
	put(out, s.soundTick ? 1 : 0, 1);
	put(out, s.musicStarts, 1);
	put(out, s.fieldVolume, 1);
	put(out, s.specialSlot ? 1 : 0, 1);
	for (std::size_t i = 0; i < kSpecialSlotSize; ++i) {
		put(out, s.specialSlot ? (*s.specialSlot)[i] : 0, 1);
	}
	put(out, s.warpMoves.size(), 4);
	for (const WarpMove &w : s.warpMoves) {
		put(out, w.index, 2);
		put(out, w.x, 2);
		put(out, w.z, 2);
	}
	put(out, s.doors.size(), 4);
	for (const Door &d : s.doors) {
		put(out, d.tag, 1);
		put(out, d.x, 2);
		put(out, d.z, 2);
		put(out, d.model, 2);
		put(out, d.animation, 1);
		put(out, d.elapsed, 2);
	}
	put(out, s.reply ? 1 : 0, 1);
	put(out, s.reply.value_or(0), 2);
	put(out, packed({s.saveInfo, s.saveClock, s.savingLook, s.saveAsked, s.saveWritten, s.profileMark, s.extraSaveAsked,
					 s.clearMark}),
		1);
	put(out, s.section7Mark, 1);
	put(out, packed({s.runningShoes, s.dexGiven, s.dexGenders, s.dexLanguages}), 1);
	put(out, s.options, 2);
	put(out, s.sequenceVolume ? 1 : 0, 1);
	put(out, s.sequenceVolume.value_or(SequenceVolume{}).sequence, 2);
	put(out, s.sequenceVolume.value_or(SequenceVolume{}).volume, 1);
	put(out, packed({s.screensBlank, s.fieldClosed}), 1);
	const ScriptStart start = s.startedAt.value_or(ScriptStart{});
	put(out, packed({s.startedAt.has_value(), start.surfing, start.warped}), 1);
	put(out, start.place.zone, 2);
	put(out, start.place.x, 2);
	put(out, start.place.z, 2);
	put(out, start.place.facing, 1);
	put(out, static_cast<std::uint32_t>(start.y), 4);
	for (const auto *list : {&s.refused.scripts, &s.refused.trainers}) {
		put(out, list->size(), 4);
		for (const std::uint16_t n : *list) {
			put(out, n, 2);
		}
	}
	put(out, s.gift ? 1 : 0, 1);
	put(out, s.gift.value_or(Gift{}).species, 2);
	put(out, s.gift.value_or(Gift{}).level, 1);
	put(out, s.gift.value_or(Gift{}).item, 2);
	put(out, s.gift && s.gift->eggPlace ? 1 : 0, 1);
	put(out, s.gift ? s.gift->eggPlace.value_or(0) : 0, 2);
	put(out, s.giftAdded ? 1 : 0, 1);
	put(out, s.starterScreen ? 1 : 0, 1);
	put(out, s.starterPick ? 1 : 0, 1);
	put(out, s.starterPick.value_or(0), 2);
	put(out, s.whiteOut ? 1 : 0, 1);
	put(out, s.badgesGiven, 1);
	put(out, s.moneyTaken, 4);
	put(out, s.firstClear ? 1 : 0, 1);
	put(out, s.menuAfter ? 1 : 0, 1);
	put(out, s.coins ? 1 : 0, 1);
	put(out, s.coins.value_or(0), 2);
	put(out, s.teamPickScreen ? 1 : 0, 1);
	put(out, s.teamPickScreen.value_or(TeamPickAsk{}).size, 1);
	put(out, s.teamPickScreen.value_or(TeamPickAsk{}).levelCap, 1);
	put(out, s.teamPickScreen.value_or(TeamPickAsk{}).levelFloor, 1);
	put(out, std::to_underlying(s.teamPickScreen.value_or(TeamPickAsk{}).rule), 1);
	put(out, s.teamPick ? 1 : 0, 1);
	put(out, s.teamPick.value_or(std::vector<std::uint8_t>{}).size(), 1);
	for (const std::uint8_t slot : s.teamPick.value_or(std::vector<std::uint8_t>{})) {
		put(out, slot, 1);
	}
	put(out, s.geonet ? 1 : 0, 1);
	if (s.geonet) {
		put(out, s.geonet->country, 1);
		put(out, s.geonet->region, 1);
		for (const std::uint8_t b : s.geonet->marks) {
			put(out, b, 1);
		}
	}
	put(out, s.lighthouseView ? 1 : 0, 1);
	if (s.lighthouseView) {
		put(out, s.lighthouseView->x, 2);
		put(out, s.lighthouseView->z, 2);
		put(out, s.lighthouseView->keyTaken ? 1 : 0, 1);
	}
	put(out, s.legend ? 1 : 0, 1);
	if (s.legend) {
		saveLegend(out, *s.legend);
	}
	saveInterview(out, s);
}

Result<void> loadScreens(Reader &r, ScriptState &s) {
	const auto fading = r.get(1), in = r.get(1), white = r.get(1);
	Fade fade{in == 1, white == 1, static_cast<std::uint16_t>(r.get(2)), static_cast<std::uint16_t>(r.get(2)),
			  static_cast<std::uint32_t>(r.get(4))};
	if (fading > 1 || in > 1 || white > 1 || fade.steps == 0 || fade.stepFrames == 0 ||
		fade.elapsed > fadeFrames(fade) || (fading == 0 && fade != Fade{})) {
		return fail("the script state has a bad screen fade");
	}
	if (fading == 1) {
		s.fade = fade;
	}
	const auto heal = r.get(1);
	s.tvSlot = static_cast<std::uint16_t>(r.get(2));
	for (std::uint8_t &item : s.tvShown) {
		item = static_cast<std::uint8_t>(r.get(1));
	}
	const auto watched = r.get(1);
	s.mainDraws = static_cast<std::uint8_t>(r.get(1));
	if (watched > 1 || s.mainDraws > kMainDraws) {
		return fail("the script state has a bad TV slot or MT draw count");
	}
	s.tvWatched = watched == 1;
	s.cures = static_cast<std::uint8_t>(r.get(1));
	s.poisonSteps = static_cast<std::uint16_t>(r.get(2));
	if (s.poisonSteps > kPoisonStepsTop) {
		return fail("the script state has a poison step count past its top");
	}
	s.playerChanges = static_cast<std::uint16_t>(r.get(2));
	const auto handing = r.get(1), machine = r.get(1), balls = r.get(1), healing = r.get(2);
	if (heal > 1 || handing > 1 || machine > 1 || (machine == 0 && (balls != 0 || healing != 0)) ||
		(machine == 1 && healing >= healMachineFrames(static_cast<std::uint8_t>(balls)))) {
		return fail("the script state has a bad request to the party or the player");
	}
	s.heal = heal == 1;
	s.handingOver = handing == 1;
	if (machine == 1) {
		s.healMachine = HealMachine{static_cast<std::uint8_t>(balls), static_cast<std::uint16_t>(healing)};
	}
	for (std::uint32_t &left : s.playing) {
		left = static_cast<std::uint32_t>(r.get(4));
	}
	s.soundCycles = static_cast<std::uint32_t>(r.get(4));
	s.jingleWait = static_cast<std::uint8_t>(r.get(1));
	const auto paused = r.get(1);
	if (paused > 1) {
		return fail("the script state has a bad music pause");
	}
	s.musicPaused = paused == 1;
	const auto stopped = r.get(1);
	if (stopped > 1) {
		return fail("the script state has a bad music stop");
	}
	s.musicStopped = stopped == 1;
	const auto ownMusic = r.get(1);
	const auto sequence = static_cast<std::uint16_t>(r.get(2));
	if (ownMusic > 1 || (ownMusic == 0 && sequence != 0)) {
		return fail("the script state has a bad music of its own");
	}
	if (ownMusic == 1) {
		s.music = sequence;
	}
	const auto over = r.get(1);
	const auto overSequence = static_cast<std::uint16_t>(r.get(2));
	if (over > 1 || (over == 0 && overSequence != 0)) {
		return fail("the script state has a bad music over the field's");
	}
	if (over == 1) {
		s.musicOver = overSequence;
	}
	s.heldMusic = static_cast<std::uint16_t>(r.get(2));
	if (const auto slope = r.get(1); slope > 1) {
		return fail("the script state has a bad slope ride");
	} else {
		s.slopeRide = slope == 1;
	}
	const auto mark = r.get(1);
	if (mark > 1) {
		return fail("the script state has a bad section 12 mark");
	}
	s.section12Mark = mark == 1;
	for (auto *bits : {&s.frontierClears.records, &s.frontierClears.ones}) {
		for (std::uint8_t &cleared : *bits) {
			cleared = static_cast<std::uint8_t>(r.get(1));
		}
	}
	for (std::uint8_t *bits : {&s.frontierClears.factory, &s.frontierClears.factorySet, &s.frontierClears.hall,
							   &s.frontierClears.castle, &s.frontierClears.castleSet,
							   &s.frontierClears.castleVisited, &s.frontierClears.arcade, &s.frontierClears.arcadeSet}) {
		*bits = static_cast<std::uint8_t>(r.get(1));
	}
	for (std::optional<std::uint16_t> &v : s.frontierClears.values) {
		const auto kept = r.get(1), value = r.get(2);
		if (kept > 1) {
			return fail("the script state has a bad Battle Frontier record");
		}
		v = kept == 1 ? std::optional<std::uint16_t>(static_cast<std::uint16_t>(value)) : std::nullopt;
	}
	if (s.frontierClears.records.back() >> (kFrontierRecordIds % 8) != 0 ||
		s.frontierClears.ones.back() >> (kFrontierRecordIds % 8) != 0) {
		return fail("the script state clears a Battle Frontier record past the last");
	}
	const auto lift = r.get(1), raised = r.get(1);
	if (lift > 1 || raised > 1) {
		return fail("the script state has a bad lift");
	}
	s.lift = lift == 1;
	s.raise = raised == 1;
	const auto shows = r.get(1);
	if (shows > kGroundShows) {
		return fail("the script state asks too much of the people with no ground");
	}
	s.groundShows.clear();
	for (std::uint64_t i = 0; i < shows; ++i) {
		const auto g = r.get(1);
		if (g > static_cast<std::uint8_t>(kLastGroundShow)) {
			return fail("the script state has a bad show of the people with no ground");
		}
		s.groundShows.push_back(static_cast<GroundShow>(g));
	}
	getJournal(r, s.journal);
	s.mapWins = static_cast<std::uint8_t>(r.get(1));
	s.martBought = static_cast<std::uint8_t>(r.get(1));
	s.martSold = static_cast<std::uint8_t>(r.get(1));
	for (std::uint8_t &k : s.kindBytes) {
		k = static_cast<std::uint8_t>(r.get(1));
	}
	for (auto *group : {&s.group1, &s.group2}) {
		for (Record &e : *group) {
			e.kind = static_cast<std::uint8_t>(r.get(1));
			e.count = static_cast<std::uint8_t>(r.get(1));
			for (std::uint8_t &d : e.date) {
				d = static_cast<std::uint8_t>(r.get(1));
			}
			e.value = static_cast<std::uint16_t>(r.get(2));
			e.place = static_cast<std::uint8_t>(r.get(1));
			e.gender = static_cast<std::uint8_t>(r.get(1));
			e.language = static_cast<std::uint8_t>(r.get(1));
			e.version = static_cast<std::uint8_t>(r.get(1));
			for (std::uint16_t &c : e.name) {
				c = static_cast<std::uint16_t>(r.get(2));
			}
			e.answer = static_cast<std::uint16_t>(r.get(2));
		}
	}
	s.musicVolume.from = static_cast<std::uint8_t>(r.get(1));
	s.musicVolume.to = static_cast<std::uint8_t>(r.get(1));
	s.musicVolume.ticks = static_cast<std::uint16_t>(r.get(2));
	s.musicVolume.left = static_cast<std::uint16_t>(r.get(2));
	const auto tick = r.get(1);
	if (s.musicVolume.from > fullVolume || s.musicVolume.to > fullVolume || s.musicVolume.left > s.musicVolume.ticks ||
		tick > 1) {
		return fail("the script state has a bad volume fade");
	}
	s.soundTick = tick == 1;
	s.musicStarts = static_cast<std::uint8_t>(r.get(1));
	const auto fieldVolume = r.get(1);
	if (fieldVolume > fullVolume) {
		return fail("the script state has a bad field music volume");
	}
	s.fieldVolume = static_cast<std::uint8_t>(fieldVolume);
	const auto slotted = r.get(1);
	std::array<std::uint8_t, kSpecialSlotSize> slot{};
	for (std::uint8_t &byte : slot) {
		byte = static_cast<std::uint8_t>(r.get(1));
	}
	if (slotted > 1 || (slotted == 0 && slot != std::array<std::uint8_t, kSpecialSlotSize>{})) {
		return fail("the script state has a bad special slot");
	}
	if (slotted == 1) {
		s.specialSlot = slot;
	}
	const auto warpMoves = r.get(4);
	if (warpMoves > kMostSounds) {
		return fail(std::format("the script state has {} warp moves", warpMoves));
	}
	for (std::uint64_t i = 0; i < warpMoves && !r.past; ++i) {
		WarpMove w;
		w.index = static_cast<std::uint16_t>(r.get(2));
		w.x = static_cast<std::uint16_t>(r.get(2));
		w.z = static_cast<std::uint16_t>(r.get(2));
		s.warpMoves.push_back(w);
	}
	const auto doors = r.get(4);
	if (doors > kMostDoors) {
		return fail(std::format("the script state has {} doors", doors));
	}
	for (std::uint64_t i = 0; i < doors && !r.past; ++i) {
		Door d;
		d.tag = static_cast<std::uint8_t>(r.get(1));
		d.x = static_cast<std::uint16_t>(r.get(2));
		d.z = static_cast<std::uint16_t>(r.get(2));
		d.model = static_cast<std::uint16_t>(r.get(2));
		d.animation = static_cast<std::uint8_t>(r.get(1));
		d.elapsed = static_cast<std::uint16_t>(r.get(2));
		if (d.tag == 0 || (d.animation > 1 && d.animation != kDoorStill) || d.elapsed > doorFrames(d.model, d.animation)) {
			return fail("the script state has a bad door");
		}
		s.doors.push_back(d);
	}
	const auto replied = r.get(1);
	const auto reply = static_cast<std::uint16_t>(r.get(2));
	if (replied > 1 || (replied == 0 && reply != 0)) {
		return fail("the script state has a bad reply word");
	}
	if (replied == 1) {
		s.reply = reply;
	}
	const auto marks = r.get(1);
	if (!unpack(marks, {&s.saveInfo, &s.saveClock, &s.savingLook, &s.saveAsked, &s.saveWritten, &s.profileMark,
						&s.extraSaveAsked, &s.clearMark})) {
		return fail("the script state has bad save marks");
	}
	s.section7Mark = static_cast<std::uint8_t>(r.get(1));
	const auto shoes = r.get(1);
	s.options = static_cast<std::uint16_t>(r.get(2));
	const auto asked = r.get(1);
	const SequenceVolume volume{static_cast<std::uint16_t>(r.get(2)), static_cast<std::uint8_t>(r.get(1))};
	if (!unpack(shoes, {&s.runningShoes, &s.dexGiven, &s.dexGenders, &s.dexLanguages}) || asked > 1 || volume.volume > kMaxSequenceVolume || (asked == 0 && volume != SequenceVolume{})) {
		return fail("the script state has bad running shoes or a bad volume");
	}
	if (asked == 1) {
		s.sequenceVolume = volume;
	}
	if (!unpack(r.get(1), {&s.screensBlank, &s.fieldClosed})) {
		return fail("the script state has a bad blank screen or closed field mark");
	}
	ScriptStart start;
	bool started = false;
	const bool marked = unpack(r.get(1), {&started, &start.surfing, &start.warped});
	start.place.zone = static_cast<std::uint16_t>(r.get(2));
	start.place.x = static_cast<std::uint16_t>(r.get(2));
	start.place.z = static_cast<std::uint16_t>(r.get(2));
	start.place.facing = static_cast<std::uint8_t>(r.get(1));
	start.y = static_cast<std::int32_t>(r.get(4));
	if (!marked || start.place.facing >= kFacings || (!started && start != ScriptStart{})) {
		return fail("the script state has a bad start place");
	}
	if (started) {
		s.startedAt = start;
	}
	for (auto *list : {&s.refused.scripts, &s.refused.trainers}) {
		const auto count = r.get(4);
		if (count > kMostSounds) {
			return fail(std::format("the script state has {} refused scripts or trainers", count));
		}
		for (std::uint64_t i = 0; i < count && !r.past; ++i) {
			list->push_back(static_cast<std::uint16_t>(r.get(2)));
		}
	}
	const auto giving = r.get(1);
	Gift gift;
	gift.species = static_cast<std::uint16_t>(r.get(2));
	gift.level = static_cast<std::uint8_t>(r.get(1));
	gift.item = static_cast<std::uint16_t>(r.get(2));
	const auto egg = r.get(1);
	const auto eggPlace = static_cast<std::uint16_t>(r.get(2));
	if (egg == 1) {
		gift.eggPlace = eggPlace;
	}
	const auto added = r.get(1);
	if (giving > 1 || added > 1 || egg > 1 || (egg == 0 && eggPlace != 0) || (giving == 0 && gift != Gift{})) {
		return fail("the script state has a bad gift");
	}
	if (giving == 1) {
		s.gift = gift;
	}
	s.giftAdded = added == 1;
	const auto screen = r.get(1), picked = r.get(1);
	const auto pick = static_cast<std::uint16_t>(r.get(2));
	if (screen > 1 || picked > 1 || (picked == 0 && pick != 0) ||
		(picked == 1 && std::ranges::find(kStarters, pick) == kStarters.end())) {
		return fail("the script state has a bad starter screen");
	}
	s.starterScreen = screen == 1;
	if (picked == 1) {
		s.starterPick = pick;
	}
	const auto whiteOut = r.get(1);
	if (whiteOut > 1) {
		return fail("the script state has a bad white-out");
	}
	s.whiteOut = whiteOut == 1;
	s.badgesGiven = static_cast<std::uint8_t>(r.get(1));
	s.moneyTaken = static_cast<std::uint32_t>(r.get(4));
	if (const auto first = r.get(1); first > 1) {
		return fail("the script state has a bad first clear");
	} else {
		s.firstClear = first == 1;
	}
	if (const auto after = r.get(1); after > 1) {
		return fail("the script state has a bad menu after");
	} else {
		s.menuAfter = after == 1;
	}
	if (const auto has = r.get(1), coins = r.get(2); has > 1) {
		return fail("the script state has bad coins");
	} else if (has == 1) {
		s.coins = static_cast<std::uint16_t>(coins);
	}
	const auto teamAsked = r.get(1), teamSize = r.get(1), cap = r.get(1), floor = r.get(1), rule = r.get(1);
	const auto teamPicked = r.get(1), count = r.get(1);
	if (teamAsked > 1 || rule > std::to_underlying(TeamRule::Facility) || teamSize > kPartySize || teamPicked > 1 || count > kPartySize) {
		return fail("the script state has a bad team pick");
	}
	if (teamAsked == 1) {
		s.teamPickScreen = TeamPickAsk{static_cast<std::uint8_t>(teamSize), static_cast<std::uint8_t>(cap),
									   static_cast<std::uint8_t>(floor), static_cast<TeamRule>(rule)};
	}
	std::vector<std::uint8_t> slots;
	for (std::uint64_t i = 0; i < count && !r.past; ++i) {
		slots.push_back(static_cast<std::uint8_t>(r.get(1)));
	}
	if (std::ranges::any_of(slots, [](std::uint8_t member) { return member >= kPartySize; })) {
		return fail("the script state has a bad team pick");
	}
	if (teamPicked == 1) {
		s.teamPick = std::move(slots);
	}
	const auto geonet = r.get(1);
	if (geonet > 1) {
		return fail("the script state has a bad Geonet record");
	}
	if (geonet == 1) {
		GeonetRecord g;
		g.country = static_cast<std::uint8_t>(r.get(1));
		g.region = static_cast<std::uint8_t>(r.get(1));
		for (std::uint8_t &b : g.marks) {
			b = static_cast<std::uint8_t>(r.get(1));
		}
		s.geonet = std::move(g);
	}
	const auto viewing = r.get(1);
	if (viewing == 1) {
		LighthouseView v{static_cast<std::uint16_t>(r.get(2)), static_cast<std::uint16_t>(r.get(2))};
		const auto taken = r.get(1);
		if (taken > 1) {
			return fail("the script state has a bad lighthouse view");
		}
		v.keyTaken = taken == 1;
		s.lighthouseView = v;
	} else if (viewing != 0) {
		return fail("the script state has a bad lighthouse view");
	}
	const auto legend = r.get(1);
	if (legend > 1) {
		return fail("the script state has a bad mark for 763's scene");
	}
	if (legend == 1) {
		auto run = loadLegend(r);
		if (!run) {
			return std::unexpected(run.error());
		}
		s.legend = *run;
	}
	return loadInterview(r, s);
}

}  // namespace pt::script::state_parts

namespace pt::script {

void dropScripts(ScriptState &s) {
	const ScriptState none;
	s.contexts.clear();
	s.calling = false;
	s.moving = s.moving > s.moves.size() ? static_cast<std::uint8_t>(s.moving - s.moves.size()) : 0;
	s.moves.clear();  // those the field has taken play to their end
	s.startedAt.reset();
	s.sightings = {};
	s.battle.reset();
	s.warpTo.reset();
	// What holds the player and the people, and the pictures of the player's.
	s.held = s.turnToPlayer = s.fieldNote = false;
	s.cutIn.reset();
	s.mount.reset();
	s.surfAsked = s.climbAsked = s.waterfallAsked = false;
	s.savingLook = s.contestOutfit = false;
	if (s.standIn) {
		s.standIn = false;
		s.standIns.push_back({});
	}
	// Boxes and menus.
	s.message.reset();
	s.windowOpen = false;
	s.menu.reset();
	s.choice.reset();
	s.board.reset();
	s.floorBox.reset();
	s.moneyBox.reset();
	s.coinBox.reset();
	s.pointsBox.reset();
	s.tutorCosts.reset();
	s.picture.reset();
	s.saveInfo = s.saveClock = s.saveAsked = false;
	// Screens over the field, and what ran in them.
	s.screen.reset();
	s.lighthouseView.reset();
	s.legend.reset();
	s.interview.reset();
	s.frontier.reset();
	s.shop.reset();
	s.goodsShop.reset();
	s.recordsScreen.reset();
	s.frontierRecord.reset();
	s.towerRecord.reset();
	s.starterScreen = s.partyScreen = false;
	s.contestPick.reset();
	s.teamPickScreen.reset();
	s.summaryShown.reset();
	s.naming.reset();
	s.trade.reset();
	s.tradeDemo.reset();
	s.cardPrizes.reset();
	s.contest.reset();
	// The picture back: 188's fade, 337's blank screens and 504's closed map.
	s.fade.reset();
	s.screensBlank = s.fieldClosed = false;
	s.screenEffect.reset();
	// The field's music as if no script had touched it.
	s.musicPaused = false;
	s.jingleWait = 0;
	s.musicVolume = none.musicVolume;
	s.fieldVolume = none.fieldVolume;
	if (s.musicStopped || s.music || s.musicOver) {
		zoneMusicStarts(s);
	}
}

Result<void> geonetClosed(ScriptState &s, std::optional<std::pair<std::uint8_t, std::uint8_t>> registered) {
	if (s.screen != Screen::Geonet) {
		return state_parts::fail("517's Geonet is not open");
	}
	if (registered) {
		const auto [country, region] = *registered;
		const std::size_t at = (std::size_t{country} - 1) * kGeonetCountryMarks + region / kGeonetMarksPerByte;
		if (!s.geonet || country == 0 || region >= kGeonetCountryMarks * kGeonetMarksPerByte ||
			at >= s.geonet->marks.size()) {
			return state_parts::fail(std::format("Geonet registers no country {}, region {}", country, region));
		}
		s.geonet->country = country;
		s.geonet->region = region;
		const auto shift = static_cast<unsigned>(region % kGeonetMarksPerByte * kGeonetMarkBits);
		std::uint8_t &mark = s.geonet->marks[at];
		mark = static_cast<std::uint8_t>((mark & ~(kGeonetMarkMask << shift)) | (kGeonetRegistered << shift));
	}
	s.screen.reset();
	return {};
}

Result<void> teamPicked(ScriptState &s, std::optional<std::vector<std::uint8_t>> slots) {
	if (!s.teamPickScreen) {
		return state_parts::fail("no team pick is open");
	}
	if (slots) {
		std::vector<std::uint8_t> sorted = *slots;
		std::ranges::sort(sorted);
		if (slots->size() != s.teamPickScreen->size || std::ranges::adjacent_find(sorted) != sorted.end() ||
			std::ranges::any_of(sorted, [](std::uint8_t slot) { return slot >= kPartySize; })) {
			return state_parts::fail(std::format("a team pick is {} distinct party slots", s.teamPickScreen->size));
		}
	}
	s.teamPick = std::move(slots).value_or(std::vector<std::uint8_t>{});
	s.teamPickScreen.reset();
	return {};
}

}  // namespace pt::script
