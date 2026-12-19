#include "apps/dex_screen.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <vector>

#include "apps/dex_screen_parts.h"
#include "apps/menu_draw.h"
#include "rom/rom.h"

namespace pt::apps {

using namespace dex_parts;

namespace {

constexpr std::size_t kWeightBack = 73, kSceneColors = 14, kBeamTexture = 36;
constexpr std::uint16_t kWeightCheckWord = 44, kBoyWeightWord = 97, kGirlWeightWord = 98;
// The player's weight in hectograms, a boy's and a girl's.
constexpr std::uint32_t kBoyWeight = 380, kGirlWeight = 340;

// The balances' table (pokedex-screen.md, The weight check): 17 rows of 20 bytes in overlay 21, the first whose
// difference is at least the weights' used.
constexpr rom::CodeTable kBalanceTable{21, 0x19030};
constexpr std::uint32_t kBalanceRows = 17, kBalanceRow = 20;
constexpr std::size_t kMostAt = 0, kWobbleAt = 4, kStepAt = 8, kAngleAt = 0xA, kHopAt = 0xC, kHopSpeedAt = 0x10;

// The scene's cells (zukan.narc member 91): a pan, the fulcrum, the trainer's icon (a boy's, then a girl's).
constexpr std::size_t kPanCell = 0, kFulcrumCell = 1, kBoyCell = 3, kGirlCell = 4;
// The beam's centre, the icons' distance from it along the beam and the pans' below the icons, and the fulcrum's place.
constexpr std::int32_t kBeamX = 128, kBeamY = 64, kArm = 56, kPanDrop = 24, kFulcrumX = 128, kFulcrumY = 106;

// The beam: a quad the texture's size, its top left at (kBeamLeft, kBeamTop) when level, turned about its centre; it
// shows a pixel lower.
constexpr std::int32_t kBeamLeft = 64, kBeamTop = 88, kBeamDrop = 1;

// The scene steps once every kStepFrames frames, the first kFirstStep steps after the page opens. The wobble: two
// swings of kSwingSteps steps, each its kSwing units of kWobbleUnit, then kWobbleRest steps level.
constexpr std::uint32_t kStepFrames = 2, kFirstStep = 6;
constexpr std::int32_t kWobbleUnit = 0xB6;
constexpr std::array<std::int8_t, 15> kSwing{0, 1, 2, 3, 3, 2, 1, 0, -1, -2, -3, -3, -2, -1, 0};
constexpr std::uint32_t kSwings = 2, kWobbleRest = 3;
constexpr std::uint32_t kWobbleSteps = kSwings * kSwing.size() + kWobbleRest;
// After the tilt ends the hop waits a step; then the icon's shake: kShake pixels right, then left, each kShakeSteps.
constexpr std::uint32_t kHopWait = 1, kShakeSteps = 2;
constexpr std::int32_t kShake = 2;

// The game's sines: a table of 4096 steps a turn, 1.0 as 4096.
constexpr std::int32_t kFxShift = 12, kFxOne = 1 << kFxShift, kTurn = 0x10000, kSineSteps = 4096;
std::int32_t sine(std::int32_t angle) {
	const std::int32_t step = (angle & (kTurn - 1)) / (kTurn / kSineSteps);
	return static_cast<std::int32_t>(std::lround(std::sin(2 * std::numbers::pi * step / kSineSteps) * kFxOne));
}
std::int32_t cosine(std::int32_t angle) { return sine(angle + kTurn / 4); }

// The beam turned by `angle` about its centre, drawn as the 3D layer draws a quad (fitted to the game's frames): each
// corner turned about the centre in the game's fixed point, its x rounded up and its y down to a pixel; each row's
// span between the edges' crossings at the row's middle, from the left crossing on; along it the texture's place
// interpolated from the edges' and taken at each pixel's left side. Colour 0 is clear; the others are `colors`' first
// row's.
void drawBeam(render::Picture &out, const formats::g2d::Tiles &beam, std::span<const std::uint16_t> colors,
			  std::int32_t angle) {
	const auto w = static_cast<std::int32_t>(beam.size->width * kTileSize),
			   h = static_cast<std::int32_t>(beam.size->height * kTileSize);
	const std::int32_t cx = kBeamLeft + w / 2, cy = kBeamTop + kBeamDrop + h / 2;
	const std::int32_t c = cosine(angle), s = sine(angle);
	struct Corner {
		double x, y, u, v;
	};
	std::array<Corner, 4> corners{};
	const std::array<std::array<std::int32_t, 2>, 4> texels{{{0, 0}, {w, 0}, {w, h}, {0, h}}};
	for (std::size_t k = 0; k < corners.size(); ++k) {
		const std::int32_t dx = texels[k][0] - w / 2, dy = texels[k][1] - h / 2;
		const std::int32_t x = (cx << kFxShift) + c * dx - s * dy, y = (cy << kFxShift) + s * dx + c * dy;
		corners[k] = {static_cast<double>(-((-x) >> kFxShift)), static_cast<double>(y >> kFxShift),
					  static_cast<double>(texels[k][0]), static_cast<double>(texels[k][1])};
	}
	constexpr double kHalf = 0.5;
	for (std::int32_t y = 0; y < static_cast<std::int32_t>(kScreenHeight); ++y) {
		const double middle = y + kHalf;
		std::vector<Corner> crossings;
		for (std::size_t k = 0; k < corners.size(); ++k) {
			const Corner &a = corners[k], &b = corners[(k + 1) % corners.size()];
			if (a.y != b.y && ((a.y <= middle && middle < b.y) || (b.y <= middle && middle < a.y))) {
				const double f = (middle - a.y) / (b.y - a.y);
				crossings.push_back({a.x + f * (b.x - a.x), middle, a.u + f * (b.u - a.u), a.v + f * (b.v - a.v)});
			}
		}
		if (crossings.size() < 2) {
			continue;
		}
		const auto [left, right] = std::ranges::minmax(crossings, {}, &Corner::x);
		for (auto x = static_cast<std::int32_t>(std::ceil(left.x)); x < right.x; ++x) {
			const double f = right.x > left.x ? (x - left.x) / (right.x - left.x) : 0;
			const auto u = static_cast<std::int32_t>(std::floor(left.u + f * (right.u - left.u)));
			const auto v = static_cast<std::int32_t>(std::floor(left.v + f * (right.v - left.v)));
			if (u < 0 || v < 0 || u >= w || v >= h) {
				continue;
			}
			const std::uint8_t index = beam.imagePixel(static_cast<unsigned>(u), static_cast<unsigned>(v));
			if (index != 0 && index < colors.size()) {
				putPixel15(out, x, y, colors[index]);
			}
		}
	}
}

const DexBalanceRow *rowFor(const DexWeightArt &art, const DexWeight &shown) {
	const std::uint32_t d = shown.weight > shown.trainerWeight ? shown.weight - shown.trainerWeight
															  : shown.trainerWeight - shown.weight;
	const auto it = std::ranges::find_if(art.rows, [d](const DexBalanceRow &r) { return r.most >= d; });
	return it == art.rows.end() ? nullptr : &*it;
}

}  // namespace

Result<DexWeightArt> readDexWeightArt(const fs::Tree &tree) {
	auto back = member<formats::g2d::Screen>(tree, kWeightBack, formats::g2d::readScreen);
	auto tiles = member<formats::g2d::Tiles>(tree, kBannerTiles, formats::g2d::readTiles);
	auto cells = member<formats::g2d::Cells>(tree, kBannerCells, formats::g2d::readCells);
	auto colors = member<formats::g2d::Palettes>(tree, kSceneColors, formats::g2d::readPalettes);
	auto beam = member<formats::g2d::Tiles>(tree, kBeamTexture, formats::g2d::readTiles);
	for (const Error *e : {back ? nullptr : &back.error(), tiles ? nullptr : &tiles.error(),
						   cells ? nullptr : &cells.error(), colors ? nullptr : &colors.error(),
						   beam ? nullptr : &beam.error()}) {
		if (e != nullptr) {
			return std::unexpected(*e);
		}
	}
	if (cells->cells.size() <= kGirlCell) {
		return std::unexpected(Error{std::format("{} member {}: too few cells", kArchive, std::size_t{kBannerCells})});
	}
	if (!beam->size || beam->size->width == 0 || beam->size->height == 0) {
		return std::unexpected(Error{std::format("{} member {}: the beam's image has no size", kArchive, kBeamTexture)});
	}
	auto code = rom::codeAt(tree.image(), kBalanceTable, kBalanceRows * kBalanceRow);
	if (!code) {
		return std::unexpected(Error{"the weight check's balances: " + code.error().message});
	}
	DexWeightArt out{std::move(*back), std::move(*tiles), std::move(*cells), std::move(*colors), std::move(*beam), {}};
	for (std::uint32_t r = 0; r < kBalanceRows; ++r) {
		const std::size_t at = std::size_t{r} * kBalanceRow;
		out.rows.push_back({rom::le32(*code, at + kMostAt), rom::le32(*code, at + kWobbleAt) != 0,
							rom::le16(*code, at + kStepAt), rom::le16(*code, at + kAngleAt),
							rom::le16(*code, at + kHopAt) != 0,
							static_cast<std::int32_t>(rom::le32(*code, at + kHopSpeedAt))});
		if (out.rows.back().step == 0 && out.rows.back().angle != 0) {
			return std::unexpected(Error{std::format("the weight check's balances: row {} tilts by steps of 0", r)});
		}
	}
	return out;
}

Result<DexWeight> dexWeight(const formats::dex::Lists &lists, std::uint16_t species, formats::Message shown,
							std::vector<std::uint16_t> player, bool girl) {
	if (species < 1 || species > formats::dex::speciesCount || species >= lists.weight.size()) {
		return std::unexpected(Error{std::format("species {} has no weight check", species)});
	}
	return DexWeight{species, lists.weight[species], girl ? kGirlWeight : kBoyWeight, std::move(shown), std::move(player),
					 girl};
}

DexIcon dexIcon(const formats::g2d::Cells &cells, const formats::g2d::Tiles &tiles, const formats::g2d::Palettes &colors,
				std::uint8_t row) {
	DexIcon out{&cells, &tiles, colors};
	const std::size_t from = std::size_t{row} * kRowColors;
	for (std::size_t r = 0; from + kRowColors <= colors.colors.size() && r * kRowColors < out.colors.colors.size(); ++r) {
		std::copy_n(colors.colors.begin() + static_cast<std::ptrdiff_t>(from), kRowColors,
					out.colors.colors.begin() + static_cast<std::ptrdiff_t>(r * kRowColors));
	}
	return out;
}

DexBalance dexBalanceAt(const DexWeightArt &art, const DexWeight &shown, std::uint32_t frames) {
	const DexBalanceRow *row = rowFor(art, shown);
	const std::uint32_t steps = frames / kStepFrames;
	if (row == nullptr || steps < kFirstStep) {
		return {};
	}
	// Positive lowers the player's side: the Pokémon is the lighter.
	const std::int32_t side = shown.weight < shown.trainerWeight ? 1 : -1;
	DexBalance out{0, 0, 0, side < 0};
	std::uint32_t n = steps - kFirstStep;
	if (row->wobble) {
		if (n < kWobbleSteps) {
			out.angle = n < kSwings * kSwing.size() ? side * kSwing[n % kSwing.size()] * kWobbleUnit : 0;
			return out;
		}
		n -= kWobbleSteps;
	}
	const std::int32_t step = std::max(row->step, 1);
	out.angle = side * std::min(static_cast<std::int32_t>(n + 1) * step, row->angle);
	const std::uint32_t tilted = static_cast<std::uint32_t>((row->angle + step - 1) / step) - (row->angle > 0 ? 1 : 0);
	if (!row->hop || n <= tilted + kHopWait) {
		return out;
	}
	// The hop: t steps in, the icon y + speed * t + t * t / 2 pixels, for -2 * speed steps (one at the least).
	const auto t = static_cast<std::int32_t>(n - tilted - kHopWait);
	const std::int32_t hops = std::max(-2 * row->hopSpeed, 1);
	if (t <= hops) {
		const std::int32_t twice = 2 * row->hopSpeed * t + t * t;
		out.hopY = twice >= 0 ? twice / 2 : -((-twice + 1) / 2);
		return out;
	}
	const auto shake = static_cast<std::uint32_t>(t - hops - 1);
	out.shakeX = shake < kShakeSteps ? kShake : shake < 2 * kShakeSteps ? -kShake : 0;
	return out;
}

render::Picture dexWeightPicture(const DexArt &art, const DexEntryArt &page, const DexWeightArt &weight,
								 const DexWeight &shown, std::uint32_t frames, const DexIcon *icon) {
	render::Picture out = filled(page.colors[0]);
	drawPart(out, weight.back, page.tiles, page.colors, 0, kScreenRows, 0, 0);
	const DexBalance balance = dexBalanceAt(weight, shown, frames);
	// The ends of the beam: the player's (angle 0 to the right), then the Pokémon's, each the icon's centre.
	const std::int32_t c = kArm * cosine(balance.angle), s = kArm * sine(balance.angle);
	const std::array<std::array<std::int32_t, 2>, 2> ends{{{(kBeamX << kFxShift) + c, (kBeamY << kFxShift) + s},
														   {(kBeamX << kFxShift) - c, (kBeamY << kFxShift) - s}}};
	const auto px = [](std::int32_t fx) { return fx >> kFxShift; };
	std::array<std::array<std::int32_t, 2>, 2> at{};
	for (std::size_t e = 0; e < ends.size(); ++e) {
		at[e] = {px(ends[e][0]), px(ends[e][1])};
	}
	const std::size_t hopper = balance.trainerHops ? 0 : 1;
	at[hopper][0] += balance.shakeX;
	const std::int32_t hopY = balance.hopY;
	// Sprites of priority 3, the later in the game's list under the earlier: the Pokémon's icon, its pan, the player's
	// pan and the player's icon.
	if (icon != nullptr && icon->cells != nullptr && icon->tiles != nullptr && !icon->cells->cells.empty()) {
		drawCellAt(out, *icon->cells, 0, *icon->tiles, icon->colors, at[1][0], at[1][1] + (hopper == 1 ? hopY : 0));
	}
	drawCellAt(out, weight.cells, kPanCell, weight.tiles, weight.colors, px(ends[1][0]), px(ends[1][1]) + kPanDrop);
	drawCellAt(out, weight.cells, kPanCell, weight.tiles, weight.colors, px(ends[0][0]), px(ends[0][1]) + kPanDrop);
	drawCellAt(out, weight.cells, shown.girl ? kGirlCell : kBoyCell, weight.tiles, weight.colors, at[0][0],
			   at[0][1] + (hopper == 0 ? hopY : 0));
	drawBeam(out, weight.beam, std::span(page.colors).first(std::min(page.colors.size(), kRowColors)), balance.angle);
	drawPart(out, page.bars, page.tiles, page.colors, 0, kScreenRows, 0, 0);
	drawCellAt(out, weight.cells, kFulcrumCell, weight.tiles, weight.colors, kFulcrumX, kFulcrumY);
	drawSizeWords(out, art, page,
				  {kWeightCheckWord, kWeightWord, shown.girl ? kGirlWeightWord : kBoyWeightWord, shown.species},
				  shown.shown, shown.player);
	return out;
}

}  // namespace pt::apps
