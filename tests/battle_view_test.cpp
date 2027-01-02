// The battle picture (docs/design/battle-view.md): how the background and the two sprites are laid out, and, with
// PT_ROM, the art read from the player's ROM.

#include <algorithm>
#include <cstdio>
#include <set>
#include <span>
#include <cstdlib>

#include "apps/battle_view.h"
#include "formats/text.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace {

std::array<std::uint8_t, 4> at(const render::Picture &p, std::uint32_t x, std::uint32_t y) {
	const std::size_t i = (std::size_t{y} * p.extent.width + x) * 4;
	return {p.rgba[i], p.rgba[i + 1], p.rgba[i + 2], p.rgba[i + 3]};
}

// A sprite of one colour, opaque only in its top left pixel and its bottom right one.
assets::PokemonSprite dots(std::uint8_t red, std::uint8_t height) {
	assets::PokemonSprite s{{assets::kSpriteSize, assets::kSpriteSize, std::vector<std::uint8_t>(assets::kSpriteSize * assets::kSpriteSize * 4)}, height};
	for (const std::size_t i : {std::size_t{0}, std::size_t{assets::kSpriteSize * assets::kSpriteSize - 1}}) {
		s.picture.rgba[i * 4] = red;
		s.picture.rgba[i * 4 + 3] = 255;
	}
	return s;
}

