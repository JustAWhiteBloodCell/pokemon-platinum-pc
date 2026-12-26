// Where a battery save puts the player (docs/design/map-blocks.md, In a save): on the upper floors of the Canalave Gym,
// on a bridge, and after a save without the zone's map block or with values that do not fit.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "apps/play.h"
#include "play.h"
#include "rom_fixture.h"
#include "script/map_block_bytes.h"
#include "sim/map_block.h"

namespace pt::play_test {
namespace {

using script::MapBlockKind;
constexpr std::int32_t kTile = sim::FieldWorld::kTileUnits;
constexpr std::uint16_t kGym = 35, kCity = 33, kRoute210 = 363;
constexpr std::int32_t kUpstairs = 20 * kTile;
constexpr std::array<std::int32_t, 2> kInTheMarsh{69, 107};  // below the south stop of the tram

std::unique_ptr<apps::Game> started(const rom::Image &image, const apps::PlayOptions &base, const formats::Save &save) {
	apps::PlayOptions options = base;
	PT_CHECK(apps::startFromSave(save, options).has_value());
	options.saveFile = blankChip();
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		std::printf("play_test: a save's place: %s\n", game.error().message.c_str());
		return nullptr;
	}
	return std::move(*game);
}

formats::Save saveAt(std::uint16_t zone, std::uint16_t x, std::uint16_t z, std::int32_t height) {
	auto save = formats::readSave(blankChip());
	PT_CHECK(save.has_value());
	formats::Save s = save ? *save : formats::Save{};
	s.zone = zone;
	s.x = x;
	s.y = z;
	s.height = height;
	s.name.fill(0xFFFF);
	return s;
}

// The gym's block with slider 14 at (22, 12) and the others as 371 sets them.
void giveGym(formats::Save &s, std::uint32_t bits) {
	s.specialSlot[0] = static_cast<std::uint8_t>(MapBlockKind::Canalave);
	for (std::size_t i = 0; i < 4; ++i) {
		s.specialSlot[4 + i] = static_cast<std::uint8_t>(bits >> (8 * i));
	}
}

bool stands(const apps::Game &g, std::int32_t x, std::int32_t z, std::int32_t y) {
	return g.state().x == x && g.state().z == z && g.state().y == y;
}

void hold(apps::Game &g, sim::FieldInput pad, int frames) {
	for (int k = 0; k < frames; ++k) {
		PT_CHECK(g.step(pad).has_value());
	}
}

// One step along x: the pad is held past the turn until the walk begins, then the step or the ride it starts ends.
void stepAlong(apps::Game &g, std::int8_t dx, int frames) {
	constexpr int kMostHeld = 40;
	int k = 0;
	for (; k < kMostHeld && g.state().motion != sim::Motion::Walk; ++k) {
		hold(g, {dx, 0, false, false}, 1);
	}
	PT_CHECK(k < kMostHeld);
	hold(g, {}, frames);
}

// Off the slider and on again: it rides from (22, 12) to (7, 12).
bool rides(apps::Game &g) {
	stepAlong(g, 1, 30);
	const bool off = stands(g, 23, 12, kUpstairs);
	stepAlong(g, -1, 110);
	return off && stands(g, 7, 12, kUpstairs);
}

// Written to PT_PLACE_SAVES/name.sav, where that folder is given, for tools/harness/map_block_save.py.
void keepFile(const char *name, const std::vector<std::uint8_t> &file) {
	if (const char *folder = std::getenv("PT_PLACE_SAVES")) {
		std::ofstream(std::format("{}/{}.sav", folder, name), std::ios::binary)
			.write(reinterpret_cast<const char *>(file.data()), static_cast<std::streamsize>(file.size()));
	}
}

void gym(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint32_t kBits = 0xAD0DC0 | 1u << 14;
	formats::Save up = saveAt(kGym, 22, 12, kUpstairs);
	giveGym(up, kBits);
	const auto game = started(image, base, up);
	if (!game) {
		return;
	}
	PT_CHECK(stands(*game, 22, 12, kUpstairs) && game->scripts().mapBlockBits == kBits);
	// Out to a file and back in.
	const auto file = game->saveBytes();
	const auto read = file ? formats::readSave(*file) : std::unexpected(rom::Error{"no save"});
	PT_CHECK(read && read->height == kUpstairs && read->specialSlot == up.specialSlot);
	if (file) {
		keepFile("gym", *file);
	}
	if (const auto again = read ? started(image, base, *read) : nullptr) {
		PT_CHECK(stands(*again, 22, 12, kUpstairs) && rides(*again));
	}
	// No block, as play once wrote it; bits past the lifts; heights off the floors and inside a wall: at the door, (16,
	// 27), with the lifts as on the way in.
	formats::Save none = saveAt(kGym, 22, 12, 0), wide = up, between = up, far = up, walled = up;
	giveGym(wide, 0xFFFFFFFF);
	between.height = kUpstairs + 1;
	far.height = std::numeric_limits<std::int32_t>::min();
	walled.y = 13;
	for (const formats::Save &s : {none, wide, between, far, walled}) {
		if (const auto at = started(image, base, s)) {
			PT_CHECK(stands(*at, 16, 27, 0) && at->scripts().mapBlockBits == 0xAD0DC0u);
		}
	}
	// The block of another zone is not taken.
	formats::Save away = saveAt(kCity, 0, 0, 0);
	giveGym(away, kBits);
	script::ScriptState scripts;
	PT_CHECK(!script::takeMapBlock(scripts, kCity, away.specialSlot) && !scripts.mapBlockBits);
}

// The first tile of Route 210 with ground at two heights: the saved height tells the deck from the way under it.
void bridge(const rom::Image &image, const apps::PlayOptions &base) {
	auto source = sim::romFieldSource(image);
	PT_CHECK(source.has_value());
	if (!source) {
		return;
	}
	sim::FieldWorld world(std::move(*source));
	constexpr std::int32_t kHigh = 100 * kTile;
	for (std::int32_t z = 480; z < 640; ++z) {
		for (std::int32_t x = 480; x < 576; ++x) {
			const auto permission = world.permission(kRoute210, x, z);
			const auto low = world.height(kRoute210, x, z, 0), high = world.height(kRoute210, x, z, kHigh);
			if (!permission || *permission == sim::FieldWorld::none || (*permission & 0x8000) != 0 || !low || !high ||
				*low == sim::FieldWorld::noHeight || *high - *low < 2 * kTile) {
				continue;
			}
			std::printf("play_test: a save's place: zone 363 (%d, %d), heights %lld and %lld\n", x, z,
						static_cast<long long>(*low), static_cast<long long>(*high));
			for (const std::int64_t y : {*low, *high}) {
				const auto at = started(image, base, saveAt(kRoute210, static_cast<std::uint16_t>(x),
															static_cast<std::uint16_t>(z), static_cast<std::int32_t>(y)));
				const auto file = at ? at->saveBytes() : std::unexpected(rom::Error{"no game"});
				const auto read = file ? formats::readSave(*file) : std::unexpected(rom::Error{"no save"});
				if (file) {
					keepFile("bridge", *file);
				}
				PT_CHECK(at && at->state().y == y && read && read->height == y);
			}
			return;
		}
	}
	PT_CHECK(false);  // no such tile
}

// Every zone whose entry sets a block: entered, the state holds the zone's kind, and its bytes come back the same.
void kinds(const rom::Image &image, const apps::PlayOptions &base) {
	for (std::uint16_t zone = 0; zone < 600; ++zone) {
		const MapBlockKind kind = script::mapBlockKindOf(zone);
		if (kind == MapBlockKind::None || kind == MapBlockKind::Distortion) {
			continue;
		}
		apps::PlayOptions options = base;
		options.zone = zone;
		options.at.reset();
		if (kind == MapBlockKind::Tram) {
			options.at = kInTheMarsh;  // its zones have no warp
		}
		auto game = apps::Game::create(image, options);
		const auto held = game ? script::mapBlockHeld((*game)->scripts(), zone) : MapBlockKind::None;
		const auto bytes = game ? script::mapBlockBytes((*game)->scripts(), zone) : std::nullopt;
		script::ScriptState back;
		const bool taken = bytes && script::takeMapBlock(back, zone, *bytes);
		if (held != kind || !taken || script::mapBlockBytes(back, zone) != bytes) {
			std::printf("play_test: zone %u: kind %d, not %d%s\n", zone, static_cast<int>(held), static_cast<int>(kind),
						game ? "" : (", " + game.error().message).c_str());
			PT_CHECK(false);
		}
	}
}

}  // namespace

void savedPlaces(const rom::Image &image, const apps::PlayOptions &base) {
	gym(image, base);
	bridge(image, base);
	kinds(image, base);
}

}  // namespace pt::play_test
