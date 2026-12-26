#include "script/state_parts.h"

#include <algorithm>
#include <format>
#include <utility>

#include "formats/sound.h"
#include "script/movement.h"
#include "script/sail.h"
#include "script/tram.h"

namespace pt::script::state_parts {

void saveRecords(std::vector<std::uint8_t> &out, const ScriptState &s) {
	put(out, s.recordsScreen ? 1 : 0, 1);
	put(out, s.recordsScreen.value_or(0), 1);
	put(out, s.frontierRecord ? 1 : 0, 1);
	put(out, s.frontierRecord ? s.frontierRecord->rules : 0, 1);
	put(out, s.frontierRecord ? s.frontierRecord->facility : 0, 1);
	put(out, s.frontierRecord ? s.frontierRecord->third : 0, 2);
	put(out, s.towerRecord ? 1 : 0, 1);
	put(out, s.towerRecord ? s.towerRecord->a : 0, 2);
	put(out, s.towerRecord ? s.towerRecord->b : 0, 2);
	put(out, s.tramStop ? 1 : 0, 1);
	put(out, s.tramStop.value_or(0), 1);
	put(out, s.tramRide ? 1 : 0, 1);
	put(out, s.tramRide ? s.tramRide->from : 0, 1);
	put(out, s.tramRide ? s.tramRide->to : 0, 1);
	put(out, s.tramRide && s.tramRide->aboard ? 1 : 0, 1);
	put(out, s.tramRide ? s.tramRide->elapsed : 0, 2);
	put(out, s.sail ? 1 : 0, 1);
	put(out, s.sail ? s.sail->kind : 0, 1);
	put(out, s.sail ? s.sail->facing : 0, 1);
	put(out, s.sail ? s.sail->zone : 0, 2);
	put(out, s.sail ? s.sail->x : 0, 2);
	put(out, s.sail ? s.sail->z : 0, 2);
	put(out, s.sail ? s.sail->elapsed : 0, 2);
	put(out, s.walkways ? 1 : 0, 1);
	put(out, s.walkways ? s.walkways->room : 0, 1);
	put(out, s.walkways ? s.walkways->rotation : 0, 1);
	const bool turning = s.walkways && s.walkways->turn;
	put(out, turning ? 1 : 0, 1);
	put(out, turning ? s.walkways->turn->kind : 0, 1);
	put(out, turning ? s.walkways->turn->elapsed : 0, 2);
	put(out, s.giratinaForms ? 1 : 0, 1);
	put(out, s.giratinaForms ? static_cast<std::uint8_t>(*s.giratinaForms) : 0, 1);
	put(out, s.deoxysForm ? 1 : 0, 1);
	put(out, s.deoxysForm.value_or(0), 1);
	put(out, s.listedPeople.size(), 1);
	for (const ListedPerson &p : s.listedPeople) {
		put(out, p.id, 2);
		put(out, p.remove ? 1 : 0, 1);
	}
	put(out, s.peopleShown.size(), 1);
	for (const PersonShown &p : s.peopleShown) {
		put(out, p.id, 2);
		put(out, p.shown ? 1 : 0, 1);
	}
	put(out, s.blink ? 1 : 0, 1);
	put(out, s.blink ? s.blink->person : 0, 2);
	put(out, s.blink ? s.blink->phaseFrames : 0, 2);
	put(out, s.blink ? s.blink->phasesLeft : 0, 2);
	put(out, s.blink && s.blink->hidden ? 1 : 0, 1);
	put(out, s.escapePoint ? 1 : 0, 1);
	put(out, s.escapePoint ? s.escapePoint->zone : 0, 2);
	put(out, s.escapePoint ? s.escapePoint->x : 0, 2);
	put(out, s.escapePoint ? s.escapePoint->z : 0, 2);
	put(out, s.roamersStarted.size(), 1);
	for (const std::uint8_t roamer : s.roamersStarted) {
		put(out, roamer, 1);
	}
	put(out, s.soundsStopped.size(), 4);
	for (const std::uint16_t v : s.soundsStopped) {
		put(out, v, 2);
	}
	put(out, s.berriesPlanted.size(), 1);
	for (const std::uint8_t berry : s.berriesPlanted) {
		put(out, berry, 1);
	}
	put(out, s.mulchLaid ? 1 : 0, 1);
	put(out, s.mulchLaid.value_or(0), 1);
	put(out, s.berriesPicked ? 1 : 0, 1);
	const Watering can = s.watering.value_or(Watering{});
	put(out, s.watering ? 1 : 0, 1);
	put(out, std::to_underlying(can.phase), 1);
	put(out, can.frame, 2);
	put(out, can.round, 1);
	put(out, can.row, 1);
	put(out, s.giftWord ? 1 : 0, 1);
	put(out, s.giftWord.value_or(0), 2);
	put(out, s.poffinsMade.size(), 1);
	for (const Poffin &p : s.poffinsMade) {
		for (const std::uint8_t v : p) {
			put(out, v, 1);
		}
	}
	put(out, s.screen ? static_cast<std::uint8_t>(*s.screen) : 0, 1);
	put(out, s.screenVariable, 2);
	put(out, s.screenWords[0], 2);
	put(out, s.screenWords[1], 2);
	put(out, s.screenFrames, 2);
	put(out, s.propRounds ? 1 : 0, 1);
	put(out, s.propRounds ? s.propRounds->elapsed : 0, 2);
	put(out, s.propRounds && s.propRounds->parked ? 1 : 0, 1);
	put(out, s.propRounds && s.propRounds->zone ? 1 : 0, 1);
	put(out, s.propRounds ? s.propRounds->zone.value_or(0) : 0, 2);
	put(out, s.mysteryGiftGiven ? 1 : 0, 1);
	put(out, s.swarmsStarted ? 1 : 0, 1);
	put(out, s.dayNumber ? 1 : 0, 1);
	put(out, s.dayNumber.value_or(0), 4);
	for (const std::uint16_t pick : s.gardenPicks) {
		put(out, pick, 2);
	}
	put(out, s.honey.last, 1);
	for (const formats::HoneyTree &t : s.honey.trees) {
		put(out, static_cast<std::uint32_t>(t.minutes), 4);
		for (const std::uint8_t v : {t.slot, t.list, t.group, t.shake}) {
			put(out, v, 1);
		}
	}
	put(out, s.stillTree ? 1 : 0, 1);
	put(out, s.stillTree.value_or(0), 1);
	put(out, s.returnPoint ? 1 : 0, 1);
	const ReturnPoint point = s.returnPoint.value_or(ReturnPoint{});
	for (const std::uint16_t v : {point.zone, point.warp, point.x, point.z, point.facing}) {
		put(out, v, 2);
	}
	const FloorBox floor = s.floorBox.value_or(FloorBox{});
	put(out, s.floorBox ? 1 : 0, 1);
	put(out, floor.x, 1);
	put(out, floor.y, 1);
	put(out, floor.variable, 2);
	put(out, floor.value, 2);
	put(out, s.orbsBack ? (*s.orbsBack ? 2 : 1) : 0, 1);
	const DayCareAsk ask = s.dayCareAsk.value_or(DayCareAsk{});
	put(out, s.dayCareAsk ? 1 : 0, 1);
	put(out, static_cast<std::uint8_t>(ask.action), 1);
	put(out, ask.index, 2);
	put(out, ask.variable, 2);
	put(out, s.summaryShown ? 1 : 0, 1);
	put(out, s.summaryShown.value_or(0), 1);
}

Result<void> loadRecords(Reader &r, ScriptState &s) {
	const auto recordsOpen = r.get(1), recordScreen = r.get(1);
	if (recordsOpen > 1 || recordScreen >= kRecordScreens) {
		return fail("the script state has a bad records screen");
	}
	if (recordsOpen == 1) {
		s.recordsScreen = static_cast<std::uint8_t>(recordScreen);
	}
	const auto frontierOpen = r.get(1), rules = r.get(1), facility = r.get(1), third = r.get(2);
	if (frontierOpen > 1) {
		return fail("the script state has a bad Battle Frontier record screen");
	}
	if (frontierOpen == 1) {
		s.frontierRecord = FrontierRecord{static_cast<std::uint8_t>(rules), static_cast<std::uint8_t>(facility),
										  static_cast<std::uint16_t>(third)};
	}
	const auto towerOpen = r.get(1), towerA = r.get(2), towerB = r.get(2);
	if (towerOpen > 1) {
		return fail("the script state has a bad Battle Tower record screen");
	}
	if (towerOpen == 1) {
		s.towerRecord = TowerRecord{static_cast<std::uint16_t>(towerA), static_cast<std::uint16_t>(towerB)};
	}
	const auto trammed = r.get(1), tramStop = r.get(1);
	if (trammed > 1 || tramStop >= kTramStops) {
		return fail("the script state has a bad tram stop");
	}
	if (trammed == 1) {
		s.tramStop = static_cast<std::uint8_t>(tramStop);
	}
	const auto riding = r.get(1), rideFrom = r.get(1), rideTo = r.get(1), aboard = r.get(1), rideElapsed = r.get(2);
	if (riding > 1 || rideFrom >= kTramStops || rideTo >= kTramStops || aboard > 1) {
		return fail("the script state has a bad tram ride");
	}
	if (riding == 1) {
		s.tramRide = TramRide{static_cast<std::uint8_t>(rideFrom), static_cast<std::uint8_t>(rideTo), aboard == 1,
							  static_cast<std::uint16_t>(rideElapsed)};
		if (rideFrom == rideTo || rideElapsed >= tramRideFrames(*s.tramRide)) {
			return fail("the script state has a bad tram ride");
		}
	}
	const auto sailing = r.get(1), sailKind = r.get(1), sailFacing = r.get(1);
	const auto sailZone = r.get(2), sailX = r.get(2), sailZ = r.get(2), sailElapsed = r.get(2);
	if (sailing > 1 || sailKind >= kSailKinds || sailFacing >= kFacings ||
		sailElapsed >= sailFrames(static_cast<std::uint8_t>(sailKind))) {
		return fail("the script state has a bad trip");
	}
	if (sailing == 1) {
		s.sail = Sail{static_cast<std::uint8_t>(sailKind), static_cast<std::uint8_t>(sailFacing),
					  static_cast<std::uint16_t>(sailZone), static_cast<std::uint16_t>(sailX), static_cast<std::uint16_t>(sailZ),
					  static_cast<std::uint16_t>(sailElapsed)};
	}
	const auto walked = r.get(1), walkwayRoom = r.get(1), rotation = r.get(1);
	const auto walkwaysTurning = r.get(1), turnKind = r.get(1), turnElapsed = r.get(2);
	if (walked > 1 || walkwayRoom >= kWalkwayRooms || rotation >= kRotations || walkwaysTurning > 1 ||
		(walkwaysTurning == 1 && (walked == 0 || turnKind >= kWalkwayTurns ||
						  turnElapsed >= walkwayTurnFrames(static_cast<std::uint8_t>(turnKind))))) {
		return fail("the script state has bad walkways");
	}
	if (walked == 1) {
		s.walkways = Walkways{static_cast<std::uint8_t>(walkwayRoom), static_cast<std::uint8_t>(rotation)};
		if (walkwaysTurning == 1) {
			s.walkways->turn = WalkwayTurn{static_cast<std::uint8_t>(turnKind), static_cast<std::uint16_t>(turnElapsed)};
		}
	}
	const auto formsAsked = r.get(1), forms = r.get(1);
	if (formsAsked > 1 || forms > kLastGiratinaForms) {
		return fail("the script state has a bad Giratina form request");
	}
	if (formsAsked == 1) {
		s.giratinaForms = static_cast<GiratinaForms>(forms);
	}
	const auto deoxysAsked = r.get(1), deoxysForm = r.get(1);
	if (deoxysAsked > 1 || deoxysForm >= kDeoxysForms) {
		return fail("the script state has a bad Deoxys form request");
	}
	if (deoxysAsked == 1) {
		s.deoxysForm = static_cast<std::uint8_t>(deoxysForm);
	}
	const auto listed = r.get(1);
	if (listed > kListedPeople) {
		return fail(std::format("the script state has {} listed people to change", listed));
	}
	for (std::uint64_t i = 0; i < listed && !r.past; ++i) {
		const auto id = static_cast<std::uint16_t>(r.get(2));
		const auto remove = r.get(1);
		if (remove > 1) {
			return fail("the script state has a bad listed person");
		}
		s.listedPeople.push_back(ListedPerson{id, remove == 1});
	}
	const auto shownCount = r.get(1);
	if (shownCount > kPeopleShown) {
		return fail(std::format("the script state has {} people to show or hide", shownCount));
	}
	for (std::uint64_t i = 0; i < shownCount && !r.past; ++i) {
		const auto id = static_cast<std::uint16_t>(r.get(2));
		const auto isShown = r.get(1);
		if (isShown > 1) {
			return fail("the script state has a bad person to show or hide");
		}
		s.peopleShown.push_back(PersonShown{id, isShown == 1});
	}
	const auto blinking = r.get(1), blinkPerson = r.get(2), phaseFrames = r.get(2), phasesLeft = r.get(2);
	const auto blinkHidden = r.get(1);
	if (blinking > 1 || blinkHidden > 1) {
		return fail("the script state has a bad blinking person");
	}
	if (blinking == 1) {
		s.blink = Blink{static_cast<std::uint16_t>(blinkPerson), static_cast<std::uint16_t>(phaseFrames),
						static_cast<std::uint16_t>(phasesLeft), blinkHidden == 1};
	}
	const auto escapeAsked = r.get(1);
	const auto escapeZone = r.get(2), escapeX = r.get(2), escapeZ = r.get(2);
	if (escapeAsked > 1) {
		return fail("the script state has a bad escape point");
	}
	if (escapeAsked == 1) {
		s.escapePoint = EscapePoint{static_cast<std::uint16_t>(escapeZone), static_cast<std::uint16_t>(escapeX),
									static_cast<std::uint16_t>(escapeZ)};
	}
	const auto roamers = r.get(1);
	if (roamers > kRoamers) {
		return fail(std::format("the script state has {} roaming Pokémon to start", roamers));
	}
	for (std::uint64_t i = 0; i < roamers && !r.past; ++i) {
		const auto roamer = r.get(1);
		if (roamer >= kRoamers) {
			return fail("the script state has a bad roaming Pokémon to start");
		}
		s.roamersStarted.push_back(static_cast<std::uint8_t>(roamer));
	}
	const auto soundsStopped = r.get(4);
	if (soundsStopped > kMostSounds) {
		return fail(std::format("the script state has {} sounds to stop", soundsStopped));
	}
	for (std::uint64_t i = 0; i < soundsStopped && !r.past; ++i) {
		s.soundsStopped.push_back(static_cast<std::uint16_t>(r.get(2)));
	}
	const auto berries = r.get(1);
	if (berries > kBerries) {
		return fail(std::format("the script state has {} berries to plant", berries));
	}
	for (std::uint64_t i = 0; i < berries && !r.past; ++i) {
		const auto berry = r.get(1);
		if (berry == 0 || berry > kBerries) {
			return fail("the script state has a bad berry to plant");
		}
		s.berriesPlanted.push_back(static_cast<std::uint8_t>(berry));
	}
	const auto laid = r.get(1), mulch = r.get(1), picked = r.get(1);
	if (laid > 1 || mulch > kMulches || (laid == 0 && mulch != 0) || picked > 1) {
		return fail("the script state has a bad berry tree change");
	}
	if (laid == 1) {
		s.mulchLaid = static_cast<std::uint8_t>(mulch);
	}
	s.berriesPicked = picked == 1;
	const auto watering = r.get(1), phase = r.get(1), canFrame = r.get(2), round = r.get(1), row = r.get(1);
	constexpr std::array<std::uint16_t, 4> kPhaseFrames{kWateringOpens, kWateringIdle, kWateringStep, 1};
	constexpr std::uint8_t kRows = 4;  // the facings
	if (watering > 1 || phase >= kPhaseFrames.size() || canFrame > kPhaseFrames[phase] || round >= kWateringRound ||
		row >= kRows || (watering == 0 && (phase | canFrame | round | row) != 0)) {
		return fail("the script state has a bad watering can");
	}
	if (watering == 1) {
		s.watering = Watering{static_cast<WateringPhase>(phase), static_cast<std::uint16_t>(canFrame),
							  static_cast<std::uint8_t>(round), static_cast<std::uint8_t>(row)};
	}
	const auto worded = r.get(1), word = r.get(2);
	if (worded > 1 || (worded == 0 && word != 0)) {
		return fail("the script state has a bad word for section 14");
	}
	if (worded == 1) {
		s.giftWord = static_cast<std::uint16_t>(word);
	}
	const auto made = r.get(1);
	if (made > kPoffinSlots) {
		return fail(std::format("the script state has {} Poffins made", made));
	}
	for (std::uint64_t i = 0; i < made && !r.past; ++i) {
		Poffin &p = s.poffinsMade.emplace_back();
		for (std::uint8_t &v : p) {
			v = static_cast<std::uint8_t>(r.get(1));
		}
	}
	if (const auto opened = r.get(1); opened > static_cast<std::uint8_t>(kLastScreen)) {
		return fail("the script state has a bad screen open");
	} else if (opened != 0) {
		s.screen = static_cast<Screen>(opened);
	}
	s.screenVariable = static_cast<std::uint16_t>(r.get(2));
	for (std::uint16_t &v : s.screenWords) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	s.screenFrames = static_cast<std::uint16_t>(r.get(2));
	{
		const auto rounds = r.get(1);
		const auto elapsed = static_cast<std::uint16_t>(r.get(2));
		const auto parked = r.get(1);
		const auto zoned = r.get(1);
		const auto zone = static_cast<std::uint16_t>(r.get(2));
		if (rounds > 1 || parked > 1 || zoned > 1 || (zoned == 0 && zone != 0) ||
			(rounds == 0 && (elapsed != 0 || parked != 0 || zoned != 0))) {
			return fail("the script state has a bad prop animation of 606");
		}
		if (rounds) {
			const auto from = zoned == 1 ? std::optional<std::uint16_t>{zone} : std::nullopt;
			s.propRounds = PropRounds{elapsed, parked == 1, from};
		}
	}
	if (const auto given = r.get(1); given > 1) {
		return fail("the script state has a bad Mystery Gift mark");
	} else {
		s.mysteryGiftGiven = given == 1;
	}
	if (const auto started = r.get(1); started > 1) {
		return fail("the script state has a bad swarm mark");
	} else {
		s.swarmsStarted = started == 1;
	}
	const auto passed = r.get(1);
	const auto number = static_cast<std::uint32_t>(r.get(4));
	if (passed > 1 || (passed == 0 && number != 0)) {
		return fail("the script state has a bad day's number");
	}
	s.dayNumber = passed == 1 ? std::optional(number) : std::nullopt;
	for (std::uint16_t &pick : s.gardenPicks) {
		pick = static_cast<std::uint16_t>(r.get(2));
	}
	s.honey.last = static_cast<std::uint8_t>(r.get(1));
	for (formats::HoneyTree &t : s.honey.trees) {
		t.minutes = static_cast<std::int32_t>(static_cast<std::uint32_t>(r.get(4)));
		for (std::uint8_t *v : {&t.slot, &t.list, &t.group, &t.shake}) {
			*v = static_cast<std::uint8_t>(r.get(1));
		}
	}
	const auto stilled = r.get(1), stillTree = r.get(1);
	if (stilled > 1 || (stilled == 1 ? stillTree >= s.honey.trees.size() : stillTree != 0)) {
		return fail("the script state has a bad still honey tree");
	}
	s.stillTree = stilled == 1 ? std::optional(static_cast<std::uint8_t>(stillTree)) : std::nullopt;
	const auto returning = r.get(1);
	std::array<std::uint16_t, 5> point{};
	for (std::uint16_t &v : point) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	if (returning > 1 || (returning == 0 && point != std::array<std::uint16_t, 5>{})) {
		return fail("the script state has a bad return point");
	}
	if (returning == 1) {
		s.returnPoint = ReturnPoint{point[0], point[1], point[2], point[3], point[4]};
	}
	const auto floored = r.get(1), floorX = r.get(1), floorY = r.get(1), floorVariable = r.get(2),
			   floorValue = r.get(2);
	const FloorBox floor{static_cast<std::uint8_t>(floorX), static_cast<std::uint8_t>(floorY),
						 static_cast<std::uint16_t>(floorVariable), static_cast<std::uint16_t>(floorValue)};
	if (floored > 1 || (floored == 0 && floor != FloorBox{})) {
		return fail("the script state has a bad floor box");
	}
	if (floored == 1) {
		s.floorBox = floor;
	}
	if (const auto orbs = r.get(1); orbs > 2) {
		return fail("the script state has a bad orbs request");
	} else if (orbs != 0) {
		s.orbsBack = orbs == 2;
	}
	const auto asked = r.get(1), action = r.get(1), index = r.get(2), askVariable = r.get(2);
	if (asked > 1 || action > static_cast<std::uint8_t>(kLastDayCareAction)) {
		return fail("the script state has a bad Day Care request");
	}
	if (asked == 1) {
		s.dayCareAsk = DayCareAsk{static_cast<DayCareAction>(action), static_cast<std::uint16_t>(index),
								  static_cast<std::uint16_t>(askVariable)};
	}
	const auto summaryOpen = r.get(1), summaryMember = r.get(1);
	if (summaryOpen > 1 || summaryMember >= kPartySize || (summaryOpen == 0 && summaryMember != 0)) {
		return fail("the script state has a bad summary member");
	}
	if (summaryOpen == 1) {
		s.summaryShown = static_cast<std::uint8_t>(summaryMember);
	}
	if (s.soundCycles >= formats::sound::updateCycles) {
		return fail("the script state's sound clock is past an update");
	}
	return {};
}

}  // namespace pt::script::state_parts
