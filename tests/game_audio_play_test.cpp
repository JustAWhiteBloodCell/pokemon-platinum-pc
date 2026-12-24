// What play asks to be heard (docs/design/play-audio.md): the cues of a game stepped from the player's ROM (PT_ROM).
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include "apps/game_audio.h"
#include "rom_fixture.h"

using namespace pt;

namespace {

// Pushing into a wall plays 1537 as each bump begins, every 34 frames (tools/harness/audio_bump.py).
void bumps(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options) {
	constexpr int kBumpFrames = 34, kFrames = 800;
	options.zone = 3;  // Jubilife City: left of its first warp there is a wall
	auto game = apps::Game::create(image, options);
	auto zones = apps::zoneMusic(tree);
	PT_CHECK(game && zones);
	if (!game || !zones) {
		return;
	}
	apps::AudioCues cues(std::move(*zones), nullptr);
	std::vector<int> at;
	for (int frame = 0; frame < kFrames; ++frame) {
		PT_CHECK((*game)->step({.dx = -1}).has_value());
		if (std::ranges::contains(cues.next(**game, true).sounds, apps::kBumpSound)) {
			at.push_back(frame);
		}
	}
	PT_CHECK(at.size() > 5);
	for (std::size_t i = 1; i < at.size(); ++i) {
		PT_CHECK(at[i] - at[i - 1] == kBumpFrames);
	}
	std::printf("game_audio_play_test: %zu bumps in %d frames\n", at.size(), kFrames);
}

using Zones = std::vector<std::array<std::uint16_t, 2>>;

constexpr std::uint16_t kRoute = 342, kTown = 411;
constexpr std::array<std::int32_t, 2> kAboveTown{111, 861}, kAbovePond{108, 890};

// A zone's music is its night's from 20:00 to 3:59 (tools/harness/audio_field_music.py).
void night(const rom::Image &image, const Zones &zones, apps::PlayOptions options) {
	PT_CHECK(zones[kRoute][0] != zones[kRoute][1]);
	options.zone = kRoute;
	options.at = kAboveTown;
	struct Hour {
		std::uint8_t hour;
		bool night;
	};
	for (const Hour h : {Hour{3, true}, Hour{4, false}, Hour{19, false}, Hour{20, true}}) {
		options.hour = h.hour;
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (game) {
			apps::AudioCues cues(zones, nullptr);
			PT_CHECK(cues.next(**game, false).music == zones[kRoute][h.night ? 1 : 0]);
		}
	}
}

// The story's music takes the zone's place while its flag is set, chosen on the entry and as 82 starts the music again
// (tools/harness/audio_story_music.py).
void story(const rom::Image &image, const Zones &zones, apps::PlayOptions options) {
	constexpr std::uint16_t kZone = 201, kFlag = 0x988, kDay = 1023, kNight = 1052;
	constexpr std::uint16_t kGrand = 305, kFirstFlag = 0x985, kSecondFlag = 0x986;
	const auto flagged = [](std::initializer_list<std::uint16_t> flags) {
		script::ScriptState s;
		for (const std::uint16_t f : flags) {
			PT_CHECK(script::setFlag(s, f, true).has_value());
		}
		return s;
	};
	PT_CHECK(!apps::storyMusic({}, kZone, false) && !apps::storyMusic(flagged({kFlag}), kZone + 1, false));
	PT_CHECK(apps::storyMusic(flagged({kFlag}), kZone, false) == kDay && apps::storyMusic(flagged({kFlag}), kZone, true) == kNight);
	PT_CHECK(apps::storyMusic(flagged({kSecondFlag}), kGrand, false) == 1067);
	PT_CHECK(apps::storyMusic(flagged({kFirstFlag, kSecondFlag}), kGrand, false) == 1016);

	options.zone = kZone;
	options.hour = 12;
	apps::AudioCues cues(zones, nullptr);
	const auto music = [&](script::ScriptState scripts) -> std::optional<std::uint16_t> {
		options.scripts = std::move(scripts);
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		return game ? cues.next(**game, false).music : std::nullopt;
	};
	PT_CHECK(music({}) == zones[kZone][0] && music(flagged({kFlag})) == zones[kZone][0]);
	auto again = flagged({kFlag});
	again.musicStarts = 1;
	PT_CHECK(music(again) == kDay);
	cues = apps::AudioCues(zones, nullptr);
	PT_CHECK(music(flagged({kFlag})) == kDay);
}

// Steps `game` with `input` until the field's music is `music`, at most `frames`: that cue, or none.
std::optional<apps::AudioCue> until(apps::Game &game, apps::AudioCues &cues, sim::FieldInput input, std::uint16_t music,
									int frames) {
	for (int k = 0; k < frames; ++k) {
		PT_CHECK(game.step(input).has_value());
		if (auto cue = cues.next(game, true); cue.music == music) {
			return cue;
		}
	}
	return std::nullopt;
}

// Walking into another zone fades the music over a border's frames.
void border(const rom::Image &image, const Zones &zones, apps::PlayOptions options) {
	options.zone = kRoute;
	options.at = kAboveTown;
	options.facing = sim::Facing::Down;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	apps::AudioCues cues(zones, nullptr);
	PT_CHECK(cues.next(**game, false).fade == 0);
	const auto cue = until(**game, cues, {.dz = 1}, zones[kTown][0], 200);
	PT_CHECK(cue && cue->fade == apps::kBorderFade);
}

// Out of the gate house the Cycling Road's own music is the first heard on it (tools/harness/audio_choose.py).
void cyclingRoad(const rom::Image &image, const Zones &zones, apps::PlayOptions options) {
	constexpr std::uint16_t kGateHouse = 80, kRoad = 350, kRoadMusic = 1189;
	options.zone = kGateHouse;
	options.at = {7, 11};
	options.facing = sim::Facing::Down;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	apps::AudioCues cues(zones, nullptr);
	std::vector<std::uint16_t> heard;
	for (int k = 0; k < 200; ++k) {
		const bool inside = (*game)->state().zone == kGateHouse;
		PT_CHECK((*game)->step(inside ? sim::FieldInput{.dz = 1} : sim::FieldInput{}).has_value());
		const auto music = cues.next(**game, true).music;
		if (music && (heard.empty() || heard.back() != *music)) {
			heard.push_back(*music);
		}
	}
	PT_CHECK((*game)->state().zone == kRoad);
	PT_CHECK((heard == std::vector<std::uint16_t>{zones[kGateHouse][0], kRoadMusic}));
}

// A boulder pushed with Strength: 0x627 as each push begins, and 0x623 once as it lands in a pit
// (tools/harness/audio_boulder.py).
void boulders(const rom::Image &image, const Zones &zones, apps::PlayOptions options) {
	struct Case {
		std::uint16_t zone;
		std::array<std::int32_t, 2> at;
		sim::Facing facing;
		sim::FieldInput held;
		int frames;
		std::vector<std::uint16_t> heard;
	};
	const std::array cases{Case{245, {41, 33}, sim::Facing::Down, {.dz = 1}, 80, {0x627, 0x627}},
						   Case{579, {17, 34}, sim::Facing::Right, {.dx = 1}, 40, {0x627, 0x623}}};
	PT_CHECK(script::setFlag(options.scripts, sim::strengthFlag, true).has_value());
	for (const Case &c : cases) {
		options.zone = c.zone;
		options.at = c.at;
		options.facing = c.facing;
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game) {
			continue;
		}
		apps::AudioCues cues(zones, nullptr);
		std::vector<std::uint16_t> heard;
		int first = -1;
		for (int k = 0; k < 200; ++k) {
			const bool holds = first < 0 || k - first < c.frames;
			PT_CHECK((*game)->step(holds ? c.held : sim::FieldInput{}).has_value());
			for (const std::uint16_t sound : cues.next(**game, true).sounds) {
				if (sound == apps::kPushSound || sound == sim::kFallSound) {
					first = first < 0 ? k : first;
					heard.push_back(sound);
				}
			}
		}
		PT_CHECK(heard == c.heard);
	}
}

