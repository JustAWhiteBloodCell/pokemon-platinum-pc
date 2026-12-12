#include "apps/play.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <format>
#include <map>
#include <memory>
#include <numbers>
#include <numeric>
#include <set>

#include "apps/pt_zone_draw.h"
#include "assets/zone_people.h"
#include "formats/gamescript.h"
#include "formats/sound.h"
#include "formats/species.h"
#include "rom/bytes.h"
#include "script/looks.h"
#include "script/score.h"
#include "script/shop.h"
#include "sim/eggs.h"
#include "sim/mart.h"
#include "sim/medicine.h"
#include "sim/new_game.h"
#include "sim/options.h"
#include "sim/trade.h"

namespace pt::apps {

using rom::Error;
using rom::Result;

namespace {

std::uint8_t frameOf(std::uint16_t options) { return sim::options::fromWord(options).at(sim::options::Row::Frame); }

// A fresh press's letter comes this many frames after it; a turned page's first letter as many after the press, or one
// fewer at the fastest speed (options.md, Text speed).
constexpr std::uint8_t kSpedAfter = 3, kTurnWait = 3;

// Y, the registered item (re/field-movement.md, The bicycle): the Bicycle; flag 0x979 and zone 0x1ED, where Y does
// nothing; and the messages of bank 7 (nothing registered, getting off refused, someone with the player) and bank 213
// (the professor's "not now").
constexpr std::uint16_t kNothing = 0, kBicycle = 450, kItemOffFlag = 0x979, kNoItemZone = 0x1ED;
constexpr std::uint16_t kFieldItemBank = 7, kRegisterEntry = 99, kCantGetOffEntry = 56, kCompanionEntry = 111;
constexpr std::uint16_t kNotNowBank = 213, kNotNowEntry = 36;

std::array<float, 3> tileMiddle(std::int32_t x, std::int32_t z, float y = 0) {
	return {static_cast<float>(x) * 16 + 8, y, static_cast<float>(z) * 16 + 8};
}

}  // namespace

void printFrame(MessageBox &box, std::uint8_t each, bool held) {
	bool forced = false;
	if (box.sped) {
		if (*box.sped > 0) {
			forced = --*box.sped == 0;
		} else if (box.held) {
			forced = true;
		} else {
			box.sped.reset();
		}
	}
	box.wait = static_cast<std::uint8_t>(box.wait > 0 ? box.wait - 1 : 0);
	if (box.wait == 0 || forced) {
		do {
			const bool lineBreak = box.breaks[box.letters];
			++box.letters;
			box.wait = static_cast<std::uint8_t>(std::exchange(box.first, false) || lineBreak ? each - 1 : each);
		} while (box.wait == 0 && !box.printed());
	}
	box.held = held;
}

rom::Result<std::unique_ptr<Game>> Game::create(const rom::Image &image, const PlayOptions &options) {
	auto source = sim::romFieldSource(image);
	if (!source) {
		return std::unexpected(source.error());
	}
	auto world = std::make_unique<sim::FieldWorld>(std::move(*source));
	std::array<std::int32_t, 2> at{};
	if (options.at) {
		at = *options.at;
	} else {
		// The first warp is a door or an edge the game itself puts the player on.
		auto warp = world->warp(options.zone, 0);
		if (!warp) {
			return std::unexpected(Error{"zone " + std::to_string(options.zone) + " has no warp to start on; give a tile (--at X,Z)"});
		}
		at = {warp->x, warp->z};
	}
	if (auto permission = world->permission(options.zone, at[0], at[1]); !permission) {
		return std::unexpected(permission.error());
	} else if (*permission == sim::FieldWorld::none) {
		return std::unexpected(Error{"tile " + std::to_string(at[0]) + "," + std::to_string(at[1]) + " is off zone " +
									 std::to_string(options.zone) + "'s grid"});
	}
	auto game = std::make_unique<Game>(Made{}, std::move(world), options.rules, options.playerName, options.rivalName);
	sim::FieldState start;
	start.zone = options.zone;
	start.previousZone = options.previousZone;
	start.returnPoint = options.returnPoint;
	start.fastGear = options.fastGear;
	start.registered = options.registered;
	start.x = at[0];
	start.z = at[1];
	start.facing = options.facing;
	auto y = game->world_->height(options.zone, at[0], at[1], 0);
	if (!y) {
		return std::unexpected(y.error());
	}
	if (*y != sim::FieldWorld::noHeight) {
		start.y = static_cast<std::int32_t>(*y);
	}
	if (auto entered = game->world_->enter(start, options.scripts); !entered) {
		return std::unexpected(entered.error());
	}
	auto files = sim::scriptFiles(image);
	if (!files) {
		return std::unexpected(files.error());
	}
	game->files_ = std::move(*files);
	const fs::Tree tree(image);
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto banks = tree.archive("msgdata/pl_msg.narc");
	if (!fonts || !banks) {
		return std::unexpected(Error{"the message box: " + (fonts ? banks.error() : fonts.error()).message});
	}
	auto fontFile = fonts->member(0);
	if (!fontFile) {
		return std::unexpected(Error{"the font: " + fontFile.error().message});
	}
	auto font = formats::readFont(*fontFile);
	if (!font) {
		return std::unexpected(Error{"the font: " + font.error().message});
	}
	game->glyphs_ = font->glyphs.size();
	auto trainerKind = trainerKinds(tree);
	if (!trainerKind) {
		return std::unexpected(trainerKind.error());
	}
	game->trainerKind_ = std::move(*trainerKind);
	auto doors = doorModels(image);
	if (!doors) {
		return std::unexpected(doors.error());
	}
	game->doorModels_ = std::move(*doors);
	game->world_->useDoors(game->doorModels_);
	auto offsets = tree.member("poketool/trmsg/trtblofs.narc", 0);
	auto pairs = tree.member("poketool/trmsg/trtbl.narc", 0);
	if (!offsets || !pairs) {
		return std::unexpected(Error{"the trainers' lines: " + (offsets ? pairs.error() : offsets.error()).message});
	}
	game->trainerText_ = [offsets = std::move(*offsets), pairs = std::move(*pairs)](
							 std::uint16_t trainer, std::uint16_t kind) -> std::optional<std::uint16_t> {
		auto line = formats::trainerLine(offsets, pairs, trainer, kind);
		return line ? *line : std::nullopt;
	};
	game->banks_ = [banks = std::move(*banks)](std::uint16_t n) -> Result<rom::Bytes> {
		auto m = banks.member(n);
		if (!m) {
			return std::unexpected(Error{m.error().message});
		}
		return *m;
	};
	auto sounds = soundLengths(tree);
	if (!sounds) {
		return std::unexpected(sounds.error());
	}
	game->soundOf_ = std::move(sounds->sounds);
	constexpr std::size_t speciesCount = 493;  // species.md, Ids
	auto dex = tree.member("poketool/pl_pokezukan.narc", 0);
	auto regional = dex ? formats::readRegionalDex(*dex, speciesCount) : std::unexpected(dex.error());
	if (!regional) {
		return std::unexpected(Error{"the regional Pokédex: " + regional.error().message});
	}
	game->regionalDex_ = std::move(*regional);
	game->cryOf_ = std::move(sounds->cries);
	auto wild = sim::wild::readWorld(image);
	if (!wild) {
		return std::unexpected(Error{"wild encounters: " + wild.error().message});
	}
	game->wildWorld_ = std::make_unique<const sim::wild::World>(std::move(*wild));
	for (const formats::item::Item &item : game->wildWorld_->items) {
		game->prices_.push_back(item.price);
	}
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size()) {
		return std::unexpected(Error{"the marts' lists: the ARM9 code lies outside the ROM"});
	}
	const rom::Bytes code = image.bytes().subspan(arm9.romOffset, arm9.size);
	auto goods = sim::mart::readGoods(image);
	if (!goods) {
		return std::unexpected(Error{"the shops of goods: " + goods.error().message});
	}
	game->goods_ = std::move(*goods);
	for (std::uint16_t list = 0; list < formats::item::martListCount; ++list) {
		game->martLists_.push_back(script::shopItems(code, arm9.ramAddress, script::Shop{false, list}, 0));
	}
	auto points = script::scorePoints(code);
	if (!points) {
		return std::unexpected(Error{points.error().message});
	}
	game->scorePoints_ = std::move(*points);
	auto caps = script::recordCaps(code);
	if (!caps) {
		return std::unexpected(Error{caps.error().message});
	}
	game->recordCaps_ = std::move(*caps);
	auto prizes = script::prizes(code);
	if (!prizes) {
		return std::unexpected(Error{prizes.error().message});
	}
	game->prizes_ = std::move(*prizes);
	auto ribbons = script::ribbonFields(code);
	if (!ribbons) {
		return std::unexpected(Error{ribbons.error().message});
	}
	game->ribbonFields_ = std::move(*ribbons);
	auto tutorBytes = rom::codeAt(image, script::kTutorTable, script::kTutorRows * script::kTutorRowBytes);
	auto tutor = tutorBytes ? script::tutorMoves(*tutorBytes) : std::unexpected(script::Error{tutorBytes.error().message});
	if (!tutor) {
		return std::unexpected(Error{tutor.error().message});
	}
	game->tutorMoves_ = std::move(*tutor);
	auto looks = script::readLooks(code);
	if (!looks) {
		return std::unexpected(Error{looks.error().message});
	}
	game->looks_ = *looks;
	auto trades = formats::trade::readRecords(tree);
	if (!trades) {
		return std::unexpected(Error{"the in-game trades: " + trades.error().message});
	}
	game->trades_ = std::move(*trades);
	for (const formats::trade::Record &record : game->trades_) {
		game->tradeWanted_.push_back(record.wanted);
	}
	auto forms = sim::form::readRecords(image);
	if (!forms) {
		return std::unexpected(Error{"the forms' records: " + forms.error().message});
	}
	game->formRecords_ = std::move(*forms);
	for (std::uint8_t badges = 0; badges <= 8; ++badges) {
		game->badgeMarts_.push_back(script::shopItems(code, arm9.ramAddress, script::Shop{true, 0},
													  static_cast<std::uint8_t>((1u << badges) - 1)));
	}
	if (options.party.size() > 6) {
		return std::unexpected(Error{"a party of " + std::to_string(options.party.size()) + ": six at most"});
	}
	game->wild_.party = options.party;
	game->wild_.trainerId = options.trainerId;
	game->wild_.money = options.money;
	game->wild_.badges = options.badges;
	game->wild_.respawn = options.respawn;
	game->wild_.repel = options.repel;
	game->eggSteps_ = options.eggSteps;
	game->wild_.bag = options.bag;
	game->wild_.currentBox = options.currentBox;
	game->wild_.boxFilled = options.boxFilled;
	game->startSave_ = options.startSave;
	if (options.startSave) {
		game->goodsHeld_.store = options.startSave->store;
		game->goodsHeld_.seals = options.startSave->sealCounts;
		game->goodsHeld_.capsules = options.startSave->capsules;
		game->goodsHeld_.points = std::min(options.startSave->battlePoints, sim::mart::kMostPoints);
		game->phrase_ = SavedPhrase{options.startSave->phrase, options.startSave->greetingsUnlocked,
									options.startSave->trendyUnlocked};
	}
	game->date_ = options.date;
	game->wild_.dexCaught = options.dexCaught;
	game->wild_.dexSeen = options.dexSeen;
	game->wild_.playTime = options.playTime;
	game->saveFile_ = options.saveFile;
	game->wild_.field.state = options.fieldSeed;
	game->hour_ = options.hour;
	game->infected_ = options.infected;
	game->state_ = std::move(start);
	game->scripts_ = options.scripts;
	if (!game->scripts_.coins) {
		game->scripts_.coins = 0;  // a new game's (script-commands/600-699.md, Commands 678, 681, 680 and 640)
	}
	// The trendy words the phrase screen offers (script-commands/600-699.md, Commands 637 and 639).
	game->scripts_.trendyWords = game->phrase_.trendy;
	game->box_.frame = frameOf(options.scripts.options);
	if (auto loaded = game->reload(); !loaded) {
		return std::unexpected(loaded.error());
	}
	// The field starts; a game not loaded from a save enters its zone first, as a warp does. A load keeps the saved
	// people and runs no entry (field-movement.md, Level scripts).
	if (!game->startSave_) {
		if (auto entered = game->enterZone(game->state_, game->scripts_); !entered) {
			return std::unexpected(entered.error());
		}
	}
	if (auto started = game->startField(game->state_, game->scripts_); !started) {
		return std::unexpected(started.error());
	}
	return game;
}

namespace {

bool pageEnd(const formats::Token &t) {
	return t.kind == formats::Token::Kind::Layout && (t.code == formats::text::pageWait || t.code == formats::text::scrollWait);
}

}  // namespace

std::optional<render::Matrix> inverse(const render::Matrix &m) {
	std::array<std::array<double, 8>, 4> a{};
	for (std::size_t r = 0; r < 4; ++r) {
		for (std::size_t c = 0; c < 4; ++c) {
			a[r][c] = m[c * 4 + r];
		}
		a[r][4 + r] = 1;
	}
	for (std::size_t c = 0; c < 4; ++c) {
		std::size_t pivot = c;
		for (std::size_t r = c + 1; r < 4; ++r) {
			if (std::fabs(a[r][c]) > std::fabs(a[pivot][c])) {
				pivot = r;
			}
		}
		if (std::fabs(a[pivot][c]) < 1e-12) {
			return std::nullopt;
		}
		std::swap(a[c], a[pivot]);
		const double d = a[c][c];
		for (double &v : a[c]) {
			v /= d;
		}
		for (std::size_t r = 0; r < 4; ++r) {
			if (r != c) {
				const double f = a[r][c];
				for (std::size_t k = 0; k < 8; ++k) {
					a[r][k] -= f * a[c][k];
				}
			}
		}
	}
	render::Matrix out{};
	for (std::size_t r = 0; r < 4; ++r) {
		for (std::size_t c = 0; c < 4; ++c) {
			out[c * 4 + r] = static_cast<float>(a[r][4 + c]);
		}
	}
	return out;
}

rom::Result<MessageArt> readMessageArt(const fs::Tree &tree, std::uint8_t style) {
	if (style >= kFrameStyles) {
		return std::unexpected(Error{"frame style " + std::to_string(style) + " is past the " + std::to_string(kFrameStyles)});
	}
	const auto memberOf = [&](const char *archive, std::size_t n) -> Result<rom::Bytes> {
		auto a = tree.archive(archive);
		if (!a) {
			return std::unexpected(Error{std::string(archive) + ": " + a.error().message});
		}
		auto m = a->member(n);
		if (!m) {
			return std::unexpected(Error{std::string(archive) + " member " + std::to_string(n) + ": " + m.error().message});
		}
		return *m;
	};
	const auto colorsOf = [&](const char *archive, std::size_t n) -> Result<std::array<std::uint16_t, 16>> {
		auto bytes = memberOf(archive, n);
		auto palettes = bytes ? formats::g2d::readPalettes(*bytes) : std::unexpected(bytes.error());
		if (!palettes) {
			return std::unexpected(Error{std::string(archive) + " member " + std::to_string(n) + ": " + palettes.error().message});
		}
		if (palettes->colors.size() < 16) {
			return std::unexpected(Error{std::string(archive) + " member " + std::to_string(n) + ": fewer than 16 colours"});
		}
		std::array<std::uint16_t, 16> out{};
		std::copy_n(palettes->colors.begin(), 16, out.begin());
		return out;
	};
	MessageArt art;
	auto tiles = memberOf("graphic/pl_winframe.narc", style + 2u);
	auto frame = tiles ? formats::g2d::readTiles(*tiles) : std::unexpected(tiles.error());
	if (!frame) {
		return std::unexpected(Error{"the message frame's tiles: " + frame.error().message});
	}
	if (frame->count() < 18) {
		return std::unexpected(Error{"the message frame's tiles: " + std::to_string(frame->count()) + ", not 18"});
	}
	art.frame = std::move(*frame);
	auto frameColors = colorsOf("graphic/pl_winframe.narc", style + 25u);
	auto windowColors = colorsOf("graphic/pl_font.narc", 7);
	if (!frameColors || !windowColors) {
		return std::unexpected(!frameColors ? frameColors.error() : windowColors.error());
	}
	art.frameColors = *frameColors;
	art.windowColors = *windowColors;
	return art;
}

namespace {

std::array<std::uint8_t, 4> rgbaOf(std::uint16_t c) {
	const auto five = [&](int shift) { return static_cast<std::uint8_t>((c >> shift & 31) << 3 | (c >> shift & 31) >> 2); };
	return {five(0), five(5), five(10), 255};
}

// Which frame tile a cell of the box shows (from the first, play.md), the window's own cells, or a clear cell.
enum class Cell : std::uint8_t { Frame, Window, Clear };
std::pair<Cell, std::size_t> frameTile(std::uint32_t column, std::uint32_t row, MessageWindow w) {
	constexpr std::uint32_t height = 4;
	const std::uint32_t window = w.column, width = w.width;
	const std::size_t band = row == 0 ? 0 : row > height ? 12 : 6;  // top, middle or bottom
	if (column + 2 < window || column >= window + width + 3) {
		return {Cell::Clear, 0};
	}
	if (column < window) {
		return {Cell::Frame, band + column + 2 - window};
	}
	if (column >= window + width) {
		return {Cell::Frame, band + 3 + (column - window - width)};
	}
	if (band != 6) {
		return {Cell::Frame, band + 2};
	}
	return {Cell::Window, 0};
}

}  // namespace

render::Picture messagePicture(const formats::Message &message, std::uint16_t page, const formats::Font &font,
							   const MessageArt &art, const MessageBuffers &buffers, MessageWindow window, std::size_t letters) {
	const auto [width, height] = kMessageBox;
	render::Picture out{kMessageBox, std::vector<std::uint8_t>(std::size_t{width} * height * 4)};
	const auto put = [&](std::int64_t x, std::int64_t y, const std::array<std::uint8_t, 4> &c) {
		if (x >= 0 && y >= 0 && x < width && y < height) {
			std::ranges::copy(c, out.rgba.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)) * 4));
		}
	};
	const auto paper = rgbaOf(art.windowColors[15]);
	auto ink = rgbaOf(art.windowColors[1]), shadow = rgbaOf(art.windowColors[2]);
	for (std::uint32_t row = 0; row < height / 8; ++row) {
		for (std::uint32_t column = 0; column < width / 8; ++column) {
			const auto [cell, tile] = frameTile(column, row, window);
			if (cell == Cell::Clear) {
				continue;
			}
			for (unsigned y = 0; y < 8; ++y) {
				for (unsigned x = 0; x < 8; ++x) {
					const std::uint8_t v = cell == Cell::Frame ? art.frame.pixel(tile, x, y) : 0;
					put(column * 8 + x, row * 8 + y, cell == Cell::Window ? paper : v == 0 ? std::array<std::uint8_t, 4>{} : rgbaOf(art.frameColors[v]));
				}
			}
		}
	}
	std::uint16_t at = 0;
	const std::int64_t left = std::int64_t{window.column} * 8, top = 8;  // the window's top left in the box
	std::int64_t x = left, line = 0;
	std::size_t drawn = 0;
	const auto draw = [&](std::uint16_t code) {
		if (drawn++ >= letters || code < 1 || code > font.glyphs.size() || line >= 2) {
			return;
		}
		const std::size_t g = code - 1u;
		for (int gy = 0; gy < formats::Font::cell; ++gy) {
			for (int gx = 0; gx < formats::Font::cell; ++gx) {
				const std::uint8_t v = font.glyphs[g][static_cast<std::size_t>(gy * formats::Font::cell + gx)];
				if (v == 1 || v == 2) {
					put(x + gx, top + line * formats::Font::cell + gy, v == 1 ? ink : shadow);
				}
			}
		}
		x += g < font.widths.size() ? font.widths[g] : formats::Font::cell;
	};
	bool waited = false;
	for (const formats::Token &t : message.tokens) {
		if (pageEnd(t)) {
			waited = true;
			continue;
		}
		if (waited) {
			waited = false;
			++at;
			x = left;
			line = 0;
		}
		if (at != page) {
			continue;
		}
		if (t.kind == formats::Token::Kind::Layout && t.code == formats::text::newline) {
			x = left;
			++line;
			++drawn;
		} else if (t.kind == formats::Token::Kind::Character) {
			draw(t.code);
		} else if (t.kind == formats::Token::Kind::Command && t.code == 0xFF00 && !t.params.empty()) {
			const std::uint16_t p = t.params[0] == 255 ? 0 : t.params[0];
			ink = rgbaOf(art.windowColors[(2u * p + 1) % 16]);
			shadow = rgbaOf(art.windowColors[(2u * p + 2) % 16]);
		} else if (t.kind == formats::Token::Kind::Command && t.code >> 8 == 0x01 && !t.params.empty() &&
				   t.params[0] < buffers.size()) {
			for (const std::uint16_t code : buffers[t.params[0]]) {
				if (code == 0xFFFF) {
					break;
				}
				draw(code);
			}
		}
	}
	return out;
}

