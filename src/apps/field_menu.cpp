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

static_assert(std::is_same_v<AutographCanvas, Game::Signature>, "299's canvas is the trainer card's signature");

namespace {

std::vector<std::uint16_t> charactersOf(const formats::Message &message) {
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.push_back(t.code);
		}
	}
	return out;
}

// A message's letters with each buffer command's buffer in its place, as a menu's option shows them.
std::vector<std::uint16_t> lettersWithBuffers(const formats::Message &message, const MessageBuffers &buffers) {
	constexpr std::uint16_t kBufferGroup = 0x01, kBufferEnd = 0xFFFF;
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.push_back(t.code);
		} else if (t.kind == formats::Token::Kind::Command && t.code >> 8 == kBufferGroup && !t.params.empty() &&
				   t.params[0] < buffers.size()) {
			for (const std::uint16_t code : buffers[t.params[0]]) {
				if (code == kBufferEnd) {
					break;
				}
				out.push_back(code);
			}
		}
	}
	return out;
}

// The repels' messages in bank 7 (field-menus.md, Repel): used, and refused while one works.
constexpr std::uint16_t kFieldItemBank = 7, kRepelUsedEntry = 61, kRepelWorksEntry = 62;

// Character codes (text.md, Characters).
constexpr std::uint16_t kCapitalA = 0x12B, kSpace = 0x1DE;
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

