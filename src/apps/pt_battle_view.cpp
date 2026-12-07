// A battle's picture from the player's ROM (docs/design/battle-view.md), for comparing with the game's:
// tools/harness/view_battle_picture.py.
//
// usage: pt_battle_view [--rom ROM] --picture OUT.ppm --player SPECIES --enemy SPECIES [--background N] [--time N]
//                       [--female-player] [--female-enemy] [--shiny-player] [--shiny-enemy] [--sprites-only]
//                       [--message N] [--box SIDE,LEVEL,HP,MAXHP[,EXP,TONEXT]]... [--genderless-player] [--genderless-enemy]
//   --rom         the player's ROM; PT_ROM by default
//   --picture     writes the DS's main screen as a PPM picture
//   --player      the player's Pokémon, drawn from behind; --enemy the other side's, from the front
//   --background  the battle background, 0 by default; --time its time of day, 0-2; --kind the platforms', 0-23
//   --sprites-only  the sprites alone, magenta where they are clear
//   --message     the message box shows message N of the battle's bank, its first page, buffer 0 the player's species'
//                 name
//   --box         draws SIDE's HP box (0 the player's, 1 the other side's): its species' name, gender (male unless
//                 --female-* or --genderless-*), level, HP and, on the player's, the EXP within the level
//   --platform SIDE   instead, the platform of SIDE (0 the player's, 1 the other side's) alone, its cell's origin at
//                     (128, 128) of a 256 x 256 picture, magenta where it is clear; --kind the platform kind, 0-23

#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <vector>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "apps/battle_view.h"
#include "apps/play.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "rom/rom.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_battle_view: %s\n", message.c_str());
	return 1;
}

// Species `species`'s name, its character codes (bank 412).
rom::Result<std::vector<std::uint16_t>> speciesName(const fs::Tree &tree, const formats::Font &font, std::uint16_t species) {
	auto banks = tree.archive("msgdata/pl_msg.narc");
	auto file = banks ? banks->member(apps::kSpeciesNames) : std::unexpected(banks.error());
	auto names = file ? formats::readBank(*file, font.glyphs.size()) : std::unexpected(file.error());
	if (!names) {
		return std::unexpected(names.error());
	}
	if (species >= names->size()) {
		return std::unexpected(rom::Error{"no name for species " + std::to_string(species)});
	}
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : (*names)[species].tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.push_back(t.code);
		}
	}
	return out;
}

rom::Result<formats::Font> mainFont(const fs::Tree &tree) {
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto file = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	return file ? formats::readFont(*file) : std::unexpected(file.error());
}

// Message `entry` of the battle's bank as the battle's box shows it, and the colour its frame is filled with.
rom::Result<std::pair<render::Picture, std::uint16_t>> messageBox(const fs::Tree &tree, unsigned long entry, std::uint16_t species) {
	auto font = mainFont(tree);
	auto banks = font ? tree.archive("msgdata/pl_msg.narc") : std::unexpected(font.error());
	auto file = banks ? banks->member(apps::kBattleMessages) : std::unexpected(banks.error());
	auto battle = file ? formats::readBank(*file, font->glyphs.size()) : std::unexpected(file.error());
	auto name = battle ? speciesName(tree, *font, species) : std::unexpected(battle.error());
	auto art = apps::readMessageArt(tree);
	if (!name || !art) {
		return std::unexpected(!name ? name.error() : art.error());
	}
	if (entry >= battle->size()) {
		return std::unexpected(rom::Error{"no message " + std::to_string(entry) + " in the battle's bank"});
	}
	apps::MessageBuffers buffers;
	buffers[0] = std::move(*name);
	return std::pair{apps::messagePicture((*battle)[entry], 0, *font, *art, buffers), art->frameColors[apps::kMessageFrameFill]};
}

}  // namespace

