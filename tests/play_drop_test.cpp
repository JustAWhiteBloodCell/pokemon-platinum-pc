// After an error in play (docs/design/play.md, After an error): a dropped script leaves nothing on the screen and puts
// the player back after a warp, a failed step changes nothing, and play steps past it.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "apps/play.h"
#include "apps/pt_play_notice.h"
#include "rom_fixture.h"
#include "sim/battle/constants.h"
#include "sim/battle/play_on.h"
#include "sim/field.h"

using namespace pt;
#include "play.h"

namespace pt::play_test {
namespace {

constexpr std::uint32_t kPastEveryFile = 0xFFFFFF;  // no script file is this long: a context here fails as it runs
constexpr std::uint16_t kNoTrainer = 60000;
constexpr std::uint16_t kTwinleaf = 411, kSandgem = 418;

// A context that waits `frames`, then fails.
script::Context failing(std::uint16_t frames) {
	script::Context c;
	c.position = kPastEveryFile;
	c.wait = frames;
	return c;
}

sim::battle::Battler turtwig() {
	sim::battle::Battler b;
	b.species = 387;
	b.level = 6;
	b.attack = 14;
	b.defence = 13;
	b.speed = 9;
	b.spAttack = 11;
	b.spDefence = 13;
	b.hp = b.maxHp = 23;
	b.moves = {33, 110, 0, 0};
	b.pp = {35, 40, 0, 0};
	return b;
}

// Whether the player walks a tile some way in a few steps of each.
bool walks(apps::Game &g) {
	constexpr int kTileFrames = 40;
	const std::int32_t x = g.state().x, z = g.state().z;
	using Way = std::array<std::int8_t, 2>;
	for (const auto &[dx, dz] : {Way{1, 0}, Way{-1, 0}, Way{0, 1}, Way{0, -1}}) {
		for (int k = 0; k < kTileFrames; ++k) {
			sim::FieldInput way;
			way.dx = dx;
			way.dz = dz;
			PT_CHECK(g.step(way).has_value());
		}
		if (g.state().x != x || g.state().z != z) {
			return true;
		}
	}
	return false;
}

}  // namespace

// A script that faded out, closed the map, held the player and warped, then fails.
void droppedAfterWarp(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kWait = 5;
	constexpr int kFrames = 20;
	apps::PlayOptions options = base;
	options.zone = kTwinleaf;
	options.at.reset();
	options.scripts = {};
	script::ScriptState &s = options.scripts;
	s.contexts = {failing(kWait)};
	s.fade = script::Fade{false, false, 6, 1, 0};
	s.fieldClosed = s.screensBlank = s.held = true;
	s.musicStopped = true;
	s.moneyBox.emplace();
	s.warpTo = script::WarpTo{kSandgem, 180, 844, 1};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	const sim::FieldState start = g.state();
	PT_CHECK(g.step({}).has_value());
	PT_CHECK(g.state().zone == kSandgem && g.scripts().startedAt && g.scripts().startedAt->warped);
	// The place it began is in the saved state: a loaded game puts the player back the same.
	auto other = apps::Game::create(image, base);
	PT_CHECK(other.has_value() && (*other)->load(g.save()).has_value());
	for (int k = 0; k < kFrames && !g.scripts().contexts.empty(); ++k) {
		PT_CHECK(g.step({}).has_value() && (*other)->step({}).has_value());
	}
	PT_CHECK(g.save() == (*other)->save());
	PT_CHECK(g.scripts().contexts.empty() && !g.scriptError().empty());
	PT_CHECK(!g.scripts().fade && !g.scripts().fieldClosed && !g.scripts().screensBlank && !g.scripts().held);
	PT_CHECK(!g.scripts().musicStopped && !g.scripts().moneyBox && !g.scripts().startedAt);
	PT_CHECK(g.state().zone == start.zone && g.state().x == start.x && g.state().z == start.z && g.state().y == start.y &&
			 g.state().facing == start.facing);
	PT_CHECK(walks(g));
}

// A trainer battle that cannot begin fails the step: nothing changes, points a script spent included, and the step past
// it drops the script.
void failedStepKept(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kPoints = 55, kLongWait = 1000;
	apps::PlayOptions options = base;
	options.zone = kTwinleaf;
	options.at.reset();
	options.party = {turtwig()};
	options.scripts = {};
	options.scripts.contexts = {failing(kLongWait)};
	options.scripts.pointsNow = kPoints;
	options.scripts.battle = script::BattleRequest{.enemy1 = kNoTrainer};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	const auto before = g.save();
	const auto points = g.goodsHeld().points;
	sim::FieldInput run;
	run.run = true;
	run.dx = 1;
	PT_CHECK(!g.step(run, true, true).has_value());
	PT_CHECK(g.save() == before && g.goodsHeld().points == points && g.scriptError().empty());
	PT_CHECK(g.stepPast({}).has_value());
	PT_CHECK(g.scripts().contexts.empty() && !g.scripts().battle && !g.battle() && walks(g));
}

// A sighting that is dropped does not start again until the player has left the zone.
void droppedSighting(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kRoute202 = 343;
	constexpr int kFrames = 100;
	apps::PlayOptions options = base;
	options.party = {turtwig()};
	options.zone = kRoute202;
	options.at = std::array<std::int32_t, 2>{166, 818};  // trainerSees' tile
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	for (int k = 0; k < kFrames && !g.scripts().sightings[0]; ++k) {
		PT_CHECK(g.step({}).has_value());
	}
	PT_CHECK(g.scripts().sightings[0].has_value());
	PT_CHECK(g.stepPast({}).has_value() && g.scripts().refused.trainers == std::vector<std::uint16_t>{0});
	for (int k = 0; k < kFrames; ++k) {
		PT_CHECK(g.step({}).has_value() && g.scripts().contexts.empty());
	}
	PT_CHECK(walks(g));
}

// A battle that cannot go on is left: the party as the battle had it, and the script that asked for it dropped.
void leftBattle(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kStarly = 396, kLongWait = 1000;
	constexpr std::uint8_t kLevel = 3;
	apps::PlayOptions options = base;
	options.zone = kTwinleaf;
	options.at.reset();
	options.party = {turtwig()};
	options.scripts = {};
	options.scripts.contexts = {failing(kLongWait)};
	options.scripts.battle = script::BattleRequest{.wildSpecies = kStarly, .wildLevel = kLevel};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	PT_CHECK(!g.leaveBattle().has_value());
	PT_CHECK(g.step({}).has_value() && g.battle());
	PT_CHECK(g.choose({.kind = sim::wild::Choice::Kind::Move, .slot = 0}).has_value() && g.battle());
	if (!g.battle()) {
		return;
	}
	const auto hp = g.battle()->battlers[0].hp;
	const auto pp = g.battle()->battlers[0].pp;
	const auto money = g.wild().money;
	PT_CHECK(g.leaveBattle().has_value());
	PT_CHECK(!g.battle() && g.scripts().contexts.empty() && !g.scripts().battle && g.wild().money == money);
	PT_CHECK(g.wild().party[0].hp == hp && g.wild().party[0].pp == pp);
	PT_CHECK(walks(g));
}

// Giratina's battle, whose picture is not drawn, is left where the story has the player stand, and they can walk away.
void leftGiratina(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kGiratina = 487, kLongWait = 1000, kGiratinasZone = 582;
	constexpr std::uint8_t kLevel = 47;
	apps::PlayOptions options = base;
	options.zone = kGiratinasZone;
	options.at = std::array<std::int32_t, 2>{15, 14};  // the last trigger before it (distortion-world.md)
	options.party = {turtwig()};
	options.scripts = {};
	options.scripts.contexts = {failing(kLongWait)};
	options.scripts.battle = script::BattleRequest{.wildSpecies = kGiratina, .wildLevel = kLevel};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	PT_CHECK(g.step({}).has_value() && g.battle());
	PT_CHECK(g.leaveBattle().has_value());
	PT_CHECK(!g.battle() && g.scripts().contexts.empty());
	PT_CHECK(walks(g));
}

// Giratina's battle as 793 starts it in zone 582, played to its end from several seeds: every turn is one the engine
// plays, those of its Shadow Force too.
void playedGiratina(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kGiratina = 487, kLongWait = 1000, kGiratinasZone = 582, kIceBeam = 58, kCrunch = 242;
	constexpr std::uint8_t kLevel = 47;
	constexpr int kSeeds = 12, kMostTurns = 60;
	apps::PlayOptions options = base;
	options.zone = kGiratinasZone;
	options.at = std::array<std::int32_t, 2>{15, 14};
	sim::battle::Battler fighter = turtwig();
	fighter.level = kLevel;
	fighter.attack = fighter.defence = fighter.spAttack = fighter.spDefence = 110;
	fighter.speed = 90;
	fighter.hp = fighter.maxHp = 700;
	fighter.moves = {kIceBeam, kCrunch, 0, 0};
	fighter.pp = {30, 30, 0, 0};
	options.party = {fighter};
	options.scripts = {};
	options.scripts.contexts = {failing(kLongWait)};
	options.scripts.battle =
		script::BattleRequest{.wildSpecies = kGiratina, .wildLevel = kLevel, .wildForm = script::kOriginForm};
	int hidden = 0, won = 0;
	for (int k = 0; k < kSeeds; ++k) {
		auto made = apps::Game::create(image, options);
		PT_CHECK(made.has_value());
		if (!made) {
			return;
		}
		apps::Game &g = **made;
		g.pin({.battleSeed = 0x1234567u * static_cast<std::uint32_t>(k + 1)});
		PT_CHECK(g.step({}).has_value() && g.battle());
		for (int turn = 0; turn < kMostTurns && g.battle(); ++turn) {
			const auto played = g.choose({.kind = sim::wild::Choice::Kind::Move, .slot = static_cast<std::uint8_t>(turn % 2)});
			if (!played) {
				std::fprintf(stderr, "play_drop_test: Giratina, seed %d, turn %d: %s\n", k, turn, played.error().message.c_str());
				PT_CHECK(false);
				return;
			}
			hidden += g.battle() && (g.battle()->battlers[1].moveEffects & sim::battle::kVanished) != 0;
		}
		PT_CHECK(!g.battle());
		won += g.wild().last == sim::wild::Outcome::Won;
	}
	PT_CHECK(hidden > 0 && won > 0);
	std::printf("play_test: Giratina's battle played to its end %d times, %d won, hidden after %d turns\n", kSeeds, won, hidden);
}

// Running from a trainer is refused by the game's rule, however often: the battle goes on. A battle that takes no choice,
// as every move the fighter knows is one the engine does not play, is stuck.
void refusedChoices(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr int kPresses = 12;
	auto world = sim::wild::readWorld(image);
	PT_CHECK(world.has_value());
	if (!world) {
		return;
	}
	// The first trainer of one Pokémon that knows only moves of plain damage.
	std::uint16_t trainer = 0;
	for (std::uint16_t n = 1; n < world->battle.trainers.size() && trainer == 0; ++n) {
		const auto party = sim::battle::trainerParty(n, world->battle);
		if (party && party->size() == 1 && world->battle.trainers[n].battleKind == 0 && party->front().item == 0 &&
			std::ranges::all_of(party->front().moves, [&](std::uint16_t m) { return world->battle.moves.at(m).effect == 0; })) {
			trainer = n;
		}
	}
	std::uint16_t notPlayed = 0;
	for (std::uint16_t m = 1; m < world->battle.moves.size() && notPlayed == 0; ++m) {
		notPlayed = sim::battle::played(m, world->battle) ? 0 : m;
	}
	for (const bool stuck : {false, true}) {
		if (stuck && notPlayed == 0) {
			continue;  // every move is played
		}
		apps::PlayOptions options = base;
		options.zone = kTwinleaf;
		options.at.reset();
		sim::battle::Battler fighter = turtwig();
		if (stuck) {
			fighter.moves = {notPlayed, 0, 0, 0};
		}
		options.party = {fighter};
		options.scripts = {};
		options.scripts.battle = script::BattleRequest{.enemy1 = trainer};
		auto made = apps::Game::create(image, options);
		PT_CHECK(made.has_value() && !(*made)->battleStuck());  // no battle yet
		if (!made) {
			return;
		}
		apps::Game &g = **made;
		const auto began = g.step({});
		if (!began || !g.battle()) {
			std::fprintf(stderr, "play_drop_test: %s\n", began ? "no battle" : began.error().message.c_str());
			PT_CHECK(false);
			return;
		}
		const auto before = g.battle();
		for (int k = 0; k < kPresses; ++k) {
			PT_CHECK(!g.choose({.kind = sim::wild::Choice::Kind::Run}).has_value());
			PT_CHECK(g.battle() == before && g.battleStuck() == stuck);
		}
		PT_CHECK(g.choose({.kind = sim::wild::Choice::Kind::Move, .slot = 0}).has_value() == !stuck);
	}
}

// A choice only tried tells of no rule it plays on past; a real one after it does.
void triedUntold(const rom::Image &image) {
	auto world = sim::wild::readWorld(image);
	PT_CHECK(world.has_value());
	if (!world) {
		return;
	}
	int told = 0;
	sim::battle::playOnIn(world->battle, [&](const std::string &) { ++told; });
	const sim::wild::World quiet = apps::untold(*world);
	PT_CHECK(quiet.battle.playOn && quiet.battle.playOn->plain);
	PT_CHECK(sim::battle::past(quiet.battle, rom::Error{"tried"}) && told == 0);
	PT_CHECK(sim::battle::past(*quiet.battle.playOn->plain, rom::Error{"tried"}) && told == 0);
	PT_CHECK(sim::battle::past(world->battle, rom::Error{"played"}) && told == 1);
}

// An error is told once while it keeps coming, and again when it comes back later.
void noticeOnce(const fs::Tree &tree) {
	using play::WentOn;
	constexpr std::uint64_t kStep = 16'000'000;
	auto notices = play::Notices::create(tree);
	PT_CHECK(notices.has_value());
	if (!notices) {
		return;
	}
	PT_CHECK(!notices->showing(0) && notices->tell("test: a", WentOn::Here, 0) && notices->showing(kStep));
	std::uint64_t now = 0;
	for (int k = 0; k < 1000; ++k) {
		now += kStep;
		PT_CHECK(!notices->tell("test: a", WentOn::Here, now));
	}
	PT_CHECK(!notices->showing(now) && notices->tell("test: b", WentOn::LeftOut, now) && notices->showing(now));
	PT_CHECK(notices->tell("test: a", WentOn::Here, now + play::kSameErrorNs));
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto bytes = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto font = bytes ? formats::readFont(*bytes) : std::unexpected(bytes.error());
	PT_CHECK(font.has_value());
	for (const WentOn how : {WentOn::Here, WentOn::Back, WentOn::LeftBattle, WentOn::LeftOut}) {
		const auto drawn = play::noticePicture(*font, play::noticeWords(how));
		const auto blank = play::noticePicture(*font, "");
		PT_CHECK(drawn.extent.width == play::kNoticeSize.width && drawn.rgba != blank.rgba);
	}
}

// The line covers the top of the picture and leaves the rest, over the field's view and over an empty scene.
void noticeDrawn(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options) {
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(device.error());
	auto notices = play::Notices::create(tree);
	PT_CHECK(renderer.has_value() && notices.has_value());
	if (!renderer || !notices) {
		return;
	}
	options.zone = kTwinleaf;
	options.at.reset();
	auto game = apps::Game::create(image, options);
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
	PT_CHECK(game && drawing);
	if (!game || !drawing) {
		return;
	}
	auto field = (*drawing)->at((*game)->state(), 4.0f / 3);
	PT_CHECK(field.has_value());
	if (!field) {
		return;
	}
	const auto drawn = [&](const render::Scene &scene) {
		auto picture = renderer->render(scene);
		PT_CHECK(picture.has_value());
		return picture ? std::move(*picture) : render::Picture{};
	};
	const render::Scene empty;
	std::uint64_t now = 0;
	for (const render::Scene *scene : std::array<const render::Scene *, 2>{&*field, &empty}) {
		const render::Picture before = drawn(notices->over(*renderer, *scene, now));
		PT_CHECK(notices->tell(scene == &empty ? "test: empty" : "test: field", play::WentOn::Here, now));
		const render::Picture after = drawn(notices->over(*renderer, *scene, now));
		const render::Picture gone = drawn(notices->over(*renderer, *scene, now + play::kNoticeNs));
		now += play::kNoticeNs;
		PT_CHECK(before.rgba == gone.rgba && before.rgba.size() == after.rgba.size() && !after.rgba.empty());
		const std::size_t strip = std::size_t{before.extent.width} * render::kRgbaBytes * play::kNoticeSize.height;
		PT_CHECK(!std::equal(before.rgba.begin(), before.rgba.begin() + static_cast<std::ptrdiff_t>(strip), after.rgba.begin()));
		PT_CHECK(std::equal(before.rgba.begin() + static_cast<std::ptrdiff_t>(strip), before.rgba.end(),
							after.rgba.begin() + static_cast<std::ptrdiff_t>(strip)));
	}
}

}  // namespace pt::play_test
