// The title screen's top screen, or the main menu, from the player's ROM (docs/design/title-screen.md), for comparing
// with the game's.
//
// usage: pt_title [--rom ROM] --picture OUT.ppm [--frame N] [--menu CURSOR [--save NAME,HOURS,MINUTES,BADGES[,girl]]]
//                 [--notice older|damaged]
//   --rom      the player's ROM; PT_ROM by default
//   --frame    frames since the title, or the menu, appeared; 0 by default
//   --menu     the main menu with its cursor on that row; with --save, CONTINUE shows that player (capitals A-Z),
//              time and badges, else NEW GAME stands alone
//   --notice   older or damaged: what a load that does not give the newest save tells the player
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
#include <optional>
#include <vector>

#include "apps/title_screen.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_title: %s\n", message.c_str());
	return 1;
}

}  // namespace

int main(int argc, char **argv) {
	const char *env = std::getenv("PT_ROM");
	std::string romPath = env ? env : "", picture;
	std::uint32_t frame = 0;
	std::optional<std::uint8_t> menuCursor;
	std::optional<apps::ContinueInfo> save;
	formats::SaveFallback notice = formats::SaveFallback::None;
	for (int i = 1; i < argc; ++i) {
		const std::string_view arg = argv[i];
		if (i + 1 >= argc) {
			return fail("option " + std::string(arg) + " needs a value");
		}
		const std::string value = argv[++i];
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--picture") {
			picture = value;
		} else if (arg == "--notice") {
			if (value != "older" && value != "damaged") {
				return fail("--notice takes older or damaged");
			}
			notice = value == "older" ? formats::SaveFallback::Older : formats::SaveFallback::Damaged;
		} else if (arg == "--menu") {
			menuCursor = static_cast<std::uint8_t>(std::strtoul(value.c_str(), nullptr, 10));
		} else if (arg == "--save") {
			std::vector<std::string> parts;
			for (std::size_t from = 0;;) {
				const std::size_t comma = value.find(',', from);
				parts.push_back(value.substr(from, comma - from));
				if (comma == std::string::npos) {
					break;
				}
				from = comma + 1;
			}
			if (parts.size() < 4) {
				return fail("--save takes NAME,HOURS,MINUTES,BADGES[,girl]");
			}
			apps::ContinueInfo info;
			for (const char c : parts[0]) {
				if (c < 'A' || c > 'Z') {
					return fail("--save: the name takes capitals A-Z");
				}
				info.player.push_back(static_cast<std::uint16_t>(0x12B + (c - 'A')));  // text.md, Characters
			}
			info.hours = static_cast<std::uint16_t>(std::strtoul(parts[1].c_str(), nullptr, 10));
			info.minutes = static_cast<std::uint8_t>(std::strtoul(parts[2].c_str(), nullptr, 10));
			info.badges = static_cast<std::uint8_t>(std::strtoul(parts[3].c_str(), nullptr, 10));
			info.girl = parts.size() > 4 && parts[4] == "girl";
			save = info;
		} else if (arg == "--frame") {
			frame = static_cast<std::uint32_t>(std::strtoul(value.c_str(), nullptr, 10));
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
	render::Picture drawn;
	if (menuCursor || notice != formats::SaveFallback::None) {
		auto art = apps::readMainMenuArt(tree);
		if (!art) {
			return fail(art.error().message);
		}
		drawn = notice != formats::SaveFallback::None ? apps::saveNoticePicture(*art, apps::saveNoticeLines(*art, notice))
													  : apps::mainMenuPicture(*art, apps::MainMenu{save, *menuCursor, frame});
	} else {
		auto art = apps::readTitleArt(tree);
		if (!art) {
			return fail(art.error().message);
		}
		drawn = apps::titlePicture(*art, frame);
	}
	std::ofstream out(picture, std::ios::binary);
	out << "P6\n" << drawn.extent.width << " " << drawn.extent.height << "\n255\n";
	for (std::size_t k = 0; k < drawn.rgba.size(); k += 4) {
		out.write(reinterpret_cast<const char *>(&drawn.rgba[k]), 3);
	}
	return out ? 0 : fail("cannot write " + picture);
}