int main(int argc, char **argv) {
	std::string romPath = std::getenv("PT_ROM") != nullptr ? std::getenv("PT_ROM") : "";
	std::string picture;
	assets::SpriteChoice player{.back = true}, enemy{};
	unsigned long background = 0, time = 0;
	bool spritesOnly = false;
	std::optional<unsigned long> platformSide;
	unsigned long kind = 0;
	std::optional<unsigned long> message;
	std::array<std::optional<apps::HpBoxShown>, 2> boxes;
	std::array<bool, 2> genderless{};
	for (int i = 1; i < argc; ++i) {
		const std::string_view arg = argv[i];
		if (arg == "--sprites-only") {
			spritesOnly = true;
			continue;
		}
		if (arg == "--genderless-player" || arg == "--genderless-enemy") {
			genderless[arg.ends_with("player") ? 0 : 1] = true;
			continue;
		}
		if (arg == "--female-player" || arg == "--female-enemy" || arg == "--shiny-player" || arg == "--shiny-enemy") {
			assets::SpriteChoice &c = arg.ends_with("player") ? player : enemy;
			(arg.starts_with("--female") ? c.female : c.shiny) = true;
			continue;
		}
		if (i + 1 >= argc) {
			return fail(std::string(arg) + " needs a value; see the usage at the top of pt_battle_view.cpp");
		}
		const std::string value = argv[++i];
		const unsigned long number = std::strtoul(value.c_str(), nullptr, 10);
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--picture") {
			picture = value;
		} else if (arg == "--player") {
			player.species = static_cast<std::uint16_t>(number);
		} else if (arg == "--enemy") {
			enemy.species = static_cast<std::uint16_t>(number);
		} else if (arg == "--background") {
			background = number;
		} else if (arg == "--platform") {
			platformSide = number;
		} else if (arg == "--kind") {
			kind = number;
		} else if (arg == "--box") {
			std::vector<unsigned long> parts;
			for (std::size_t at = 0; at <= value.size();) {
				const std::size_t comma = std::min(value.find(',', at), value.size());
				parts.push_back(std::strtoul(value.substr(at, comma - at).c_str(), nullptr, 10));
				at = comma + 1;
			}
			if ((parts.size() != 4 && parts.size() != 6) || parts[0] > 1) {
				return fail("--box takes SIDE,LEVEL,HP,MAXHP[,EXP,TONEXT] with SIDE 0 or 1");
			}
			apps::HpBoxShown shown;
			shown.level = static_cast<std::uint8_t>(parts[1]);
			shown.hp = static_cast<std::uint16_t>(parts[2]);
			shown.maxHp = static_cast<std::uint16_t>(parts[3]);
			if (parts.size() == 6) {
				shown.exp = static_cast<std::uint32_t>(parts[4]);
				shown.expToNext = static_cast<std::uint32_t>(parts[5]);
			}
			boxes[parts[0]] = shown;
		} else if (arg == "--message") {
			message = number;
		} else if (arg == "--time") {
			time = number;
		} else {
			return fail("unknown option " + std::string(arg));
		}
	}
	if (romPath.empty() || picture.empty()) {
		return fail("give --rom ROM (or PT_ROM) and --picture OUT.ppm");
	}
	auto image = rom::Image::load(romPath);
	if (!image) {
		return fail(image.error().message);
	}
	const fs::Tree tree(*image);
	const auto write = [&](std::uint32_t width, std::uint32_t height, const std::vector<std::uint8_t> &rgba, bool clearMagenta) {
		std::ofstream out(picture, std::ios::binary);
		out << "P6\n" << width << " " << height << "\n255\n";
		for (std::size_t k = 0; k < rgba.size(); k += 4) {
			const char magenta[3] = {'\xff', 0, '\xff'};
			out.write(clearMagenta && rgba[k + 3] == 0 ? magenta : reinterpret_cast<const char *>(&rgba[k]), 3);
		}
		return static_cast<bool>(out);
	};
	if (platformSide) {
		auto tables = assets::readPlatformTables(*image);
		auto platform = tables ? assets::battlePlatform(tree, *tables, static_cast<std::uint8_t>(kind),
														 static_cast<std::uint8_t>(*platformSide), static_cast<std::uint8_t>(time))
							   : std::unexpected(tables.error());
		if (!platform) {
			return fail(platform.error().message);
		}
		return write(platform->width, platform->height, platform->rgba, true) ? 0 : fail("cannot write " + picture);
	}
	auto ground = assets::battleBackground(tree, static_cast<std::uint16_t>(background), static_cast<std::uint8_t>(time));
	auto tables = assets::readPlatformTables(*image);
	std::array<formats::Image, 2> platforms;
	for (std::uint8_t side = 0; side < 2 && tables; ++side) {
		auto p = assets::battlePlatform(tree, *tables, static_cast<std::uint8_t>(kind), side, static_cast<std::uint8_t>(time));
		if (!p) {
			return fail(p.error().message);
		}
		platforms[side] = std::move(*p);
	}
	if (!tables) {
		return fail(tables.error().message);
	}
	auto back = assets::pokemonSprite(tree, player);
	auto front = assets::pokemonSprite(tree, enemy);
	if (!ground || !back || !front) {
		return fail(!ground ? ground.error().message : !back ? back.error().message : front.error().message);
	}
	if (spritesOnly) {
		// Magenta: no 15-bit colour of the game is shown as exactly this.
		for (std::size_t k = 0; k < ground->rgba.size(); k += 4) {
			ground->rgba[k] = ground->rgba[k + 2] = 255;
			ground->rgba[k + 1] = 0;
		}
	}
	if (spritesOnly) {
		platforms = {};
	}
	apps::BattleArt art{std::move(*ground), std::move(platforms), {std::move(*back), std::move(*front)}, {}, 0, {}};
	if (message) {
		auto box = messageBox(tree, *message, player.species);
		if (!box) {
			return fail(box.error().message);
		}
		std::tie(art.message, art.messageFill) = std::move(*box);
	}
	if (boxes[0] || boxes[1]) {
		auto boxArt = assets::readHpBoxArt(*image, tree);
		auto font = mainFont(tree);
		if (!boxArt || !font) {
			return fail(!boxArt ? boxArt.error().message : font.error().message);
		}
		for (std::size_t side = 0; side < 2; ++side) {
			if (!boxes[side]) {
				continue;
			}
			const assets::SpriteChoice &choice = side == 0 ? player : enemy;
			auto name = speciesName(tree, *font, choice.species);
			if (!name) {
				return fail(name.error().message);
			}
			boxes[side]->name = std::move(*name);
			boxes[side]->female = genderless[side] ? std::nullopt : std::optional<bool>(choice.female);
			art.hpBoxes[side] = apps::hpBoxPicture(*boxArt, *font, side, *boxes[side]);
		}
	}
	const render::Picture drawn = apps::battlePicture(art);
	return write(drawn.extent.width, drawn.extent.height, drawn.rgba, false) ? 0 : fail("cannot write " + picture);
}