void Game::setOptions(std::uint16_t word) {
	scripts_.options = word;
	box_.frame = frameOf(word);
}

rom::Result<void> PlayDrawing::drawBox(const MessageBox &box, render::Scene &scene) {
	if (!box.shown) {
		return {};
	}
	const auto drawnAs = [](const MessageBox &b) { return std::tuple{b.shown, b.page, b.letters, b.frame, b.buffers}; };
	if (drawnAs(box) != drawnAs(boxDrawn_) || !boxTexture_) {
		const script::Message &m = *box.shown;
		auto bytes = banks_->member(m.bank);
		auto bank = bytes ? formats::readBank(*bytes, font_.glyphs.size()) : std::unexpected(Error{bytes.error().message});
		if (!bank || m.index >= bank->size()) {
			return std::unexpected(Error{"message " + std::to_string(m.index) + " of bank " + std::to_string(m.bank) +
										 ": " + (bank ? "past the bank" : bank.error().message)});
		}
		auto texture = renderer_.makeTexture(messagePicture((*bank)[m.index], box.page, font_,
															arts_[std::min<std::size_t>(box.frame, kFrameStyles - 1)], box.buffers,
															{}, box.letters),
											 {render::Filter::Nearest, true});
		if (!texture) {
			return std::unexpected(Error{texture.error().message});
		}
		if (boxTexture_) {
			boxLeaving_.push_back(std::move(boxTexture_));
		}
		boxTexture_ = std::make_shared<const render::Texture>(std::move(*texture));
		boxDrawn_ = box;
	}
	return drawQuad(scene, static_cast<float>(kMessageBoxAt[0]), static_cast<float>(kMessageBoxAt[1]),
					static_cast<float>(kMessageBox.width), static_cast<float>(kMessageBox.height), boxTexture_.get());
}

rom::Result<void> PlayDrawing::drawQuad(render::Scene &scene, float x0, float y0, float width, float height,
										const render::Texture *texture) {
	const auto undo = inverse(scene.main.transform);
	if (!undo) {
		return std::unexpected(Error{"a picture over the field: the field's view has no inverse"});
	}
	// From the DS screen's pixels to clip space (y down, nearest depth), then back through the view.
	const auto place = [&](float px, float py) {
		const std::array<float, 4> clip{px / 128 - 1, py / 96 - 1, 0.001f, 1};
		std::array<float, 4> p{};
		for (std::size_t r = 0; r < 4; ++r) {
			for (std::size_t c = 0; c < 4; ++c) {
				p[r] += (*undo)[c * 4 + r] * clip[c];
			}
		}
		return std::array<float, 3>{p[0] / p[3], p[1] / p[3], p[2] / p[3]};
	};
	const float x1 = x0 + width, y1 = y0 + height;
	const auto base = static_cast<std::uint32_t>(vertices_.size());
	const auto first = static_cast<std::uint32_t>(indices_.size());
	vertices_.push_back({place(x0, y0), {255, 255, 255, 255}, {0, 0}});
	vertices_.push_back({place(x1, y0), {255, 255, 255, 255}, {1, 0}});
	vertices_.push_back({place(x1, y1), {255, 255, 255, 255}, {1, 1}});
	vertices_.push_back({place(x0, y1), {255, 255, 255, 255}, {0, 1}});
	for (const std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) {
		indices_.push_back(base + i);
	}
	batches_.push_back({first, 6, {texture, render::Blend::Mix}});  // clear pixels show the field
	scene.vertices = vertices_;
	scene.indices = indices_;
	scene.main.batches = batches_;
	return {};
}

std::size_t lettersOf(const formats::Message &message, std::uint16_t page, const MessageBuffers &buffers) {
	return lineBreaksOf(message, page, buffers).size();
}

std::vector<bool> lineBreaksOf(const formats::Message &message, std::uint16_t page, const MessageBuffers &buffers) {
	std::vector<bool> letters;
	std::uint16_t at = 0;
	bool waited = false;
	for (const formats::Token &t : message.tokens) {
		if (pageEnd(t)) {
			waited = true;
			continue;
		}
		if (std::exchange(waited, false)) {
			++at;
		}
		if (at != page) {
			continue;
		}
		if (t.kind == formats::Token::Kind::Layout && t.code == formats::text::newline) {
			letters.push_back(true);
		} else if (t.kind == formats::Token::Kind::Character) {
			letters.push_back(false);
		} else if (t.kind == formats::Token::Kind::Command && t.code >> 8 == 0x01 && !t.params.empty() &&
				   t.params[0] < buffers.size()) {
			const auto &buffer = buffers[t.params[0]];
			letters.insert(letters.end(), static_cast<std::size_t>(std::ranges::find(buffer, 0xFFFF) - buffer.begin()), false);
		}
	}
	return letters;
}

std::uint16_t pagesOf(const formats::Message &message) {
	std::uint16_t pages = 1;
	bool wait = false;
	for (const formats::Token &t : message.tokens) {
		if (pageEnd(t)) {
			wait = true;
		} else if (wait) {
			++pages;
			wait = false;
		}
	}
	return pages;
}

rom::Result<MessageBox> Game::boxFor(const script::ScriptState &scripts, const MessageBox &box) const {
	if (scripts.message == box.shown) {
		return box;
	}
	if (!scripts.message) {
		return MessageBox{};
	}
	const script::Message &m = *scripts.message;
	const std::string which = "message " + std::to_string(m.index) + " of bank " + std::to_string(m.bank);
	auto bytes = banks_(m.bank);
	if (!bytes) {
		return std::unexpected(Error{which + ": " + bytes.error().message});
	}
	auto bank = formats::readBank(*bytes, glyphs_);
	if (!bank) {
		return std::unexpected(Error{which + ": " + bank.error().message});
	}
	if (m.index >= bank->size()) {
		return std::unexpected(Error{which + ": the bank has " + std::to_string(bank->size())});
	}
	auto buffers = buffersOf(scripts);
	if (!buffers) {
		return std::unexpected(Error{which + ": " + buffers.error().message});
	}
	MessageBox out;
	out.shown = m;
	out.pages = pagesOf((*bank)[m.index]);
	out.buffers = std::move(*buffers);
	// 43 draws the whole text at once, so the box shows its last page printed (script-commands/000-099.md, Command 43).
	out.page = m.atOnce ? static_cast<std::uint16_t>(out.pages - 1) : std::uint16_t{0};
	out.breaks = lineBreaksOf((*bank)[m.index], out.page, out.buffers);
	if (m.atOnce) {
		out.letters = static_cast<std::uint16_t>(out.breaks.size());
	}
	out.held = box.held;
	return out;
}

rom::Result<std::vector<bool>> Game::breaksOf(const MessageBox &box) const {
	if (!box.shown) {
		return std::vector<bool>{};
	}
	const script::Message &m = *box.shown;
	auto bytes = banks_(m.bank);
	auto bank = bytes ? formats::readBank(*bytes, glyphs_) : std::unexpected(Error{bytes.error().message});
	if (!bank || m.index >= bank->size()) {
		return std::unexpected(Error{"message " + std::to_string(m.index) + " of bank " + std::to_string(m.bank) + ": " +
									 (bank ? "past the bank" : bank.error().message)});
	}
	return lineBreaksOf((*bank)[m.index], box.page, box.buffers);
}

rom::Result<MessageBuffers> Game::buffersOf(const script::ScriptState &scripts) const {
	constexpr std::uint16_t kDigitZero = 0x121;  // the font's '0' (text.md, Characters)
	MessageBuffers out;
	for (std::size_t n = 0; n < scripts.buffers.size(); ++n) {
		const script::Text kind = scripts.buffers[n];
		if (kind == script::Text::PaddedNumber) {
			out[n] = paddedDigits(scripts.bufferNumbers[n]);
			continue;
		}
		if (kind == script::Text::Number) {
			std::uint32_t value = scripts.bufferValues[n];
			do {
				out[n].insert(out[n].begin(), static_cast<std::uint16_t>(kDigitZero + value % 10));
				value /= 10;
			} while (value != 0);
			continue;
		}
		if (const auto banked = script::textBank(kind)) {
			// The entry's letters and signs; its colour commands are not drawn (O35).
			const std::uint16_t number = *banked;
			auto bytes = banks_(number);
			auto bank = bytes ? formats::readBank(*bytes, glyphs_) : std::unexpected(Error{bytes.error().message});
			if (!bank) {
				return std::unexpected(Error{std::format("message buffer {}: {}", n, bank.error().message)});
			}
			std::uint16_t item = scripts.bufferValues[n];
			if (kind == script::Text::MachineMove) {
				// Not a TM or HM: move 0 (script-commands/200-299.md, Command 211).
				const std::size_t k = item - std::size_t{formats::item::firstMachine};
				item = item >= formats::item::firstMachine && k < wildWorld_->machineMoves.size()
						   ? wildWorld_->machineMoves[k]
						   : 0;
			}
			if (item >= bank->size()) {
				return std::unexpected(Error{std::format("message buffer {}: no entry {} in bank {}", n, item, number)});
			}
			for (const formats::Token &t : (*bank)[item].tokens) {
				if (t.kind == formats::Token::Kind::Character) {
					out[n].push_back(t.code);
				}
			}
			continue;
		}
		const std::uint16_t slot = scripts.bufferValues[n];
		if (kind == script::Text::MemberName && slot >= wild_.party.size()) {
			return std::unexpected(Error{std::format("message buffer {}: no party member {}", n, slot)});
		}
		const std::span<const std::uint16_t> name =
			kind == script::Text::PlayerName   ? std::span<const std::uint16_t>(playerName_)
			: kind == script::Text::RivalName  ? std::span<const std::uint16_t>(rivalName_)
			: kind == script::Text::MemberName ? std::span<const std::uint16_t>(wild_.party[slot].nickname)
											   : std::span<const std::uint16_t>();
		for (const std::uint16_t code : name) {
			if (code == 0xFFFF) {
				break;
			}
			out[n].push_back(code);
		}
	}
	return out;
}

namespace {

// The player's tile as command 105 reads it; none off the 16-bit range.
std::optional<std::array<std::uint16_t, 2>> tileOf(const sim::FieldState &state) {
	if (state.x < 0 || state.z < 0 || state.x > 0xFFFF || state.z > 0xFFFF) {
		return std::nullopt;
	}
	return std::array{static_cast<std::uint16_t>(state.x), static_cast<std::uint16_t>(state.z)};
}

}  // namespace

namespace {

sim::Party partyOf(const sim::wild::State &wild) {
	// Move 57 is Surf.
	const bool surfer = std::ranges::any_of(wild.party, [](const sim::battle::Battler &b) {
		return std::ranges::find(b.moves, std::uint16_t{57}) != b.moves.end();
	});
	return {wild.badges, surfer};
}

}  // namespace

namespace {

// A warping use's fades (apps::useFade); none for a use that does not warp.
std::optional<UseFadeFrames> fadeFramesOf(sim::PartyUse use) {
	switch (use) {
	case sim::PartyUse::EscapeRope: return kRopeFadeFrames;
	case sim::PartyUse::Dig: return kDigFadeFrames;
	case sim::PartyUse::Teleport: return kTeleportFadeFrames;
	case sim::PartyUse::Fly: return kFlyFadeFrames;
	case sim::PartyUse::Defog:
	case sim::PartyUse::Flash:
	case sim::PartyUse::SweetScent: break;
	}
	return std::nullopt;
}

}  // namespace

UseFade useFade(const sim::FieldState &state, std::optional<std::uint64_t> ropeEndedOn) {
	// The level after `frames` frames of a fade of `steps` steps from black or white's other side.
	const auto level = [](std::uint64_t frames, std::uint32_t steps = kUseFadeSteps) {
		const std::uint64_t done = std::min<std::uint64_t>(frames / kUseFadeStepFrames, steps);
		return static_cast<std::uint8_t>(kFadeLevels * done / steps);
	};
	// Fading in from `from` in `steps` steps and back out from `back` (none: not yet).
	const auto fade = [&](std::uint16_t e, std::uint16_t from, std::optional<std::uint16_t> back,
						  std::uint32_t steps = kUseFadeSteps) {
		if (e < from) {
			return std::uint8_t{0};
		}
		if (!back || e < *back) {
			return level(e - from, steps);
		}
		return static_cast<std::uint8_t>(kFadeLevels - level(e - *back));
	};
	if (state.partyUse) {
		const std::optional<UseFadeFrames> at = fadeFramesOf(state.partyUse->use);
		if (!at) {
			return {};
		}
		const std::uint16_t e = state.partyUse->elapsed;
		const std::uint8_t out = fade(e, at->out, at->outBack, at->outSteps);
		const std::uint8_t warp = fade(e, at->warp, at->warpBack);
		return at->warpWhite ? UseFade{out, warp} : UseFade{std::max(out, warp), 0};
	}
	if (!ropeEndedOn || state.frames < *ropeEndedOn) {
		return {};
	}
	// The rope's white goes back from the frame it ended on.
	const std::uint64_t since = state.frames - *ropeEndedOn;
	return {0, static_cast<std::uint8_t>(kFadeLevels - level(std::min<std::uint64_t>(since + 1, kFadeLevels)))};
}

void giveFrontier(script::Input &input, const formats::Save *save) {
	const formats::Save none;
	const formats::Save &s = save ? *save : none;
	input.towerBest = s.frontier[0];
	input.frontierMarks = s.frontierMarks;
	input.frontierByte = s.frontierByte;
}

void giveUsedRecords(script::Input &input, const formats::Save *save) {
	input.usedRecords = save ? save->usedRecords : 0;
	input.usedPhotos = save ? save->usedPhotos : 0;
}

void giveFameEntries(script::Input &input, const formats::Save *save) {
	constexpr std::uint32_t kLow16 = 0xFFFF;
	if (!save)
		input.fameEntries = 0;
	else if (save->fameEntries)
		input.fameEntries = static_cast<std::uint16_t>(*save->fameEntries & kLow16);
	else
		input.fameEntries = std::nullopt;
}

script::Input Game::scriptInput(const sim::FieldState &state, const script::ScriptState &scripts, bool out, bool press,
							   std::uint16_t pad) const {
	const auto fighters = static_cast<std::uint8_t>(std::count_if(
		wild_.party.begin(), wild_.party.end(), [](const sim::battle::Battler &b) { return sim::battle::able(b); }));
	// The travelling partner is not read from the save yet: 0, none.
	script::Input told{out, press, state.motion == sim::Motion::Stand,
					   [&state](std::uint16_t id) { return sim::movementOf(state, id); },
					   trainerKind_, fighters, 0, trainerText_, pad, tileOf(state)};
	told.badges = wild_.badges;
	told.hatched = static_cast<std::uint8_t>(
		std::ranges::count(wild_.party, false, &sim::battle::Battler::egg));
	told.partySpecies.emplace();
	told.partyMoves.emplace();
	told.partyForms.emplace();
	for (const sim::battle::Battler &b : wild_.party) {
		told.partySpecies->push_back(b.egg ? 0 : b.species);
		told.partyMoves->push_back(b.moves);
		told.partyForms->push_back(b.form);
	}
	std::uint16_t seen = 0;
	for (std::size_t s = 1; s < regionalDex_.size(); ++s) {
		seen = static_cast<std::uint16_t>(seen + (regionalDex_[s] != 0 && (wild_.dexSeen[(s - 1) / 8] >> (s - 1) % 8 & 1)));
	}
	told.regionalSeen = seen;
	// 288 counts the seen bits of species 1-493 (script-commands/300-399.md, Command 288).
	constexpr std::size_t kLastSpecies = 493;
	std::uint16_t seenAll = 0;
	for (std::size_t s = 1; s <= kLastSpecies; ++s) {
		seenAll = static_cast<std::uint16_t>(seenAll + (wild_.dexSeen[(s - 1) / 8] >> (s - 1) % 8 & 1));
	}
	told.seen = seenAll;
	told.zone = state.zone;
	giveFrontier(told, startSave_ ? &*startSave_ : nullptr);
	static_assert(script::kSealKinds == sim::mart::kSealKinds);
	// The seal case for 148: the shops' holdings, as the save gave them and the shops changed them.
	told.sealCase.emplace();
	for (std::uint16_t seal = 1; seal <= script::kSealKinds; ++seal) {
		told.sealCase->stored[seal - 1u] = goodsHeld_.seals[seal - 1u];
		told.sealCase->held[seal - 1u] = static_cast<std::uint16_t>(sim::mart::sealsHeld(goodsHeld_, seal));
	}
	// 791's height: the player's record keeps twice the tiles (+ 0x68; script-commands/800-899.md, Command 824), and a
	// tile is 1 << 16 of the 20.12 height.
	constexpr int kHalfTileShift = 15;
	told.playerGridHeight = state.y >> kHalfTileShift;
	told.previousZone = state.previousZone;
	told.onBicycle = state.ride == sim::Ride::Bike;
	told.money = wild_.money;
	told.filledBoxSlots = filledBoxSlots(wild_);
	told.partyConditions = partyConditions(wild_);
	told.returnZone = static_cast<std::uint16_t>(state.returnPoint.zone);  // 16 bits, as 284 reads it
	told.facing = static_cast<std::uint8_t>(state.facing);
	// 524's word: the talked-to person's event word 6 (script-commands/500-599.md, Command 524).
	if (state.talking) {
		if (const auto e = world_->talkEvent(state.zone, *state.talking)) {
			told.talkerKind = e->kind;
		}
	}
	told.ungrounded = sim::anyUngrounded(state);
	told.fieldSeed = wild_.field.state;
	told.hour = hour_;
	// The date with its weekday, 0 Sunday: 1 January 2000 was a Saturday (script-commands/500-599.md, Command 564).
	constexpr std::uint32_t kWeekdayOfDayZero = 6, kWeekdays = 7;
	if (const auto days = sim::new_game::dayCount({date_[0], date_[1], date_[2]})) {
		told.date = std::array<std::uint8_t, 4>{static_cast<std::uint8_t>((kWeekdayOfDayZero + *days) % kWeekdays),
												date_[2], date_[1], date_[0]};
		// 803's clock: seconds since 1 January 2000, to the hour play keeps.
		constexpr std::uint64_t kDaySeconds = 86400, kHourSeconds = 3600;
		told.clockSeconds = std::uint64_t{*days} * kDaySeconds + std::uint64_t{hour_} * kHourSeconds;
	}
	std::uint8_t fit = 0;
	for (std::size_t i = 0; i < wild_.party.size() && i < 6; ++i) {
		if (sim::battle::able(wild_.party[i])) {
			fit = static_cast<std::uint8_t>(fit | 1u << i);
		}
	}
	told.fitSlots = fit;
	constexpr std::uint32_t kLowHalf = 0xFFFF;
	std::uint8_t players = 0;
	for (std::size_t i = 0; i < wild_.party.size() && i < 6; ++i) {
		if ((wild_.party[i].trainerId & kLowHalf) == (wild_.trainerId & kLowHalf)) {
			players = static_cast<std::uint8_t>(players | 1u << i);
		}
	}
	told.playersSlots = players;
	told.infected = infected_;
	// 300's status (game-scripts.md, The SAVE script): a save exists, or none does.
	told.saveStatus = static_cast<std::uint8_t>(saveFile_.empty() ? 1 : 3);
	told.flagOf = [&](std::uint16_t id) { return sim::flagOf(state, id); };
	told.soundOf = soundOf_;
	told.doorAt = [&](std::uint16_t x, std::uint16_t z) -> std::optional<std::uint16_t> {
		auto door = world_->doorAt(state.zone, x, z, doorModels_);
		return door ? *door : std::nullopt;  // a grid that cannot be read has no door; moving on it fails first
	};
	// 368's switch under the player (script-commands/300-399.md, Command 368); a grid that cannot be read has none.
	auto waterSwitch = world_->propOn(state.zone, state.x, state.z, script::kWaterSwitches);
	told.waterSwitch = waterSwitch && *waterSwitch ? **waterSwitch : std::uint16_t{0};
	told.cryOf = cryOf_;
	told.scorePoints = scorePoints_;
	told.eggReady = sim::eggs::ready(wild_.party).has_value();
	told.recordCaps = recordCaps_;
	told.prizes = prizes_;
	told.ribbonFields = ribbonFields_;
	told.tutorMoves = tutorMoves_;
	told.partyRibbons = partyRibbonWords(wild_.party, startSave_ ? std::span<const formats::PartyMember>(startSave_->party)
																   : std::span<const formats::PartyMember>{},
										 scripts.ribbonsKept);
	std::vector<std::uint16_t> effort;
	for (const sim::battle::Battler &b : wild_.party) {
		effort.push_back(static_cast<std::uint16_t>(std::accumulate(b.effort.begin(), b.effort.end(), 0)));
	}
	told.partyEffort = std::move(effort);
	told.memberNote = [this](std::uint16_t slot) { return memberNote(slot); };
	told.tradeWanted = tradeWanted_;
	std::vector<std::uint8_t> friendship;
	for (const sim::battle::Battler &b : wild_.party) {
		friendship.push_back(b.friendship);
	}
	told.partyFriendship = std::move(friendship);
	// Section 12's store as held (goods bought go in it), and its count as saved or a new game's 0.
	told.storeRoom = std::ranges::find(goodsHeld_.store, std::uint8_t{0}) != goodsHeld_.store.end();
	told.section12Count = startSave_ ? startSave_->starWord : 0;
	// 727's bit as saved, or a new game's 0; 726 played sets it (serveAtOnce), but it is not written (O133).
	told.extraSaveMade = startSave_ && startSave_->extraSaveMade;
	giveUsedRecords(told, startSave_ ? &*startSave_ : nullptr);
	giveFameEntries(told, startSave_ ? &*startSave_ : nullptr);
	const auto saved = startSave_ ? std::span<const formats::PartyMember>(startSave_->party)
								  : std::span<const formats::PartyMember>{};
	told.partyEventSlots = partyEventSlots(wild_.party, saved);
	told.partyBadSlots = partyBadSlots(wild_.party, saved);
	told.ribbonCount = partyRibbonCount(wild_.party, saved);
	// 644's count: the started save's list before its first 0xFF, or a new game's 0; Unown caught in play are not added
	// (O139).
	told.unownSeen = startSave_ ? static_cast<std::uint8_t>(std::ranges::find(startSave_->unownSeen,
																			   formats::noUnownForm) -
															startSave_->unownSeen.begin())
								: std::uint8_t{0};
	// No prop of 573's trips is near: play draws no ship or boat (O137).
	told.sailProps = std::uint8_t{0};
	if (scripts.gender < script::kLookGenders) {
		told.looks = looks_.looks[scripts.gender];
		told.offeredLooks = script::offeredLooks(looks_, wild_.trainerId, scripts.gender);
	}
	giveBag(told, wild_.bag, wildWorld_->itemPockets);
	return told;
}

