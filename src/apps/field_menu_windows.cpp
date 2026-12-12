// The field menus' windows and pictures: the board, the field menu, the save, money and floor boxes, the member
// menu, the fades and the named member.

#include "apps/field_menu.h"

#include "apps/battle_screen.h"
#include "apps/menu_draw.h"
#include "sim/eggs.h"
#include "assets/battle_art.h"
#include "formats/encounters.h"
#include "formats/species.h"

#include <algorithm>
#include <bit>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace pt::apps {

namespace {

// 187's screen (field-menus.md, Naming a member): the icon (32 x 32) and the gender sign kNamingGap px from the name's
// window, the sign's letters from row kNamingSignTop.
constexpr std::int32_t kNamingIconHalf = 16, kNamingGap = 2, kNamingSignTop = 8;

using rom::Error;
using rom::Result;

std::array<std::uint8_t, 4> rgba(std::uint16_t c) {
	const auto five = [&](int shift) { return static_cast<std::uint8_t>((c >> shift & 31) << 3 | (c >> shift & 31) >> 2); };
	return {five(0), five(5), five(10), 255};
}

void put(render::Picture &out, std::int64_t x, std::int64_t y, const std::array<std::uint8_t, 4> &c) {
	if (x >= 0 && y >= 0 && x < out.extent.width && y < out.extent.height) {
		std::ranges::copy(c, out.rgba.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(y) * out.extent.width +
																			   static_cast<std::size_t>(x)) * 4));
	}
}

// Font 0's ink 1 and shadow 2 in the window's colours, over what is there.
void write(render::Picture &out, const formats::Font &font, const MenuArt &art, const std::vector<std::uint16_t> &codes,
		   std::int64_t x, std::int64_t y) {
	for (const std::uint16_t code : codes) {
		if (code < 1 || code > font.glyphs.size()) {
			continue;
		}
		const std::size_t g = code - 1u;
		for (int gy = 0; gy < formats::Font::cell; ++gy) {
			for (int gx = 0; gx < formats::Font::cell; ++gx) {
				const std::uint8_t v = font.glyphs[g][static_cast<std::size_t>(gy * formats::Font::cell + gx)];
				if (v == 1 || v == 2) {
					put(out, x + gx, y + gy, rgba(art.windowColors[v]));
				}
			}
		}
		x += g < font.widths.size() ? font.widths[g] : formats::Font::cell;
	}
}


}  // namespace

Result<BoardArt> readBoardArt(const fs::Tree &tree) {
	auto a = tree.archive("graphic/field_board.narc");
	auto tiles = a ? a->member(0) : std::unexpected(a.error());
	auto frame = tiles ? formats::g2d::readTiles(*tiles) : std::unexpected(Error{tiles.error().message});
	auto colors = a ? a->member(1) : std::unexpected(a.error());
	auto palettes = colors ? formats::g2d::readPalettes(*colors) : std::unexpected(Error{colors.error().message});
	if (!frame || !palettes) {
		return std::unexpected(Error{"the signboard's art: " + (!frame ? frame.error().message : palettes.error().message)});
	}
	if (frame->count() < 18 || palettes->colors.size() < 48) {
		return std::unexpected(Error{"the signboard's art: fewer than 18 frame tiles or 3 styles' colours"});
	}
	return BoardArt{std::move(*frame), std::move(palettes->colors)};
}

Result<formats::g2d::Tiles> readBoardPicture(const fs::Tree &tree, std::uint8_t style, std::uint16_t picture) {
	if (style > 1) {
		return std::unexpected(Error{"a signboard of style " + std::to_string(style) + " has no picture"});
	}
	const std::size_t member = std::size_t{picture} + (style == 0 ? 33u : 2u);
	auto a = tree.archive("graphic/field_board.narc");
	auto bytes = a ? a->member(member) : std::unexpected(a.error());
	auto tiles = bytes ? formats::g2d::readTiles(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!tiles || tiles->count() < 24) {
		return std::unexpected(Error{"the signboard's picture, member " + std::to_string(member) + ": " +
									 (tiles ? "fewer than 24 tiles" : tiles.error().message)});
	}
	return tiles;
}

