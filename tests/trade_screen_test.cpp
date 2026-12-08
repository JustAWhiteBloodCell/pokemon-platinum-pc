// The trade demo's timeline (trade.md, The demo): its phases, sounds, cries and messages at the harness's frames, and
// its end.
#include <cstdio>
#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "apps/menu_draw.h"
#include "apps/play.h"
#include "apps/trade_screen_ball.h"
#include "apps/trade_screen_sky.h"
#include "apps/trade_screen_drawing.h"
#include "apps/trade_screen_play.h"
#include "apps/trade_screen_view.h"
#include "formats/trade.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace {

void timeline() {
	apps::TradeScreen s;
	s.given = 387;
	s.received = 63;
	std::vector<std::pair<std::uint32_t, std::uint16_t>> sounds, cries;
	std::vector<std::pair<std::uint32_t, std::uint8_t>> phases;
	std::vector<std::uint32_t> shown;
	std::uint32_t steps = 0;
	for (; !s.done && steps < 4000; ++steps) {
		const std::uint8_t phase = s.phase;
		const auto message = s.message;
		const std::uint32_t at = s.frame;
		apps::stepTrade(s);
		for (const std::uint16_t q : s.sounds) {
			sounds.emplace_back(at, q);
		}
		for (const std::uint16_t c : s.cries) {
			cries.emplace_back(at, c);
		}
		if (s.phase != phase || at == 2) {
			phases.emplace_back(at, s.phase);
		}
		if (s.message != message) {
			shown.push_back(at);
		}
		if (at == 0) {
			PT_CHECK(s.music == apps::kTradeMusic);
		}
	}
	PT_CHECK(steps == apps::kTradeFrames + 1 && s.frame == apps::kTradeFrames);
	const std::vector<std::pair<std::uint32_t, std::uint8_t>> wantPhases{
		{2, 0}, {537, 1}, {1157, 2}, {1405, 3}, {1528, 4}, {1778, 5}, {2103, 6}};
	PT_CHECK(phases == wantPhases);
	const std::vector<std::pair<std::uint32_t, std::uint16_t>> wantCries{{187, 387}, {2281, 63}};
	PT_CHECK(cries == wantCries);
	using Heard = std::pair<std::uint32_t, std::uint16_t>;
	PT_CHECK(sounds.size() == 18 && (sounds.front() == Heard{353, 1704}) && (sounds[1] == Heard{427, 1510}));
	PT_CHECK((sounds[16] == Heard{2231, 1510}) && (sounds[17] == Heard{2369, apps::kTradeFanfare}) && s.fanfare);
	PT_CHECK((shown == std::vector<std::uint32_t>{68, 191, 312, 2371, 2645, 2766}) && !s.message);
	auto after = s;
	apps::stepTrade(after);
	PT_CHECK(after == s);
}

// trade_swap.py's log of engine A's master brightness in trade 2: (frame, level), toward black (B) or white (W) at
// each change. The level holds until the next.
struct Logged {
	std::uint32_t frame;
	char toward;
	std::uint8_t level;
};
constexpr Logged kBrightness[] = {
	{0, 'B', 16},    {10, 'B', 15},   {38, 'B', 1},    {40, 'B', 0},    {463, 'B', 1},   {467, 'B', 2},
	{469, 'B', 3},   {473, 'B', 4},   {475, 'B', 5},   {479, 'B', 6},   {481, 'B', 7},   {485, 'B', 8},
	{487, 'B', 9},   {491, 'B', 10},  {493, 'B', 11},  {497, 'B', 12},  {499, 'B', 13},  {503, 'B', 14},
	{505, 'B', 15},  {507, 'B', 16},  {545, 'B', 14},  {557, 'B', 2},   {559, 'B', 0},   {1147, 'W', 4},
	{1153, 'W', 16}, {1163, 'W', 10}, {1165, 'W', 5},  {1167, 'W', 0},  {1371, 'W', 1},  {1401, 'W', 16},
	{1414, 'W', 14}, {1428, 'W', 0},  {1494, 'W', 1},  {1524, 'W', 16}, {1534, 'W', 14}, {1548, 'W', 0},
	{1744, 'W', 1},  {1774, 'W', 16}, {1785, 'W', 14}, {1799, 'W', 0},  {2085, 'B', 2},  {2099, 'B', 16},
	{2111, 'B', 15}, {2141, 'B', 0},  {2789, 'B', 1},  {2819, 'B', 16},
};