rom::Result<void> Game::giratinaForms(std::vector<sim::battle::Battler> &party, script::GiratinaForms rule) const {
	if (!sim::form::setGiratinaForms(party, rule, wildWorld_->battle.species, formRecords_)) {
		return std::unexpected(Error{"Giratina's forms: a form's record is missing"});
	}
	return {};
}

rom::Result<void> Game::runLevel(const sim::FieldState &state, script::ScriptState &scripts,
								 sim::LevelKind kind) const {
	auto number = world_->levelScript(state.zone, kind, scripts);
	if (!number) {
		return std::unexpected(number.error());
	}
	if (!*number) {
		return {};
	}
	std::size_t index = 0;
	// A script that fails is dropped and its error kept, as step does; the zone is entered all the same.
	const auto failed = [&](const std::string &why) -> rom::Result<void> {
		scriptError_ = std::format("zone {}'s level script {} (type {}): {}", state.zone, **number, static_cast<int>(kind),
								   why);
		scripts.contexts.erase(scripts.contexts.begin() + static_cast<std::ptrdiff_t>(index));
		return {};
	};
	const std::uint16_t running = scripts.number;
	if (auto started = world_->startScript(state, scripts, files_, **number); !started) {
		return std::unexpected(started.error());
	}
	scripts.number = running;
	index = scripts.contexts.size() - 1;
	auto bytes = files_(scripts.contexts[index].file);
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	const script::Input told = scriptInput(state, scripts, true, false, 0);
	// The game calls the script's step until it ends, so a wait of frames is a call each; a wait on anything else
	// (a message, movement, a key) would never end there.
	auto flow = script::run(scripts, commands_, files_, told, index, *bytes);
	for (std::size_t calls = 0; flow && *flow == script::Flow::Yield && calls < script::kCommandsPerFrame; ++calls) {
		script::Context &c = scripts.contexts[index];
		if (c.until != script::Until::Frames) {
			return failed(std::format("it waits at {:#x} on more than frames", c.position));
		}
		c.wait = 0;
		flow = script::run(scripts, commands_, files_, told, index, *bytes);
	}
	if (!flow) {
		return failed(flow.error().message);
	}
	if (*flow != script::Flow::End) {
		return failed("it never ends");
	}
	scripts.contexts.erase(scripts.contexts.begin() + static_cast<std::ptrdiff_t>(index));
	return {};
}

rom::Result<void> Game::enterZone(sim::FieldState &state, script::ScriptState &scripts) const {
	if (auto ran = runLevel(state, scripts, sim::LevelKind::Entry); !ran) {
		return ran;
	}
	std::vector<sim::Person> carried;
	std::ranges::copy_if(state.people, std::back_inserter(carried), [](const sim::Person &p) { return p.kept; });
	return world_->enter(state, scripts, carried);
}

rom::Result<void> Game::startField(const sim::FieldState &state, script::ScriptState &scripts) const {
	for (const sim::LevelKind kind : {sim::LevelKind::Start, sim::LevelKind::Built}) {
		if (auto ran = runLevel(state, scripts, kind); !ran) {
			return ran;
		}
	}
	return {};
}

rom::Result<void> Game::fieldStarted() {
	script::ScriptState scripts = scripts_;
	if (auto ran = startField(state_, scripts); !ran) {
		return ran;
	}
	scripts_ = std::move(scripts);
	return {};
}

rom::Result<void> Game::step(const sim::FieldInput &input, bool confirm, bool held) {
	if (!field_) {
		return std::unexpected(Error{"no rules loaded"});
	}
	const sim::FieldInput before = std::exchange(held_, input);
	if (wild_.battle || wild_.doubles) {
		heard_ = {};
		return {};
	}
	sim::FieldState state = state_;
	script::ScriptState scripts = scripts_;
	MessageBox box = box_;
	bool press = confirm;
	std::vector<std::uint16_t> sounds;
	const std::uint8_t each = sim::options::letterFrames(sim::options::fromWord(scripts.options).at(sim::options::Row::TextSpeed));
	const bool keyHeld = held || input.run, fresh = confirm || (input.run && !before.run);
	// The field's own message (Y's) turns its pages with B too (field-movement.md, The bicycle).
	const bool noted = scripts.fieldNote;
	if (noted) {
		press = fresh;
	}
	if (box.shown && !box.printed()) {
		if (fresh && !box.sped) {
			box.sped = kSpedAfter + 1;  // counted down from this frame
		}
		printFrame(box, each, keyHeld);
		press = false;
	} else if (press && box.shown && !box.out()) {
		++box.page;
		auto breaks = breaksOf(box);
		if (!breaks) {
			return std::unexpected(breaks.error());
		}
		box.breaks = std::move(*breaks);
		box.letters = 0;
		box.wait = static_cast<std::uint8_t>(each == 1 ? kTurnWait - 1 : kTurnWait);
		box.sped = kSpedAfter;
		box.held = keyHeld;
		press = false;
		sounds.push_back(kPageSound);
		// The page sound holds its player like a script's sound, so a 75 after it waits for it.
		auto length = soundOf_(kPageSound);
		if (!length) {
			return std::unexpected(length.error());
		}
		if (*length) {
			if (auto started = script::startSound(scripts, **length); !started) {
				return std::unexpected(Error{started.error().message});
			}
		}
	} else {
		box.held = keyHeld;
	}
	if (noted) {
		// Out, the field's message closes with A, B or a new direction.
		const bool turned = (input.dx != 0 && input.dx != before.dx) || (input.dz != 0 && input.dz != before.dz);
		if (box.shown && box.out() && (press || turned)) {
			scripts.message.reset();
			scripts.windowOpen = false;
			scripts.fieldNote = false;
		}
		press = false;
	}
	// On an idle frame the zone's level script rows come first; a script they start is all the frame checks
	// (field-movement.md, Level scripts). The walk out of a door is not idle: talking waits too.
	if (state.doorExit) {
		press = false;
	}
	if (scripts.contexts.empty() && !box.shown && !state.partyUse && !state.doorExit) {
		auto row = world_->levelScript(state.zone, sim::LevelKind::Rows, scripts);
		if (!row) {
			return std::unexpected(row.error());
		}
		if (*row) {
			if (auto started = world_->startScript(state, scripts, files_, **row); !started) {
				return std::unexpected(started.error());
			}
			press = false;
		}
	}
	if (press) {
		// The facing check needs the party (field-movement.md, Facing a field move's tile).
		if (auto talked = world_->talk(state, scripts, files_, partyOf(wild_)); !talked) {
			return std::unexpected(talked.error());
		}
	}
	const script::Input told = scriptInput(
		state, scripts, box.out(), press,
		static_cast<std::uint16_t>(padPressed(input, before, false) | (press ? script::pad::a : 0)));
	if (auto ran = script::step(scripts, commands_, files_, told); !ran) {
		const script::Error &e = ran.error();
		scriptError_ = "command " + std::to_string(e.command) + (e.unknown ? " (no meaning yet)" : "") + ": " + e.message;
		scripts.contexts.clear();
		scripts.held = false;
		scripts.turnToPlayer = false;
		scripts.message.reset();
	}
	if (serveAtOnce(scripts) && startSave_) {
		startSave_->extraSaveMade = true;
	}
	world_->follow(state, scripts);
	const std::uint16_t zoneBefore = state.zone;
	if (auto placed = world_->place(state, scripts); !placed) {
		scriptError_ = "commands 100, 390, 391 and 645: " + placed.error().message;
		scripts.contexts.clear();
	}
	// 190's warp, as any warp: the zone's entry, then the field's start (field-movement.md, Level scripts).
	if (state.zone != zoneBefore) {
		if (auto entered = enterZone(state, scripts); !entered) {
			return entered;
		}
		if (auto started = startField(state, scripts); !started) {
			return started;
		}
	}
	// Command 334's heal (game-scripts.md): every member, fainted ones too, status cleared.
	sim::wild::State wild = wild_;
	if (scripts.fieldSeed) {
		wild.field.state = *std::exchange(scripts.fieldSeed, std::nullopt);
	}
	if (std::exchange(scripts.heal, false)) {
		for (sim::battle::Battler &b : wild.party) {
			b.hp = b.maxHp;
			b.status = 0;
			for (std::size_t m = 0; m < b.moves.size(); ++m) {
				const std::uint16_t id = b.moves[m];
				b.pp[m] = id != 0 && id < wildWorld_->battle.moves.size() ? wildWorld_->battle.moves[id].pp : 0;
			}
		}
	}
	// 772's forms (script-commands/700-799.md, Commands 771, 772 and 773).
	for (const script::RotomForm &change : std::exchange(scripts.rotomForms, {})) {
		if (change.slot >= wild.party.size()) {
			return std::unexpected(Error{std::format("772: party slot {} is past the party", change.slot)});
		}
		sim::battle::Battler &b = wild.party[change.slot];
		const formats::SpeciesRecord *record =
			sim::form::recordOf(b.species, change.form, wildWorld_->battle.species, formRecords_);
		if (record == nullptr) {
			return std::unexpected(Error{std::format("772: Rotom's form {} has no record", change.form)});
		}
		const auto &moves = wildWorld_->battle.moves;
		sim::form::setRotomForm(b, change, *record,
								[&moves](std::uint16_t id) -> std::uint8_t { return id < moves.size() ? moves[id].pp : 0; });
	}
	// 808's forms (script-commands/800-899.md, Command 808; saves.md, Forms).
	if (const auto rule = std::exchange(scripts.giratinaForms, std::nullopt)) {
		if (auto set = giratinaForms(wild.party, *rule); !set) {
			return set;
		}
	}
	// 235's white-out (script-commands/200-299.md, Command 235): as a lost battle's, in place of the script.
	if (std::exchange(scripts.whiteOut, false)) {
		if (auto woke = whiteOut(wild, state, scripts); !woke) {
			return std::unexpected(woke.error());
		}
		if (auto set = giratinaForms(wild.party, script::GiratinaForms::ByItem); !set) {
			return set;
		}
		scripts.musicStopped = false;  // the new zone's music starts (script-commands/000-099.md, Commands 80 and 81)
		scripts.music.reset();
	}
	// The badges 348 gave (script-commands/300-399.md, Command 348).
	wild.badges = static_cast<std::uint8_t>(wild.badges | std::exchange(scripts.badgesGiven, 0));
	// 419's money leaves the player's, which stops at 0 (script-commands/400-499.md, Commands 419 and 427).
	wild.money -= std::min(wild.money, std::exchange(scripts.moneyTaken, 0u));
	// The ribbons 561 gave, kept by member for the save (script-commands/500-599.md, Commands 560, 561 and 563).
	for (const script::RibbonGiven &given : std::exchange(scripts.ribbonsGiven, {})) {
		if (given.slot < wild.party.size()) {
			const script::RibbonKept kept{wild.party[given.slot].personality, given.field};
			if (std::ranges::find(scripts.ribbonsKept, kept) == scripts.ribbonsKept.end()) {
				scripts.ribbonsKept.push_back(kept);
			}
		}
	}
	// The respawn 332 set (script-commands/300-399.md, Command 332).
	if (const auto respawn = std::exchange(scripts.respawnGiven, 0); respawn != 0) {
		wild.respawn = respawn;
	}
	// The bag changes the scripts made this step (123, 124).
	if (auto applied = applyItems(wild.bag, wildWorld_->itemPockets, scripts.items); !applied) {
		return std::unexpected(applied.error());
	}
	scripts.items.clear();
	// The seal case changes the scripts made this step (148), which 148 kept within 0 and the most held.
	// The species 794 marks seen (script-commands/700-799.md, Command 794) go in the Pokédex's seen bits.
	for (const std::uint16_t species : std::exchange(scripts.seenSpecies, {})) {
		formats::setDexBit(wild.dexSeen, species);
	}
	for (const script::SealChange &c : std::exchange(scripts.seals, {})) {
		goodsHeld_.seals[c.seal - 1u] = static_cast<std::uint8_t>(goodsHeld_.seals[c.seal - 1u] + c.n);
	}
	// A battle a script asked for (229, 239, 672) begins now, and the field waits for it from this frame.
	if (scripts.battle && scripts.battle->wildSpecies != 0) {
		// 701's wild battle (battle.md, A scripted wild battle), on the player's tile.
		const script::BattleRequest &r = *scripts.battle;
		auto permission = world_->permission(state.zone, state.x, state.z);
		if (!permission) {
			return std::unexpected(permission.error());
		}
		const auto behaviour =
			static_cast<std::uint8_t>(*permission == sim::FieldWorld::none ? 0 : *permission & 0xFF);
		if (auto begun = sim::wild::beginScripted(wild, *wildWorld_, static_cast<std::uint16_t>(state.zone), behaviour,
												  r.wildSpecies, r.wildLevel);
			!begun) {
			return std::unexpected(Error{"701: " + begun.error().message});
		}
	} else if (scripts.battle) {
		const script::BattleRequest &r = *scripts.battle;
		if (auto begun = sim::wild::beginTrainer(
				wild, *wildWorld_,
				{r.enemy1, r.partner, r.enemy2,
				 sim::options::fromWord(scripts.options).at(sim::options::Row::Style) == sim::options::kShiftStyle}); !begun) {
			return std::unexpected(begun.error());
		}
	}
	// A Pokémon or an egg a script gives (150, 151) joins the party now, or is dropped when it is full.
	if (scripts.gift) {
		const script::Gift gift = *scripts.gift;
		auto added = gift.eggPlace
						 ? sim::wild::receiveEgg(wild, *wildWorld_, gift.species, *gift.eggPlace)
						 : sim::wild::receive(wild, *wildWorld_, static_cast<std::uint16_t>(state.zone), gift.species,
											  gift.level, gift.item);
		if (!added) {
			return std::unexpected(added.error());
		}
		if (auto taken = script::giftTaken(scripts, *added); !taken) {
			return std::unexpected(Error{taken.error().message});
		}
	}
	// The trade 553 asks for is made now, before any frame of its demo, which then counts its frames (trade.md).
	if (scripts.tradeDemo && !scripts.tradeDemo->made) {
		if (auto traded = trade(wild, scripts); !traded) {
			return std::unexpected(traded.error());
		}
	} else {
		script::tradeFrame(scripts);
	}
	sim::FieldInput pad = noted ? sim::FieldInput{} : input;  // the field's message holds the player
	pad.shift = !noted && input.run && !before.run;  // a new B press: the bike's gear (field-movement.md, The bicycle)
	auto next = wild.battle || wild.doubles ? rom::Result<sim::FieldState>(state) : field_->step(state, pad, scripts);
	if (!next) {
		return std::unexpected(next.error());
	}
	// Into another zone: its entry, and after a warp (not a walk across the border) the field's start
	// (field-movement.md, Level scripts).
	if (next->zone != state.zone) {
		if (auto entered = enterZone(*next, scripts); !entered) {
			return entered;
		}
		const bool walked = std::abs(next->x - state.x) + std::abs(next->z - state.z) == 1;
		if (!walked) {
			if (auto started = startField(*next, scripts); !started) {
				return started;
			}
		}
	}
	// What the step asked to be heard leaves the state with it, for whoever plays it (nothing yet, O35).
	sounds.insert(sounds.end(), scripts.sounds.begin(), scripts.sounds.end());
	// The walk out of a door: its open as the player arrives, and its close (field-movement.md, Out of a door).
	if (next->doorExit && (next->doorExit->elapsed == 0 || next->doorExit->elapsed == sim::kExitClose)) {
		const std::uint8_t animation = next->doorExit->elapsed == 0 ? script::kDoorOpens : script::kDoorCloses;
		if (const auto sound = script::doorSound(next->doorExit->model, animation)) {
			sounds.push_back(*sound);
		}
	}
	if (next->partyUse && next->partyUse->use == sim::PartyUse::EscapeRope &&
		next->partyUse->elapsed == sim::kRopeSoundFrame) {
		sounds.push_back(sim::kRopeSound);
	}
	std::vector<std::uint16_t> liftStopped;
	if (next->lift) {
		sim::LiftSounds lift = sim::liftSounds(*next->lift);
		sounds.insert(sounds.end(), lift.started.begin(), lift.started.end());
		liftStopped = std::move(lift.stopped);
	}
	if (state.partyUse && state.partyUse->use == sim::PartyUse::EscapeRope && !next->partyUse) {
		ropeEnded_ = next->frames;
	}
	std::vector<std::uint16_t> cries = std::move(scripts.cries);
	std::vector<std::uint16_t> stopped = std::move(scripts.soundsStopped);
	stopped.insert(stopped.end(), liftStopped.begin(), liftStopped.end());
	scripts.sounds.clear();
	scripts.cries.clear();
	scripts.soundsStopped.clear();
	// The floor box's task closes it in the frame its variable reads kFloorBoxClosed (script-commands/200-299.md,
	// Command 285).
	if (scripts.floorBox) {
		if (auto v = script::variable(scripts, scripts.floorBox->variable); v && *v == kFloorBoxClosed) {
			scripts.floorBox.reset();
		}
	}
	// 283's return point is kept in save section 6's record 3, the field's (script-commands/200-299.md, Command 283).
	if (const auto &point = scripts.returnPoint) {
		const std::uint32_t warp = point->warp == script::kNoReturnWarp ? formats::kNoWarp : point->warp;
		next->returnPoint = {point->zone, warp, point->x, point->z, point->facing};
		scripts.returnPoint.reset();
	}
	// Sweet Scent's wait ended: a battle on an encounter tile, otherwise its script (field-movement.md, From the party
	// menu).
	if (next->scented) {
		auto permission = world_->permission(next->zone, next->x, next->z);
		if (!permission) {
			return std::unexpected(permission.error());
		}
		const auto behaviour =
			static_cast<std::uint8_t>(*permission == sim::FieldWorld::none ? 0 : *permission & 0xFF);
		auto met = sim::wild::scent(wild, *wildWorld_, next->zone, behaviour, hour_);
		if (!met) {
			return std::unexpected(met.error());
		}
		if (!*met) {
			if (auto started = script::start(scripts, files_, formats::resolveScript(sim::scentNothingScript, 0, 0));
				!started) {
				return std::unexpected(Error{"Sweet Scent's script: " + started.error().message});
			}
			scripts.number = sim::scentNothingScript;
		}
	}
	auto shown = boxFor(scripts, box);
	if (!shown) {
		return std::unexpected(shown.error());
	}
	// A walk or run that ended one tile on: the step routine's encounter check (encounters.md). Not when a script
	// moved the player or a warp took them elsewhere.
	const auto moved = std::abs(next->x - state.x) + std::abs(next->z - state.z);
	// A ledge's landing runs the step's end as a walk's does (the explainer's reading, field-movement.md, Ledges).
	const bool landed = moved == 1 || (moved == sim::kLedgeTiles && state.motion == sim::Motion::Jump);
	// A repel's count loses a step first; the step that ends it meets nothing and starts its script (field-menus.md,
	// Repel).
	const bool stepped = landed && next->motion == sim::Motion::Stand && state.scripted.empty() && scripts.contexts.empty();
	// A Great Marsh visit counts the step, and may end on it; then nothing else follows the step (field-movement.md,
	// Great Marsh steps).
	// The step trigger on the tile reached comes first (field-movement.md, Step triggers): its script holds the player
	// there, and no Great Marsh step, repel or encounter follows.
	std::optional<std::uint16_t> triggered;
	if (stepped && next->zone == state.zone) {
		auto number = world_->trigger(*next, scripts);
		if (!number) {
			return std::unexpected(Error{number.error().message});
		}
		triggered = *number;
	}
	std::optional<std::uint16_t> marshEnd;
	std::uint8_t eggSteps = eggSteps_;
	if (stepped && !triggered) {
		auto ended = marshStep(scripts);
		if (!ended) {
			return std::unexpected(ended.error());
		}
		marshEnd = *ended;
	}
	if (triggered) {
		if (auto started = world_->startScript(*next, scripts, files_, *triggered); !started) {
			return std::unexpected(Error{started.error().message});
		}
		// Its first command runs 2 frames after the tile is reached (tools/harness/field_trigger.py): a frame's wait.
		scripts.contexts.back().wait = 1;
	} else if (marshEnd) {
		if (auto started = script::start(scripts, files_, formats::resolveScript(*marshEnd, 0, 0)); !started) {
			return std::unexpected(Error{"the Great Marsh's end: " + started.error().message});
		}
		scripts.number = *marshEnd;
	} else if (stepped && sim::eggs::step(wild.party, eggSteps)) {
		// An egg at 0 on the cycle (field-movement.md, Egg cycles): record 0xB, score event 0xF, then its script.
		if (auto counted = countRecord(scripts, sim::eggs::kHatchRecord); !counted) {
			return std::unexpected(counted.error());
		}
		if (auto added = addScore(scripts, sim::eggs::kHatchScore); !added) {
			return std::unexpected(added.error());
		}
		if (auto started = script::start(scripts, files_, formats::resolveScript(sim::eggs::kHatchScript, 0, 0));
			!started) {
			return std::unexpected(Error{"the egg's hatch: " + started.error().message});
		}
		scripts.number = sim::eggs::kHatchScript;
	} else if (stepped && sim::wild::repelStep(wild)) {
		if (auto started = script::start(scripts, files_, formats::resolveScript(sim::wild::repelEndScript, 0, 0));
			!started) {
			return std::unexpected(Error{"the repel's end: " + started.error().message});
		}
		scripts.number = sim::wild::repelEndScript;
	} else if (stepped) {
		auto permission = world_->permission(next->zone, next->x, next->z);
		if (!permission) {
			return std::unexpected(permission.error());
		}
		if (*permission != sim::FieldWorld::none) {
			const auto behaviour = static_cast<std::uint8_t>(*permission & 0xFF);
			// In the Great Marsh a battle that begins is the Marsh's, with the visit's balls (O123).
			auto met = script::flag(scripts, script::kMarshFlag).value_or(false)
						   ? sim::wild::beginMarsh(wild, *wildWorld_, next->zone, behaviour, hour_, scripts.marsh.balls)
						   : sim::wild::arrive(wild, *wildWorld_, next->zone, behaviour, hour_);
			if (!met) {
				return std::unexpected(met.error());
			}
		}
	}
	if (next->zone != state.zone) {
		sim::wild::entered(wild, *wildWorld_, next->zone);
	}
	state_ = std::move(*next);
	wild_ = std::move(wild);
	eggSteps_ = eggSteps;
	scripts_ = std::move(scripts);
	phrase_.trendy = scripts_.trendyWords.value_or(phrase_.trendy);  // 637's (script-commands/600-699.md)
	box_ = *shown;
	box_.frame = frameOf(scripts_.options);
	heard_ = {std::move(sounds), std::move(cries), std::move(stopped)};
	return {};
}