render::Picture boardPicture(const BoardArt &art, const formats::g2d::Tiles *picture, std::uint8_t style,
							 const render::Picture &text, const MessageArt &textArt) {
	render::Picture out{{256, 48}, std::vector<std::uint8_t>(std::size_t{256} * 48 * 4, 0)};
	const std::size_t row = std::min<std::size_t>(style, art.colors.size() / 16 - 1) * 16;
	const auto color = [&](std::uint8_t v) { return rgba(art.colors[row + v]); };
	const bool pictured = style < 2;
	const std::uint32_t window = pictured ? 9 : 2;
	for (std::uint32_t r = 0; r < 6; ++r) {
		for (std::uint32_t c = 0; c < 32; ++c) {
			// The frame's tiles as the game lays them (field-menus.md, Signboard): 0-5 along the top, 6-11 down the
			// sides, 12-17 along the bottom, each band's third tile repeated; 8 between the picture and the text.
			const formats::g2d::Tiles *tiles = &art.frame;
			std::optional<std::size_t> tile;
			const std::size_t band = r == 0 ? 0 : r == 5 ? 12 : 6;
			if (c < 2) {
				tile = band + c;
			} else if (c >= 29) {
				tile = band + 3 + (c - 29);
			} else if (band != 6) {
				tile = band + 2;
			} else if (pictured && c < 8) {
				tiles = picture;
				tile = (r - 1) * 6 + (c - 2);
			} else if (pictured && c == 8) {
				tile = 8;
			}
			for (unsigned y = 0; y < 8; ++y) {
				for (unsigned x = 0; x < 8; ++x) {
					if (!tile) {
						put(out, c * 8 + x, r * 8 + y, color(15));
					} else if (tiles != nullptr) {
						if (const std::uint8_t v = tiles->pixel(*tile, x, y); v != 0) {
							put(out, c * 8 + x, r * 8 + y, color(v));
						}
					}
				}
			}
		}
	}
	// The letters: messagePicture's window starts at tile 2.
	const std::array<std::uint8_t, 4> ink = rgba(textArt.windowColors[1]), shadow = rgba(textArt.windowColors[2]);
	const std::uint32_t shift = (window - 2) * 8;
	for (std::uint32_t y = 8; y < 40 && y < text.extent.height; ++y) {
		for (std::uint32_t x = 16; x + shift < 232 && x < text.extent.width; ++x) {
			const std::size_t i = (std::size_t{y} * text.extent.width + x) * 4;
			const std::array<std::uint8_t, 4> p{text.rgba[i], text.rgba[i + 1], text.rgba[i + 2], text.rgba[i + 3]};
			if (p == ink || p == shadow) {
				put(out, x + shift, y, color(p == ink ? 1 : 2));
			}
		}
	}
	return out;
}

render::Picture fieldMenuPicture(const MenuArt &art, const formats::Font &font,
								 std::span<const std::vector<std::uint16_t>> rows, std::uint8_t cursor) {
	render::Picture out = menuWindow(art, 11, static_cast<std::uint32_t>(3 * rows.size()));
	for (std::size_t row = 0; row < rows.size(); ++row) {
		write(out, font, art, rows[row], 8 + 28, 8 + 4 + 24 * static_cast<std::int64_t>(row));
	}
	if (cursor < rows.size()) {
		write(out, font, art, {kMenuCursor}, 8 + 12, 8 + 4 + 24 * std::int64_t{cursor});
	}
	return out;
}

namespace {

// An entry's letters with buffer commands filled, cut into runs of one colour: the colour command (0xFF00) picks the
// window's colours 2p+1 and 2p+2, 255 its letters' own.
std::vector<std::pair<std::uint8_t, std::vector<std::uint16_t>>> colouredRuns(const formats::Message &message,
																			  const MessageBuffers &buffers) {
	std::vector<std::pair<std::uint8_t, std::vector<std::uint16_t>>> out{{0, {}}};
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.back().second.push_back(t.code);
		} else if (t.kind == formats::Token::Kind::Command && t.code >> 8 == 0x01 && !t.params.empty() &&
				   t.params[0] < buffers.size()) {
			out.back().second.insert(out.back().second.end(), buffers[t.params[0]].begin(), buffers[t.params[0]].end());
		} else if (t.kind == formats::Token::Kind::Command && t.code == 0xFF00 && !t.params.empty()) {
			out.push_back({static_cast<std::uint8_t>(t.params[0] == 255 ? 0 : t.params[0]), {}});
		}
	}
	return out;
}

std::size_t members(const fs::Tree &tree, std::string_view path) {
	auto archive = tree.archive(path);
	return archive ? archive->size() : 0;
}

}  // namespace

