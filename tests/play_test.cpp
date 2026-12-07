// The first playable build's own parts: which character frame shows a state, the player's place, and the fixed tour.
// With PT_ROM: the game starts in a zone of the player's ROM, the tour walks the same way twice, and the player's
// character has its 32 frames, each one textured quad.
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "apps/play.h"
#include "assets/zone_people.h"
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
	// A walk of 16 frames stands for 7, then a foot forward for 8: from an odd tile (x + z) the group's fourth frame,
	// from an even one its second; it stands again on the last frame.
	PT_CHECK(apps::characterFrame(at(Facing::Down, Motion::Walk, 3, 16)) == 4);
	PT_CHECK(apps::characterFrame(at(Facing::Down, Motion::Walk, 6, 16, 1)) == 4);
	PT_CHECK(apps::characterFrame(at(Facing::Down, Motion::Walk, 7, 16, 1)) == 7);
	PT_CHECK(apps::characterFrame(at(Facing::Down, Motion::Walk, 14, 16)) == 5);
	PT_CHECK(apps::characterFrame(at(Facing::Down, Motion::Walk, 15, 16)) == 4);
	PT_CHECK(apps::characterFrame(at(Facing::Left, Motion::Turn, 1, 6)) == 9);
	PT_CHECK(apps::characterFrame(at(Facing::Left, Motion::Turn, 3, 6)) == 8);
	// Running has its own frames, 16 on.
	PT_CHECK(apps::characterFrame(at(Facing::Right, Motion::Run, 4, 8)) == 29);
	PT_CHECK(apps::characterFrame(at(Facing::Right, Motion::Run, 0, 8)) == 28);
	PT_CHECK(apps::characterFrame(at(Facing::Up, Motion::Turn, 0, 8)) == 0);
}

void smallSets() {
	using sim::Facing;
	using sim::Motion;
	PT_CHECK(apps::characterFrame(at(Facing::Left, Motion::Walk, 0, 16), 1) == 0);  // one frame: always it
	PT_CHECK(apps::characterFrame(at(Facing::Left, Motion::Walk, 0, 16), 4) == 2);  // one a facing
	PT_CHECK(apps::characterFrame(at(Facing::Right, Motion::Run, 4, 8), 16) == 13);  // no running frames: walking ones
}

// The look table, as overlay bytes made here: pairs {look, member}, ending with look 0xFFFF.
void looks() {
	constexpr std::uint32_t base = assets::kLookTableAddress - 8;  // the table starts 8 bytes into the bytes
	const auto table = [](std::vector<std::uint32_t> words) {
		std::vector<std::uint8_t> bytes(8, 0);
		for (const std::uint32_t w : words) {
			for (int i = 0; i < 4; ++i) {
				bytes.push_back(static_cast<std::uint8_t>(w >> (8 * i)));
			}
		}
		return bytes;
	};
	const auto good = table({0, 90, 1, 0, 263, 91, 0xFFFF, 0});
	auto read = assets::readLooks(good, base, 100);
	PT_CHECK(read && read->size() == 3 && read->at(0) == 90 && read->at(263) == 91);
	PT_CHECK(!assets::readLooks(table({0, 90, 1, 0}), base, 100));          // does not end
	PT_CHECK(!assets::readLooks(table({0, 90, 0xFFFF}), base, 100));        // cut off inside the end pair
	PT_CHECK(!assets::readLooks(table({0, 100, 0xFFFF, 0}), base, 100));    // a member past the archive
	PT_CHECK(!assets::readLooks(table({0x10000, 1, 0xFFFF, 0}), base, 100));  // a look past 16 bits
	PT_CHECK(!assets::readLooks(table({0xFFFF, 0}), base, 100));            // empty
	PT_CHECK(!assets::readLooks(good, assets::kLookTableAddress + 4, 100));  // the table before the bytes
	PT_CHECK(!assets::readLooks({}, base, 100));
}

// Synthetic overlay bytes from kBoardOffsetAddress: the offsets there, the board pairs at kBoardTableAddress.
std::vector<std::uint8_t> boardBytes(const std::vector<std::uint32_t> &pairs, const std::vector<std::uint32_t> &offsets) {
	std::vector<std::uint8_t> bytes(assets::kBoardTableAddress - assets::kBoardOffsetAddress + 8 * pairs.size() / 2, 0);
	const auto put = [&](std::size_t at, const std::vector<std::uint32_t> &words) {
		for (const std::uint32_t w : words) {
			for (int i = 0; i < 4; ++i) {
				bytes.at(at++) = static_cast<std::uint8_t>(w >> (8 * i));
			}
		}
	};
	put(0, offsets);
	put(assets::kBoardTableAddress - assets::kBoardOffsetAddress, pairs);
	return bytes;
}