std::vector<std::uint16_t> numberCodes(std::uint32_t n, std::size_t width = 0) {
	std::vector<std::uint16_t> out;
	do {
		out.insert(out.begin(), static_cast<std::uint16_t>(0x121 + n % 10));
		n /= 10;
	} while (n != 0);
	while (out.size() < width) {
		out.insert(out.begin(), std::uint16_t{0x121});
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

void FieldMenus::answerUse(sim::UseCheck check) {
	if (check != sim::UseCheck::Allowed) {
		return;
	}
	memberMenu_.reset();
	partyCursor_.reset();
	open_.reset();
}

void FieldMenus::openItemMenu(const Game &game, std::uint16_t item) {
	if (!itemMenuArt_) {
		// Art the ROM refuses leaves the bag without its menu, as an item with no record does.
		auto art = readItemMenuArt(*tree_, pocketArt_.colors, pocketArt_.font.glyphs.size());
		if (!art) {
			return;
		}
		itemMenuArt_ = std::move(*art);
	}
	const std::vector<formats::item::Item> &records = itemMenuArt_->records;
	if (item >= records.size()) {
		return;
	}
	const bool riding = game.state().ride == sim::Ride::Bike;
	itemMenu_ = ItemMenu{item,
						 itemChoices(records[item], static_cast<formats::Pocket>(pockets_->at.pocket), item,
									 game.registered(), riding),
						 0, {}};
}

void FieldMenus::stepItemMenuInBag(const input::Actions &pressed) {
	const std::optional<ItemChoice> chosen = stepItemMenu(*itemMenu_, pressed);
	sounds_.insert(sounds_.end(), itemMenu_->sounds.begin(), itemMenu_->sounds.end());
	if (!chosen) {
		return;
	}
	const std::uint16_t item = itemMenu_->item;
	const ItemMenu chosenMenu = *itemMenu_;
	itemMenu_.reset();
	const bool medicine = item < itemMenuArt_->records.size() && sim::medicine::played(itemMenuArt_->records[item]);
	if (*chosen == ItemChoice::Use && medicine) {
		openMedicine(item);
	} else if (*chosen == ItemChoice::Use || *chosen == ItemChoice::Walk) {
		itemUse_ = item;
		usedItem_ = item;
	} else if (*chosen == ItemChoice::Register || *chosen == ItemChoice::Deselect) {
		register_ = *chosen == ItemChoice::Register ? item : std::uint16_t{0};
	} else if (*chosen == ItemChoice::Give) {
		openGive(item);
	} else if (*chosen == ItemChoice::Trash) {
		const auto &slots = bag_[pockets_->at.pocket];
		const auto slot = std::find_if(slots.begin(), slots.end(), [&](const formats::ItemSlot &s) { return s.item == item; });
		if (slot != slots.end()) {
			trash_ = openTrash(*itemMenuArt_, item, slot->count, letterFrames_);
			if (trash_->stage == TrashStage::Opening) {
				itemMenu_ = chosenMenu;  // shown until the counter
			}
		}
	}
	// CHECK TAG, CHECK and OPEN go back to the list: not done (pocket-screen.md, The item menu).
}

void FieldMenus::openGive(std::uint16_t item) {
	if (!giveArt_) {
		auto art = readGiveArt(*tree_, pocketArt_.font.glyphs.size());
		if (!art) {
			return;  // the bag stays, as for a choice not done
		}
		giveArt_ = std::move(*art);
	}
	const bool mail = item < itemMenuArt_->records.size() &&
					  itemMenuArt_->records[item].pocket() == static_cast<std::uint8_t>(formats::Pocket::mail);
	if (mail) {
		return;  // giving Mail opens the mail writer: not done
	}
	give_ = Give{};
	give_->item = item;
	partyCursor_ = 0;
	partyFrames_ = 0;
}

void FieldMenus::openMedicine(std::uint16_t item) {
	if (!medicineArt_) {
		auto art = readMedicineArt(*tree_, pocketArt_.font.glyphs.size());
		if (!art) {
			return;  // the bag stays, as for a choice not done
		}
		medicineArt_ = std::move(*art);
	}
	medicine_ = Medicine{};
	medicine_->item = item;
	partyCursor_ = 0;
	partyFrames_ = 0;
}

void FieldMenus::stepMedicineInParty(const std::vector<sim::battle::Battler> &party, const input::Actions &pressed) {
	++partyFrames_;
	std::optional<MedicineEnd> end;
	if (medicine_->stage == MedicineStage::Choosing) {
		const auto [back, pick] = stepPartyCursor(party.size(), pressed);
		const std::uint8_t member = *partyCursor_;
		if (back) {
			end = MedicineEnd::Back;
		} else if (pick) {
			const formats::item::Item &record = itemMenuArt_->records[medicine_->item];
			const bool shown = member < members_.size() && members_[member];
			pickForMedicine(*medicine_, *medicineArt_, record, member, party[member],
							sim::medicine::effect(party[member], record),
							shown ? members_[member]->name : std::vector<std::uint16_t>{}, letterFrames_);
		}
	} else {
		end = stepMedicine(*medicine_, *medicineArt_, pressed, letterFrames_);
	}
	sounds_.insert(sounds_.end(), medicine_->sounds.begin(), medicine_->sounds.end());
	medicine_->sounds.clear();
	if (end == MedicineEnd::Used) {
		medicineUsed_ = {medicine_->member, medicine_->item};
	} else if (end == MedicineEnd::Back) {
		medicine_.reset();
		partyCursor_.reset();
	}
}

std::pair<bool, bool> FieldMenus::stepPartyCursor(std::size_t members, const input::Actions &pressed) {
	using input::Action;
	const auto stops = static_cast<std::uint8_t>(std::min<std::size_t>(members, 6) + 1);
	std::uint8_t &cursor = *partyCursor_;
	const std::uint8_t before = cursor;
	if (input::has(pressed, Action::Up) || input::has(pressed, Action::Left)) {
		cursor = static_cast<std::uint8_t>((cursor + stops - 1) % stops);
	}
	if (input::has(pressed, Action::Down) || input::has(pressed, Action::Right)) {
		cursor = static_cast<std::uint8_t>((cursor + 1) % stops);
	}
	const bool back = input::has(pressed, Action::Cancel) || (input::has(pressed, Action::Confirm) && cursor + 1 == stops);
	if (cursor != before || back) {
		sounds_.push_back(kChoiceSound);
	}
	return {back, input::has(pressed, Action::Confirm) && cursor < members};
}

void FieldMenus::stepGiveInParty(const std::vector<sim::battle::Battler> &party, const input::Actions &pressed) {
	++partyFrames_;
	std::optional<GiveEnd> end;
	if (give_->stage == GiveStage::Choosing) {
		const auto [back, pick] = stepPartyCursor(party.size(), pressed);
		const std::uint8_t member = *partyCursor_;
		const bool shown = member < members_.size() && members_[member];
		if (back) {
			end = GiveEnd::Back;
		} else if (pick && party[member].egg) {
			sounds_.push_back(kBuzzerSound);
		} else if (pick) {
			end = pickForGive(*give_, *giveArt_, *itemMenuArt_, member, party[member].item,
							  shown && members_[member]->held == HeldMark::Mail,
							  shown ? members_[member]->name : std::vector<std::uint16_t>{}, letterFrames_);
		}
	} else {
		end = stepGive(*give_, *giveArt_, *itemMenuArt_, pressed, letterFrames_);
	}
	sounds_.insert(sounds_.end(), give_->sounds.begin(), give_->sounds.end());
	give_->sounds.clear();
	if (end == GiveEnd::Given) {
		given_ = {give_->member, give_->item};
	} else if (end == GiveEnd::Back) {
		give_.reset();
		partyCursor_.reset();
	}
}

void FieldMenus::stepTrashInBag(const input::Actions &pressed) {
	const std::optional<TrashEnd> end = stepTrash(*trash_, *itemMenuArt_, pressed, letterFrames_);
	sounds_.insert(sounds_.end(), trash_->sounds.begin(), trash_->sounds.end());
	if (trash_->stage != TrashStage::Opening) {
		itemMenu_.reset();
	}
	if (end == TrashEnd::Throw) {
		thrown_ = {trash_->item, trash_->count};
	} else if (end == TrashEnd::Back) {
		trash_.reset();
	}
}

std::optional<formats::Message> FieldMenus::messageOf(std::pair<std::uint16_t, std::uint16_t> at) const {
	auto file = tree_->member("msgdata/pl_msg.narc", at.first);
	auto bank = file ? formats::readBank(*file, font_.glyphs.size()) : std::unexpected(rom::Error{});
	if (!bank || at.second >= bank->size()) {
		return std::nullopt;
	}
	return (*bank)[at.second];
}

void FieldMenus::answerItemUse(bool allowed, std::optional<std::pair<std::uint16_t, std::uint16_t>> refusal,
							   bool quiet) {
	if (!pockets_ || !usedItem_) {
		return;
	}
	if (!allowed) {
		if (auto message = refusal ? messageOf(*refusal) : std::nullopt) {
			bagMessage_ = BagMessage{std::move(*message), {}, quiet, std::nullopt};
		}
		usedItem_.reset();
		return;
	}
	usedItem_.reset();
	pocketMemory_ = pockets_->at;
	pockets_.reset();
	open_.reset();
}

void FieldMenus::answerRepel(bool used) {
	if (!pockets_ || !usedItem_) {
		return;
	}
	const std::uint16_t item = *std::exchange(usedItem_, std::nullopt);
	if (auto message = messageOf({kFieldItemBank, used ? kRepelUsedEntry : kRepelWorksEntry})) {
		std::vector<std::uint16_t> name;
		if (item < pocketArt_.names.size()) {
			name = characters(pocketArt_.names[item]);
		}
		bagMessage_ = BagMessage{std::move(*message), std::move(name), true, used ? std::optional(item) : std::nullopt};
	}
	if (used) {
		sounds_.push_back(kRepelSound);
	}
}

rom::Result<void> FieldMenus::flyFrom(const Game &game, std::uint8_t slot) {
	auto map = openTownMap(mapData_, game.state(), game.scripts());
	auto towns = map ? game.flyTowns() : std::unexpected(map.error());
	if (!towns) {
		return std::unexpected(towns.error());
	}
	memberMenu_.reset();
	townMap_ = *map;
	flier_ = slot;
	flyTowns_ = std::move(*towns);
	return {};
}

namespace {

// What locks the phrase screen's words in `game`: section 34's bits, event flag 0x964 for the moves and the species
// seen (field-menus.md, The phrase screen).
PhraseLocks phraseLocksOf(const Game &game) {
	constexpr std::uint16_t kMovesFlag = 0x964;
	constexpr std::size_t kBitsPerByte = 8;
	PhraseLocks locks{.greetings = game.phrase().greetings, .trendy = game.phrase().trendy};
	const auto moves = script::flag(game.scripts(), kMovesFlag);
	locks.moves = moves && *moves;
	const auto &seen = game.wild().dexSeen;
	locks.seen.assign(seen.size() * kBitsPerByte + 1, false);
	for (std::size_t species = 1; species < locks.seen.size(); ++species) {
		const unsigned byte = seen[(species - 1) / kBitsPerByte];
		locks.seen[species] = ((byte >> ((species - 1) % kBitsPerByte)) & 1U) != 0;
	}
	return locks;
}

}  // namespace

bool FieldMenus::step(const Game &game, const input::Actions &pressed, const input::Actions &held) {
	sounds_.clear();
	if (townMap_) {
		if (stepTownMap(*townMap_, mapData_, held, pressed) == TownMapEnd::Chosen) {
			if (const auto landing = townMapLanding(*townMap_, mapData_, flyTowns_)) {
				flight_ = {flier_, *landing};
				open_.reset();
				partyCursor_.reset();
			} else {
				townMap_->ending = TownMapEnd::None;
				townMap_->closing = 0;
			}
			return true;
		}
		const bool flying = townMap_->ending == TownMapEnd::Chosen;
		if (townMapDone(*townMap_)) {
			townMap_.reset();
		}
		return !flying;
	}
	members_.assign(6, std::nullopt);
	const auto &party = game.wild().party;
	for (std::size_t n = 0; n < std::min<std::size_t>(party.size(), 6); ++n) {
		const sim::battle::Battler &b = party[n];
		std::vector<std::uint16_t> name;
		for (const std::uint16_t code : b.nickname) {
			if (code == 0xFFFF || code == 0) {
				break;
			}
			name.push_back(code);
		}
		if (name.empty() && b.species < species_.size()) {
			name = charactersOf(species_[b.species]);
		}
		const std::span<const std::uint8_t> pockets = game.itemPockets();
		const bool mail = b.item < pockets.size() && pockets[b.item] == static_cast<std::uint8_t>(formats::Pocket::mail);
		members_[n] = PartyMemberShown{std::move(name), data_ != nullptr ? isFemale(b, *data_) : std::nullopt, b.level, b.hp,
									   b.maxHp, b.species,
									   b.item == 0 ? HeldMark::None : mail ? HeldMark::Mail : HeldMark::Item};
	}
	bag_ = game.wild().bag;
	letterFrames_ = sim::options::letterFrames(sim::options::fromWord(game.scripts().options).at(sim::options::Row::TextSpeed));
	if (picking_ && !game.scripts().partyScreen) {
		// A state loaded without 677's screen closes it.
		partyCursor_.reset();
		picking_ = false;
	}
	const std::optional<script::Naming> &asked = game.scripts().naming;
	++namingFrames_;
	if (namingClosing_ && ++closingFrames_ >= kNamingClosing) {
		namingClosing_.reset();
	}
	if (game.scripts().screen != script::Screen::GameClear) {
		fame_.reset();  // a state loaded without 176's screen closes it
		fameEnded_ = false;
	} else if (!fame_ && !fameEnded_) {
		if (auto opened = openFame(game); !opened) {
			fameError_ = opened.error();
			fameEnded_ = true;
		}
	}
	if (game.scripts().screen != script::Screen::Hatch) {
		hatch_.reset();  // a state loaded without 428's screen closes it
		hatchNaming_ = false;
	} else if (!hatch_ && !hatchNaming_ && !hatchEnded_) {
		if (auto opened = openHatch(game); !opened) {
			hatchError_ = opened.error();
		}
	}
	if ((!asked || asked->closed) && !hatchNaming_) {
		naming_.reset();  // a state loaded without 187's screen closes it
	} else if (!naming_ && !named_ && asked->slot < party.size()) {
		// 187 opens the naming screen over the field, the script waiting for its name (script-commands/100-199.md,
		// Command 187).
		naming_ = NamingScreen{.length = script::kNicknameLength, .emptyKeeps = true};
		namingFrames_ = 0;
		const std::uint16_t species = party[asked->slot].species;
		namingSpecies_ = species;
		namingFemale_ = asked->slot < members_.size() && members_[asked->slot] ? members_[asked->slot]->female
																			  : std::nullopt;
		namingBuffers_ = {};
		namingBuffers_[0] = species < species_.size() ? charactersOf(species_[species]) : std::vector<std::uint16_t>{};
	}
	if (game.scripts().screen != script::Screen::Phrase) {
		phrase_.reset();  // a state loaded without 782's screen closes it
	} else if (!phrase_ && !phraseEnded_) {
		// 782 opens the phrase screen over the field, the script waiting for it (field-menus.md, The phrase screen).
		const SavedPhrase &saved = game.phrase();
		const PhraseLocks locks = phraseLocksOf(game);
		phraseChoices_ = phraseChoices(phraseArt_, saved.phrase[kPhraseSentenceAt], locks);
		phrase_ = PhraseScreen{};
		phrase_->view.sentence = saved.phrase[kPhraseSentenceAt];
		std::ranges::copy_n(saved.phrase.begin() + kPhraseWordsAt, kPhraseWords, phrase_->view.words.begin());
		phrase_->view.groups = phraseChoices_.open;
		phrase_->view.locks = locks;
	}
	if (game.scripts().screen != script::Screen::Autograph) {
		autograph_.reset();  // a state loaded without 299's screen closes it
	} else if (!autograph_ && !autographEnded_) {
		// 299 opens the autograph screen over the field, the script waiting for YES (field-menus.md, The autograph
		// screen); its questions print at the options' text speed.
		const std::uint8_t style = sim::options::fromWord(game.scripts().options).at(sim::options::Row::Frame);
		auto art = readAutographArt(*tree_, style);
		if (art) {
			autographArt_ = std::move(*art);
			autograph_ = AutographScreen{};
			autograph_->letterFrames = letterFrames_;
			autograph_->letters = autographLetters(*autographArt_);
		} else {
			autographError_ = art.error();
		}
	}
	if (game.scripts().partyScreen && !partyCursor_ && !partyPick_) {
		// 677 opens the party screen over the field, the script waiting for its pick (field-menus.md, Picking a member).
		partyCursor_ = 0;
		partyFrames_ = 0;
		picking_ = true;
	}
	if (dex_) {
		stepDexScreen(*dex_, pressed);
		if (dex_->entry && !dexEntry_) {
			auto entry = dexEntryOf(*dex_);
			if (entry) {
				dexEntry_ = std::move(*entry);
			} else {
				dexError_ = entry.error();
				dex_->entry = false;
			}
		} else if (!dex_->entry) {
			dexEntry_.reset();
		}
		if (dex_->area && !dexArea_ && dexEntry_) {
			auto time = dexAreaTime(game.hour());
			auto area = time ? apps::dexArea(dexAreaArt_, dexEntry_->species, *time, dex_->national)
							 : std::unexpected(time.error());
			if (area) {
				dexArea_ = std::move(*area);
			} else {
				dexError_ = area.error();
				dex_->area = false;
			}
		} else if (!dex_->area) {
			dexArea_.reset();
		}
		if (dexArea_) {
			blinkDexArea(*dexArea_, dex_->areaFrames);
		}
		if (dex_->closed) {
			dex_.reset();
			fieldBack_ = true;
		}
		return true;
	}
	if (naming_) {
		if (namingFrames_ >= kNamingKeysFrom) {
			stepNaming(*naming_, pressed, namingArt_.keys);
		}
		if (naming_->done) {
			namingClosing_ = *naming_;
			closingFrames_ = 0;
			(hatchNaming_ ? hatchEnded_ : named_) = std::move(naming_->name);
			hatchNaming_ = false;
			naming_.reset();
		}
		return true;
	}
	if (namingClosing_) {
		return true;  // the screen fading out still covers the field
	}
	if (fame_) {
		fame_->step(pressed);
		if (fame_->ended()) {
			fame_.reset();
			fameEnded_ = true;
		}
		return true;
	}
	if (fameEnded_) {
		return true;  // the black screen after the scene takes the keys
	}
	hatchCry_.reset();
	if (hatch_) {
		hatch_->step(pressed, held);
		sounds_.insert(sounds_.end(), hatch_->sounds().begin(), hatch_->sounds().end());
		if (hatch_->cried()) {
			hatchCry_ = hatchSpecies_;
		}
		if (hatch_->ended()) {
			if (hatch_->answer() == true) {
				// YES: 187's naming screen for the hatched Pokémon (field-menus.md, The hatch scene).
				naming_ = NamingScreen{.length = script::kNicknameLength, .emptyKeeps = true};
				namingFrames_ = 0;
				namingSpecies_ = hatchSpecies_;
				namingFemale_.reset();
				namingBuffers_ = {};
				namingBuffers_[0] = hatch_->buffers()[0];
				hatchNaming_ = true;
			} else {
				hatchEnded_ = std::vector<std::uint16_t>{};
			}
			hatch_.reset();
		}
		return true;
	}
	if (autograph_) {
		stepAutographPen(*autograph_, pressed, held);
		sounds_.insert(sounds_.end(), autograph_->sounds.begin(), autograph_->sounds.end());
		if (autograph_->stage == AutographStage::Closed) {
			autographEnded_ = autograph_->canvas;
			autograph_.reset();
		}
		return true;
	}
	if (phrase_) {
		stepPhrase(*phrase_, pressed, phraseChoices_);
		sounds_.insert(sounds_.end(), phrase_->sounds.begin(), phrase_->sounds.end());
		if (phrase_->end != PhraseEnd::Open) {
			phraseEnded_ = phrase_->end == PhraseEnd::Confirmed ? std::optional{phrase_->view.words} : std::nullopt;
			phrase_.reset();
		}
		return true;
	}
	if (options_) {
		stepOptionsScreen(*options_, pressed);
		sounds_.insert(sounds_.end(), options_->sounds.begin(), options_->sounds.end());
		if (options_->kept) {
			if (*options_->kept) {
				optionsChosen_ = optionsWordAfter(*options_, game.scripts().options);
			}
			options_.reset();
			fieldBack_ = true;
		}
		return true;
	}
	if (card_) {
		const bool turning = card_->flip != 0, lidStill = card_->lidMoving == 0;
		card_->card.hours = game.wild().playTime.hours;
		card_->card.minutes = game.wild().playTime.minutes;
		stepCardScreen(*card_, pressed);
		if (card_->flip != 0 && !turning) {
			sounds_.push_back(kCardTurnSound);
		}
		if (card_->lidMoving != 0 && lidStill) {
			sounds_.push_back(kCardLidSound);
		}
		if (card_->closed) {
			sounds_.push_back(kCardCloseSound);
			card_.reset();
			fieldBack_ = true;
		}
		return true;
	}
	if (pockets_ && bagMessage_) {
		if (input::has(pressed, input::Action::Confirm) || input::has(pressed, input::Action::Cancel)) {
			if (!bagMessage_->quiet) {
				sounds_.push_back(kPocketChoiceSound);
			}
			usedUp_ = bagMessage_->used;
			bagMessage_.reset();
		}
		return true;
	}
	if (pockets_ && give_) {
		stepGiveInParty(party, pressed);
		return true;
	}
	if (pockets_ && medicine_) {
		stepMedicineInParty(party, pressed);
		return true;
	}
	if (pockets_ && trash_) {
		stepTrashInBag(pressed);
		return true;
	}
	if (pockets_ && itemMenu_) {
		stepItemMenuInBag(pressed);
		return true;
	}
	if (pockets_) {
		const std::optional<std::uint16_t> item = stepPocketScreen(*pockets_, bag_, pressed);
		sounds_.insert(sounds_.end(), pockets_->sounds.begin(), pockets_->sounds.end());
		if (item) {
			openItemMenu(game, *item);
		}
		if (pockets_->closed) {
			pocketMemory_ = pockets_->at;
			pockets_.reset();
			fieldBack_ = true;
		}
		return true;
	}
	if (memberMenu_) {
		using input::Action;
		MemberMenu &m = *memberMenu_;
		++partyFrames_;
		const auto rows = static_cast<std::uint8_t>(m.uses.size() + 1);
		const std::uint8_t before = m.cursor;
		if (input::has(pressed, Action::Up)) {
			m.cursor = static_cast<std::uint8_t>((m.cursor + rows - 1) % rows);
		}
		if (input::has(pressed, Action::Down)) {
			m.cursor = static_cast<std::uint8_t>((m.cursor + 1) % rows);
		}
		const bool confirm = input::has(pressed, Action::Confirm);
		if (m.cursor != before || input::has(pressed, Action::Cancel) || confirm) {
			sounds_.push_back(kChoiceSound);
		}
		if (input::has(pressed, Action::Cancel) || (confirm && m.cursor + 1 == rows)) {
			memberMenu_.reset();
		} else if (confirm) {
			picked_ = {m.uses[m.cursor].first, m.member};
		}
		return true;
	}
	if (partyCursor_) {
		++partyFrames_;
		const auto [back, pick] = stepPartyCursor(party.size(), pressed);
		const std::uint8_t cursor = *partyCursor_;
		if (picking_ && (back || pick)) {
			partyPick_ = pick ? std::optional<std::uint8_t>(cursor) : std::nullopt;
			partyCursor_.reset();
			picking_ = false;
		} else if (back) {
			partyCursor_.reset();
			fieldBack_ = true;
		} else if (pick) {
			memberMenu_ = memberMenuOf(cursor, party[cursor]);
			sounds_.push_back(kChoiceSound);
		}
		return true;
	}
	// 114 and 116 read the money; the box shows it until 116 asks again.
	if (const auto &box = game.scripts().moneyBox; !box) {
		moneyShown_.reset();
	} else if (!moneyShown_ || moneyShown_->first != *box) {
		moneyShown_ = {*box, game.wild().money};
	}
	// 285's box shows buffer 0 as it was when the box opened.
	if (const auto &box = game.scripts().floorBox; !box) {
		floorShown_.reset();
	} else if (!floorShown_ || floorShown_->first != *box) {
		auto buffers = game.buffers();
		std::vector<std::uint16_t> floor = buffers ? (*buffers)[0] : std::vector<std::uint16_t>{};
		constexpr std::uint16_t kBufferEnd = 0xFFFF;  // a buffer's text ends at this code
		floor.erase(std::ranges::find(floor, kBufferEnd), floor.end());
		floorShown_ = {*box, std::move(floor)};
	}
	if (game.scripts().saveInfo) {
		saveShown_ = saveInfoOf(game);
	} else {
		saveShown_.reset();
	}
	if (!open_) {
		const bool still = !game.battle() && game.scripts().contexts.empty() && !game.box().shown &&
						   game.state().motion == sim::Motion::Stand && game.state().scripted.empty();
		if (!still || !input::has(pressed, input::Action::Menu)) {
			return false;
		}
		sounds_.push_back(kOpenSound);
		FieldMenu opened{fieldEntries(!game.wild().party.empty(), game.scripts().dexGiven)};
		const auto at = std::ranges::find(opened.entries, last_);
		opened.cursor = at == opened.entries.end() ? 0 : static_cast<std::uint8_t>(at - opened.entries.begin());
		open_ = std::move(opened);
		return true;
	}
	const std::uint8_t before = open_->cursor;
	const bool exit = input::has(pressed, input::Action::Confirm) && open_->cursor < open_->entries.size() &&
					  open_->entries[open_->cursor] == FieldEntry::Exit;
	auto chosen = stepFieldMenu(*open_, pressed);
	if (chosen || exit) {
		sounds_.push_back(kChoiceSound);
	} else if (open_->cursor != before) {
		sounds_.push_back(kCursorSound);
	}
	if (chosen) {
		last_ = *chosen;
		if (*chosen == FieldEntry::Pokemon) {
			partyCursor_ = 0;
			partyFrames_ = 0;
		} else if (*chosen == FieldEntry::Bag) {
			pockets_ = openPocketScreen(pocketMemory_, bag_);
		} else if (*chosen == FieldEntry::Pokedex) {
			auto opened = openDexScreen(dexArt_, game.wild().dexSeen, game.wild().dexCaught, game.scripts().section7Mark == 1);
			if (opened) {
				dex_ = std::move(*opened);
			} else {
				dexError_ = opened.error();
			}
		} else if (*chosen == FieldEntry::Player) {
			auto card = sim::card::build(game.liveSave(), dexArt_.regional);
			if (card) {
				card_ = openCardScreen(*card);
				sounds_.push_back(kCardOpenSound);
			} else {
				cardError_ = card.error();
			}
		} else if (*chosen == FieldEntry::Options) {
			options_ = openOptionsScreen(game.scripts().options);
		} else if (*chosen == FieldEntry::Save) {
			saveChosen_ = true;
			open_->closed = true;
		} else {
			open_->notice = true;
		}
	}
	if (open_->closed) {
		open_.reset();
	}
	return true;
}

rom::Result<FieldMenus> FieldMenus::create(const fs::Tree &tree, std::vector<std::uint16_t> playerName,
										   const sim::battle::Data *data) {
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	auto menu = font ? readMenuArt(tree) : std::unexpected(font.error());
	auto list = menu ? readMenuArt(tree, MenuStyle::List) : std::unexpected(menu.error());
	auto board = list ? readBoardArt(tree) : std::unexpected(list.error());
	auto text = board ? readMessageArt(tree) : std::unexpected(board.error());
	auto banks = text ? tree.archive("msgdata/pl_msg.narc") : std::unexpected(text.error());
	auto bankFile = banks ? banks->member(kYesNoBank) : std::unexpected(banks.error());
	auto bank = bankFile ? formats::readBank(*bankFile, font->glyphs.size()) : std::unexpected(bankFile.error());
	if (!bank) {
		return std::unexpected(rom::Error{"the field's menus: " + bank.error().message});
	}
	if (bank->size() <= std::max(kNoEntry, kFloorTitleEntry)) {
		return std::unexpected(rom::Error{"the field's menus: bank " + std::to_string(kYesNoBank) + " has no YES/NO words"});
	}
	auto entriesFile = banks->member(kFieldMenuBank);
	auto entries = entriesFile ? formats::readBank(*entriesFile, font->glyphs.size()) : std::unexpected(entriesFile.error());
	if (!entries || entries->size() <= static_cast<std::size_t>(FieldEntry::Retire)) {
		return std::unexpected(rom::Error{"the field menu's words, bank " + std::to_string(kFieldMenuBank) + ": " +
										  (entries ? "too few entries" : entries.error().message)});
	}
	auto pocketArt = readPocketArt(tree);
	if (!pocketArt) {
		return std::unexpected(pocketArt.error());
	}
	auto party = readPartyArt(tree);
	auto speciesFile = party ? banks->member(412) : std::unexpected(party.error());
	auto species = speciesFile ? formats::readBank(*speciesFile, font->glyphs.size()) : std::unexpected(speciesFile.error());
	if (!species) {
		return std::unexpected(rom::Error{"the party screen: " + species.error().message});
	}
	auto infoFile = banks->member(kSaveInfoBank);
	auto info = infoFile ? formats::readBank(*infoFile, font->glyphs.size()) : std::unexpected(infoFile.error());
	auto moneyFile = banks->member(kMoneyBoxBank);
	auto money = moneyFile ? formats::readBank(*moneyFile, font->glyphs.size()) : std::unexpected(moneyFile.error());
	if (!money) {
		return std::unexpected(rom::Error{"the money box: " + money.error().message});
	}
	auto placeFile = banks->member(kPlaceBank);
	auto placeNames = placeFile ? formats::readBank(*placeFile, font->glyphs.size()) : std::unexpected(placeFile.error());
	auto places = placesOfZones(tree);
	if (!info || !placeNames || !places) {
		return std::unexpected(rom::Error{"the save window: " + (!info ? info.error() : !placeNames ? placeNames.error()
																							   : places.error()).message});
	}
	FieldMenus out(tree, std::move(*font), std::move(*menu), std::move(*list), std::move(*board), std::move(*text),
				   charactersOf((*bank)[kYesEntry]), charactersOf((*bank)[kNoEntry]), std::move(*entries),
				   std::move(playerName), std::move(*party), std::move(*species), std::move(*pocketArt), data);
	auto movesFile = banks->member(kMoveNameBank);
	auto moves = movesFile ? formats::readBank(*movesFile, out.font_.glyphs.size()) : std::unexpected(movesFile.error());
	if (!moves) {
		return std::unexpected(rom::Error{"the moves' names, bank " + std::to_string(kMoveNameBank) + ": " + moves.error().message});
	}
	out.moveNames_ = std::move(*moves);
	out.floorTitle_ = charactersOf((*bank)[kFloorTitleEntry]);
	auto dexArt = readDexArt(tree);
	auto dexPage = dexArt ? readDexEntryArt(tree) : std::unexpected(dexArt.error());
	auto areaArt = dexPage ? readDexAreaArt(tree, *dexPage) : std::unexpected(dexPage.error());
	if (!areaArt) {
		return std::unexpected(rom::Error{"the Pokédex's screen: " + areaArt.error().message});
	}
	auto cardArt = readCardArt(tree);
	if (!cardArt) {
		return std::unexpected(rom::Error{"the trainer card: " + cardArt.error().message});
	}
	out.cardArt_ = std::move(*cardArt);
	auto optionsArt = readOptionsArt(tree);
	if (!optionsArt) {
		return std::unexpected(rom::Error{"the options screen: " + optionsArt.error().message});
	}
	out.optionsArt_ = std::move(*optionsArt);
	auto namingArt = readNamingArt(tree);
	if (!namingArt) {
		return std::unexpected(rom::Error{"the naming screen: " + namingArt.error().message});
	}
	out.namingArt_ = std::move(*namingArt);
	auto phraseArt = readPhraseArt(tree);
	if (!phraseArt) {
		return std::unexpected(rom::Error{"the phrase screen: " + phraseArt.error().message});
	}
	out.phraseArt_ = std::move(*phraseArt);
	out.dexArt_ = std::move(*dexArt);
	out.dexPage_ = std::move(*dexPage);
	out.dexAreaArt_ = std::move(*areaArt);
	out.saveInfoBank_ = std::move(*info);
	out.moneyBank_ = std::move(*money);
	out.placeNames_ = std::move(*placeNames);
	out.places_ = std::move(*places);
	auto mapData = readTownMapData(tree);
	auto mapArt = mapData ? readTownMapArt(tree) : std::unexpected(mapData.error());
	auto mapFile = mapArt ? banks->member(kTownMapBank) : std::unexpected(mapArt.error());
	auto mapBank = mapFile ? formats::readBank(*mapFile, out.font_.glyphs.size()) : std::unexpected(mapFile.error());
	if (!mapBank || mapBank->empty()) {
		return std::unexpected(rom::Error{"the town map: " + (mapBank ? std::string("bank 615 is empty") : mapBank.error().message)});
	}
	out.mapData_ = std::move(*mapData);
	out.mapArt_ = std::move(*mapArt);
	out.flyQuestion_ = charactersOf((*mapBank)[0]);
	return out;
}

rom::Result<void> FieldMenus::openHatch(const Game &game) {
	const auto slot = sim::eggs::ready(game.wild().party);
	if (!slot) {
		return std::unexpected(rom::Error{"428's scene: no egg in the party is ready"});
	}
	if (!hatchArt_) {
		auto art = readHatchArt(tree_->image(), *tree_);
		if (!art) {
			return std::unexpected(rom::Error{"428's scene: " + art.error().message});
		}
		hatchArt_ = std::move(*art);
	}
	hatchSpecies_ = game.wild().party[*slot].species;
	auto banks = tree_->archive("msgdata/pl_msg.narc");
	auto file = banks ? banks->member(kHatchBank) : std::unexpected(banks.error());
	auto bank = file ? formats::readBank(*file, font_.glyphs.size()) : std::unexpected(file.error());
	if (!bank || bank->size() < kHatchEntries.size()) {
		const std::string why = bank ? std::string("too short") : bank.error().message;
		return std::unexpected(rom::Error{"428's scene, bank 357: " + why});
	}
	std::array<formats::Message, kHatchEntries.size()> entries;
	for (std::size_t i = 0; i < entries.size(); ++i) {
		entries[i] = (*bank)[kHatchEntries[i]];
	}
	// Species drawn from other archives have no still sprite yet (O41): the scene shows no Pokémon for them.
	auto sprite = assets::pokemonSprite(*tree_, {hatchSpecies_});
	hatchSprite_ = sprite ? std::optional(std::move(*sprite)) : std::nullopt;
	std::vector<std::uint16_t> name =
		hatchSpecies_ < species_.size() ? charactersOf(species_[hatchSpecies_]) : std::vector<std::uint16_t>{};
	hatch_.emplace(std::move(entries), std::move(name), letterFrames_);
	return {};
}

rom::Result<void> FieldMenus::openFame(const Game &game) {
	if (!fameArt_) {
		auto art = readFameArt(*tree_);
		if (!art) {
			return std::unexpected(rom::Error{"176's Hall of Fame: " + art.error().message});
		}
		fameArt_ = std::move(*art);
	}
	auto banks = tree_->archive("msgdata/pl_msg.narc");
	auto file = banks ? banks->member(kFameBank) : std::unexpected(banks.error());
	auto bank = file ? formats::readBank(*file, font_.glyphs.size()) : std::unexpected(file.error());
	if (!bank || bank->size() < kFameEntries) {
		const std::string why = bank ? std::string("too short") : bank.error().message;
		return std::unexpected(rom::Error{"176's Hall of Fame, bank 351: " + why});
	}
	std::array<formats::Message, kFameEntries> entries;
	std::copy_n(bank->begin(), entries.size(), entries.begin());
	// The player's picture: trainer class 0, or 1 for a girl (field-menus.md, The Hall of Fame).
	const std::uint8_t girl = game.scripts().gender;
	auto trainer = trainerFront(*tree_, girl);
	fameTrainer_ = trainer ? std::optional(std::move(*trainer)) : std::nullopt;
	std::vector<std::uint16_t> name;
	for (const std::uint16_t code : game.playerName()) {
		if (code == script::kNameEnd) {
			break;
		}
		name.push_back(code);
	}
	// The party's members that are not eggs, each with what the engine knows of where it was met (O183): another
	// trainer's (entry 7), or a catch's place (entry 5); no line for an egg's hatching.
	constexpr std::uint8_t kMetAt = 5, kTraded = 7, kNeither = 2;
	const sim::wild::State &wild = game.wild();
	std::vector<FameMember> members;
	fameSprites_.clear();
	for (std::size_t n = 0; n < wild.party.size(); ++n) {
		const sim::battle::Battler &b = wild.party[n];
		if (b.egg) {
			continue;
		}
		FameMember m;
		m.species = b.species;
		m.level = b.level;
		m.speciesName = b.species < species_.size() ? charactersOf(species_[b.species]) : std::vector<std::uint16_t>{};
		m.nickname = m.speciesName;
		if (b.nickname[0] != 0) {
			m.nickname.clear();
			for (const std::uint16_t code : b.nickname) {
				if (code == script::kNameEnd) {
					break;
				}
				m.nickname.push_back(code);
			}
		}
		const std::optional<bool> female = n < members_.size() && members_[n] ? members_[n]->female : std::nullopt;
		m.gender = female ? static_cast<std::uint8_t>(*female) : kNeither;
		const auto caught = std::ranges::find(wild.caught, b.personality, &sim::wild::Catch::personality);
		if (b.trainerId != wild.trainerId) {
			m.origin = kTraded;
		} else if (caught != wild.caught.end() && !caught->eggPlace && caught->place < placeNames_.size()) {
			m.origin = kMetAt;
			m.place = charactersOf(placeNames_[caught->place]);
		}
		members.push_back(std::move(m));
		// Species drawn from other archives have no still sprite yet (O41): the scene shows none for them.
		auto sprite = assets::pokemonSprite(*tree_, {b.species, false, female.value_or(false)});
		fameSprites_.push_back(sprite ? std::optional(std::move(*sprite)) : std::nullopt);
	}
	constexpr std::uint32_t kShownId = 0xFFFF;  // the line shows the id's low half
	const sim::wild::PlayTime &time = wild.playTime;
	FameTrainer player{name, static_cast<std::uint16_t>(wild.trainerId & kShownId), time.hours, time.minutes};
	fame_.emplace(std::move(entries), std::move(members), std::move(name), std::move(player));
	return {};
}

rom::Result<render::Picture> FieldMenus::scriptMenuOf(const script::Menu &menu, const MessageBuffers &buffers) {
	auto bank = menuBanks_.find(menu.bank);
	if (bank == menuBanks_.end()) {
		auto banks = tree_->archive("msgdata/pl_msg.narc");
		auto file = banks ? banks->member(menu.bank) : std::unexpected(banks.error());
		auto read = file ? formats::readBank(*file, font_.glyphs.size()) : std::unexpected(file.error());
		if (!read) {
			return std::unexpected(rom::Error{"the menu's bank " + std::to_string(menu.bank) + ": " + read.error().message});
		}
		bank = menuBanks_.emplace(menu.bank, std::move(*read)).first;
	}
	std::vector<std::vector<std::uint16_t>> texts;
	for (const script::MenuOption &option : menu.options) {
		if (option.entry >= bank->second.size()) {
			return std::unexpected(rom::Error{"the menu's option " + std::to_string(option.entry) + " is past bank " +
											  std::to_string(menu.bank)});
		}
		texts.push_back(lettersWithBuffers(bank->second[option.entry], buffers));
	}
	return scriptMenuPicture(menu_, font_, texts, {menu.columns, menu.cursor, menu.list, listTop_});
}

bool FieldMenus::boardShown(const script::ScriptState &scripts, const MessageBox &box) {
	return scripts.board.has_value() && box.shown.has_value();
}

rom::Result<render::Picture> FieldMenus::boardOf(const script::Board &board, const MessageBox &box) {
	const script::Message &m = *box.shown;
	auto banks = tree_->archive("msgdata/pl_msg.narc");
	auto file = banks ? banks->member(m.bank) : std::unexpected(banks.error());
	auto bank = file ? formats::readBank(*file, font_.glyphs.size()) : std::unexpected(file.error());
	if (!bank || m.index >= bank->size()) {
		return std::unexpected(rom::Error{"the board's message " + std::to_string(m.index) + " of bank " +
										  std::to_string(m.bank) + ": " + (bank ? "past the bank" : bank.error().message)});
	}
	const render::Picture text = messagePicture((*bank)[m.index], box.page, font_, text_, box.buffers);
	std::optional<formats::g2d::Tiles> picture;
	if (board.style < 2) {
		auto tiles = readBoardPicture(*tree_, board.style, board.picture);
		if (!tiles) {
			return std::unexpected(tiles.error());
		}
		picture = std::move(*tiles);
	}
	return boardPicture(board_, picture ? &*picture : nullptr, board.style, text, text_);
}

rom::Result<DexEntry> FieldMenus::dexEntryOf(const DexScreen &screen) const {
	const sim::dex::Entry &shown = screen.listing.entries.at(screen.listing.rows.at(screen.cursor).value());
	std::array<std::uint8_t, 2> types{};
	if (data_ != nullptr && shown.species < data_->species.size()) {
		types = data_->species[shown.species].types;
	} else {
		auto personal = tree_->archive("poketool/personal/pl_personal.narc");
		auto items = personal ? tree_->archive("itemtool/itemdata/pl_item_data.narc") : std::unexpected(personal.error());
		auto bytes = items ? personal->member(shown.species) : std::unexpected(items.error());
		auto record = bytes ? formats::readSpecies(*bytes, items->size()) : std::unexpected(bytes.error());
		if (!record) {
			return std::unexpected(rom::Error{"the Pokédex's entry page: " + record.error().message});
		}
		types = record->types;
	}
	// Play keeps no whole Pokédex record, so the text is the game's own language's and Giratina's first form (O78).
	auto banks = sim::dex::entryText(formats::dex::Record(), 2);
	if (!banks) {
		return std::unexpected(banks.error());
	}
	return readDexEntry(*tree_, dexArt_, shown.species, dexRowNumber(dexArt_, screen, screen.cursor), shown.caught,
						screen.national, types, *banks);
}

const formats::Image *FieldMenus::dexSprite(std::uint16_t species) {
	if (species == 0) {
		return nullptr;
	}
	auto [at, added] = dexSprites_.try_emplace(species);
	if (added) {
		// A species the sprite reader refuses (O41) shows no picture rather than failing the screen.
		auto sprite = assets::pokemonSprite(*tree_, {species});
		if (sprite) {
			at->second = std::move(sprite->picture);
		}
	}
	return at->second ? &*at->second : nullptr;
}

rom::Result<void> FieldMenus::keep(render::Renderer &renderer, std::shared_ptr<const render::Texture> &texture,
								   const render::Picture &picture) {
	auto made = renderer.makeTexture(picture, {render::Filter::Nearest, true});
	if (!made) {
		return std::unexpected(rom::Error{"a field menu's picture: " + made.error().message});
	}
	if (texture) {
		leaving_.push_back(std::move(texture));
	}
	texture = std::make_shared<const render::Texture>(std::move(*made));
	return {};
}

SaveInfo FieldMenus::saveInfoOf(const Game &game) const {
	SaveInfo info;
	const std::uint16_t zone = game.state().zone;
	if (zone < places_.size() && places_[zone] < placeNames_.size()) {
		info.place = charactersOf(placeNames_[places_[zone]]);
	}
	info.player = playerName_;
	info.badges = static_cast<std::uint8_t>(std::popcount(game.wild().badges));
	if (const formats::Save *saved = game.startSave()) {
		info.hours = saved->playHours;
		info.minutes = saved->playMinutes;
	}
	return info;
}

rom::Result<std::span<const PlayDrawing::Overlay>> FieldMenus::overlays(render::Renderer &renderer,
																		const script::ScriptState &scripts,
																		const MessageBox &box, std::uint8_t white, std::uint8_t black) {
	overlays_.clear();
	const std::optional<TownMapCover> cover = townMap_ ? std::optional(townMapCover(*townMap_)) : std::nullopt;
	if (cover && cover->map) {
		const TownMap &m = *townMap_;
		const std::tuple<std::uint8_t, std::uint8_t, std::optional<std::uint8_t>, bool, std::size_t> key{
			m.x, m.z, m.selected, townMapFlash(m), townMapCursorCell(m)};
		if (mapDrawn_ != key || !mapTexture_) {
			std::vector<std::uint16_t> name;
			const std::uint16_t zone = townMapZone(mapData_, m.x, m.z);
			if (townMapBlock(mapData_, m) != nullptr && zone < places_.size() && places_[zone] < placeNames_.size()) {
				name = charactersOf(placeNames_[places_[zone]]);
			}
			if (auto kept = keep(renderer, mapTexture_, townMapPicture(mapArt_, m, mapData_, font_, flyQuestion_, name));
				!kept) {
				return std::unexpected(kept.error());
			}
			mapDrawn_ = key;
		}
		overlays_.push_back({{0, 0}, {256, 192}, mapTexture_.get()});
		if (cover->radius) {
			if (irisDrawn_ != cover->radius || !irisTexture_) {
				if (auto kept = keep(renderer, irisTexture_, townMapIris(*cover->radius)); !kept) {
					return std::unexpected(kept.error());
				}
				irisDrawn_ = cover->radius;
			}
			overlays_.push_back({{0, 0}, {256, 192}, irisTexture_.get()});
		}
		return std::span<const PlayDrawing::Overlay>(overlays_);
	}
	if (auto under = menuOverlays(renderer, scripts, box); !under) {
		return std::unexpected(under.error());
	}
	if (cover && cover->dark > 0) {
		if (coverDrawn_ != cover->dark || !coverTexture_) {
			if (auto kept = keep(renderer, coverTexture_, fadePicture(false, cover->dark)); !kept) {
				return std::unexpected(kept.error());
			}
			coverDrawn_ = cover->dark;
		}
		overlays_.push_back({{0, 0}, {256, 192}, coverTexture_.get()});
	}
	if (white > 0) {
		if (whiteDrawn_ != white || !whiteTexture_) {
			if (auto kept = keep(renderer, whiteTexture_, fadePicture(true, white)); !kept) {
				return std::unexpected(kept.error());
			}
			whiteDrawn_ = white;
		}
		overlays_.push_back({{0, 0}, {256, 192}, whiteTexture_.get()});
	}
	if (black > 0) {
		if (blackDrawn_ != black || !blackTexture_) {
			if (auto kept = keep(renderer, blackTexture_, fadePicture(false, black)); !kept) {
				return std::unexpected(kept.error());
			}
			blackDrawn_ = black;
		}
		overlays_.push_back({{0, 0}, {256, 192}, blackTexture_.get()});
	}
	return std::span<const PlayDrawing::Overlay>(overlays_);
}

rom::Result<void> FieldMenus::menuOverlays(render::Renderer &renderer, const script::ScriptState &scripts,
										   const MessageBox &box) {
	if (dexError_) {
		return std::unexpected(*std::exchange(dexError_, std::nullopt));
	}
	if (cardError_) {
		return std::unexpected(*std::exchange(cardError_, std::nullopt));
	}
	if (autographError_) {
		return std::unexpected(*std::exchange(autographError_, std::nullopt));
	}
	if (hatchError_) {
		return std::unexpected(*std::exchange(hatchError_, std::nullopt));
	}
	if (fameError_) {
		return std::unexpected(*std::exchange(fameError_, std::nullopt));
	}
	if ((fame_ && fameArt_) || fameEnded_) {
		// The scene changes most frames: drawn each one. After it, black.
		FameLook look{fameArt_ ? &*fameArt_ : nullptr, {}, fameTrainer_ ? &*fameTrainer_ : nullptr, &font_};
		for (const auto &sprite : fameSprites_) {
			look.pokemon.push_back(sprite ? &sprite->picture : nullptr);
		}
		if (auto kept = keep(renderer, fameTexture_, fame_ ? famePicture(look, *fame_) : blackScreen()); !kept) {
			return std::unexpected(kept.error());
		}
		overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, fameTexture_.get()});
		return {};
	}
	if (hatch_ && hatchArt_) {
		// Its picture changes most frames: drawn each one.
		const HatchLook look{&*hatchArt_, hatchSprite_ ? &*hatchSprite_ : nullptr, &font_, &text_, &menu_};
		if (auto kept = keep(renderer, hatchTexture_, hatchPicture(look, *hatch_)); !kept) {
			return std::unexpected(kept.error());
		}
		overlays_.push_back({{0, 0}, {kScreenWidth, kScreenHeight}, hatchTexture_.get()});
		return {};
	}
	if (autograph_ && autographArt_) {
		if (autographDrawn_ != autograph_ || !autographTexture_) {
			render::Picture shown = autographBottom(*autographArt_, *autograph_);
			drawAutographPen(shown, *autographArt_, *autograph_);
			if (auto kept = keep(renderer, autographTexture_, shown); !kept) {
				return std::unexpected(kept.error());
			}
			autographDrawn_ = autograph_;
		}
		overlays_.push_back({{0, 0}, {256, 192}, autographTexture_.get()});
		return {};
	}
	if (phrase_) {
		if (phraseDrawn_ != phrase_->view || !phraseTexture_) {
			if (auto kept = keep(renderer, phraseTexture_, phraseTop(phraseArt_, phrase_->view)); !kept) {
				return std::unexpected(kept.error());
			}
			phraseDrawn_ = phrase_->view;
		}
		overlays_.push_back({{0, 0}, {256, 192}, phraseTexture_.get()});
		return {};
	}
	if (naming_ || namingClosing_) {
		const NamingScreen &screen = naming_ ? *naming_ : *namingClosing_;
		const std::uint8_t in = namingFadeIn(namingFrames_);
		const NamingFadeOut levels = naming_ ? NamingFadeOut{in, in} : namingFadeOut(closingFrames_);
		if (!namingDrawn_ || *namingDrawn_ != std::tuple(screen, levels) || !namingTexture_) {
			if (auto kept = keep(renderer, namingTexture_, namingShown(screen, levels)); !kept) {
				return std::unexpected(kept.error());
			}
			namingDrawn_ = std::tuple(screen, levels);
		}
		overlays_.push_back({{0, 0}, {256, 192}, namingTexture_.get()});
		return {};
	}
	if (options_) {
		if (optionsDrawn_ != options_ || !optionsTexture_) {
			if (auto kept = keep(renderer, optionsTexture_, optionsPicture(optionsArt_, *options_)); !kept) {
				return std::unexpected(kept.error());
			}
			optionsDrawn_ = options_;
		}
		overlays_.push_back({{0, 0}, {256, 192}, optionsTexture_.get()});
		return {};
	}
	if (card_) {
		const CardShown key{card_->back, cardFlipScale(card_->flip), card_->colon, card_->card.hours,
							card_->card.minutes, card_->showCase, card_->lid, card_->frames};
		if (cardDrawn_ != key || !cardTexture_) {
			if (auto kept = keep(renderer, cardTexture_,
								   card_->showCase ? badgeCasePicture(cardArt_, *card_) : cardPicture(cardArt_, *card_)); !kept) {
				return std::unexpected(kept.error());
			}
			cardDrawn_ = key;
		}
		overlays_.push_back({{0, 0}, {256, 192}, cardTexture_.get()});
		return {};
	}
	if (dex_) {
		const DexShown key{dex_->cursor, dex_->entry, dex_->area, dexArea_ ? dexArea_->blend : std::uint8_t{0},
						   dexArea_ && dexArea_->lit, dexArea_ && dexArea_->marked};
		if (dexDrawn_ != key || !dexTexture_) {
			const auto &rows = dex_->listing.rows;
			const std::uint16_t species = dex_->cursor < rows.size() && rows[dex_->cursor]
											  ? dex_->listing.entries.at(*rows[dex_->cursor]).species
											  : 0;
			const formats::Image *sheet = dexSprite(species);
			const render::Picture picture =
				dexArea_ && dexEntry_ ? dexAreaPicture(dexArt_, dexPage_, dexAreaArt_, *dexArea_, sheet)
				: dexEntry_			  ? dexEntryPicture(dexArt_, dexPage_, *dexEntry_, sheet)
									  : dexListPicture(dexArt_, *dex_, sheet);
			if (auto kept = keep(renderer, dexTexture_, picture); !kept) {
				return std::unexpected(kept.error());
			}
			dexDrawn_ = key;
		}
		overlays_.push_back({{0, 0}, {256, 192}, dexTexture_.get()});
		return {};
	}
	if (pockets_ && !give_ && !medicine_) {
		const std::optional<std::uint16_t> item = shownItem(bag_, *pockets_);
		auto icon = itemIcons_.find(item);
		if (icon == itemIcons_.end()) {
			auto read = readItemIcon(*tree_, pocketArt_, item);
			icon = itemIcons_.emplace(item, read ? std::optional<ItemIcon>(std::move(*read)) : std::nullopt).first;
		}
		if (!pocketsDrawn_ || std::get<0>(*pocketsDrawn_) != pockets_->at || std::get<1>(*pocketsDrawn_) != bag_ ||
			std::get<2>(*pocketsDrawn_) != itemMenu_ || std::get<3>(*pocketsDrawn_) != bagMessage_.has_value() ||
			std::get<4>(*pocketsDrawn_) != trash_ || !pocketTexture_) {
			const bool menu = (itemMenu_ || trash_) && itemMenuArt_, message = bagMessage_ && itemMenuArt_;
			render::Picture picture = pocketPicture(pocketArt_, bag_, *pockets_, icon->second ? &*icon->second : nullptr,
													false, menu || message);
			const auto pocket = static_cast<formats::Pocket>(pockets_->at.pocket);
			if (message) {
				drawBagMessage(picture, *itemMenuArt_, pocketArt_.font, bagMessage_->message, pocket, playerName_,
							   bagMessage_->item);
			} else if (menu) {
				if (itemMenu_ && itemMenu_->item < pocketArt_.names.size()) {
					drawItemMenu(picture, *itemMenuArt_, pocketArt_.font, *itemMenu_, pocket,
								 characters(pocketArt_.names[itemMenu_->item]));
				}
				if (trash_) {  // over the item menu while it opens
					drawTrash(picture, *itemMenuArt_, pocketArt_.font, *trash_, pocket);
				}
			}
			if (auto kept = keep(renderer, pocketTexture_, picture); !kept) {
				return std::unexpected(kept.error());
			}
			pocketsDrawn_ = {pockets_->at, bag_, itemMenu_, bagMessage_.has_value(), trash_};
		}
		overlays_.push_back({{0, 0}, {256, 192}, pocketTexture_.get()});
		return {};
	}
	if (partyCursor_) {
		std::array<const PartyIcon *, 6> icons{};
		std::array<std::uint8_t, 6> frames{};
		for (std::size_t n = 0; n < members_.size() && n < 6; ++n) {
			if (!members_[n]) {
				continue;
			}
			icons[n] = iconOf(members_[n]->species);
			frames[n] = partyIconFrame(*members_[n], partyFrames_);
		}
		std::vector<std::optional<PartyMemberShown>> shown = members_;
		if (medicine_ && medicine_->member < shown.size() && shown[medicine_->member]) {
			shown[medicine_->member]->hp = medicineHpShown(*medicine_);
		}
		if (!partyDrawn_ || std::get<0>(*partyDrawn_) != *partyCursor_ || std::get<1>(*partyDrawn_) != shown ||
			std::get<2>(*partyDrawn_) != frames || std::get<3>(*partyDrawn_) != give_ ||
			std::get<4>(*partyDrawn_) != medicine_ || !partyTexture_) {
			const std::vector<std::uint16_t> *prompt = give_ && giveArt_			   ? &giveArt_->prompt
													   : medicine_ && medicineArt_ ? &medicineArt_->prompt
																				   : nullptr;
			const bool picked = (give_ && give_->stage != GiveStage::Choosing) ||
								(medicine_ && medicine_->stage != MedicineStage::Choosing);
			render::Picture picture = partyPicture(partyArt_, shown, *partyCursor_, icons, frames, prompt, picked);
			if (give_ && giveArt_ && itemMenuArt_) {
				drawGive(picture, *giveArt_, *itemMenuArt_, partyArt_.font, partyArt_.box, *give_);
			}
			if (medicine_ && medicineArt_) {
				drawMedicine(picture, *medicineArt_, partyArt_.font, partyArt_.box, *medicine_);
			}
			if (auto kept = keep(renderer, partyTexture_, picture); !kept) {
				return std::unexpected(kept.error());
			}
			partyDrawn_ = {*partyCursor_, shown, frames, give_, medicine_};
		}
		overlays_.push_back({{0, 0}, {256, 192}, partyTexture_.get()});
		if (memberMenu_) {
			std::vector<std::vector<std::uint16_t>> rows;
			for (const auto &[use, move] : memberMenu_->uses) {
				rows.push_back(move < moveNames_.size() ? charactersOf(moveNames_[move]) : std::vector<std::uint16_t>{});
			}
			rows.push_back(partyArt_.cancel);
			if (memberDrawn_ != memberMenu_ || !memberTexture_) {
				if (auto kept = keep(renderer, memberTexture_, memberMenuPicture(list_, font_, rows, memberMenu_->cursor)); !kept) {
					return std::unexpected(kept.error());
				}
				memberDrawn_ = memberMenu_;
			}
			// The window's frame is a tile wider all round (menuWindow).
			const auto w = static_cast<float>((kMemberMenuColumns + 2) * 8), h = static_cast<float>((2 * rows.size() + 2) * 8);
			overlays_.push_back({{256 - w, 192 - h}, {w, h}, memberTexture_.get()});
		}
		return {};
	}
	if (boardShown(scripts, box)) {
		// The request and its frames do not change the picture.
		script::Board key = *scripts.board;
		key.request = 0;
		key.frames = 0;
		if (!boardDrawn_ || boardDrawn_->first != key || boardDrawn_->second != box || !boardTexture_) {
			auto picture = boardOf(key, box);
			if (!picture) {
				return std::unexpected(picture.error());
			}
			if (auto kept = keep(renderer, boardTexture_, *picture); !kept) {
				return std::unexpected(kept.error());
			}
			boardDrawn_ = {key, box};
		}
		overlays_.push_back({{static_cast<float>(kMessageBoxAt[0]), static_cast<float>(kMessageBoxAt[1])},
							 {static_cast<float>(kMessageBox.width), static_cast<float>(kMessageBox.height)},
							 boardTexture_.get()});
	}
	if (scripts.moneyBox && moneyShown_) {
		if (moneyDrawn_ != moneyShown_ || !moneyTexture_) {
			if (auto kept = keep(renderer, moneyTexture_, moneyBoxPicture(menu_, font_, moneyBank_, moneyShown_->second));
				!kept) {
				return std::unexpected(kept.error());
			}
			moneyDrawn_ = moneyShown_;
		}
		const auto [x, y, redraws] = moneyShown_->first;
		overlays_.push_back({{8.0f * static_cast<float>(x - 1), 8.0f * static_cast<float>(y - 1)},
							 {static_cast<float>(8 * (kMoneyBoxColumns + 2)), static_cast<float>(8 * (kMoneyBoxRows + 2))},
							 moneyTexture_.get()});
	}
	if (scripts.floorBox && floorShown_) {
		if (floorDrawn_ != floorShown_ || !floorTexture_) {
			if (auto kept = keep(renderer, floorTexture_, floorBoxPicture(menu_, font_, floorTitle_, floorShown_->second));
				!kept) {
				return std::unexpected(kept.error());
			}
			floorDrawn_ = floorShown_;
		}
		const script::FloorBox &floor = floorShown_->first;
		overlays_.push_back({{8.0f * static_cast<float>(floor.x - 1), 8.0f * static_cast<float>(floor.y - 1)},
							 {static_cast<float>(8 * (kFloorBoxColumns + 2)), static_cast<float>(8 * (kFloorBoxRows + 2))},
							 floorTexture_.get()});
	}
	if (scripts.saveInfo && saveShown_) {
		if (saveInfoDrawn_ != saveShown_ || !saveInfoTexture_) {
			if (auto kept = keep(renderer, saveInfoTexture_, saveInfoPicture(menu_, font_, saveInfoBank_, *saveShown_)); !kept) {
				return std::unexpected(kept.error());
			}
			saveInfoDrawn_ = saveShown_;
		}
		overlays_.push_back({{0, 0}, {static_cast<float>(8 * (kSaveInfoColumns + 2)), saveShown_->seen ? 96.0f : 80.0f},
							 saveInfoTexture_.get()});
	}
	if (scripts.choice) {
		if (yesNoDrawn_ != scripts.choice || !yesNo_) {
			if (auto kept = keep(renderer, yesNo_, yesNoPicture(menu_, font_, yes_, no_, *scripts.choice)); !kept) {
				return std::unexpected(kept.error());
			}
			yesNoDrawn_ = scripts.choice;
		}
		overlays_.push_back({{static_cast<float>(kYesNoAt[0]), static_cast<float>(kYesNoAt[1])}, {64, 48}, yesNo_.get()});
	}
	if (scripts.menu && scripts.menu->shown) {
		const script::Menu &menu = *scripts.menu;
		listTop_ = menu.list ? listTop(listTop_, menu.cursor) : 0;
		script::Menu key = menu;
		key.age = 0;
		if (!scriptMenuDrawn_ || *scriptMenuDrawn_ != std::tuple(key, listTop_, box.buffers) || !scriptMenu_) {
			auto picture = scriptMenuOf(menu, box.buffers);
			if (!picture) {
				return std::unexpected(picture.error());
			}
			scriptMenuExtent_ = picture->extent;
			scriptMenuAt_ = scriptMenuAt(menu.x, menu.y, menu.fromRight, menu.fromBottom, picture->extent);
			if (auto kept = keep(renderer, scriptMenu_, *picture); !kept) {
				return std::unexpected(kept.error());
			}
			scriptMenuDrawn_ = std::tuple(key, listTop_, box.buffers);
		}
		overlays_.push_back({{static_cast<float>(scriptMenuAt_[0]), static_cast<float>(scriptMenuAt_[1])},
							 {static_cast<float>(scriptMenuExtent_.width), static_cast<float>(scriptMenuExtent_.height)},
							 scriptMenu_.get()});
	} else {
		listTop_ = 0;
	}
	if (open_) {
		if (!menuDrawn_ || menuDrawn_->entries != open_->entries || menuDrawn_->cursor != open_->cursor || !menuTexture_) {
			std::vector<std::vector<std::uint16_t>> rows;
			for (const FieldEntry e : open_->entries) {
				rows.push_back(e == FieldEntry::Player ? playerName_ : charactersOf(entries_[static_cast<std::size_t>(e)]));
			}
			if (auto kept = keep(renderer, menuTexture_, fieldMenuPicture(list_, font_, rows, open_->cursor)); !kept) {
				return std::unexpected(kept.error());
			}
			menuDrawn_ = open_;
		}
		overlays_.push_back({{static_cast<float>(kFieldMenuAt[0]), static_cast<float>(kFieldMenuAt[1])},
							 {104, static_cast<float>(24 * open_->entries.size() + 16)}, menuTexture_.get()});
		if (open_->notice) {
			if (!noticeTexture_) {
				// Not the game's: our words, in its plain window over the message box's place.
				render::Picture notice = menuWindow(menu_, 30, 4);
				std::vector<std::uint16_t> words;
				for (const char c : std::string_view("NOT THERE YET")) {
					words.push_back(c == ' ' ? kSpace : static_cast<std::uint16_t>(kCapitalA + (c - 'A')));
				}
				write(notice, font_, menu_, words, 16, 16);
				if (auto kept = keep(renderer, noticeTexture_, notice); !kept) {
					return std::unexpected(kept.error());
				}
			}
			overlays_.push_back({{static_cast<float>(kMessageBoxAt[0]), static_cast<float>(kMessageBoxAt[1])},
								 {static_cast<float>(kMessageBox.width), static_cast<float>(kMessageBox.height)},
								 noticeTexture_.get()});
		}
	}
	if (scripts.fade) {
		const std::pair<bool, std::uint8_t> fade{scripts.fade->white, fadeLevel(*scripts.fade)};
		if (fade.second > 0) {
			if (fadeDrawn_ != fade || !fadeTexture_) {
				if (auto kept = keep(renderer, fadeTexture_, fadePicture(fade.first, fade.second)); !kept) {
					return std::unexpected(kept.error());
				}
				fadeDrawn_ = fade;
			}
			overlays_.push_back({{0, 0}, {256, 192}, fadeTexture_.get()});
		}
	}
	return {};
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

void FieldMenus::type(std::uint16_t code) {
	if (naming_ && namingFrames_ >= kNamingKeysFrom) {
		typeNaming(*naming_, code);
	}
}

const PartyIcon *FieldMenus::iconOf(std::uint16_t species) {
	auto icon = icons_.find(species);
	if (icon == icons_.end()) {
		// Eggs' and forms' icons are not read (O49): those members show none.
		auto read = readPartyIcon(*tree_, partyArt_, species);
		icon = icons_.emplace(species, read ? std::optional<PartyIcon>(std::move(*read)) : std::nullopt).first;
	}
	return icon->second ? &*icon->second : nullptr;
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

render::Picture FieldMenus::namingShown(const NamingScreen &screen, NamingFadeOut levels) {
	return namedMemberPicture(namingArt_, partyArt_, screen, namingBuffers_, iconOf(namingSpecies_), namingFemale_,
							  levels);
}

void FieldMenus::pictureEnded() {
	gone_ = std::exchange(leaving_, {});
}

void FieldMenus::forget() {
	yesNo_.reset();
	mapTexture_.reset();
	irisTexture_.reset();
	coverTexture_.reset();
	irisDrawn_.reset();
	coverDrawn_.reset();
	mapDrawn_.reset();
	memberTexture_.reset();
	memberDrawn_.reset();
	boardTexture_.reset();
	fadeTexture_.reset();
	fadeDrawn_.reset();
	whiteTexture_.reset();
	whiteDrawn_.reset();
	blackTexture_.reset();
	blackDrawn_.reset();
	menuTexture_.reset();
	noticeTexture_.reset();
	saveInfoTexture_.reset();
	saveInfoDrawn_.reset();
	moneyTexture_.reset();
	moneyDrawn_.reset();
	partyTexture_.reset();
	partyDrawn_.reset();
	pocketTexture_.reset();
	pocketsDrawn_.reset();
	dexTexture_.reset();
	dexDrawn_.reset();
	cardTexture_.reset();
	optionsTexture_.reset();
	namingTexture_.reset();
	namingDrawn_.reset();
	cardDrawn_.reset();
	menuDrawn_.reset();
	yesNoDrawn_.reset();
	scriptMenu_.reset();
	scriptMenuDrawn_.reset();
	boardDrawn_.reset();
	leaving_.clear();
	gone_.clear();
	overlays_.clear();
}

bool stepMenusInPlay(FieldMenus &menus, Game &game, const input::Actions &pressed, const input::Actions &held,
					 std::vector<std::string> &errors) {
	if (!menus.step(game, pressed, held)) {
		return false;
	}
	const auto failed = [&](const rom::Result<void> &r) {
		if (!r) {
			errors.push_back(r.error().message);
		}
	};
	if (const auto word = menus.takeOptions()) {
		game.setOptions(*word);
	}
	if (menus.takeFieldBack()) {
		failed(game.fieldStarted());  // the zone's level scripts of a field start (field-movement.md, Level scripts)
	}
	if (menus.takeSave()) {
		failed(game.startScript(kSaveScript, 0));
	}
	if (const auto picked = menus.takeUse()) {
		// The party menu's check, then the use on the frame of the A (field-movement.md, From the party menu).
		auto check = game.checkUse(picked->first);
		if (!check) {
			errors.push_back(check.error().message);
		} else if (*check == sim::UseCheck::Allowed && picked->first == sim::PartyUse::Fly) {
			failed(menus.flyFrom(game, picked->second));
		} else {
			menus.answerUse(*check);
			if (*check == sim::UseCheck::Allowed) {
				failed(game.use(picked->first, picked->second));
			}
		}
	}
	if (const auto pick = menus.takePartyPick()) {
		failed(game.choosePartyMember(*pick));
	}
	if (auto name = menus.takeName()) {
		failed(game.nameMember(std::move(*name)));
	}
	if (const auto phrase = menus.takePhrase()) {
		failed(game.closePhrase(*phrase));
	}
	if (const auto canvas = menus.takeAutograph()) {
		failed(game.closeAutograph(*canvas));
	}
	if (auto nickname = menus.takeHatch()) {
		failed(game.closeHatch(std::move(*nickname)));
	}
	if (const auto flight = menus.takeFly()) {
		failed(game.use(sim::PartyUse::Fly, flight->first, flight->second));
	}
	const auto item = menus.takeItemUse();
	if (item && std::ranges::contains(Game::kRepels, *item)) {
		const bool works = game.repelWorks();
		menus.answerRepel(!works);
		if (!works) {
			failed(game.useRepel(*item));
		}
	} else if (item && *item == Game::kEscapeRope) {
		// Its check as Dig's; allowed closes the bag and the field warps, else the refusal shows in the bag.
		auto check = game.checkUse(sim::PartyUse::EscapeRope);
		if (!check) {
			errors.push_back(check.error().message);
		} else {
			const std::optional<script::Message> refusal = Game::ropeRefusal(*check);
			menus.answerItemUse(!refusal, refusal ? std::optional(std::pair{refusal->bank, refusal->index}) : std::nullopt,
								true);
			if (!refusal) {
				failed(game.useRope());
			}
		}
	} else if (item && *item != kBicycle) {
		menus.answerItemUse(false);  // other items' uses are not done (pocket-screen.md, The item menu)
	} else if (item) {
		// The bag's USE on the Bicycle: its check, then its use or the refusal shown in the bag.
		auto check = game.checkBike();
		if (!check) {
			errors.push_back(check.error().message);
		} else {
			const std::optional<script::Message> refusal = Game::bikeRefusal(*check);
			menus.answerItemUse(*check == sim::BikeCheck::Allowed,
								refusal ? std::optional(std::pair{refusal->bank, refusal->index}) : std::nullopt);
			if (*check == sim::BikeCheck::Allowed) {
				failed(game.useBike());
			}
		}
	}
	if (const auto given = menus.takeGive()) {
		failed(game.giveItem(given->first, given->second));
	}
	if (const auto used = menus.takeMedicine()) {
		failed(game.useMedicine(used->first, used->second));
	}
	if (const auto used = menus.takeUsedUp()) {
		failed(game.throwAway(*used, 1));
	}
	if (const auto thrown = menus.takeTrash()) {
		failed(game.throwAway(thrown->first, thrown->second));
	}
	if (const auto registered = menus.takeRegister()) {
		game.setRegistered(*registered);
	}
	return true;
}

}  // namespace pt::apps
