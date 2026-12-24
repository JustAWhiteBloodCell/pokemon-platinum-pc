// Battles in play with the species whose pictures go by form, from the player's ROM.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "battle_screen.h"
#include "rom_fixture.h"

namespace pt::battle_screen_test {

namespace {

bool seen(const assets::PokemonSprite &sprite) {
	for (std::size_t i = 3; i < sprite.picture.rgba.size(); i += 4) {
		if (sprite.picture.rgba[i] != 0) {
			return true;
		}
	}
	return false;
}

// A script's wild battle against `species`, the lead of the same species in `form`: it opens with both pictures.
void meet(const rom::Image &image, const fs::Tree &tree, std::uint16_t species, std::uint8_t form) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	options.party = {{.species = species, .level = 30, .attack = 80, .defence = 60, .speed = 70, .spAttack = 60,
					  .spDefence = 60, .hp = 90, .maxHp = 90, .moves = {33, 0, 0, 0}, .pp = {35, 0, 0, 0}, .form = form}};
	options.scripts.battle = script::BattleRequest{.wildSpecies = species, .wildLevel = 5};
	auto made = apps::Game::create(image, options);
	auto play = apps::BattlePlay::create(image, tree);
	PT_CHECK(made.has_value() && play.has_value());
	if (!made || !play) {
		return;
	}
	auto begun = (*made)->step({});
	auto stepped = begun ? play->step(**made, {}) : std::unexpected(begun.error());
	const bool right = stepped && play->screen() && seen(play->sprites()[0]) && seen(play->sprites()[1]);
	if (!right) {
		std::printf("species %u form %u: %s\n", species, form, stepped ? "a picture is clear" : stepped.error().message.c_str());
	}
	PT_CHECK(right);
}

}  // namespace

void formsInPlay() {
	const char *path = std::getenv("PT_ROM");
	auto image = path != nullptr ? rom::Image::load(path) : std::unexpected(rom::Error{"PT_ROM not set"});
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	constexpr std::uint16_t kSpinda = 327;
	int battles = 0;
	for (std::uint16_t species = 1; species <= assets::kLastSpecies; ++species) {
		const std::uint8_t last = static_cast<std::uint8_t>(assets::spriteForms(species) - 1);
		if (last != 0 || species == kSpinda) {
			meet(*image, tree, species, last);
			++battles;
		}
	}
	std::printf("battle_screen_test: %d species with other pictures met in play\n", battles);
}

}  // namespace pt::battle_screen_test