void boards() {
	constexpr std::uint32_t base = assets::kBoardOffsetAddress;
	std::vector<std::uint32_t> pairs;
	for (std::uint32_t i = 0; i < assets::kBoardCount; ++i) {
		pairs.insert(pairs.end(), {91 + i, 69 + i});
	}
	const std::vector<std::uint32_t> offsets{91, 0, 0, 0xFFFFE000, 92, 0x10000, 0x800, 0, 0xFFFF};
	auto read = assets::readBoards(boardBytes(pairs, offsets), base, 100);
	PT_CHECK(read && read->size() == assets::kBoardCount);
	if (read) {
		PT_CHECK((read->at(91) == assets::Board{69, {0, 0, -2}}));
		PT_CHECK((read->at(92) == assets::Board{70, {16, 0.5f, 0}}));
		PT_CHECK((read->at(93) == assets::Board{71, {0, 0, 0}}));
	}
	PT_CHECK(!assets::readBoards(boardBytes(pairs, offsets), base, 75));  // a member past the archive
	auto twice = pairs;
	twice[2] = 91;
	PT_CHECK(!assets::readBoards(boardBytes(twice, offsets), base, 100));  // a look twice
	PT_CHECK(!assets::readBoards(boardBytes(pairs, {90, 0, 0, 0, 0xFFFF}), base, 100));  // an offset for no board
	PT_CHECK(!assets::readBoards(boardBytes(pairs, {91, 0, 0, 0}), base, 100));  // offsets that do not end
	auto cut = boardBytes(pairs, offsets);
	cut.resize(cut.size() - 1);
	PT_CHECK(!assets::readBoards(cut, base, 100));  // the pairs cut off
	PT_CHECK(!assets::readBoards(boardBytes(pairs, offsets), base + 4, 100));  // the offsets before the bytes
	PT_CHECK(!assets::readBoards({}, base, 100));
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

// Zone 3 toured and drawn on a software device, loading ahead: the scenes swap in, a picture every 10 steps, and textures
// are let go only after the device is waited for (PlayDrawing::waited).
void drawnTour(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options) {
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	PT_CHECK(device.has_value());
	if (!device) {
		return;
	}
	auto renderer = render::Renderer::create(**device, render::Settings::accurate());
	PT_CHECK(renderer.has_value());
	options.zone = 3;
	auto game = apps::Game::create(image, options);
	auto drawing = renderer ? apps::PlayDrawing::create(*renderer, image, tree, nullptr, options)
							: std::unexpected(rom::Error{"no renderer"});
	PT_CHECK(game && drawing);
	if (!game || !drawing) {
		return;
	}
	apps::Tour tour;
	bool ok = true;
	for (int step = 0; step < 5000 && ok; ++step) {
		ok = (*game)->step(tour.next((*game)->state())).has_value();
		auto scene = (*drawing)->at((*game)->state(), 4.0f / 3);
		ok = ok && scene.has_value();
		if (step % 10 == 9) {  // a picture every 10 steps, as at 10x
			ok = ok && renderer->draw(*scene).has_value() && renderer->endPicture().has_value();
			(*drawing)->pictureEnded();
		}
	}
	PT_CHECK(ok);
	PT_CHECK((*drawing)->loads() > 1 && (*drawing)->triangles() > 0);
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
	const fs::Tree tree(*image);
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

	auto character = assets::loadCharacter(tree, nullptr, 90, assets::kBillboardModel);
	PT_CHECK(character && character->frames.size() == 32);
	if (character) {
		for (const auto &frame : character->frames) {
			PT_CHECK(frame.vertices.size() == 4 && frame.indices.size() == 6 && frame.images.size() == 1);
		}
	}
	PT_CHECK(!assets::loadCharacter(tree, nullptr, 445, 421));  // a frame table is not a texture set
	// The game's board tables (docs/re/looks.md): 91-96 are members 69-74 of fldeff.narc, 2 units north of the tile.
	auto boards = assets::readBoards(*image, tree);
	PT_CHECK(boards && boards->size() == assets::kBoardCount);
	if (boards) {
		for (const auto &[look, board] : *boards) {
			auto model = assets::loadCharacter(tree, nullptr, assets::kBoardArchive, board.member, board.member);
			PT_CHECK(model && model->frames.size() == 1 && model->frames[0].vertices.size() >= 4);
		}
		for (std::uint16_t look = 91; look <= 96; ++look) {
			PT_CHECK((boards->contains(look) && boards->at(look) == assets::Board{look - 22u, {0, 0, -2}}));
		}
		PT_CHECK(boards->contains(183) && boards->contains(209) && boards->contains(262) && !boards->contains(97));
	}

	auto table = assets::readLooks(*image, tree);
	PT_CHECK(table && table->size() == 440 && table->at(0) == 90 && table->at(263) == 91);
	options.zone = 3;
	auto game = apps::Game::create(*image, options);
	PT_CHECK(game && !(*game)->state().people.empty());
	if (game && table) {
		// Every look of zone 3's people is in the table or a board; variables' looks are resolved when placed.
		for (const sim::Person &person : (*game)->state().people) {
			PT_CHECK(table->contains(person.look) || (boards && boards->contains(person.look)));
		}
	}
	auto models = assets::characterModels(tree);
	PT_CHECK(models && models->contains("billboad") && models->at("billboad") == assets::kBillboardModel);
	drawnTour(*image, tree, options);
}

}  // namespace

int main() {
	frames();
	smallSets();
	looks();
	boards();
	focus();
	tour();
	playersRom();
	return test::finish("play_test");
}
