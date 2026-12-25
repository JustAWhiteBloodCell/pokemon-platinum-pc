// The message box and talking in play, Sweet Scent, the Great Marsh's battles and an egg's hatch.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <numbers>
#include <optional>
#include <sstream>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "apps/field_menu.h"
#include "apps/play.h"
#include "apps/play_drawing.h"
#include "apps/pocket_screen_menu.h"
#include "apps/swirl_screen.h"
#include "assets/zone_people.h"
#include "fs/tree.h"
#include "render/renderer.h"
#include "rom_fixture.h"
#include "sim/eggs.h"

using namespace pt;
#include "play.h"

using namespace pt;

namespace pt::play_test {

// The box's pages end at waits that have text after them; a page shows its two lines in the font, and only its own.
void messageBox() {
	using formats::Token;
	formats::Font font;
	for (std::uint8_t g = 0; g < 3; ++g) {
		std::array<std::uint8_t, formats::Font::cell * formats::Font::cell> glyph{};
		glyph.fill(0);
		glyph[g] = 1;  // glyph g: one letter pixel in its first row, at column g
		font.glyphs.push_back(glyph);
		font.widths.push_back(10);
	}
	const Token letter1{Token::Kind::Character, 1, {}}, letter2{Token::Kind::Character, 2, {}},
		letter3{Token::Kind::Character, 3, {}}, line{Token::Kind::Layout, formats::text::newline, {}},
		page{Token::Kind::Layout, formats::text::pageWait, {}}, scroll{Token::Kind::Layout, formats::text::scrollWait, {}};
	const formats::Message two{{letter1, line, letter2, page, letter3}, false};
	PT_CHECK(apps::pagesOf(two) == 2);
	PT_CHECK(apps::pagesOf(formats::Message{{letter1, page}, false}) == 1);  // a wait with nothing after
	PT_CHECK(apps::pagesOf(formats::Message{{letter1, scroll, letter2, page, letter3}, false}) == 3);
	PT_CHECK(apps::pagesOf(formats::Message{}) == 1);
	const auto pixel = [](const render::Picture &p, std::uint32_t x, std::uint32_t y) {
		const std::size_t at = (std::size_t{y} * p.extent.width + x) * 4;
		return std::array<std::uint8_t, 3>{p.rgba[at], p.rgba[at + 1], p.rgba[at + 2]};
	};
	// A frame whose tile k is all colour k % 15 + 1; window colours 15 paper, 1 letters, 2 shadow.
	apps::MessageArt art;
	art.frame.bits = 4;
	for (std::uint8_t k = 0; k < 18; ++k) {
		const auto v = static_cast<std::uint8_t>(k % 15 + 1);
		art.frame.data.insert(art.frame.data.end(), 32, static_cast<std::uint8_t>(v | v << 4));
	}
	for (std::uint16_t i = 0; i < 16; ++i) {
		art.frameColors[i] = static_cast<std::uint16_t>(i);  // red i
		art.windowColors[i] = static_cast<std::uint16_t>(i << 5);  // green i
	}
	art.frameColors[0] = 0;
	const auto green = [](std::uint8_t i) {
		const auto g = static_cast<std::uint8_t>(i << 3 | i >> 2);
		return std::array<std::uint8_t, 3>{0, g, 0};
	};
	const auto red = [](std::uint8_t i) {
		const auto r = static_cast<std::uint8_t>(i << 3 | i >> 2);
		return std::array<std::uint8_t, 3>{r, 0, 0};
	};
	const std::array<std::uint8_t, 3> paper = green(15), ink = green(1);
	const render::Picture first = apps::messagePicture(two, 0, font, art), second = apps::messagePicture(two, 1, font, art);
	PT_CHECK(first.extent == apps::kMessageBox && first.rgba.size() == std::size_t{first.extent.width} * first.extent.height * 4);
	// The window from (16, 8): letter 1, then 2 a line below; page 2 letter 3 alone.
	PT_CHECK(pixel(first, 16, 8) == ink && pixel(first, 17, 24) == ink && pixel(first, 17, 8) == paper);
	PT_CHECK(pixel(second, 18, 8) == ink && pixel(second, 16, 8) == paper && pixel(second, 17, 24) == paper);
	// The frame: tile 0 at the top left, 2 across the top, 5 at the top right, 7 and 9 beside the window, 14 below it.
	PT_CHECK(pixel(first, 0, 0) == red(1) && pixel(first, 100, 4) == red(3) && pixel(first, 255, 0) == red(6));
	PT_CHECK(pixel(first, 12, 20) == red(8) && pixel(first, 234, 20) == red(10) && pixel(first, 100, 44) == red(15));
	PT_CHECK(pixel(first, 16, 39) == paper && pixel(first, 231, 39) == paper);

	// Tall letters: rows 0 and 1 once, each other one twice; back to one line's height after.
	const auto size = [](std::uint16_t percent) {
		return formats::Token{formats::Token::Kind::Command, formats::text::letterSize, {percent}};
	};
	formats::Font column = font;
	column.glyphs[0].fill(0);
	for (std::size_t row : {1u, 2u, 15u}) {
		column.glyphs[0][row * formats::Font::cell] = 1;
	}
	const render::Picture tall = apps::messagePicture({{size(200), letter1, size(100), letter1}, false}, 0, column, art);
	const std::uint32_t after = 16u + column.widths[0];
	PT_CHECK(pixel(tall, 16, 9) == ink && pixel(tall, 16, 10) == ink && pixel(tall, 16, 11) == ink && pixel(tall, 16, 12) == paper);
	PT_CHECK(pixel(tall, 16, 36) == ink && pixel(tall, 16, 37) == ink && pixel(tall, 16, 38) == paper);
	PT_CHECK(pixel(tall, after, 10) == ink && pixel(tall, after, 11) == paper && pixel(tall, after, 23) == ink);

	// The arrow over the frame's right side, by a page that ends at a wait; its picture k is all colour k + 1.
	art.arrows.bits = 4;
	for (std::uint8_t k = 0; k < apps::kArrowPictures; ++k) {
		constexpr std::size_t kPictureBytes = 4 * 32;
		art.arrows.data.insert(art.arrows.data.end(), kPictureBytes, static_cast<std::uint8_t>((k + 1) * 0x11));
	}
	constexpr std::size_t kAll = 99;
	const render::Picture waits = apps::messagePicture(two, 0, font, art, {}, {}, kAll, 0, std::uint8_t{2});
	PT_CHECK(pixel(waits, 237, 24) == red(3) && pixel(waits, 252, 39) == red(3));
	PT_CHECK(pixel(waits, 236, 24) == pixel(first, 236, 24) && pixel(waits, 240, 23) == pixel(first, 240, 23));
	PT_CHECK(pixel(waits, 253, 24) == pixel(first, 253, 24));
	PT_CHECK(apps::messagePicture(two, 1, font, art, {}, {}, kAll, 0, std::uint8_t{2}).rgba == second.rgba);
	std::vector<int> round;
	for (std::uint8_t k = 1; k <= apps::kArrowRound; k = static_cast<std::uint8_t>(k + apps::kArrowFrames)) {
		round.push_back(apps::arrowPicture(k));
	}
	PT_CHECK((round == std::vector<int>{0, 1, 2, 1}));
	apps::MessageBox waiting;
	waiting.shown = script::Message{};
	waiting.wait = 2;
	std::vector<int> arrows;
	for (int k = 0; k < 2 + 2 * apps::kArrowRound; ++k) {
		apps::stepArrow(waiting, true);
		arrows.push_back(waiting.arrow);
	}
	PT_CHECK(arrows[1] == 0 && arrows[2] == 1 && arrows[1 + apps::kArrowRound] == apps::kArrowRound && arrows[2 + apps::kArrowRound] == 1);
	apps::stepArrow(waiting, false);
	PT_CHECK(waiting.arrow == 0 && !apps::arrowOf(waiting));

	// A page after a wait to scroll stands under the line before it, which moves up to the window's top line.
	const formats::Message moving{{letter1, line, letter2, scroll, letter3, letter3}, false};
	PT_CHECK(apps::scrollsIn(moving, 1) && !apps::scrollsIn(moving, 0) && !apps::scrollsIn(two, 1));
	const render::Picture under = apps::messagePicture(moving, 1, font, art, {}, {}, 1);
	PT_CHECK(pixel(under, 17, 8) == ink && pixel(under, 18, 24) == ink && pixel(under, 28, 24) == paper);
	const render::Picture still = apps::messagePicture(moving, 1, font, art, {}, {}, 0, apps::kScrollFrames);
	PT_CHECK(still.rgba == apps::messagePicture(moving, 0, font, art).rgba);
	const render::Picture half = apps::messagePicture(moving, 1, font, art, {}, {}, 0, apps::kScrollFrames / 2);
	PT_CHECK(pixel(half, 17, 16) == ink && pixel(half, 16, 8) == paper && pixel(half, 17, 24) == paper);
	apps::MessageBox box;
	box.breaks = {false, false};
	box.scroll = apps::kScrollFrames;
	int frames = 0;
	while (box.letters == 0 && frames < 100) {
		apps::printFrame(box, 4, false);
		++frames;
	}
	PT_CHECK(frames == 9);
	// A message that ends at a wait is out only once its last press is over; the arrow is beside it until the press.
	PT_CHECK(apps::endsWaiting({{letter1, scroll}, false}) && !apps::endsWaiting({{letter1, scroll, letter2}, false}));
	apps::MessageBox read;
	read.shown = script::Message{};
	read.wait = 0;
	PT_CHECK(read.out());
	read.waits = true;
	apps::stepArrow(read, true);
	PT_CHECK(!read.out() && read.arrow == 1);
	read.last = 1;
	apps::stepArrow(read, true);
	PT_CHECK(!read.out() && read.arrow == 0);
	read.last = 0;
	PT_CHECK(read.out());

	// A buffer command (group 0x01) draws buffer n, its first parameter, where it stands, up to a 0xFFFF; a buffer
	// past the box's, or another group's command, draws nothing.
	apps::MessageBuffers buffers;
	buffers[1] = {3, 3, 0xFFFF, 1};
	const Token name{Token::Kind::Command, 0x0103, {1, 0}}, far{Token::Kind::Command, 0x0103, {99, 0}},
		layout{Token::Kind::Command, 0x0203, {40}};
	const render::Picture named = apps::messagePicture(formats::Message{{letter1, name, far, layout, letter2}, false}, 0, font, art, buffers);
	PT_CHECK(pixel(named, 16, 8) == ink && pixel(named, 28, 8) == ink && pixel(named, 38, 8) == ink);
	PT_CHECK(pixel(named, 47, 8) == ink && pixel(named, 46, 8) == paper && pixel(named, 56, 8) == paper);
	const render::Picture unnamed = apps::messagePicture(formats::Message{{letter1, name, letter2}, false}, 0, font, art);
	PT_CHECK(pixel(unnamed, 27, 8) == ink && pixel(unnamed, 28, 8) == paper);

	// The colour command: colour 1 draws in the window's colours 3 and 4, 255 in 1 and 2 again.
	const Token red1{Token::Kind::Command, 0xFF00, {1}}, plain{Token::Kind::Command, 0xFF00, {255}};
	const render::Picture coloured =
		apps::messagePicture(formats::Message{{letter1, red1, letter1, plain, letter1}, false}, 0, font, art);
	PT_CHECK(pixel(coloured, 16, 8) == ink && pixel(coloured, 26, 8) == green(3) && pixel(coloured, 36, 8) == ink);

	// Another window: 23 tiles from column 4, its frame two tiles to the left and three to the right, clear outside.
	const render::Picture narrow = apps::messagePicture(two, 0, font, art, {}, {4, 23});
	const auto alpha = [&](std::uint32_t x, std::uint32_t y) { return narrow.rgba[(std::size_t{y} * narrow.extent.width + x) * 4 + 3]; };
	PT_CHECK(alpha(15, 20) == 0 && pixel(narrow, 16, 20) == red(7) && pixel(narrow, 32, 8) == ink);
	PT_CHECK(pixel(narrow, 215, 20) == paper && pixel(narrow, 239, 20) == red(12) && alpha(240, 20) == 0);
}

// Talking, as play.md (Talking) orders a frame. To the person at (5, 5) of zone 417, from below: the box shows their
// message and holds the player, presses turn its pages, and the talk ends with the player walking again. To the
// rival's mother (zone 412, (4, 6)) in a new game's state: her first message, with the rival's name in buffer 1
// (command 206), its pages, and the end of her script.
void talking(const rom::Image &image, apps::PlayOptions options) {
	const auto placed = [&](std::uint16_t zone, std::int32_t x, std::int32_t z) {
		options.zone = zone;
		options.at = std::array<std::int32_t, 2>{x, z};
		options.facing = sim::Facing::Up;
		options.scripts = {};
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		return game;
	};
	const auto begin = [&](std::uint16_t zone, std::int32_t x, std::int32_t z) {
		auto game = placed(zone, x, z);
		if (game) {
			PT_CHECK((*game)->step({}, true).has_value() && (*game)->state().talking.has_value());
		}
		return game;
	};
	const auto walksAgain = [](apps::Game &g) {
		const std::int32_t z = g.state().z;
		for (int k = 0; k < 40; ++k) {
			PT_CHECK(g.step({.dz = 1}).has_value());
		}
		return g.state().z > z;
	};
	// Twinleaf Town's first script with a message that ends at a wait: it stands until A or B, through a save too.
	bool stood = false;
	for (std::uint16_t script = 1; script <= 30 && !stood; ++script) {
		auto game = placed(411, 105, 877);
		if (!game || !(*game)->startScript(script)) {
			continue;
		}
		apps::Game &g = **game;
		const auto idle = [&g](int frames) {
			bool stepped = true;
			for (int k = 0; k < frames && stepped; ++k) {
				stepped = g.step({}).has_value();
			}
			return stepped && g.scriptError().empty();
		};
		if (!idle(900) || !g.box().shown || !g.box().waits || g.box().page + 1 < g.box().pages) {
			continue;
		}
		stood = true;
		const std::uint32_t position = g.scripts().contexts.back().position;
		PT_CHECK(g.box().printed() && !g.box().out() && g.box().arrow > 0);
		const std::vector<std::uint8_t> before = g.save();
		PT_CHECK(g.step({}, false, true).has_value() && !g.box().last && !g.box().out());  // held on from before: nothing
		for (const bool withB : {false, true}) {
			PT_CHECK(g.load(before).has_value() && g.save() == before);
			PT_CHECK(g.step({.run = withB}, !withB).has_value());
			PT_CHECK(g.box().arrow == 0 && !g.box().out());
			PT_CHECK(idle(apps::kLastPressUnsped - 1) && g.scripts().contexts.back().position == position);
			const std::vector<std::uint8_t> pressed = g.save();
			PT_CHECK(g.load(pressed).has_value() && g.save() == pressed);
			PT_CHECK(idle(1));
			PT_CHECK(g.scripts().contexts.empty() || g.scripts().contexts.back().position != position);
		}
		std::printf("play_test: Twinleaf Town's script %u stands at its message's last wait\n", unsigned{script});
	}
	PT_CHECK(stood);
	if (auto game = begin(417, 5, 6)) {
		apps::Game &g = **game;
		bool held = true;
		for (int k = 0; k < 60 && !g.box().shown; ++k) {
			PT_CHECK(g.step({.dz = 1}).has_value());
			held = held && g.state().z == 6;
		}
		PT_CHECK(g.box().shown && held && g.box().page == 0 && g.box().shown == g.scripts().message);
		const std::vector<std::uint8_t> mid = g.save();
		// Mid-print, sped by a press: a loaded state prints on as the saved one did.
		PT_CHECK(g.step({}, true, true).has_value() && g.step({}, false, true).has_value());
		const std::vector<std::uint8_t> printing = g.save();
		const auto ahead = [&g] {
			for (int k = 0; k < 6; ++k) {
				PT_CHECK(g.step({}, false, k < 2).has_value());
			}
			return std::pair{g.box().letters, g.save()};
		};
		const auto once = ahead();
		PT_CHECK(g.load(printing).has_value() && g.save() == printing && ahead() == once);
		PT_CHECK(once.first > 0 && !g.box().printed() && g.load(mid).has_value());
		// With A's presses, or with B's, which turn the pages and end the talk the same (talking.md, The message's keys).
		const auto talkedOut = [&g](bool withB) {
			int pages = 1;
			bool sounded = true;  // the page sound on each turn, and only then
			for (int k = 0; k < 3000 && !g.scripts().contexts.empty(); ++k) {
				const std::uint16_t page = g.box().page;
				const bool down = k % 8 == 0;
				PT_CHECK(g.step({.run = withB && down}, !withB && down).has_value());
				const bool turned = g.box().page > page;
				pages += turned ? 1 : 0;
				sounded = sounded && (turned || g.box().last == (g.box().sped ? apps::kLastPressFrames : apps::kLastPressUnsped)) == (g.heard().sounds == std::vector<std::uint16_t>{apps::kPageSound});
			}
			PT_CHECK(sounded);
			PT_CHECK(g.scripts().contexts.empty() && !g.state().talking && !g.scripts().held && g.scriptError().empty());
			return pages;
		};
		const int pages = talkedOut(false);
		std::printf("play_test: zone 417's talk: %d page(s), then the end\n", pages);
		PT_CHECK(pages > 1 && g.load(mid).has_value() && talkedOut(true) == pages);
		PT_CHECK(walksAgain(g));
		PT_CHECK(g.load(mid).has_value() && g.save() == mid && g.box().shown);  // mid-talk, the box with it
		std::vector<std::uint8_t> wrong = mid;
		// The phrase after the goods held, then 299's signature's mark and bytes, the egg steps, section 12's three
		// lists, the garden's records and unread bits, the Poffin case, and the clock (running, two readings, the day
		// count, the frames), 304's word and the Day Care (two slots, a mark, a battler and the experience gained each,
		// then the egg) and the twister (its words and place).
		constexpr std::size_t kDayCareBytes = 2 * (1 + sim::battle::kBattlerBytes + 4) + 4 + 4 * 624 + 4;
		constexpr std::size_t kGardenBytes =
				formats::berries::kPatchRecordBytes + formats::berries::kPatches / 8 + formats::kPoffinCaseBytes;
		constexpr std::size_t kClockBytes = 1 + 7 + 4 + 7 + 8 + 3;
		constexpr std::size_t kPhraseBytes =
				16 + 1 + formats::signatureBytes + 1 + 3 * formats::kStoreListBytes + kGardenBytes + kClockBytes +
				kDayCareBytes;
		wrong[wrong.size() - kPhraseBytes - 2] = 0xFF;  // the Battle Points held past 9999
		wrong[wrong.size() - kPhraseBytes - 1] = 0xFF;
		PT_CHECK(!g.load(wrong) && g.save() == mid);
	}
	{
		// A buffer that holds the player's name (command 205's mark) gives the box the name's codes when the message
		// is shown, and again when a state with it shown is loaded.
		apps::PlayOptions named = options;
		named.zone = 417;
		named.at = std::array<std::int32_t, 2>{5, 6};
		named.facing = sim::Facing::Up;
		named.scripts = {};
		named.scripts.buffers[2] = script::Text::PlayerName;
		// 209's and 828's marks: item 17's name from bank 392, and with its article from bank 393, letters only.
		named.scripts.buffers[3] = script::Text::ItemName;
		named.scripts.bufferValues[3] = 17;
		named.scripts.buffers[4] = script::Text::ItemWithArticle;
		named.scripts.bufferValues[4] = 17;
		named.scripts.buffers[5] = script::Text::PocketName;
		named.scripts.bufferValues[5] = 3;
		// 211's: TM01's move, 264 (script-commands/200-299.md, Command 211), from bank 647.
		named.scripts.buffers[6] = script::Text::MachineMove;
		named.scripts.bufferValues[6] = 328;
		// 207's, 220's and 213's: entry 1 of bank 553, species 387's name from bank 412, and 1024 in digits.
		named.scripts.buffers[0] = script::Text::OtherName;
		named.scripts.bufferValues[0] = 1;
		named.scripts.buffers[1] = script::Text::SpeciesName;
		named.scripts.bufferValues[1] = 387;
		named.scripts.buffers[7] = script::Text::Number;
		named.scripts.bufferValues[7] = 1024;
		const fs::Tree tree(image);
		auto banks = tree.archive("msgdata/pl_msg.narc");
		auto fonts = tree.archive("graphic/pl_font.narc");
		auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
		auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
		const auto letters = [&](std::uint16_t number, std::size_t entry = 17) {
			std::vector<std::uint16_t> out;
			auto file = banks ? banks->member(number) : std::unexpected(banks.error());
			auto bank = font && file ? formats::readBank(*file, font->glyphs.size()) : std::unexpected(rom::Error{"no bank"});
			PT_CHECK(bank && bank->size() > entry);
			for (const formats::Token &tk : bank && bank->size() > entry ? (*bank)[entry].tokens : std::vector<formats::Token>{}) {
				if (tk.kind == formats::Token::Kind::Character) {
					out.push_back(tk.code);
				}
			}
			return out;
		};
		const auto name = letters(392), withArticle = letters(393), pocket = letters(396, 3), move = letters(647, 264);
		const auto other = letters(553, 1), species = letters(412, 387);
		PT_CHECK(!other.empty() && species == (std::vector<std::uint16_t>{0x13E, 0x13F, 0x13C, 0x13E, 0x141, 0x133, 0x131}));
		PT_CHECK(!move.empty() && !pocket.empty() && !name.empty() && withArticle.size() > name.size() &&
				 std::equal(name.rbegin(), name.rend(), withArticle.rbegin()));
		named.playerName = apps::PlayOptions::filledName();
		named.playerName[0] = 0x12C;
		named.playerName[1] = 0x12D;
		auto game = apps::Game::create(image, named);
		PT_CHECK(game && (*game)->step({}, true).has_value());
		for (int k = 0; game && k < 60 && !(*game)->box().shown; ++k) {
			PT_CHECK((*game)->step({}).has_value());
		}
		const auto has = [&](const apps::Game &g) {
			apps::MessageBuffers expected;
			expected[2] = {0x12C, 0x12D};
			expected[3] = name;
			expected[4] = withArticle;
			expected[5] = pocket;
			expected[6] = move;
			expected[0] = other;
			expected[1] = species;
			expected[7] = {0x122, 0x121, 0x123, 0x125};
			return g.box().shown && g.box().buffers == expected;
		};
		PT_CHECK(game && has(**game));
		if (game) {
			const std::vector<std::uint8_t> bytes = (*game)->save();
			PT_CHECK((*game)->load(bytes).has_value() && has(**game));
		}
		// 214's mark: party member 0's nickname, up to its 0xFFFF.
		sim::battle::Battler member{};
		member.species = 387;
		member.nickname.fill(0xFFFF);
		member.nickname[0] = 0x12E;
		member.nickname[1] = 0x12F;
		named.party = {member};
		named.scripts.buffers[5] = script::Text::MemberName;
		named.scripts.bufferValues[5] = 0;
		auto withMember = apps::Game::create(image, named);
		PT_CHECK(withMember && (*withMember)->step({}, true).has_value());
		for (int k = 0; withMember && k < 60 && !(*withMember)->box().shown; ++k) {
			PT_CHECK((*withMember)->step({}).has_value());
		}
		PT_CHECK(withMember && (*withMember)->box().shown &&
				 (*withMember)->box().buffers[5] == (std::vector<std::uint16_t>{0x12E, 0x12F}));
		// 226's, 562's and 581's marks: zone 423's place (2) from bank 433, ribbon 24's name from bank 535 (the ribbon
		// table's + 8 holds 24), phrase word 500 from bank 648's entry 4, and no word.
		named.scripts.buffers[3] = script::Text::PlaceName;
		named.scripts.bufferValues[3] = 423;
		named.scripts.buffers[4] = script::Text::RibbonName;
		named.scripts.bufferValues[4] = 24;
		named.scripts.buffers[6] = script::Text::PhraseWord;
		named.scripts.bufferValues[6] = 500;
		named.scripts.buffers[7] = script::Text::PhraseWord;
		named.scripts.bufferValues[7] = script::kNoPhraseWord;
		auto worded = apps::Game::create(image, named);
		PT_CHECK(worded && (*worded)->step({}, true).has_value());
		for (int k = 0; worded && k < 60 && !(*worded)->box().shown; ++k) {
			PT_CHECK((*worded)->step({}).has_value());
		}
		const auto place = letters(433, 2), ribbon = letters(535, 24), word = letters(648, 4);
		PT_CHECK(!place.empty() && !ribbon.empty() && !word.empty());
		PT_CHECK(worded && (*worded)->box().shown && (*worded)->box().buffers[3] == place &&
				 (*worded)->box().buffers[4] == ribbon && (*worded)->box().buffers[6] == word &&
				 (*worded)->box().buffers[7].empty());
	}
	options.rivalName = apps::PlayOptions::filledName();
	options.rivalName[0] = 0x131;
	options.rivalName[1] = 0x132;
	if (auto game = begin(412, 4, 7)) {
		apps::Game &g = **game;
		// Her first message, bank 555's message 0, has the game's 4 pages (tools/harness/message_pages.py).
		const fs::Tree tree(image);
		auto banks = tree.archive("msgdata/pl_msg.narc");
		auto fonts = tree.archive("graphic/pl_font.narc");
		auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
		auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
		auto bankFile = banks ? banks->member(555) : std::unexpected(banks.error());
		auto bank = font && bankFile ? formats::readBank(*bankFile, font->glyphs.size()) : std::unexpected(rom::Error{"no bank"});
		PT_CHECK(g.scripts().contexts.size() == 1 && g.scripts().contexts[0].messages == 555);
		PT_CHECK(bank && !bank->empty() && apps::pagesOf((*bank)[0]) == 4);
		for (int k = 0; k < 60 && !g.box().shown; ++k) {
			PT_CHECK(g.step({}).has_value());
		}
		apps::MessageBuffers rival;
		rival[1] = {0x131, 0x132};
		PT_CHECK(g.box().shown && g.box().shown->bank == 555 && g.box().shown->index == 0 && g.box().buffers == rival);
		int pages = 1;
		for (int k = 0; k < 3000 && !g.scripts().contexts.empty(); ++k) {
			const std::uint16_t page = g.box().page;
			PT_CHECK(g.step({}, k % 8 == 0).has_value());
			pages += g.box().page > page ? 1 : 0;
		}
		PT_CHECK(pages == 4 && g.scripts().contexts.empty() && !g.state().talking && g.scriptError().empty());
		PT_CHECK(walksAgain(g));
	}
	// A sign (look 91 at (176, 744) of zone 3; its script shows the board, then waits at 59 for a key): A, B or a
	// direction lets the player go, and a direction also walks away.
	const auto sign = [&](sim::FieldInput leave, bool confirm) {
		auto game = begin(3, 176, 745);
		if (!game) {
			return false;
		}
		apps::Game &g = **game;
		for (int k = 0, after = 0; k < 600 && after < 30; ++k) {
			PT_CHECK(g.step({}).has_value());
			after += g.box().shown && g.box().printed() ? 1 : 0;
		}
		const bool waiting = !g.scripts().contexts.empty() && g.box().shown && g.scriptError().empty();
		PT_CHECK(waiting);
		constexpr std::uint16_t kOwnPicture = 8;  // the sign's, from its event
		PT_CHECK(g.scripts().board && g.scripts().board->up && g.scripts().board->picture == kOwnPicture);
		for (int k = 0; k < 30 && !g.scripts().contexts.empty(); ++k) {
			PT_CHECK(g.step(k == 0 ? leave : sim::FieldInput{}, k == 0 && confirm).has_value());
		}
		PT_CHECK(g.scripts().contexts.empty() && g.scriptError().empty());
		return waiting && walksAgain(g);
	};
	PT_CHECK(sign({.dz = 1}, false) && sign({}, true) && sign({.run = true}, false));
	std::printf("play_test: zone 3's sign: let go by a direction, A and B\n");
	// A board read without A (zone 33's at (35, 722), as tools/harness/field_boards.py): a step or a turn that ends
	// facing up at it, not one that ends facing right; again while up is held after A closed it, not with nothing held.
	const auto starts = [&](apps::Game &g, sim::FieldInput pad, int held, int frames) {
		int started = 0;
		for (int k = 0; k < frames; ++k) {
			const bool idle = g.scripts().contexts.empty();
			PT_CHECK(g.step(k < held ? pad : sim::FieldInput{}).has_value());
			started += idle && !g.scripts().contexts.empty();
		}
		return started;
	};
	const auto standing = [&](std::int32_t x, std::int32_t z) {
		options.zone = 33;
		options.at = std::array<std::int32_t, 2>{x, z};
		options.facing = sim::Facing::Up;
		return apps::Game::create(image, options);
	};
	constexpr sim::FieldInput upward{.dz = -1}, rightward{.dx = 1};
	constexpr int kTap = 4, kWatched = 100;
	if (auto game = standing(34, 723)) {
		PT_CHECK(starts(**game, rightward, 2 * kTap, kWatched) == 0 && (*game)->state().x == 35);
		PT_CHECK(starts(**game, upward, kTap, kWatched) == 1 && (*game)->box().shown);
	}
	if (auto game = standing(35, 724)) {
		apps::Game &g = **game;
		PT_CHECK(starts(g, upward, kTap, kWatched) == 1 && g.state().z == 723 && g.box().shown);
		PT_CHECK(g.step({}, true).has_value());
		PT_CHECK(starts(g, {}, 0, kWatched) == 0 && !g.box().shown && g.scripts().contexts.empty());
		PT_CHECK(starts(g, upward, kWatched, kWatched) == 1 && g.box().shown);
		// Closed by A with up held: its script starts again on the fifth step after the press, the game's
		// seventh frame after the key goes down, which it reads two frames late.
		int after = 0;
		PT_CHECK(g.step(upward, true).has_value());
		while (after < kWatched && !g.scripts().contexts.empty()) {
			PT_CHECK(g.step(upward).has_value());
			++after;
		}
		while (after < kWatched && g.scripts().contexts.empty()) {
			PT_CHECK(g.step(upward).has_value());
			++after;
		}
		std::printf("play_test: zone 33's board opens again %d frames after A\n", after);
		PT_CHECK(after == 5 && g.scriptError().empty());
	}
}

// An item ball of Wayward Cave: drawn while it lies there, and gone with its shadow once it is picked up.
void itemBall(const rom::Image &image, apps::PlayOptions options) {
	constexpr std::uint16_t kZone = 285, kBallLook = 87;
	constexpr std::int32_t kX = 31, kZ = 16;
	options.zone = kZone;
	options.at = std::array<std::int32_t, 2>{kX, kZ + 1};
	options.facing = sim::Facing::Up;
	options.scripts = {};
	auto game = apps::Game::create(image, options);
	const fs::Tree tree(image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(device.error());
	PT_CHECK(game.has_value() && renderer.has_value());
	if (!game || !renderer) {
		return;
	}
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
	PT_CHECK(drawing.has_value());
	if (!drawing) {
		return;
	}
	apps::Game &g = **game;
	const auto lies = [&] {
		return std::ranges::any_of(g.state().people, [](const sim::Person &p) {
			return p.look == kBallLook && p.x == kX && p.z == kZ && sim::drawn(p);
		});
	};
	const auto triangles = [&](const sim::FieldState &state) {
		auto scene = (*drawing)->at(state, 4.0f / 3);
		PT_CHECK(scene.has_value());
		std::size_t count = 0;
		for (const auto &batch : scene ? scene->main.batches : std::span<const render::Batch>{}) {
			count += batch.count / 3;
		}
		return count;
	};
	PT_CHECK(lies());
	// A ball under another look, one not in the table, has the shadow alone.
	constexpr std::uint16_t kNoLook = 0x7FFF;
	sim::FieldState bare = g.state();
	for (sim::Person &p : bare.people) {
		p.look = p.look == kBallLook && p.x == kX && p.z == kZ ? kNoLook : p.look;
	}
	const std::size_t whole = triangles(g.state()), shadow = triangles(bare);
	PT_CHECK(whole > shadow);
	PT_CHECK(g.step({}, true).has_value() && g.state().talking.has_value());
	for (int k = 0; k < 3000 && !g.scripts().contexts.empty(); ++k) {
		PT_CHECK(g.step({}, k % 8 == 0).has_value());
	}
	PT_CHECK(g.scripts().contexts.empty() && g.scriptError().empty() && !lies());
	PT_CHECK(triangles(g.state()) < shadow);
}

// Into Route 201's grass from the tile beside it (zone 342, harness.md's grass-jit.dst) with a field seed whose rate
// checks pass and whose slot draw gives slot 0: the step onto the grass starts a battle, the field waits while it runs,
// and when the wild Pokémon faints the field goes on from the same state with the party's HP and PP as the battle left
// them. Sweet Scent from the party menu on Route 201 (field-movement.md, From the party menu): on the grass its end
// starts a battle, on the tile beside it script 2028.
void sweetScent(const rom::Image &image) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.facing = sim::Facing::Right;
	sim::battle::Battler lead;
	lead.species = 387;
	lead.level = 6;
	lead.hp = lead.maxHp = 23;
	lead.moves = {33, 230, 0, 0};
	PT_CHECK(script::setFlag(options.scripts, script::kJournalFlag, true));
	options.party = {lead};
	const auto ends = [&](std::int32_t x) {
		options.at = std::array<std::int32_t, 2>{x, 854};
		auto made = apps::Game::create(image, options);
		PT_CHECK(made.has_value());
		if (!made) {
			return std::pair{false, std::uint16_t{0}};
		}
		apps::Game &g = **made;
		g.pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u});
		PT_CHECK(g.checkUse(sim::PartyUse::SweetScent) == sim::UseCheck::Allowed);
		PT_CHECK(g.use(sim::PartyUse::SweetScent, 0).has_value());
		// The journal's line of it (saves.md, The journal): the move's kind and the zone.
		const formats::JournalDeed &told = g.scripts().journal.deeds[0];
		PT_CHECK(told.kind == std::to_underlying(script::journal::Kind::SweetScent) && told.value == g.state().zone);
		int frame = 1;
		for (; frame < sim::sweetScentFrames + 10 && !g.battle() && g.scripts().contexts.empty(); ++frame) {
			PT_CHECK(g.step({}).has_value());
		}
		PT_CHECK(frame - 1 == sim::sweetScentFrames);  // the frame of the last step
		return std::pair{g.battle().has_value(), g.scripts().contexts.empty() ? std::uint16_t{0} : g.scripts().number};
	};
	const auto grass = ends(116);
	PT_CHECK(grass.first && grass.second == 0);
	const auto path = ends(115);
	PT_CHECK(!path.first && path.second == sim::scentNothingScript);
}