render::Picture saveInfoPicture(const MenuArt &art, const formats::Font &font, const std::vector<formats::Message> &bank,
								const SaveInfo &info) {
	const std::uint32_t rows = info.seen ? 10 : 8;
	render::Picture out = menuWindow(art, kSaveInfoColumns, rows);
	const auto draw = [&](std::uint16_t entry, const MessageBuffers &buffers, bool right, std::int64_t y) {
		if (entry >= bank.size()) {
			return;
		}
		const auto runs = colouredRuns(bank[entry], buffers);
		std::int64_t width = 0;
		for (const auto &[colour, codes] : runs) {
			width += lettersWidth(font, codes);
		}
		std::int64_t x = 8 + (right ? 104 - width : 0);
		for (const auto &[colour, codes] : runs) {
			const std::size_t ink = colour == 0 ? 1 : 2u * colour + 1;
			if (ink + 1 < art.windowColors.size()) {
				x = writeLetters(out, font, codes, x, 8 + y, art.windowColors[ink], art.windowColors[ink + 1]);
			}
		}
	};
	MessageBuffers place;
	place[0] = info.place;
	draw(0, place, false, 0);
	std::int64_t y = 16;
	const auto row = [&](std::uint16_t label, std::uint16_t value, const MessageBuffers &buffers) {
		draw(label, {}, false, y);
		draw(value, buffers, true, y);
		y += 16;
	};
	// Each value's buffers, as bank 534's entries name them.
	MessageBuffers b;
	b[1] = info.player;
	b[2] = numberCodes(info.badges);
	b[3] = numberCodes(info.seen.value_or(0));
	b[4] = numberCodes(info.hours);
	b[5] = numberCodes(info.minutes, 2);
	row(1, 5, b);
	row(2, 6, b);
	if (info.seen) {
		row(3, 7, b);
	}
	row(4, 8, b);
	return out;
}

render::Picture moneyBoxPicture(const MenuArt &art, const formats::Font &font, const std::vector<formats::Message> &bank,
								std::uint32_t money) {
	render::Picture out = menuWindow(art, kMoneyBoxColumns, kMoneyBoxRows);
	if (kMoneyAmount >= bank.size() || art.windowColors.size() < 3) {
		return out;
	}
	constexpr std::size_t kDigits = 6;
	constexpr std::int64_t kLeft = 8, kTop = 8, kLine = 16, kRight = kLeft + 8 * std::int64_t{kMoneyBoxColumns};
	const std::uint16_t ink = art.windowColors[1], shadow = art.windowColors[2];
	writeLetters(out, font, characters(bank[kMoneyLabel]), kLeft, kTop, ink, shadow);
	const std::vector<std::uint16_t> number = numberCodes(money), lead = characters(bank[kMoneyAmount]);
	const std::vector<std::uint16_t> zero = numberCodes(0);
	const auto blanks = static_cast<std::int64_t>(kDigits > number.size() ? kDigits - number.size() : 0);
	const std::int64_t room = lettersWidth(font, number) + blanks * lettersWidth(font, zero);
	writeLetters(out, font, lead, kRight - room - lettersWidth(font, lead), kTop + kLine, ink, shadow);
	writeLetters(out, font, number, kRight - lettersWidth(font, number), kTop + kLine, ink, shadow);
	return out;
}

render::Picture floorBoxPicture(const MenuArt &art, const formats::Font &font, std::span<const std::uint16_t> title,
								std::span<const std::uint16_t> floor) {
	render::Picture out = menuWindow(art, kFloorBoxColumns, kFloorBoxRows);
	if (art.windowColors.size() < 3) {
		return out;
	}
	constexpr std::int64_t kWindow = 8, kFloorX = 32, kLine = 16;  // the window's place in the picture: past the frame
	const std::uint16_t ink = art.windowColors[1], shadow = art.windowColors[2];
	writeLetters(out, font, title, kWindow, kWindow, ink, shadow);
	writeLetters(out, font, floor, kWindow + kFloorX, kWindow + kLine, ink, shadow);
	return out;
}

Result<std::vector<std::uint8_t>> placesOfZones(const fs::Tree &tree) {
	const rom::Image &image = tree.image();
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size()) {
		return std::unexpected(Error{"the zones' places: the ARM9 code lies outside the ROM"});
	}
	const formats::ZoneLimits limits{members(tree, "fielddata/areadata/area_data.narc"),
									 members(tree, "fielddata/mapmatrix/map_matrix.narc"),
									 members(tree, "fielddata/script/scr_seq.narc"), members(tree, "msgdata/pl_msg.narc"),
									 members(tree, "fielddata/encountdata/pl_enc_data.narc"),
									 members(tree, "fielddata/eventdata/zone_event.narc")};
	auto zones = formats::readZones(image.bytes().subspan(arm9.romOffset, arm9.size), limits);
	if (!zones) {
		return std::unexpected(Error{"the zones' places: " + zones.error().message});
	}
	std::vector<std::uint8_t> out;
	for (const formats::Zone &z : *zones) {
		out.push_back(z.rest[0]);
	}
	return out;
}

