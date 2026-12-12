#include "script/state.h"

#include <algorithm>
#include <format>
#include <utility>

#include "formats/sound.h"
#include "script/movement.h"

namespace pt::script {

namespace {

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

constexpr std::array<std::uint8_t, 4> kMagic{'P', 'T', 'S', 'C'};
constexpr std::uint32_t kVersion = 146;
// The message's marks, a bit each in one byte.
constexpr std::uint8_t kOtherGlyphsBit = 1, kAtOnceBit = 2;
// More contexts or waiting sounds than these in a save is damage, not a state the game reaches.
constexpr std::uint32_t kMostContexts = 64;
constexpr std::uint32_t kMostSounds = 4096;

// FNV-1a: enough to catch damage, not meant against tampering.
std::uint32_t checksum(std::span<const std::uint8_t> bytes) {
	std::uint32_t hash = 2166136261u;
	for (const std::uint8_t byte : bytes) {
		hash = (hash ^ byte) * 16777619u;
	}
	return hash;
}

constexpr unsigned kByteBits = 8;
// The bytes around the body: the magic and version before it, the checksum after it.
constexpr int kVersionBytes = 4, kChecksumBytes = 4;

void put(std::vector<std::uint8_t> &out, std::uint64_t value, int bytes) {
	for (int i = 0; i < bytes; ++i) {
		out.push_back(static_cast<std::uint8_t>(value >> (kByteBits * static_cast<unsigned>(i))));
	}
}

// Flags packed in one byte, the first in bit 0.
std::uint8_t packed(std::initializer_list<bool> bits) {
	unsigned byte = 0, at = 0;
	for (const bool b : bits) {
		byte |= (b ? 1u : 0u) << at++;
	}
	return static_cast<std::uint8_t>(byte);
}

// Unpacks `byte` into `bits`, the first from bit 0; false when a bit past them is set.
bool unpack(std::uint64_t byte, std::initializer_list<bool *> bits) {
	unsigned at = 0;
	for (bool *b : bits) {
		*b = (byte >> at++ & 1) != 0;
	}
	return byte >> at == 0;
}

// Reads that fail once past the end, so a short or damaged save is refused rather than read beyond.
struct Reader {
	std::span<const std::uint8_t> bytes;
	std::size_t at = 0;
	bool past = false;

