// The first playable build's own parts: which character frame shows a state, the player's place, and the fixed tour.
// With PT_ROM: the game starts in a zone of the player's ROM, the tour walks the same way twice, and the player's
// character has its 32 frames, each one textured quad.
#include <cstdio>
#include <cstdlib>

#include "apps/play.h"
#include "rom_fixture.h"

using namespace pt;

namespace {

sim::FieldState at(sim::Facing facing, sim::Motion motion, std::uint16_t frame, std::uint16_t length, std::int32_t x = 0) {
	sim::FieldState s;
	s.facing = facing;
	s.motion = motion;
	s.frame = frame;
	s.length = length;
	s.x = x;
	return s;
}

void frames() {
	using sim::Facing;
	using sim::Motion;
	PT_CHECK(apps::characterFrame(at(Facing::Up, Motion::Stand, 0, 0)) == 0);
	PT_CHECK(apps::characterFrame(at(Facing::Down, Motion::Stand, 0, 0)) == 4);
	PT_CHECK(apps::characterFrame(at(Facing::Left, Motion::Stand, 0, 0)) == 8);
	PT_CHECK(apps::characterFrame(at(Facing::Right, Motion::Stand, 0, 0)) == 12);
	// A foot forward in the first half of a step, the other foot on the next tile; standing in the second half.
	PT_CHECK(apps::characterFrame(at(Facing::Down, Motion::Walk, 3, 16)) == 5);
	PT_CHECK(apps::characterFrame(at(Facing::Down, Motion::Walk, 3, 16, 1)) == 7);
	PT_CHECK(apps::characterFrame(at(Facing::Down, Motion::Walk, 8, 16)) == 4);
	// Running has its own frames, 16 on.
	PT_CHECK(apps::characterFrame(at(Facing::Right, Motion::Run, 0, 8)) == 29);
	PT_CHECK(apps::characterFrame(at(Facing::Right, Motion::Run, 4, 8)) == 28);
	PT_CHECK(apps::characterFrame(at(Facing::Up, Motion::Turn, 0, 8)) == 0);
}

void focus() {
	sim::FieldState s;
	s.x = 2;
	s.z = 3;
	s.y = 32 << 12;
	const auto f = apps::focusOf(s);
	PT_CHECK(f[0] == 40 && f[1] == 32 && f[2] == 56);  // the middle of the tile, 16 units a tile
}

void tour() {
	apps::Tour a, b;
	sim::FieldState s;
	const auto first = a.next(s);
	PT_CHECK(first.dz == -1 && first.dx == 0 && first.run);
	s.motion = sim::Motion::Bump;
	s.frame = 0;
	const auto turned = a.next(s);
	PT_CHECK(turned.dx != first.dx || turned.dz != first.dz);
	b.next({});
	const auto again = b.next(s);
	PT_CHECK(again.dx == turned.dx && again.dz == turned.dz);
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("play_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 3;
	const auto walk = [&]() -> std::optional<sim::FieldState> {
		auto game = apps::Game::create(*image, options);
		PT_CHECK(game.has_value());
		if (!game) {
			std::fprintf(stderr, "%s\n", game.error().message.c_str());
			return std::nullopt;
		}
		apps::Tour tour;
		for (int i = 0; i < 2000; ++i) {
			if (!(*game)->step(tour.next((*game)->state()))) {
				return std::nullopt;
			}
		}
		return (*game)->state();
	};
	const auto one = walk(), two = walk();
	PT_CHECK(one && two && *one == *two);

	options.zone = 1;  // no warp to start on, and no tile given
	PT_CHECK(!apps::Game::create(*image, options));

	const fs::Tree tree(*image);
	auto character = assets::loadCharacter(tree, nullptr, options.textures, options.model);
	PT_CHECK(character && character->frames.size() == 32);
	if (character) {
		for (const auto &frame : character->frames) {
			PT_CHECK(frame.vertices.size() == 4 && frame.indices.size() == 6 && frame.images.size() == 1);
		}
	}
	PT_CHECK(!assets::loadCharacter(tree, nullptr, 421, 421));  // a model is not a texture set
}

}  // namespace

int main() {
	frames();
	focus();
	tour();
	playersRom();
	return test::finish("play_test");
}