// Surfing from the pond's edge: the hop's two sounds, and the surfing music in place of the zone's, by a fade.
void surfing(const rom::Image &image, const Zones &zones, apps::PlayOptions options) {
	constexpr int kFrames = 1500, kPressEvery = 40;
	options.zone = kTown;
	options.at = kAbovePond;
	options.facing = sim::Facing::Down;
	options.badges = 1u << 3;  // Surf's
	sim::battle::Battler member;
	member.species = 387;
	member.level = 30;
	member.hp = member.maxHp = 80;
	member.moves = {57, 0, 0, 0};  // Surf
	options.party = {member};
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	apps::AudioCues cues(zones, nullptr);
	std::vector<std::uint16_t> sounds;
	std::optional<std::uint16_t> fade;
	for (int k = 0; k < kFrames && (sounds.empty() || sounds.back() != apps::kLandingSound); ++k) {
		PT_CHECK((*game)->step({}, k % kPressEvery == 0).has_value());
		const auto cue = cues.next(**game, true);
		if (cue.music == apps::kSurfMusic && !fade) {
			fade = cue.fade;
		}
		std::ranges::copy_if(cue.sounds, std::back_inserter(sounds),
							 [](std::uint16_t s) { return s == apps::kJumpSound || s == apps::kLandingSound; });
	}
	PT_CHECK((*game)->state().ride == sim::Ride::Surf && fade == apps::kRideFade);
	PT_CHECK(sounds == (std::vector<std::uint16_t>{apps::kJumpSound, apps::kLandingSound}));
	// Off again at the pond's edge: the zone's music comes back.
	const auto off = until(**game, cues, {.dz = -1}, zones[kTown][0], 200);
	PT_CHECK(off && off->fade == apps::kRideFade && (*game)->state().ride == sim::Ride::Walk);
}