	std::uint64_t get(int count) {
		if (past || bytes.size() - at < static_cast<std::size_t>(count)) {
			past = true;
			return 0;
		}
		std::uint64_t value = 0;
		for (int i = 0; i < count; ++i) {
			value |= std::uint64_t{bytes[at++]} << (kByteBits * static_cast<unsigned>(i));
		}
		return value;
	}
};

template <class State> auto slot(State &s, std::uint16_t id) -> decltype(&s.saved[0]) {
	if (id >= kFirstSaved && id < kFirstSaved + savedCount) {
		return &s.saved[static_cast<std::size_t>(id - kFirstSaved)];
	}
	if (id >= kFirstTemporary && id < kFirstTemporary + kTemporaryCount) {
		return &s.temporary[static_cast<std::size_t>(id - kFirstTemporary)];
	}
	return nullptr;
}

// The byte and bit of a flag, or null for an id outside both ranges. Bit n % 8 of byte n / 8, low bit first.
template <class State> auto flagByte(State &s, std::uint16_t id, std::uint8_t &bit) -> decltype(&s.flags[0]) {
	bit = static_cast<std::uint8_t>(1u << (id % kByteBits));
	if (id < savedFlagCount) {
		return &s.flags[id / kByteBits];
	}
	if (id >= kFirstTemporaryFlag && id < kFirstTemporaryFlag + kTemporaryFlagCount) {
		return &s.temporaryFlags[static_cast<std::size_t>(id - kFirstTemporaryFlag) / kByteBits];
	}
	return nullptr;
}

}  // namespace

Result<std::uint16_t> variable(const ScriptState &s, std::uint16_t id) {
	const std::uint16_t *v = slot(s, id);
	if (v == nullptr) {
		return fail(std::format("no variable {:#x}", id));
	}
	return *v;
}

Result<void> giftTaken(ScriptState &s, bool added) {
	if (!s.gift) {
		return fail("no Pokémon is being given");
	}
	s.gift.reset();
	s.giftAdded = added;
	return {};
}

Result<void> chooseStarter(ScriptState &s, std::uint8_t cursor) {
	if (!s.starterScreen) {
		return fail("no starter screen is open");
	}
	if (cursor >= kStarters.size()) {
		return fail(std::format("the starter screen has no cursor {}", cursor));
	}
	s.starterPick = kStarters[cursor];
	s.starterScreen = false;
	return {};
}

Result<void> choosePartyMember(ScriptState &s, std::optional<std::uint8_t> slot) {
	if (!s.partyScreen) {
		return fail("no party screen is open");
	}
	if (slot && *slot >= kPartySize) {
		return fail(std::format("the party has no slot {}", *slot));
	}
	s.partyPick = slot.value_or(kNoPartyPick);
	s.partyScreen = false;
	return {};
}

Result<void> nameChosen(ScriptState &s, bool written) {
	if (!s.naming || s.naming->closed) {
		return fail("no naming screen is open");
	}
	s.naming->closed = true;
	s.naming->written = written;
	return {};
}

Result<void> tradeMade(ScriptState &s, std::uint16_t given, std::uint16_t received, std::vector<std::uint16_t> nickname,
					   std::vector<std::uint16_t> trainerName) {
	if (!s.tradeDemo || s.tradeDemo->made) {
		return fail("no trade is asked for");
	}
	if (nickname.size() > kTradeNameLength || trainerName.size() > kTradeNameLength) {
		return fail("a trade's name is too long for the demo");
	}
	TradeDemo &d = *s.tradeDemo;
	d.made = true;
	d.given = given;
	d.received = received;
	d.nickname = std::move(nickname);
	d.trainerName = std::move(trainerName);
	return {};
}

void tradeFrame(ScriptState &s) {
	if (!s.tradeDemo || !s.tradeDemo->made) {
		return;
	}
	if (++s.tradeDemo->frames >= kTradeFrames - 1) {
		s.tradeDemo.reset();
	}
}

Result<void> setVariable(ScriptState &s, std::uint16_t id, std::uint16_t value) {
	std::uint16_t *v = slot(s, id);
	if (v == nullptr) {
		return fail(std::format("no variable {:#x}", id));
	}
	*v = value;
	return {};
}

Result<std::uint16_t> value(const ScriptState &s, std::uint16_t operand) {
	// Past the temporaries the game's lookup finds no variable and the operand is the number itself
	// (game-scripts.md, Values).
	if (operand < kFirstSaved || operand >= kFirstTemporary + kTemporaryCount) {
		return operand;
	}
	return variable(s, operand);
}

Result<bool> flag(const ScriptState &s, std::uint16_t id) {
	std::uint8_t bit = 0;
	const std::uint8_t *byte = flagByte(s, id, bit);
	if (byte == nullptr) {
		return fail(std::format("no flag {:#x}", id));
	}
	return id != 0 && (*byte & bit) != 0;
}

Result<void> setFlag(ScriptState &s, std::uint16_t id, bool on) {
	std::uint8_t bit = 0;
	std::uint8_t *byte = flagByte(s, id, bit);
	if (byte == nullptr) {
		return fail(std::format("no flag {:#x}", id));
	}
	if (id == 0) {
		return {};
	}
	*byte = static_cast<std::uint8_t>(on ? *byte | bit : *byte & ~bit);
	return {};
}

std::vector<std::uint8_t> save(const ScriptState &s) {
	std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
	put(out, kVersion, kVersionBytes);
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
	put(out, s.watch, 1);
	put(out, s.watchApps, 4);
	put(out, s.cutIn ? 1 : 0, 1);
	put(out, s.cutIn ? s.cutIn->slot : 0, 1);
	put(out, s.cutIn ? s.cutIn->species : 0, 2);
	put(out, s.cutIn ? s.cutIn->elapsed : 0, 2);
	put(out, s.mount ? 1 : 0, 1);
	put(out, s.mount ? s.mount->slot : 0, 1);
	put(out, s.mount ? s.mount->species : 0, 2);
	put(out, s.mount ? s.mount->elapsed : 0, 2);
	put(out, s.mount ? static_cast<std::uint8_t>(s.mount->kind) : 0, 1);
	put(out, s.surfAsked ? 1 : 0, 1);
	put(out, s.waterfallAsked ? 1 : 0, 1);
	put(out, s.climbAsked ? 1 : 0, 1);
	put(out, s.clearWeather ? 1 : 0, 1);
	put(out, s.breakEffect ? 1 : 0, 1);
	put(out, s.breakEffect ? s.breakEffect->kind : 0, 1);
	put(out, s.breakEffect ? s.breakEffect->variable : 0, 2);
	put(out, s.breakEffect ? s.breakEffect->elapsed : 0, 2);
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
	put(out, s.items.size(), 4);
	for (const ItemChange &c : s.items) {
		put(out, c.item, 2);
		put(out, c.n, 2);
		put(out, c.take ? 1 : 0, 1);
	}
	put(out, s.seals.size(), 4);
	for (const SealChange &c : s.seals) {
		put(out, c.seal, 1);
		put(out, static_cast<std::uint16_t>(c.n), 2);
	}
	put(out, s.seenSpecies.size(), 4);
	for (const std::uint16_t species : s.seenSpecies) {
		put(out, species, 2);
	}
	put(out, s.message ? 1 : 0, 1);
	put(out, s.message ? s.message->bank : 0, 2);
	put(out, s.message ? s.message->index : 0, 2);
	put(out, s.message ? (s.message->otherGlyphs ? kOtherGlyphsBit : 0) | (s.message->atOnce ? kAtOnceBit : 0) : 0, 1);
	put(out, s.held ? 1 : 0, 1);
	put(out, s.turnToPlayer ? 1 : 0, 1);
	for (const Text t : s.buffers) {
		put(out, static_cast<std::uint8_t>(t), 1);
	}
	for (const std::uint16_t v : s.bufferValues) {
		put(out, v, 2);
	}
	for (const BufferNumber &n : s.bufferNumbers) {
		put(out, n.value, 4);
		put(out, n.digits, 1);
		put(out, static_cast<std::uint8_t>(n.pad), 1);
	}
	put(out, s.gender, 1);
	put(out, s.number, 2);
	put(out, s.calling ? 1 : 0, 1);
	put(out, s.moves.size(), 2);
	for (const MoveRequest &m : s.moves) {
		put(out, m.object, 2);
		put(out, m.steps.size(), 2);
		for (const MoveStep &st : m.steps) {
			put(out, st.action, 2);
			put(out, st.count, 2);
		}
	}
	put(out, s.moving, 1);
	put(out, s.trainerMusic ? 1 : 0, 1);
	put(out, s.trainerMusic.value_or(0), 2);
	put(out, s.battle ? 1 : 0, 1);
	const BattleRequest b = s.battle.value_or(BattleRequest{});
	put(out, b.enemy1, 2);
	put(out, b.partner, 2);
	put(out, b.enemy2, 2);
	put(out, b.wildSpecies, 2);
	put(out, b.wildLevel, 1);
	put(out, s.battleResult, 4);
	put(out, s.windowOpen ? 1 : 0, 1);
	put(out, s.board ? 1 : 0, 1);
	const Board sign = s.board.value_or(Board{});
	put(out, sign.style, 1);
	put(out, sign.picture, 2);
	put(out, sign.request, 1);
	put(out, sign.frames, 1);
	put(out, s.settleTalker ? 1 : 0, 1);
	put(out, s.turnPlayer ? 1 : 0, 1);
	put(out, s.turnPlayer.value_or(0), 1);
	put(out, s.choice ? 1 : 0, 1);
	put(out, s.choice.value_or(0), 1);
	put(out, s.shop ? 1 : 0, 1);
	put(out, s.shop && s.shop->byBadges ? 1 : 0, 1);
	put(out, s.shop ? s.shop->list : 0, 2);
	put(out, s.warpTo ? 1 : 0, 1);
	put(out, s.warpTo ? s.warpTo->zone : 0, 2);
	put(out, s.warpTo ? s.warpTo->x : 0, 2);
	put(out, s.warpTo ? s.warpTo->z : 0, 2);
	put(out, s.warpTo ? s.warpTo->facing : 0, 1);
	put(out, s.menu ? 1 : 0, 1);
	const Menu menu = s.menu.value_or(Menu{});
	put(out, menu.x, 1);
	put(out, menu.y, 1);
	put(out, menu.cursor, 1);
	put(out, menu.cancel ? 1 : 0, 1);
	put(out, menu.variable, 2);
	put(out, menu.bank, 2);
	put(out, menu.shown ? 1 : 0, 1);
	put(out, menu.age, 2);
	put(out, packed({menu.fromRight, menu.fromBottom, menu.list, menu.own, menu.moveNames}), 1);
	put(out, menu.columns, 1);
	put(out, menu.top, 1);
	put(out, menu.keptIn ? 1 : 0, 1);
	put(out, menu.keptIn ? (*menu.keptIn)[0] : 0, 2);
	put(out, menu.keptIn ? (*menu.keptIn)[1] : 0, 2);
	put(out, menu.options.size(), 1);
	for (const MenuOption &o : menu.options) {
		put(out, o.entry, 2);
		put(out, o.value, 2);
		put(out, o.help, 1);
	}
	put(out, s.fade ? 1 : 0, 1);
	const Fade fade = s.fade.value_or(Fade{});
	put(out, fade.in ? 1 : 0, 1);
	put(out, fade.white ? 1 : 0, 1);
	put(out, fade.steps, 2);
	put(out, fade.stepFrames, 2);
	put(out, fade.elapsed, 4);
	put(out, s.heal ? 1 : 0, 1);
	put(out, s.playerChanges, 2);
	put(out, s.playerChange ? 1 : 0, 1);
	put(out, s.playerChange.value_or(0), 2);
	put(out, s.healMachine ? 1 : 0, 1);
	put(out, s.healMachine.value_or(0), 1);
	for (const std::uint32_t left : s.playing) {
		put(out, left, 4);
	}
	put(out, s.soundCycles, 4);
	put(out, s.jingleWait, 1);
	put(out, s.musicPaused ? 1 : 0, 1);
	put(out, s.musicStopped ? 1 : 0, 1);
	put(out, s.music ? 1 : 0, 1);
	put(out, s.music.value_or(0), 2);
	put(out, s.section12Mark ? 1 : 0, 1);
	for (const auto *bits : {&s.frontierClears.records, &s.frontierClears.ones}) {
		for (const std::uint8_t cleared : *bits) {
			put(out, cleared, 1);
		}
	}
	for (const std::uint8_t bits : {s.frontierClears.factory, s.frontierClears.hall, s.frontierClears.castle,
									s.frontierClears.arcade}) {
		put(out, bits, 1);
	}
	put(out, s.lift ? 1 : 0, 1);
	put(out, s.raise ? 1 : 0, 1);
	for (const std::uint32_t w : s.journal) {
		put(out, w, 4);
	}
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
		}
	}
	put(out, s.musicVolume.from, 1);
	put(out, s.musicVolume.to, 1);
	put(out, s.musicVolume.ticks, 2);
	put(out, s.musicVolume.left, 2);
	put(out, s.soundTick ? 1 : 0, 1);
	put(out, s.musicStarts, 1);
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
	put(out, s.coins ? 1 : 0, 1);
	put(out, s.coins.value_or(0), 2);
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
	put(out, s.tutorCosts ? 1 : 0, 1);
	const ScriptState::TutorCosts costs = s.tutorCosts.value_or(ScriptState::TutorCosts{});
	put(out, costs.x, 1);
	put(out, costs.y, 1);
	put(out, costs.move, 2);
	for (const std::uint8_t c : costs.costs) {
		put(out, c, 1);
	}
	put(out, s.trendyWords ? 1 : 0, 1);
	put(out, s.trendyWords.value_or(0), 4);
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
	put(out, s.naming ? 1 : 0, 1);
	put(out, naming.slot, 1);
	put(out, naming.closed ? 1 : 0, 1);
	put(out, naming.written ? 1 : 0, 1);
	put(out, s.liftUp ? 1 : 0, 1);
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
	const ScriptState::MoneyBox coins = s.coinBox.value_or(ScriptState::MoneyBox{});
	put(out, s.coinBox ? 1 : 0, 1);
	put(out, coins.x, 1);
	put(out, coins.y, 1);
	put(out, coins.redraws, 1);
	put(out, s.rideLift ? 1 : 0, 1);
	put(out, s.rideLift ? s.rideLift->row : 0, 1);
	put(out, s.rideLift ? s.rideLift->floor : 0, 1);
	const PropAnimation prop = s.propAnimation.value_or(PropAnimation{});
	put(out, s.propAnimation ? 1 : 0, 1);
	put(out, prop.animation, 1);
	put(out, prop.set, 1);
	put(out, prop.elapsed, 2);
	put(out, s.marsh.balls, 2);
	put(out, s.marsh.steps, 2);
	for (const std::uint8_t byte : s.marsh.record) {
		put(out, byte, 1);
	}
	put(out, s.goodsShop ? 1 : 0, 1);
	put(out, s.goodsShop ? s.goodsShop->kind : 0, 1);
	put(out, s.goodsShop ? s.goodsShop->list : 0, 1);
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
	put(out, s.sail ? 1 : 0, 1);
	put(out, s.sail ? s.sail->kind : 0, 1);
	put(out, s.sail ? s.sail->facing : 0, 1);
	put(out, s.sail ? s.sail->zone : 0, 2);
	put(out, s.sail ? s.sail->x : 0, 2);
	put(out, s.sail ? s.sail->z : 0, 2);
	put(out, s.walkways ? 1 : 0, 1);
	put(out, s.walkways ? s.walkways->room : 0, 1);
	put(out, s.walkways ? s.walkways->rotation : 0, 1);
	const bool turning = s.walkways && s.walkways->turn;
	put(out, turning ? 1 : 0, 1);
	put(out, turning ? s.walkways->turn->kind : 0, 1);
	put(out, turning ? s.walkways->turn->elapsed : 0, 2);
	put(out, s.giratinaForms ? 1 : 0, 1);
	put(out, s.giratinaForms ? static_cast<std::uint8_t>(*s.giratinaForms) : 0, 1);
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
	put(out, s.treePose ? 1 : 0, 1);
	put(out, s.treePose.value_or(0), 1);
	put(out, s.screen ? static_cast<std::uint8_t>(*s.screen) : 0, 1);
	put(out, s.screenVariable, 2);
	put(out, s.screenFrames, 2);
	put(out, s.propRounds ? 1 : 0, 1);
	put(out, s.propRounds ? s.propRounds->elapsed : 0, 2);
	put(out, s.propRounds && s.propRounds->parked ? 1 : 0, 1);
	put(out, s.propRounds && s.propRounds->zone ? 1 : 0, 1);
	put(out, s.propRounds ? s.propRounds->zone.value_or(0) : 0, 2);
	put(out, s.mysteryGiftGiven ? 1 : 0, 1);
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
	put(out, checksum(out), kChecksumBytes);
	return out;
}

