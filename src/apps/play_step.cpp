// Game::step: one frame of the field, its message and its scripts.

#include "apps/play.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <format>
#include <map>
#include <memory>
#include <numbers>
#include <numeric>
#include <set>
#include <utility>

#include "apps/pt_zone_draw.h"
#include "assets/zone_people.h"
#include "formats/gamescript.h"
#include "formats/sound.h"
#include "formats/species.h"
#include "rom/bytes.h"
#include "script/looks.h"
#include "script/score.h"
#include "script/shop.h"
#include "sim/eggs.h"
#include "sim/map_block.h"
#include "sim/mart.h"
#include "sim/medicine.h"
#include "sim/new_game.h"
#include "sim/options.h"
#include "sim/trade.h"
#include "apps/play_parts.h"

namespace pt::apps {

using rom::Error;
using rom::Result;
using namespace parts;

// One frame of the field, in phases: the message box, the scripts, what they changed, the field's step, what is heard,
// and what the step ends on.
rom::Result<void> Game::frame(const sim::FieldInput &input, bool confirm, bool held, Starts starts) {
	if (!field_) {
		return std::unexpected(Error{"no rules loaded"});
	}
	const sim::FieldInput before = std::exchange(held_, input);
	if (scripts_.legend) {
		passSecond_ = scripts_.legend->frame % 2 != 0;  // 763's scene counts its frames from a pass's first
	}
	if (!std::exchange(passSecond_, !passSecond_)) {
		const bool down = held || input.run;
		passNew_ = down && !passHeld_;
		passHeld_ = down;
	}
	if (wild_.battle || wild_.doubles || wild_.evolving) {
		heard_ = {};
		return {};
	}
	sim::FieldState state = state_;
	script::ScriptState scripts = scripts_;
	MessageBox box = box_;
	std::vector<std::uint16_t> sounds;
	const bool noted = scripts.fieldNote;
	auto press = stepMessage(box, scripts, input, before, confirm, passHeld_, sounds);
	if (!press) {
		return std::unexpected(press.error());
	}
	if (auto ran = runScripts(state, scripts, box, *press, input, before, starts); !ran) {
		return ran;
	}
	sim::wild::State wild = wild_;
	if (auto taken = takeScriptChanges(state, scripts, wild); !taken) {
		return taken;
	}
	Garden garden = garden_;
	if (auto changed = takeTreeChanges(garden, scripts, talkedPatch(state), growth_); !changed) {
		return changed;
	}
	const std::optional<std::uint16_t> giftWord = std::exchange(scripts.giftWord, std::nullopt).or_else([&] {
		return giftWord_;
	});
	PoffinCase poffinCase = poffinCase_;
	if (auto taken = takePoffins(poffinCase, scripts); !taken) {
		return taken;
	}
	// The field's message holds the player, and so does the frame a board's script ends on: up held there reads the
	// board again on the next one, with no step into it between (talking.md, Signboards).
	const bool boardEnds = scripts.board && !scripts_.contexts.empty() && scripts.contexts.empty();
	sim::FieldInput pad = noted || boardEnds ? sim::FieldInput{} : input;
	pad.shift = !noted && input.run && !before.run;  // a new B press: the bike's gear (field-movement.md, The bicycle)
	const bool battling = wild.battle || wild.doubles;
	// The Distortion World plays its own frames and walk where it has them (play_distortion.cpp).
	auto torn = battling ? rom::Result<std::optional<sim::FieldState>>(std::nullopt)
						 : distortionStep(state, scripts, pad, sounds);
	if (!torn) {
		return std::unexpected(torn.error());
	}
	// A ride of the Canalave Gym's lifts plays in place of the step (play_map_block.cpp).
	if (!*torn && !battling) {
		*torn = liftStep(state, scripts, sounds);
	}
	// So does a push of the Veilstone Gym's bags, and its slide.
	if (!*torn && !battling) {
		*torn = bagStep(state, scripts, pad, sounds);
	}
	auto next = *torn ? rom::Result<sim::FieldState>(std::move(**torn))
			  : battling ? rom::Result<sim::FieldState>(state)
						 : field_->step(state, pad, scripts);
	if (!next) {
		return std::unexpected(next.error());
	}
	if (auto entered = enterFrom(state, *next, scripts); !entered) {
		return entered;
	}
	// A filled hole's zone script (boulder-holes.md), with flag 0x9AD once all three holes are filled.
	if (const auto hole = std::exchange(next->holeScript, std::nullopt)) {
		if (sim::allFilled(next->distortion)) {
			if (auto set = script::setFlag(scripts, sim::kAllFilledFlag, true); !set) {
				return std::unexpected(Error{set.error().message});
			}
		}
		if (auto started = world_->startScript(*next, scripts, files_, *hole); !started) {
			return std::unexpected(started.error());
		}
	}
	liftAfter(state, *next, scripts, sounds);
	Heard heard = heardOf(state, *next, scripts, std::move(sounds));
	keepBoxes(*next, scripts);
	if (auto scented = endScent(*next, scripts, wild); !scented) {
		return scented;
	}
	auto shown = boxFor(scripts, box);
	if (!shown) {
		return std::unexpected(shown.error());
	}
	if (shown->shown != box.shown && !scripts.legend) {
		passNew_ = false;  // the press that opened a box does not speed it (re/options.md, Text speed in the field)
	}
	std::uint8_t eggSteps = eggSteps_;
	sim::day_care::DayCare dayCare = dayCare_;
	sim::Twister twister = twister_;
	if (auto ended = endStep(state, *next, scripts, wild, eggSteps, dayCare, twister, starts); !ended) {
		return ended;
	}
	if (auto after = distortionAfter(state, *next, scripts); !after) {
		return after;
	}
	sim::clock::Stored clock = clock_;
	if (auto ticked = tickField(state, *next, scripts, garden, clock); !ticked) {
		return ticked;
	}
	if (next->zone != state.zone) {
		sim::wild::entered(wild, *wildWorld_, next->zone);
	}
	state_ = std::move(*next);
	clock_ = clock;
	hour_ = clock_.last.hour;  // the stored hour, as most of the game reads it
	date_ = {clock_.last.year, clock_.last.month, clock_.last.day};
	wild_ = std::move(wild);
	garden_ = std::move(garden);
	poffinCase_ = poffinCase;
	giftWord_ = giftWord;
	eggSteps_ = eggSteps;
	dayCare_ = dayCare;
	twister_ = twister;
	scripts_ = std::move(scripts);
	phrase_.trendy = scripts_.trendyWords.value_or(phrase_.trendy);  // 637's (script-commands/600-699.md)
	box_ = *shown;
	box_.frame = frameOf(scripts_.options);
	heard_ = std::move(heard);
	return {};
}

// The message box's frame: its letters printed, a page turned with A (the field's own message also with B), and the
// field's message closed. Whether A is left for the scripts and the field. keyHeld: A or B as the pass read them.
rom::Result<bool> Game::stepMessage(MessageBox &box, script::ScriptState &scripts, const sim::FieldInput &input,
									const sim::FieldInput &before, bool confirm, bool keyHeld,
									std::vector<std::uint16_t> &sounds) {
	bool press = confirm;
	const std::uint8_t each = sim::options::letterFrames(sim::options::fromWord(scripts.options).at(sim::options::Row::TextSpeed));
	const bool fresh = confirm || (input.run && !before.run);
	// The field's own message (Y's) turns its pages with B too (field-movement.md, The bicycle).
	const bool noted = scripts.fieldNote;
	if (noted) {
		press = fresh;
	} else if (scripts.legend) {
		// 763's scene's messages take B as well, as the printer sees it: on the frame after the keys are read, once the
		// last letter's wait has brought it to the page's end (tools/harness/menu_legend_draws.py).
		press = box.fresh && box.wait == 0;
	}
	if (box.shown && (!box.printed() || (scripts.legend && box.wait > 0))) {
		printFrame(box, each, keyHeld, passNew_ && !box.shown->unhurried);
		press = false;
	} else if (press && box.shown && !box.out()) {
		++box.page;
		auto page = pageOf(box);
		if (!page) {
			return std::unexpected(page.error());
		}
		box.breaks = std::move(page->breaks);
		box.scroll = page->scrolls ? kScrollFrames : 0;
		box.letters = 0;
		box.wait = static_cast<std::uint8_t>(each == 1 ? kTurnWait - 1 : kTurnWait);
		if (!box.shown->unhurried) {
			box.sped = page->scrolls ? 0 : kSpedAfter;
		}
		if (scripts.legend) {
			// Its first letter prints on the next frame: the press it turned with was read a frame before.
			box.wait = 1;
			box.sped = 0;
		}
		box.held = keyHeld;
		box.fresh = passNew_;
		press = false;
		sounds.push_back(kPageSound);
		// The page sound holds its player like a script's sound, so a 75 after it waits for it.
		auto length = soundOf_(kPageSound);
		if (!length) {
			return std::unexpected(length.error());
		}
		if (*length) {
			if (auto started = script::startSound(scripts, **length); !started) {
				return std::unexpected(Error{started.error().message});
			}
		}
	} else {
		box.held = keyHeld;
		box.fresh = passNew_;
	}
	if (noted) {
		// Out, the field's message closes with A, B or a new direction.
		const bool turned = (input.dx != 0 && input.dx != before.dx) || (input.dz != 0 && input.dz != before.dz);
		if (box.shown && box.out() && (press || turned)) {
			scripts.message.reset();
			scripts.windowOpen = false;
			scripts.fieldNote = false;
		}
		press = false;
	}
	return press;
}

rom::Result<bool> Game::trainerSight(const sim::FieldState &state, script::ScriptState &scripts) {
	// The trainer's data's battle kind, its byte 0x10 (trainers.md): not 0 for a double trainer.
	constexpr std::uint32_t kBattleKindMask = 0xFF;
	constexpr std::ptrdiff_t kTwoAble = 2;
	const bool twoAble = std::ranges::count_if(wild_.party, sim::battle::able) >= kTwoAble;
	const sim::TrainerDoubled doubled = [&](std::uint16_t trainer) -> rom::Result<bool> {
		const auto kind = trainerKind_(trainer);
		if (!kind) {
			return std::unexpected(Error{std::format("trainer {} has no data", trainer)});
		}
		return (*kind & kBattleKindMask) != 0;
	};
	auto sight = world_->sight(state, scripts, twoAble, doubled);
	if (!sight) {
		return std::unexpected(sight.error());
	}
	// Kind 2's dark rooms: a trainer the player faces (map-blocks.md, Kind 2).
	if (!*sight && scripts.hearthomeBlock) {
		auto dark = sim::map_block::darkSight(*world_, state, scripts);
		if (!dark) {
			return std::unexpected(dark.error());
		}
		if (*dark) {
			*sight = sim::Sight{sim::SightKind::One, {**dark}};
		}
	}
	if (!*sight || std::ranges::any_of((*sight)->seen, [&](const sim::Seen &seen) {
			return std::ranges::contains(scripts.refused.trainers, seen.index);
		})) {
		return false;
	}
	for (std::size_t slot = 0; slot < (*sight)->seen.size(); ++slot) {
		const sim::Seen &seen = (*sight)->seen[slot];
		const auto person =
			std::ranges::find_if(state.people, [&](const sim::Person &p) { return p.index == seen.index; });
		if (person == state.people.end()) {
			return std::unexpected(Error{"the sight test named a person not in the field"});
		}
		scripts.sightings[slot] = script::ScriptState::Sighting{
			seen.distance, static_cast<std::uint8_t>(seen.direction), person->script, seen.trainer,
			static_cast<script::SightKind>((*sight)->kind), seen.index, false};
	}
	if (auto started = world_->startScript(state, scripts, files_, sim::kSightScript); !started) {
		return std::unexpected(started.error());
	}
	return true;
}

// The zone's level scripts, a talk, then the scripts' step, the people they move and a warp they make.
rom::Result<void> Game::runScripts(sim::FieldState &state, script::ScriptState &scripts, const MessageBox &box,
								   bool press, const sim::FieldInput &input, const sim::FieldInput &before,
								   Starts starts) {
	const bool taken = press && box.out();  // by 763's scene, whose last page's key this is
	// On an idle frame the zone's level script rows come first; a script they start is all the frame checks
	// (field-movement.md, Level scripts). The walk out of a door is not idle: talking waits too.
	const bool may = starts == Starts::Any && !state.partyUse && !state.doorExit;
	press = press && starts == Starts::Any && !state.doorExit;
	if (scripts.contexts.empty() && !box.shown && may) {
		auto row = world_->levelScript(state.zone, sim::LevelKind::Rows, scripts);
		if (!row) {
			return std::unexpected(row.error());
		}
		if (*row && !std::ranges::contains(scripts.refused.scripts, **row)) {
			if (auto started = world_->startScript(state, scripts, files_, **row); !started) {
				return std::unexpected(started.error());
			}
			press = false;
		}
	}
	// Trainer sight comes next, on the same idle frames (trainer-sight.md); a sighting is all the frame checks.
	if (scripts.contexts.empty() && !box.shown && may) {
		auto seen = trainerSight(state, scripts);
		if (!seen) {
			return std::unexpected(seen.error());
		}
		press = press && !*seen;
	}
	// A board the player pushes up against is read before A is, also while one closes (talking.md, Signboards).
	if (input.dz < 0 && (!box.shown || scripts.board) && may) {
		auto read = world_->readBoard(state, scripts, files_);
		if (!read) {
			return std::unexpected(read.error());
		}
		press = press && !*read;
	}
	if (press) {
		// The facing check needs the party (field-movement.md, Facing a field move's tile).
		if (auto talked = world_->talk(state, scripts, files_, partyOf(wild_)); !talked) {
			return std::unexpected(talked.error());
		}
	}
	script::Input told = scriptInput(
		state, scripts, box.out(), press,
		static_cast<std::uint16_t>(padPressed(input, before, false) | (press ? script::pad::a : 0)));
	told.held = static_cast<std::uint16_t>(padHeld(input) | (press ? script::pad::a : 0));
	keepStart(state, scripts);
	std::optional<Dropped> dropped;
	const auto refuse = [&](std::string why) {
		scriptError_ = std::move(why);
		if (Dropped now = drop(state, scripts); !dropped) {
			dropped = std::move(now);
		}
	};
	if (auto ran = script::step(scripts, commands_, files_, told); !ran) {
		const script::Error &e = ran.error();
		refuse(std::format("command {}{}: {}", e.command, e.unknown ? " (no meaning yet)" : "", e.message));
	}
	// 708's scene, a frame of it each frame the field's scripts wait on it (frontier-scripts.md, The engine).
	if (auto ran = stepFrontier(frontierData_, scripts, told); !ran) {
		const script::Error &e = ran.error();
		refuse(std::format("frontier command {}{}: {}", e.command, e.unknown ? " (no meaning yet)" : "", e.message));
	}
	if (serveAtOnce(scripts) && startSave_ && !startSave_->extraSaveMade) {
		startSave_->extraSaveMade = true;
		startSave_->hallSpecies = 0;  // 726's new extra block 1 is all 0 (saves.md, Extra block 1)
	}
	// 257's stage: without its screen, played at once with the player's default play (O231).
	if (scripts.screen == script::Screen::ContestStage && !contestScreen_) {
		if (auto played = playContestStage(scripts, defaultContestPlay(wild_, scripts)); !played) {
			refuse("command 257: " + played.error().message);
		}
	}
	if (auto viewed = stepLighthouseView(state, scripts, told.pressed); !viewed) {
		refuse("command 634: " + viewed.error().message);
	}
	stepLegendScene(scripts, legendTargets_, wild_.field.state, taken);
	world_->follow(state, scripts);
	const std::uint16_t zoneBefore = state.zone;
	if (scripts.warpTo) {
		script::zoneMusicStarts(scripts);  // into the same zone too
		if (scripts.startedAt) {
			scripts.startedAt->warped = true;
		}
	}
	if (auto placed = world_->place(state, scripts); !placed) {
		refuse("commands 100, 390, 391 and 645: " + placed.error().message);
	}
	// 190's warp, as any warp: the zone's entry, then the field's start (field-movement.md, Level scripts).
	if (state.zone != zoneBefore) {
		if (auto entered = enterZone(state, scripts); !entered) {
			return entered;
		}
		if (auto started = startField(state, scripts); !started) {
			return started;
		}
	}
	keepStart(state, scripts);
	return dropped ? putBack(state, scripts, *dropped) : rom::Result<void>{};
}

// What the scripts asked of the game this frame: heals, forms, a white-out, badges, money, ribbons, the bag, seals,
// a battle, a gift and a trade.
rom::Result<void> Game::takeScriptChanges(sim::FieldState &state, script::ScriptState &scripts,
										  sim::wild::State &wild) {
	if (scripts.fieldSeed) {
		wild.field.state = *std::exchange(scripts.fieldSeed, std::nullopt);
	}
	// Command 334's heal (game-scripts.md): every member, fainted ones too, status cleared.
	if (std::exchange(scripts.heal, false)) {
		for (sim::battle::Battler &b : wild.party) {
			b.hp = b.maxHp;
			b.status = 0;
			for (std::size_t m = 0; m < b.moves.size(); ++m) {
				const std::uint16_t id = b.moves[m];
				b.pp[m] = id != 0 && id < wildWorld_->battle.moves.size() ? wildWorld_->battle.moves[id].pp : 0;
			}
		}
	}
	// 772's forms (script-commands/700-799.md, Commands 771, 772 and 773).
	for (const script::RotomForm &change : std::exchange(scripts.rotomForms, {})) {
		if (change.slot >= wild.party.size()) {
			return std::unexpected(Error{std::format("772: party slot {} is past the party", change.slot)});
		}
		sim::battle::Battler &b = wild.party[change.slot];
		const formats::SpeciesRecord *record =
			sim::form::recordOf(b.species, change.form, wildWorld_->battle.species, formRecords_);
		if (record == nullptr) {
			return std::unexpected(Error{std::format("772: Rotom's form {} has no record", change.form)});
		}
		const auto &moves = wildWorld_->battle.moves;
		sim::form::setRotomForm(b, change, *record,
								[&moves](std::uint16_t id) -> std::uint8_t { return id < moves.size() ? moves[id].pp : 0; });
	}
	// 457's forgetting and 745's teaching (script-commands/400-499.md, Commands 454-459; 700-799.md, Commands 741 and
	// 743-747).
	for (const script::MoveChange &f : std::exchange(scripts.moveChanges, {})) {
		const auto &moves = wildWorld_->battle.moves;
		if (f.slot >= wild.party.size() || f.moveSlot >= script::kMoveSlots ||
			(f.move != script::kForgetMove && f.move >= moves.size())) {
			return std::unexpected(
				Error{std::format("457 or 745: move {} in move slot {} of party slot {}", f.move, f.moveSlot, f.slot)});
		}
		sim::battle::Battler &b = wild.party[f.slot];
		if (f.move != script::kForgetMove) {
			b.moves[f.moveSlot] = f.move;
			b.pp[f.moveSlot] = moves[f.move].pp;
			continue;
		}
		std::shift_left(b.moves.begin() + f.moveSlot, b.moves.end(), 1);
		std::shift_left(b.pp.begin() + f.moveSlot, b.pp.end(), 1);
		b.moves.back() = 0;
		b.pp.back() = 0;
	}
	// 442's gains (script-commands/400-499.md, Command 442).
	const auto saved = startSave_ ? std::span<const formats::PartyMember>(startSave_->party)
								  : std::span<const formats::PartyMember>{};
	for (const script::FriendshipGain &gain : std::exchange(scripts.friendshipGains, {})) {
		if (gain.slot >= wild.party.size()) {
			return std::unexpected(Error{std::format("442: party slot {} is past the party", gain.slot)});
		}
		sim::battle::Battler &b = wild.party[gain.slot];
		const std::uint8_t place = wildWorld_->placeOf(state.zone);
		b.friendship = friendshipAfter(b, gain.amount, memberOrigin(b, wild.caught, saved), place,
									   wildWorld_->battle.holds);
	}
	// 611's form (script-commands/600-699.md, Command 611): every Deoxys's, eggs too, with the form's stats.
	if (const auto form = std::exchange(scripts.deoxysForm, std::nullopt)) {
		for (sim::battle::Battler &b : wild.party) {
			if (b.species != script::kDeoxys) {
				continue;
			}
			const formats::SpeciesRecord *record =
				sim::form::recordOf(b.species, *form, wildWorld_->battle.species, formRecords_);
			if (record == nullptr) {
				return std::unexpected(Error{std::format("611: Deoxys's form {} has no record", *form)});
			}
			sim::form::setForm(b, *form, *record);
		}
	}
	// 797's Orbs, which it put in the bag, and forms (script-commands/700-799.md, Command 797).
	if (const auto orbs = std::exchange(scripts.orbsBack, std::nullopt)) {
		for (sim::battle::Battler &b : wild.party) {
			if (auto back = orbReturned(b); !back) {
				return std::unexpected(Error{"797: " + back.error().message});
			}
		}
	}
	// 808's forms (script-commands/800-899.md, Command 808; saves.md, Forms).
	if (const auto rule = std::exchange(scripts.giratinaForms, std::nullopt)) {
		if (auto set = giratinaForms(wild.party, *rule); !set) {
			return set;
		}
	}
	// 235's white-out (script-commands/200-299.md, Command 235): as a lost battle's, in place of the script.
	if (std::exchange(scripts.whiteOut, false)) {
		if (auto woke = whiteOut(wild, state, scripts); !woke) {
			return std::unexpected(woke.error());
		}
		if (auto set = giratinaForms(wild.party, script::GiratinaForms::ByItem); !set) {
			return set;
		}
		script::zoneMusicStarts(scripts);
	}
	// The badges 348 gave (script-commands/300-399.md, Command 348).
	wild.badges = static_cast<std::uint8_t>(wild.badges | std::exchange(scripts.badgesGiven, 0));
	// 419's money leaves the player's, which stops at 0 (script-commands/400-499.md, Commands 419 and 427).
	wild.money -= std::min(wild.money, std::exchange(scripts.moneyTaken, 0u));
	// The battle points 664 and 665 left (script-commands/600-699.md, Commands 663-666).
	if (const auto points = std::exchange(scripts.pointsNow, std::nullopt)) {
		goodsHeld_.points = *points;
	}
	// The ribbons 561 gave, kept by member for the save (script-commands/500-599.md, Commands 560, 561 and 563).
	for (const script::RibbonGiven &given : std::exchange(scripts.ribbonsGiven, {})) {
		if (given.slot < wild.party.size()) {
			const script::RibbonKept kept{wild.party[given.slot].personality, given.field};
			if (std::ranges::find(scripts.ribbonsKept, kept) == scripts.ribbonsKept.end()) {
				scripts.ribbonsKept.push_back(kept);
			}
		}
	}
	// The respawn 332 set (script-commands/300-399.md, Command 332).
	if (const auto respawn = std::exchange(scripts.respawnGiven, 0); respawn != 0) {
		wild.respawn = respawn;
	}
	// The bag changes the scripts made this step (123, 124).
	if (auto applied = applyItems(wild.bag, wildWorld_->itemPockets, scripts.items); !applied) {
		return std::unexpected(applied.error());
	}
	scripts.items.clear();
	// The seal case changes the scripts made this step (148), which 148 kept within 0 and the most held.
	// The species 794 marks seen (script-commands/700-799.md, Command 794) go in the Pokédex's seen bits.
	for (const std::uint16_t species : std::exchange(scripts.seenSpecies, {})) {
		formats::setDexBit(wild.dexSeen, species);
	}
	// The bytes 131 put in section 12's store each go in its first byte at 0 (script-commands/100-199.md, Command 131).
	for (const std::uint8_t b : std::exchange(scripts.storeAdds, {})) {
		if (auto free = std::ranges::find(goodsHeld_.store, std::uint8_t{0}); free != goodsHeld_.store.end()) {
			*free = b;
		}
	}
	// 135's and 143's entries go in their list's first byte at 0, 143's paired byte at the same index
	// (script-commands/100-199.md, Commands 135 and 143).
	for (const script::ListAdd &a : std::exchange(scripts.listAdds, {})) {
		auto &list = a.list == script::StoreList::Second ? storeSecond_ : storeThird_;
		if (auto free = std::ranges::find(list, std::uint8_t{0}); free != list.end()) {
			if (a.list == script::StoreList::Third) {
				storeThirdPairs_[static_cast<std::size_t>(free - list.begin())] = a.b;
			}
			*free = a.a;
		}
	}
	for (const script::SealChange &c : std::exchange(scripts.seals, {})) {
		goodsHeld_.seals[c.seal - 1u] = static_cast<std::uint8_t>(goodsHeld_.seals[c.seal - 1u] + c.n);
	}
	// A battle a script asked for (229, 239, 672) begins now, and the field waits for it from this frame.
	if (scripts.battle && scripts.battle->wildSpecies != 0) {
		// 701's wild battle (battle.md, A scripted wild battle), on the player's tile.
		const script::BattleRequest &r = *scripts.battle;
		auto permission = world_->permission(state.zone, state.x, state.z);
		if (!permission) {
			return std::unexpected(permission.error());
		}
		const auto behaviour =
			static_cast<std::uint8_t>(*permission == sim::FieldWorld::none ? 0 : *permission & 0xFF);
		// 793's Giratina is fought in its Origin form (script-commands/700-799.md, Command 793).
		std::optional<sim::wild::WildForm> form;
		if (r.wildForm != 0) {
			const auto *record = sim::form::recordOf(r.wildSpecies, r.wildForm, wildWorld_->battle.species, formRecords_);
			if (record == nullptr) {
				return std::unexpected(Error{std::format("793: species {} has no form {}", r.wildSpecies, r.wildForm)});
			}
			form = sim::wild::WildForm{r.wildForm, record};
		}
		if (auto begun = sim::wild::beginScripted(wild, *wildWorld_, static_cast<std::uint16_t>(state.zone), behaviour,
												  r.wildSpecies, r.wildLevel, form);
			!begun) {
			return std::unexpected(Error{"701: " + begun.error().message});
		}
	} else if (scripts.battle) {
		const script::BattleRequest &r = *scripts.battle;
		if (auto begun = sim::wild::beginTrainer(
				wild, *wildWorld_,
				{r.enemy1, r.partner, r.partner == 0 ? std::uint16_t{0} : r.enemy2,  // no partner: first alone (O258)
				 sim::options::fromWord(scripts.options).at(sim::options::Row::Style) == sim::options::kShiftStyle,
				 static_cast<std::uint16_t>(state.zone)}); !begun) {
			return std::unexpected(begun.error());
		}
	}
	// The scene's 135 asks for a Frontier facility's battle, which begins now (frontier-scripts.md, The Frontier's
	// battles).
	if (auto begun = beginFrontierBattle(wild, *wildWorld_, scripts); !begun) {
		return begun;
	}
	// A Pokémon or an egg a script gives (150, 151) joins the party now, or is dropped when it is full.
	if (scripts.gift) {
		const script::Gift gift = *scripts.gift;
		auto added = gift.eggPlace
						 ? sim::wild::receiveEgg(wild, *wildWorld_, gift.species, *gift.eggPlace)
						 : sim::wild::receive(wild, *wildWorld_, static_cast<std::uint16_t>(state.zone), gift.species,
											  gift.level, gift.item);
		if (!added) {
			return std::unexpected(added.error());
		}
		if (auto taken = script::giftTaken(scripts, *added); !taken) {
			return std::unexpected(Error{taken.error().message});
		}
	}
	if (auto served = serveDayCare(wild, scripts); !served) {
		return std::unexpected(served.error());
	}
	// The trade 553 asks for is made now, before any frame of its demo, which then counts its frames (trade.md).
	if (scripts.tradeDemo && !scripts.tradeDemo->made) {
		if (auto traded = trade(wild, scripts); !traded) {
			return std::unexpected(traded.error());
		}
	} else {
		script::tradeFrame(scripts);
	}
	return {};
}

rom::Result<void> Game::enterFrom(const sim::FieldState &state, sim::FieldState &next, script::ScriptState &scripts) {
	// Into another zone: its entry, and after a warp (not a walk across the border) the field's start
	// (field-movement.md, Level scripts).
	if (next.zone != state.zone) {
		script::zoneMusicStarts(scripts);
		if (auto entered = enterZone(next, scripts); !entered) {
			return entered;
		}
		// A walk across the border, or a lift's ride or a wall walk in the Distortion World into the zone below or
		// above.
		const bool walked = std::abs(next.x - state.x) + std::abs(next.z - state.z) == 1 ||
							(distortion_ && sim::distortion::carries(*distortion_, state.distortionField) &&
							 sim::distortion::carries(*distortion_, next.distortionField));
		if (!walked) {
			if (auto started = startField(next, scripts); !started) {
				return started;
			}
		}
	}
	return {};
}

// What the frame asked to be heard, which leaves the scripts' state with it.
Game::Heard Game::heardOf(const sim::FieldState &state, const sim::FieldState &next, script::ScriptState &scripts,
						  std::vector<std::uint16_t> sounds) {
	// What the step asked to be heard leaves the state with it, for whoever plays it (nothing yet, O35).
	sounds.insert(sounds.end(), scripts.sounds.begin(), scripts.sounds.end());
	// The walk out of a door: its open as the player arrives, and its close (field-movement.md, Out of a door).
	if (next.doorExit && (next.doorExit->elapsed == 0 || next.doorExit->elapsed == sim::kExitClose)) {
		const std::uint8_t animation = next.doorExit->elapsed == 0 ? script::kDoorOpens : script::kDoorCloses;
		if (const auto sound = script::doorSound(next.doorExit->model, animation)) {
			sounds.push_back(*sound);
		}
	}
	if (next.partyUse && next.partyUse->use == sim::PartyUse::EscapeRope &&
		next.partyUse->elapsed == sim::kRopeSoundFrame) {
		sounds.push_back(sim::kRopeSound);
	}
	std::vector<std::uint16_t> liftStopped;
	if (next.lift) {
		sim::LiftSounds lift = sim::liftSounds(*next.lift);
		sounds.insert(sounds.end(), lift.started.begin(), lift.started.end());
		liftStopped = std::move(lift.stopped);
	}
	if (state.partyUse && state.partyUse->use == sim::PartyUse::EscapeRope && !next.partyUse) {
		ropeEnded_ = next.frames;
	}
	std::vector<std::uint16_t> cries = std::move(scripts.cries);
	std::vector<std::uint16_t> stopped = std::move(scripts.soundsStopped);
	stopped.insert(stopped.end(), liftStopped.begin(), liftStopped.end());
	scripts.sounds.clear();
	scripts.cries.clear();
	scripts.soundsStopped.clear();
	return {std::move(sounds), std::move(cries), std::move(stopped)};
}

void Game::keepBoxes(sim::FieldState &next, script::ScriptState &scripts) const {
	// The floor box's task closes it in the frame its variable reads kFloorBoxClosed (script-commands/200-299.md,
	// Command 285).
	if (scripts.floorBox) {
		if (auto v = script::variable(scripts, scripts.floorBox->variable); v && *v == kFloorBoxClosed) {
			scripts.floorBox.reset();
		}
	}
	// 283's return point is kept in save section 6's record 3, the field's (script-commands/200-299.md, Command 283).
	if (const auto &point = scripts.returnPoint) {
		const std::uint32_t warp = point->warp == script::kNoReturnWarp ? formats::kNoWarp : point->warp;
		next.returnPoint = {point->zone, warp, point->x, point->z, point->facing};
		scripts.returnPoint.reset();
	}
}

// What a tile reached ends the step on: a step trigger, the Great Marsh, an egg's cycle, a repel or an encounter.
rom::Result<void> Game::endStep(const sim::FieldState &state, sim::FieldState &next, script::ScriptState &scripts,
								sim::wild::State &wild, std::uint8_t &eggSteps, sim::day_care::DayCare &dayCare,
								sim::Twister &twister, Starts starts) {
	if (starts == Starts::None) {
		return {};
	}
	// A walk or run that ended one tile on: the step routine's encounter check (encounters.md). Not when a script
	// moved the player or a warp took them elsewhere.
	const auto moved = std::abs(next.x - state.x) + std::abs(next.z - state.z);
	// A ledge's landing runs the step's end as a walk's does (the explainer's reading, field-movement.md, Ledges).
	const bool landed = moved == 1 || (moved == sim::kLedgeTiles && state.motion == sim::Motion::Jump) ||
						(moved == sim::kLeapTiles && state.motion == sim::Motion::Leap);
	// A repel's count loses a step first; the step that ends it meets nothing and starts its script (field-menus.md,
	// Repel).
	const bool stepped = landed && next.motion == sim::Motion::Stand && state.scripted.empty() && scripts.contexts.empty();
	// A Great Marsh visit counts the step, and may end on it; then nothing else follows the step (field-movement.md,
	// Great Marsh steps).
	// The step trigger on the tile reached comes first (field-movement.md, Step triggers): its script holds the player
	// there, and no Great Marsh step, repel or encounter follows.
	std::optional<std::uint16_t> triggered;
	if (stepped && next.zone == state.zone) {
		auto number = world_->trigger(next, scripts);
		if (!number) {
			return std::unexpected(Error{number.error().message});
		}
		triggered = *number;
	}
	std::optional<std::uint16_t> marshEnd;
	if (stepped && !triggered) {
		// The Pokétch's pedometer counts a step that starts no trigger's script (docs/design/poketch.md).
		script::watch::countStep(scripts.watch);
		auto ended = marshStep(scripts);
		if (!ended) {
			return std::unexpected(ended.error());
		}
		marshEnd = *ended;
	}
	// The Day Care's step comes before the egg cycle's (script-commands/400-499.md, A walking step): its Pokémon
	// gain, and the egg's roll may draw.
	if (stepped && !triggered && !marshEnd) {
		sim::day_care::step(dayCare, wild.field, twister, wildWorld_->battle);
	}
	if (triggered) {
		if (auto started = world_->startScript(next, scripts, files_, *triggered); !started) {
			return std::unexpected(Error{started.error().message});
		}
		// Its first command runs 2 frames after the tile is reached (tools/harness/field_trigger.py): a frame's wait.
		scripts.contexts.back().wait = 1;
	} else if (marshEnd) {
		if (auto started = script::start(scripts, files_, formats::resolveScript(*marshEnd, 0, 0)); !started) {
			return std::unexpected(Error{"the Great Marsh's end: " + started.error().message});
		}
		scripts.number = *marshEnd;
	} else if (stepped && sim::eggs::step(wild.party, eggSteps)) {
		// An egg at 0 on the cycle (field-movement.md, Egg cycles): record 0xB, score event 0xF, then its script.
		if (auto counted = countRecord(scripts, sim::eggs::kHatchRecord); !counted) {
			return std::unexpected(counted.error());
		}
		if (auto added = addScore(scripts, sim::eggs::kHatchScore); !added) {
			return std::unexpected(added.error());
		}
		if (auto started = script::start(scripts, files_, formats::resolveScript(sim::eggs::kHatchScript, 0, 0));
			!started) {
			return std::unexpected(Error{"the egg's hatch: " + started.error().message});
		}
		scripts.number = sim::eggs::kHatchScript;
	} else if (stepped && sim::wild::repelStep(wild)) {
		if (auto started = script::start(scripts, files_, formats::resolveScript(sim::wild::repelEndScript, 0, 0));
			!started) {
			return std::unexpected(Error{"the repel's end: " + started.error().message});
		}
		scripts.number = sim::wild::repelEndScript;
	} else if (stepped) {
		// Before the encounter's draws (field-movement.md, Friendship by walking).
		sim::eggs::befriend(wild, wildWorld_->placeOf(next.zone), wildWorld_->battle.holds);
		auto permission = world_->permission(next.zone, next.x, next.z);
		if (!permission) {
			return std::unexpected(permission.error());
		}
		if (*permission != sim::FieldWorld::none) {
			const auto behaviour = static_cast<std::uint8_t>(*permission & 0xFF);
			// In the Great Marsh a battle that begins is the Marsh's, with the visit's balls (O123).
			auto met = script::flag(scripts, script::kMarshFlag).value_or(false)
						   ? sim::wild::beginMarsh(wild, *wildWorld_, next.zone, behaviour, hour_, scripts.marsh.balls)
						   : sim::wild::arrive(wild, *wildWorld_, next.zone, behaviour, hour_);
			if (!met) {
				return std::unexpected(met.error());
			}
		}
	}
	// Last, a board above the player where the step or a turn ended (talking.md, Signboards), waiting as a trigger does.
	const bool turned = state.motion == sim::Motion::Turn && next.motion == sim::Motion::Stand && state.scripted.empty();
	if ((stepped || turned) && next.zone == state.zone && !wild.battle && !wild.doubles) {
		auto read = world_->readBoard(next, scripts, files_);
		if (!read) {
			return std::unexpected(read.error());
		}
		if (*read) {
			scripts.contexts.back().wait = 1;
		}
	}
	if (next.zone != state.zone) {
		sim::wild::entered(wild, *wildWorld_, next.zone);
	}
	return {};
}

}  // namespace pt::apps
