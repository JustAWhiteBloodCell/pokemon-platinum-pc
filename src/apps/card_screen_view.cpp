// The trainer card from the player's ROM (docs/design/trainer-card.md), for checking against the game's.
//
// usage: card_screen_view [--rom ROM] [--record GAME.bin] [--block BLOCK0.bin] [--picture OUT.ppm] [--back 1]
//                         [--colon 1] [--lower 1] [--lid N] [--frames N]
//   --record  the game's card record (tools/harness/card_picture.py RECOUT=); the card drawn, unless --block is given
//   --block   block 0 as the game holds it (BLOCKOUT=): the card built from it is drawn, and with --record compared
//             with the game's field by field; exits 1 if any differs
//   --back    the back; --colon 1 the clock's colon shown; --flip N tick N of a turn
//   --lower   the lower screen, the badge case: --lid N its lid's steps (14 open), --frames N frames since it opened
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

#include "apps/card_screen.h"
#include "formats/dex.h"
#include "formats/species.h"
#include "rom/rom.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "card_screen_view: %s\n", message.c_str());
	return 1;
}

std::vector<std::uint8_t> slurp(const std::string &path) {
	std::ifstream in(path, std::ios::binary);
	return {std::istreambuf_iterator<char>(in), {}};
}

int write(const render::Picture &drawn, const std::string &path) {
	std::ofstream out(path, std::ios::binary);
	out << "P6\n" << drawn.extent.width << " " << drawn.extent.height << "\n255\n";
	for (std::size_t k = 0; k < drawn.rgba.size(); k += 4) {
		out.write(reinterpret_cast<const char *>(&drawn.rgba[k]), 3);
	}
	return out ? 0 : fail("cannot write " + path);
}

// Prints each field that differs; returns how many do.
int compare(const sim::card::Card &ours, const sim::card::Card &game) {
	int differ = 0;
	auto field = [&](const char *name, auto a, auto b) {
		if (a != b) {
			std::printf("%s: ours %lld, the game's %lld\n", name, static_cast<long long>(a), static_cast<long long>(b));
			++differ;
		}
	};
	field("version", ours.version, game.version);
	field("region", ours.region, game.region);
	field("stars", ours.stars, game.stars);
	field("own", ours.own, game.own);
	field("live clock", ours.liveClock, game.liveClock);
	field("female", ours.female, game.female);
	field("dex", ours.dex, game.dex);
	differ += ours.name != game.name ? (std::printf("name differs\n"), 1) : 0;
	field("money", ours.money, game.money);
	field("dex count", ours.dexCount, game.dexCount);
	field("score", ours.score, game.score);
	field("id", ours.id, game.id);
	field("hours", ours.hours, game.hours);
	field("minutes", ours.minutes, game.minutes);
	field("started year", ours.started.year, game.started.year);
	field("started month", ours.started.month, game.started.month);
	field("started day", ours.started.day, game.started.day);
	field("fame year", ours.fame.year, game.fame.year);
	field("fame month", ours.fame.month, game.fame.month);
	field("fame day", ours.fame.day, game.fame.day);
	field("fame hour", ours.fameHour, game.fameHour);
	field("fame minute", ours.fameMinute, game.fameMinute);
	field("linked", ours.linked, game.linked);
	field("wins", ours.wins, game.wins);
	field("losses", ours.losses, game.losses);
	field("trades", ours.trades, game.trades);
	for (std::size_t i = 0; i < ours.badges.size(); ++i) {
		field("badge", ours.badges[i], game.badges[i]);
	}
	differ += ours.signature != game.signature ? (std::printf("signature differs\n"), 1) : 0;
	std::printf("card record: %d fields differ\n", differ);
	return differ;
}

}  // namespace

int main(int argc, char **argv) {
	std::string romPath = std::getenv("PT_ROM") != nullptr ? std::getenv("PT_ROM") : "";
	std::string picture, recordPath, blockPath;
	bool back = false, colon = false, lower = false;
	std::uint8_t flip = 0, lid = 0;
	std::uint32_t frames = 0;
	for (int i = 1; i + 1 < argc; i += 2) {
		const std::string_view arg = argv[i];
		const std::string value = argv[i + 1];
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--picture") {
			picture = value;
		} else if (arg == "--record") {
			recordPath = value;
		} else if (arg == "--block") {
			blockPath = value;
		} else if (arg == "--back") {
			back = value != "0";
		} else if (arg == "--flip") {
			flip = static_cast<std::uint8_t>(std::atoi(value.c_str()));
		} else if (arg == "--lower") {
			lower = value != "0";
		} else if (arg == "--lid") {
			lid = static_cast<std::uint8_t>(std::atoi(value.c_str()));
		} else if (arg == "--frames") {
			frames = static_cast<std::uint32_t>(std::atol(value.c_str()));
		} else if (arg == "--colon") {
			colon = value != "0";
		} else {
			return fail("unknown option " + std::string(arg));
		}
	}
	if (romPath.empty() || (recordPath.empty() && blockPath.empty())) {
		return fail("give --record or --block, and --rom or PT_ROM");
	}
	auto image = rom::Image::load(romPath);
	if (!image) {
		return fail(image.error().message);
	}
	const fs::Tree tree(*image);
	std::optional<sim::card::Card> game, ours;
	if (!recordPath.empty()) {
		const auto bytes = slurp(recordPath);
		auto read = sim::card::readRecord(bytes);
		if (!read) {
			return fail(read.error().message);
		}
		game = *read;
	}
	int status = 0;
	if (!blockPath.empty()) {
		const auto bytes = slurp(blockPath);
		auto save = formats::readBlockZero(bytes);
		auto regionalFile = tree.member("poketool/pl_pokezukan.narc", 0);
		auto regional = regionalFile ? formats::readRegionalDex(*regionalFile, formats::dex::speciesCount)
									 : std::unexpected(rom::Error{regionalFile.error().message});
		if (!save || !regional) {
			return fail((!save ? save.error() : regional.error()).message);
		}
		auto built = sim::card::build(*save, *regional);
		if (!built) {
			return fail(built.error().message);
		}
		ours = *built;
		if (game) {
			status = compare(*ours, *game) != 0 ? 1 : 0;
		}
	}
	if (picture.empty()) {
		return status;
	}
	auto art = apps::readCardArt(tree);
	if (!art) {
		return fail(art.error().message);
	}
	apps::CardScreen screen = apps::openCardScreen(ours ? *ours : *game);
	screen.back = back;
	screen.colon = colon;
	screen.flip = flip;
	screen.lid = lid;
	screen.frames = frames;
	return write(lower ? apps::badgeCasePicture(*art, screen) : apps::cardPicture(*art, screen), picture) != 0 ? 1 : status;
}