rom::Result<void> Game::trade(sim::wild::State &wild, script::ScriptState &scripts) const {
	const script::TradeDemo &asked = *scripts.tradeDemo;
	const std::string which = "trade " + std::to_string(asked.trade);
	if (asked.trade >= trades_.size() || asked.slot >= wild.party.size()) {
		return std::unexpected(Error{which + ": no record or no party member " + std::to_string(asked.slot)});
	}
	// The nickname is entry n of the trades' bank and the trainer's name entry n + 4 (trade.md, The records).
	auto bytes = banks_(formats::trade::kNameBank);
	auto bank = bytes ? formats::readBank(*bytes, glyphs_) : std::unexpected(Error{bytes.error().message});
	const std::size_t trainerEntry = asked.trade + formats::trade::kTrainerNameOffset;
	if (!bank || trainerEntry >= bank->size()) {
		return std::unexpected(Error{which + "'s names: " + (bank ? "past the bank" : bank.error().message)});
	}
	const auto letters = [](const formats::Message &m) {
		std::vector<std::uint16_t> codes;
		for (const formats::Token &t : m.tokens) {
			if (t.kind == formats::Token::Kind::Character) {
				codes.push_back(t.code);
			}
		}
		return codes;
	};
	std::vector<std::uint16_t> nickname = letters((*bank)[asked.trade]), trainerName = letters((*bank)[trainerEntry]);
	const formats::trade::Record &record = trades_[asked.trade];
	const std::uint16_t given = wild.party[asked.slot].species;
	auto traded = sim::trade::swap(wild, asked.slot, record, nickname, trainerName, wildWorld_->battle);
	if (!traded) {
		return std::unexpected(Error{which + ": " + traded.error().message});
	}
	wild.traded.push_back(*traded);
	if (auto made = script::tradeMade(scripts, given, record.species, std::move(nickname), std::move(trainerName));
		!made) {
		return std::unexpected(Error{which + ": " + made.error().message});
	}
	return {};
}

rom::Result<void> Game::choosePartyMember(std::optional<std::uint8_t> slot) {
	if (slot && *slot >= wild_.party.size()) {
		return std::unexpected(Error{"the party pick: no member " + std::to_string(*slot)});
	}
	if (auto chosen = script::choosePartyMember(scripts_, slot); !chosen) {
		return std::unexpected(Error{"the party pick: " + chosen.error().message});
	}
	return {};
}

rom::Result<void> Game::closePhrase(std::optional<std::array<std::uint16_t, 2>> words) {
	if (scripts_.screen != script::Screen::Phrase) {
		return std::unexpected(Error{"no phrase screen is open"});
	}
	if (words) {
		if (auto set = script::setVariable(scripts_, scripts_.screenVariable, 1); !set) {
			return std::unexpected(Error{"782's variable: " + set.error().message});
		}
		phrase_.phrase[kPhraseKindAt] = kPhraseKind;
		std::ranges::copy(*words, phrase_.phrase.begin() + kPhraseWordsAt);
	}
	scripts_.screen.reset();
	return {};
}

rom::Result<void> Game::countRecord(script::ScriptState &scripts, std::size_t record) const {
	if (recordCaps_.size() != formats::recordCount || record >= recordCaps_.size()) {
		return std::unexpected(Error{std::format("game record {} needs the records' caps from the ARM9 code", record)});
	}
	std::uint32_t &value = scripts.records[record];
	value = std::uint64_t{value} + 1 < recordCaps_[record] ? value + 1 : recordCaps_[record];
	return {};
}

rom::Result<void> Game::addScore(script::ScriptState &scripts, std::size_t event) const {
	if (event >= scorePoints_.size()) {
		return std::unexpected(Error{std::format("score event {} needs the score's points from the ARM9 code", event)});
	}
	scripts.score = std::min(scripts.score + std::uint32_t{scorePoints_[event]}, script::kScoreMax);
	return {};
}

rom::Result<void> Game::hatch(sim::wild::State &wild, script::ScriptState &scripts, std::uint16_t zone) const {
	// The score event for a species not caught before (the explainer's reading, `likely`).
	constexpr std::size_t kNewSpeciesScore = 0x16;
	const auto slot = sim::eggs::ready(wild.party);
	if (!slot) {
		return std::unexpected(Error{"428's hatch: no egg in the party is ready"});
	}
	if (zone >= wildWorld_->zonePlaces.size()) {
		return std::unexpected(Error{std::format("428's hatch: zone {} has no place", zone)});
	}
	sim::battle::Battler &b = wild.party[*slot];
	const std::size_t bit = b.species - 1u;
	if (b.species == 0 || bit / 8 >= wild.dexCaught.size()) {
		return std::unexpected(Error{std::format("428's hatch: species {} is outside the Pokédex", b.species)});
	}
	if ((wild.dexCaught[bit / 8] >> bit % 8 & 1) == 0) {
		if (auto added = addScore(scripts, kNewSpeciesScore); !added) {
			return added;
		}
	}
	sim::eggs::hatch(b, wild.dexCaught, wild.dexSeen);
	const std::uint8_t place = wildWorld_->zonePlaces[zone];
	auto k = std::ranges::find(wild.caught, b.personality, &sim::wild::Catch::personality);
	if (k == wild.caught.end()) {
		constexpr std::uint8_t kEggTerrain = 0;
		wild.caught.push_back({b.personality, sim::battle::kPokeBall, place, kEggTerrain, 0});
	} else {
		k->place = place;
		k->ball = sim::battle::kPokeBall;
		k->level = 0;
	}
	return {};
}

rom::Result<void> Game::closeAutograph(const Signature &canvas) {
	// The game record YES counts (script-commands/200-299.md, Command 299; `likely` by the explainer's reading).
	constexpr std::size_t kAutographRecord = 0x72;
	if (scripts_.screen != script::Screen::Autograph) {
		return std::unexpected(Error{"no autograph screen is open"});
	}
	if (auto counted = countRecord(scripts_, kAutographRecord); !counted) {
		return counted;
	}
	signature_ = canvas;
	scripts_.screen.reset();
	return {};
}

rom::Result<void> Game::closeHatch(std::vector<std::uint16_t> nickname) {
	// The game record a nickname counts (field-menus.md, The hatch scene; `likely` by the explainer's reading).
	constexpr std::size_t kNicknameRecord = 0x31;
	if (scripts_.screen != script::Screen::Hatch) {
		return std::unexpected(Error{"no hatch scene is open"});
	}
	const auto slot = sim::eggs::ready(wild_.party);
	if (!slot) {
		return std::unexpected(Error{"428's hatch: no egg in the party is ready"});
	}
	if (nickname.size() > script::kNicknameLength) {
		return std::unexpected(Error{std::format("a nickname of {} letters", nickname.size())});
	}
	if (auto hatched = hatch(wild_, scripts_, state_.zone); !hatched) {
		return hatched;
	}
	if (std::ranges::any_of(nickname, [](std::uint16_t c) { return c != formats::text::space; })) {
		std::array<std::uint16_t, script::kPokemonNameSlots> kept{};
		std::ranges::copy(nickname, kept.begin());
		kept[nickname.size()] = script::kNameEnd;
		wild_.party[*slot].nickname = kept;
		if (auto counted = countRecord(scripts_, kNicknameRecord); !counted) {
			return counted;
		}
	}
	scripts_.screen.reset();
	return {};
}

rom::Result<void> Game::nameMember(std::vector<std::uint16_t> name) {
	const std::optional<script::Naming> &asked = scripts_.naming;
	if (!asked || asked->closed || asked->slot >= wild_.party.size()) {
		return std::unexpected(Error{"no naming screen is open for a party member"});
	}
	if (name.size() > script::kNicknameLength) {
		return std::unexpected(Error{std::format("a nickname of {} letters", name.size())});
	}
	const bool written = std::ranges::any_of(name, [](std::uint16_t c) { return c != formats::text::space; });
	if (written) {
		// As a species' name is kept: the end mark after the letters, then 0 (the game leaves the screen's buffer there).
		std::array<std::uint16_t, script::kPokemonNameSlots> nickname{};
		std::ranges::copy(name, nickname.begin());
		nickname[name.size()] = script::kNameEnd;
		wild_.party[asked->slot].nickname = nickname;
	}
	if (auto chosen = script::nameChosen(scripts_, written); !chosen) {
		return std::unexpected(Error{"the naming screen: " + chosen.error().message});
	}
	return {};
}

rom::Result<void> Game::chooseStarter(std::uint8_t cursor) {
	if (auto chosen = script::chooseStarter(scripts_, cursor); !chosen) {
		return std::unexpected(Error{"the starter: " + chosen.error().message});
	}
	return {};
}

rom::Result<GoodsStock> Game::goodsStock() const {
	if (!scripts_.goodsShop) {
		return std::unexpected(Error{"no shop of goods is open"});
	}
	return goodsStockOf(goods_, static_cast<sim::mart::GoodsKind>(scripts_.goodsShop->kind), scripts_.goodsShop->list);
}

rom::Result<GoodsStock> goodsStockOf(const sim::mart::GoodsData &data, sim::mart::GoodsKind kind, std::size_t which) {
	auto list = sim::mart::goodsList(data, kind, which);
	if (!list) {
		return std::unexpected(list.error());
	}
	GoodsStock out{kind, {list->begin(), list->end()}, {}};
	for (const std::uint16_t number : *list) {
		auto price = sim::mart::goodsPrice(data, kind, number);
		GoodsRow row{price.value_or(0), number, number};
		if (kind == sim::mart::GoodsKind::Goods) {
			row.description = static_cast<std::uint16_t>(number + sim::mart::kGoodsKinds);
		} else if (kind == sim::mart::GoodsKind::Seals) {
			row.name = data.seals[number].name;
			row.description = data.seals[number].description;
		}
		out.rows.push_back(row);
	}
	return out;
}

std::uint32_t Game::goodsFunds() const {
	const bool points = scripts_.goodsShop && scripts_.goodsShop->kind == script::kBattlePointsKind;
	return points ? goodsHeld_.points : wild_.money;
}

rom::Result<sim::mart::GoodsRefusal> Game::buyGoods(std::uint16_t number, std::uint16_t count) {
	if (!scripts_.goodsShop) {
		return std::unexpected(Error{"no shop of goods is open"});
	}
	return sim::mart::buyGoods(goods_, goodsHeld_, wild_.money, wild_.bag, wildWorld_->itemPockets,
							   static_cast<sim::mart::GoodsKind>(scripts_.goodsShop->kind), number, count);
}

rom::Result<std::vector<std::uint16_t>> Game::shopStock() const {
	if (!scripts_.shop) {
		return std::unexpected(Error{"no mart is open"});
	}
	const script::Shop &shop = *scripts_.shop;
	const auto &lists = shop.byBadges ? badgeMarts_ : martLists_;
	const std::size_t at = shop.byBadges ? static_cast<std::size_t>(std::popcount(wild_.badges)) : shop.list;
	if (at >= lists.size()) {
		return std::unexpected(Error{"328: list " + std::to_string(shop.list) + " is past the ROM's " +
									 std::to_string(lists.size())});
	}
	if (!lists[at]) {
		return std::unexpected(Error{lists[at].error().message});
	}
	return *lists[at];
}

std::span<const std::uint8_t> Game::itemPockets() const { return wildWorld_->itemPockets; }

rom::Result<void> Game::startScript(std::uint16_t number, std::optional<std::uint16_t> reply) {
	if (!scripts_.contexts.empty() || wild_.battle || wild_.doubles) {
		return std::unexpected(Error{"script " + std::to_string(number) + ": another script or a battle is on"});
	}
	if (auto started = world_->startScript(state_, scripts_, files_, number); !started) {
		return std::unexpected(Error{started.error().message});
	}
	scripts_.reply = reply;
	return {};
}

rom::Result<sim::BikeCheck> Game::checkBike() const { return world_->bikeCheck(state_, scripts_); }

rom::Result<void> Game::useBike() {
	sim::FieldState state = state_;
	script::ScriptState scripts = scripts_;
	if (auto used = world_->useBike(state, scripts); !used) {
		return std::unexpected(used.error());
	}
	state_ = std::move(state);
	scripts_ = std::move(scripts);
	return {};
}

std::optional<script::Message> Game::bikeRefusal(sim::BikeCheck check) {
	switch (check) {
	case sim::BikeCheck::Allowed:
		return std::nullopt;
	case sim::BikeCheck::CantGetOff:
		return script::Message{kFieldItemBank, kCantGetOffEntry};
	case sim::BikeCheck::Companion:
		return script::Message{kFieldItemBank, kCompanionEntry};
	case sim::BikeCheck::NotHere:
		break;
	}
	return script::Message{kNotNowBank, kNotNowEntry};
}

rom::Result<void> Game::throwAway(std::uint16_t item, std::uint16_t count) {
	if (auto taken = sim::bag::take(wild_.bag, itemPockets(), item, count); !taken) {
		return std::unexpected(Error{"the bag's TRASH: " + taken.error().message});
	}
	return {};
}

rom::Result<void> Game::giveItem(std::uint8_t member, std::uint16_t item) {
	if (member >= wild_.party.size()) {
		return std::unexpected(Error{"GIVE: no party member " + std::to_string(member)});
	}
	sim::bag::Bag bag = wild_.bag;
	if (auto taken = sim::bag::take(bag, itemPockets(), item, 1); !taken) {
		return std::unexpected(Error{"GIVE: " + taken.error().message});
	}
	const std::uint16_t old = wild_.party[member].item;
	if (old != 0) {
		if (auto added = sim::bag::add(bag, itemPockets(), old, 1); !added) {
			return std::unexpected(Error{"GIVE: " + added.error().message});
		}
	}
	wild_.bag = std::move(bag);
	wild_.party[member].item = item;
	return {};
}

rom::Result<void> Game::useMedicine(std::uint8_t member, std::uint16_t item) {
	if (member >= wild_.party.size() || item >= wildWorld_->items.size()) {
		return std::unexpected(Error{"USE: no party member " + std::to_string(member) + " or item " + std::to_string(item)});
	}
	const std::optional<sim::medicine::Effect> effect = sim::medicine::effect(wild_.party[member], wildWorld_->items[item]);
	if (!effect) {
		return std::unexpected(Error{"USE: item " + std::to_string(item) + " would have no effect"});
	}
	sim::bag::Bag bag = wild_.bag;
	if (auto taken = sim::bag::take(bag, itemPockets(), item, 1); !taken) {
		return std::unexpected(Error{"USE: " + taken.error().message});
	}
	wild_.bag = std::move(bag);
	wild_.party[member].hp = effect->hp;
	wild_.party[member].status = effect->status;
	return {};
}

rom::Result<void> Game::useRepel(std::uint16_t item) {
	if (!std::ranges::contains(kRepels, item) || item >= wildWorld_->items.size() || wild_.repel != 0) {
		return std::unexpected(Error{"USE: item " + std::to_string(item) + " is not a repel, or a repel still works"});
	}
	wild_.repel = wildWorld_->items[item].holdParameter;
	return {};
}

rom::Result<void> Game::useRope() {
	sim::bag::Bag bag = wild_.bag;
	if (auto taken = sim::bag::take(bag, itemPockets(), kEscapeRope, 1); !taken) {
		return std::unexpected(Error{"USE: " + taken.error().message});
	}
	if (auto used = use(sim::PartyUse::EscapeRope, 0); !used) {
		return used;
	}
	wild_.bag = std::move(bag);
	return {};
}

std::optional<script::Message> Game::ropeRefusal(sim::UseCheck check) {
	switch (check) {
	case sim::UseCheck::Allowed: return std::nullopt;
	case sim::UseCheck::Companion: return script::Message{kFieldItemBank, kCompanionEntry};
	case sim::UseCheck::NotHere:
	case sim::UseCheck::NoBadge: break;
	}
	return script::Message{kNotNowBank, kNotNowEntry};
}

rom::Result<void> Game::pressItem() {
	const bool still = !wild_.battle && !wild_.doubles && scripts_.contexts.empty() && !scripts_.message &&
					   state_.motion == sim::Motion::Stand && state_.scripted.empty();
	auto ignored = script::flag(scripts_, kItemOffFlag);
	if (!ignored) {
		return std::unexpected(Error{ignored.error().message});
	}
	if (!still || *ignored || state_.zone == kNoItemZone) {
		return {};
	}
	std::optional<script::Message> note;
	if (state_.registered == kNothing) {
		note = script::Message{kFieldItemBank, kRegisterEntry};
	} else if (state_.registered == kBicycle) {
		auto check = checkBike();
		if (!check) {
			return std::unexpected(check.error());
		}
		note = bikeRefusal(*check);
		if (!note) {
			return useBike();
		}
	} else {
		return {};
	}
	scripts_.message = note;
	scripts_.windowOpen = true;
	scripts_.fieldNote = true;
	scripts_.buffers[0] = script::Text::PlayerName;  // the professor's line names the player
	auto shown = boxFor(scripts_, box_);
	if (!shown) {
		scripts_.message.reset();
		scripts_.windowOpen = scripts_.fieldNote = false;
		return std::unexpected(shown.error());
	}
	box_ = std::move(*shown);
	return {};
}

