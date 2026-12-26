#include "apps/place_sign.h"

#include <algorithm>
#include <cstdlib>
#include <format>

#include "apps/menu_draw.h"
#include "formats/encounters.h"
#include "sim/field_motion.h"

namespace pt::apps {

namespace {

// From the frame the zone changes in (tools/harness/place_sign.py): the first pass it shows, 34 pixels up; 4 pixels
// down each pass of two frames; and the frame it starts back up.
constexpr std::uint32_t kPass = 2, kFirst = 6, kLeaves = 146;
constexpr std::int32_t kSlide = 4, kFirstShift = -34;

constexpr std::uint32_t kNamesBank = 433;
constexpr std::int32_t kNameY = 16;
constexpr std::uint8_t kInk = 3, kShadow = 2;  // of the picture's colors
constexpr std::int32_t kTile = 8;
constexpr std::size_t kPlaceByte = 0x12, kSignByte = 0x13, kKindByte = 0x16;  // of a zone header
constexpr int kKindBits = 0x7F, kRoom = 4, kOtherRoom = 5;

// Where a name `width` pixels wide begins: 12 to 15, by how far its last tile is from full.
std::int64_t nameX(std::int64_t width) {
	constexpr std::int64_t kLeft = 8, kFullTile = 4;
	const std::int64_t rest = kTile - width % kTile;  // kTile for a full one
	return kLeft + (rest + kTile) / 2 - (rest == kTile ? kFullTile : 0);
}

std::int32_t shiftAt(std::uint32_t age, std::uint32_t leaves) {
	if (age < kFirst) {
		return -kSignTall;
	}
	const std::uint32_t in = std::min(age, leaves);
	const std::int32_t came = kFirstShift + kSlide * static_cast<std::int32_t>((in - kFirst) / kPass);
	const std::int32_t held = in < kFirst ? -kSignTall : std::min(0, came);
	const std::int32_t out = age < leaves ? 0 : kSlide * static_cast<std::int32_t>((age - leaves) / kPass + 1);
	return std::max(held - out, -kSignTall);
}

}  // namespace

SignEntry signEntry(bool arrives, bool scripted, bool leapt) {
	return arrives ? SignEntry::Warp : scripted && leapt ? SignEntry::Script : SignEntry::Walk;
}

std::int32_t signShift(const SignShow &show) { return show.up ? shiftAt(show.age, show.leaves) : -kSignTall; }

void step(SignShow &show, ZonePlace now, SignEntry entry, std::uint32_t lead) {
	const bool warped = entry == SignEntry::Warp;
	const bool entered = warped ? !now.inside : entry == SignEntry::Walk && show.last && *show.last != now.place;
	show.last = now.place;
	if (show.up) {
		++show.age;
		if (show.age >= show.leaves && signShift(show) <= -kSignTall) {
			show.up.reset();
		}
	}
	if (entered && now.sign != 0) {
		show.next = now;
		show.nextAge = lead;
		if (show.up) {
			show.leaves = std::min(show.leaves, show.age);
		}
	}
	if (!show.up && show.next) {
		show.up = std::exchange(show.next, std::nullopt);
		show.age = show.nextAge;
		show.leaves = kLeaves;
	}
}

rom::Result<std::unique_ptr<PlaceSign>> PlaceSign::create(const rom::Image &image, const fs::Tree &tree) {
	const auto refused = [](const rom::Error &why) {
		return std::unexpected(rom::Error{"the place sign: " + why.message});
	};
	auto out = std::make_unique<PlaceSign>(Made{});
	auto fontFile = tree.member(kFontArchive, 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	auto bank = font ? tree.member(kBankArchive, kNamesBank) : std::unexpected(font.error());
	auto names = bank ? formats::readBank(*bank, font->glyphs.size()) : std::unexpected(bank.error());
	constexpr std::size_t kHeader = formats::kZoneHeaderSize;
	auto headers = names ? rom::codeAt(image, formats::kZoneTable, kHeader * formats::zoneCount)
						 : std::unexpected(names.error());
	if (!headers) {
		return refused(headers.error());
	}
	out->font_ = std::move(*font);
	out->names_ = std::move(*names);
	for (std::size_t z = 0; z < formats::zoneCount; ++z) {
		const std::uint8_t place = (*headers)[kHeader * z + kPlaceByte], sign = (*headers)[kHeader * z + kSignByte];
		if (sign > kSignPictures || place >= out->names_.size()) {
			return refused({std::format("zone {} has place {} and sign {}", z, place, sign)});
		}
		const int kind = (*headers)[kHeader * z + kKindByte] & kKindBits;
		out->zones_.push_back({place, sign, kind == kRoom || kind == kOtherRoom});
	}
	for (std::size_t k = 0; k < kSignPictures; ++k) {
		auto tileFile = tree.member(kSignArchive, static_cast<std::uint32_t>(2 * k));
		auto tiles = tileFile ? formats::g2d::readTiles(*tileFile) : std::unexpected(tileFile.error());
		auto colorFile = tiles ? tree.member(kSignArchive, static_cast<std::uint32_t>(2 * k + 1))
							   : std::unexpected(tiles.error());
		auto colors = colorFile ? formats::g2d::readPalettes(*colorFile) : std::unexpected(colorFile.error());
		if (!colors) {
			return refused(colors.error());
		}
		out->art_[k] = {std::move(*tiles), std::move(*colors)};
	}
	return out;
}

render::Picture PlaceSign::picture(ZonePlace place) const {
	const Art &art = art_.at(static_cast<std::size_t>(place.sign - 1));
	render::Picture out{{static_cast<std::uint32_t>(kSignWide), static_cast<std::uint32_t>(kSignTall)},
						std::vector<std::uint8_t>(std::size_t{render::kRgbaBytes} * kSignWide * kSignTall)};
	// Its tiles one after the other, row by row.
	formats::g2d::Screen rows;
	rows.width = kSignWide;
	rows.height = kSignTall;
	constexpr std::uint16_t kTiles = kSignWide / kTile * (kSignTall / kTile);
	for (std::uint16_t tile = 0; tile < kTiles; ++tile) {
		rows.entries.push_back({.tile = tile});
	}
	drawLayer(out, rows, art.tiles, art.colors.colors);
	const auto color = [&](std::uint8_t i) {
		return i < art.colors.colors.size() ? art.colors.colors[i] : std::uint16_t{0};
	};
	const auto name = characters(names_.at(place.place));
	writeLetters(out, font_, name, nameX(lettersWidth(font_, name)), kNameY, color(kInk), color(kShadow));
	return out;
}

rom::Result<std::optional<PlayDrawing::Overlay>> PlaceSign::overlay(render::Renderer &renderer,
																	const sim::FieldState &field, bool scripted) {
	const std::uint64_t frame = field.frames;
	constexpr std::uint64_t kMostSteps = 8;  // a loaded state's jump of frames is not played
	const std::uint64_t steps = frame_ && frame > *frame_ ? std::min(frame - *frame_, kMostSteps) : frame_ ? 0 : 1;
	frame_ = frame;
	const bool arriving = field.passage && field.passage->arriving;
	const bool leapt = std::max(std::abs(field.x - tile_[0]), std::abs(field.z - tile_[1])) > sim::kLeapTiles;
	SignEntry entry = signEntry(arriving && !arriving_, scripted, leapt);
	arriving_ = arriving;
	tile_ = {field.x, field.z};
	for (std::uint64_t i = 0; i < steps && field.zone < zones_.size(); ++i) {
		const std::uint32_t lead = entry != SignEntry::Warp									   ? 0
								   : field.passage->kind == sim::PassageKind::Outdoors ? kOutdoorsLead
																					   : kArrivalLead;
		step(show_, zones_[field.zone], entry, lead);
		entry = SignEntry::Walk;
	}
	const std::int32_t shift = signShift(show_);
	if (shift <= -kSignTall) {
		return std::nullopt;
	}
	if (drawn_ != show_.up) {
		auto texture = renderer.makeTexture(picture(*show_.up), {render::Filter::Nearest, true});
		if (!texture) {
			return std::unexpected(rom::Error{"the place sign: " + texture.error().message});
		}
		leaving_ = std::exchange(texture_, std::make_shared<const render::Texture>(std::move(*texture)));
		drawn_ = show_.up;
	}
	return PlayDrawing::Overlay{{0, static_cast<float>(shift)}, {float{kSignWide}, float{kSignTall}}, texture_.get()};
}

}  // namespace pt::apps