// The background everywhere but where a sprite is opaque; each sprite at its place, lowered by its height less its
// rise.
void layout() {
	apps::BattleArt art;
	art.background = {assets::kBattleWidth, assets::kBattleHeight,
					  std::vector<std::uint8_t>(std::size_t{assets::kBattleWidth} * assets::kBattleHeight * 4, 9)};
	art.sprites = {dots(100, 8), dots(200, 20)};
	art.sprites[0].rise = 1;
	art.sprites[1].rise = 1;
	const render::Picture p = apps::battlePicture(art);
	PT_CHECK(p.extent.width == 256 && p.extent.height == 192 && p.rgba.size() == 256u * 192 * 4);
	PT_CHECK(at(p, 24, 80)[0] == 100 && at(p, 24 + 79, 80 + 79)[0] == 100);  // the player's at (24, 73 + 8 - 1)
	PT_CHECK(at(p, 152, 30)[0] == 200 && at(p, 152 + 79, 30 + 79)[0] == 200);  // the other side's at (152, 11 + 20 - 1)
	PT_CHECK(at(p, 25, 80) == (std::array<std::uint8_t, 4>{9, 9, 9, 9}) && at(p, 0, 0)[0] == 9);
	// A platform's middle at its resting place, under the sprites.
	formats::Image platform{256, 256, std::vector<std::uint8_t>(256u * 256 * 4)};
	for (const std::size_t i : {std::size_t{128 * 256 + 128}, std::size_t{128 * 256 + 160}}) {
		platform.rgba[i * 4 + 1] = 50;
		platform.rgba[i * 4 + 3] = 255;
	}
	art.platforms = {platform, platform};
	const render::Picture withPlatforms = apps::battlePicture(art);
	PT_CHECK(at(withPlatforms, 64, 136)[1] == 50 && at(withPlatforms, 96, 136)[1] == 50 && at(withPlatforms, 192, 88)[1] == 50);
	PT_CHECK(at(withPlatforms, 24, 80)[0] == 100);  // the sprite over it
	// The message box over everything at (0, 144), its clear pixels in the fill colour.
	art.message = {{256, 48}, std::vector<std::uint8_t>(256u * 48 * 4)};
	art.message.rgba[(5 * 256 + 5) * 4 + 2] = 70;
	art.message.rgba[(5 * 256 + 5) * 4 + 3] = 255;
	art.messageFill = 0x001F;
	// A double adds its light to what it lies over, each channel up to the DS's most; a battler that is not there has none.
	apps::BattleArt doubled = art;
	doubled.stage.doubles = {{.battler = 1, .right = 10, .own = 16, .under = 5}, {.battler = 2, .own = 16, .under = 16}};
	const render::Picture light = apps::battlePicture(doubled);
	PT_CHECK(at(light, 162, 30)[0] == (25 << 3 | 25 >> 2) && at(light, 152, 30)[0] == 200 && at(light, 163, 30)[0] == 9);
	doubled.stage.doubles = {{.battler = 1, .own = 16, .under = 16}};
	PT_CHECK(at(apps::battlePicture(doubled), 152, 30)[0] == 255);
	// One that sinks is lower, and nothing of it is under the place of its feet.
	apps::BattleArt sinks = art;
	constexpr std::uint32_t kWide = 80, kToFeet = 60;
	formats::Image &tall = sinks.sprites[1].picture;
	for (std::uint32_t k = 0; k < kWide * kWide; ++k) {
		tall.rgba[std::size_t{k} * 4] = 200;
		tall.rgba[std::size_t{k} * 4 + 3] = k / kWide < kToFeet ? 255 : 0;
	}
	sinks.stage.pokemon[1].sunk = 8;
	const render::Picture low = apps::battlePicture(sinks);
	PT_CHECK(at(low, 162, 37)[0] == 9 && at(low, 162, 38)[0] == 200 && at(low, 162, 89)[0] == 200 && at(low, 162, 90)[0] == 9);
	sinks.stage.pokemon[1].sunk = 80;
	PT_CHECK(at(apps::battlePicture(sinks), 162, 89)[0] == 9);
	// One that comes out: nothing of its 60 rows at first, all of them in place after them.
	sinks.stage.pokemon[1].sunk = 0;
	const auto topOf = [&](std::int32_t risen) {
		sinks.stage.pokemon[1].risen = risen;
		const render::Picture out = apps::battlePicture(sinks);
		std::uint32_t y = 0;
		while (y < 130 && at(out, 162, y)[0] != 200) {
			++y;
		}
		return y;
	};
	PT_CHECK(topOf(0) == 130 && topOf(8) == 82 && topOf(56) == 34 && topOf(64) == 26 && topOf(72) == 30 && topOf(80) == 30);
	// A flat picture is drawn about its middle, mirrored and with the light under it.
	apps::BattleArt flat = art;
	const auto dots = std::make_shared<const formats::Image>(formats::Image{2, 2, {80, 0, 0, 255, 0, 80, 0, 255, 80, 0, 0, 255, 0, 80, 0, 255}});
	flat.stage.flats = {{.picture = dots, .at = {100, 20}}, {.picture = dots, .at = {110, 20}, .mirrored = true}, {.picture = dots, .at = {120, 20}, .size = {512, 512}}};
	const render::Picture laid = apps::battlePicture(flat);
	PT_CHECK(at(laid, 99, 19)[0] == 80 && at(laid, 100, 20)[1] == 80 && at(laid, 109, 19)[1] == 80 && at(laid, 110, 19)[0] == 80);
	PT_CHECK(at(laid, 118, 18)[0] == 80 && at(laid, 121, 21)[1] == 80 && at(laid, 122, 20)[1] != 80);
	flat.stage.flash = 16;
	const render::Picture white = apps::battlePicture(flat);
	PT_CHECK(at(white, 99, 19)[0] == 80 && at(white, 90, 19)[2] == 255 && at(white, 90, 19)[0] == 255);
	PT_CHECK(apps::flatMiddles(false)[1] == (std::array<std::int32_t, 2>{192, 48}));
	// Two lights over each other: the top one alone is added to what is under both.
	apps::BattleArt both = art;
	both.stage.flats = {{.picture = dots, .at = {100, 20}, .own = 8, .under = 0}, {.picture = dots, .at = {100, 20}, .own = 8, .under = 16}};
	apps::BattleArt top = art;
	top.stage.flats = {both.stage.flats[1]};
	PT_CHECK(apps::battlePicture(both).rgba == apps::battlePicture(top).rgba);
	// The sides close over the background and not over the Pokémon.
	apps::BattleArt closing = art;
	closing.stage.shut = 128;
	closing.stage.backdrop = {0x7FFF, 8};
	const render::Picture shut = apps::battlePicture(closing);
	PT_CHECK(at(shut, 5, 5)[0] == 123 && at(shut, 250, 5)[0] == 123 && at(shut, 5, 5)[2] == 123);
	closing.stage.shut = 20;
	const render::Picture ajar = apps::battlePicture(closing);
	PT_CHECK(at(ajar, 19, 5)[0] == 123 && at(ajar, 236, 5)[1] == 123 && at(ajar, 20, 5)[0] != 123);
	// A double in grey: as bright as its colour, and no colour.
	apps::BattleArt grey = art;
	grey.stage.doubles = {{.battler = 1, .grey = 128}};
	const render::Picture greyed = apps::battlePicture(grey);
	const render::Picture plain = apps::battlePicture(art);
	bool seen = false;
	for (std::size_t k = 0; k + 3 < plain.rgba.size(); k += 4) {
		if (greyed.rgba[k] != plain.rgba[k] || greyed.rgba[k + 1] != plain.rgba[k + 1]) {
			seen = true;
			PT_CHECK(greyed.rgba[k] == greyed.rgba[k + 1] && greyed.rgba[k] == greyed.rgba[k + 2] && greyed.rgba[k] < 132);
		}
	}
	PT_CHECK(seen);
	// A Pokémon's shadow, and none where the stage has none.
	apps::BattleArt shaded = art;
	for (assets::PokemonSprite &s : shaded.sprites) {
		s.shadow = {assets::kShadowWidth, assets::kShadowHeight, std::vector<std::uint8_t>(assets::kShadowWidth * assets::kShadowHeight * 4, 255)};
	}
	PT_CHECK(apps::battlePicture(shaded).rgba != apps::battlePicture(art).rgba);
	shaded.stage.noShadows = true;
	PT_CHECK(apps::battlePicture(shaded).rgba == apps::battlePicture(art).rgba);
	// Nor has one in the ground.
	shaded.stage.noShadows = false;
	apps::BattleArt plainer = art;
	shaded.stage.pokemon[0].sunk = shaded.stage.pokemon[1].sunk = plainer.stage.pokemon[0].sunk = plainer.stage.pokemon[1].sunk = 8;
	PT_CHECK(apps::battlePicture(shaded).rgba == apps::battlePicture(plainer).rgba);
	// Water over the ground: a Pokémon stands in it, and a clear dot of it changes nothing.
	apps::BattleArt washed = art;
	// Two rows of it, from the screen's sixth on.
	washed.stage.water = {std::make_shared<const formats::Image>(formats::Image{1, 2, {0, 0, 255, 255, 0, 0, 255, 255}}), {3, -5}, 16, 0};
	const render::Picture wet = apps::battlePicture(washed);
	PT_CHECK(at(wet, 0, 5)[2] == 255 && at(wet, 255, 6)[2] == 255 && at(wet, 0, 5)[0] == 0 && at(wet, 0, 4)[2] == 9 && at(wet, 0, 7)[2] == 9);
	const auto dry = apps::battlePicture(art).rgba;
	washed.stage.water.at = {0, -30};
	PT_CHECK(at(apps::battlePicture(washed), 152, 30)[0] == 200);  // a Pokémon's dot is over it
	washed.stage.water.picture = std::make_shared<const formats::Image>(formats::Image{1, 1, {0, 0, 255, 0}});
	PT_CHECK(apps::battlePicture(washed).rgba == dry);
	// A double behind the Pokémon: none of it is seen where that stands.
	apps::BattleArt hind = art;
	hind.stage.doubles = {{.battler = 1, .own = 8, .under = 8, .behind = true}};
	PT_CHECK(apps::battlePicture(hind).rgba == apps::battlePicture(art).rgba);
	hind.stage.doubles[0].right = 20;
	const auto beside = apps::battlePicture(hind).rgba;
	PT_CHECK(beside != apps::battlePicture(art).rgba);
	hind.stage.doubles[0].right = 0;
	hind.stage.doubles[0].behind = false;
	PT_CHECK(apps::battlePicture(hind).rgba != apps::battlePicture(art).rgba);
	// The background in grey, and no Pokémon with it.
	apps::BattleArt dull = art;
	for (std::size_t k = 0; k < dull.background.rgba.size(); k += 4) {
		dull.background.rgba[k] = 200;
	}
	const render::Picture bright = apps::battlePicture(dull);
	dull.stage.grey = true;
	const render::Picture dulled = apps::battlePicture(dull);
	PT_CHECK(at(bright, 0, 0)[0] != at(bright, 0, 0)[1] && at(dulled, 0, 0)[0] == at(dulled, 0, 0)[1] && at(dulled, 0, 0)[0] == at(dulled, 0, 0)[2]);
	PT_CHECK(at(dulled, 24, 80) == at(bright, 24, 80));
	// A double whose rows go to the side: the dot of its first row is found there, and nowhere past the screen.
	std::array<std::int8_t, assets::kSpriteSize> rows{};
	rows[0] = 10;
	rows[79] = 127;
	apps::BattleArt slanted = art;
	slanted.stage.pokemon[1].hidden = true;
	slanted.stage.doubles = {{.battler = 1, .rows = rows}};
	const render::Picture leaning = apps::battlePicture(slanted);
	PT_CHECK(at(leaning, 162, 30)[0] == (25 << 3 | 25 >> 2) && at(leaning, 152, 30)[0] != 200 && at(leaning, 231, 109)[0] != 200);
	// A cover is seen only where the Pokémon is, and its clear dots show the Pokémon as it is.
	apps::BattleArt covered = art;
	covered.stage.cover = apps::StageCover{.battler = 1, .picture = std::make_shared<const formats::Image>(formats::Image{2, 1, {248, 0, 0, 255, 0, 0, 0, 0}}),
										   .left = -1, .own = 12, .under = 4};
	const render::Picture shone = apps::battlePicture(covered), bare = apps::battlePicture(art);
	std::array<int, 2> changed{};
	for (std::size_t k = 0; k < shone.rgba.size(); k += 4) {
		changed[k / 4 % 2] += std::ranges::equal(std::span(shone.rgba).subspan(k, 4), std::span(bare.rgba).subspan(k, 4)) ? 0 : 1;
	}
	PT_CHECK(changed[0] == 0 && changed[1] > 0);
	// A shaken ground goes down with its platforms, and the row it leaves is black.
	apps::BattleArt shaken = art;
	shaken.stage.groundDown = 5;
	const render::Picture lower = apps::battlePicture(shaken);
	PT_CHECK(at(lower, 0, 4)[0] == 0 && at(lower, 0, 5)[0] == 9 && at(lower, 192, 93)[1] == 50);
	// A move's own background, round at its edges, in the place of the battle's and of the platforms; a clear dot is black.
	apps::BattleArt own = art;
	own.stage.instead = std::make_shared<const formats::Image>(
		formats::Image{2, 1, {10, 20, 30, 255, 200, 200, 200, 0}});
	own.stage.insteadAt = {-1, 5};
	const render::Picture instead = apps::battlePicture(own);
	const auto redAt = [&](std::size_t x, std::size_t y) { return instead.rgba[(y * 256 + x) * 4]; };
	PT_CHECK(redAt(0, 0) == 0 && redAt(1, 0) == 10 && redAt(2, 0) == 0);
	PT_CHECK(redAt(65, 120) == 10 && redAt(191, 100) == 10);	 // where the platforms are
	own.stage.insteadBent[1] = -1;	// one row alone
	const render::Picture bent = apps::battlePicture(own);
	PT_CHECK(at(bent, 1, 0)[0] == 10 && at(bent, 1, 1)[0] == 0 && at(bent, 2, 1)[0] == 10 && at(bent, 1, 2)[0] == 10);
	const render::Picture withBox = apps::battlePicture(art);
	PT_CHECK(at(withBox, 0, 144) == (std::array<std::uint8_t, 4>{255, 0, 0, 255}) && at(withBox, 255, 191)[0] == 255);
	PT_CHECK(at(withBox, 5, 149) == (std::array<std::uint8_t, 4>{0, 0, 70, 255}) && at(withBox, 0, 143)[0] == 9);
}