rom::Result<sim::UseCheck> Game::checkUse(sim::PartyUse use) const {
	return world_->check(state_, scripts_, partyOf(wild_), use);
}

rom::Result<std::vector<sim::Location>> Game::flyTowns() const { return world_->flyTowns(scripts_); }

rom::Result<void> Game::use(sim::PartyUse use, std::uint8_t slot, std::optional<sim::Location> to) {
	if (use == sim::PartyUse::Teleport) {
		auto respawn = sim::wild::respawnOf(wild_, *wildWorld_);
		if (!respawn) {
			return std::unexpected(respawn.error());
		}
		to = sim::Location{respawn->outsideZone, respawn->outsideX, respawn->outsideZ, sim::Facing::Down};
	}
	sim::FieldState state = state_;
	script::ScriptState scripts = scripts_;
	if (auto used = world_->use(state, scripts, files_, partyOf(wild_), use, slot, to); !used) {
		return std::unexpected(used.error());
	}
	state_ = std::move(state);
	scripts_ = std::move(scripts);
	return {};
}

void Game::saveFinished(std::optional<std::vector<std::uint8_t>> written) {
	scripts_.saveAsked = false;
	scripts_.saveWritten = written.has_value();
	if (written) {
		saveFile_ = std::move(*written);
	}
}

rom::Result<bool> Game::buy(std::uint16_t item, std::uint16_t count) {
	if (!scripts_.shop) {
		return std::unexpected(Error{"no mart is open"});
	}
	return sim::mart::buy(wild_.bag, wild_.money, prices_, wildWorld_->itemPockets, item, count);
}

rom::Result<std::uint32_t> Game::sell(std::uint16_t item, std::uint16_t count) {
	if (!scripts_.shop) {
		return std::unexpected(Error{"no mart is open"});
	}
	return sim::mart::sell(wild_.bag, wild_.money, prices_, wildWorld_->itemPockets, item, count);
}

rom::Result<sim::battle::Turn> Game::choose(const sim::wild::Choice &choice) {
	sim::wild::State wild = wild_;
	const bool marsh = wild.battle && wild.battle->marsh;
	auto turn = sim::wild::choose(wild, *wildWorld_, choice);
	if (!turn) {
		return turn;
	}
	if (auto taken = afterTurn(std::move(wild)); !taken) {
		return std::unexpected(taken.error());
	}
	// The Great Marsh's battle gives the balls left back to the visit, and a catch counts in its record (O123).
	if (turn->marsh) {
		scripts_.marsh.balls = turn->marsh->balls;
	}
	if (!marsh || wild_.battle) {
		return turn;
	}
	const bool caught = wild_.last == sim::wild::Outcome::Caught;
	if (caught) {
		std::uint8_t &catches = scripts_.marsh.record[script::kMarshCatches];
		catches = static_cast<std::uint8_t>(std::min(catches + 1, 0xFF));
	}
	// With no balls left the visit ends: 8802 after a catch, 8809 otherwise (field-movement.md, Great Marsh steps).
	if (scripts_.marsh.balls == 0) {
		const std::uint16_t ending = caught ? kMarshNoBallsScript : kMarshOutOfBallsScript;
		if (auto started = script::start(scripts_, files_, formats::resolveScript(ending, 0, 0)); !started) {
			return std::unexpected(Error{"the Great Marsh's end: " + started.error().message});
		}
		scripts_.number = ending;
	}
	return turn;
}

rom::Result<sim::battle::Turn> Game::chooseDouble(const std::array<sim::battle::Choice, 2> &choices) {
	sim::wild::State wild = wild_;
	auto turn = sim::wild::chooseDouble(wild, *wildWorld_, choices);
	if (!turn) {
		return turn;
	}
	if (auto taken = afterTurn(std::move(wild)); !taken) {
		return std::unexpected(taken.error());
	}
	return turn;
}

rom::Result<void> Game::answer(std::optional<std::uint8_t> member) {
	sim::wild::State wild = wild_;
	if (auto answered = sim::wild::answer(wild, *wildWorld_, member); !answered) {
		return std::unexpected(Error{answered.error().message});
	}
	return afterTurn(std::move(wild));
}

rom::Result<void> Game::replaceDouble(std::uint8_t member) {
	sim::wild::State wild = wild_;
	if (auto sent = sim::wild::replaceDouble(wild, *wildWorld_, member); !sent) {
		return std::unexpected(Error{sent.error().message});
	}
	return afterTurn(std::move(wild));
}

rom::Result<void> Game::afterTurn(sim::wild::State wild) {
	const bool asked = scripts_.battle.has_value();
	const bool on = wild.battle || wild.doubles;
	sim::FieldState state = state_;
	script::ScriptState scripts = scripts_;
	if (asked && !on && wild.last) {
		// The script's wait ends, with the result 236, 237 and 700 read (game-scripts.md).
		scripts.battleResult = battleResult(*wild.last);
		scripts.battle.reset();
	} else if (!on && wild.last == sim::wild::Outcome::Lost) {
		if (auto woke = whiteOut(wild, state, scripts); !woke) {
			return std::unexpected(woke.error());
		}
		if (auto set = giratinaForms(wild.party, script::GiratinaForms::ByItem); !set) {
			return set;
		}
		box_ = {};
		box_.frame = frameOf(scripts.options);
	}
	// A battle that ended gives the field back, which starts again (field-movement.md, Level scripts); a white-out's
	// start was its warp's.
	const bool ended = !on && (wild_.battle || wild_.doubles);
	if (ended && !(wild.last == sim::wild::Outcome::Lost && !asked)) {
		if (auto started = startField(state, scripts); !started) {
			return started;
		}
	}
	if (state.zone != state_.zone) {
		scripts.musicStopped = false;  // the new zone's music starts (script-commands/000-099.md, Commands 80 and 81)
		scripts.music.reset();
	}
	state_ = std::move(state);
	scripts_ = std::move(scripts);
	wild_ = std::move(wild);
	return {};
}

rom::Result<void> Game::whiteOut(const sim::wild::State &wild, sim::FieldState &state,
								 script::ScriptState &scripts) const {
	constexpr std::uint16_t clearedFlag = 0x961, zeroedVariable = 0x403F;
	constexpr std::uint16_t homeScript = 0x7E4, centreScript = 0x7E5;
	auto respawn = sim::wild::respawnOf(wild, *wildWorld_);
	if (!respawn) {
		return std::unexpected(respawn.error());
	}
	// A white-out makes the town's outside tile the escape location (field-movement.md, From the party menu).
	const sim::FieldState left = state;
	state = {};
	state.previousZone = left.zone;
	state.returnPoint = left.returnPoint;
	state.escape = sim::Location{respawn->outsideZone, respawn->outsideX, respawn->outsideZ, sim::Facing::Down};
	state.zone = respawn->zone;
	state.x = respawn->x;
	state.z = respawn->z;
	state.facing = sim::Facing::Up;
	auto y = world_->height(state.zone, state.x, state.z, 0);
	if (!y) {
		return std::unexpected(y.error());
	}
	if (*y != sim::FieldWorld::noHeight) {
		state.y = static_cast<std::int32_t>(*y);
	}
	if (auto entered = world_->enter(state, scripts); !entered) {
		return std::unexpected(entered.error());
	}
	if (auto set = script::setFlag(scripts, clearedFlag, false); !set) {
		return std::unexpected(Error{set.error().message});
	}
	if (auto set = script::setVariable(scripts, zeroedVariable, 0); !set) {
		return std::unexpected(Error{set.error().message});
	}
	scripts.contexts.clear();
	scripts.held = false;
	scripts.turnToPlayer = false;
	scripts.message.reset();
	// The respawn is a warp: the zone's entry and the field's start (field-movement.md, Level scripts).
	if (auto entered = enterZone(state, scripts); !entered) {
		return entered;
	}
	if (auto started = startField(state, scripts); !started) {
		return started;
	}
	const std::uint16_t number = wild.respawn == sim::wild::homeRespawn ? homeScript : centreScript;
	if (auto started = script::start(scripts, files_, formats::resolveScript(number, 0, 0)); !started) {
		return std::unexpected(Error{"the white-out's script: " + started.error().message});
	}
	scripts.number = number;
	return {};
}

void Game::pin(const Pins &pins) {
	if (pins.field) {
		wild_.field.state = *pins.field;
	}
	if (pins.steps) {
		wild_.steps = *pins.steps;
	}
	if (pins.battleSeed) {
		wild_.battleSeed = *pins.battleSeed;
	}
}

namespace {

void put32(std::vector<std::uint8_t> &out, std::uint32_t v) {
	for (int i = 0; i < 4; ++i) {
		out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
	}
}

std::uint32_t get32(std::span<const std::uint8_t> b, std::size_t at) {
	return static_cast<std::uint32_t>(b[at]) | static_cast<std::uint32_t>(b[at + 1]) << 8 |
		   static_cast<std::uint32_t>(b[at + 2]) << 16 | static_cast<std::uint32_t>(b[at + 3]) << 24;
}

// shown, bank, index, page, pages, letters, wait, first, sped (0xFF none), held; then the wild state's length and bytes
constexpr std::size_t kBoxBytes = 15;
// SavedPhrase at the state's end: four u16s, then two u32s; then 299's signature's mark (0 for none) and its bytes,
// zeros for none; then the egg cycle's steps.
constexpr std::size_t kPhraseOnlyBytes = 16, kPhraseBytes = kPhraseOnlyBytes + 1 + formats::signatureBytes + 1;

}  // namespace

std::vector<std::uint8_t> Game::save() const {
	// The field's bytes after their length, the scripts' after theirs, then the message box.
	const std::vector<std::uint8_t> field = sim::save(state_), scripts = script::save(scripts_);
	std::vector<std::uint8_t> out;
	put32(out, static_cast<std::uint32_t>(field.size()));
	out.insert(out.end(), field.begin(), field.end());
	put32(out, static_cast<std::uint32_t>(scripts.size()));
	out.insert(out.end(), scripts.begin(), scripts.end());
	const script::Message m = box_.shown.value_or(script::Message{});
	out.push_back(box_.shown ? 1 : 0);
	for (const std::uint16_t v : {m.bank, m.index, box_.page, box_.pages, box_.letters}) {
		out.push_back(static_cast<std::uint8_t>(v));
		out.push_back(static_cast<std::uint8_t>(v >> 8));
	}
	out.push_back(box_.wait);
	out.push_back(box_.first ? 1 : 0);
	out.push_back(box_.sped.value_or(0xFF));
	out.push_back(box_.held ? 1 : 0);
	const std::vector<std::uint8_t> wild = sim::wild::save(wild_), held = sim::mart::saveHoldings(goodsHeld_);
	put32(out, static_cast<std::uint32_t>(wild.size()));
	out.insert(out.end(), wild.begin(), wild.end());
	put32(out, static_cast<std::uint32_t>(held.size()));
	out.insert(out.end(), held.begin(), held.end());
	for (const std::uint16_t w : phrase_.phrase) {
		out.push_back(static_cast<std::uint8_t>(w));
		out.push_back(static_cast<std::uint8_t>(w >> 8));
	}
	put32(out, phrase_.greetings);
	put32(out, phrase_.trendy);
	out.push_back(signature_ ? 1 : 0);
	const Signature none{};
	const Signature &signature = signature_ ? *signature_ : none;
	out.insert(out.end(), signature.begin(), signature.end());
	out.push_back(eggSteps_);
	return out;
}

rom::Result<void> Game::load(std::span<const std::uint8_t> bytes) {
	const auto fail = [](const std::string &why) { return std::unexpected(Error{"a game's state: " + why}); };
	if (bytes.size() < 4) {
		return fail("cut off before its field's length");
	}
	const std::uint32_t fieldLength = get32(bytes, 0);
	if (fieldLength > bytes.size() - 4 || bytes.size() - 4 - fieldLength < 4) {
		return fail("its field's length passes the end");
	}
	const std::size_t scriptsAt = 8 + std::size_t{fieldLength};
	const std::uint32_t scriptsLength = get32(bytes, scriptsAt - 4);
	if (scriptsLength > bytes.size() - scriptsAt || bytes.size() - scriptsAt - scriptsLength < kBoxBytes + 4) {
		return fail("its scripts' length does not leave the message box");
	}
	const std::size_t wildAt = scriptsAt + scriptsLength + kBoxBytes + 4;
	const std::uint32_t wildLength = get32(bytes, wildAt - 4);
	if (wildLength > bytes.size() - wildAt || bytes.size() - wildAt - wildLength < 4) {
		return fail("its wild state's length does not leave the goods held");
	}
	const std::size_t heldAt = wildAt + wildLength + 4;
	if (bytes.size() - heldAt < kPhraseBytes || get32(bytes, heldAt - 4) != bytes.size() - heldAt - kPhraseBytes) {
		return fail("its goods held's length does not reach the phrase at the end");
	}
	const std::size_t phraseAt = bytes.size() - kPhraseBytes;
	SavedPhrase phrase;
	for (std::size_t i = 0; i < phrase.phrase.size(); ++i) {
		phrase.phrase[i] = static_cast<std::uint16_t>(bytes[phraseAt + 2 * i] | bytes[phraseAt + 2 * i + 1] << 8);
	}
	phrase.greetings = get32(bytes, phraseAt + 2 * phrase.phrase.size());
	phrase.trendy = get32(bytes, phraseAt + 2 * phrase.phrase.size() + 4);
	const std::size_t signatureAt = phraseAt + kPhraseOnlyBytes;
	if (bytes[signatureAt] > 1) {
		return fail("the signature's mark is neither 0 nor 1");
	}
	std::optional<Signature> signature;
	if (bytes[signatureAt] == 1) {
		signature.emplace();
		std::ranges::copy(bytes.subspan(signatureAt + 1, formats::signatureBytes), signature->begin());
	}
	const std::uint8_t eggSteps = bytes[signatureAt + 1 + formats::signatureBytes];
	if (eggSteps >= sim::eggs::kCycleSteps) {
		return fail("the egg cycle's steps are past its length");
	}
	auto wild = sim::wild::load(bytes.subspan(wildAt, wildLength));
	if (!wild) {
		return fail(wild.error().message);
	}
	auto held = sim::mart::loadHoldings(bytes.subspan(heldAt, phraseAt - heldAt));
	if (!held) {
		return fail(held.error().message);
	}
	auto field = sim::load(bytes.subspan(4, fieldLength));
	if (!field) {
		return fail(field.error().message);
	}
	auto scripts = script::load(bytes.subspan(scriptsAt, scriptsLength));
	if (!scripts) {
		return fail(scripts.error().message);
	}
	const auto b = bytes.subspan(scriptsAt + scriptsLength);
	const auto u16 = [&](std::size_t at) { return static_cast<std::uint16_t>(b[at] | b[at + 1] << 8); };
	MessageBox box;
	if (b[0] > 1) {
		return fail("the message box's mark is neither 0 nor 1");
	}
	if (b[0] == 1) {
		box.shown = script::Message{u16(1), u16(3)};
	}
	box.page = u16(5);
	box.pages = u16(7);
	box.letters = u16(9);
	box.wait = b[11];
	box.first = b[12] != 0;
	if (b[13] != 0xFF) {
		box.sped = b[13];
	}
	box.held = b[14] != 0;
	if (b[12] > 1 || b[14] > 1 || (box.sped && *box.sped > kSpedAfter)) {
		return fail("the message box's printing marks are out of range");
	}
	if (box.shown) {
		auto buffers = buffersOf(*scripts);
		if (!buffers) {
			return fail(buffers.error().message);
		}
		box.buffers = std::move(*buffers);
	}
	if (box.pages == 0 || box.page >= box.pages || box.shown != scripts->message) {
		return fail("the message box's page is outside its message, or another message than the scripts'");
	}
	auto breaks = breaksOf(box);
	if (!breaks) {
		return fail(breaks.error().message);
	}
	box.breaks = std::move(*breaks);
	if (box.letters > box.breaks.size()) {
		return fail("the message box has printed more letters than its page holds");
	}
	if (wild->party.size() > 6) {
		return fail("its party has more than six");
	}
	goodsHeld_ = std::move(*held);
	phrase_ = phrase;
	signature_ = signature;
	eggSteps_ = eggSteps;
	state_ = std::move(*field);
	scripts_ = std::move(*scripts);
	box_ = box;
	box_.frame = frameOf(scripts_.options);
	wild_ = std::move(*wild);
	return {};
}

rom::Result<void> applyItems(sim::bag::Bag &bag, std::span<const std::uint8_t> pockets,
							 std::span<const script::ItemChange> changes) {
	for (const script::ItemChange &c : changes) {
		auto done = c.take ? sim::bag::take(bag, pockets, c.item, c.n) : sim::bag::add(bag, pockets, c.item, c.n);
		if (!done) {
			return done;
		}
	}
	return {};
}

void giveBag(script::Input &input, const sim::bag::Bag &bag, std::span<const std::uint8_t> pockets) {
	input.itemCount = [&bag, pockets](std::uint16_t item, std::span<const script::ItemChange> pending)
		-> rom::Result<std::optional<std::uint16_t>> {
		sim::bag::Bag now = bag;
		if (auto applied = applyItems(now, pockets, pending); !applied) {
			return std::unexpected(applied.error());
		}
		auto held = sim::bag::count(now, pockets, item);
		if (!held) {
			return std::unexpected(held.error());
		}
		return *held != 0 ? std::optional<std::uint16_t>{*held} : std::nullopt;
	};
	// Items past the table read as item 0, as the game reads them (script-commands/100-199.md, Commands 127 and 128).
	input.itemPocket = [pockets](std::uint16_t item) -> rom::Result<std::uint8_t> {
		if (pockets.empty()) {
			return std::unexpected(Error{"there is no item table"});
		}
		return pockets[item < pockets.size() ? item : 0];
	};
	input.itemRoom = [&bag, pockets](std::uint16_t item, std::uint16_t n,
									 std::span<const script::ItemChange> pending) -> rom::Result<bool> {
		sim::bag::Bag now = bag;
		if (auto applied = applyItems(now, pockets, pending); !applied) {
			return std::unexpected(applied.error());
		}
		return sim::bag::room(now, pockets, item, n);
	};
}

rom::Result<SoundLengths> soundLengths(const fs::Tree &tree) {
	auto data = tree.file("data/sound/pl_sound_data.sdat");
	if (!data) {
		return std::unexpected(Error{"the sound archive: " + data.error().message});
	}
	auto archive = formats::sound::Archive::read(*data);
	if (!archive) {
		return std::unexpected(Error{"the sound archive: " + archive.error().message});
	}
	// Each sound and cry is walked once, when first asked for: a sequence that loops takes a while to be found endless.
	struct Lengths {
		formats::sound::Archive archive;
		std::map<std::uint16_t, std::optional<script::SoundLength>> sounds, cries;
	};
	auto lengths = std::make_shared<Lengths>(Lengths{std::move(*archive), {}, {}});
	const auto measure = [lengths](std::size_t n, const formats::sound::NoteCycles &waves)
		-> rom::Result<std::optional<script::SoundLength>> {
		const auto &infos = lengths->archive.sequences();
		if (n >= infos.size() || !infos[n]) {
			return std::nullopt;
		}
		auto file = lengths->archive.file(infos[n]->file);
		auto sequence = file ? formats::sound::readSequence(*file) : std::unexpected(file.error());
		auto updates = sequence ? formats::sound::updatesToEnd(*sequence, waves) : std::unexpected(sequence.error());
		if (!updates) {
			return std::unexpected(Error{std::format("sound {}: {}", n, updates.error().message)});
		}
		return script::SoundLength{infos[n]->player, *updates};
	};
	const auto cached = [](auto &known, std::uint16_t key, auto &&make) -> rom::Result<std::optional<script::SoundLength>> {
		if (auto found = known.find(key); found != known.end()) {
			return found->second;
		}
		auto made = make();
		if (made) {
			known.emplace(key, *made);
		}
		return made;
	};
	SoundLengths out;
	out.sounds = [lengths, measure, cached](std::uint16_t n) {
		return cached(lengths->sounds, n, [&] { return measure(n, {}); });
	};
	out.cries = [lengths, measure, cached](std::uint16_t species) {
		return cached(lengths->cries, species, [&] {
			return measure(formats::sound::crySequence,
						   formats::sound::waveCycles(lengths->archive, formats::sound::cryBank(species)));
		});
	};
	return out;
}

namespace {

// Bit X when party member X is in `saved` by personality and `marked` says so of its entry.
template <class Marked>
std::uint8_t savedSlots(std::span<const sim::battle::Battler> party, std::span<const formats::PartyMember> saved,
						Marked marked) {
	std::uint8_t out = 0;
	for (std::size_t slot = 0; slot < party.size(); ++slot) {
		const auto found = std::ranges::find(saved, party[slot].personality, &formats::PartyMember::personality);
		if (found != saved.end() && marked(*found)) {
			out = static_cast<std::uint8_t>(out | 1u << slot);
		}
	}
	return out;
}

}  // namespace

