#include <algorithm>
#include <array>
#include <limits>
#include <memory>
#include <tuple>
#include <utility>

#include "apps/battle_screen_begins.h"
#include "apps/battle_screen_halts.h"
#include "apps/battle_screen_parts.h"
#include "apps/battle_screen_stages.h"
#include "formats/move_animation.h"
#include "formats/particles.h"
#include "formats/sound.h"
#include "fs/tree.h"

// A move's animation in the battle screen (docs/design/move-pictures.md): read from the ROM as it starts, dropped as
// it ends.
namespace pt::apps::battle_parts {

namespace {

constexpr const char *kSoundArchive = "data/sound/pl_sound_data.sdat";

}  // namespace

std::optional<WholeScript> readWhole(rom::Bytes script, formats::move_animation::Form form, bool foe, const fs::Archive &effects,
									 bool atPartner) {
	auto steps = formats::move_animation::stepsOf(script, form, foe, atPartner);
	if (!steps || !MovePictures::whole(*steps)) {
		return std::nullopt;
	}
	WholeScript out{std::move(*steps), {}};
	for (const std::uint32_t number : MovePictures::filesOf(out.script)) {
		const auto bytes = effects.member(number);
		auto effect = bytes ? formats::particles::read(*bytes) : std::unexpected(bytes.error());
		if (!effect) {
			return std::nullopt;
		}
		out.files[number] = std::make_shared<const formats::particles::Effect>(std::move(*effect));
	}
	return out;
}

namespace {

// Frames from a script's end to the hit, as Tackle and Scratch have them in the game.
constexpr std::uint32_t kAfterPictures = 12;

// The pictures of a script's own backgrounds, or none if one can't be read.
std::optional<decltype(MoveUse::backgrounds)> readBackgrounds(std::span<const formats::move_animation::Step> script, const fs::Tree &tree,
															 const Pacing &pacing) {
	decltype(MoveUse::backgrounds) out;
	for (const std::int32_t number : MovePictures::backgroundsOf(script)) {
		if (!pacing.moveTables) {
			return std::nullopt;
		}
		const MoveBackground &of = pacing.moveTables->backgrounds[static_cast<std::size_t>(number)];
		for (std::size_t side = 0; side < of.screens.size(); ++side) {
			if (side != 0 && of.screens[side] == of.screens[0]) {
				out[number][side] = out[number][0];
				continue;
			}
			auto picture = assets::moveBackground(tree, of.tiles, of.screens[side], of.colours);
			if (!picture) {
				return std::nullopt;
			}
			out[number][side] = std::make_shared<const formats::Image>(std::move(*picture));
		}
	}
	return out;
}

// The flat pictures of a script, or none if one can't be read.
std::optional<decltype(MoveUse::flats)> readFlats(std::span<const formats::move_animation::Step> script, const fs::Tree &tree) {
	decltype(MoveUse::flats) out;
	for (const FlatFiles &files : MovePictures::flatsOf(script)) {
		auto read = assets::moveCells(tree, files.tiles, files.colours, files.cells, files.sequences);
		if (!read) {
			return std::nullopt;
		}
		FlatArt art{{}, std::move(read->animations)};
		for (formats::Image &cell : read->cells) {
			art.cells.push_back(std::make_shared<const formats::Image>(std::move(cell)));
		}
		out[files] = std::make_shared<const FlatArt>(std::move(art));
	}
	return out;
}

// The stripes of task 83, or none if they can't be read: the left half of their picture, at which the game goes round.
BackgroundPlay::Picture readShine(const fs::Tree &tree) {
	constexpr std::uint32_t kAcross = 256;
	const auto whole = assets::moveBackground(tree, kShineFiles.tiles, kShineFiles.screens[0], kShineFiles.colours);
	if (!whole || whole->width < kAcross) {
		return nullptr;
	}
	formats::Image half{kAcross, whole->height, {}};
	constexpr std::size_t kDot = 4;
	for (std::size_t row = 0; row < whole->height; ++row) {
		const auto from = std::span(whole->rgba).subspan(row * whole->width * kDot, kAcross * kDot);
		half.rgba.insert(half.rgba.end(), from.begin(), from.end());
	}
	return std::make_shared<const formats::Image>(std::move(half));
}

// None for a move that is not drawn whole, or whose script can't be read: it keeps its sounds.
std::optional<MovePictures> readPictures(const Beat &asked, bool doubles, const fs::Tree &tree, const sim::battle::Data &data,
										 const Crier &crier, const Pacing &pacing) {
	using formats::move_animation::Form;
	const bool scene = asked.kind == Beat::Kind::Scene;	 // the battle's own, which is no move
	auto scripts = tree.archive(scene ? formats::move_animation::kBattleArchive : formats::move_animation::kArchive);
	auto effects = tree.archive(formats::particles::kMoveArchive);
	const auto script = scripts ? scripts->member(asked.number) : std::unexpected(scripts.error());
	if (!script || !effects) {
		return std::nullopt;
	}
	const bool second = asked.entry != 0;
	const Form form = second ? Form::Second : Form::First;
	const bool foe = asked.side % 2 == 1, atPartner = !scene && doubles && asked.other == (asked.side ^ 2u);
	auto read = readWhole(*script, form, foe, *effects, atPartner);
	if (!read && atPartner) {
		read = readWhole(*script, form, foe, *effects);	 // its way at a foe is drawn
	}
	const auto battler = [](std::uint8_t b) { return static_cast<std::uint8_t>(b % MovePictures::kBattlers); };
	auto backgrounds = read ? readBackgrounds(read->script, tree, pacing) : std::nullopt;
	auto flats = read ? readFlats(read->script, tree) : std::nullopt;
	if (!read || !backgrounds || !flats) {
		return std::nullopt;
	}
	if (scene) {
		return std::optional<MovePictures>(std::in_place, std::move(read->script), std::move(read->files),
										   MoveUse{.attacker = battler(asked.side), .target = battler(asked.side), .doubles = doubles});
	}
	auto shine = MovePictures::shines(read->script) ? readShine(tree) : nullptr;
	if (shine == nullptr && MovePictures::shines(read->script)) {
		return std::nullopt;
	}
	// The script's target is the user itself for a move at the user, its side or the field (move-pictures.md, Commands).
	using sim::battle::Target;
	const std::uint16_t at = asked.number < data.moves.size() ? data.moves[asked.number].target : std::uint16_t{0};
	const bool own = std::ranges::any_of(std::array{Target::User, Target::UserSide, Target::Field},
										 [&](Target t) { return at == static_cast<std::uint16_t>(t); });
	// What goes on the foes' side is theirs (Spikes), though the battle has its user as the target.
	const bool across = at == static_cast<std::uint16_t>(Target::FoeSide) && asked.other % 2 == asked.side % 2;
	const std::uint8_t target = own ? asked.side : across ? static_cast<std::uint8_t>(asked.side ^ 1u) : asked.other;
	const bool keeps = asked.number >= data.moves.size() || (data.moves[asked.number].flags & formats::move::kKeepsHpBoxes) != 0;
	const TwoTurnShown *twoTurn = twoTurnShown(data, static_cast<std::uint16_t>(asked.number));
	const bool goes = twoTurn != nullptr && twoTurn->gone.has_value(), back = second && goes;  // it strikes from where it went
	const bool noShadows = asked.number < data.moves.size() && (data.moves[asked.number].flags & formats::move::kNoShadows) != 0;
	const std::uint32_t lead = MovePictures::leadOf(read->script);
	return std::optional<MovePictures>(std::in_place, std::move(read->script), std::move(read->files),
									   MoveUse{.attacker = battler(asked.side), .target = battler(target),
											   .doubles = doubles, .lead = lead,
											   .cryFrames = crier.frames, .tables = pacing.moveTables,
											   .sounds = pacing.soundFrames, .noShadows = noShadows, .keepsHpBoxes = keeps,
											   .backgrounds = std::move(*backgrounds), .shine = std::move(shine),
											   .flats = std::move(*flats), .middles = flatMiddles(doubles), .told = asked.stat, .away = back, .goes = goes && !second});
}

Tint tintOf(MoveTint tint) { return {tint.colour, tint.strength}; }

}  // namespace

Crier crierOf(const Battler &battler, const Pacing &pacing) {
	Crier out{cryOf(battler), 0};
	out.frames = pacing.cryFrames ? pacing.cryFrames(out.number) : 0;
	return out;
}

void readSoundFrames(Pacing &pacing, const fs::Tree &tree) {
	namespace sound = formats::sound;
	if (auto lengths = soundLengths(tree)) {
		pacing.soundFrames = [of = std::move(lengths->sounds)](std::uint16_t number) -> double {
			const auto length = of(number);
			if (!length || !*length) {
				return 0;
			}
			const auto updates = (*length)->updates;
			return updates ? *updates * double{sound::updateCycles} / sound::frameCycles : std::numeric_limits<double>::infinity();
		};
	}
	const auto data = tree.file(kSoundArchive);
	auto archive = data ? sound::Archive::read(*data) : std::unexpected(data.error());
	if (!archive) {
		return;
	}
	// The cry's wave itself: its sequence's length is rounded up to the sequencer's ticks.
	pacing.cryFrames = [archive = std::move(*archive)](std::uint16_t number) -> double {
		const std::size_t bank = sound::cryBank(number);
		if (bank >= archive.banks().size() || !archive.banks()[bank]) {
			return 0;
		}
		const std::uint16_t waves = archive.banks()[bank]->waveArchives[0];
		if (waves >= archive.waveArchives().size() || !archive.waveArchives()[waves]) {
			return 0;
		}
		const auto file = archive.file(*archive.waveArchives()[waves]);
		const auto read = file ? sound::readWaveArchive(*file) : std::unexpected(file.error());
		// A sample lasts `timer` ticks of the half-speed clock.
		return read && !read->empty() ? 2.0 * read->front().timer * static_cast<double>(read->front().samples.size()) / sound::frameCycles : 0;
	};
}

void stepPictures(std::optional<Beat> &asked, std::optional<MovePictures> &moving, bool doubles, const fs::Tree &tree,
				  const sim::battle::Data &data, std::span<const Battler> battlers, const Pacing &pacing) {
	if (asked) {
		const Beat now = *std::exchange(asked, std::nullopt);
		moving = readPictures(now, doubles, tree, data, now.side < battlers.size() ? crierOf(battlers[now.side], pacing) : Crier{},
							  pacing);
	}
	if (moving) {
		moving->frame();
		if (moving->ended() && moving->sinceEnd() >= kAfterPictures) {
			moving.reset();
		}
	}
}

void tellBefore(const StageTeller &teller, const sim::battle::Turn &turn, std::size_t i, std::span<std::uint16_t> hp,
				const sim::battle::Data &data, const MoveSounds *sounds) {
	tellHalts(teller, turn, i, hp);
	sim::battle::Action caller = turn.actions[i];
	const bool told = i > 0 && turn.actions[i - 1].battler == caller.battler && turn.actions[i - 1].calledBy != 0;  // one action a target or a strike
	if (caller.calledBy == 0 || told) {
		return;
	}
	// The line stays this long where there is no animation, as Mirror Move's is none; the pictures' end holds its own part.
	constexpr std::uint32_t kHold = 40;
	caller.move = std::exchange(caller.calledBy, std::uint16_t{0});
	const auto pictures = picturesFor(sounds, teller.pacing, data, caller);
	const std::uint32_t hold = !teller.scene() ? teller.pacing.statusNoScene : pictures ? kHold - kAfterPictures : kHold;
	const std::uint8_t by = caller.battler;
	const Battler &who = teller.who(by);
	const Beat says = usedLine(caller, teller.form(by));
	playUsed(teller.beats, line(teller.text, teller.pacing, says.bank, says.entry, by, hold, battlerName(who, teller.text).size()),
			 soundsFor(sounds, teller.pacing, data, caller), crierOf(who, teller.pacing), by, pictures);
}

void stageMove(BattleStage &stage, const std::optional<MovePictures> &moving) {
	if (!moving) {
		return;
	}
	std::array<bool, 4> gone{};
	for (std::size_t b = 0; b < stage.pokemon.size(); ++b) {
		gone[b % gone.size()] = stage.pokemon[b].hidden;
		const auto [right, down] = moving->moved(b);
		stage.pokemon[b].right = right;
		stage.pokemon[b].down = down;
		std::tie(stage.pokemon[b].wide, stage.pokemon[b].high) = moving->stretched(b);
		stage.pokemon[b].aboutMiddle = moving->stretchedAboutMiddle(b);
		stage.pokemon[b].turn = moving->turned(b).angle;
		stage.pokemon[b].turnAbout = moving->turned(b).about;
		stage.pokemon[b].turnLower = moving->turned(b).lower;
		stage.pokemon[b].sunk = moving->sunk(b);
		stage.pokemon[b].risen = moving->risen(b);
		if (const auto hidden = moving->hidden(b)) {
			stage.pokemon[b].hidden = *hidden;
		}
		if (moving->tint(b).strength != 0) {
			stage.pokemon[b].tint = tintOf(moving->tint(b));
		}
	}
	for (const PokemonDouble &d : moving->doubles()) {
		if (d.battler < gone.size() && gone[d.battler]) {
			continue;  // no Pokémon of its own there
		}
		stage.doubles.push_back({d.battler, d.at[0], d.at[1], d.wide, d.high, d.own, d.under, d.grey, d.fromFoot, d.behind, tintOf(d.tint),
								 d.rows != nullptr ? std::span<const std::int8_t>(*d.rows) : std::span<const std::int8_t>{}});
	}
	for (const FlatPlay::Picture &f : moving->flats()) {
		stage.flats.push_back({f.cell, f.shown.at, {f.shown.size, f.shown.high != 0 ? f.shown.high : f.shown.size}, f.shown.turn, f.shown.mirrored, f.shown.behind, f.shown.light.own, f.shown.light.under});
	}
	stage.flash = moving->flash();
	if (const auto shine = moving->shine(); shine && moving->use().shine) {
		stage.cover = StageCover{moving->use().attacker, moving->use().shine, shine->left, shine->own, shine->under};
	}
	if (const auto water = moving->water().shown(); water && moving->water().picture()) {
		stage.water = {moving->water().picture(), water->at, water->own, water->under};
	}
	stage.noShadows = moving->hidesShadows();
	if (moving->hidesHpBoxes()) {
		stage.hpBoxes.fill(std::nullopt);
	}
	const bool own = moving->background().picture() != nullptr;
	const auto at = moving->background().at();
	stage.ground = moving->ground() - (own ? 0 : at[0]);
	stage.groundDown = own ? 0 : -at[1];
	stage.backdrop = tintOf(moving->backdrop());
	stage.shut = moving->shut();
	stage.grey = moving->grey();
	stage.instead = moving->background().picture();
	stage.insteadAt = at;
	for (std::size_t row = 0; row < stage.insteadBent.size(); ++row) {
		stage.insteadBent[row] = static_cast<std::int8_t>(moving->background().bentAt(row));
	}
	stage.over = [&moving](formats::Image &out) { moving->draw(out); };
}

std::optional<std::uint8_t> goneBy(const sim::battle::Data &data, const sim::battle::Action &action) {
	constexpr std::uint8_t kPlaces = 3;
	if (dragsOut(data, action)) {
		return action.target & kPlaces;
	}
	const std::uint16_t effect = action.move < data.moves.size() ? data.moves[action.move].effect : std::uint16_t{0};
	const bool leaves = effect == raw(sim::battle::Effect::Teleport) || effect == raw(sim::battle::Effect::BatonPass);
	return leaves ? std::optional(static_cast<std::uint8_t>(action.battler & kPlaces)) : std::nullopt;
}

}  // namespace pt::apps::battle_parts
