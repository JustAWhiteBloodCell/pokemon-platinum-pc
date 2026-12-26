// A battle's opening (docs/design/battle-view.md, Opening): its parts, sounds and places at the frames
// tools/harness/view_battle_opening.py logged, and its art and pictures from the ROM. With PT_OPENING_PICTURES, a
// folder, every frame of a wild and a trainer's opening as the player's house shows it, to compare with the game's.

#include "battle_screen.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "apps/battle_screen_trainer.h"
#include "apps/fame_screen.h"
#include "rom_fixture.h"

namespace pt::battle_screen_test {

using apps::BattleOpening;
using apps::OpeningPart;

namespace {

// A picture of `size` dots a side, for places alone.
formats::Image square(std::uint32_t size) {
	formats::Image out{size, size, {}};
	out.rgba.resize(std::size_t{size} * size * 4);
	return out;
}

apps::OpeningArt squares() {
	apps::OpeningArt art;
	art.back.assign(8, square(80));
	art.ball.fill(std::vector<formats::Image>(10, square(32)));
	art.row.assign(27, square(256));
	return art;
}

struct Sound {
	std::uint32_t frame;
	std::uint16_t id;
	bool operator==(const Sound &) const = default;
};

std::vector<Sound> soundsOf(BattleOpening opening, std::uint32_t frames) {
	std::vector<Sound> out;
	for (std::uint32_t f = 1; f <= frames; ++f) {
		for (const apps::PannedSound &sound : opening.step().sounds) {
			out.push_back({f, sound.sequence});
		}
	}
	return out;
}

BattleOpening with(OpeningPart part, std::uint32_t frames, bool trainer = true) {
	BattleOpening out;
	out.trainer = trainer;
	for (auto &row : out.rows) {
		row.fill(apps::RowBall::Empty);
		row[0] = apps::RowBall::Well;
	}
	out.frames[static_cast<std::size_t>(part)] = frames;
	return out;
}

apps::BattleStage stageOf(const BattleOpening &opening) {
	return apps::openingStage(opening, squares(), {square(80), square(80)}, {4, 4, 4, 4});
}

}  // namespace

// Each ball's own colour is on what comes out of it, a Poké Ball's for an item that is no ball.
void ballColors() {
	std::vector<std::uint8_t> table;
	for (std::uint16_t item = 0; item <= apps::kLastBall; ++item) {
		const auto color = static_cast<std::uint16_t>(0x1200 + item);
		table.push_back(static_cast<std::uint8_t>(color & 0xFF));
		table.push_back(static_cast<std::uint8_t>(color >> 8));
	}
	const auto colors = apps::readBallColors(rom::Bytes(table));
	PT_CHECK(colors && apps::grownOut(*colors, 1, 0).tint.color == 0x1201 && apps::grownOut(*colors, apps::kLastBall, 0).tint.color == 0x1210);
	PT_CHECK(colors && apps::grownOut(*colors, 0, 0).tint.color == 0x1204 && apps::grownOut(*colors, 17, 0).tint.color == 0x1204);
	for (std::size_t length = 0; length < table.size(); ++length) {
		PT_CHECK(!apps::readBallColors(rom::Bytes(table).first(length)));
	}
}

// The thrown ball and the foe on the frames the harness saw (battle-view.md, Catching), counted from the throw's sound.
void thrownBall() {
	std::vector<formats::Image> pictures(apps::kOpenCell, square(32));
	pictures.push_back(square(64));
	const auto at = [&](std::uint32_t frames, apps::BallThrow thrown = {.ball = 4}) {
		thrown.frames = frames;
		return apps::throwStage(thrown, pictures, {});
	};
	const auto stands = [](const apps::BattleStage &stage, std::int32_t left, std::int32_t top) {
		return stage.pictures.size() == 1 && stage.pictures[0].left == left && stage.pictures[0].top == top;
	};
	PT_CHECK(at(6).pictures.empty());
	PT_CHECK(stands(at(7), -19, 106) && stands(at(25), 106, 18) && stands(at(35), 176, 39) && stands(at(62), 176, 39));
	PT_CHECK(stands(at(82), 160, 23) && stands(at(130), 176, 39) && stands(at(166), 176, 42) && stands(at(184), 176, 70));
	PT_CHECK(stands(at(194), 176, 53) && stands(at(500, {.ball = 4, .shakes = 3, .caught = true}), 176, 70));
	// The foe stands whole, shrinks into the ball, and grows out of it once it breaks.
	PT_CHECK(at(90).pokemon[1].size == apps::kFullPokemonSize && at(91).pokemon[1].size == 224 && at(105).pokemon[1].hidden);
	PT_CHECK(at(286).pokemon[1].hidden && at(289).pokemon[1].size == 32 && at(303).pokemon[1].size == apps::kFullPokemonSize);
	PT_CHECK(at(303).pokemon[1].tint.amount == apps::kMixParts && at(351).pokemon[1].tint.amount == 0);
	PT_CHECK(stands(at(285), 160, 54) && at(308).pictures.empty());
	// The flash, a shake to the left and to the right, and the dark ball of a catch.
	PT_CHECK(at(142).pictures[0].tint.amount == 3 && at(148).pictures[0].tint.amount == 12 && at(158).pictures[0].tint.amount == 0);
	const apps::BallThrow caught{.ball = 4, .shakes = 3, .caught = true};
	PT_CHECK(stands(at(266, caught), 174, 70) && stands(at(270, caught), 176, 70) && stands(at(272, caught), 178, 70));
	PT_CHECK(stands(at(336, caught), 175, 70) && stands(at(276, caught), 176, 70));
	PT_CHECK(at(482, caught).pictures[0].tint.amount == 7 && at(484, caught).pictures[0].tint.amount == 10);
	PT_CHECK(at(900, caught).pokemon[1].hidden);
	// A Master Ball shuts 4 frames sooner, and all after that comes sooner with it.
	PT_CHECK(stands(at(126, {.ball = 1}), 176, 39) && stands(at(162, {.ball = 1}), 176, 42));

	// Turning by a quarter moves the dot at the middle's right to under it.
	formats::Image dot = square(4);
	dot.rgba[(2 * 4 + 3) * 4 + 3] = 255;
	const formats::Image turned = apps::turnedPicture(dot, 0x4000);
	PT_CHECK(turned.rgba[(1 * 4 + 2) * 4 + 3] == 255 || turned.rgba[(3 * 4 + 2) * 4 + 3] == 255);
	PT_CHECK(apps::rollingCell(0) == 0 && apps::rollingCell(4) == 2 && apps::rollingCell(23) == 7 && apps::rollingCell(-1) == 7);
}

void openingParts() {
	// The slide: at rest for 54 frames, then 8 dots every 2 frames; the ground white, the box black.
	const apps::BattleStage still = stageOf(with(OpeningPart::Slide, 53, false));
	PT_CHECK(still.slide == 272 && still.drift == 132 && still.white == apps::kMixParts && still.box == 0);
	PT_CHECK(still.pokemon[0].hidden && !still.pokemon[1].hidden && still.pokemon[1].tint.amount == 8);
	PT_CHECK(!still.hpBoxes[0] && !still.hpBoxes[1]);
	PT_CHECK(stageOf(with(OpeningPart::Slide, 54)).slide == 264);
	const apps::BattleStage rested = stageOf(with(OpeningPart::Slide, 120));
	PT_CHECK(rested.slide == 0 && rested.drift == 0 && rested.white == 0 && rested.box == apps::kMixParts);
	PT_CHECK((soundsOf(with(OpeningPart::Slide, 0), 120) == std::vector<Sound>{{1, 0x84F}, {44, 0x850}}));

	// Each side's six balls are heard, a Pokémon's and an empty place's apart.
	const std::vector<Sound> rolled = soundsOf(with(OpeningPart::Rows, 0), 80);
	PT_CHECK(rolled.size() == 13 && rolled[0] == (Sound{1, 0x711}));
	PT_CHECK(std::ranges::count(rolled, 0x712, &Sound::id) == 2);
	// Both rows end spread out, their balls 16 dots apart.
	const apps::BattleStage rows = stageOf(with(OpeningPart::Rows, 90));
	PT_CHECK(rows.pictures.size() == 16);  // the two trainers, and a bar and six balls a side
	if (rows.pictures.size() == 16) {
		PT_CHECK(rows.pictures[2].left == 224 - 128 && rows.pictures[3].left == 162 - 128 && rows.pictures[8].left == 242 - 128);
		PT_CHECK(rows.pictures[9].left == 32 - 128 && rows.pictures[10].left == 94 - 128 && rows.pictures[15].left == 14 - 128);
	}

	// The foe's trainer steps away 5 dots every 2 frames.
	PT_CHECK(stageOf(with(OpeningPart::Slide, 200)).pictures[0].left == 152);
	PT_CHECK(stageOf(with(OpeningPart::FoeThrow, 3)).pictures[0].left == 157);

	// A ball opens, the Pokémon grows from it and cries, and its box comes in.
	BattleOpening thrown = with(OpeningPart::PlayerThrow, 0);
	std::uint32_t opened = 0, cried = 0;
	for (std::uint32_t f = 1; f <= apps::kThrowToStands + 95; ++f) {
		const BattleOpening::Heard heard = thrown.step();
		opened = heard.sounds.empty() ? opened : f;
		cried = heard.cries.empty() ? cried : f;
	}
	PT_CHECK(opened == 94 && cried == 110);
	const apps::BattleStage out = stageOf(thrown);
	PT_CHECK(!out.pokemon[0].hidden && out.pokemon[0].size == apps::kFullPokemonSize && out.pokemon[0].tint.amount == 0);
	PT_CHECK(out.hpBoxes[0] == 0);
	BattleOpening growing = with(OpeningPart::FoeThrow, 54);
	growing.outs[1] = 8;
	PT_CHECK(stageOf(growing).pokemon[1].size == 128);

	// Eggs are left out of a row, and the rest move up.
	std::vector<sim::battle::Battler> party(4);
	party[0].egg = true;
	party[1].hp = 0;
	party[2].hp = party[3].hp = 5;
	party[3].status = 1;
	using enum apps::RowBall;
	PT_CHECK((apps::rowOf(party) == std::array{Fainted, Well, Status, Empty, Empty, Empty}));
}

// The delay before a cry and the front animation (battle-view.md): a species' record, a file that ends early refused; and a
// wild Pokémon's cry later by the one, its line by the other, in the opening's step.
void cryDelays() {
	constexpr std::uint8_t kSlow = 13;  // a movement of 107 frames
	constexpr std::size_t kRecord = 0x59, kBack = 0x2B;
	std::vector<std::uint8_t> records((assets::kLastSpecies + 1u) * kRecord);
	records[41 * kRecord] = 10;
	records[41 * kRecord + kBack] = 4;
	records[41 * kRecord + 2] = 9;  // its movement begins 18 frames later
	records[41 * kRecord + kBack + 1] = kSlow;
	const auto read = assets::cryDelays(records);
	PT_CHECK(read && read->size() == assets::kLastSpecies + 1u && (*read)[41].front == 10 && (*read)[41].back == 4 && (*read)[40].front == 0);
	for (const std::size_t size : {std::size_t{0}, kRecord - 1, kRecord, records.size() - 1}) {
		PT_CHECK(!assets::cryDelays(std::span(records).first(size)));
	}

	// The longer of the movement and the pictures, each a time and a step of 2 frames, and 3 frames over.
	const auto moves = [&](std::uint8_t movement, std::uint8_t delay, std::initializer_list<std::uint8_t> steps) {
		std::vector<std::uint8_t> one = records;
		const std::size_t at = 7 * kRecord;
		one[at + 1] = movement;
		one[at + 2] = delay;
		std::size_t step = at + 3;
		for (auto s = steps.begin(); s != steps.end(); s += 2, step += 4) {
			one[step] = s[0];
			one[step + 1] = s[1];
		}
		one[step] = 0xFF;
		const auto got = assets::cryDelays(one);
		return got ? (*got)[7].moves : std::uint16_t{0};
	};
	constexpr std::uint8_t kShort = 70, kFromFirst = 0xFE, kFromSecond = 0xFD;  // kShort's own frames are not known
	PT_CHECK(moves(kSlow, 0, {}) == 107 && moves(kSlow, 7, {}) == 121 && moves(kShort, 0, {}) == 3);
	PT_CHECK(moves(kShort, 0, {0, 8, 1, 25}) == 73);
	PT_CHECK(moves(kShort, 0, {0, 6, 1, 6, kFromFirst, 2}) == 59);
	PT_CHECK(moves(kShort, 0, {0, 8, 0, 6, 1, 6, kFromSecond, 2}) == 77);
	PT_CHECK(moves(kShort, 0, {0, 6, 1, 6, 0xF9, 2}) == 31);                      // forward: the end
	PT_CHECK(moves(kShort, 0, {0, 255, kFromFirst, 255}) == 1000);                // at most
	PT_CHECK(moves(200, 0, {0, 4}) == 13);                                        // no such movement

	apps::Pacing pacing;
	PT_CHECK(apps::cryWait(pacing, 41, 1) == 0 && apps::entranceWait(pacing, 41, 1) == 59);  // no table
	pacing.cryDelays = *read;
	PT_CHECK(apps::cryWait(pacing, 41, 1) == 19 && apps::cryWait(pacing, 41, 0) == 7 && apps::cryWait(pacing, 40, 1) == 0);
	PT_CHECK(apps::cryWait(pacing, assets::kLastSpecies + 1u, 1) == 0);
	// The frames of the foe's cry and of its line's start, for a species that cries at once and for 41.
	const auto begins = [&](std::uint16_t species) {
		sim::battle::BattleState state = battle(sim::battle::Kind::Wild);
		state.battlers[1].species = species;
		apps::BattleScreen s = apps::openBattle(state, data(), text(), pacing);
		apps::playOpening(s, {state.battlers[0]}, 1, text(), pacing);
		std::array<std::uint32_t, 2> out{};
		for (std::uint32_t f = 1; f < 1000 && out[1] == 0; ++f) {
			(void)apps::stepBattleScreen(s, {}, pacing);
			out[0] = s.cries.empty() ? out[0] : f;
			out[1] = s.line ? f : 0;
		}
		return out;
	};
	const auto [cries, says] = begins(40);
	const auto [later, saysLater] = begins(41);
	PT_CHECK(cries != 0 && later == cries + 19 && says > cries && saysLater == says + 18);
	// The player's side: 44 over its animation to the menu, and never less than 95.
	PT_CHECK(apps::entranceWait(pacing, 41, 1) == 73 && apps::entranceWait(pacing, 41, 0) == 151 && apps::entranceWait(pacing, 40, 0) == 99);
	pacing.cryDelays[40].backMoves = 40;
	PT_CHECK(apps::entranceWait(pacing, 40, 0) == 95 && apps::entranceWait(apps::Pacing{}, 41, 0) == 95);
}

void openingInPlay() {
	const char *path = std::getenv("PT_ROM");
	auto image = path != nullptr ? rom::Image::load(path) : std::unexpected(rom::Error{"PT_ROM not set"});
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	const auto delays = assets::readCryDelays(tree);
	PT_CHECK(delays && (*delays)[66].front == 10 && (*delays)[387].back == 13);  // view_battle_cry.py's
	// view_battle_entrance.py's: the longer one is the movement, or the pictures with no way back, one from the first or the second.
	for (const auto &[species, frames] : {std::pair{271, 55}, {145, 87}, {415, 121}, {316, 81}, {73, 101}, {424, 59}, {469, 103}, {235, 87}, {352, 77}}) {
		PT_CHECK(delays && (*delays)[static_cast<std::size_t>(species)].moves == frames);
	}
	for (const auto &[species, frames] : {std::pair{387, 75}, {433, 93}, {130, 63}, {440, 125}, {200, 125}, {109, 127}}) {
		PT_CHECK(delays && (*delays)[static_cast<std::size_t>(species)].backMoves == frames);
	}
	// The player's line after the foe's (battle-view.md, Letters): the ball sets it at MID and FAST for trainer 195's
	// Geodude, the letters at SLOW for every trainer.
	if (auto words = apps::readBattleText(tree); auto real = sim::battle::readData(*image)) {
		constexpr std::uint16_t kSentOut = 972, kSendsOut = 979;
		struct Seen {
			std::uint16_t trainer, species;
			std::uint32_t letter, frames;
		};
		for (const auto &[trainer, species, letter, frames] :
		     {Seen{195, 74, 8, 244}, {195, 74, 4, 162}, {195, 74, 1, 162}, {246, 74, 8, 244}, {320, 135, 8, 260}, {320, 135, 4, 154}, {1, 396, 8, 276},
		      {261, 469, 8, 276}, {261, 469, 4, 172}}) {
			apps::Pacing pacing;
			pacing.letter = letter;
			pacing.cryDelays = *delays;
			sim::battle::BattleState state = battle(sim::battle::Kind::Trainer);
			state.battlers[1].species = species;
			apps::BattleScreen screen = apps::openBattle(state, *real, *words, pacing);
			screen.trainerNames = apps::trainerNames(trainer, *real, *words);
			apps::playOpening(screen, {state.battlers[0]}, 2, *words, pacing);
			std::uint32_t sent = 0, own = 0;
			for (std::uint32_t f = 1; f < 2000 && own == 0; ++f) {
				(void)apps::stepBattleScreen(screen, {}, pacing);
				const std::uint16_t entry = screen.line ? screen.line->entry : std::uint16_t{0};
				sent = sent == 0 && entry == kSentOut ? f : sent;
				own = entry == kSendsOut ? f : own;
			}
			std::printf("battle_screen_test: trainer %u, a letter in %u frames: 979 follows 972 by %u\n", trainer, letter, own - sent);
			PT_CHECK(own - sent + 1 >= frames && own - sent <= frames + 1);
		}
	}
	// Every ball a Pokémon can be in has its pictures, and both players have theirs.
	const auto colors = apps::readBallColors(*image);
	PT_CHECK(colors.has_value());
	if (!colors) {
		return;
	}
	constexpr std::uint16_t kMostColor = 0x7FFF;
	PT_CHECK(colors->front() == 0);  // item 0 is not a ball
	for (std::uint16_t item = 1; item <= apps::kLastBall; ++item) {
		PT_CHECK((*colors)[item] != 0 && (*colors)[item] <= kMostColor);
		auto art = apps::readOpeningArt(tree, *colors, item % 2 == 0, {item, 4});
		PT_CHECK(art.has_value());
		if (!art) {
			std::printf("ball %u: %s\n", item, art.error().message.c_str());
		}
	}
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	auto grass = apps::Game::create(*image, options);
	PT_CHECK(grass.has_value());
	if (grass) {
		// The wild battle view_battle_picture.py compares with the game's is on background 0; its platforms are of kind 2.
		const auto place = (*grass)->battlePlace();
		PT_CHECK(place.background == 0 && place.time == 0);
	}
	const char *folder = std::getenv("PT_OPENING_PICTURES");
	if (folder == nullptr) {
		return;
	}
	options.zone = 412;
	options.at.reset();
	auto house = apps::Game::create(*image, options);
	auto real = sim::battle::readData(*image);
	auto words = apps::readBattleText(tree);
	auto boxes = assets::readHpBoxArt(*image, tree);
	auto tables = assets::readPlatformTables(*image);
	auto opening = apps::readOpeningArt(tree, *colors, false, {4, 4});
	PT_CHECK(house && real && words && boxes && tables && opening);
	if (!house || !real || !words || !boxes || !tables || !opening) {
		return;
	}
	const auto place = (*house)->battlePlace();
	std::printf("the house: background %u, ground %u\n", place.background, place.ground);
	constexpr std::uint16_t kTrainer = 195;
	for (const auto kind : {sim::battle::Kind::Wild, sim::battle::Kind::Trainer}) {
		const bool trainer = kind == sim::battle::Kind::Trainer;
		sim::battle::BattleState state = battle(kind);
		state.battlers[1].species = trainer ? 74 : 396;
		apps::BattleArt art;
		art.background = assets::battleBackground(tree, place.background, place.time).value_or(formats::Image{});
		for (std::uint8_t side = 0; side < 2; ++side) {
			art.platforms[side] = assets::battlePlatform(tree, *tables, place.ground, side, place.time).value_or(formats::Image{});
			art.sprites[side] = assets::spriteOrClear(tree, {.species = state.battlers[side].species, .back = side == 0});
		}
		apps::BattleScreen screen = apps::openBattle(state, *real, *words, {});
		screen.balls = {4, 4};
		formats::Image front;
		if (trainer) {
			screen.trainerNames = apps::trainerNames(kTrainer, *real, *words);
			front = apps::trainerFront(tree, static_cast<std::uint16_t>(real->trainers[kTrainer].trainerClass)).value_or(formats::Image{});
		}
		apps::playOpening(screen, {state.battlers[0]}, trainer ? 2 : 1, *words, {});
		for (std::uint32_t f = 0; f < 900 && screen.menu == apps::BattleMenu::None; ++f) {
			(void)apps::stepBattleScreen(screen, {}, {});
			const render::Picture picture = apps::battleScreenPicture(screen, art, *boxes, *words, front, &*opening);
			char name[32];
			std::snprintf(name, sizeof name, "/%s%04u.rgba", trainer ? "t" : "w", f);
			if (std::FILE *file = std::fopen((folder + std::string(name)).c_str(), "wb")) {
				std::fwrite(picture.rgba.data(), 1, picture.rgba.size(), file);
				std::fclose(file);
			}
		}
	}
}

}  // namespace pt::battle_screen_test