// A battle plays its foe's music: a wild legendary's, and a trainer's class's in a double battle too.
void battles(const rom::Image &image, const Zones &zones, apps::PlayOptions options) {
	constexpr std::uint16_t kDialga = 483, kDoubleTrainer = 112;
	sim::battle::Battler member;
	member.species = 387;
	member.level = 30;
	member.hp = member.maxHp = 80;
	member.moves = {33, 0, 0, 0};
	member.pp = {35, 0, 0, 0};
	options.zone = kRoute;
	options.at = kAboveTown;
	options.party = {member, member};
	const auto data = sim::battle::readData(image);
	PT_CHECK(data.has_value());
	const auto music = [&](const script::BattleRequest &asked) -> std::optional<std::uint16_t> {
		options.scripts = {};
		options.scripts.battle = asked;
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game || !data) {
			return std::nullopt;
		}
		apps::AudioCues cues(zones, &*data);
		PT_CHECK(!cues.next(**game, false).battle && (*game)->step({}).has_value());
		const auto fighting = cues.next(**game, true).battle;
		// Over in the game, its last lines still shown: its music goes on, then its victory's, then the field's.
		options.scripts = {};
		auto after = apps::Game::create(image, options);
		PT_CHECK(after.has_value());
		if (after) {
			const auto shows = [&](apps::BattleShown shown) { return cues.next(**after, false, {}, shown).battle; };
			const auto cls = data->trainers[asked.enemy1].trainerClass;
			PT_CHECK(shows(apps::BattleShown::Fighting) == fighting);
			PT_CHECK(shows(apps::BattleShown::Won) == (asked.enemy1 == 0 ? apps::kWildVictory : apps::trainerVictory(cls)));
			PT_CHECK(!shows(apps::BattleShown::None));
		}
		return fighting;
	};
	PT_CHECK(music({.wildSpecies = kDialga, .wildLevel = 47}) == apps::wildBattleMusic(kDialga));
	PT_CHECK(data && music({.enemy1 = kDoubleTrainer}) ==
						 apps::trainerBattleMusic(data->trainers[kDoubleTrainer].trainerClass));
	// 247 is the rival: beside another trainer their own music does not play.
	PT_CHECK(data && music({.enemy1 = 247, .partner = 613, .enemy2 = 415}) == apps::twoTrainersMusic(data->trainers[247].trainerClass));
}

// A trainer's own music plays from 234 until the battle's, in place of the field's (tools/harness/audio_sight_music.py).
void sight(const rom::Image &image, const Zones &zones, apps::PlayOptions options) {
	constexpr std::uint16_t kSeen = 14, kSeenMusic = 1104;
	const auto data = sim::battle::readData(image);
	auto sights = apps::readSightMusic(image);
	PT_CHECK(data && sights && sights->size() == apps::kSightMusicPairs);
	if (!data || !sights) {
		return;
	}
	sim::battle::Battler member;
	member.species = 387;
	member.level = 30;
	member.hp = member.maxHp = 80;
	member.moves = {33, 0, 0, 0};
	member.pp = {35, 0, 0, 0};
	options.party = {member};
	options.zone = kRoute;
	options.at = kAboveTown;
	options.scripts.trainerMusic = kSeen;
	options.scripts.battle = script::BattleRequest{.enemy1 = kSeen};
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	apps::AudioCues cues(zones, &*data, *sights);
	PT_CHECK(cues.next(**game, false).battle == kSeenMusic);
	apps::AudioCues bare(zones, &*data);
	PT_CHECK(bare.next(**game, false).battle == apps::kOtherSightMusic);
	PT_CHECK((*game)->step({}).has_value());
	PT_CHECK(cues.next(**game, true).battle == apps::trainerBattleMusic(data->trainers[kSeen].trainerClass));
}