// Each listed frame shows its level; through 40-544 every change is listed, so each frame there shows the
// level of the last listed frame at or before it.
void brightness() {
	const auto towardOf = [](char c) { return c == 'W' ? apps::TradeFade::White : apps::TradeFade::Black; };
	for (const Logged &l : kBrightness) {
		const apps::TradeBrightness b = apps::tradeBrightness(l.frame);
		PT_CHECK(b.level == l.level && (l.level == 0 || b.toward == towardOf(l.toward)));
	}
	for (std::uint32_t f = 40; f < 545; ++f) {
		const Logged *last = nullptr;
		for (const Logged &l : kBrightness) {
			last = l.frame <= f ? &l : last;
		}
		PT_CHECK(last != nullptr && apps::tradeBrightness(f).level == last->level);
	}
}

// Engine A's screen as the game's pictures show it (trade.md, The sky and the crossing): the bottom until 759, the top
// to 1157, the bottom from 1158 to 1200 (the ball still there on 1200), the top to 1707, the bottom to 1779.
void screens() {
	for (const auto &[frame, top] : {std::pair{0u, false}, {758u, false}, {759u, true}, {1157u, true}, {1158u, false},
									{1200u, false}, {1201u, true}, {1707u, true}, {1708u, false}, {1779u, false},
									{1780u, true}, {2824u, true}}) {
		PT_CHECK(apps::tradeOnTop(frame) == top);
	}
}

// Phase 3's Pokémon (trade.md, The crossing's Pokémon): off the top screen before the scroll, the sent one coming up
// from below, the received one going down, both at row 48 from the last run.
void crossing() {
	struct Tops {
		std::uint32_t frame;
		std::int64_t sent, received;
	};
	for (const Tops &t : {Tops{1405, 384, 432}, Tops{1430, 384, 432}, Tops{1434, 362, 441}, Tops{1464, 194, 505},
						  Tops{1490, 49, 48}, Tops{1491, 48, 48}, Tops{1528, 48, 48}}) {
		const apps::CrossingTops got = apps::tradeCrossingTops(t.frame);
		PT_CHECK(got.sent == t.sent && got.received == t.received);
	}
}

void write(const std::string &path, const render::Picture &p) {
	if (std::FILE *f = std::fopen(path.c_str(), "wb")) {
		std::fprintf(f, "P6 %u %u 255\n", p.extent.width, p.extent.height);
		for (std::size_t i = 0; i < p.rgba.size(); i += 4) {
			const std::uint8_t clear[3] = {255, 0, 255};
			std::fwrite(p.rgba[i + 3] == 0 ? clear : &p.rgba[i], 1, 3, f);
		}
		std::fclose(f);
	}
}

// The pictures tools/harness/trade_check.py compares with the game's: trade `trade`, Turtwig given, at `frame`.
struct Compared {
	const char *name;
	std::uint8_t trade;
	std::uint16_t received;
	std::uint32_t frame;
};
// trade_check.py's frames: the static ones, the fade, the whitening and the burst (trade.md, The glows), the sky, the
// crossing with its Pokémon, the flashes, and phase 5's map and zoom.
constexpr Compared kCompared[] = {
	{"t2-0254", 2, 93, 254},   {"t2-0360", 2, 93, 360},   {"t2-0368", 2, 93, 368},   {"t2-0372", 2, 93, 372},
	{"t2-0380", 2, 93, 380},   {"t2-0548", 2, 93, 548},   {"t2-0560", 2, 93, 560},   {"t2-0576", 2, 93, 576},
	{"t2-0590", 2, 93, 590},   {"t2-0760", 2, 93, 760},   {"t2-1180", 2, 93, 1180},  {"t2-1347", 2, 93, 1347},
	{"t2-1355", 2, 93, 1355},  {"t2-1363", 2, 93, 1363},  {"t2-1430", 2, 93, 1430},  {"t2-1436", 2, 93, 1436},
	{"t2-1460", 2, 93, 1460},  {"t2-1490", 2, 93, 1490},  {"t2-1491", 2, 93, 1491},  {"t2-1500", 2, 93, 1500},
	{"t2-1550", 2, 93, 1550},
	{"t2-1558", 2, 93, 1558},  {"t2-1566", 2, 93, 1566},  {"t2-1720", 2, 93, 1720},  {"t2-1800", 2, 93, 1800},  {"t2-2040", 2, 93, 2040},
	{"t2-2060", 2, 93, 2060},  {"t2-2064", 2, 93, 2064},  {"t2-2070", 2, 93, 2070},  {"t2-2080", 2, 93, 2080},
	{"t2-2090", 2, 93, 2090},  {"t2-2258", 2, 93, 2258},
	{"t2-2262", 2, 93, 2262},  {"t2-2266", 2, 93, 2266},  {"t2-2276", 2, 93, 2276},  {"t2-2504", 2, 93, 2504},
	{"t2-2804", 2, 93, 2804},  {"t0-2504", 0, 63, 2504}};