// Bars: rounded down, never empty while the value is above 0.
void bars() {
	PT_CHECK(apps::barFill(23, 23, 48) == 48 && apps::barFill(0, 23, 48) == 0 && apps::barFill(1, 200, 48) == 1);
	PT_CHECK(apps::barFill(7, 16, 96) == 42 && apps::barFill(50, 100, 48) == 24 && apps::barFill(5, 0, 48) == 0);
	PT_CHECK(apps::barFill(30, 20, 48) == 48);
}

// A box from synthetic art: each strip tile and digit tile one solid colour index, so where each is drawn shows.
void hpBox() {
	assets::HpBoxArt art;
	const auto solid = [](std::size_t count, auto valueOf) {
		formats::g2d::Tiles t;
		for (std::size_t k = 0; k < count; ++k) {
			const auto v = static_cast<std::uint8_t>(valueOf(k));
			t.data.insert(t.data.end(), 32, static_cast<std::uint8_t>(v | v << 4));
		}
		return t;
	};
	art.boxes = {solid(128, [](std::size_t) { return 4; }), solid(128, [](std::size_t) { return 4; })};
	art.strip = solid(assets::kHpStripTiles, [](std::size_t k) { return k == 0x0A ? 6 : k == 0x02 ? 7 : k == 0x05 ? 13 : k == 0x1C ? 11 : k == 0x14 ? 12 : k == 0x13 ? 14 : k == 0x1D ? 9 : k == 0x25 ? 10 : 3; });
	art.digits = solid(11, [](std::size_t k) { return k == 2 ? 1 : 2; });  // digit 2 ink, the rest shadow
	for (std::size_t i = 0; i < 16; ++i) {
		art.colors[i] = static_cast<std::uint16_t>(i);  // red = index, so the picture reads back as indices
	}
	formats::Font font;
	const auto red = [](const formats::Image &p, std::uint32_t x, std::uint32_t y) { return p.rgba[(std::size_t{y} * p.width + x) * 4] >> 3; };
	apps::HpBoxShown shown{{}, std::nullopt, 2, 23, 23, 7, 16};
	const formats::Image player = apps::hpBoxPicture(art, font, 0, shown);
	PT_CHECK(player.width == 128 && player.height == 64);
	PT_CHECK(red(player, 72, 32) == 6 && red(player, 119, 39) == 6 && red(player, 71, 32) == 4);  // full: tile 0x0A
	PT_CHECK(red(player, 104, 20) == 0xE && red(player, 112, 20) == 0xF && red(player, 104, 19) == 4);  // level 2, left
	PT_CHECK(red(player, 64, 40) == 0xF && red(player, 72, 40) == 0xE && red(player, 80, 40) == 2);  // " 23", right
	PT_CHECK(red(player, 96, 40) == 0xE && red(player, 104, 40) == 2 && red(player, 112, 40) == 0xF);  // "23 ", left
	PT_CHECK(red(player, 24, 48) == 10 && red(player, 63, 48) == 10 && red(player, 64, 48) == 3 && red(player, 72, 48) == 9);  // 42 of 96
	PT_CHECK(red(player, 24, 16) == 0xF && red(player, 87, 31) == 0xF);  // the name's empty window is paper
	shown.hp = 4;  // 8 pixels: red, tile 0x14 + 8, then empty red tiles
	const formats::Image low = apps::hpBoxPicture(art, font, 1, shown);
	PT_CHECK(red(low, 56, 32) == 11 && red(low, 64, 32) == 12 && red(low, 103, 39) == 12);
	shown.hp = 13;  // 27 pixels: green, three full tiles, tile 0x02 + 3, then empty green tiles
	const formats::Image green = apps::hpBoxPicture(art, font, 1, shown);
	PT_CHECK(red(green, 56, 32) == 6 && red(green, 80, 32) == 13 && red(green, 88, 32) == 7);
	shown.hp = 5;  // 10 pixels: yellow, tile 0x0B + 8 then 0x0B + 2
	const formats::Image yellow = apps::hpBoxPicture(art, font, 1, shown);
	PT_CHECK(red(yellow, 56, 32) == 14 && red(yellow, 72, 32) == 3);
	PT_CHECK(red(green, 24, 48) == 4);  // no EXP bar on the other side's box
	// Double battles: each battler's own tiles; the player's bar at x 64 and level at x 96, with no numbers or EXP bar.
	art.doubleBoxes = {solid(128, [](std::size_t) { return 5; }), solid(128, [](std::size_t) { return 8; }),
					   solid(128, [](std::size_t) { return 5; }), solid(128, [](std::size_t) { return 8; })};
	shown.hp = 23;
	const formats::Image left = apps::doubleHpBoxPicture(art, font, 0, shown);
	PT_CHECK(left.width == 128 && left.height == 64);
	PT_CHECK(red(left, 64, 32) == 6 && red(left, 111, 39) == 6 && red(left, 63, 32) == 5 && red(left, 112, 32) == 5);
	PT_CHECK(red(left, 96, 20) == 0xE && red(left, 104, 20) == 0xF);  // level 2
	PT_CHECK(red(left, 72, 40) == 5 && red(left, 104, 40) == 5 && red(left, 24, 48) == 5);
	const formats::Image foe = apps::doubleHpBoxPicture(art, font, 3, shown);
	PT_CHECK(red(foe, 56, 32) == 6 && red(foe, 55, 32) == 8 && red(foe, 88, 20) == 0xE);
}