// The Great Marsh's battle in play (O123), on Route 201's grass with the Marsh's flag set: the step's battle is the
// Marsh's with the visit's balls, each ball thrown comes back to the visit, and a catch counts in its record byte 7.
// With 2 balls the second catches, and with none left 8802 starts (field_marsh_end.py).
void marshBattle(const rom::Image &image, std::uint16_t balls) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	sim::battle::Battler lead;  // the level 6 Turtwig of grassToBattle
	lead.species = 387;
	lead.level = 6;
	lead.attack = 14;
	lead.defence = 13;
	lead.speed = 9;
	lead.spAttack = 11;
	lead.spDefence = 13;
	lead.hp = lead.maxHp = 23;
	lead.moves = {33, 110, 0, 0};
	lead.pp = {35, 40, 0, 0};
	options.party = {lead};
	PT_CHECK(script::setFlag(options.scripts, script::kMarshFlag, true));
	options.scripts.marsh.balls = balls;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made)
		return;
	apps::Game &g = **made;
	// The people nearby draw from the field's generator too, so it is pinned at every update.
	for (int frames = 0; frames < 60 && !g.battle(); ++frames) {
		g.pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
		PT_CHECK(g.step({.dx = 1}));
	}
	PT_CHECK(g.battle() && g.battle()->marsh && g.battle()->balls == balls);
	int thrown = 0;
	for (; thrown < balls && g.battle(); ++thrown) {
		auto t = g.choose({.kind = sim::wild::Choice::Kind::Ball});
		PT_CHECK(t && t->marsh && g.scripts().marsh.balls == t->marsh->balls);
		if (!t)
			return;
	}
	PT_CHECK(thrown == 2 && !g.battle() && g.scripts().marsh.balls == balls - thrown);
	PT_CHECK(g.wild().last == sim::wild::Outcome::Caught && g.scripts().marsh.record[script::kMarshCatches] == 1);
	const bool ending = g.scripts().marsh.balls == 0;
	PT_CHECK(!ending || (g.scripts().number == apps::kMarshNoBallsScript && !g.scripts().contexts.empty()));
}

