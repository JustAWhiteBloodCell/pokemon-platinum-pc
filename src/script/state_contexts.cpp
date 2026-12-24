#include "script/state_parts.h"

#include <algorithm>
#include <format>
#include <utility>

#include "formats/sound.h"
#include "script/movement.h"

namespace pt::script::state_parts {

void saveContexts(std::vector<std::uint8_t> &out, const ScriptState &s) {
	for (const std::uint16_t v : s.saved) {
		put(out, v, 2);
	}
	for (const std::uint16_t v : s.temporary) {
		put(out, v, 2);
	}
	out.insert(out.end(), s.flags.begin(), s.flags.end());
	out.insert(out.end(), s.temporaryFlags.begin(), s.temporaryFlags.end());
	put(out, s.contexts.size(), 4);
	for (const Context &c : s.contexts) {
		put(out, c.file, 2);
		put(out, c.messages, 2);
		put(out, c.entry, 2);
		put(out, c.position, 4);
		put(out, static_cast<std::uint8_t>(c.compare), 1);
		put(out, c.wait, 2);
		put(out, static_cast<std::uint8_t>(c.until), 1);
		put(out, c.answer, 2);
		put(out, c.stack.size(), 1);
		for (const std::uint32_t r : c.stack) {
			put(out, r, 4);
		}
	}
	put(out, s.sounds.size(), 4);
	for (const std::uint16_t v : s.sounds) {
		put(out, v, 2);
	}
	put(out, s.cries.size(), 4);
	for (const std::uint16_t v : s.cries) {
		put(out, v, 2);
	}
	put(out, s.chatter.empty() ? 0 : 1, 1);
	out.insert(out.end(), s.chatter.begin(), s.chatter.end());
	put(out, s.chatterRate, 2);
	put(out, s.microphoneOn ? 1 : 0, 1);
	put(out, s.removed.size(), 4);
	for (const std::uint16_t id : s.removed) {
		put(out, id, 2);
	}
	put(out, s.standIns.size(), 4);
	for (const StandInChange &c : s.standIns) {
		put(out, c.made ? 1 : 0, 1);
		put(out, c.x, 2);
		put(out, c.z, 2);
		put(out, c.camera ? 1 : 0, 1);
	}
	put(out, s.standIn ? 1 : 0, 1);
	std::array<std::uint8_t, script::watch::kSectionBytes> watch{};
	script::watch::writeSection(s.watch, watch);
	for (const std::uint8_t b : watch) {
		put(out, b, 1);
	}
	put(out, s.cutIn ? 1 : 0, 1);
	put(out, s.cutIn ? s.cutIn->slot : 0, 1);
	put(out, s.cutIn ? s.cutIn->species : 0, 2);
	put(out, s.cutIn ? s.cutIn->elapsed : 0, 2);
	put(out, s.outfitSpin ? 1 : 0, 1);
	put(out, s.outfitSpin ? s.outfitSpin->elapsed : 0, 2);
	put(out, s.contestOutfit ? 1 : 0, 1);
	put(out, s.mount ? 1 : 0, 1);
	put(out, s.mount ? s.mount->slot : 0, 1);
	put(out, s.mount ? s.mount->species : 0, 2);
	put(out, s.mount ? s.mount->elapsed : 0, 2);
	put(out, s.mount ? static_cast<std::uint8_t>(s.mount->kind) : 0, 1);
	put(out, s.surfAsked ? 1 : 0, 1);
	put(out, s.waterfallAsked ? 1 : 0, 1);
	put(out, s.climbAsked ? 1 : 0, 1);
	put(out, s.clearWeather ? 1 : 0, 1);
	put(out, s.playerShift ? 1 : 0, 1);
	for (const std::uint16_t v : s.playerShift.value_or(std::array<std::uint16_t, 3>{})) {
		put(out, v, 2);
	}
	put(out, s.breakEffect ? 1 : 0, 1);
	put(out, s.breakEffect ? s.breakEffect->kind : 0, 1);
	put(out, s.breakEffect ? s.breakEffect->variable : 0, 2);
	put(out, s.breakEffect ? s.breakEffect->elapsed : 0, 2);
	const PersonShake shake = s.personShake.value_or(PersonShake{});
	put(out, s.personShake ? 1 : 0, 1);
	for (const std::uint16_t v : {shake.person, shake.cycles, shake.speed, shake.x, shake.z, shake.elapsed}) {
		put(out, v, 2);
	}
	put(out, s.pauses.size(), 4);
	for (const PauseSet &p : s.pauses) {
		put(out, p.id, 2);
		put(out, p.paused ? 1 : 0, 1);
	}
	put(out, s.movementSets.size(), 4);
	for (const MovementSet &m : s.movementSets) {
		put(out, m.id, 2);
		put(out, m.code, 2);
	}
	put(out, s.placements.size(), 4);
	for (const Placement &pl : s.placements) {
		put(out, pl.id, 2);
		put(out, pl.x, 2);
		put(out, pl.y, 2);
		put(out, pl.z, 2);
		put(out, pl.facing, 1);
	}
	put(out, s.turns.size(), 4);
	for (const Turn &t : s.turns) {
		put(out, t.id, 2);
		put(out, t.facing, 1);
	}
	put(out, s.additions.size(), 4);
	for (const Addition &a : s.additions) {
		put(out, a.id, 2);
		put(out, a.after, 2);
	}
	put(out, s.warpChanges.size(), 4);
	for (const WarpChange &w : s.warpChanges) {
		put(out, w.index, 1);
		put(out, w.zone, 2);
	}
	put(out, s.fieldSeed ? 1 : 0, 1);
	put(out, s.fieldSeed.value_or(0), 4);
	put(out, s.templateMoves.size(), 4);
	for (const TemplateMove &t : s.templateMoves) {
		put(out, t.id, 2);
		put(out, t.x, 2);
		put(out, t.z, 2);
		put(out, static_cast<std::uint8_t>(t.what), 1);
		put(out, t.movement, 2);
	}
}

Result<void> loadContexts(Reader &r, ScriptState &s) {
	for (std::uint16_t &v : s.saved) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	for (std::uint16_t &v : s.temporary) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	for (std::uint8_t &b : s.flags) {
		b = static_cast<std::uint8_t>(r.get(1));
	}
	for (std::uint8_t &b : s.temporaryFlags) {
		b = static_cast<std::uint8_t>(r.get(1));
	}
	const auto count = r.get(4);
	if (count > kMostContexts) {
		return fail(std::format("the script state has {} contexts", count));
	}
	for (std::uint64_t i = 0; i < count && !r.past; ++i) {
		Context c;
		c.file = static_cast<std::uint16_t>(r.get(2));
		c.messages = static_cast<std::uint16_t>(r.get(2));
		c.entry = static_cast<std::uint16_t>(r.get(2));
		c.position = static_cast<std::uint32_t>(r.get(4));
		const auto compare = r.get(1);
		c.wait = static_cast<std::uint16_t>(r.get(2));
		const auto until = r.get(1);
		c.answer = static_cast<std::uint16_t>(r.get(2));
		const auto depth = r.get(1);
		if (compare > static_cast<std::uint8_t>(Compare::Greater) || until > static_cast<std::uint8_t>(kLastUntil) || depth > kCallDepth ||
			(until == static_cast<std::uint8_t>(Until::Sound) && c.answer >= kSoundPlayers)) {
			return fail("the script state has a comparison, a wait or a call stack out of range");
		}
		c.compare = static_cast<Compare>(compare);
		c.until = static_cast<Until>(until);
		for (std::uint64_t d = 0; d < depth; ++d) {
			c.stack.push_back(static_cast<std::uint32_t>(r.get(4)));
		}
		s.contexts.push_back(std::move(c));
	}
	const auto sounds = r.get(4);
	if (sounds > kMostSounds) {
		return fail(std::format("the script state has {} sounds waiting", sounds));
	}
	for (std::uint64_t i = 0; i < sounds && !r.past; ++i) {
		s.sounds.push_back(static_cast<std::uint16_t>(r.get(2)));
	}
	const auto cries = r.get(4);
	if (cries > kMostSounds) {
		return fail(std::format("the script state has {} cries waiting", cries));
	}
	for (std::uint64_t i = 0; i < cries && !r.past; ++i) {
		s.cries.push_back(static_cast<std::uint16_t>(r.get(2)));
	}
	const auto recorded = r.get(1);
	if (recorded > 1) {
		return fail("the script state has a bad mark of Chatot's recorded cry");
	}
	for (std::size_t i = 0; i < recorded * kChatterBytes && !r.past; ++i) {
		s.chatter.push_back(static_cast<std::uint8_t>(r.get(1)));
	}
	s.chatterRate = static_cast<std::uint16_t>(r.get(2));
	const auto microphone = r.get(1);
	if (microphone > 1) {
		return fail("the script state has a bad mark of the microphone");
	}
	s.microphoneOn = microphone == 1;
	const auto removed = r.get(4);
	if (removed > kMostSounds) {
		return fail(std::format("the script state has {} people to remove", removed));
	}
	for (std::uint64_t i = 0; i < removed && !r.past; ++i) {
		s.removed.push_back(static_cast<std::uint16_t>(r.get(2)));
	}
	const auto standIns = r.get(4);
	if (standIns > kMostSounds) {
		return fail(std::format("the script state has {} stand-in changes", standIns));
	}
	for (std::uint64_t i = 0; i < standIns && !r.past; ++i) {
		const auto made = r.get(1);
		StandInChange c;
		c.x = static_cast<std::uint16_t>(r.get(2));
		c.z = static_cast<std::uint16_t>(r.get(2));
		const auto camera = r.get(1);
		if (made > 1 || camera > 1 || (made == 0 && (c.x != 0 || c.z != 0))) {
			return fail("the script state has a bad stand-in change");
		}
		c.made = made == 1;
		c.camera = camera == 1;
		s.standIns.push_back(c);
	}
	const auto standIn = r.get(1);
	if (standIn > 1) {
		return fail("the script state has a bad stand-in mark");
	}
	s.standIn = standIn == 1;
	std::array<std::uint8_t, script::watch::kSectionBytes> watchBytes{};
	for (std::uint8_t &b : watchBytes) {
		b = static_cast<std::uint8_t>(r.get(1));
	}
	auto watch = script::watch::readSection(watchBytes);
	if (!watch) {
		return fail("the script state has a bad Pokétch");
	}
	s.watch = *watch;
	const auto hasCutIn = r.get(1);
	const auto cutInSlot = r.get(1);
	const auto cutInSpecies = r.get(2);
	const auto cutInElapsed = r.get(2);
	if (hasCutIn > 1 || cutInSlot >= kNoMember || cutInElapsed > kCutInFrames) {
		return fail("the script state has a bad cut-in");
	}
	const auto hasSpin = r.get(1);
	const auto spinElapsed = r.get(2);
	const auto outfit = r.get(1);
	if (hasSpin > 1 || spinElapsed > kOutfitSpinFrames || outfit > 1) {
		return fail("the script state has a bad outfit spin");
	}
	if (hasSpin == 1) {
		s.outfitSpin = OutfitSpin{static_cast<std::uint16_t>(spinElapsed)};
	}
	s.contestOutfit = outfit == 1;
	const auto hasMount = r.get(1);
	const auto mountSlot = r.get(1);
	const auto mountSpecies = r.get(2);
	const auto mountElapsed = r.get(2);
	const auto mountKind = r.get(1);
	const auto surfAsked = r.get(1);
	const auto waterfallAsked = r.get(1);
	const auto climbAsked = r.get(1);
	const auto clearWeather = r.get(1);
	const auto kind = static_cast<MountKind>(mountKind);
	const bool known = mountKind < kMountEnds.size();
	// A climb lasts as long as its wall; its frames are bounded only by the counter.
	const auto mountEnd = known ? kMountEnds[static_cast<std::size_t>(kind)] : std::nullopt;
	const bool inTime = !mountEnd || mountElapsed < *mountEnd;
	if (hasMount > 1 || mountSlot >= kNoMember || !known || !inTime || surfAsked > 1 || waterfallAsked > 1 ||
		climbAsked > 1 || clearWeather > 1) {
		return fail("the script state has a bad field move");
	}
	if (hasMount == 1) {
		s.mount = Mount{static_cast<std::uint8_t>(mountSlot), static_cast<std::uint16_t>(mountSpecies),
						static_cast<std::uint16_t>(mountElapsed), static_cast<MountKind>(mountKind)};
	}
	s.surfAsked = surfAsked == 1;
	s.waterfallAsked = waterfallAsked == 1;
	s.climbAsked = climbAsked == 1;
	s.clearWeather = clearWeather == 1;
	const auto shifted = r.get(1);
	std::array<std::uint16_t, 3> shift{};
	for (std::uint16_t &v : shift) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	if (shifted > 1 || (shifted == 0 && shift != std::array<std::uint16_t, 3>{})) {
		return fail("the script state has a bad shift of the player");
	}
	if (shifted == 1) {
		s.playerShift = shift;
	}
	const auto hasBreak = r.get(1);
	const auto breakKind = r.get(1);
	const auto breakVariable = r.get(2);
	const auto breakElapsed = r.get(2);
	if (hasBreak > 1 || breakKind >= breakKinds || breakElapsed >= kBreakFrames) {
		return fail("the script state has a bad break");
	}
	const auto hasShake = r.get(1);
	std::array<std::uint16_t, 6> shakeWords{};
	for (std::uint16_t &v : shakeWords) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	const PersonShake shake{shakeWords[0], shakeWords[1], shakeWords[2], shakeWords[3], shakeWords[4], shakeWords[5]};
	if (hasShake > 1 || (hasShake == 0 && shake != PersonShake{}) ||
		(hasShake == 1 && (shake.cycles == 0 || shake.speed % kShakeSpeedUnit != 0 || shake.speed == 0 ||
						   shake.elapsed >= shakeFrames(shake)))) {
		return fail("the script state has a bad shake");
	}
	if (hasShake == 1) {
		s.personShake = shake;
	}
	if (hasBreak == 1) {
		s.breakEffect = Break{static_cast<std::uint8_t>(breakKind), static_cast<std::uint16_t>(breakVariable),
							  static_cast<std::uint16_t>(breakElapsed)};
	}
	if (hasCutIn == 1) {
		s.cutIn = CutIn{static_cast<std::uint8_t>(cutInSlot), static_cast<std::uint16_t>(cutInSpecies),
						static_cast<std::uint16_t>(cutInElapsed)};
	}
	const auto pauses = r.get(4);
	if (pauses > kMostSounds) {
		return fail(std::format("the script state has {} pauses", pauses));
	}
	for (std::uint64_t i = 0; i < pauses && !r.past; ++i) {
		PauseSet p;
		p.id = static_cast<std::uint16_t>(r.get(2));
		const auto paused = r.get(1);
		if (paused > 1) {
			return fail("the script state has a bad pause");
		}
		p.paused = paused == 1;
		s.pauses.push_back(p);
	}
	const auto sets = r.get(4);
	if (sets > kMostSounds) {
		return fail(std::format("the script state has {} movement changes", sets));
	}
	for (std::uint64_t i = 0; i < sets && !r.past; ++i) {
		MovementSet m;
		m.id = static_cast<std::uint16_t>(r.get(2));
		m.code = static_cast<std::uint16_t>(r.get(2));
		s.movementSets.push_back(m);
	}
	const auto placements = r.get(4);
	if (placements > kMostSounds) {
		return fail(std::format("the script state has {} placements", placements));
	}
	for (std::uint64_t i = 0; i < placements && !r.past; ++i) {
		Placement pl;
		pl.id = static_cast<std::uint16_t>(r.get(2));
		pl.x = static_cast<std::uint16_t>(r.get(2));
		pl.y = static_cast<std::uint16_t>(r.get(2));
		pl.z = static_cast<std::uint16_t>(r.get(2));
		pl.facing = static_cast<std::uint8_t>(r.get(1));
		if (pl.facing >= kFacings) {
			return fail("the script state has a placement with a bad facing");
		}
		s.placements.push_back(pl);
	}
	const auto turns = r.get(4);
	if (turns > kMostSounds) {
		return fail(std::format("the script state has {} turns", turns));
	}
	for (std::uint64_t i = 0; i < turns && !r.past; ++i) {
		const Turn t{static_cast<std::uint16_t>(r.get(2)), static_cast<std::uint8_t>(r.get(1))};
		if (t.facing >= kFacings) {
			return fail("the script state has a turn with a bad facing");
		}
		s.turns.push_back(t);
	}
	const auto additions = r.get(4);
	if (additions > kMostSounds) {
		return fail(std::format("the script state has {} people to place", additions));
	}
	for (std::uint64_t i = 0; i < additions && !r.past; ++i) {
		Addition a;
		a.id = static_cast<std::uint16_t>(r.get(2));
		a.after = static_cast<std::uint16_t>(r.get(2));
		s.additions.push_back(a);
	}
	const auto warpChanges = r.get(4);
	if (warpChanges > kMostSounds) {
		return fail(std::format("the script state has {} warp changes", warpChanges));
	}
	for (std::uint64_t i = 0; i < warpChanges && !r.past; ++i) {
		WarpChange w;
		const auto index = r.get(1);
		w.zone = static_cast<std::uint16_t>(r.get(2));
		if (index >= kWarpsChanged) {
			return fail("the script state changes a warp past the fourth");
		}
		w.index = static_cast<std::uint8_t>(index);
		s.warpChanges.push_back(w);
	}
	const auto seeded = r.get(1);
	const auto seed = static_cast<std::uint32_t>(r.get(4));
	if (seeded > 1 || (seeded == 0 && seed != 0)) {
		return fail("the script state has a damaged generator state");
	}
	if (seeded == 1) {
		s.fieldSeed = seed;
	}
	const auto templateMoves = r.get(4);
	if (templateMoves > kMostSounds) {
		return fail(std::format("the script state has {} template moves", templateMoves));
	}
	for (std::uint64_t i = 0; i < templateMoves && !r.past; ++i) {
		TemplateMove t;
		t.id = static_cast<std::uint16_t>(r.get(2));
		t.x = static_cast<std::uint16_t>(r.get(2));
		t.z = static_cast<std::uint16_t>(r.get(2));
		const auto what = r.get(1);
		t.movement = static_cast<std::uint16_t>(r.get(2));
		if (what > static_cast<std::uint8_t>(TemplateMove::What::Facing)) {
			return fail("the script state has a bad template change");
		}
		t.what = static_cast<TemplateMove::What>(what);
		s.templateMoves.push_back(t);
	}
	return {};
}

}  // namespace pt::script::state_parts