// A double battle: the four sprites and boxes at their places by battler, the player's left Pokémon over its ally.
void doubleLayout() {
	apps::DoubleArt art;
	art.background = {assets::kBattleWidth, assets::kBattleHeight,
					  std::vector<std::uint8_t>(std::size_t{assets::kBattleWidth} * assets::kBattleHeight * 4, 9)};
	art.sprites = {dots(10, 8), dots(20, 0), dots(30, 8), dots(40, 0)};
	for (auto &s : art.sprites) {
		s.rise = 0;
	}
	const render::Picture p = apps::doubleBattlePicture(art);
	PT_CHECK(at(p, 0, 81)[0] == 10 && at(p, 40, 89)[0] == 30 && at(p, 176, 11)[0] == 20 && at(p, 136, 3)[0] == 40);
	for (std::size_t b = 0; b < 4; ++b) {
		art.hpBoxes[b] = {128, 64, std::vector<std::uint8_t>(128u * 64 * 4)};
		art.hpBoxes[b].rgba[(20 * 128 + 20) * 4] = static_cast<std::uint8_t>(100 + b);
		art.hpBoxes[b].rgba[(20 * 128 + 20) * 4 + 3] = 255;
	}
	// A foe's shadow stands 68 rows under its place, a row lower than in a single battle.
	apps::DoubleArt shaded = art;
	shaded.hpBoxes = {};
	const auto dark = static_cast<std::size_t>(assets::kShadowWidth) * assets::kShadowHeight;
	shaded.sprites[3].shadow = {assets::kShadowWidth, assets::kShadowHeight, std::vector<std::uint8_t>(dark * 4, 255)};
	const render::Picture shadows = apps::doubleBattlePicture(shaded);
	const auto middle = static_cast<std::uint32_t>(136 + assets::kSpriteSize / 2);
	PT_CHECK(at(shadows, middle, 3 + 67)[0] == 9 && at(shadows, middle, 3 + 68)[0] == 255);
	// What a move draws goes on a layer where the Pokémon and their shadows are solid and the rest is empty.
	shaded.stage.over = [&](formats::Image &layer) {
		const auto dot = [&](std::uint32_t x, std::uint32_t y) { return &layer.rgba[(std::size_t{y} * layer.width + x) * 4]; };
		PT_CHECK(dot(0, 81)[0] == 10 && dot(0, 81)[3] == 255 && dot(middle, 3 + 68)[3] == 255 && dot(100, 20)[3] == 0);
		dot(100, 20)[0] = 209;
		dot(100, 20)[3] = 51;
	};
	const render::Picture lit = apps::doubleBattlePicture(shaded);
	PT_CHECK(at(lit, 100, 20)[0] == 49 && at(lit, 101, 20)[0] == 9 && at(lit, 0, 81)[0] == 10);
	const render::Picture boxes = apps::doubleBattlePicture(art);
	for (std::size_t b = 0; b < 4; ++b) {
		const auto x = static_cast<std::uint32_t>(apps::kDoubleHpBoxAt[b][0] + 20), y = static_cast<std::uint32_t>(apps::kDoubleHpBoxAt[b][1] + 20);
		PT_CHECK(at(boxes, x, y)[0] == 100 + b);
	}
}

