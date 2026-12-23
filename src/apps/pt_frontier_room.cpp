// A Battle Frontier scene's room from the player's ROM (frontier-scripts.md, The pictures), for comparing with the
// game's (tools/harness/frontier_scene_rooms.py).
//
// usage: pt_frontier_room [--rom ROM] --scene K [--camera X,Y] [--back-y Y] [--tint P] --picture OUT.ppm
//   --rom      the player's ROM; PT_ROM by default
//   --scene    the scene table's row K (0-16)
//   --camera   the camera's point (frontier::State::cameraX, cameraY); 0,0 by default
//   --back-y   103 31's y of the second layer (frontier::State::backY); 0 by default
//   --tint     103 30's palette (frontier::State::tint); none by default
//   --picture  the room, 256 x 192, as a PPM

#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

#include "apps/play_frontier.h"
#include "apps/play_frontier_view.h"

namespace {

using namespace pt;

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_frontier_room: %s\n", message.c_str());
	return 1;
}

template <typename T>
bool parseNumbers(std::string_view text, std::span<T> out) {
	for (std::size_t n = 0; n < out.size(); ++n) {
		const std::size_t comma = n + 1 < out.size() ? text.find(',') : text.size();
		if (comma == std::string_view::npos) {
			return false;
		}
		const std::string_view part = text.substr(0, comma);
		const auto [end, error] = std::from_chars(part.data(), part.data() + part.size(), out[n]);
		if (error != std::errc{} || end != part.data() + part.size()) {
			return false;
		}
		text.remove_prefix(std::min(text.size(), comma + 1));
	}
	return true;
}

}  // namespace

int main(int argc, char **argv) {
	std::string romPath = std::getenv("PT_ROM") != nullptr ? std::getenv("PT_ROM") : "";
	std::string picture;
	std::optional<std::uint8_t> scene;
	apps::RoomView view;
	for (int i = 1; i + 1 < argc; i += 2) {
		const std::string arg = argv[i], value = argv[i + 1];
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--picture") {
			picture = value;
		} else if (arg == "--scene") {
			std::array<unsigned, 1> k{};
			if (!parseNumbers<unsigned>(value, k) || k[0] >= formats::frontier::kSceneCount) {
				return fail("--scene takes a row 0-16");
			}
			scene = static_cast<std::uint8_t>(k[0]);
		} else if (arg == "--camera") {
			std::array<int, 2> p{};
			if (!parseNumbers<int>(value, p)) {
				return fail("--camera takes X,Y");
			}
			view.cameraX = p[0];
			view.cameraY = p[1];
		} else if (arg == "--back-y" || arg == "--tint") {
			std::array<unsigned, 1> v{};
			if (!parseNumbers<unsigned>(value, v) || v[0] > 0xFF) {
				return fail(arg + " takes 0-255");
			}
			if (arg == "--tint") {
				view.tint = static_cast<std::uint8_t>(v[0]);
			} else {
				view.backY = static_cast<std::uint8_t>(v[0]);
			}
		} else {
			return fail("unknown option " + arg);
		}
	}
	if (romPath.empty() || picture.empty() || !scene) {
		return fail("give --rom ROM (or PT_ROM), --scene K and --picture OUT.ppm");
	}
	auto image = rom::Image::load(romPath);
	if (!image) {
		return fail(image.error().message);
	}
	const fs::Tree tree(*image);
	auto data = apps::readFrontierData(*image, tree);
	if (!data) {
		return fail(data.error().message);
	}
	const formats::frontier::Scene &row = data->scenes.at(*scene);
	auto art = apps::readSceneRoom(tree, row);
	if (!art) {
		return fail(art.error().message);
	}
	const render::Picture drawn = apps::scenePicture(*art, row, *scene, view);
	std::ofstream out(picture, std::ios::binary);
	out << "P6\n" << drawn.extent.width << " " << drawn.extent.height << "\n255\n";
	for (std::size_t k = 0; k < drawn.rgba.size(); k += render::kRgbaBytes) {
		out.write(reinterpret_cast<const char *>(&drawn.rgba[k]), render::kColorChannels);
	}
	return out ? 0 : fail("cannot write " + picture);
}
