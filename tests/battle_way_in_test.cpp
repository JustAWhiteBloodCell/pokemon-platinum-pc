// The ways from the field into a battle (docs/design/battle-view.md, The way in): which one, their lengths and their
// pieces where the harness's pictures have them; with a ROM, their art. With PT_WAY_IN_PICTURES, a folder with
// field.rgba (256 x 192, the field as the battle began), every second frame of each way, to compare with the game's.

#include "apps/battle_way_in.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "rom_fixture.h"

namespace pt {
namespace {

using Sheet = apps::WayInPiece::Sheet;

void which() {
	constexpr std::uint8_t kGrass = 2, kCave = 5, kWater = 7;
	PT_CHECK(apps::wayIntoBattle(kGrass, false, false) == 0 && apps::wayIntoBattle(kGrass, true, false) == 1);
	PT_CHECK(apps::wayIntoBattle(kWater, true, false) == 3 && apps::wayIntoBattle(kCave, false, false) == 4);
	PT_CHECK(apps::wayIntoBattle(kGrass, false, true) == 6 && apps::wayIntoBattle(kCave, true, true) == 11);
	// The wild and the trainer's battle of view_battle_opening.py.
	PT_CHECK(apps::wayInFrames(0) == 149 && apps::wayInFrames(6) == 163);
}

// A Plain piece's opacity as the DS's brightness, 0 to 16.
int levelOf(const apps::WayInPiece &piece) { return (piece.color[3] * 16 + 127) / 255; }

void blinks() {
	const auto level = [](std::uint8_t way, std::uint32_t frame) {
		const auto pieces = apps::wayInPieces(way, frame);
		return pieces.empty() || pieces.back().sheet != Sheet::Plain ? -1 : levelOf(pieces.back());
	};
	PT_CHECK(level(0, 16) == -1 && level(0, 17) == 5 && level(0, 21) == 16 && level(0, 30) == 6 && level(0, 31) == -1);
	PT_CHECK(level(0, 37) == 5 && level(0, 51) == -1);
	PT_CHECK(apps::wayInPieces(0, 21).back().color[0] == 0 && apps::wayInPieces(1, 21).back().color[0] == 255);
}

// How far each strip of way 0 is moved, as view_battle_opening.py's pictures of the wild battle show it.
void strips() {
	struct Seen {
		std::uint32_t frame;
		float even, odd;
	};
	constexpr std::array<Seen, 10> kSeen{{{60, 11, -10}, {62, 18, -17}, {64, 21, -20}, {66, 22, -21}, {68, 2, -2},
										  {72, -30, 31}, {74, -66, 67}, {76, -107, 108}, {78, -152, 153}, {80, -201, 202}}};
	for (const Seen &seen : kSeen) {
		const auto pieces = apps::wayInPieces(0, seen.frame);
		const bool right = pieces.size() == 39 && pieces[0].at[0][0] == seen.even && pieces[1].at[0][0] == seen.odd;
		if (!right && pieces.size() > 1) {
			std::printf("frame %u: strips at %.1f, %.1f\n", seen.frame, static_cast<double>(pieces[0].at[0][0]), static_cast<double>(pieces[1].at[0][0]));
		}
		PT_CHECK(right);
	}
}

void parting() {
	// Way 6's halves; its ball is whole and upright before they part.
	const auto pieces = apps::wayInPieces(6, 90);
	PT_CHECK(pieces.size() == 4);
	if (pieces.size() == 4) {
		PT_CHECK(pieces[0].at[0][0] == -78 && pieces[1].at[0][0] == 78);
		PT_CHECK(pieces[2].sheet == Sheet::LargeBall && pieces[2].from[2][1] == 0.5f);
	}
	// Every way shows something until it is black, and stays within its count of pieces.
	for (std::uint8_t way = 0; way < apps::kWays; ++way) {
		const std::uint32_t end = apps::wayInFrames(way);
		// A leader's, the League's and a legendary's end white.
		const bool white = way >= apps::kLeaderWay && way < apps::kGalacticWay;
		PT_CHECK(end > 63 && !apps::wayInPieces(way, 0).empty() && apps::wayInPieces(way, end - 1).size() == (white ? 1 : 0));
		for (std::uint32_t frame = 0; frame < end; ++frame) {
			PT_CHECK(apps::wayInPieces(way, frame).size() < 1000);
		}
	}
}

// The first Gym Leader's, as the harness's pictures and sprites have it: the band's jagged edge and its run, the
// leader's place, the sign's size, the brightness.
void leaders() {
	PT_CHECK(apps::ownWay(0x3E) == apps::kLeaderWay && apps::ownWay(0x4F) == apps::kLeaderWay + 7 && apps::ownWay(0x45) == apps::kChampionWay && apps::ownWay(0x49) == apps::kGalacticWay && apps::ownWay(0x56) == apps::kBossWay && !apps::ownWay(0x3F));
	const auto find = [](std::uint32_t frame, Sheet sheet) {
		std::vector<apps::WayInPiece> out;
		for (const apps::WayInPiece &piece : apps::wayInPieces(apps::kLeaderWay, frame)) {
			if (piece.sheet == sheet) {
				out.push_back(piece);
			}
		}
		return out;
	};
	PT_CHECK(find(38, Sheet::Band).empty());
	struct Edge {
		std::uint32_t frame;
		float tip, notch;  // on rows 49 and 57
	};
	constexpr std::array<Edge, 6> kEdges{{{42, 255, 239}, {44, 213, 197}, {46, 170, 154}, {48, 128, 112}, {50, 85, 69}, {52, 43, 27}}};
	for (const Edge &edge : kEdges) {
		const auto from = [&](float row) {
			float left = 256;
			for (const apps::WayInPiece &piece : find(edge.frame, Sheet::Band)) {
				left = piece.at[0][1] == row ? std::min(left, piece.at[0][0]) : left;
			}
			return left;
		};
		PT_CHECK(from(49) == edge.tip && from(57) == edge.notch);
	}
	// 30 dots every second frame: at 58 the screen's left column shows the picture's column 14.
	PT_CHECK(find(58, Sheet::Band)[0].from[0][0] == 14.0f / 256 && find(200, Sheet::Band)[0].from[0][0] == 96.0f / 256);
	const auto left = [&](std::uint32_t frame) { return find(frame, Sheet::Leader)[0].at[0][0] + 64; };
	PT_CHECK(find(110, Sheet::Leader).empty() && left(111) == 272 && left(115) == 220 && left(117) == 193 && left(119) == 191 && left(121) == 214);
	PT_CHECK(find(150, Sheet::Leader)[0].color[0] == 31 && find(151, Sheet::Leader)[0].color[0] == 255 && find(150, Sheet::Name).empty());
	const auto lines = find(91, Sheet::SignLines);
	PT_CHECK(lines.size() == 3 && find(91, Sheet::Sign).empty() && find(97, Sheet::Sign).size() == 1);
	PT_CHECK(lines[0].at[0][0] == 8 && lines[1].at[0][0] == 24 && lines[2].at[0][0] == 40);
	const auto cover = [](std::uint32_t frame) {
		const auto pieces = apps::wayInPieces(apps::kLeaderWay, frame);
		return pieces.back().sheet == Sheet::Plain ? levelOf(pieces.back()) : 0;
	};
	PT_CHECK(cover(18) == 0 && cover(19) == 5 && cover(31) == 6 && cover(33) == 0 && cover(147) == 5 && cover(151) == 16 && cover(159) == 6);
	PT_CHECK(cover(161) == 0 && cover(217) == 1 && cover(243) == 14 && cover(245) == 16);
}

// The League's halves, as the harness's sprites have them: coming in, at rest, shaking and leaving.
void league() {
	struct Seen {
		std::uint32_t frame;
		float playerX, playerY, foeX, foeY;  // the 64-dot pictures' tops and lefts
	};
	constexpr std::array<Seen, 14> kSeen{{{49, -49, 60, 208, 60}, {51, -10, 60, 169, 60}, {53, 12, 60, 147, 60}, {55, 18, 60, 141, 60},
										  {57, 8, 60, 151, 60}, {159, 8, 60, 151, 60}, {161, 8, 60, 151, 59}, {165, 7, 59, 152, 60},
										  {205, 6, 58, 153, 61}, {209, 9, 61, 150, 58}, {221, 6, 58, 153, 61}, {227, -18, 34, 177, 85}, {229, -39, 13, 198, 107},
										  {231, -60, -8, 219, 127}}};
	for (const Seen &seen : kSeen) {
		for (const apps::WayInPiece &piece : apps::wayInPieces(apps::kLeagueWay, seen.frame)) {
			const bool player = piece.sheet == Sheet::Player;
			if (!player && piece.sheet != Sheet::Leader) {
				continue;
			}
			const float x = piece.at[0][0] + 16, y = piece.at[0][1] + 32;
			const float dx = x - (player ? seen.playerX : seen.foeX), dy = y - (player ? seen.playerY : seen.foeY);
			// The way out is fitted, within a dot.
			const float most = seen.frame > 225 ? 1.0f : 0.0f;
			if (std::abs(dx) > most || std::abs(dy) > most) {
				std::printf("frame %u: %s at %.0f, %.0f\n", seen.frame, player ? "player" : "foe", static_cast<double>(x), static_cast<double>(y));
			}
			PT_CHECK(std::abs(dx) <= most && std::abs(dy) <= most);
		}
	}
}

// Team Galactic's balls and the double battles', by the harness's sprites (their centres), and the fans' reach along the
// screen's top row by its windows.
void lastWays() {
	struct Seen {
		std::uint8_t way;
		std::uint32_t frame;
		std::size_t which;
		float x, y, size;
	};
	constexpr std::array<Seen, 7> kSeen{{{27, 69, 0, 206, 36, 64 * 256.0f / 201}, {27, 75, 0, 152, 76, 64 * 256.0f / 541},
										 {27, 73, 1, -16, 160, 128}, {27, 107, 1, 28, 141, 64 * 256.0f / 157},
										 {30, 63, 0, 168, 96, 64}, {30, 65, 3, 128, 23, 64}, {29, 93, 0, 128, 96, 128 * 256.0f / 330}}};
	for (const Seen &seen : kSeen) {
		std::size_t which = 0;
		bool found = false;
		for (const apps::WayInPiece &piece : apps::wayInPieces(seen.way, seen.frame)) {
			if ((piece.sheet != Sheet::SmallBall && piece.sheet != Sheet::LargeBall) || which++ != seen.which) {
				continue;
			}
			found = true;
			const float x = (piece.at[0][0] + piece.at[2][0]) / 2, y = (piece.at[0][1] + piece.at[2][1]) / 2;
			const float size = std::hypot(piece.at[1][0] - piece.at[0][0], piece.at[1][1] - piece.at[0][1]);
			const bool right = std::abs(x - seen.x) <= 1 && std::abs(y - seen.y) <= 1 && std::abs(size - seen.size) <= 1;
			if (!right) {
				std::printf("way %u, frame %u: ball %zu at %.1f, %.1f, %.1f wide\n", unsigned{seen.way}, seen.frame, seen.which,
							static_cast<double>(x), static_cast<double>(y), static_cast<double>(size));
			}
			PT_CHECK(right);
		}
		PT_CHECK(found);
	}
	struct Fan {
		std::uint8_t way;
		std::uint32_t frame;
		float half;
	};
	constexpr std::array<Fan, 5> kFans{{{27, 130, 18}, {27, 142, 63}, {27, 146, 84}, {30, 74, 28}, {30, 80, 63}}};
	for (const Fan &fan : kFans) {
		const auto pieces = apps::wayInPieces(fan.way, fan.frame);
		PT_CHECK(pieces.size() == 5);
		const auto &up = pieces[4];  // straight up is the last of the four
		const float tangent = (up.at[3][0] - up.at[0][0]) / (up.at[0][1] - up.at[3][1]);
		PT_CHECK(std::abs(tangent * 96 - fan.half) <= 1.5f);
	}
	// The team's sign comes up in 15 steps, then goes to blocks.
	const auto sign = apps::wayInPieces(apps::kBossWay, 75)[1], blocks = apps::wayInPieces(apps::kBossWay, 143)[1];
	PT_CHECK(sign.sheet == Sheet::Sign && sign.color[3] == 255 * 8 / 15 && sign.from[0][1] == 0);
	PT_CHECK(blocks.color[3] == 255 && std::abs(blocks.from[0][1] * 15 - 8) < 0.01f);
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	auto image = path != nullptr ? rom::Image::load(path) : std::unexpected(rom::Error{"PT_ROM not set"});
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	PT_CHECK(font.has_value());
	if (!font) {
		return;
	}
	const std::array<std::uint16_t, 5> name{0x13C, 0x153, 0x145, 0x156, 0x14F};  // Roark
	const auto read = [&](std::uint8_t way) { return apps::readWayInArt(tree, way, {name, false}, *font); };
	const auto sheet = [](const apps::WayInArt &art, Sheet which) -> const formats::Image & { return art[static_cast<std::size_t>(which)]; };
	auto art = read(0);
	PT_CHECK(art.has_value());
	if (!art) {
		std::printf("%s\n", art.error().message.c_str());
		return;
	}
	PT_CHECK(sheet(*art, Sheet::SmallBall).width == 64 && sheet(*art, Sheet::LargeBall).width == 128 && sheet(*art, Sheet::Band).rgba.empty());
	// The balls fill their pictures from side to side, their corners clear, and are red above and light below.
	for (const formats::Image *ball : {&sheet(*art, Sheet::SmallBall), &sheet(*art, Sheet::LargeBall)}) {
		const std::size_t middle = (std::size_t{ball->height} / 2 * ball->width + ball->width / 2) * 4 + 3;
		PT_CHECK(ball->rgba[3] == 0 && ball->rgba[middle] == 255);
		const auto dot = [&](std::uint32_t x, std::uint32_t y) { return ball->rgba.data() + (std::size_t{y} * ball->width + x) * 4; };
		const std::uint32_t size = ball->width;
		PT_CHECK(dot(1, size / 2)[3] == 255 && dot(size - 2, size / 2)[3] == 255);
		const std::uint8_t *red = dot(size / 2, size / 6), *light = dot(size / 2, size - size / 6);
		PT_CHECK(red[0] > 150 && red[1] < 100 && light[0] > 150 && light[1] > 150);
	}
	for (std::uint8_t way = apps::kLeaderWay; way < apps::kLeagueWay; ++way) {
		auto leader = read(way);
		PT_CHECK(leader && sheet(*leader, Sheet::Band).width == 256 && sheet(*leader, Sheet::Band).height == 256);
		PT_CHECK(leader && sheet(*leader, Sheet::Leader).width == 128 && sheet(*leader, Sheet::Sign).width == 64);
	}
	for (std::uint8_t way = apps::kLeagueWay; way < apps::kLegendWay; ++way) {
		auto league = read(way);
		PT_CHECK(league && sheet(*league, Sheet::Band).height == 12 * 64 && sheet(*league, Sheet::BandRight).height == 11 * 64);
		PT_CHECK(league && sheet(*league, Sheet::Band).width == 192 && sheet(*league, Sheet::Player).width == 128);
		// The boy's cap is red where the girl's is light.
		constexpr std::size_t kCap = (std::size_t{42} * 128 + 69) * 4;
		auto girl = apps::readWayInArt(tree, way, {name, true}, *font);
		PT_CHECK(league && sheet(*league, Sheet::Player).rgba[kCap] > 150 && sheet(*league, Sheet::Player).rgba[kCap + 1] < 100);
		PT_CHECK(girl && sheet(*girl, Sheet::Player).rgba[kCap] > 150 && sheet(*girl, Sheet::Player).rgba[kCap + 1] > 150);
	}
	auto boss = read(apps::kBossWay);
	PT_CHECK(boss && sheet(*boss, Sheet::Sign).width == 128 && sheet(*boss, Sheet::Sign).height == 15 * 128);
	const char *folder = std::getenv("PT_WAY_IN_PICTURES");
	auto device = folder != nullptr ? render::Device::create({.api = render::Api::Vulkan, .software = true}) : std::unexpected(render::Error{});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate()) : std::unexpected(render::Error{});
	if (!renderer) {
		return;
	}
	std::ifstream in(std::string(folder) + "/field.rgba", std::ios::binary);
	const render::Picture field{render::kDsScreen, {std::istreambuf_iterator<char>(in), {}}};
	for (std::uint8_t way = 0; way < apps::kWays; ++way) {
		auto pictures = read(way);
		auto drawing = pictures ? apps::WayInDrawing::create(*renderer, *pictures, field) : std::unexpected(pictures.error());
		PT_CHECK(drawing.has_value());
		for (std::uint32_t frame = 40; drawing && frame < apps::wayInFrames(way); frame += 2) {
			auto drawn = renderer->render(drawing->scene(way, frame));
			PT_CHECK(drawn.has_value());
			std::ofstream out(std::string(folder) + "/" + std::to_string(way) + "-" + std::to_string(frame) + ".rgba", std::ios::binary);
			out.write(reinterpret_cast<const char *>(drawn->rgba.data()), static_cast<std::streamsize>(drawn->rgba.size()));
		}
	}
}

}  // namespace
}  // namespace pt

int main() {
	pt::which();
	pt::blinks();
	pt::strips();
	pt::parting();
	pt::leaders();
	pt::league();
	pt::lastWays();
	pt::playersRom();
	return pt::test::finish("battle_way_in_test");
}