// The platform tables are read from overlay 16 where it is loaded, and refused when they lie outside it.
void platformTables() {
	std::vector<std::uint8_t> overlay(0x200, 0);
	const std::uint32_t base = assets::kPlatformTiles[1].offset - 0x10;
	const auto put16 = [&](std::uint32_t address, std::uint16_t v) {
		overlay[address - base] = static_cast<std::uint8_t>(v);
		overlay[address - base + 1] = static_cast<std::uint8_t>(v >> 8);
	};
	put16(assets::kPlatformTiles[0].offset + 4, 127);
	put16(assets::kPlatformTiles[1].offset + 4, 130);
	put16(assets::kPlatformColors.offset + 2 * 7, 2);
	auto tables = assets::readPlatformTables(overlay, base);
	PT_CHECK(tables && tables->tiles[0][2] == 127 && tables->tiles[1][2] == 130 && tables->colors[2][1] == 2);
	PT_CHECK(!assets::readPlatformTables(std::span(overlay).first(0x100), base));
	PT_CHECK(!assets::readPlatformTables(overlay, base + 0x40));
}

// Every species has a picture in each form, from both sides, plain and shiny, and whichever gender is asked: no place
// that draws a Pokémon can be refused one. Its height is the picture's blank rows, but for two of Rotom's fronts, whose
// heights the ROM has the other way round.
void everySprite(const fs::Tree &tree) {
	std::size_t drawn = 0, otherHeight = 0, empty = 0;
	std::set<std::uint16_t> formed;
	for (std::uint16_t species = 1; species <= assets::kLastSpecies; ++species) {
		const std::uint8_t forms = assets::spriteForms(species);
		if (forms > 1) {
			formed.insert(species);
		}
		for (std::uint32_t which = 0; which < forms * 8u; ++which) {
			const assets::SpriteChoice choice{.species = species, .back = (which & 1) != 0, .female = (which & 2) != 0,
											  .shiny = (which & 4) != 0, .form = static_cast<std::uint8_t>(which / 8)};
			auto s = assets::pokemonSprite(tree, choice);
			PT_CHECK(s.has_value());
			if (!s) {
				std::printf("species %u form %u: %s\n", species, choice.form, s.error().message.c_str());
				continue;
			}
			++drawn;
			std::uint32_t used = 0;
			for (std::size_t i = 3; i < s->picture.rgba.size(); i += 4) {
				used = s->picture.rgba[i] != 0 ? static_cast<std::uint32_t>(i / 4 / assets::kSpriteSize) + 1 : used;
			}
			empty += used == 0 ? 1u : 0u;
			if (used + s->height != assets::kSpriteSize) {
				++otherHeight;
				PT_CHECK(species == 479 && !choice.back && (choice.form == 2 || choice.form == 3));
				if (!choice.female && !choice.shiny) {
					std::printf("species %u form %u %s: height %u, blank rows %u\n", species, choice.form,
								choice.back ? "back" : "front", s->height, assets::kSpriteSize - used);
				}
			}
		}
	}
	std::printf("battle_view_test: %zu pictures of %u species, %zu with other heights than their blank rows\n", drawn,
				assets::kLastSpecies, otherHeight);
	PT_CHECK(otherHeight == 8 && empty == 0 && formed == (std::set<std::uint16_t>{201, 351, 386, 412, 413, 421, 422, 423, 479, 487, 492, 493}));
	// Spinda's spots: they move with the personality, change only colours, and are not on its back.
	const auto spinda = [&](std::uint32_t personality, bool back) {
		return assets::pokemonSprite(tree, {.species = 327, .back = back, .personality = personality});
	};
	auto one = spinda(0x88888888, false), other = spinda(0x00000000, false), behind = spinda(0, true), same = spinda(1, true);
	PT_CHECK(one && other && one->picture.rgba != other->picture.rgba);
	PT_CHECK(behind && same && behind->picture.rgba == same->picture.rgba);
	for (std::size_t i = 3; one && other && i < one->picture.rgba.size(); i += 4) {
		PT_CHECK(one->picture.rgba[i] == other->picture.rgba[i]);
	}
	// The forms' pictures differ; one past the last is form 0's.
	const auto shellos = [&](std::uint8_t form) { return assets::pokemonSprite(tree, {.species = 422, .form = form}); };
	const auto west = shellos(0), east = shellos(1), past = shellos(2);
	PT_CHECK(west && east && past && west->picture.rgba != east->picture.rgba && past->picture.rgba == west->picture.rgba);
	// What cannot be read is clear, not an error.
	const auto clear = assets::spriteOrClear(tree, {.species = assets::kLastSpecies + 1});
	PT_CHECK(clear.picture.width == assets::kSpriteSize && std::ranges::count(clear.picture.rgba, 0) == 80 * 80 * 4);
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("battle_view_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto ground = assets::battleBackground(tree, 0);
	// Twice the screen's width: the opening slides it in.
	PT_CHECK(ground && ground->width == 512 && ground->height == 192 && ground->rgba.size() == 512u * 192 * 4);
	PT_CHECK(!assets::battleBackground(tree, assets::kBattleBackgrounds) && !assets::battleBackground(tree, 0, 3));
	// Platform kinds 2 (wild-jit) and 0 (battle-jit), as the harness found them; every kind's two platforms draw.
	auto tables = assets::readPlatformTables(*image);
	PT_CHECK(tables && tables->tiles[0][2] == 127 && tables->tiles[1][2] == 130 && tables->colors[2][0] == 1);
	PT_CHECK(tables && tables->tiles[0][0] == 135 && tables->tiles[1][0] == 136 && tables->colors[0][0] == 7);
	std::size_t platforms = 0;
	for (std::uint8_t kind = 0; tables && kind < assets::kPlatformKinds; ++kind) {
		for (std::uint8_t side = 0; side < 2; ++side) {
			for (std::uint8_t time = 0; time < 3; ++time) {
				auto p = assets::battlePlatform(tree, *tables, kind, side, time);
				platforms += p && p->width == 256 && std::ranges::any_of(p->rgba, [](std::uint8_t v) { return v != 0; }) ? 1u : 0u;
			}
		}
	}
	PT_CHECK(platforms == assets::kPlatformKinds * 2 * 3 - 3);  // kind 23's other side, member 176, is blank
	PT_CHECK(tables && !assets::battlePlatform(tree, *tables, assets::kPlatformKinds, 0) && !assets::battlePlatform(tree, *tables, 0, 2));
	// The battle's bank and the species' names: "What will {0} do?" is message 921; species 387's name is TURTWIG
	// (battle-view.md, Messages).
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto font = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto glyphs = font ? formats::readFont(*font) : std::unexpected(font.error());
	auto banks = tree.archive("msgdata/pl_msg.narc");
	PT_CHECK(glyphs && banks);
	if (glyphs && banks) {
		auto battle = banks->member(apps::kBattleMessages);
		auto names = banks->member(apps::kSpeciesNames);
		auto battleBank = battle ? formats::readBank(*battle, glyphs->glyphs.size()) : std::unexpected(battle.error());
		auto nameBank = names ? formats::readBank(*names, glyphs->glyphs.size()) : std::unexpected(names.error());
		PT_CHECK(battleBank && battleBank->size() > 921 && nameBank && nameBank->size() > 493);
		if (battleBank && battleBank->size() > 921 && nameBank && nameBank->size() > 493) {
			const auto &what = (*battleBank)[921].tokens;
			PT_CHECK(!what.empty() && what[0].code == 0x141 && std::ranges::any_of(what, [](const formats::Token &t) {
						 return t.kind == formats::Token::Kind::Command && t.code >> 8 == 0x01 && !t.params.empty() && t.params[0] == 0;
					 }));
			std::vector<std::uint16_t> name;
			for (const formats::Token &t : (*nameBank)[387].tokens) {
				name.push_back(t.code);
			}
			PT_CHECK(name == (std::vector<std::uint16_t>{0x13E, 0x13F, 0x13C, 0x13E, 0x141, 0x133, 0x131}));
		}
	}
	// The HP boxes' art, and the strip's full green HP tile: rows of ink, green, green, ink, edge (battle-view.md).
	auto boxArt = assets::readHpBoxArt(*image, tree);
	PT_CHECK(boxArt && boxArt->strip.count() == assets::kHpStripTiles && boxArt->digits.count() >= 11);
	PT_CHECK(boxArt && std::ranges::all_of(boxArt->doubleBoxes, [](const formats::g2d::Tiles &t) { return t.count() == 128; }));
	if (boxArt) {
		PT_CHECK(boxArt->strip.pixel(0x0A, 0, 2) == 0xE && boxArt->strip.pixel(0x0A, 0, 3) == 6 && boxArt->strip.pixel(0x0A, 7, 6) == 5);
	}
	PT_CHECK(!assets::readHpStrip(std::vector<std::uint8_t>(64), assets::kHpStrip.offset));
	// Heights are the blank rows below each frame (battle-view.md): Starly's front 20, Turtwig's back 8.
	auto starly = assets::pokemonSprite(tree, {.species = 396});
	auto turtwig = assets::pokemonSprite(tree, {.species = 387, .back = true});
	PT_CHECK(starly && starly->height == 20 && starly->rise == 1 && turtwig && turtwig->height == 8 && turtwig->rise == 1);
	// Gyarados and Koffing stand by pl_poke_data's rise, not poke_yofs's 0 and 16 (tools/harness/view_battle_rise.py).
	auto gyarados = assets::pokemonSprite(tree, {.species = 130}), koffing = assets::pokemonSprite(tree, {.species = 109});
	PT_CHECK(gyarados && gyarados->rise == -8 && koffing && koffing->rise == 9);
	for (const auto *s : {&starly, &turtwig}) {
		if (!*s) {
			continue;
		}
		const formats::Image &picture = (*s)->picture;
		std::uint32_t lowest = 0;
		for (std::uint32_t y = 0; y < picture.height; ++y) {
			for (std::uint32_t x = 0; x < picture.width; ++x) {
				lowest = picture.rgba[(std::size_t{y} * picture.width + x) * 4 + 3] != 0 ? y : lowest;
			}
		}
		PT_CHECK(lowest + 1 + (*s)->height == assets::kSpriteSize);
	}
	PT_CHECK(assets::pokemonSprite(tree, {.species = 396, .shiny = true}).has_value());
	PT_CHECK(!assets::pokemonSprite(tree, {.species = 0}) && !assets::pokemonSprite(tree, {.species = 494}));
	everySprite(tree);
}

}  // namespace

int main() {
	layout();
	bars();
	hpBox();
	doubleLayout();
	platformTables();
	playersRom();
	return test::finish("battle_view_test");
}
