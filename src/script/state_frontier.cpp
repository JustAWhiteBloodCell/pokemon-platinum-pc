// The script state's sixth part: the Battle Frontier hub's points box, points and card prizes, and the scene 708
// started (frontier-scripts.md, The engine).

#include "script/state_parts.h"

#include <format>
#include <utility>

namespace pt::script::state_parts {

namespace {

// The hub's part (script-commands/600-699.md, Commands 660-666; 700-799.md, Commands 738-740): the points box, the
// points kept, and the cards' prizes.
void saveHub(std::vector<std::uint8_t> &out, const ScriptState &s) {
	const ScriptState::MoneyBox box = s.pointsBox.value_or(ScriptState::MoneyBox{});
	put(out, s.pointsBox ? 1 : 0, 1);
	put(out, box.x, 1);
	put(out, box.y, 1);
	put(out, box.redraws, 1);
	put(out, s.pointsNow ? 1 : 0, 1);
	put(out, s.pointsNow.value_or(0), 2);
	const ScriptState::CardPrizes prizes = s.cardPrizes.value_or(ScriptState::CardPrizes{});
	put(out, s.cardPrizes ? 1 : 0, 1);
	for (std::size_t i = 0; i < kCards; ++i) {
		put(out, prizes.items[i], 2);
		put(out, prizes.counts[i], 2);
	}
}

Result<void> loadHub(Reader &r, ScriptState &s) {
	const auto boxOpen = r.get(1), x = r.get(1), y = r.get(1), redraws = r.get(1);
	const auto kept = r.get(1), points = r.get(2);
	const auto carded = r.get(1);
	ScriptState::CardPrizes prizes;
	for (std::size_t i = 0; i < kCards; ++i) {
		prizes.items[i] = static_cast<std::uint16_t>(r.get(2));
		prizes.counts[i] = static_cast<std::uint16_t>(r.get(2));
	}
	if (boxOpen > 1 || kept > 1 || carded > 1) {
		return fail("the script state has a bad Battle Frontier hub part");
	}
	if (boxOpen == 1) {
		s.pointsBox = ScriptState::MoneyBox{static_cast<std::uint8_t>(x), static_cast<std::uint8_t>(y),
											static_cast<std::uint8_t>(redraws)};
	}
	if (kept == 1) {
		s.pointsNow = static_cast<std::uint16_t>(points);
	}
	if (carded == 1) {
		s.cardPrizes = prizes;
	}
	return {};
}

// The Battle Tower's work block and challenge record (script-commands/400-499.md, Commands 474-478).
}  // namespace

void putMon(std::vector<std::uint8_t> &out, const TowerFoeMon &p) {
	put(out, p.species, 2);
	put(out, p.form, 1);
	put(out, p.item, 2);
	for (const std::uint16_t move : p.moves) {
		put(out, move, 2);
	}
	put(out, p.trainerId, 4);
	put(out, p.personality, 4);
	put(out, p.ivs, 1);
	for (const std::uint8_t e : p.effort) {
		put(out, e, 1);
	}
	put(out, p.friendship, 1);
}

void getMon(Reader &r, TowerFoeMon &p) {
	p.species = static_cast<std::uint16_t>(r.get(2));
	p.form = static_cast<std::uint8_t>(r.get(1));
	p.item = static_cast<std::uint16_t>(r.get(2));
	for (std::uint16_t &move : p.moves) {
		move = static_cast<std::uint16_t>(r.get(2));
	}
	p.trainerId = static_cast<std::uint32_t>(r.get(4));
	p.personality = static_cast<std::uint32_t>(r.get(4));
	p.ivs = static_cast<std::uint8_t>(r.get(1));
	for (std::uint8_t &e : p.effort) {
		e = static_cast<std::uint8_t>(r.get(1));
	}
	p.friendship = static_cast<std::uint8_t>(r.get(1));
}

namespace {

// One Tower team entry: the trainer, its class and four Pokémon.
void putFoe(std::vector<std::uint8_t> &out, const TowerFoe &f) {
	put(out, f.trainer, 2);
	put(out, f.trainerClass, 2);
	for (const TowerFoeMon &p : f.team) {
		putMon(out, p);
	}
}

void getFoe(Reader &r, TowerFoe &f) {
	f.trainer = static_cast<std::uint16_t>(r.get(2));
	f.trainerClass = static_cast<std::uint16_t>(r.get(2));
	for (TowerFoeMon &p : f.team) {
		getMon(r, p);
	}
}

// The Battle Factory's work block (frontier-factory.md).
void putFactory(std::vector<std::uint8_t> &out, const std::optional<frontier::FactoryWork> &factory) {
	put(out, factory ? 1 : 0, 1);
	const frontier::FactoryWork w = factory.value_or(frontier::FactoryWork{});
	put(out, w.mode, 1);
	put(out, w.level, 1);
	put(out, w.battle, 1);
	put(out, w.kept7, 1);
	put(out, w.setWon ? 1 : 0, 1);
	put(out, w.visited ? 1 : 0, 1);
	for (const std::uint16_t v : {w.trades, w.streak, w.setsCleared}) {
		put(out, v, 2);
	}
	put(out, w.result, 2);
	for (const auto ids : {std::span<const std::uint16_t>(w.trainers), std::span<const std::uint16_t>(w.rentals),
						   std::span<const std::uint16_t>(w.foes), std::span<const std::uint16_t>(w.picks),
						   std::span<const std::uint16_t>(w.partySets)}) {
		for (const std::uint16_t v : ids) {
			put(out, v, 2);
		}
	}
	for (const auto team : {std::span<const TowerFoeMon>(w.rentalMons), std::span<const TowerFoeMon>(w.foeMons),
							std::span<const TowerFoeMon>(w.party), std::span<const TowerFoeMon>(w.foeParty)}) {
		for (const TowerFoeMon &p : team) {
			putMon(out, p);
		}
	}
}

// The box, its word slots, the menu and the YES/NO box (frontier-scripts.md, Text).
void putText(std::vector<std::uint8_t> &out, const frontier::State &f) {
	put(out, f.boxOpen ? 1 : 0, 1);
	put(out, f.text ? 1 : 0, 1);
	const frontier::BoxText text = f.text.value_or(frontier::BoxText{});
	put(out, text.entry, 2);
	put(out, static_cast<std::uint8_t>(text.printing), 1);
	put(out, text.bank, 2);
	for (const frontier::Word &w : f.words) {
		put(out, static_cast<std::uint8_t>(w.kind), 1);
		put(out, w.value, 2);
		put(out, w.form, 2);
		put(out, w.count, 1);
	}
	put(out, f.menu ? 1 : 0, 1);
	const frontier::Menu menu = f.menu.value_or(frontier::Menu{});
	for (const std::uint8_t v : {menu.x, menu.y, menu.cursor}) {
		put(out, v, 1);
	}
	for (const bool v : {menu.cancels, menu.sharedBank, menu.rightEdge, menu.shown}) {
		put(out, v ? 1 : 0, 1);
	}
	put(out, menu.variable, 2);
	put(out, menu.rows.size(), 1);
	for (const frontier::MenuRow &row : menu.rows) {
		for (const std::uint16_t v : {row.label, row.help, row.value}) {
			put(out, v, 2);
		}
	}
	put(out, f.yesNo ? 1 : 0, 1);
	const frontier::YesNo box = f.yesNo.value_or(frontier::YesNo{});
	put(out, box.variable, 2);
	put(out, box.cursor, 1);
	put(out, f.tint ? 1 : 0, 1);
	put(out, f.tint.value_or(0), 1);
	put(out, f.lights ? 1 : 0, 1);
	put(out, f.backY, 1);
	put(out, f.backTicks ? 1 : 0, 1);
	put(out, static_cast<std::uint16_t>(f.cameraX), 2);
	put(out, static_cast<std::uint16_t>(f.cameraY), 2);
	put(out, f.factoryScreen ? 1 : 0, 1);
	const frontier::FactoryScreenState screen = f.factoryScreen.value_or(frontier::FactoryScreenState{});
	for (const unsigned v : {static_cast<unsigned>(screen.kind), static_cast<unsigned>(screen.step),
							 static_cast<unsigned>(screen.cancelFrom), unsigned{screen.cursor}, unsigned{screen.row},
							 unsigned{screen.taken}, unsigned{screen.picks[0]}, unsigned{screen.picks[1]},
							 unsigned{screen.picks[2]}}) {
		put(out, v, 1);
	}
}

Result<void> getText(Reader &r, frontier::State &f) {
	const auto open = r.get(1), hasText = r.get(1);
	frontier::BoxText text;
	text.entry = static_cast<std::uint16_t>(r.get(2));
	const auto printing = r.get(1);
	text.bank = static_cast<std::uint16_t>(r.get(2));
	bool bad = open > 1 || hasText > 1 || printing > static_cast<std::uint8_t>(frontier::Printing::Hurried);
	text.printing = static_cast<frontier::Printing>(printing);
	for (frontier::Word &w : f.words) {
		const auto kind = r.get(1);
		bad = bad || kind > static_cast<std::uint8_t>(frontier::WordKind::FacilityTrainer);
		w.kind = static_cast<frontier::WordKind>(kind);
		w.value = static_cast<std::uint16_t>(r.get(2));
		w.form = static_cast<std::uint16_t>(r.get(2));
		w.count = static_cast<std::uint8_t>(r.get(1));
	}
	const auto hasMenu = r.get(1);
	frontier::Menu menu;
	for (std::uint8_t *v : {&menu.x, &menu.y, &menu.cursor}) {
		*v = static_cast<std::uint8_t>(r.get(1));
	}
	for (bool *v : {&menu.cancels, &menu.sharedBank, &menu.rightEdge, &menu.shown}) {
		const auto b = r.get(1);
		bad = bad || b > 1;
		*v = b == 1;
	}
	menu.variable = static_cast<std::uint16_t>(r.get(2));
	const auto rows = r.get(1);
	bad = bad || hasMenu > 1 || rows > frontier::kMenuRows;
	for (std::uint64_t i = 0; i < rows && !bad && !r.past; ++i) {
		frontier::MenuRow row;
		for (std::uint16_t *v : {&row.label, &row.help, &row.value}) {
			*v = static_cast<std::uint16_t>(r.get(2));
		}
		menu.rows.push_back(row);
	}
	const auto hasBox = r.get(1);
	frontier::YesNo box;
	box.variable = static_cast<std::uint16_t>(r.get(2));
	box.cursor = static_cast<std::uint8_t>(r.get(1));
	const auto hasTint = r.get(1), tint = r.get(1), lights = r.get(1), backY = r.get(1),
			   backTicks = r.get(1), cameraX = r.get(2), cameraY = r.get(2), hasScreen = r.get(1);
	const auto kind = r.get(1), step = r.get(1), cancelFrom = r.get(1);
	frontier::FactoryScreenState screen;
	for (std::uint8_t *v : {&screen.cursor, &screen.row, &screen.taken, &screen.picks[0], &screen.picks[1],
							&screen.picks[2]}) {
		*v = static_cast<std::uint8_t>(r.get(1));
	}
	constexpr auto kLastStep = static_cast<std::uint64_t>(frontier::ScreenStep::Cancel);
	bad = bad || hasScreen > 1 || kind > static_cast<std::uint64_t>(frontier::FactoryScreen::Swap) ||
		  step > kLastStep || cancelFrom > kLastStep || screen.taken > screen.picks.size();
	screen.kind = static_cast<frontier::FactoryScreen>(kind);
	screen.step = static_cast<frontier::ScreenStep>(step);
	screen.cancelFrom = static_cast<frontier::ScreenStep>(cancelFrom);
	if (bad || hasBox > 1 || box.cursor > 1 || hasTint > 1 || lights > 1 || backTicks > 1) {
		return fail("the script state has a bad Frontier box or menu");
	}
	f.boxOpen = open == 1;
	if (hasText == 1) {
		f.text = text;
	}
	if (hasMenu == 1) {
		f.menu = std::move(menu);
	}
	if (hasBox == 1) {
		f.yesNo = box;
	}
	if (hasTint == 1) {
		f.tint = static_cast<std::uint8_t>(tint);
	}
	f.lights = lights == 1;
	f.backY = static_cast<std::uint8_t>(backY);
	f.backTicks = backTicks == 1;
	f.cameraX = static_cast<std::int16_t>(cameraX);
	f.cameraY = static_cast<std::int16_t>(cameraY);
	if (hasScreen == 1) {
		f.factoryScreen = screen;
	}
	return {};
}

// The scene's effect, particle systems, shake, music and flags (frontier-scripts.md, Effects).
void putEffects(std::vector<std::uint8_t> &out, const frontier::State &f) {
	put(out, f.effect ? 1 + static_cast<unsigned>(f.effect->kind) : 0, 1);
	put(out, f.effect ? f.effect->id : 0, 2);
	for (const std::optional<frontier::Particles> &p : f.particles) {
		put(out, p ? 1 : 0, 1);
		const frontier::Particles q = p.value_or(frontier::Particles{});
		put(out, q.resource, 2);
		put(out, q.setting, 1);
		put(out, q.emitters.size(), 1);
		for (const std::uint16_t e : q.emitters) {
			put(out, e, 2);
		}
	}
	put(out, f.shake ? 1 : 0, 1);
	const frontier::Shake shake = f.shake.value_or(frontier::Shake{});
	put(out, static_cast<std::uint16_t>(shake.x), 2);
	put(out, static_cast<std::uint16_t>(shake.y), 2);
	put(out, shake.stepFrames, 1);
	put(out, static_cast<std::uint16_t>(shake.count), 2);
	put(out, shake.elapsed, 1);
	put(out, f.music ? 1 : 0, 1);
	put(out, f.music.value_or(0), 2);
	for (const bool b : {f.musicChanging, f.waitIcon, f.videoWork}) {
		put(out, b ? 1 : 0, 1);
	}
}

Result<void> getEffects(Reader &r, frontier::State &f) {
	constexpr std::uint64_t kKinds = 1 + static_cast<std::uint64_t>(frontier::EffectKind::BattleStart);
	constexpr std::uint64_t kMostEmitters = 0xFF;
	const auto effect = r.get(1), effectId = r.get(2);
	bool bad = effect > kKinds;
	if (effect != 0 && !bad) {
		f.effect = frontier::SceneEffect{static_cast<frontier::EffectKind>(effect - 1),
										 static_cast<std::uint16_t>(effectId)};
	}
	for (std::optional<frontier::Particles> &p : f.particles) {
		const auto has = r.get(1);
		frontier::Particles q;
		q.resource = static_cast<std::uint16_t>(r.get(2));
		q.setting = static_cast<std::uint8_t>(r.get(1));
		const auto emitters = r.get(1);
		for (std::uint64_t k = 0; k < emitters && k < kMostEmitters && !r.past; ++k) {
			q.emitters.push_back(static_cast<std::uint16_t>(r.get(2)));
		}
		bad = bad || has > 1 || (has == 0 && q != frontier::Particles{});
		if (has == 1) {
			p = std::move(q);
		}
	}
	const auto hasShake = r.get(1);
	frontier::Shake shake;
	shake.x = static_cast<std::int16_t>(static_cast<std::uint16_t>(r.get(2)));
	shake.y = static_cast<std::int16_t>(static_cast<std::uint16_t>(r.get(2)));
	shake.stepFrames = static_cast<std::uint8_t>(r.get(1));
	shake.count = static_cast<std::int16_t>(static_cast<std::uint16_t>(r.get(2)));
	shake.elapsed = static_cast<std::uint8_t>(r.get(1));
	const auto hasMusic = r.get(1), music = r.get(2), changing = r.get(1), icon = r.get(1), video = r.get(1);
	if (bad || hasShake > 1 || hasMusic > 1 || changing > 1 || icon > 1 || video > 1) {
		return fail("the script state has a bad Frontier effect");
	}
	if (hasShake == 1) {
		f.shake = shake;
	}
	if (hasMusic == 1) {
		f.music = static_cast<std::uint16_t>(music);
	}
	f.musicChanging = changing == 1;
	f.waitIcon = icon == 1;
	f.videoWork = video == 1;
	return {};
}

Result<void> getFactory(Reader &r, std::optional<frontier::FactoryWork> &factory) {
	const auto has = r.get(1);
	frontier::FactoryWork w;
	w.mode = static_cast<std::uint8_t>(r.get(1));
	w.level = static_cast<std::uint8_t>(r.get(1));
	w.battle = static_cast<std::uint8_t>(r.get(1));
	w.kept7 = static_cast<std::uint8_t>(r.get(1));
	const auto setWon = r.get(1), visited = r.get(1);
	w.setWon = setWon == 1;
	w.visited = visited == 1;
	for (std::uint16_t *v : {&w.trades, &w.streak, &w.setsCleared}) {
		*v = static_cast<std::uint16_t>(r.get(2));
	}
	w.result = static_cast<std::uint16_t>(r.get(2));
	for (const auto ids : {std::span<std::uint16_t>(w.trainers), std::span<std::uint16_t>(w.rentals),
						   std::span<std::uint16_t>(w.foes), std::span<std::uint16_t>(w.picks),
						   std::span<std::uint16_t>(w.partySets)}) {
		for (std::uint16_t &v : ids) {
			v = static_cast<std::uint16_t>(r.get(2));
		}
	}
	for (const auto team : {std::span<TowerFoeMon>(w.rentalMons), std::span<TowerFoeMon>(w.foeMons),
							std::span<TowerFoeMon>(w.party), std::span<TowerFoeMon>(w.foeParty)}) {
		for (TowerFoeMon &p : team) {
			getMon(r, p);
		}
	}
	if (has > 1 || setWon > 1 || visited > 1 || (has == 0 && w != frontier::FactoryWork{}) ||
		w.battle >= frontier::kFactoryTrainers) {
		return fail("the script state has a bad Battle Factory block");
	}
	if (has == 1) {
		factory = w;
	}
	return {};
}

void saveTower(std::vector<std::uint8_t> &out, const ScriptState &s) {
	const TowerWork w = s.tower.value_or(TowerWork{});
	put(out, s.tower ? 1 : 0, 1);
	put(out, w.random, 4);
	for (const std::uint8_t v : {w.battle, w.won, w.partySize, w.mode, w.flags, w.gender}) {
		put(out, v, 1);
	}
	put(out, w.streak, 2);
	put(out, w.setsPlayed, 2);
	for (const std::uint8_t v : w.slots) {
		put(out, v, 1);
	}
	for (const std::uint16_t v : w.species) {
		put(out, v, 2);
	}
	for (const std::uint16_t v : w.items) {
		put(out, v, 2);
	}
	for (const std::uint16_t v : w.trainers) {
		put(out, v, 2);
	}
	for (const std::uint8_t v : s.frontierChallenge) {
		put(out, v, 1);
	}
	put(out, s.towerPoints ? 1 : 0, 1);
	for (const std::uint8_t v : s.towerPoints.value_or(std::array<std::uint8_t, kTowerPointsBytes>{})) {
		put(out, v, 1);
	}
	for (const TowerFoe &f : w.foes) {
		putFoe(out, f);
	}
	for (const TowerFoe &f : w.partners) {
		putFoe(out, f);
	}
}

Result<void> loadTower(Reader &r, ScriptState &s) {
	const auto made = r.get(1);
	TowerWork w;
	w.random = static_cast<std::uint32_t>(r.get(4));
	for (std::uint8_t *v : {&w.battle, &w.won, &w.partySize, &w.mode, &w.flags, &w.gender}) {
		*v = static_cast<std::uint8_t>(r.get(1));
	}
	w.streak = static_cast<std::uint16_t>(r.get(2));
	w.setsPlayed = static_cast<std::uint16_t>(r.get(2));
	for (std::uint8_t &v : w.slots) {
		v = static_cast<std::uint8_t>(r.get(1));
	}
	for (std::uint16_t &v : w.species) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	for (std::uint16_t &v : w.items) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	for (std::uint16_t &v : w.trainers) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	for (std::uint8_t &v : s.frontierChallenge) {
		v = static_cast<std::uint8_t>(r.get(1));
	}
	const auto pointed = r.get(1);
	std::array<std::uint8_t, kTowerPointsBytes> points{};
	for (std::uint8_t &v : points) {
		v = static_cast<std::uint8_t>(r.get(1));
	}
	if (pointed == 1) {
		s.towerPoints = points;
	}
	for (TowerFoe &f : w.foes) {
		getFoe(r, f);
	}
	for (TowerFoe &f : w.partners) {
		getFoe(r, f);
	}
	if (made > 1 || pointed > 1) {
		return fail("the script state has a bad Battle Tower part");
	}
	if (made == 1) {
		s.tower = w;
	}
	return {};
}

// The scene's people, looks, objects, fade, request and sounds (frontier-scripts.md, Scene commands).
void saveScene(std::vector<std::uint8_t> &out, const frontier::State &f) {
	put(out, f.looks.size(), 1);
	for (const frontier::Look &l : f.looks) {
		put(out, l.look, 2);
		put(out, l.variant, 1);
	}
	for (const std::optional<frontier::Person> &p : f.people) {
		put(out, p ? 1 : 0, 1);
		const frontier::Person q = p.value_or(frontier::Person{});
		put(out, q.id, 2);
		put(out, q.look, 2);
		put(out, q.kind, 1);
		put(out, q.x, 2);
		put(out, q.y, 2);
		put(out, q.pose, 1);
		put(out, q.kept, 1);
	}
	put(out, f.objectSets.size(), 1);
	for (const std::uint16_t set : f.objectSets) {
		put(out, set, 2);
	}
	for (const std::optional<frontier::SceneObject> &o : f.objects) {
		put(out, o ? 1 : 0, 1);
		const frontier::SceneObject q = o.value_or(frontier::SceneObject{});
		put(out, q.set, 2);
		put(out, static_cast<std::uint16_t>(q.x), 2);
		put(out, static_cast<std::uint16_t>(q.y), 2);
		put(out, q.sequence, 2);
		put(out, q.shown ? 1 : 0, 1);
		put(out, q.left, 4);
		put(out, q.loops ? 1 : 0, 1);
	}
	put(out, f.animating, 1);
	const frontier::Fade fade = f.fade.value_or(frontier::Fade{});
	put(out, f.fade ? 1 : 0, 1);
	put(out, fade.in ? 1 : 0, 1);
	put(out, fade.white ? 1 : 0, 1);
	put(out, fade.steps, 2);
	put(out, fade.stepFrames, 2);
	put(out, fade.elapsed, 4);
	put(out, f.moves.size(), 1);
	for (const frontier::Move &move : f.moves) {
		put(out, move.person, 2);
		put(out, move.left, 4);
	}
	put(out, f.frame, 8);
	put(out, f.movedOn, 8);
	put(out, f.movedThen, 1);
	put(out, f.request ? 1 : 0, 1);
	put(out, f.request ? f.request->scene : 0, 1);
	put(out, f.request ? f.request->entry : 0, 2);
	put(out, f.sounds.size(), 1);
	for (const std::uint16_t sound : f.sounds) {
		put(out, sound, 2);
	}
}

// The most sounds one scene's frame may leave for whoever plays them: past this the state is bad.
constexpr std::size_t kMostSounds = 255;

Result<void> loadScene(Reader &r, frontier::State &f) {
	const auto looks = r.get(1);
	if (looks > frontier::kLookCount) {
		return fail("the script state has too many Frontier looks");
	}
	for (std::uint64_t i = 0; i < looks && !r.past; ++i) {
		const auto look = static_cast<std::uint16_t>(r.get(2));
		f.looks.push_back(frontier::Look{look, static_cast<std::uint8_t>(r.get(1))});
	}
	for (std::optional<frontier::Person> &p : f.people) {
		const auto there = r.get(1);
		frontier::Person q;
		q.id = static_cast<std::uint16_t>(r.get(2));
		q.look = static_cast<std::uint16_t>(r.get(2));
		q.kind = static_cast<std::uint8_t>(r.get(1));
		q.x = static_cast<std::uint16_t>(r.get(2));
		q.y = static_cast<std::uint16_t>(r.get(2));
		q.pose = static_cast<std::uint8_t>(r.get(1));
		q.kept = static_cast<std::uint8_t>(r.get(1));
		if (there > 1) {
			return fail("the script state has a bad Frontier person");
		}
		if (there == 1) {
			p = q;
		}
	}
	const auto sets = r.get(1);
	for (std::uint64_t i = 0; i < sets && !r.past; ++i) {
		f.objectSets.push_back(static_cast<std::uint16_t>(r.get(2)));
	}
	for (std::optional<frontier::SceneObject> &o : f.objects) {
		const auto there = r.get(1);
		frontier::SceneObject q;
		q.set = static_cast<std::uint16_t>(r.get(2));
		q.x = static_cast<std::int16_t>(static_cast<std::uint16_t>(r.get(2)));
		q.y = static_cast<std::int16_t>(static_cast<std::uint16_t>(r.get(2)));
		q.sequence = static_cast<std::uint16_t>(r.get(2));
		const auto shown = r.get(1);
		q.left = static_cast<std::uint32_t>(r.get(4));
		const auto loops = r.get(1);
		q.loops = loops == 1;
		if (there > 1 || shown > 1 || loops > 1) {
			return fail("the script state has a bad Frontier object");
		}
		q.shown = shown == 1;
		if (there == 1) {
			o = q;
		}
	}
	f.animating = static_cast<std::uint8_t>(r.get(1));
	const auto faded = r.get(1), in = r.get(1), white = r.get(1);
	frontier::Fade fade{in == 1, white == 1, static_cast<std::uint16_t>(r.get(2)), static_cast<std::uint16_t>(r.get(2)),
						static_cast<std::uint32_t>(r.get(4))};
	if (faded > 1 || in > 1 || white > 1 || (faded == 1 && fade.elapsed > frontier::fadeFrames(fade))) {
		return fail("the script state has a bad Frontier fade");
	}
	if (faded == 1) {
		f.fade = fade;
	}
	const auto moves = r.get(1);
	if (moves > frontier::kPersonSlots) {
		return fail("the script state has too many Frontier movements");
	}
	for (std::uint64_t i = 0; i < moves && !r.past; ++i) {
		const auto person = static_cast<std::uint16_t>(r.get(2));
		f.moves.push_back(frontier::Move{person, static_cast<std::uint32_t>(r.get(4))});
	}
	f.frame = r.get(8);
	f.movedOn = r.get(8);
	f.movedThen = static_cast<std::uint8_t>(r.get(1));
	const auto requested = r.get(1), scene = r.get(1), entry = r.get(2);
	if (requested > 1 || scene >= frontier::kSceneCount) {
		return fail("the script state has a bad Frontier scene request");
	}
	if (requested == 1) {
		f.request = frontier::SceneRequest{static_cast<std::uint8_t>(scene), static_cast<std::uint16_t>(entry)};
	}
	const auto sounds = r.get(1);
	for (std::uint64_t i = 0; i < sounds && i < kMostSounds && !r.past; ++i) {
		f.sounds.push_back(static_cast<std::uint16_t>(r.get(2)));
	}
	return {};
}

}  // namespace

void saveFrontier(std::vector<std::uint8_t> &out, const ScriptState &s) {
	saveHub(out, s);
	saveTower(out, s);
	put(out, s.frontier ? 1 : 0, 1);
	if (!s.frontier) {
		return;
	}
	const frontier::State &f = *s.frontier;
	put(out, f.scene, 1);
	put(out, f.file, 2);
	put(out, f.messages, 2);
	put(out, f.started ? 1 : 0, 1);
	put(out, f.closed ? 1 : 0, 1);
	for (const std::uint16_t v : f.shared) {
		put(out, v, 2);
	}
	put(out, f.contexts.size(), 1);
	for (const frontier::Context &c : f.contexts) {
		put(out, c.pc, 4);
		put(out, c.calls.size(), 1);
		for (const std::uint32_t r : c.calls) {
			put(out, r, 4);
		}
		for (const std::uint16_t v : c.locals) {
			put(out, v, 2);
		}
		for (const std::uint16_t v : c.extras) {
			put(out, v, 2);
		}
		put(out, static_cast<std::uint8_t>(c.compared), 1);
		put(out, static_cast<std::uint8_t>(c.until), 1);
		put(out, c.slot, 1);
		put(out, c.waitOn, 2);
		put(out, c.halfStep ? 1 : 0, 1);
		put(out, c.frames, 1);
		put(out, c.ended ? 1 : 0, 1);
	}
	saveScene(out, f);
	putFactory(out, f.factory);
	putCastle(out, f);
	putArcade(out, f);
	putFacilityBattle(out, f);
	putText(out, f);
	putEffects(out, f);
}

Result<void> loadFrontier(Reader &r, ScriptState &s) {
	if (auto hub = loadHub(r, s); !hub) {
		return hub;
	}
	if (auto tower = loadTower(r, s); !tower) {
		return tower;
	}
	const auto has = r.get(1);
	if (has > 1) {
		return fail("the script state has a bad Frontier mark");
	}
	if (has == 0) {
		return {};
	}
	frontier::State f;
	f.scene = static_cast<std::uint8_t>(r.get(1));
	f.file = static_cast<std::uint16_t>(r.get(2));
	f.messages = static_cast<std::uint16_t>(r.get(2));
	const auto started = r.get(1), closed = r.get(1);
	for (std::uint16_t &v : f.shared) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	const auto count = r.get(1);
	if (f.scene >= frontier::kSceneCount || started > 1 || closed > 1 || count > frontier::kContextCount ||
		(started == 0 && count != 0)) {
		return fail("the script state has a bad Frontier scene");
	}
	f.started = started == 1;
	f.closed = closed == 1;
	for (std::uint64_t i = 0; i < count && !r.past; ++i) {
		frontier::Context c;
		c.pc = static_cast<std::uint32_t>(r.get(4));
		const auto calls = r.get(1);
		if (calls > frontier::kCallDepth) {
			return fail(std::format("the script state has a Frontier script {} calls deep", calls));
		}
		for (std::uint64_t k = 0; k < calls; ++k) {
			c.calls.push_back(static_cast<std::uint32_t>(r.get(4)));
		}
		for (std::uint16_t &v : c.locals) {
			v = static_cast<std::uint16_t>(r.get(2));
		}
		for (std::uint16_t &v : c.extras) {
			v = static_cast<std::uint16_t>(r.get(2));
		}
		const auto compared = r.get(1), until = r.get(1), slot = r.get(1), waitOn = r.get(2), half = r.get(1),
				   frames = r.get(1), ended = r.get(1);
		if (compared > static_cast<std::uint8_t>(frontier::Compared::Greater) ||
			until > static_cast<std::uint8_t>(frontier::Until::Board) || slot >= frontier::kObjectSlots ||
			half > 1 || ended > 1) {
			return fail("the script state has a bad Frontier script");
		}
		c.compared = static_cast<frontier::Compared>(compared);
		c.until = static_cast<frontier::Until>(until);
		c.slot = static_cast<std::uint8_t>(slot);
		c.waitOn = static_cast<std::uint16_t>(waitOn);
		c.halfStep = half == 1;
		c.frames = static_cast<std::uint8_t>(frames);
		c.ended = ended == 1;
		f.contexts.push_back(std::move(c));
	}
	if (auto scene = loadScene(r, f); !scene) {
		return scene;
	}
	if (auto factory = getFactory(r, f.factory); !factory) {
		return factory;
	}
	if (auto castle = getCastle(r, f); !castle) {
		return castle;
	}
	if (auto arcade = getArcade(r, f); !arcade) {
		return arcade;
	}
	if (auto battle = getFacilityBattle(r, f); !battle) {
		return battle;
	}
	if (auto text = getText(r, f); !text) {
		return text;
	}
	if (auto effects = getEffects(r, f); !effects) {
		return effects;
	}
	s.frontier = std::move(f);
	return {};
}

}  // namespace pt::script::state_parts