constexpr std::uint16_t kGiven = 387;
constexpr std::uint16_t kSpeciesNames = 412;  // the species names' message bank (text.md)

// 553's trade in play (trade.md, In play): Machop (66) for Abra (63). The demo has the screen from 30 frames after
// 553 for its 2825 frames, with its music, the fanfare and both cries on the timeline's frames, then the field again.
void inPlay(const rom::Image &image) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	sim::battle::Battler lead;
	lead.species = 66;
	lead.level = 12;
	lead.hp = lead.maxHp = 34;
	lead.moves = {2, 0, 0, 0};
	options.party = {lead};
	options.scripts.tradeDemo = script::TradeDemo{};
	auto game = apps::Game::create(image, options);
	const fs::Tree tree(image);  // outlives the play, which reads the sprites from it
	auto play = apps::TradePlay::create(tree);
	PT_CHECK(game && play);
	if (!game || !play) {
		std::printf("trade_screen_test: %s\n", (!game ? game.error() : play.error()).message.c_str());
		return;
	}
	apps::Game &g = **game;
	std::vector<std::uint32_t> shown, fanfares, cries;
	std::optional<std::uint16_t> music;
	for (std::uint32_t frame = 0; frame < script::kTradeFrames + 4; ++frame) {
		PT_CHECK(g.step({}).has_value());
		auto stepped = play->step(g);
		PT_CHECK(stepped.has_value());
		if (!stepped || !*stepped) {
			continue;
		}
		const std::uint32_t demo = play->screen()->frame - 1;
		shown.push_back(demo);
		music = play->screen()->music;
		if (std::ranges::find(play->sounds(), apps::kTradeFanfare) != play->sounds().end()) {
			fanfares.push_back(demo);
		}
		for (const std::uint16_t cry : play->cries()) {
			cries.push_back(cry);
			cries.push_back(demo);
		}
	}
	PT_CHECK(shown.size() == apps::kTradeFrames && shown.front() == 0 && shown.back() == apps::kTradeFrames - 1);
	PT_CHECK(std::ranges::adjacent_find(shown, [](auto a, auto b) { return b != a + 1; }) == shown.end());
	PT_CHECK(music == apps::kTradeMusic && fanfares == std::vector<std::uint32_t>{2369});
	PT_CHECK((cries == std::vector<std::uint32_t>{66, 187, 63, 2281}));
	PT_CHECK(!g.scripts().tradeDemo && !play->screen());
	std::printf("trade_screen_test: in play, the demo shown for %zu frames from 553's frame %u\n", shown.size(),
				apps::kTradeDemoDelay);
}