// In the Snowpoint Gym a slide right from (7, 14) breaks one snowball (tools/harness/field_snowballs.py), with one sound.
void snowball(const rom::Image &image, const Zones &zones, apps::PlayOptions options) {
	constexpr int kFrames = 400, kHeld = 4;
	options.zone = 167;
	options.at = {7, 14};
	options.facing = sim::Facing::Right;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	const auto people = (*game)->state().people.size();
	apps::AudioCues cues(zones, nullptr);
	std::ptrdiff_t sounds = 0;
	for (int k = 0; k < kFrames; ++k) {
		PT_CHECK((*game)->step({.dx = static_cast<std::int8_t>(k < kHeld ? 1 : 0)}).has_value());
		sounds += std::ranges::count(cues.next(**game, true).sounds, apps::kSnowballSound);
	}
	PT_CHECK((*game)->state().x == 13 && (*game)->state().people.size() == people - 1 && sounds == 1);
}

// The bicycle's music, as 80's, ends as the player walks into another zone.
void bicycleBorder(const rom::Image &image, const Zones &zones, apps::PlayOptions options) {
	options.zone = kRoute;
	options.at = kAboveTown;
	options.facing = sim::Facing::Down;
	options.scripts.music = script::kBikeMusic;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	apps::AudioCues cues(zones, nullptr);
	PT_CHECK(cues.next(**game, false).music == script::kBikeMusic);
	const auto cue = until(**game, cues, {.dz = 1}, zones[kTown][0], 200);
	PT_CHECK(cue && cue->fade == apps::kBorderFade && !(*game)->scripts().music);
}

// Off the bicycle or the water the zone's music is chosen again: the night's, when night came on the way
// (tools/harness/audio_choose.py).
void gettingOff(const rom::Image &image, const Zones &zones, apps::PlayOptions options) {
	PT_CHECK(zones[kTown][0] != zones[kTown][1]);
	options.zone = kTown;
	script::ScriptState on, surfs;
	on.bikeAsked = true;
	surfs.mount = script::Mount{.kind = script::MountKind::Surf};
	for (const script::ScriptState &rides : {on, surfs}) {
		apps::AudioCues cues(zones, nullptr);
		const auto heard = [&](const script::ScriptState &scripts, std::uint8_t hour, bool step) -> std::optional<std::uint16_t> {
			options.scripts = scripts;
			options.hour = hour;
			auto game = apps::Game::create(image, options);
			PT_CHECK(game.has_value() && (!step || (*game)->step({}).has_value()));
			return game ? cues.next(**game, step).music : std::nullopt;
		};
		PT_CHECK(heard({}, 12, false) == zones[kTown][0] && heard({}, 21, false) == zones[kTown][0]);
		(void)heard(rides, 21, true);
		PT_CHECK(heard({}, 21, false) == zones[kTown][1]);
	}
}

// 80's music ends with a 190 warp into the same zone too (tools/harness/script_music.py).
void sameZone(const rom::Image &image, const Zones &zones, apps::PlayOptions options) {
	constexpr std::uint16_t kOther = 1098;
	options.zone = kRoute;
	options.at = kAboveTown;
	options.scripts.music = kOther;
	options.scripts.warpTo = script::WarpTo{kRoute, static_cast<std::uint16_t>(kAboveTown[0]),
												static_cast<std::uint16_t>(kAboveTown[1]), 0};
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	apps::AudioCues cues(zones, nullptr);
	PT_CHECK(cues.next(**game, false).music == kOther);
	PT_CHECK(until(**game, cues, {}, zones[kRoute][0], 10).has_value());
}

// With a recording in the save, the player's Chatot cries as it in the modes the game allows, a foe's never.
void recordedCries(const rom::Image &image, apps::PlayOptions options) {
	constexpr std::uint8_t kGrowl = 9;
	options.zone = kRoute;
	options.at = kAboveTown;
	options.scripts.chatter.assign(script::kChatterBytes, 0xF0);
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	const std::array<apps::Cry, 4> cries{{{script::kChatotSpecies, apps::kCryFaint, apps::kCryPanPlayer},
										  {script::kChatotSpecies, kGrowl, apps::kCryPanPlayer},
										  {script::kChatotSpecies, apps::kCryPlain, apps::kCryPanFoe},
										  {396, apps::kCryPlain, apps::kCryPanPlayer}}};
	apps::AudioCue cue;
	apps::AudioCues::addBattleCries(**game, cries, cue);
	PT_CHECK(cue.cries.size() == cries.size() && cue.cries[0].recorded != 0 && cue.recording.size() == script::kChatterBytes);
	PT_CHECK(std::ranges::count_if(cue.cries, [](const apps::Cry &c) { return c.recorded != 0; }) == 1);
}

