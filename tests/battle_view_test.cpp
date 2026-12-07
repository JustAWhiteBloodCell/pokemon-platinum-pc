// The battle picture (docs/design/battle-view.md): how the background and the two sprites are laid out, and, with
// PT_ROM, the art read from the player's ROM.

#include <algorithm>
#include <cstdio>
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
	const render::Picture withBox = apps::battlePicture(art);
	PT_CHECK(at(withBox, 0, 144) == (std::array<std::uint8_t, 4>{255, 0, 0, 255}) && at(withBox, 255, 191)[0] == 255);
	PT_CHECK(at(withBox, 5, 149) == (std::array<std::uint8_t, 4>{0, 0, 70, 255}) && at(withBox, 0, 143)[0] == 9);
}

// The platform tables are read from overlay 16 where it is loaded, and refused when they lie outside it.
void platformTables() {
	std::vector<std::uint8_t> overlay(0x200, 0);
	const std::uint32_t base = assets::kPlatformTilesAddress[1] - 0x10;
	const auto put16 = [&](std::uint32_t address, std::uint16_t v) {
		overlay[address - base] = static_cast<std::uint8_t>(v);
		overlay[address - base + 1] = static_cast<std::uint8_t>(v >> 8);
	};
	put16(assets::kPlatformTilesAddress[0] + 4, 127);
	put16(assets::kPlatformTilesAddress[1] + 4, 130);
	put16(assets::kPlatformColorsAddress + 2 * 7, 2);
	auto tables = assets::readPlatformTables(overlay, base);
	PT_CHECK(tables && tables->tiles[0][2] == 127 && tables->tiles[1][2] == 130 && tables->colors[2][1] == 2);
	PT_CHECK(!assets::readPlatformTables(std::span(overlay).first(0x100), base));
	PT_CHECK(!assets::readPlatformTables(overlay, base + 0x40));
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
	PT_CHECK(ground && ground->width == 256 && ground->height == 192 && ground->rgba.size() == 256u * 192 * 4);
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
	// Heights are the blank rows below each frame (battle-view.md): Starly's front 20, Turtwig's back 8.
	auto starly = assets::pokemonSprite(tree, {.species = 396});
	auto turtwig = assets::pokemonSprite(tree, {.species = 387, .back = true});
	PT_CHECK(starly && starly->height == 20 && starly->rise == 1 && turtwig && turtwig->height == 8 && turtwig->rise == 1);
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
	PT_CHECK(!assets::pokemonSprite(tree, {.species = 201}));  // Unown's forms: not drawn yet
	// Every species without forms has both sprites, its heights matching its blank rows.
	std::size_t drawn = 0, matching = 0, females = 0;
	for (std::uint16_t species = 1; species <= 493; ++species) {
		for (const bool back : {false, true}) {
			// Female-only species have their sprites in the female members alone; the others are empty.
			auto s = assets::pokemonSprite(tree, {.species = species, .back = back});
			if (!s) {
				s = assets::pokemonSprite(tree, {.species = species, .back = back, .female = true});
				females += s ? 1u : 0u;
			}
			if (!s) {
				continue;
			}
			++drawn;
			std::uint32_t lowest = 0;
			for (std::size_t i = 3; i < s->picture.rgba.size(); i += 4) {
				lowest = s->picture.rgba[i] != 0 ? static_cast<std::uint32_t>(i / 4 / assets::kSpriteSize) : lowest;
			}
			matching += lowest + 1 + s->height == assets::kSpriteSize ? 1u : 0u;
		}
	}
	std::printf("battle_view_test: %zu sprites drawn (%zu of female-only species), %zu with heights equal to their blank rows\n",
				drawn, females, matching);
	PT_CHECK(drawn == 2 * (493 - assets::kSpritesNotDrawn) && matching == drawn);
}

}  // namespace

int main() {
	layout();
	platformTables();
	playersRom();
	return test::finish("battle_view_test");
}