// The ball's paths (trade.md, The ball) at frames trade_ball.py logged: phase 0's throw, three bounces and roll, and
// phase 6's fade in, spin, drop and rise.
void ball() {
	using apps::tradeBall;
	const auto at = [](std::uint32_t frame) { return tradeBall(frame).value_or(apps::TradeBall{}).at; };
	const auto angles = [](std::uint32_t frame) { return tradeBall(frame).value_or(apps::TradeBall{}).angles; };
	PT_CHECK(!tradeBall(387) && tradeBall(388) && tradeBall(535) && !tradeBall(536));
	PT_CHECK((at(388) == std::array<std::int32_t, 3>{0, 0x1D760, 0x73800}) && at(389) == at(388));
	PT_CHECK(at(400)[1] == 0x25620 && at(426)[1] == -0x3580);
	PT_CHECK((at(428) == std::array<std::int32_t, 3>{0x370, -0x4000, 0x73B70}));
	PT_CHECK((angles(428) == std::array<std::uint16_t, 3>{0xB0, 0xF000, 0xFF50}));
	PT_CHECK(at(430)[1] == -0xF8C && at(442)[1] == 0x75AC && at(456)[1] == -0x4000 && at(458)[1] == -0x271F);
	PT_CHECK((at(472) == std::array<std::int32_t, 3>{0x50A0, -0x4000, 0x788A0}));
	PT_CHECK(at(474)[0] == 0x555A && at(508)[0] == 0x7BDE && at(532)[0] == 0x677A && at(534) == at(532));
	PT_CHECK(tradeBall(500)->alpha == apps::kBallOpaque);
	PT_CHECK(!tradeBall(2143) && tradeBall(2144) && tradeBall(2247) && !tradeBall(2248));
	PT_CHECK(!apps::tradeBallShown(392) && apps::tradeBallShown(393) == tradeBall(388) && !apps::tradeBallShown(2));
	PT_CHECK(tradeBall(2144)->alpha == 1 && tradeBall(2150)->alpha == 6 && tradeBall(2182)->alpha == 30 &&
			 tradeBall(2184)->alpha == apps::kBallOpaque);
	PT_CHECK(angles(2144)[1] == 0 && angles(2186)[1] == 0x5000 && angles(2188)[1] == 0x5F85 && angles(2244)[1] == 0x4EFF);
	PT_CHECK((at(2210) == std::array<std::int32_t, 3>{0, 0x13000, 0x78000}) && at(2212)[1] == 0x12880);
	// Phase 1, from trade_phase1.py's log (trade.md, The ball in phase 1; the log's frames are these + 1).
	PT_CHECK(!tradeBall(597) && tradeBall(751) && !tradeBall(752) && !tradeBall(757) && tradeBall(1155) &&
			 !tradeBall(1156));
	PT_CHECK((tradeBall(598) == apps::TradeBall{{0x3D2, -0x35EAB, 0x153F}, {0, 0x3C9A, 0}, 1, 0x1C00, 0xEBE0}));
	PT_CHECK((at(626) == std::array<std::int32_t, 3>{0xD285, -0x1FC05, -0x8842}));
	PT_CHECK(tradeBall(640)->alpha == 28 && tradeBall(644)->alpha == apps::kBallOpaque);
	PT_CHECK((tradeBall(758) == apps::TradeBall{{-0x25F9, -0x74E68, -0x5CDF}, {0xE474, 0xB522, 5}, 31, 0x2000, 0}));
	PT_CHECK((tradeBall(1144) == apps::TradeBall{{0, 0xA582D, 0}, {0xE474, 0x66A6, 0xA7ED}, 31, 0x2000, 0}));
	PT_CHECK(tradeBall(1155) == tradeBall(1144));
	PT_CHECK(at(2232)[1] == -0xBF00 && at(2234)[1] == -0x6500 && at(2242)[1] == 0x10300 && at(2244)[1] == 0x13000);
}

// The flights and the drop (trade.md, The flights) at frames trade_flight.py logged (its frames are these + 1).
void flights() {
	using apps::tradeBall;
	using Place = std::array<std::int32_t, 3>;
	const auto ball = [](std::uint32_t frame) { return tradeBall(frame).value_or(apps::TradeBall{}); };
	constexpr std::uint16_t kTilt = 0x18E3, kTurn = 0x1150, kFov = 0x7D2;
	PT_CHECK(!tradeBall(1183) && tradeBall(1184) && tradeBall(1325) && !tradeBall(1326));
	PT_CHECK((ball(1250) == apps::TradeBall{{-0x1217F, 0x1D2DD5, -0x8E7EA}, {0x8600, 0xE000, 0}, 31, 0x1000, kTilt,
											kTurn, kFov}));
	PT_CHECK(ball(1199).turn == 0 && ball(1200).turn == kTurn);
	PT_CHECK((ball(1314).at == Place{0x67CC, 0x3CCABB, -0x1B0D2E}) && ball(1314).scale == 0x904);
	PT_CHECK(!tradeBall(1570) && tradeBall(1571) && tradeBall(1720) && !tradeBall(1721));
	PT_CHECK((ball(1583).at == Place{0x8359, 0x3D27DF, -0x1B2C93}) && ball(1583).scale == 0xB50);
	PT_CHECK((ball(1639).at == Place{-0x6507, 0x2060A6, -0xB0CA7}) && ball(1639).angles[0] == 0xB400);
	PT_CHECK(ball(1706).turn == kTurn && ball(1707).turn == 0);
	PT_CHECK(!tradeBall(1779) && tradeBall(2101) && !tradeBall(2102));
	PT_CHECK((ball(1808) == apps::TradeBall{{0, 0x6FE00, 0}, {0, 0xE000, 0}, 31, 0x2000}));
	PT_CHECK(ball(1830).at[1] == 0x32000 && ball(1923).alpha == 31 && ball(1932).alpha == 0x1B && ball(2000).alpha == 0);
}