std::vector<FieldEntry> fieldEntries(bool party, bool dex) {
	std::vector<FieldEntry> out;
	if (dex) {
		out.push_back(FieldEntry::Pokedex);
	}
	if (party) {
		out.push_back(FieldEntry::Pokemon);
	}
	for (const FieldEntry e : {FieldEntry::Bag, FieldEntry::Player, FieldEntry::Save, FieldEntry::Options, FieldEntry::Exit}) {
		out.push_back(e);
	}
	return out;
}

std::optional<FieldEntry> stepFieldMenu(FieldMenu &menu, const input::Actions &pressed) {
	using input::Action;
	if (pressed.any()) {
		menu.notice = false;
	}
	const auto count = static_cast<std::uint8_t>(menu.entries.size());
	if (count == 0 || input::has(pressed, Action::Cancel) || input::has(pressed, Action::Menu)) {
		menu.closed = true;
		return std::nullopt;
	}
	if (input::has(pressed, Action::Up)) {
		menu.cursor = static_cast<std::uint8_t>((menu.cursor + count - 1) % count);
	}
	if (input::has(pressed, Action::Down)) {
		menu.cursor = static_cast<std::uint8_t>((menu.cursor + 1) % count);
	}
	if (input::has(pressed, Action::Confirm) && menu.cursor < count) {
		if (menu.entries[menu.cursor] == FieldEntry::Exit) {
			menu.closed = true;
			return std::nullopt;
		}
		return menu.entries[menu.cursor];
	}
	return std::nullopt;
}

MemberMenu memberMenuOf(std::uint8_t member, const sim::battle::Battler &b) {
	MemberMenu out{member, {}, 0};
	for (const std::uint16_t move : b.moves) {
		const auto use = sim::partyUseOf(move);
		if (use) {
			out.uses.emplace_back(*use, move);
		}
	}
	return out;
}

render::Picture memberMenuPicture(const MenuArt &art, const formats::Font &font,
								  std::span<const std::vector<std::uint16_t>> rows, std::uint8_t cursor) {
	render::Picture out = menuWindow(art, kMemberMenuColumns, static_cast<std::uint32_t>(2 * rows.size()));
	for (std::size_t r = 0; r < rows.size(); ++r) {
		writeLetters(out, font, rows[r], 8 + 12, 8 + 16 * static_cast<std::int64_t>(r), art.windowColors[1],
					 art.windowColors[2]);
	}
	const std::uint16_t arrow = kMenuCursor;
	writeLetters(out, font, std::span(&arrow, 1), 8, 8 + 16 * std::int64_t{cursor}, art.windowColors[1], art.windowColors[2]);
	return out;
}

std::uint8_t fadeLevel(const script::Fade &fade) {
	const std::uint32_t steps = std::max<std::uint32_t>(fade.steps, 1);
	const std::uint32_t stepFrames = 2u * std::max<std::uint32_t>(fade.stepFrames, 1);
	const std::uint32_t done = std::min(steps, (fade.elapsed + 1) / stepFrames);
	if (done == steps) {
		return fade.in ? 0 : 16;
	}
	const std::uint32_t share = done * (4096 / steps);
	return static_cast<std::uint8_t>((fade.in ? 4096 - share : share) >> 8);
}

render::Picture fadePicture(bool white, std::uint8_t level) {
	// Master brightness moves each colour toward white or black by level / 16 of the way: a mix at that alpha.
	const std::uint8_t c = white ? 255 : 0;
	const auto alpha = static_cast<std::uint8_t>((std::min<std::uint32_t>(level, 16) * 255 + 8) / 16);
	render::Picture out{{8, 8}, {}};
	for (std::size_t i = 0; i < 64; ++i) {
		out.rgba.insert(out.rgba.end(), {c, c, c, alpha});
	}
	return out;
}

render::Picture namedMemberPicture(const NamingArt &art, const PartyArt &party, const NamingScreen &screen,
								   const MessageBuffers &buffers, const PartyIcon *icon, std::optional<bool> female,
								   NamingFadeOut levels) {
	render::Picture out = namingPicture(art, screen, art.pokemonPrompt, buffers);
	const NamingWindow window = namingNameWindow(screen.length);
	if (icon != nullptr) {
		drawPartyIcon(out, party, *icon, 0, window.x - kNamingIconHalf - kNamingGap, window.height / 2);
	}
	if (female) {
		drawGenderSign(out, party, *female, window.x + window.width + kNamingGap, kNamingSignTop);
	}
	darkenRows(out, levels.rest, 0, kPromptTop);
	darkenRows(out, levels.prompt, kPromptTop, out.extent.height);
	return out;
}

}  // namespace pt::apps
