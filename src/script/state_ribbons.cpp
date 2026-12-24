#include "script/state_parts.h"

#include <algorithm>
#include <format>
#include <utility>

#include "formats/sound.h"
#include "script/movement.h"

namespace pt::script::state_parts {

namespace {
// The naming screen's byte in the saved state: none, 187's for a member, or 625's for the stone's word.
constexpr std::uint8_t kNoNaming = 0, kMemberNaming = 1, kWordNaming = 2;
}  // namespace

void saveRibbons(std::vector<std::uint8_t> &out, const ScriptState &s) {
	put(out, s.ribbonsGiven.size(), 1);
	for (const RibbonGiven &g : s.ribbonsGiven) {
		put(out, g.slot, 1);
		put(out, g.field, 2);
	}
	put(out, s.ribbonsKept.size(), 1);
	for (const RibbonKept &k : s.ribbonsKept) {
		put(out, k.personality, 4);
		put(out, k.field, 2);
	}
	put(out, s.rotomForms.size(), 1);
	for (const RotomForm &f : s.rotomForms) {
		put(out, f.slot, 1);
		put(out, f.form, 1);
		put(out, f.moveSlot, 1);
	}
	put(out, s.friendshipGains.size(), 1);
	for (const FriendshipGain &g : s.friendshipGains) {
		put(out, g.slot, 1);
		put(out, g.amount, 1);
	}
	put(out, s.moveChanges.size(), 1);
	for (const MoveChange &f : s.moveChanges) {
		put(out, f.slot, 1);
		put(out, f.moveSlot, 1);
		put(out, f.move, 2);
	}
	put(out, s.tutorCosts ? 1 : 0, 1);
	const ScriptState::TutorCosts costs = s.tutorCosts.value_or(ScriptState::TutorCosts{});
	put(out, costs.x, 1);
	put(out, costs.y, 1);
	put(out, costs.move, 2);
	for (const std::uint8_t c : costs.costs) {
		put(out, c, 1);
	}
	put(out, s.contest ? 1 : 0, 1);
	const ScriptState::Contest held = s.contest.value_or(ScriptState::Contest{});
	for (const std::uint8_t b : {held.rank, held.category, held.mode, held.slot}) {
		put(out, b, 1);
	}
	for (const std::uint16_t row : held.entrants) {
		put(out, row, 2);
	}
	put(out, held.seedBefore, 4);
	put(out, held.flashFrames, 2);
	put(out, held.flashBit ? 1 : 0, 1);
	put(out, held.stageDraw, 2);
	put(out, held.judgeDraw, 2);
	put(out, held.places ? 1 : 0, 1);
	for (const std::uint8_t place : held.places.value_or(std::array<std::uint8_t, 4>{})) {
		put(out, place, 1);
	}
	put(out, s.trendyWords ? 1 : 0, 1);
	put(out, s.trendyWords.value_or(0), 4);
	put(out, s.phraseWallpapers ? 1 : 0, 1);
	put(out, s.phraseWallpapers.value_or(0), 1);
	put(out, s.giftPhrase ? 1 : 0, 1);
	put(out, s.groups ? 1 : 0, 1);
	for (const GroupRecord &g : s.groups.value_or(GroupRecords{})) {
		for (const std::uint16_t c : g.group) {
			put(out, c, 2);
		}
		for (const std::uint16_t c : g.leader) {
			put(out, c, 2);
		}
		put(out, g.gender, 1);
		put(out, g.version, 1);
		put(out, g.id, 4);
		put(out, g.word, 4);
	}
	put(out, s.score, 4);
	put(out, s.timedRun ? 1 : 0, 1);
	put(out, s.timedRun.value_or(0), 4);
	put(out, s.timeBonus, 2);
	for (const std::uint32_t r : s.records) {
		put(out, r, 4);
	}
	put(out, s.look, 1);
	put(out, s.keeps.size(), 4);
	for (const KeepSet &k : s.keeps) {
		put(out, k.id, 2);
		put(out, k.kept ? 1 : 0, 1);
	}
	put(out, s.signMoves.size(), 4);
	for (const WarpMove &w : s.signMoves) {
		put(out, w.index, 2);
		put(out, w.x, 2);
		put(out, w.z, 2);
	}
	for (const std::uint8_t count : s.accessories) {
		put(out, count, 1);
	}
	for (const std::uint8_t backdrop : s.backdrops) {
		put(out, backdrop, 1);
	}
	put(out, s.trade ? 1 : 0, 1);
	put(out, s.trade.value_or(0), 1);
	put(out, s.partyScreen ? 1 : 0, 1);
	put(out, s.partyPick ? 1 : 0, 1);
	put(out, s.partyPick.value_or(0), 1);
	put(out, s.contestPick ? 1 : 0, 1);
	const ContestPick contest = s.contestPick.value_or(ContestPick{});
	for (const std::uint8_t b : {contest.cursor, contest.category, contest.rank}) {
		put(out, b, 1);
	}
	put(out, (contest.summary ? 1 : 0) | (contest.dayCare ? 2 : 0), 1);  // the summary, then 656's mark
	put(out, s.tradeDemo ? 1 : 0, 1);
	const TradeDemo demo = s.tradeDemo.value_or(TradeDemo{});
	put(out, demo.trade, 1);
	put(out, demo.slot, 1);
	put(out, demo.made ? 1 : 0, 1);
	put(out, demo.given, 2);
	put(out, demo.received, 2);
	for (const auto *name : {&demo.nickname, &demo.trainerName}) {
		put(out, name->size(), 1);
		for (const std::uint16_t c : *name) {
			put(out, c, 2);
		}
	}
	put(out, demo.frames, 2);
	put(out, s.gymTurn ? 1 : 0, 1);
	put(out, s.gymTurn.value_or(0), 1);
	const Naming naming = s.naming.value_or(Naming{});
	put(out, !s.naming ? kNoNaming : naming.stoneWord ? kWordNaming : kMemberNaming, 1);
	put(out, naming.slot, 1);
	put(out, naming.closed ? 1 : 0, 1);
	put(out, naming.written ? 1 : 0, 1);
	put(out, s.stoneWord ? 1 : 0, 1);
	for (const std::uint16_t code : s.stoneWord.value_or(StoneWord{})) {
		put(out, code, 2);
	}
	put(out, s.liftUp ? 1 : 0, 1);
	// The map block's kind: 1 for kind 2 (369), 2 for kind 4 (372), else 0.
	put(out, s.hearthomeBlock ? 1 : s.veilstoneBlock ? 2 : 0, 1);
	put(out, s.mapBlockBits ? 1 : 0, 1);
	put(out, s.mapBlockBits.value_or(0), 4);
	put(out, s.screenEffect ? 1 : 0, 1);
	put(out, s.screenEffect ? s.screenEffect->kind : 0, 1);
	put(out, s.screenEffect ? s.screenEffect->elapsed : 0, 2);
	const ScriptState::MoneyBox box = s.moneyBox.value_or(ScriptState::MoneyBox{});
	put(out, s.moneyBox ? 1 : 0, 1);
	put(out, box.x, 1);
	put(out, box.y, 1);
	put(out, box.redraws, 1);
	put(out, s.bikeAsked ? (*s.bikeAsked ? 2 : 1) : 0, 1);
	put(out, s.fieldNote ? 1 : 0, 1);
	put(out, s.respawnGiven, 2);
	put(out, s.drawnWeather ? 1 : 0, 1);
	put(out, s.drawnWeather.value_or(0), 1);
	put(out, s.waterLevel ? 1 : 0, 1);
	put(out, s.waterLevel.value_or(0), 1);
	put(out, s.waterMove ? s.waterMove->from + 1 : 0, 1);
	put(out, s.waterMove ? s.waterMove->elapsed : 0, 2);
	const ScriptState::MoneyBox coins = s.coinBox.value_or(ScriptState::MoneyBox{});
	put(out, s.coinBox ? 1 : 0, 1);
	put(out, coins.x, 1);
	put(out, coins.y, 1);
	put(out, coins.redraws, 1);
	put(out, s.rideLift ? 1 : 0, 1);
	put(out, s.rideLift ? s.rideLift->row : 0, 1);
	put(out, s.rideLift ? s.rideLift->floor : 0, 1);
	put(out, s.rideLift && s.rideLift->movable ? 1 : 0, 1);
	const PropAnimation prop = s.propAnimation.value_or(PropAnimation{});
	put(out, s.propAnimation ? 1 : 0, 1);
	put(out, prop.animation, 1);
	put(out, prop.set, 1);
	put(out, prop.elapsed, 2);
	put(out, s.leagueProp ? s.leagueProp->balls : 0, 1);
	put(out, s.leagueProp ? s.leagueProp->elapsed : 0, 2);
	put(out, s.marsh.balls, 2);
	put(out, s.marsh.steps, 2);
	for (const std::uint8_t byte : s.marsh.record) {
		put(out, byte, 1);
	}
	put(out, s.goodsShop ? 1 : 0, 1);
	put(out, s.goodsShop ? s.goodsShop->kind : 0, 1);
	put(out, s.goodsShop ? s.goodsShop->list : 0, 1);
	for (const auto &seen : s.sightings) {
		const ScriptState::Sighting one = seen.value_or(ScriptState::Sighting{});
		put(out, seen ? 1 : 0, 1);
		put(out, one.distance, 1);
		put(out, one.direction, 1);
		put(out, one.script, 2);
		put(out, one.trainer, 2);
		put(out, static_cast<std::uint8_t>(one.kind), 1);
		put(out, one.person, 2);
		put(out, one.walking ? 1 : 0, 1);
	}
}

Result<void> loadRibbons(Reader &r, ScriptState &s) {
	for (std::uint64_t n = r.get(1), i = 0; i < n && !r.past; ++i) {
		const auto givenSlot = static_cast<std::uint8_t>(r.get(1));
		s.ribbonsGiven.push_back(RibbonGiven{givenSlot, static_cast<std::uint16_t>(r.get(2))});
	}
	for (std::uint64_t n = r.get(1), i = 0; i < n && !r.past; ++i) {
		const auto personality = static_cast<std::uint32_t>(r.get(4));
		s.ribbonsKept.push_back(RibbonKept{personality, static_cast<std::uint16_t>(r.get(2))});
	}
	for (std::uint64_t n = r.get(1), i = 0; i < n && !r.past; ++i) {
		RotomForm f;
		f.slot = static_cast<std::uint8_t>(r.get(1));
		f.form = static_cast<std::uint8_t>(r.get(1));
		f.moveSlot = static_cast<std::uint8_t>(r.get(1));
		s.rotomForms.push_back(f);
	}
	for (std::uint64_t n = r.get(1), i = 0; i < n && !r.past; ++i) {
		FriendshipGain g;
		g.slot = static_cast<std::uint8_t>(r.get(1));
		g.amount = static_cast<std::uint8_t>(r.get(1));
		s.friendshipGains.push_back(g);
	}
	for (std::uint64_t n = r.get(1), i = 0; i < n && !r.past; ++i) {
		MoveChange f;
		f.slot = static_cast<std::uint8_t>(r.get(1));
		f.moveSlot = static_cast<std::uint8_t>(r.get(1));
		f.move = static_cast<std::uint16_t>(r.get(2));
		s.moveChanges.push_back(f);
	}
	{
		const auto hasCosts = r.get(1);
		ScriptState::TutorCosts costs;
		costs.x = static_cast<std::uint8_t>(r.get(1));
		costs.y = static_cast<std::uint8_t>(r.get(1));
		costs.move = static_cast<std::uint16_t>(r.get(2));
		for (std::uint8_t &c : costs.costs) {
			c = static_cast<std::uint8_t>(r.get(1));
		}
		if (hasCosts > 1) {
			return fail("the script state has a bad tutor's window");
		}
		if (hasCosts == 1) {
			s.tutorCosts = costs;
		}
	}
	{
		const auto hasContest = r.get(1);
		ScriptState::Contest held;
		for (std::uint8_t *b : {&held.rank, &held.category, &held.mode, &held.slot}) {
			*b = static_cast<std::uint8_t>(r.get(1));
		}
		for (std::uint16_t &row : held.entrants) {
			row = static_cast<std::uint16_t>(r.get(2));
		}
		held.seedBefore = static_cast<std::uint32_t>(r.get(4));
		held.flashFrames = static_cast<std::uint16_t>(r.get(2));
		held.flashBit = r.get(1) != 0;
		held.stageDraw = static_cast<std::uint16_t>(r.get(2));
		held.judgeDraw = static_cast<std::uint16_t>(r.get(2));
		const auto hasPlaces = r.get(1);
		std::array<std::uint8_t, 4> places{};
		for (std::uint8_t &place : places) {
			place = static_cast<std::uint8_t>(r.get(1));
		}
		if (hasPlaces > 1) {
			return fail("the script state has bad contest places");
		}
		if (hasPlaces == 1) {
			held.places = places;
		}
		if (hasContest > 1) {
			return fail("the script state has a bad contest");
		}
		if (hasContest == 1) {
			s.contest = held;
		}
	}
	if (const auto hasWords = r.get(1), learned = r.get(4); hasWords > 1) {
		return fail("the script state has bad trendy words");
	} else if (hasWords == 1) {
		s.trendyWords = static_cast<std::uint32_t>(learned);
	}
	if (const auto hasWallpapers = r.get(1), wallpapers = r.get(1), gift = r.get(1); hasWallpapers > 1 || gift > 1) {
		return fail("the script state has bad phrase wallpapers or gift phrase");
	} else {
		if (hasWallpapers == 1) {
			s.phraseWallpapers = static_cast<std::uint8_t>(wallpapers);
		}
		s.giftPhrase = gift == 1;
	}
	const auto hasGroups = r.get(1);
	GroupRecords groups{};
	for (GroupRecord &g : groups) {
		for (std::uint16_t &c : g.group) {
			c = static_cast<std::uint16_t>(r.get(2));
		}
		for (std::uint16_t &c : g.leader) {
			c = static_cast<std::uint16_t>(r.get(2));
		}
		g.gender = static_cast<std::uint8_t>(r.get(1));
		g.version = static_cast<std::uint8_t>(r.get(1));
		g.id = static_cast<std::uint32_t>(r.get(4));
		g.word = static_cast<std::uint32_t>(r.get(4));
	}
	if (hasGroups > 1) {
		return fail("the script state has bad group records");
	}
	if (hasGroups == 1) {
		s.groups = groups;
	}
	s.score = static_cast<std::uint32_t>(r.get(4));
	const auto timing = r.get(1), timedFrames = r.get(4), bonus = r.get(2);
	if (timing > 1 || bonus > kTimedRunSeconds * kTimeBonusPerSecond) {
		return fail("the script state has a bad timed run");
	}
	if (timing == 1) {
		s.timedRun = static_cast<std::uint32_t>(timedFrames);
	}
	s.timeBonus = static_cast<std::uint16_t>(bonus);
	for (std::size_t id = 0; id < s.records.size(); ++id) {
		s.records[id] = static_cast<std::uint32_t>(r.get(4));
	}
	s.look = static_cast<std::uint8_t>(r.get(1));
	const auto keeps = r.get(4);
	if (keeps > kMostSounds) {
		return fail(std::format("the script state has {} keeps", keeps));
	}
	for (std::uint64_t i = 0; i < keeps && !r.past; ++i) {
		KeepSet k;
		k.id = static_cast<std::uint16_t>(r.get(2));
		const auto kept = r.get(1);
		if (kept > 1) {
			return fail("the script state has a bad keep");
		}
		k.kept = kept == 1;
		s.keeps.push_back(k);
	}
	const auto signMoves = r.get(4);
	if (signMoves > kMostSounds) {
		return fail(std::format("the script state has {} sign moves", signMoves));
	}
	for (std::uint64_t i = 0; i < signMoves && !r.past; ++i) {
		WarpMove w;
		w.index = static_cast<std::uint16_t>(r.get(2));
		w.x = static_cast<std::uint16_t>(r.get(2));
		w.z = static_cast<std::uint16_t>(r.get(2));
		s.signMoves.push_back(w);
	}
	for (std::size_t id = kWideRecords; id < s.records.size(); ++id) {
		if (s.records[id] > kNarrowLargerCap) {
			return fail("the script state has a u16 game record past 16 bits");
		}
	}
	if (s.score > kScoreMax) {
		return fail("the script state has a score past its cap");
	}
	for (std::uint8_t &have : s.accessories) {
		have = static_cast<std::uint8_t>(r.get(1));
	}
	for (std::uint8_t &backdrop : s.backdrops) {
		backdrop = static_cast<std::uint8_t>(r.get(1));
	}
	bool overCap = false;
	for (std::size_t id = 0; id < s.accessories.size(); ++id) {
		overCap = overCap || s.accessories[id] > accessoryCap(id);
	}
	if (overCap ||
		std::ranges::any_of(s.backdrops, [](std::uint8_t d) { return d > kBackdropNotOwned; })) {
		return fail("the script state has a bad Fashion Case");
	}
	const auto hasTrade = r.get(1);
	const auto trade = r.get(1);
	const auto partyScreen = r.get(1);
	const auto hasPick = r.get(1);
	const auto partyPick = r.get(1);
	const auto hasContest = r.get(1);
	ContestPick contest;
	for (std::uint8_t *b : {&contest.cursor, &contest.category, &contest.rank}) {
		*b = static_cast<std::uint8_t>(r.get(1));
	}
	const auto summary = r.get(1);
	contest.summary = (summary & 1) != 0;
	contest.dayCare = (summary & 2) != 0;
	const auto hasDemo = r.get(1);
	TradeDemo demo;
	demo.trade = static_cast<std::uint8_t>(r.get(1));
	demo.slot = static_cast<std::uint8_t>(r.get(1));
	const auto made = r.get(1);
	demo.given = static_cast<std::uint16_t>(r.get(2));
	demo.received = static_cast<std::uint16_t>(r.get(2));
	for (auto *name : {&demo.nickname, &demo.trainerName}) {
		const auto length = r.get(1);
		if (length > kTradeNameLength) {
			return fail("the script state has a trade name too long");
		}
		for (std::uint64_t i = 0; i < length && !r.past; ++i) {
			name->push_back(static_cast<std::uint16_t>(r.get(2)));
		}
	}
	demo.frames = static_cast<std::uint16_t>(r.get(2));
	if (hasTrade > 1 || trade >= kTradeCount || partyScreen > 1 || hasPick > 1 || hasContest > 1 || summary > 3 ||
		(partyPick >= kPartySize && partyPick != kNoPartyPick) || hasDemo > 1 || made > 1 || demo.trade >= kTradeCount ||
		demo.slot >= kPartySize || demo.frames >= kTradeFrames) {
		return fail("the script state has a bad trade");
	}
	if (hasTrade == 1) {
		s.trade = static_cast<std::uint8_t>(trade);
	}
	s.partyScreen = partyScreen == 1;
	if (hasPick == 1) {
		s.partyPick = static_cast<std::uint8_t>(partyPick);
	}
	if (hasContest == 1) {
		s.contestPick = contest;
	}
	demo.made = made == 1;
	if (hasDemo == 1) {
		s.tradeDemo = std::move(demo);
	}
	const auto gymTurning = r.get(1), gymTurn = r.get(1);
	if (gymTurning > 1 || (gymTurning == 1 && (gymTurn == 0 || gymTurn > kGymTurns)) || (gymTurning == 0 && gymTurn != 0)) {
		return fail("the script state has a bad gym turn");
	}
	if (gymTurning == 1) {
		s.gymTurn = static_cast<std::uint8_t>(gymTurn);
	}
	const auto naming = r.get(1), namedSlot = r.get(1), closed = r.get(1), written = r.get(1);
	if (naming > kWordNaming || namedSlot >= kPartySize || closed > 1 || written > 1 || (closed == 0 && written == 1) ||
		(naming == kNoNaming && (namedSlot | closed | written) != 0) || (naming == kWordNaming && namedSlot != 0)) {
		return fail("the script state has a bad naming screen");
	}
	if (naming != kNoNaming) {
		s.naming = Naming{static_cast<std::uint8_t>(namedSlot), closed == 1, written == 1, naming == kWordNaming};
	}
	const auto hasWord = r.get(1);
	StoneWord word{};
	for (std::uint16_t &code : word) {
		code = static_cast<std::uint16_t>(r.get(2));
	}
	if (hasWord > 1 || (hasWord == 0 && word != StoneWord{})) {
		return fail("the script state has a bad stone word");
	}
	if (hasWord == 1) {
		s.stoneWord = word;
	}
	const auto liftUp = r.get(1);
	if (liftUp > 1) {
		return fail("the script state has a bad lift");
	}
	s.liftUp = liftUp == 1;
	const auto hearthome = r.get(1);
	if (hearthome > 2) {
		return fail("the script state has a bad map block kind");
	}
	s.hearthomeBlock = hearthome == 1;
	s.veilstoneBlock = hearthome == 2;
	const auto hasBits = r.get(1), bits = r.get(4);
	if (hasBits > 1 || (hasBits == 0 && bits != 0)) {
		return fail("the script state has bad map block bits");
	}
	if (hasBits == 1) {
		s.mapBlockBits = static_cast<std::uint32_t>(bits);
	}
	const auto effectOn = r.get(1), effectKind = r.get(1), effectElapsed = r.get(2);
	if (effectOn > 1 || (effectOn == 0 && (effectKind != 0 || effectElapsed != 0)) ||
		(effectOn == 1 && effectKind != 0 && effectKind != 4)) {
		return fail("the script state has a bad screen effect");
	}
	if (effectOn == 1) {
		s.screenEffect = ScreenEffect{static_cast<std::uint8_t>(effectKind), static_cast<std::uint16_t>(effectElapsed)};
	}
	const auto boxOpen = r.get(1), boxX = r.get(1), boxY = r.get(1), redraws = r.get(1);
	if (boxOpen > 1) {
		return fail("the script state has a bad money box");
	}
	const auto bike = r.get(1), note = r.get(1);
	if (bike > 2 || note > 1) {
		return fail("the script state has a bad bike ask or field note");
	}
	s.fieldNote = note == 1;
	s.respawnGiven = static_cast<std::uint16_t>(r.get(2));
	const auto drawn = r.get(1), drawnWeather = r.get(1);
	if (drawn > 1 || drawnWeather >= kWeatherEffects) {
		return fail("the script state has a bad drawn weather");
	}
	if (drawn == 1) {
		s.drawnWeather = static_cast<std::uint8_t>(drawnWeather);
	}
	const auto watered = r.get(1), waterLevel = r.get(1);
	if (watered > 1 || waterLevel >= kWaterLevels) {
		return fail("the script state has a bad water level");
	}
	if (watered == 1) {
		s.waterLevel = static_cast<std::uint8_t>(waterLevel);
	}
	const auto moved = r.get(1), moveElapsed = r.get(2);
	if (moved > kWaterLevels || (moved != 0 && (watered == 0 || moveElapsed >= waterMoveFrames(static_cast<std::uint8_t>(moved - 1),
																							 static_cast<std::uint8_t>(waterLevel))))) {
		return fail("the script state has a bad move of the water");
	}
	if (moved != 0) {
		s.waterMove = WaterMove{static_cast<std::uint8_t>(moved - 1), static_cast<std::uint16_t>(moveElapsed)};
	}
	const auto coinsOpen = r.get(1), coinsX = r.get(1), coinsY = r.get(1), coinRedraws = r.get(1);
	if (coinsOpen > 1) {
		return fail("the script state has a bad coins box");
	}
	const auto lifted = r.get(1), liftRow = r.get(1), liftFloor = r.get(1), liftMovable = r.get(1);
	if (lifted > 1 || liftRow >= kLiftRows || liftFloor >= kLiftFloors || liftMovable > 1) {
		return fail("the script state has a bad lift");
	}
	const auto animated = r.get(1), propAnimation = r.get(1), propSet = r.get(1), propElapsed = r.get(2);
	const auto leagueBalls = r.get(1), leagueElapsed = r.get(2);
	if (leagueBalls > kLeagueBalls ||
		(leagueBalls > 0 && leagueElapsed >= leaguePropFrames(static_cast<std::uint8_t>(leagueBalls)))) {
		return fail("the script state has bad balls of 602");
	}
	if (leagueBalls > 0) {
		s.leagueProp = LeagueProp{static_cast<std::uint8_t>(leagueBalls), static_cast<std::uint16_t>(leagueElapsed)};
	}
	s.marsh.balls = static_cast<std::uint16_t>(r.get(2));
	s.marsh.steps = static_cast<std::uint16_t>(r.get(2));
	for (std::uint8_t &byte : s.marsh.record) {
		byte = static_cast<std::uint8_t>(r.get(1));
	}
	const auto goodsOpen = r.get(1), goodsKind = r.get(1), goodsList = r.get(1);
	if (goodsOpen > 1 || (goodsOpen == 1 && (goodsKind < kGoodsKind || goodsKind > kLastGoodsKind ||
											  goodsList >= kGoodsLists[goodsKind - kGoodsKind]))) {
		return fail("the script state has a bad shop of goods");
	}
	for (auto &seen : s.sightings) {
		const auto there = r.get(1), distance = r.get(1), direction = r.get(1), script = r.get(2), trainer = r.get(2);
		const auto kind = r.get(1), person = r.get(2), walking = r.get(1);
		if (there > 1 || kind > kLastSightKind || walking > 1) {
			return fail("the script state has a bad sighting");
		}
		if (there == 1) {
			seen = ScriptState::Sighting{static_cast<std::uint8_t>(distance), static_cast<std::uint8_t>(direction),
										 static_cast<std::uint16_t>(script), static_cast<std::uint16_t>(trainer),
										 static_cast<SightKind>(kind), static_cast<std::uint16_t>(person), walking == 1};
		}
	}
	if (goodsOpen == 1) {
		s.goodsShop = GoodsShop{static_cast<std::uint8_t>(goodsKind), static_cast<std::uint8_t>(goodsList)};
	}
	const auto propFrames = propAnimationFrames(static_cast<std::uint8_t>(propSet));
	if (animated > 1 || (animated == 1 && (propSet == 0 || propElapsed >= propFrames))) {
		return fail("the script state has a bad prop animation");
	}
	if (animated == 1) {
		s.propAnimation = PropAnimation{static_cast<std::uint8_t>(propAnimation), static_cast<std::uint8_t>(propSet),
										static_cast<std::uint16_t>(propElapsed)};
	}
	if (lifted == 1) {
		s.rideLift = ScriptState::Lift{static_cast<std::uint8_t>(liftRow), static_cast<std::uint8_t>(liftFloor),
									   liftMovable == 1};
	}
	if (coinsOpen == 1) {
		s.coinBox = ScriptState::MoneyBox{static_cast<std::uint8_t>(coinsX), static_cast<std::uint8_t>(coinsY),
										  static_cast<std::uint8_t>(coinRedraws)};
	}
	if (bike != 0) {
		s.bikeAsked = bike == 2;
	}
	if (boxOpen == 1) {
		s.moneyBox = ScriptState::MoneyBox{static_cast<std::uint8_t>(boxX), static_cast<std::uint8_t>(boxY),
										   static_cast<std::uint8_t>(redraws)};
	}
	return {};
}

}  // namespace pt::script::state_parts