std::uint8_t partyEventSlots(std::span<const sim::battle::Battler> party, std::span<const formats::PartyMember> saved) {
	constexpr std::size_t kEventAt = 0x18;  // section B (script-commands/800-899.md, Command 811)
	constexpr std::uint8_t kEventBit = 0x01;
	return savedSlots(party, saved,
					  [](const formats::PartyMember &m) { return (m.section(1)[kEventAt] & kEventBit) != 0; });
}

std::vector<std::array<std::uint32_t, 3>> partyRibbonWords(std::span<const sim::battle::Battler> party,
															 std::span<const formats::PartyMember> saved,
															 std::span<const script::RibbonKept> kept) {
	std::vector<std::array<std::uint32_t, 3>> out;
	for (const sim::battle::Battler &member : party) {
		std::array<std::uint32_t, 3> words{};
		const auto found = std::ranges::find(saved, member.personality, &formats::PartyMember::personality);
		for (std::size_t r = 0; r < kRibbonWords.size() && found != saved.end(); ++r) {
			const auto &bytes = found->section(kRibbonWords[r].first);
			for (std::size_t b = 0; b < sizeof(std::uint32_t); ++b) {
				words[r] |= static_cast<std::uint32_t>(bytes[kRibbonWords[r].second + b]) << (8 * b);
			}
		}
		for (const script::RibbonKept &k : kept) {
			if (const auto bit = script::ribbonBit(k.field); bit && k.personality == member.personality) {
				words[bit->run] |= 1u << bit->bit;
			}
		}
		out.push_back(words);
	}
	return out;
}

std::uint8_t partyRibbonCount(std::span<const sim::battle::Battler> party, std::span<const formats::PartyMember> saved) {
	// Each run of ribbon bits: the section (A 0, B 1, C 2), the u32's offset in it, and the bits that are ribbons.
	struct Ribbons {
		std::size_t section;
		std::size_t at;
		std::uint32_t bits;
	};
	constexpr std::array<Ribbons, 3> kRibbons{{{0, 0x1C, 0x0FFFFFFFu}, {1, 0x14, 0xFFFFFFFFu}, {2, 0x18, 0x000FFFFFu}}};
	std::array<std::uint32_t, kRibbons.size()> held{};
	for (const sim::battle::Battler &member : party) {
		const auto found = std::ranges::find(saved, member.personality, &formats::PartyMember::personality);
		if (member.egg || found == saved.end()) {
			continue;
		}
		for (std::size_t r = 0; r < kRibbons.size(); ++r) {
			const auto &bytes = found->section(kRibbons[r].section);
			std::uint32_t word = 0;
			for (std::size_t b = 0; b < sizeof word; ++b) {
				word |= static_cast<std::uint32_t>(bytes[kRibbons[r].at + b]) << (8 * b);
			}
			held[r] |= word & kRibbons[r].bits;
		}
	}
	int count = 0;
	for (const std::uint32_t h : held) {
		count += std::popcount(h);
	}
	return static_cast<std::uint8_t>(count);
}

std::uint8_t partyBadSlots(std::span<const sim::battle::Battler> party, std::span<const formats::PartyMember> saved) {
	constexpr std::uint16_t kBadBit = 0x04;  // the entry's word at + 4 (script-commands/600-699.md, Command 695)
	return savedSlots(party, saved, [](const formats::PartyMember &m) { return (m.flags & kBadBit) != 0; });
}

std::vector<std::uint16_t> paddedDigits(const script::BufferNumber &number) {
	constexpr std::uint16_t kDigitZero = 0x121, kSpace = 0x1E2;  // the font's '0' and space (text.md, Characters)
	constexpr std::uint32_t kBase = 10;
	std::vector<std::uint16_t> out;
	std::uint32_t value = number.value;
	do {
		out.insert(out.begin(), static_cast<std::uint16_t>(kDigitZero + value % kBase));
		value /= kBase;
	} while (value != 0);
	if (number.pad != script::NumberPad::None && out.size() < number.digits) {
		const std::uint16_t fill = number.pad == script::NumberPad::Spaces ? kSpace : kDigitZero;
		out.insert(out.begin(), number.digits - out.size(), fill);
	}
	return out;
}

bool serveAtOnce(script::ScriptState &scripts) {
	scripts.tramRide.reset();
	if (scripts.towerRecord && scripts.towerRecord->a != 0) {
		scripts.towerRecord.reset();
	}
	if (scripts.screen != script::Screen::Overlay121 && scripts.screen != script::Screen::Phrase &&
		scripts.screen != script::Screen::Autograph && scripts.screen != script::Screen::GameClear &&
		scripts.screen != script::Screen::Hatch) {
		// 800's swirl is drawn and the runner ends it; 782's, 299's and 428's are served (closePhrase, closeAutograph,
		// closeHatch); 176's game clear is never left (Game::step)
		scripts.screen.reset();
	}
	// 176's game clear (script-commands/100-199.md, Command 176): as its screen opens, the party is healed and the game
	// saved; that save adds the Hall of Fame entry (Game::saveBytes).
	if (scripts.screen == script::Screen::GameClear && scripts.screenFrames == 0) {
		scripts.heal = true;
		scripts.saveAsked = true;
	}
	if (const auto sail = std::exchange(scripts.sail, std::nullopt)) {
		scripts.warpTo = script::WarpTo{sail->zone, sail->x, sail->z, sail->facing};
	}
	return std::exchange(scripts.extraSaveAsked, false);
}

std::uint16_t filledBoxSlots(const sim::wild::State &wild) {
	return static_cast<std::uint16_t>(std::ranges::count(wild.boxFilled, true));
}

std::vector<std::array<std::uint8_t, script::kConditions>> partyConditions(const sim::wild::State &wild) {
	std::vector<std::array<std::uint8_t, script::kConditions>> out;
	for (const sim::battle::Battler &member : wild.party) {
		const auto traded = std::ranges::find(wild.traded, member.personality, &sim::trade::Traded::personality);
		out.push_back(traded == wild.traded.end() ? std::array<std::uint8_t, script::kConditions>{} : traded->contest);
	}
	return out;
}

rom::Result<std::vector<std::uint32_t>> doorModels(const rom::Image &image) {
	auto bytes = rom::codeAt(image, kDoorModelTable, kDoorModelCount * sizeof(std::uint32_t));
	if (!bytes) {
		return std::unexpected(Error{"the door models: " + bytes.error().message});
	}
	std::vector<std::uint32_t> out;
	for (std::uint32_t i = 0; i < kDoorModelCount; ++i) {
		out.push_back(rom::le32(*bytes, i * sizeof(std::uint32_t)));
	}
	return out;
}

std::uint32_t battleResult(sim::wild::Outcome outcome) {
	switch (outcome) {
	case sim::wild::Outcome::Won:
		return script::battleEnd::kWon;
	case sim::wild::Outcome::Lost:
		return script::battleEnd::kLost;
	case sim::wild::Outcome::Ran:
		return script::battleEnd::kRan;
	case sim::wild::Outcome::Caught:
		return script::battleEnd::kCaught;
	}
	return script::battleEnd::kWon;
}

WalkwayPlace walkwayPlace(const sim::WalkwayProp &prop, float rotation) {
	constexpr float kTile = 16, kHalfTile = kTile / 2;
	constexpr float kQuarterTurn = std::numbers::pi_v<float> / 2;
	const bool aboutX = (prop.flags & kWalkwayAboutX) != 0;
	const float turns = (prop.flags & kWalkwayBack) != 0 ? -rotation : rotation;
	return {{static_cast<float>(prop.x) * kTile + kHalfTile, static_cast<float>(prop.y) * kTile + (aboutX ? kHalfTile : 0),
			 static_cast<float>(prop.z) * kTile + kHalfTile},
			(static_cast<float>(prop.flags & kWalkwayQuarters) + turns) * kQuarterTurn,
			aboutX};
}

float walkwayQuarters(const script::Walkways &walkways) {
	const auto rotation = static_cast<float>(walkways.rotation);
	if (!walkways.turn || walkways.turn->kind >= script::kWalkwayTurns) {
		return rotation;
	}
	// By 374's kind of turn: a quarter on, a quarter back, a half (script-commands/300-399.md, Command 374).
	constexpr std::array<int, script::kWalkwayTurns> kQuartersByTurn{1, -1, 2};
	const int quarters = kQuartersByTurn[walkways.turn->kind];
	const int steps = std::abs(quarters) * kWalkwayStepsPerQuarter;
	const int elapsed = walkways.turn->elapsed;
	const int done =
		elapsed < kWalkwayFirstStep ? 0 : std::min<int>((elapsed - kWalkwayFirstStep) / kWalkwayStepFrames + 1, steps);
	const int direction = quarters < 0 ? -1 : 1;
	return rotation - static_cast<float>(direction * (steps - done)) / static_cast<float>(kWalkwayStepsPerQuarter);
}

rom::Result<std::optional<std::uint16_t>> marshStep(script::ScriptState &scripts) {
	auto visiting = script::flag(scripts, script::kMarshFlag);
	if (!visiting) {
		return std::unexpected(Error{"the Great Marsh flag: " + visiting.error().message});
	}
	if (!*visiting) {
		return std::optional<std::uint16_t>{};
	}
	script::Marsh &marsh = scripts.marsh;
	if (marsh.balls == 0) {
		return std::optional{kMarshNoBallsScript};
	}
	marsh.steps = static_cast<std::uint16_t>(marsh.steps + 1);
	if (marsh.steps >= kMarshStepLimit) {
		return std::optional{kMarshTimeUpScript};
	}
	return std::optional<std::uint16_t>{};
}

rom::Result<script::TrainerKind> trainerKinds(const fs::Tree &tree) {
	auto trainers = tree.archive("poketool/trainer/trdata.narc");
	if (!trainers) {
		return std::unexpected(Error{"the trainers: " + trainers.error().message});
	}
	return [trainers = std::move(*trainers)](std::uint16_t index) -> std::optional<std::uint32_t> {
		auto m = trainers.member(index);
		if (!m || !rom::fits(*m, 0x10, 4)) {
			return std::nullopt;
		}
		return rom::le32(*m, 0x10);
	};
}

rom::Result<void> startFromSave(const formats::Save &save, PlayOptions &options) {
	if (save.zone > 0xFFFF) {
		return std::unexpected(Error{"the save's zone " + std::to_string(save.zone) + " is past 16 bits"});
	}
	if (save.facing > 3) {
		return std::unexpected(Error{"the save's facing " + std::to_string(save.facing) + " is none of the four"});
	}
	static_assert(formats::savedVariableCount == script::savedCount && formats::savedFlagBytes == script::savedFlagCount / 8);
	options.zone = static_cast<std::uint16_t>(save.zone);
	// Zone ids are 16 bits wide in the game's records; the high half is dropped as 512 drops it.
	options.previousZone = static_cast<std::uint16_t>(save.previousZone);
	options.returnPoint = save.returnPoint;
	options.fastGear = save.bikeGear != 0;
	options.registered = static_cast<std::uint16_t>(save.registeredItem);
	options.at = std::array<std::int32_t, 2>{save.x, save.y};
	options.facing = static_cast<sim::Facing>(save.facing);
	options.playerName = save.name;
	options.rivalName = save.rivalName;
	options.scripts = {};
	options.scripts.saved = save.variables;
	options.scripts.flags = save.flags;
	options.scripts.gender = save.gender;
	options.scripts.look = save.look;
	options.scripts.options = save.options;
	options.scripts.specialSlot = save.specialSlot;
	options.scripts.coins = save.coins;
	options.party.clear();
	options.trainerId = save.trainerId;
	options.money = save.money;
	options.badges = save.badges;
	options.infected = std::ranges::any_of(save.party, [](const formats::PartyMember &m) { return m.section(3)[0x1A] != 0; });
	options.respawn = save.respawn;
	options.repel = save.repel;
	options.eggSteps = save.eggSteps;
	options.bag = save.pockets;
	options.startSave = save;
	options.dexCaught = save.dexCaught;
	options.dexSeen = save.dexSeen;
	options.scripts.dexGiven = save.dexGiven != 0;
	options.scripts.dexGenders = save.dexGenders != 0;
	options.scripts.dexLanguages = save.dexLanguages != 0;
	options.scripts.section7Mark = save.dexNational;
	options.scripts.profileMark = save.profileMark;
	options.scripts.clearMark = save.clearMark;
	// A new game has no records section yet: every record is 0 (trainer-card.md, Records).
	if (std::ranges::any_of(save.records, [](std::uint8_t b) { return b != 0; })) {
		auto records = formats::readRecords(save.records);
		if (!records) {
			return std::unexpected(Error{records.error().message});
		}
		std::ranges::copy(*records, options.scripts.records.begin());
		options.scripts.score = std::min((*records)[script::kScoreRecord], script::kScoreMax);
	}
	std::ranges::transform(save.accessories, options.scripts.accessories.begin(),
	                       [](std::uint8_t n) { return std::min(n, script::kAccessoryMax); });
	options.scripts.backdrops = save.backdrops;
	options.playTime = {.hours = save.playHours, .minutes = save.playMinutes, .seconds = save.playSeconds};
	options.currentBox = static_cast<std::uint8_t>(save.currentBox);
	for (std::size_t i = 0; i < save.boxes.size() && i < options.boxFilled.size(); ++i) {
		options.boxFilled[i] = save.boxes[i].has_value();
	}
	for (const formats::PartyMember &m : save.party) {
		sim::battle::Battler b;
		b.species = m.species();
		b.level = m.level();
		b.attack = m.stat(0);
		b.defence = m.stat(1);
		b.speed = m.stat(2);
		b.spAttack = m.stat(3);
		b.spDefence = m.stat(4);
		b.hp = m.hp();
		b.maxHp = m.maxHp();
		for (std::size_t i = 0; i < 4; ++i) {
			b.moves[i] = m.move(i);
			b.pp[i] = m.pp(i);
		}
		b.personality = m.personality;
		b.ivs = m.ivs();
		b.experience = m.experience();
		b.trainerId = m.trainerId();
		b.nickname = m.nickname();
		constexpr std::size_t kHeldItemAt = 0x02, kFriendshipAt = 0x0C;  // section A (saves.md, Party entry)
		b.item = static_cast<std::uint16_t>(m.section(0)[kHeldItemAt] | m.section(0)[kHeldItemAt + 1] << 8);
		b.friendship = m.section(0)[kFriendshipAt];
		b.egg = m.egg();
		for (std::size_t i = 0; i < 6; ++i) {
			b.effort[i] = m.effort(i);
		}
		// The ability (A + 0x0D) and the form (B + 0x18 bits 3-7) (saves.md, Party entry).
		constexpr std::size_t kAbilityAt = 0x0D, kFormAt = 0x18;
		constexpr unsigned kFormShift = 3;
		b.ability = m.section(0)[kAbilityAt];
		b.form = static_cast<std::uint8_t>(m.section(1)[kFormAt] >> kFormShift);
		if (b.hp > b.maxHp) {
			return std::unexpected(Error{"the save's party has a Pokémon with more HP than its maximum"});
		}
		options.party.push_back(b);
	}
	return {};
}

rom::Result<void> Game::reload() {
	auto field = sim::Field::load(rules_, *world_);
	if (!field) {
		return std::unexpected(field.error());
	}
	field_ = std::move(*field);
	return {};
}

std::uint16_t padHeld(const sim::FieldInput &input) {
	std::uint16_t keys = 0;
	if (input.dx > 0) {
		keys |= script::pad::right;
	} else if (input.dx < 0) {
		keys |= script::pad::left;
	}
	if (input.dz > 0) {
		keys |= script::pad::down;
	} else if (input.dz < 0) {
		keys |= script::pad::up;
	}
	if (input.run) {
		keys |= script::pad::b;
	}
	return keys;
}

std::uint16_t padPressed(const sim::FieldInput &now, const sim::FieldInput &before, bool confirm) {
	return static_cast<std::uint16_t>((padHeld(now) & ~padHeld(before)) | (confirm ? script::pad::a : 0));
}

std::size_t characterFrame(const sim::FieldState &state, std::size_t frames) {
	std::size_t group = 0;
	switch (state.facing) {
	case sim::Facing::Up: group = 0; break;
	case sim::Facing::Down: group = 1; break;
	case sim::Facing::Left: group = 2; break;
	case sim::Facing::Right: group = 3; break;
	}
	if (frames < 4) {
		return 0;
	}
	if (frames < 16) {
		return group;
	}
	// The field's animation counter picks the picture: its frame / 4 within the facing's group, of the run's groups
	// from 16 (play.md, "Which frame, when"). Standing between two held run steps shows the walk's standing picture.
	const bool standing = state.motion == sim::Motion::Stand;
	const bool running = state.cycle >= 16 && !standing && frames >= 32;
	const std::size_t frame = standing ? (state.cycle % 16u) / 8u * 8u : state.cycle % 16u;
	return (running ? 16 : 0) + group * 4 + frame / 4;
}

sim::FieldInput Tour::next(const sim::FieldState &state) {
	static constexpr std::array<std::array<std::int8_t, 2>, 4> kWays{{{0, -1}, {1, 0}, {0, 1}, {-1, 0}}};
	if ((state.motion == sim::Motion::Bump && state.frame == 0) || ++held_ >= 256) {
		seed_ = seed_ * 1103515245u + 12345u;  // a fixed sequence of turns, not the game's randomness
		way_ = (way_ + 1 + (seed_ >> 16) % 3) % 4;
		held_ = 0;
	}
	const auto &way = kWays[way_];
	return {way[0], way[1], true};
}

namespace {

// A made texture nothing draws or keeps: only the map of made ones holds it.
constexpr auto unused = [](const auto &entry) { return entry.second.use_count() == 1; };

std::array<float, 3> units(const std::array<std::int32_t, 3> &p) {
	return {static_cast<float>(p[0]) / 4096, static_cast<float>(p[1]) / 4096, static_cast<float>(p[2]) / 4096};
}

}  // namespace

std::array<float, 3> focusOf(const sim::FieldState &state) {
	return units(sim::position(state));
}

std::array<float, 3> focusOf(const sim::Person &person) {
	return units(sim::position(person));
}

std::size_t characterFrame(const sim::Person &person, std::size_t frames) {
	sim::FieldState as;
	as.facing = person.facing;
	as.motion = person.motion;
	as.frame = person.frame;
	as.length = person.length;
	as.cycle = person.cycle;
	return characterFrame(as, frames);
}

namespace {

// FNV-1a over an image's size, wrapping and texels: two images with the same key are the same texture.
std::uint64_t keyOf(const assets::ZoneImage &image) {
	std::uint64_t key = 14695981039346656037ull;
	const auto mix = [&](std::uint64_t v) { key = (key ^ v) * 1099511628211ull; };
	mix(image.image.width);
	mix(image.image.height);
	mix(image.clampS && image.clampT ? 1 : 0);
	for (const std::uint8_t b : image.image.rgba) {
		mix(b);
	}
	return key;
}

double msSince(std::chrono::steady_clock::time_point began) {
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
}

}  // namespace