// Chatter from the party menu: with no microphone the script says that it did not work and asks again, and B ends it.
// With a recording in the state, the saved file has it (tools/harness/audio_chatot_script.py).
void chatterScript(const rom::Image &image, apps::PlayOptions options) {
	constexpr std::uint16_t kChatter = 448;
	constexpr int kLimit = 3000, kPressEvery = 30;
	options.zone = kRoute;
	options.at = kAboveTown;
	options.party = {sim::battle::Battler{.species = script::kChatotSpecies, .level = 20, .hp = 50, .maxHp = 50}};
	options.party[0].moves = {kChatter, 33, 0, 0};
	auto game = apps::Game::create(image, options);
	PT_CHECK(game && (*game)->use(sim::PartyUse::Chatter, 0).has_value());
	if (!game) {
		return;
	}
	bool shown = false;
	int frame = 0;
	for (; frame < kLimit && !(*game)->scripts().contexts.empty(); ++frame) {
		PT_CHECK((*game)->step({.run = frame % kPressEvery == 0}).has_value() && (*game)->scriptError().empty());
		const auto &picture = (*game)->scripts().picture;
		shown = shown || (picture && picture->species == script::kChatotSpecies && picture->slot == 0);
	}
	PT_CHECK(shown && frame < kLimit && !(*game)->scripts().picture && (*game)->scripts().chatter.empty());
	std::printf("game_audio_play_test: Chatter's script with no microphone ends after %d frames\n", frame);
}

// 763's scene: its panned sounds, the field's music faded out and its own in its place, and the field's again at the end.
void legendScene(const rom::Image &image, const std::vector<std::array<std::uint16_t, 2>> &zones, apps::PlayOptions options) {
	options.zone = 220;
	options.at.reset();
	constexpr std::uint16_t kStorys = 1144;  // 80's before the scene
	// The scene from a part and a frame of it, and the cues of `steps` steps.
	const auto cues = [&](std::uint8_t part, std::uint32_t frame, int steps) {
		options.scripts = {};
		options.scripts.screen = script::Screen::Legend;
		options.scripts.music = kStorys;
		options.scripts.legend = script::LegendRun{.part = part, .frame = frame};
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		std::vector<apps::AudioCue> out;
		if (game) {
			apps::AudioCues made(zones, nullptr);
			out.push_back(made.next(**game, false));
			for (int k = 0; k < steps; ++k) {
				PT_CHECK((*game)->step({}).has_value());
				out.push_back(made.next(**game, true));
			}
		}
		return out;
	};
	const auto sound = cues(3, 156, 2);
	PT_CHECK(sound.size() == 3 && sound[1].panned == std::vector<apps::PannedSound>({{1746, -70}}) && sound[2].panned.empty());
	const auto fade = cues(10, 0, 19);
	PT_CHECK(fade.size() == 20 && fade[0].music && fade[1].fadeOut == 10 && !fade[1].music && fade[2].fadeOut == 0);
	PT_CHECK(fade.size() == 20 && !fade[18].music && fade[19].music == 1065 && fade[19].fade == 0);
	const auto end = cues(25, 481, 1);
	PT_CHECK(end.size() == 2 && end[0].music == 1215 && end[1].stopped && !end[1].music);
	const auto field = cues(26, 58, 1);
	PT_CHECK(!fade.empty() && fade[0].music == kStorys);
	PT_CHECK(field.size() == 2 && !field[0].music && field[1].music && field[1].music != kStorys);
}

}  // namespace

int main() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("game_audio_play_test: PT_ROM not set, the player's ROM not read\n");
		return test::finish("game_audio_play_test");
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (image) {
		const fs::Tree tree(*image);
		apps::PlayOptions options;
		options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
		bumps(*image, tree, options);
		const auto zones = apps::zoneMusic(tree);
		PT_CHECK(zones.has_value());
		if (zones) {
			night(*image, *zones, options);
			story(*image, *zones, options);
			border(*image, *zones, options);
			surfing(*image, *zones, options);
			cyclingRoad(*image, *zones, options);
			boulders(*image, *zones, options);
			battles(*image, *zones, options);
			sight(*image, *zones, options);
			recordedCries(*image, options);
			chatterScript(*image, options);
			bicycleBorder(*image, *zones, options);
			gettingOff(*image, *zones, options);
			sameZone(*image, *zones, options);
			snowball(*image, *zones, options);
			legendScene(*image, *zones, options);
		}
	}
	return test::finish("game_audio_play_test");
}