// An egg at 0 with the cycle one step away (field-movement.md, Egg cycles): the step on Route 201 starts script 2031
// and counts record 0xB, with no encounter; the script's 428 hatches it with the player confirming each message.
void eggHatched(const rom::Image &image) {
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	sim::battle::Battler lead;
	lead.species = 393;
	lead.level = 6;
	lead.hp = lead.maxHp = 23;
	sim::battle::Battler egg;
	egg.species = 387;
	egg.level = sim::wild::kEggLevel;
	egg.hp = egg.maxHp = 11;
	egg.personality = 0xE66;
	egg.egg = true;
	options.party = {lead, egg};
	options.eggSteps = sim::eggs::kCycleSteps - 1;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made)
		return;
	apps::Game &g = **made;
	for (int frames = 0; frames < 60 && g.scripts().number != sim::eggs::kHatchScript; ++frames)
		PT_CHECK(g.step({.dx = 1}));
	PT_CHECK(g.scripts().number == sim::eggs::kHatchScript && !g.battle());
	PT_CHECK(g.scripts().records[sim::eggs::kHatchRecord] == 1);
	// 428 opens the scene and waits for it (field-menus.md, The hatch scene); closing it with a nickname hatches the
	// egg and names it.
	PT_CHECK(!g.closeHatch({}).has_value());
	for (int frames = 0; frames < 3000 && g.scripts().screen != script::Screen::Hatch; ++frames)
		PT_CHECK(g.step({}, frames % 8 == 0, false));
	PT_CHECK(g.scripts().screen == script::Screen::Hatch && g.wild().party[1].egg);
	constexpr std::size_t kNicknameRecord = 0x31;
	const std::vector<std::uint16_t> nickname{0x12B, 0x12C};  // AB (text.md, Characters)
	PT_CHECK(g.closeHatch(nickname).has_value());
	PT_CHECK(!g.scripts().screen && g.scripts().records[kNicknameRecord] == 1);
	for (int frames = 0; frames < 3000 && !g.scripts().contexts.empty(); ++frames)
		PT_CHECK(g.step({}, frames % 8 == 0, false));
	PT_CHECK(g.scripts().contexts.empty() && g.scriptError().empty());
	const sim::battle::Battler &hatched = g.wild().party[1];
	PT_CHECK(!hatched.egg && hatched.friendship == sim::eggs::kHatchedFriendship);
	PT_CHECK(hatched.nickname[0] == 0x12B && hatched.nickname[1] == 0x12C && hatched.nickname[2] == script::kNameEnd);
	constexpr std::size_t kTurtwigByte = (387 - 1) / 8, kTurtwigBit = (387 - 1) % 8;
	PT_CHECK(g.wild().dexCaught[kTurtwigByte] >> kTurtwigBit & 1);
	const auto k = std::ranges::find(g.wild().caught, egg.personality, &sim::wild::Catch::personality);
	PT_CHECK(k != g.wild().caught.end() && k->place != 0 && k->level == 0);
}

}  // namespace pt::play_test