// The demo with its ball (TradeDrawing) on a software device, trade 2 at trade_check.py's BALL frames: phase 0's roll
// (454), phase 1's circling (654, 704) and its return after the swap with the streaks (804, 904, 1104), the flights
// of phases 2 (1200-1320) and 4 (1590-1715), phase 5's drop (1840, 1960) and phase 6's spin (2204). The ball's pixels
// are drawn over the 2D picture.
void drawnBall(const rom::Image &image, const char *folder) {
	const fs::Tree tree(image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(render::Error{"no device"});
	auto drawing = apps::TradeDrawing::create(tree, nullptr);
	auto art = apps::readTradeArt(tree);
	auto given = assets::pokemonSprite(tree, {kGiven, false, false, false});
	auto received = assets::pokemonSprite(tree, {93, false, false, false});
	PT_CHECK(renderer && drawing && art && given && received);
	if (!renderer || !drawing || !art || !given || !received) {
		return;
	}
	for (const std::uint32_t frame : {454u, 654u, 704u, 804u, 904u, 1104u, 1200u, 1230u, 1290u, 1320u, 1590u, 1640u,
									  1700u, 1715u, 1840u, 1960u, 2204u}) {
		apps::TradeScreen s;
		s.given = kGiven;
		s.received = 93;
		while (s.frame < frame) {
			apps::stepTrade(s);
		}
		const render::Picture flat = apps::tradePicture(*art, s, *given, *received, nullptr);
		auto texture = renderer->makeTexture(flat, {render::Filter::Nearest, true});
		auto scene = texture ? drawing->scene(*renderer, *texture, apps::tradeBallShown(frame))
							 : std::unexpected(rom::Error{texture.error().message});
		auto drawn = scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
		PT_CHECK(drawn && drawn->extent == render::kDsScreen);
		if (!drawn) {
			continue;
		}
		std::size_t ball = 0;
		for (std::size_t i = 0; i < flat.rgba.size(); i += 4) {
			ball += std::equal(&flat.rgba[i], &flat.rgba[i + 3], &drawn->rgba[i]) ? 0u : 1u;
		}
		PT_CHECK(ball > 0);  // the ball covers pixels of the picture
		std::printf("trade_screen_test: the ball at %u covers %zu px\n", frame, ball);
		if (folder != nullptr) {
			char name[32];
			std::snprintf(name, sizeof name, "/t2-%04u.ppm", frame);
			write(folder + std::string(name), *drawn);
		}
	}
	drawing->forget();
}

// The burst shows from 367 to 386 in phase 0 and 2249 to 2268 in phase 6 (trade.md, The glows): the picture changes
// as it starts and as it ends, and not on the frame after. The given Pokémon whitens before it and goes at 369; the
// received one shows from 2273, coming back from white by 2283.
// Phase 1's backdrop (trade.md, Phase 1's backdrop): the zoom from 0x480 to 1:1, the first wave's colour 0 lit on
// 550-553 and 1 from 554, no light after the swap, and the scroll from 790.
void pathView() {
	PT_CHECK(apps::tradePathView(543).zoom == 0x480);
	PT_CHECK(apps::tradePathView(545).zoom > 0x480);
	PT_CHECK(apps::tradePathView(590).zoom == 0x1000);
	const auto lit = [](std::uint32_t frame, std::size_t m) {
		const apps::TradePathView v = apps::tradePathView(frame);
		return v.lit && (*v.lit)[m];
	};
	PT_CHECK(!lit(549, 0) && lit(550, 0) && lit(553, 0) && !lit(554, 0) && lit(554, 1));
	PT_CHECK(!apps::tradePathView(758).mapY && !apps::tradePathView(759).lit);
	PT_CHECK(apps::tradePathView(789).mapY == -256 && apps::tradePathView(790).mapY == -257);
}

// Phase 5's backdrop (trade.md, Phase 5's backdrop): the map rising from row -384 to -1 at 1859 and 0 from 1860, the
// first wave's colour 15 lit on 1869-1872 and 14 from 1873, and the zoom from 1:1 at 2056 to 0x400 from 2091
// (trade_scroll.py's log).
void finaleView() {
	PT_CHECK(apps::tradeFinaleView(1819).mapY == -384 && apps::tradeFinaleView(1820).mapY == -375);
	PT_CHECK(apps::tradeFinaleView(1859).mapY == -1 && apps::tradeFinaleView(1860).mapY == 0);
	const auto lit = [](std::uint32_t frame, std::size_t m) {
		const apps::TradePathView v = apps::tradeFinaleView(frame);
		return v.lit && (*v.lit)[m];
	};
	PT_CHECK(!lit(1868, 15) && lit(1869, 15) && lit(1872, 15) && !lit(1873, 15) && lit(1873, 14) && lit(1925, 1));
	PT_CHECK(apps::tradeFinaleView(2056).zoom == 0x1000 && apps::tradeFinaleView(2057).zoom == 0xFF7);
	PT_CHECK(apps::tradeFinaleView(2090).zoom == 0x40D && apps::tradeFinaleView(2091).zoom == 0x400);
}

void glows(const apps::TradeArt &art, const assets::PokemonSprite &sprite) {
	const auto at = [&](std::uint32_t frame) {
		apps::TradeScreen s;
		while (s.frame < frame) {
			apps::stepTrade(s);
		}
		return apps::tradePicture(art, s, sprite, sprite, nullptr).rgba;
	};
	for (const std::uint32_t first : {367u, 2249u}) {
		PT_CHECK(at(first) != at(first - 1));
		const std::uint32_t after = first + 20;
		PT_CHECK(at(after) != at(after - 1) && at(after) == at(after + 1));
	}
	PT_CHECK(at(360) != at(355) && at(368) != at(369) && at(370) == at(369));
	PT_CHECK(at(2273) != at(2272) && at(2282) != at(2283) && at(2283) == at(2300));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("trade_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto art = apps::readTradeArt(tree);
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	const auto bank = [&](std::uint16_t n) -> rom::Result<std::vector<formats::Message>> {
		auto file = tree.member("msgdata/pl_msg.narc", n);
		return file && font ? formats::readBank(*file, font->glyphs.size()) : std::unexpected(rom::Error{"bank"});
	};
	auto lines = bank(apps::kTradeBank);
	auto species = bank(kSpeciesNames);
	auto traders = bank(formats::trade::kNameBank);
	auto messageArt = apps::readMessageArt(tree);
	PT_CHECK(art && lines && species && traders && messageArt);
	if (!art || !lines || !species || !traders || !messageArt) {
		return;
	}
	const char *folder = std::getenv("PT_TRADE_PICTURES");
	for (const Compared &c : kCompared) {
		auto given = assets::pokemonSprite(tree, {kGiven, false, false, false});
		auto received = assets::pokemonSprite(tree, {c.received, false, false, false});
		PT_CHECK(given && received);
		if (!given || !received) {
			return;
		}
		apps::TradeScreen s;
		s.given = kGiven;
		s.received = c.received;
		while (s.frame < c.frame) {
			apps::stepTrade(s);
		}
		apps::MessageBuffers buffers;
		buffers[0] = apps::characters((*species)[kGiven]);
		buffers[1] = apps::characters((*traders)[c.trade]);
		buffers[2] = apps::characters((*traders)[c.trade + formats::trade::kTrainerNameOffset]);
		const render::Picture box = apps::messagePicture((*lines)[s.message.value_or(0)], 0, *font, *messageArt, buffers);
		const render::Picture p = apps::tradePicture(*art, s, *given, *received, s.message ? &box : nullptr);
		PT_CHECK(p.rgba != apps::blackScreen().rgba);
		if (folder != nullptr) {
			write(folder + std::string("/") + c.name + ".ppm", p);
		}
	}
	apps::TradeScreen crossing;
	while (crossing.phase != 3) {
		apps::stepTrade(crossing);
	}
	auto sprite = assets::pokemonSprite(tree, {kGiven, false, false, false});
	PT_CHECK(sprite.has_value());
	if (sprite) {
		const render::Picture white = apps::tradePicture(*art, crossing, *sprite, *sprite, nullptr);
		PT_CHECK(white.rgba[0] == 0xFF && white.rgba[1] == 0xFF);  // phase 3 starts in white (trade.md, The demo)
	}
	if (sprite) {
		glows(*art, *sprite);
	}
	inPlay(*image);
	drawnBall(*image, folder);
}

}  // namespace

int main() {
	timeline();
	brightness();
	screens();
	crossing();
	flights();
	ball();
	pathView();
	finaleView();
	playersRom();
	return test::finish("trade_screen_test");
}
