// The trade demo's timeline (trade.md, The demo): its phases, sounds, cries and messages at the harness's frames, and
// its end.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "apps/menu_draw.h"
#include "apps/play.h"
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
	PT_CHECK((shown == std::vector<std::uint32_t>{68, 191, 312, 2371, 2645}) && s.message == 3);
	auto after = s;
	apps::stepTrade(after);
	PT_CHECK(after == s);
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
constexpr Compared kCompared[] = {{"t2-0254", 2, 93, 254}, {"t2-2504", 2, 93, 2504}, {"t0-2504", 0, 63, 2504}};
constexpr std::uint16_t kGiven = 387;
constexpr std::uint16_t kSpeciesNames = 412;  // the species names' message bank (text.md)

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
		PT_CHECK(s.message.has_value());
		const render::Picture box = apps::messagePicture((*lines)[s.message.value_or(0)], 0, *font, *messageArt, buffers);
		const render::Picture p = apps::tradePicture(*art, s, *given, *received, &box);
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
	PT_CHECK(sprite && apps::tradePicture(*art, crossing, *sprite, *sprite, nullptr).rgba == apps::blackScreen().rgba);
}

}  // namespace

int main() {
	timeline();
	playersRom();
	return test::finish("trade_screen_test");
}