Result<ScriptState> load(std::span<const std::uint8_t> bytes) {
	constexpr std::size_t kFraming = kMagic.size() + std::size_t{kVersionBytes} + std::size_t{kChecksumBytes};
	if (bytes.size() < kFraming ||
		!std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) {
		return fail("not a script state");
	}
	const auto body = bytes.first(bytes.size() - std::size_t{kChecksumBytes});
	Reader end{bytes, bytes.size() - std::size_t{kChecksumBytes}};
	if (end.get(kChecksumBytes) != checksum(body)) {
		return fail("the script state is damaged");
	}
	Reader r{body, kMagic.size()};
	if (r.get(kVersionBytes) != kVersion) {
		return fail("a script state of another version");
	}
	ScriptState s;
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
	const auto watch = r.get(1);
	const auto watchApps = r.get(4);
	if (watch > (kWatchGiven | kWatchAppMarkedBit) || watchApps >> kWatchAppCount != 0) {
		return fail("the script state has a bad Pokétch");
	}
	s.watch = static_cast<std::uint8_t>(watch);
	s.watchApps = static_cast<std::uint32_t>(watchApps);
	const auto hasCutIn = r.get(1);
	const auto cutInSlot = r.get(1);
	const auto cutInSpecies = r.get(2);
	const auto cutInElapsed = r.get(2);
	if (hasCutIn > 1 || cutInSlot >= kNoMember || cutInElapsed > kCutInFrames) {
		return fail("the script state has a bad cut-in");
	}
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
	const auto hasBreak = r.get(1);
	const auto breakKind = r.get(1);
	const auto breakVariable = r.get(2);
	const auto breakElapsed = r.get(2);
	if (hasBreak > 1 || breakKind >= breakKinds || breakElapsed >= kBreakFrames) {
		return fail("the script state has a bad break");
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
	const auto items = r.get(4);
	if (items > kMostSounds) {
		return fail(std::format("the script state has {} bag changes waiting", items));
	}
	for (std::uint64_t i = 0; i < items && !r.past; ++i) {
		ItemChange change{static_cast<std::uint16_t>(r.get(2)), static_cast<std::uint16_t>(r.get(2))};
		const auto take = r.get(1);
		if (take > 1) {
			return fail("the script state has a bad bag change");
		}
		change.take = take == 1;
		s.items.push_back(change);
	}
	const auto sealChanges = r.get(4);
	if (sealChanges > kMostSounds) {
		return fail(std::format("the script state has {} seal changes waiting", sealChanges));
	}
	for (std::uint64_t i = 0; i < sealChanges && !r.past; ++i) {
		const SealChange change{static_cast<std::uint8_t>(r.get(1)), static_cast<std::int16_t>(r.get(2))};
		if (change.seal == 0 || change.seal > kSealKinds) {
			return fail("the script state has a bad seal change");
		}
		s.seals.push_back(change);
	}
	const auto seen = r.get(4);
	if (seen > kMostSounds) {
		return fail(std::format("the script state has {} species to mark seen", seen));
	}
	for (std::uint64_t i = 0; i < seen && !r.past; ++i) {
		const auto species = static_cast<std::uint16_t>(r.get(2));
		if (species == 0 || species > kLastSpecies) {
			return fail("the script state has a bad species to mark seen");
		}
		s.seenSpecies.push_back(species);
	}
	const auto shown = r.get(1);
	const auto bank = static_cast<std::uint16_t>(r.get(2));
	const auto index = static_cast<std::uint16_t>(r.get(2));
	const auto messageMarks = r.get(1);
	const Message message{bank, index, (messageMarks & kOtherGlyphsBit) != 0, (messageMarks & kAtOnceBit) != 0};
	if (shown > 1 || messageMarks > (kOtherGlyphsBit | kAtOnceBit) || (shown == 0 && message != Message{})) {
		return fail("the script state has a damaged message");
	}
	if (shown == 1) {
		s.message = message;
	}
	const auto held = r.get(1);
	const auto turn = r.get(1);
	if (held > 1 || turn > 1) {
		return fail("the script state has a damaged hold or turn");
	}
	s.held = held == 1;
	s.turnToPlayer = turn == 1;
	for (Text &t : s.buffers) {
		const auto v = r.get(1);
		if (v > static_cast<std::uint8_t>(kLastText)) {
			return fail("the script state has a message buffer out of range");
		}
		t = static_cast<Text>(v);
	}
	for (std::uint16_t &v : s.bufferValues) {
		v = static_cast<std::uint16_t>(r.get(2));
	}
	for (BufferNumber &n : s.bufferNumbers) {
		n.value = static_cast<std::uint32_t>(r.get(4));
		n.digits = static_cast<std::uint8_t>(r.get(1));
		const auto pad = r.get(1);
		if (pad > static_cast<std::uint8_t>(kLastNumberPad)) {
			return fail("the script state has a number's padding out of range");
		}
		n.pad = static_cast<NumberPad>(pad);
	}
	const auto gender = r.get(1);
	if (gender > 1) {
		return fail("the script state has a gender out of range");
	}
	s.gender = static_cast<std::uint8_t>(gender);
	s.number = static_cast<std::uint16_t>(r.get(2));
	const auto calling = r.get(1);
	if (calling > 1) {
		return fail("the script state has a call flag out of range");
	}
	s.calling = calling == 1;
	const auto requests = r.get(2);
	for (std::uint64_t i = 0; i < requests && !r.past; ++i) {
		MoveRequest m;
		m.object = static_cast<std::uint16_t>(r.get(2));
		const auto steps = r.get(2);
		if (steps > kMovementMostSteps) {
			return fail("the script state has a movement list too long");
		}
		for (std::uint64_t k = 0; k < steps; ++k) {
			MoveStep st;
			st.action = static_cast<std::uint16_t>(r.get(2));
			st.count = static_cast<std::uint16_t>(r.get(2));
			if (!action(st.action)) {
				return fail("the script state has a movement action with no meaning");
			}
			m.steps.push_back(st);
		}
		s.moves.push_back(std::move(m));
	}
	s.moving = static_cast<std::uint8_t>(r.get(1));
	const auto music = r.get(1);
	const auto trainer = static_cast<std::uint16_t>(r.get(2));
	if (music > 1 || (music == 0 && trainer != 0)) {
		return fail("the script state has a bad trainer music request");
	}
	if (music == 1) {
		s.trainerMusic = trainer;
	}
	const auto fighting = r.get(1);
	BattleRequest b;
	b.enemy1 = static_cast<std::uint16_t>(r.get(2));
	b.partner = static_cast<std::uint16_t>(r.get(2));
	b.enemy2 = static_cast<std::uint16_t>(r.get(2));
	b.wildSpecies = static_cast<std::uint16_t>(r.get(2));
	b.wildLevel = static_cast<std::uint8_t>(r.get(1));
	if (fighting > 1 || (fighting == 0 && b != BattleRequest{})) {
		return fail("the script state has a bad battle request");
	}
	if (fighting == 1) {
		s.battle = b;
	}
	s.battleResult = static_cast<std::uint32_t>(r.get(4));
	const auto open = r.get(1);
	if (open > 1) {
		return fail("the script state has a bad window flag");
	}
	s.windowOpen = open == 1;
	const auto built = r.get(1);
	Board board;
	board.style = static_cast<std::uint8_t>(r.get(1));
	board.picture = static_cast<std::uint16_t>(r.get(2));
	board.request = static_cast<std::uint8_t>(r.get(1));
	board.frames = static_cast<std::uint8_t>(r.get(1));
	if (built > 1 || (built == 0 && board != Board{}) || board.style > kBuiltBoardMostStyle ||
		board.request > boardRequest::kOpen || board.frames > kBoardFrames) {
		return fail("the script state has a bad signboard");
	}
	if (built == 1) {
		s.board = board;
	}
	const auto settle = r.get(1);
	if (settle > 1) {
		return fail("the script state has a bad settle flag");
	}
	s.settleTalker = settle == 1;
	const auto turning = r.get(1), facing = r.get(1);
	if (turning > 1 || facing >= kFacings || (turning == 0 && facing != 0)) {
		return fail("the script state has a bad turn of the player");
	}
	if (turning == 1) {
		s.turnPlayer = static_cast<std::uint8_t>(facing);
	}
	const auto asking = r.get(1), cursor = r.get(1);
	if (asking > 1 || cursor > 1 || (asking == 0 && cursor != 0)) {
		return fail("the script state has a bad YES/NO menu");
	}
	if (asking == 1) {
		s.choice = static_cast<std::uint8_t>(cursor);
	}
	const auto shopOn = r.get(1), byBadges = r.get(1), shopList = r.get(2);
	if (shopOn > 1 || byBadges > 1 || (shopOn == 0 && (byBadges != 0 || shopList != 0)) || shopList >= kShopLists ||
		(byBadges == 1 && shopList != 0)) {
		return fail("the script state has a bad shop");
	}
	if (shopOn == 1) {
		s.shop = Shop{byBadges == 1, static_cast<std::uint16_t>(shopList)};
	}
	const auto warping = r.get(1);
	const WarpTo to{static_cast<std::uint16_t>(r.get(2)), static_cast<std::uint16_t>(r.get(2)),
					static_cast<std::uint16_t>(r.get(2)), static_cast<std::uint8_t>(r.get(1))};
	if (warping > 1 || to.facing >= kFacings || (warping == 0 && to != WarpTo{})) {
		return fail("the script state has a bad warp");
	}
	if (warping == 1) {
		s.warpTo = to;
	}
	const auto menuOn = r.get(1);
	Menu menu;
	menu.x = static_cast<std::uint8_t>(r.get(1));
	menu.y = static_cast<std::uint8_t>(r.get(1));
	menu.cursor = static_cast<std::uint8_t>(r.get(1));
	const auto cancel = r.get(1);
	menu.variable = static_cast<std::uint16_t>(r.get(2));
	menu.bank = static_cast<std::uint16_t>(r.get(2));
	const auto menuShown = r.get(1);
	menu.age = static_cast<std::uint16_t>(r.get(2));
	const auto edges = r.get(1);
	const bool edgesKnown = unpack(edges, {&menu.fromRight, &menu.fromBottom, &menu.list, &menu.own, &menu.moveNames});
	menu.columns = static_cast<std::uint8_t>(r.get(1));
	menu.top = static_cast<std::uint8_t>(r.get(1));
	const auto keptOn = r.get(1);
	const auto keptTop = static_cast<std::uint16_t>(r.get(2)), keptRow = static_cast<std::uint16_t>(r.get(2));
	if (keptOn == 1) {
		menu.keptIn = std::array<std::uint16_t, 2>{keptTop, keptRow};
	}
	const auto options = r.get(1);
	if (keptOn > 1) {
		return fail("the script state has a bad choice menu");
	}
	if (menuOn > 1 || cancel > 1 || menuShown > 1 || !edgesKnown || menu.columns == 0 || options > kMenuMostOptions) {
		return fail("the script state has a bad choice menu");
	}
	menu.cancel = cancel == 1;
	menu.shown = menuShown == 1;
	for (std::uint64_t i = 0; i < options && !r.past; ++i) {
		const auto entry = static_cast<std::uint16_t>(r.get(2));
		const auto optionValue = static_cast<std::uint16_t>(r.get(2));
		menu.options.push_back(MenuOption{entry, optionValue, static_cast<std::uint8_t>(r.get(1))});
	}
	if ((menuOn == 0 && menu != Menu{}) || (menuOn == 1 && !menu.options.empty() && menu.cursor >= menu.options.size() &&
											 menu.shown)) {
		return fail("the script state has a bad choice menu");
	}
	if (menuOn == 1) {
		s.menu = std::move(menu);
	}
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
	s.playerChanges = static_cast<std::uint16_t>(r.get(2));
	const auto changing = r.get(1), change = r.get(2), machine = r.get(1), balls = r.get(1);
	if (heal > 1 || changing > 1 || (changing == 0 && change != 0) || machine > 1 || (machine == 0 && balls != 0)) {
		return fail("the script state has a bad request to the party or the player");
	}
	s.heal = heal == 1;
	if (changing == 1) {
		s.playerChange = static_cast<std::uint16_t>(change);
	}
	if (machine == 1) {
		s.healMachine = static_cast<std::uint8_t>(balls);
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
	for (std::uint8_t *bits : {&s.frontierClears.factory, &s.frontierClears.hall, &s.frontierClears.castle,
							   &s.frontierClears.arcade}) {
		*bits = static_cast<std::uint8_t>(r.get(1));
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
	for (std::uint32_t &w : s.journal) {
		w = static_cast<std::uint32_t>(r.get(4));
	}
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
		if (d.tag == 0 || (d.animation > 1 && d.animation != kDoorStill) || d.elapsed > kDoorFrames) {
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
	if (const auto has = r.get(1), coins = r.get(2); has > 1) {
		return fail("the script state has bad coins");
	} else if (has == 1) {
		s.coins = static_cast<std::uint16_t>(coins);
	}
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
	if (const auto hasWords = r.get(1), learned = r.get(4); hasWords > 1) {
		return fail("the script state has bad trendy words");
	} else if (hasWords == 1) {
		s.trendyWords = static_cast<std::uint32_t>(learned);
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
	if (std::ranges::any_of(s.accessories, [](std::uint8_t c) { return c > kAccessoryMax; }) ||
		std::ranges::any_of(s.backdrops, [](std::uint8_t d) { return d > kBackdropNotOwned; })) {
		return fail("the script state has a bad Fashion Case");
	}
	const auto hasTrade = r.get(1);
	const auto trade = r.get(1);
	const auto partyScreen = r.get(1);
	const auto hasPick = r.get(1);
	const auto partyPick = r.get(1);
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
	if (hasTrade > 1 || trade >= kTradeCount || partyScreen > 1 || hasPick > 1 ||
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
	if (naming > 1 || namedSlot >= kPartySize || closed > 1 || written > 1 || (closed == 0 && written == 1) ||
		(naming == 0 && (namedSlot | closed | written) != 0)) {
		return fail("the script state has a bad naming screen");
	}
	if (naming == 1) {
		s.naming = Naming{static_cast<std::uint8_t>(namedSlot), closed == 1, written == 1};
	}
	const auto liftUp = r.get(1);
	if (liftUp > 1) {
		return fail("the script state has a bad lift");
	}
	s.liftUp = liftUp == 1;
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
	const auto coinsOpen = r.get(1), coinsX = r.get(1), coinsY = r.get(1), coinRedraws = r.get(1);
	if (coinsOpen > 1) {
		return fail("the script state has a bad coins box");
	}
	const auto lifted = r.get(1), liftRow = r.get(1), liftFloor = r.get(1);
	if (lifted > 1 || liftRow >= kLiftRows || liftFloor >= kLiftFloors) {
		return fail("the script state has a bad lift");
	}
	const auto animated = r.get(1), propAnimation = r.get(1), propSet = r.get(1), propElapsed = r.get(2);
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
	if (goodsOpen == 1) {
		s.goodsShop = GoodsShop{static_cast<std::uint8_t>(goodsKind), static_cast<std::uint8_t>(goodsList)};
	}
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
	const auto riding = r.get(1), rideFrom = r.get(1), rideTo = r.get(1), aboard = r.get(1);
	if (riding > 1 || rideFrom >= kTramStops || rideTo >= kTramStops || aboard > 1) {
		return fail("the script state has a bad tram ride");
	}
	if (riding == 1) {
		s.tramRide = TramRide{static_cast<std::uint8_t>(rideFrom), static_cast<std::uint8_t>(rideTo), aboard == 1};
	}
	const auto sailing = r.get(1), sailKind = r.get(1), sailFacing = r.get(1);
	const auto sailZone = r.get(2), sailX = r.get(2), sailZ = r.get(2);
	if (sailing > 1 || sailKind >= kSailKinds || sailFacing >= kFacings) {
		return fail("the script state has a bad trip");
	}
	if (sailing == 1) {
		s.sail = Sail{static_cast<std::uint8_t>(sailKind), static_cast<std::uint8_t>(sailFacing),
					  static_cast<std::uint16_t>(sailZone), static_cast<std::uint16_t>(sailX), static_cast<std::uint16_t>(sailZ)};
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
	const auto posed = r.get(1), pose = r.get(1);
	if (posed > 1 || pose > kTreePoseUsual || (posed == 0 && pose != 0)) {
		return fail("the script state has a bad pose at a berry tree");
	}
	if (posed == 1) {
		s.treePose = static_cast<std::uint8_t>(pose);
	}
	if (const auto opened = r.get(1); opened > static_cast<std::uint8_t>(kLastScreen)) {
		return fail("the script state has a bad screen open");
	} else if (opened != 0) {
		s.screen = static_cast<Screen>(opened);
	}
	s.screenVariable = static_cast<std::uint16_t>(r.get(2));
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
	const auto propFrames = propAnimationFrames(static_cast<std::uint8_t>(propSet));
	if (animated > 1 || (animated == 1 && (propSet == 0 || propElapsed >= propFrames))) {
		return fail("the script state has a bad prop animation");
	}
	if (animated == 1) {
		s.propAnimation = PropAnimation{static_cast<std::uint8_t>(propAnimation), static_cast<std::uint8_t>(propSet),
										static_cast<std::uint16_t>(propElapsed)};
	}
	if (lifted == 1) {
		s.rideLift = ScriptState::Lift{static_cast<std::uint8_t>(liftRow), static_cast<std::uint8_t>(liftFloor)};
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
	if (s.soundCycles >= formats::sound::updateCycles) {
		return fail("the script state's sound clock is past an update");
	}
	if (r.past || r.at != body.size()) {
		return fail("the script state has the wrong length");
	}
	return s;
}

}  // namespace pt::script