rom::Result<std::unique_ptr<PlayDrawing>> PlayDrawing::create(render::Renderer &renderer, const rom::Image &image,
															  const fs::Tree &tree, cache::Store *store,
															  const PlayOptions &options) {
	auto out = std::make_unique<PlayDrawing>(Made{}, renderer, image, tree, store);
	auto grids = sim::romFieldSource(image);
	if (!grids) {
		return std::unexpected(grids.error());
	}
	out->grids_ = std::move(*grids);
	auto tileSource = sim::romFieldSource(image);
	if (!tileSource) {
		return std::unexpected(tileSource.error());
	}
	out->tiles_ = std::make_unique<sim::FieldWorld>(std::move(*tileSource));
	auto looks = assets::readLooks(image, tree);
	if (!looks) {
		return std::unexpected(looks.error());
	}
	out->looks_ = std::move(*looks);
	auto boards = assets::readBoards(image, tree);
	if (!boards) {
		return std::unexpected(boards.error());
	}
	out->boards_ = std::move(*boards);
	auto models = assets::characterModels(tree);
	if (!models) {
		return std::unexpected(models.error());
	}
	out->models_ = std::move(*models);
	out->playerLook_ = options.look;
	auto doors = doorModels(image);
	if (!doors) {
		return std::unexpected(doors.error());
	}
	out->doorModels_ = std::move(*doors);
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto banks = tree.archive("msgdata/pl_msg.narc");
	if (!fonts || !banks) {
		return std::unexpected(Error{"the message box: " + (fonts ? banks.error() : fonts.error()).message});
	}
	auto fontFile = fonts->member(0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	if (!font) {
		return std::unexpected(Error{"the font: " + font.error().message});
	}
	out->font_ = std::move(*font);
	for (std::uint8_t f = 0; f < kFrameStyles; ++f) {
		auto art = readMessageArt(tree, f);
		if (!art) {
			return std::unexpected(art.error());
		}
		out->arts_[f] = std::move(*art);
	}
	out->banks_ = std::move(*banks);
	const auto member = out->looks_.find(options.look);
	if (member == out->looks_.end()) {
		return std::unexpected(Error{"no look " + std::to_string(options.look) + " in the look table"});
	}
	auto player = assets::loadLook(tree, store, member->second, out->models_);
	if (!player) {
		return std::unexpected(Error{"the player's character: " + player.error().message});
	}
	auto frames = out->framesOf(*player);
	if (!frames) {
		return std::unexpected(frames.error());
	}
	if (frames->empty()) {
		return std::unexpected(Error{"the player's character is not one textured quad a frame"});
	}
	out->characters_[options.look] = std::move(*frames);
	constexpr std::uint16_t boy = 0, boySaving = 198;
	if (options.look == boy) {
		const auto saving = out->looks_.find(boySaving);
		auto look = saving != out->looks_.end() ? assets::loadLook(tree, store, saving->second, out->models_)
												 : std::unexpected(Error{"no look 198 in the look table"});
		auto savingFrames = look ? out->framesOf(*look) : std::unexpected(look.error());
		if (!savingFrames || savingFrames->empty()) {
			return std::unexpected(Error{"the saving look: " + (savingFrames ? std::string("no frames") : savingFrames.error().message)});
		}
		out->characters_[boySaving] = std::move(*savingFrames);
		out->savingLook_ = boySaving;
	}
	if (const auto seatedLook = surfLookOf(options.look)) {
		const auto seated = out->looks_.find(*seatedLook);
		auto surfing = seated != out->looks_.end() ? assets::loadLook(tree, store, seated->second, out->models_)
												   : std::unexpected(Error{"no look " + std::to_string(*seatedLook) + " in the look table"});
		auto surfingFrames = surfing ? out->framesOf(*surfing) : std::unexpected(surfing.error());
		if (!surfingFrames || surfingFrames->empty()) {
			return std::unexpected(Error{"the surfing look: " + (surfingFrames ? std::string("no frames") : surfingFrames.error().message)});
		}
		out->characters_[*seatedLook] = std::move(*surfingFrames);
		out->surfLook_ = seatedLook;
	}
	if (const auto bikeLook = bikeLookOf(options.look)) {
		const auto riding = out->looks_.find(*bikeLook);
		auto bike = riding != out->looks_.end() ? assets::loadLook(tree, store, riding->second, out->models_)
												: std::unexpected(Error{"no look " + std::to_string(*bikeLook) + " in the look table"});
		auto bikeFrames = bike ? out->framesOf(*bike) : std::unexpected(bike.error());
		if (!bikeFrames || bikeFrames->empty()) {
			return std::unexpected(Error{"the bike's look: " + (bikeFrames ? std::string("no frames") : bikeFrames.error().message)});
		}
		out->characters_[*bikeLook] = std::move(*bikeFrames);
		out->bikeLook_ = bikeLook;
	}
	return out;
}

PlayDrawing::~PlayDrawing() {
	if (worker_.valid()) {
		worker_.wait();  // it reads the ROM, tree and store, which may go after this
	}
}

rom::Result<std::vector<PlayDrawing::Frame>> PlayDrawing::framesOf(const assets::Character &character) {
	std::vector<Frame> frames;
	for (const assets::ZoneScene &scene : character.frames) {
		auto frame = frameOf(scene);
		if (!frame) {
			return std::unexpected(frame.error());
		}
		frames.push_back(std::move(*frame));
	}
	return frames;
}

rom::Result<PlayDrawing::Frame> PlayDrawing::frameOf(const assets::ZoneScene &scene, bool board) {
	Frame frame;
	// A billboard is one textured quad; anything else is a model in its own right (a board, a rock).
	frame.billboard = !board && scene.vertices.size() == 4 && scene.indices.size() == 6 && scene.batches.size() == 1 &&
					  scene.batches[0].image.has_value();
	for (const assets::ZoneVertex &v : scene.vertices) {
		frame.vertices.push_back({v.position, v.color, v.uv});
	}
	frame.indices = scene.indices;
	std::vector<std::shared_ptr<const render::Texture>> textures;
	for (const assets::ZoneImage &picture : scene.images) {
		auto texture = renderer_.makeTexture({{picture.image.width, picture.image.height}, picture.image.rgba},
											 {render::Filter::Nearest, frame.billboard || (picture.clampS && picture.clampT)});
		if (!texture) {
			return std::unexpected(Error{texture.error().message});
		}
		textures.push_back(std::make_shared<const render::Texture>(std::move(*texture)));
	}
	for (const assets::ZoneBatch &b : scene.batches) {
		frame.parts.push_back(
			{b.first, b.count, b.image ? textures.at(*b.image) : nullptr, frame.billboard || b.blend, b.polygonId});
	}
	return frame;
}

rom::Result<std::vector<PlayDrawing::Frame>> PlayDrawing::framesOfGroups(const assets::ZoneScene &scene) {
	auto whole = frameOf(scene, true);
	if (!whole) {
		return std::unexpected(whole.error());
	}
	std::vector<Frame> frames;
	for (std::size_t i = 0; i < scene.batches.size(); ++i) {
		const std::size_t group = scene.batches[i].group.value_or(0);
		if (frames.size() <= group) {
			frames.resize(group + 1);
		}
		Frame &frame = frames[group];
		if (frame.vertices.empty()) {
			frame.vertices = whole->vertices;
			frame.billboard = false;
		}
		const Frame::Part &part = whole->parts[i];
		const auto first = static_cast<std::uint32_t>(frame.indices.size());
		frame.indices.insert(frame.indices.end(), whole->indices.begin() + part.first,
							 whole->indices.begin() + part.first + part.count);
		frame.parts.push_back({first, part.count, part.texture, part.blend, part.polygonId});
	}
	return frames;
}

rom::Result<void> PlayDrawing::drawWalkways(std::uint16_t zone) {
	if (!shownWalkways_ || shownWalkways_->room >= script::kWalkwayRooms) {
		return {};
	}
	if (!walkwayRooms_) {
		auto read = sim::readWalkways(image_);
		if (!read) {
			return std::unexpected(Error{read.error().message});
		}
		walkwayRooms_ = std::move(*read);
	}
	const sim::WalkwayRoom &room = (*walkwayRooms_)[shownWalkways_->room];
	if (walkwayZone_ != zone) {
		assets::ZoneOptions options;
		options.cells = false;
		for (const sim::WalkwayProp &p : room.props) {
			if (!std::ranges::contains(options.props, p.model)) {
				options.props.push_back(p.model);
			}
		}
		auto loaded = assets::loadZone(image_, tree_, store_, zone, options);
		if (!loaded) {
			return std::unexpected(Error{"the walkways in zone " + std::to_string(zone) + ": " + loaded.error().message});
		}
		walkwayFrames_.clear();
		for (const assets::ZoneProp &prop : loaded->props) {
			auto frame = frameOf(prop.scene.front(), true);
			if (!frame) {
				return std::unexpected(frame.error());
			}
			walkwayFrames_.emplace_back(prop.model, std::move(*frame));
		}
		walkwayZone_ = zone;
	}
	for (const sim::WalkwayProp &p : room.props) {
		const auto frame = std::ranges::find(walkwayFrames_, p.model, &std::pair<std::uint32_t, Frame>::first);
		if (frame == walkwayFrames_.end()) {
			continue;  // refused when loaded, with a note
		}
		const WalkwayPlace place = walkwayPlace(p, walkwayQuarters(*shownWalkways_));
		const float c = std::cos(place.angle), s = std::sin(place.angle);
		addFrame(frame->second, [&](render::Vertex v) {
			auto &[x, y, z] = v.position;
			if (place.aboutX) {
				v.position = {x, y * c - z * s, y * s + z * c};
			} else {
				v.position = {x * c + z * s, y, -x * s + z * c};
			}
			for (std::size_t k = 0; k < place.at.size(); ++k) {
				v.position[k] += place.at[k];
			}
			return v;
		}, batches_);
	}
	return {};
}

rom::Result<void> PlayDrawing::drawBreak(const sim::FieldState &state) {
	if (!shownBreak_ || shownBreak_->kind >= script::breakKinds) {
		return {};
	}
	const std::uint8_t kind = shownBreak_->kind;
	// Its billboards face the camera as it is when the frames are made.
	if (breakCamera_ != camera_.offset) {
		breakFrames_.clear();
		breakCamera_ = camera_.offset;
	}
	if (!breakFrames_.contains(kind)) {
		const auto &o = camera_.offset;
		const float length = std::hypot(o[1], o[2]), distance = std::hypot(o[0], o[1], o[2]);
		convert::ViewAxes view;
		view.back = {o[0] / distance, o[1] / distance, o[2] / distance};
		view.up = {0, o[2] / length, -o[1] / length};
		view.right = {view.up[1] * view.back[2] - view.up[2] * view.back[1], view.up[2] * view.back[0] - view.up[0] * view.back[2],
					  view.up[0] * view.back[1] - view.up[1] * view.back[0]};
		// Cut's model and animations, and Rock Smash's, which kind 2 shares (field-moves.md, Break).
		static constexpr std::uint32_t cut[] = {0, 1, 2}, rock[] = {4, 5, 6, 7};
		auto scene = kind == 0 ? assets::loadPosedModel(tree_, store_, kBreakArchive, 3, cut, &view)
							   : assets::loadPosedModel(tree_, store_, kBreakArchive, 8, rock, &view);
		if (!scene) {
			return std::unexpected(Error{std::string("break: ") + scene.error().message});
		}
		auto frames = framesOfGroups(*scene);
		if (!frames) {
			return std::unexpected(frames.error());
		}
		breakFrames_[kind] = std::move(*frames);
	}
	const std::vector<Frame> &frames = breakFrames_[kind];
	const auto frame = breakFrame(shownBreak_->elapsed, frames.size());
	if (!frame) {
		return {};
	}
	auto at = focusOf(state);
	const std::array<std::array<float, 2>, 4> faced{{{0, -16}, {0, 16}, {-16, 0}, {16, 0}}};
	const auto &step = faced[static_cast<std::size_t>(state.facing) & 3];
	at[0] += step[0];
	at[2] += step[1];
	// Its quads are billboards, brought toward the camera as a character's are, or the player would hide them.
	const float distance = std::hypot(camera_.offset[0], camera_.offset[1], camera_.offset[2]);
	for (std::size_t k = 0; k < 3; ++k) {
		at[k] += camera_.offset[k] / distance * kBillboardNearer;
	}
	const Frame &pose = frames[*frame];
	const auto base = static_cast<std::uint32_t>(vertices_.size());
	const auto first = static_cast<std::uint32_t>(indices_.size());
	for (render::Vertex v : pose.vertices) {
		for (std::size_t k = 0; k < 3; ++k) {
			v.position[k] += at[k];
		}
		vertices_.push_back(v);
	}
	for (const std::uint32_t i : pose.indices) {
		indices_.push_back(base + i);
	}
	for (const Frame::Part &part : pose.parts) {
		batches_.push_back({first + part.first, part.count, {part.texture.get(), part.blend ? render::Blend::Mix : render::Blend::None, part.polygonId}});
	}
	return {};
}

std::optional<std::uint16_t> surfLookOf(std::uint16_t walking) {
	const auto found = std::ranges::find(kSurfLooks, walking, &RideLook::walking);
	return found == kSurfLooks.end() ? std::nullopt : std::optional(found->riding);
}

std::optional<std::uint16_t> bikeLookOf(std::uint16_t walking) {
	const auto found = std::ranges::find(kBikeLooks, walking, &RideLook::walking);
	return found == kBikeLooks.end() ? std::nullopt : std::optional(found->riding);
}

float surfRise(std::uint64_t frames) {
	// 8 units, then a quarter unit every other frame up to 11 and back down.
	const auto step = static_cast<float>((frames / 2) % 24);
	return step <= 12 ? 8 + step / 4 : 11 - (step - 12) / 4;
}

float jumpHeight(std::uint16_t frame) {
	static constexpr float heights[] = {0, 6, 8, 10, 11, 12, 12, 12, 11, 10, 9, 8, 6, 4};
	const std::size_t pair = frame / 2u;  // frame 0 is the jump's first
	return pair < std::size(heights) ? heights[pair] : 0;
}

float hopHeight(std::uint16_t frame) {
	static constexpr float heights[] = {8, 11, 12, 11, 9, 6};
	const std::size_t pair = frame == 0 ? 0 : (frame - 1u) / 2u;  // frame 1 is the hop's first
	return pair < std::size(heights) ? heights[pair] : 0;
}

void PlayDrawing::addFrame(const Frame &frame, const std::function<render::Vertex(render::Vertex)> &place,
						   std::vector<render::Batch> &batches) {
	const auto base = static_cast<std::uint32_t>(vertices_.size());
	const auto first = static_cast<std::uint32_t>(indices_.size());
	for (const render::Vertex &v : frame.vertices) {
		vertices_.push_back(place(v));
	}
	for (const std::uint32_t i : frame.indices) {
		indices_.push_back(base + i);
	}
	for (const Frame::Part &part : frame.parts) {
		batches.push_back({first + part.first, part.count,
						   {part.texture.get(), part.blend ? render::Blend::Mix : render::Blend::None, part.polygonId}});
	}
}

rom::Result<std::optional<Reflection>> PlayDrawing::reflectionAt(std::uint16_t zone, std::int32_t x, std::int32_t z) {
	constexpr std::array<std::int32_t, 2> kOwnThenSouth{0, 1};
	constexpr std::int64_t kBehaviourMask = 0xFF;
	for (const std::int32_t south : kOwnThenSouth) {
		auto permission = tiles_->permission(zone, x, z + south);
		if (!permission) {
			return std::unexpected(permission.error());
		}
		if (*permission == sim::FieldWorld::none) {
			continue;
		}
		if (const auto kind = reflectionOn(static_cast<std::uint8_t>(*permission & kBehaviourMask))) {
			return kind;
		}
	}
	return std::nullopt;
}

void PlayDrawing::drawReflection(const Frame &frame, std::array<float, 3> feet, Reflection kind, std::uint64_t frames,
								 const std::array<float, 3> &up) {
	feet[1] -= kReflectionLooks[static_cast<std::size_t>(kind)].drop;
	feet[2] -= kReflectionBack;
	const float width = reflectionWidth(kind, frames);
	addFrame(frame, [&](render::Vertex v) {
		const auto [x, y, z] = v.position;
		v.position = {feet[0] + x * width - up[0] * y, feet[1] - up[1] * y, feet[2] - up[2] * y};
		for (std::size_t c = 0; c < render::kColorChannels; ++c) {
			v.color[c] = static_cast<std::uint8_t>(v.color[c] * kReflectionShade / kShadeFull);
		}
		return v;
	}, reflections_);
}

std::optional<Reflection> reflectionOn(std::uint8_t behaviour) {
	const auto found = std::ranges::find(kReflectiveTiles, behaviour, &ReflectiveTile::behaviour);
	return found == kReflectiveTiles.end() ? std::nullopt : std::optional(found->kind);
}

float reflectionWidth(Reflection kind, std::uint64_t frames) {
	if (!kReflectionLooks[static_cast<std::size_t>(kind)].wobbles) {
		return 1;
	}
	// A swing of 8 steps up, 16 down and 8 up again, one step every second frame.
	constexpr std::uint64_t kSwing = 8, kCycle = 4 * kSwing;
	constexpr float kStep = 1.0f / 64;
	const auto step = static_cast<float>((frames / 2) % kCycle);
	const auto swing = static_cast<float>(kSwing);
	return 1 + kStep * (step <= swing ? step : step <= 3 * swing ? 2 * swing - step : step - 4 * swing);
}

rom::Result<void> PlayDrawing::drawSurf(const sim::FieldState &state) {
	if (state.ride != sim::Ride::Surf) {
		rideAt_.reset();
		return {};
	}
	const bool hopping = state.motion == sim::Motion::Hop;
	if (!hopping) {
		rideAt_ = focusOf(state);
	} else if (!rideAt_) {
		const std::array<std::array<float, 2>, 4> faced{{{0, -16}, {0, 16}, {-16, 0}, {16, 0}}};
		const auto &step = faced[static_cast<std::size_t>(state.facing) & 3];
		auto at = focusOf(state);
		at[0] += step[0];
		at[2] += step[1];
		rideAt_ = at;
	}
	if (!surfRide_) {
		auto scene = assets::loadPosedModel(tree_, store_, kSurfArchive, kSurfRide);
		if (!scene) {
			return std::unexpected(Error{std::string("the surfing ride: ") + scene.error().message});
		}
		auto frames = framesOfGroups(*scene);
		if (!frames || frames->empty()) {
			return std::unexpected(frames ? Error{"the surfing ride has no frame"} : frames.error());
		}
		surfRide_ = std::move(*frames);
	}
	auto at = *rideAt_;
	at[1] += surfRise(state.frames);
	at[2] += kSurfRideSouth;
	// The model at rest faces up (-z); turned so that it faces the player's way.
	static constexpr std::array<std::array<float, 2>, 4> ways{{{0, -1}, {0, 1}, {-1, 0}, {1, 0}}};
	const auto [fx, fz] = ways[static_cast<std::size_t>(state.facing) & 3];
	const Frame &pose = surfRide_->front();
	const auto base = static_cast<std::uint32_t>(vertices_.size());
	const auto first = static_cast<std::uint32_t>(indices_.size());
	for (render::Vertex v : pose.vertices) {
		const float x = v.position[0], z = v.position[2];
		v.position[0] = -x * fz - z * fx;
		v.position[2] = x * fx - z * fz;
		for (std::size_t k = 0; k < 3; ++k) {
			v.position[k] += at[k];
		}
		vertices_.push_back(v);
	}
	for (const std::uint32_t i : pose.indices) {
		indices_.push_back(base + i);
	}
	for (const Frame::Part &part : pose.parts) {
		batches_.push_back({first + part.first, part.count, {part.texture.get(), part.blend ? render::Blend::Mix : render::Blend::None, part.polygonId}});
	}
	return {};
}

std::optional<std::size_t> breakFrame(std::uint16_t elapsed, std::size_t frames) {
	if (elapsed < kBreakFirstStep) {
		return std::nullopt;
	}
	// The first picture already shows the animation one step on.
	const std::size_t frame = static_cast<std::size_t>(elapsed - kBreakFirstStep) / 2 + 1;
	return frame < frames ? std::optional(frame) : std::nullopt;
}

rom::Result<const formats::Events *> PlayDrawing::eventsOf(std::uint16_t zone) {
	if (const auto found = events_.find(zone); found != events_.end()) {
		return &found->second;
	}
	auto events = assets::zoneEvents(image_, tree_, zone);
	if (!events) {
		return std::unexpected(events.error());
	}
	return &events_.emplace(zone, std::move(*events)).first->second;
}

rom::Result<std::vector<std::uint16_t>> PlayDrawing::newLooks(std::uint16_t zone) {
	auto events = eventsOf(zone);
	if (!events) {
		return std::unexpected(events.error());
	}
	std::set<std::uint16_t> looks;
	for (const formats::Person &p : (*events)->people) {
		if (!characters_.contains(p.look)) {
			looks.insert(p.look);
		}
	}
	return std::vector<std::uint16_t>(looks.begin(), looks.end());
}

rom::Result<PlayDrawing::Prepared> PlayDrawing::prepare(std::uint16_t zone, std::uint16_t grid, std::array<float, 3> around,
														std::vector<std::uint16_t> looks) const {
	Prepared out;
	out.grid = grid;
	out.around = around;
	assets::ZoneOptions options;
	options.around = std::array<float, 2>{around[0], around[2]};
	options.radius = kRadius;
	options.doors = doorModels_;
	options.doors.push_back(kAnimatedPropModel);
	options.doors.insert(options.doors.end(), kLiftModels.begin(), kLiftModels.end());
	auto scene = assets::loadZone(image_, tree_, store_, zone, options);
	if (!scene) {
		return std::unexpected(Error{"zone " + std::to_string(zone) + ": " + scene.error().message});
	}
	out.scene = std::move(*scene);
	for (const assets::ZoneImage &image : out.scene.images) {
		out.keys.push_back(keyOf(image));
	}
	for (const std::uint16_t look : looks) {
		const auto member = looks_.find(look);
		const auto board = boards_.find(look);
		if (member == looks_.end() && board == boards_.end()) {
			out.scene.notes.push_back("look " + std::to_string(look) + ": not in the look table; not drawn");
			out.characters.emplace(look, assets::Character{});
			continue;
		}
		auto character = board != boards_.end()
							 ? assets::loadCharacter(tree_, store_, assets::kBoardArchive, board->second.member, board->second.member)
							 : assets::loadLook(tree_, store_, member->second, models_);
		if (!character) {
			out.scene.notes.push_back("look " + std::to_string(look) + ": " + character.error().message + "; not drawn");
			out.characters.emplace(look, assets::Character{});
			continue;
		}
		out.characters.emplace(look, std::move(*character));
	}
	return out;
}

void PlayDrawing::start(std::uint16_t zone, std::uint16_t grid, std::array<float, 3> around) {
	auto looks = newLooks(zone);
	std::vector<std::uint16_t> wanted = looks ? std::move(*looks) : std::vector<std::uint16_t>{};
	working_ = std::pair{grid, around};
	// The worker only reads the ROM, the tree and the store, which this thread leaves alone until it is collected.
	worker_ = std::async(std::launch::async, [this, zone, grid, around, wanted = std::move(wanted)]() mutable {
		return prepare(zone, grid, around, std::move(wanted));
	});
}

rom::Result<std::optional<PlayDrawing::Prepared>> PlayDrawing::collect(bool wait) {
	if (!worker_.valid()) {
		return std::optional<Prepared>{};
	}
	if (!wait && worker_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
		return std::optional<Prepared>{};
	}
	auto made = worker_.get();
	working_.reset();
	if (!made) {
		return std::unexpected(made.error());
	}
	return std::optional<Prepared>(std::move(*made));
}

rom::Result<bool> PlayDrawing::upload(Prepared &prepared, std::optional<std::chrono::steady_clock::time_point> until) {
	const auto spent = [&] { return until && std::chrono::steady_clock::now() >= *until; };
	while (prepared.textures.size() < prepared.keys.size()) {
		if (spent()) {
			return false;
		}
		const std::size_t i = prepared.textures.size();
		const std::uint64_t key = prepared.keys[i];
		if (const auto found = made_.find(key); found != made_.end()) {
			prepared.textures.push_back(found->second);
			continue;
		}
		const assets::ZoneImage &image = prepared.scene.images[i];
		auto texture = renderer_.makeTexture({{image.image.width, image.image.height}, image.image.rgba},
											 {render::Filter::Nearest, image.clampS && image.clampT});
		if (!texture) {
			return std::unexpected(Error{texture.error().message});
		}
		auto shared = std::make_shared<const render::Texture>(std::move(*texture));
		made_.emplace(key, shared);
		prepared.textures.push_back(std::move(shared));
	}
	// A frame at a time: a character may have 32, each a texture.
	for (const auto &[look, character] : prepared.characters) {
		std::vector<Frame> &frames = prepared.frames[look];
		while (frames.size() < character.frames.size()) {
			if (spent()) {
				return false;
			}
			auto frame = frameOf(character.frames[frames.size()], boards_.contains(look));
			if (!frame) {
				return std::unexpected(frame.error());
			}
			frames.push_back(std::move(*frame));
		}
	}
	while (prepared.doors.size() < prepared.scene.doors.size()) {
		if (spent()) {
			return false;
		}
		std::array<std::vector<Frame>, assets::kDoorAnimations> poses;
		for (std::size_t k = 0; k < poses.size(); ++k) {
			for (const assets::ZoneScene &pose : prepared.scene.doors[prepared.doors.size()].poses[k]) {
				auto frame = frameOf(pose, true);
				if (!frame) {
					return std::unexpected(frame.error());
				}
				poses[k].push_back(std::move(*frame));
			}
		}
		prepared.doors.push_back(std::move(poses));
	}
	return true;
}

rom::Result<void> PlayDrawing::swap(Prepared prepared) {
	// Kept for a way back through a warp: the scenery and its textures, not the characters, which stay made.
	std::erase_if(ready_, [&](const Prepared &p) { return p.grid == prepared.grid && p.around == prepared.around; });
	ready_.push_back({prepared.grid, prepared.around, prepared.scene, prepared.keys, {}, prepared.textures, {}, prepared.doors});
	if (ready_.size() > kReadyKept) {
		ready_.erase(ready_.begin());
	}
	for (auto &[look, frames] : prepared.frames) {
		characters_.try_emplace(look, std::move(frames));
	}
	assets::ZoneScene &scene = prepared.scene;
	vertices_.clear();
	for (const assets::ZoneVertex &v : scene.vertices) {
		vertices_.push_back({v.position, v.color, v.uv});
	}
	indices_ = std::move(scene.indices);
	batches_.clear();
	reflections_.clear();
	batchDoor_.clear();
	batchCount_.clear();
	for (const assets::ZoneBatch &b : scene.batches) {
		const render::Texture *texture = b.image ? prepared.textures[*b.image].get() : nullptr;
		batches_.push_back({b.first, b.count, {texture, b.blend ? render::Blend::Mix : render::Blend::None, b.polygonId}});
		batchDoor_.push_back(b.group);
		batchCount_.push_back(b.count);
	}
	sceneDoors_ = std::move(scene.doors);
	doorFrames_ = std::move(prepared.doors);
	zoneVertices_ = vertices_.size();
	zoneIndices_ = indices_.size();
	zoneBatches_ = batches_.size();
	drawn_ = std::move(prepared.textures);
	for (std::string &note : scene.notes) {
		if (std::ranges::find(notes_, note) == notes_.end()) {
			notes_.push_back(std::move(note));
		}
	}
	grid_ = prepared.grid;
	anchor_ = prepared.around;
	++loads_;
	// Textures nothing draws or keeps go once the device is done with them: two pictures on (pictureEnded()), or
	// here, waiting, when too many are held. A wait here costs 10 ms through a virtual GPU (play.md).
	if (static_cast<std::size_t>(std::ranges::count_if(made_, unused)) > kUnusedKept) {
		if (auto waited = renderer_.wait(); !waited) {
			return std::unexpected(Error{waited.error().message});
		}
		std::erase_if(made_, unused);
		retiring_.clear();
	}
	return {};
}

void PlayDrawing::pictureEnded() {
	boxGone_ = std::exchange(boxLeaving_, {});
	// Let go before the picture before this one ended, so nothing drawn since uses them.
	retiring_.clear();
	for (auto entry = made_.begin(); entry != made_.end();) {
		if (unused(*entry)) {
			retiring_.push_back(std::move(entry->second));
			entry = made_.erase(entry);
		} else {
			++entry;
		}
	}
}

rom::Result<std::optional<std::tuple<std::uint16_t, std::uint16_t, std::array<float, 3>>>> PlayDrawing::warpAhead(
	const sim::FieldState &state) {
	using Ahead = std::optional<std::tuple<std::uint16_t, std::uint16_t, std::array<float, 3>>>;
	auto events = eventsOf(state.zone);
	if (!events) {
		return std::unexpected(events.error());
	}
	Ahead best;
	std::int32_t nearest = kWarpNear + 1;
	// The far zones' events are read first: eventsOf may add to the map the warps are read from.
	const std::vector<formats::Warp> warps = (*events)->warps;
	for (const formats::Warp &w : warps) {
		const std::int32_t away = std::max(std::abs(w.x - state.x), std::abs(w.z - state.z));
		if (w.zone == formats::Warp::elsewhere || away >= nearest) {
			continue;
		}
		auto grid = grids_->gridOf(w.zone);
		auto far = eventsOf(w.zone);
		if (!grid || !far || w.arrival >= (*far)->warps.size()) {
			continue;  // a warp that cannot be followed is the field's to refuse
		}
		const formats::Warp &arrival = (*far)->warps[w.arrival];
		const auto place = tileMiddle(arrival.x, arrival.z);
		const auto distance = [&](const std::array<float, 3> &p) { return std::max(std::fabs(place[0] - p[0]), std::fabs(place[2] - p[2])); };
		const bool drawn = *grid == grid_ && distance(anchor_) <= kRadius / 4;
		const bool made = std::ranges::any_of(ready_, [&](const Prepared &p) { return p.grid == *grid && distance(p.around) <= kRadius / 4; });
		if (drawn || made) {
			continue;
		}
		best = std::tuple{w.zone, *grid, place};
		nearest = away;
	}
	return best;
}

rom::Result<render::Scene> PlayDrawing::at(const sim::FieldState &state, float aspect, const MessageBox &box,
										   std::span<const Overlay> overlays) {
	const auto began = std::chrono::steady_clock::now();
	auto made = scene(state, aspect);
	if (made) {
		if (auto drawn = drawBox(box, *made); !drawn) {
			return std::unexpected(drawn.error());
		}
		for (const Overlay &o : overlays) {
			if (auto drawn = drawQuad(*made, o.at[0], o.at[1], o.size[0], o.size[1], o.texture); !drawn) {
				return std::unexpected(drawn.error());
			}
		}
	}
	if (calls_++ > 0) {
		longestCallMs_ = std::max(longestCallMs_, msSince(began));
	}
	return made;
}

rom::Result<render::Scene> PlayDrawing::scene(const sim::FieldState &state, float aspect) {
	const auto began = std::chrono::steady_clock::now();
	const auto focus = units(sim::cameraPosition(state));
	auto grid = grids_->gridOf(state.zone);
	if (!grid) {
		return std::unexpected(grid.error());
	}
	const auto from = [&](const std::array<float, 3> &p) { return std::max(std::fabs(focus[0] - p[0]), std::fabs(focus[2] - p[2])); };
	const auto covers = [&](const Prepared &p) { return p.grid == *grid && from(p.around) <= kRadius / 2; };
	const bool fits = grid_ == *grid && from(anchor_) <= kRadius / 2;

	// What the worker made: the cells around the player go next; a warp's far side is kept until the warp is taken.
	if (working_) {
		const bool needed = !fits && working_->first == *grid && from(working_->second) <= kRadius / 2;
		auto collected = collect(needed);
		if (!collected) {
			return std::unexpected(collected.error());
		}
		if (*collected) {
			if ((*collected)->grid == grid_) {
				next_ = std::move(**collected);
			} else {
				ready_.push_back(std::move(**collected));
				if (ready_.size() > kReadyKept) {
					ready_.erase(ready_.begin());
				}
			}
		}
	}

	if (!fits) {
		// Needed now: what was made ahead, its uploads finished here, or else made on the spot.
		std::optional<Prepared> chosen;
		if (next_ && covers(*next_)) {
			chosen = std::move(next_);
			next_.reset();
		} else if (const auto kept = std::ranges::find_if(ready_, covers); kept != ready_.end()) {
			chosen = std::move(*kept);
			ready_.erase(kept);
		} else {
			if (auto waited = collect(true); !waited) {  // the worker shares the store: it finishes first
				return std::unexpected(waited.error());
			}
			auto looks = newLooks(state.zone);
			if (!looks) {
				return std::unexpected(looks.error());
			}
			auto fresh = prepare(state.zone, *grid, focus, std::move(*looks));
			if (!fresh) {
				return std::unexpected(fresh.error());
			}
			chosen = std::move(*fresh);
			if (loads_ > 0) {  // the first load is before play
				++stalls_;
			}
		}
		if (auto all = upload(*chosen, std::nullopt); !all) {
			return std::unexpected(all.error());
		}
		if (auto swapped = swap(std::move(*chosen)); !swapped) {
			return std::unexpected(swapped.error());
		}
		if (loads_ > 1) {
			longestStallMs_ = std::max(longestStallMs_, msSince(began));
		}
	} else {
		// Not needed yet: a little uploading a call, the next cells first, then far sides, the newest first.
		const auto until = began + kUploadBudget;
		if (next_) {
			auto done = upload(*next_, until);
			if (!done) {
				return std::unexpected(done.error());
			}
			if (*done) {
				Prepared ready = std::move(*next_);
				next_.reset();
				if (auto swapped = swap(std::move(ready)); !swapped) {
					return std::unexpected(swapped.error());
				}
			}
		}
		for (auto it = ready_.rbegin(); it != ready_.rend() && std::chrono::steady_clock::now() < until; ++it) {
			if (!it->uploaded()) {
				if (auto done = upload(*it, until); !done) {
					return std::unexpected(done.error());
				}
			}
		}
	}

	// Ahead of need: the next cells when the player nears the edge, or a warp's far side.
	if (ahead && !working_ && !next_) {
		if (from(anchor_) > kRadius / 4) {
			start(state.zone, *grid, focus);
		} else {
			auto far = warpAhead(state);
			if (!far) {
				return std::unexpected(far.error());
			}
			if (*far) {
				const auto &[zone, farGrid, place] = **far;
				start(zone, farGrid, place);
			}
		}
	}

	// The characters: a billboard faces the camera, standing on its feet and leaning back along the camera's up; a
	// model stands upright on its feet as it is at rest.
	vertices_.resize(zoneVertices_);
	indices_.resize(zoneIndices_);
	batches_.erase(batches_.begin(), batches_.begin() + static_cast<std::ptrdiff_t>(reflections_.size()));
	batches_.resize(zoneBatches_);
	const auto &o = camera_.offset;
	const float length = std::hypot(o[1], o[2]);
	const std::array<float, 3> up{0, o[2] / length, -o[1] / length};
	const float distance = std::hypot(o[0], o[1], o[2]);
	const std::array<float, 3> toward{o[0] / distance, o[1] / distance, o[2] / distance};
	std::optional<rom::Error> failed;
	reflections_.clear();
	const auto draw = [&](std::uint16_t look, const auto &s, float lift = 0) {
		const auto found = characters_.find(look);
		if (found == characters_.end() || found->second.empty()) {
			return;
		}
		const std::vector<Frame> &frames = found->second;
		const Frame &frame = frames[std::min(characterFrame(s, frames.size()), frames.size() - 1)];
		auto feet = focusOf(s);
		feet[1] += lift;
		if (frame.billboard) {
			feet[2] += kBillboardForward;
			for (std::size_t i = 0; i < 3; ++i) {
				feet[i] += toward[i] * kBillboardNearer;
			}
		} else if (const auto board = boards_.find(look); board != boards_.end()) {
			for (std::size_t i = 0; i < 3; ++i) {
				feet[i] += board->second.offset[i];
			}
		}
		addFrame(frame, [&](render::Vertex v) {
			const auto [x, y, z] = v.position;
			v.position = frame.billboard ? std::array<float, 3>{feet[0] + x + up[0] * y, feet[1] + up[1] * y, feet[2] + up[2] * y}
										 : std::array<float, 3>{feet[0] + x, feet[1] + y, feet[2] + z};
			return v;
		}, batches_);
		if (!frame.billboard) {
			return;
		}
		auto kind = reflectionAt(state.zone, s.x, s.z);
		if (!kind) {
			failed = kind.error();
		} else if (*kind) {
			drawReflection(frame, focusOf(s), **kind, state.frames, up);
		}
	};
	for (const sim::Person &person : state.people) {
		if (!person.hidden && !person.unseen && from(focusOf(person)) <= kRadius) {
			draw(person.look, person);
		}
	}
	if (failed) {
		return std::unexpected(*failed);
	}
	if (auto drawn = drawSurf(state); !drawn) {
		return std::unexpected(drawn.error());
	}
	if (sim::hiddenInDoor(state)) {
		// Not drawn until the door is open.
	} else if (state.motion == sim::Motion::Hop) {
		draw(playerLook_, state, hopHeight(state.frame));
	} else if (state.motion == sim::Motion::Jump) {
		draw(state.ride == sim::Ride::Bike && bikeLook_ ? *bikeLook_ : playerLook_, state, jumpHeight(state.frame));
	} else if (state.ride == sim::Ride::Surf && surfLook_) {
		draw(*surfLook_, state, surfRise(state.frames) - kSurfSeat);
	} else if (state.ride == sim::Ride::Bike && bikeLook_) {
		draw(*bikeLook_, state);
	} else {
		draw(saving_ && savingLook_ ? *savingLook_ : playerLook_, state);
	}
	if (failed) {
		return std::unexpected(*failed);
	}
	// A door or prop a script animates: its still copy is hidden and its pose drawn, held on its last frame.
	for (std::size_t i = 0; i < zoneBatches_; ++i) {
		batches_[i].count = batchCount_[i];
	}
	const auto pose = [&](std::size_t d, const Frame &frame) {
		for (std::size_t i = 0; i < zoneBatches_; ++i) {
			if (batchDoor_[i] == d) {
				batches_[i].count = 0;
			}
		}
		const auto base = static_cast<std::uint32_t>(vertices_.size());
		const auto first = static_cast<std::uint32_t>(indices_.size());
		vertices_.insert(vertices_.end(), frame.vertices.begin(), frame.vertices.end());
		for (const std::uint32_t i : frame.indices) {
			indices_.push_back(base + i);
		}
		for (const Frame::Part &part : frame.parts) {
			batches_.push_back({first + part.first, part.count,
								{part.texture.get(), part.blend ? render::Blend::Mix : render::Blend::None, part.polygonId}});
		}
	};
	// A door's animation steps every other frame (O79).
	for (const script::Door &door : shownDoors_) {
		if (door.animation > 1) {
			continue;
		}
		for (std::size_t d = 0; d < sceneDoors_.size() && d < doorFrames_.size(); ++d) {
			const assets::ZoneDoor &placed = sceneDoors_[d];
			const auto &poses = doorFrames_[d][door.animation];
			if (placed.model != door.model || placed.x < door.x - 1 || placed.x > door.x + 2 || placed.z < door.z ||
				placed.z > door.z + 1 || poses.empty()) {
				continue;
			}
			pose(d, poses[std::min<std::size_t>((door.elapsed + 1u) / 2, poses.size() - 1)]);
			break;
		}
	}
	// The door the player walks out of (sim::DoorExit): its animations 2 and 3 where it has four, else 0 and 1, a pose
	// every other frame as a script's.
	if (state.doorExit) {
		const sim::DoorExit &exit = *state.doorExit;
		const bool closing = exit.elapsed >= sim::kExitClose;
		constexpr std::size_t kExitOpen = 2;
		for (std::size_t d = 0; d < sceneDoors_.size() && d < doorFrames_.size(); ++d) {
			const assets::ZoneDoor &placed = sceneDoors_[d];
			if (placed.model != exit.model || placed.x < exit.x - 1 || placed.x > exit.x + 2 || placed.z < exit.z ||
				placed.z > exit.z + 1) {
				continue;
			}
			const std::size_t first = doorFrames_[d][kExitOpen].empty() ? 0 : kExitOpen;
			const auto &poses = doorFrames_[d][first + (closing ? 1 : 0)];
			const std::uint16_t elapsed = closing ? exit.elapsed - sim::kExitClose : exit.elapsed;
			if (!poses.empty()) {
				pose(d, poses[std::min<std::size_t>((elapsed + 1u) / 2, poses.size() - 1)]);
			}
			break;
		}
	}
	// 572's prop: every prop of the model in the scene, round its poses as many times as the set and back to the first.
	if (shownProp_ && shownProp_->animation <= 1 && shownProp_->elapsed >= kPropFirstFrame) {
		const std::size_t step = (std::size_t{shownProp_->elapsed} - kPropFirstFrame) / kPropPoseFrames;
		for (std::size_t d = 0; d < sceneDoors_.size() && d < doorFrames_.size(); ++d) {
			const auto &poses = doorFrames_[d][shownProp_->animation];
			if (sceneDoors_[d].model == kAnimatedPropModel && !poses.empty()) {
				pose(d, poses[std::min(step, poses.size() * shownProp_->set) % poses.size()]);
			}
		}
	}
	// The lift: the first of its models in the scene, its still copy hidden and drawn again at the lift's height.
	const auto lift = std::ranges::find_if(sceneDoors_, [](const assets::ZoneDoor &d) {
		return std::ranges::contains(kLiftModels, d.model);
	});
	if (shownLift_ && lift != sceneDoors_.end()) {
		const auto d = static_cast<std::size_t>(lift - sceneDoors_.begin());
		const float rise = units({0, sim::liftHeight(*shownLift_), 0})[1] - lift->height;
		for (std::size_t i = 0; i < zoneBatches_ && rise != 0; ++i) {
			if (batchDoor_[i] != d) {
				continue;
			}
			const auto first = static_cast<std::uint32_t>(indices_.size());
			for (std::uint32_t k = batches_[i].first; k < batches_[i].first + batchCount_[i]; ++k) {
				render::Vertex v = vertices_[indices_[k]];
				v.position[1] += rise;
				indices_.push_back(static_cast<std::uint32_t>(vertices_.size()));
				vertices_.push_back(v);
			}
			batches_.push_back({first, batchCount_[i], batches_[i].material});
			batches_[i].count = 0;
		}
	}
	if (auto drawn = drawWalkways(state.zone); !drawn) {
		return std::unexpected(drawn.error());
	}
	if (auto drawn = drawBreak(state); !drawn) {
		return std::unexpected(drawn.error());
	}
	// Reflections are opaque and lie under the water: drawn first, as the DS draws opaque polygons before
	// translucent ones, the water's surface mixes over them.
	batches_.insert(batches_.begin(), reflections_.begin(), reflections_.end());
	return render::Scene{
		vertices_, indices_, {batches_, assets::fieldView(camera_, focus, aspect), {0.25f, 0.3f, 0.35f, 1}, kFieldEdges}, {}};
}

}  // namespace pt::apps
