// The battle picture (docs/design/battle-view.md): how the background and the two sprites are laid out, and, with
// PT_ROM, the art read from the player's ROM.

#include <cstdio>
#include <cstdlib>

#include "apps/battle_view.h"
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
	playersRom();
	return test::finish("battle_view_test");
}
