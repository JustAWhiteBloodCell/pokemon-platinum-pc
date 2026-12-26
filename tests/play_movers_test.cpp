// The models that move by themselves, drawn (docs/re/moving-models.md).
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <vector>

#include "apps/distortion_backdrop.h"
#include "apps/play.h"
#include "apps/play_drawing.h"
#include "render/renderer.h"
#include "rom_fixture.h"

using namespace pt;

#include "play.h"

namespace pt::play_test {

namespace {

// A place of the ROM, drawn at any frame.
struct Stage {
	sim::FieldState state;
	std::unique_ptr<render::Device> device;
	std::unique_ptr<render::Renderer> renderer;
	std::unique_ptr<apps::PlayDrawing> drawing;

	std::vector<std::uint8_t> shown(std::uint64_t frames) {
		state.frames = frames;
		auto scene = drawing->at(state, 4.0f / 3);
		auto picture = scene ? renderer->render(*scene) : std::unexpected(render::Error{"no scene"});
		PT_CHECK(picture.has_value());
		return picture ? picture->rgba : std::vector<std::uint8_t>{};
	}
};

std::optional<Stage> stageAt(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &base, std::uint16_t zone,
							 std::array<std::int32_t, 2> at) {
	apps::PlayOptions options = base;
	options.zone = zone;
	options.at = at;
	auto game = apps::Game::create(image, options);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(device.error());
	PT_CHECK(game.has_value() && renderer.has_value());
	if (!game || !renderer) {
		return std::nullopt;
	}
	Stage out{(*game)->state(), std::move(*device), std::make_unique<render::Renderer>(std::move(*renderer)), nullptr};
	auto drawing = apps::PlayDrawing::create(*out.renderer, image, tree, nullptr, options);
	PT_CHECK(drawing.has_value());
	if (!drawing) {
		return std::nullopt;
	}
	out.drawing = std::move(*drawing);
	return out;
}

constexpr std::uint64_t kStart = 1000;

// Jubilife City (zone 3): what moves is in view and changes with the field's frame, a pose every 2, and starts over
// when the field does.
void lampsAndScreens(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &base) {
	auto stage = stageAt(image, tree, base, 3, {156, 749});  // beside a building with a screen
	if (!stage) {
		return;
	}
	constexpr std::uint64_t kLater = 1031;
	const auto first = stage->shown(kStart), same = stage->shown(kStart + 1), later = stage->shown(kLater);
	const auto [placed, inView] = stage->drawing->movers();
	PT_CHECK(placed > 0 && inView > 0 && inView < placed);
	PT_CHECK(!first.empty() && same == first);
	PT_CHECK(later != first);
	stage->drawing->fieldLeft();
	PT_CHECK(stage->shown(kLater) == first && stage->shown(kLater + kLater - kStart) == later);
}

// Route 207's honey tree (zone 353) shakes with a Pokémon on it, each kind its own way; and one that comes while the
// field is there, only from the field's next start.
void honeyTreeShakes(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 353;
	auto stage = stageAt(image, tree, base, kZone, {311, 712});
	if (!stage) {
		return;
	}
	constexpr std::uint64_t kMidShake = 6;
	std::uint64_t now = kStart;
	const auto shaken = [&](const apps::TreeShakes &trees) {
		stage->drawing->showTrees(trees);
		stage->drawing->fieldLeft();
		now += 100;
		static_cast<void>(stage->shown(now));
		return stage->shown(now + kMidShake);
	};
	const auto still = shaken({}), first = shaken({{kZone, 1}}), second = shaken({{kZone, 2}}), third = shaken({{kZone, 3}});
	PT_CHECK(first != still && second != still && third != still && first != second && second != third && first != third);
	PT_CHECK(shaken({{kZone + 1, 1}}) == still && shaken({}) == still);
	stage->drawing->showTrees({{kZone, 1}});
	PT_CHECK(stage->shown(now + kMidShake) == still);
	stage->drawing->fieldLeft();
	static_cast<void>(stage->shown(now + 100));
	PT_CHECK(stage->shown(now + 100 + kMidShake) == first);
	// 298 stops this tree at once, and not for another's sake.
	stage->drawing->showTrees({{kZone + 1, 0}});
	PT_CHECK(stage->shown(now + 100 + kMidShake) == first);
	stage->drawing->showTrees({{kZone, 0}});
	PT_CHECK(stage->shown(now + 100 + kMidShake) == still);
}

// Route 209's slope (zone 356) plays once as the player steps on it, 20 poses of 2 frames, and is as it was after.
void slopePlays(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 356;
	constexpr std::int32_t kColumn = 553, kBottom = 680;
	auto stepped = stageAt(image, tree, base, kZone, {kColumn, kBottom + 1});
	auto placed = stageAt(image, tree, base, kZone, {kColumn, kBottom});
	if (!stepped || !placed) {
		return;
	}
	static_cast<void>(stepped->shown(kStart));
	static_cast<void>(placed->shown(kStart));
	// The picture of standing on the slope's foot; the one put there has not stepped on it.
	stepped->state = placed->state;
	constexpr std::uint64_t kOn = kStart + 10, kLast = kOn + 39;
	static_cast<void>(stepped->shown(kOn));
	constexpr std::uint64_t kQuarter = kOn + 10;  // at half of its way the texture looks as at rest
	PT_CHECK(stepped->shown(kQuarter) != placed->shown(kQuarter));
	PT_CHECK(stepped->shown(kLast) != placed->shown(kLast));
	PT_CHECK(stepped->shown(kLast + 1) == placed->shown(kLast + 1));
}

// Mud and deep snow hide the feet (tools/harness/character_sunk.py): more of a player held in deep mud than of one the
// presses freed, on the same tile of Route 212 (zone 371).
void sunkInMud(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &base) {
	PT_CHECK(apps::sunkBy(0xA4, false) == 12 && apps::sunkBy(0xA6, true) == 12 && apps::sunkBy(0xA5, false) == 14);
	PT_CHECK(apps::sunkBy(0xA7, false) == 14 && apps::sunkBy(0xA7, true) == 0 && apps::sunkBy(0xA5, true) == 0);
	PT_CHECK(apps::sunkBy(0xA1, false) == 12 && apps::sunkBy(0xA2, false) == 14 && apps::sunkBy(0xA3, true) == 16);
	PT_CHECK(apps::sunkBy(0xA8, false) == 0 && apps::sunkBy(0x02, false) == 0);
	// The hop over 0x5A-0x5D (distortion-world.md): two frames at each height, 4 pixels from its first, 0 on its last four.
	PT_CHECK(apps::leapHeight(0) == 4 && apps::leapHeight(2) == 6 && apps::leapHeight(14) == 12 && apps::leapHeight(23) == 12);
	PT_CHECK(apps::leapHeight(24) == 11 && apps::leapHeight(43) == 4 && apps::leapHeight(44) == 0 && apps::leapHeight(48) == 0);
	auto stage = stageAt(image, tree, base, 371, {531, 845});
	if (!stage) {
		return;
	}
	stage->state.mud = 1;
	const auto held = stage->shown(kStart);
	stage->state.mud = 0;
	const auto freed = stage->shown(kStart);
	PT_CHECK(held != freed);
	// The hat's red is seen in both, and the shoes' row only of the freed one: 15 rows of the sprite are left.
	constexpr std::size_t kWide = 256, kMiddle = 128, kHat = 88, kShoes = 104, kChannels = 4;
	const auto rowOf = [&](const std::vector<std::uint8_t> &picture, std::size_t y) {
		const auto first = picture.begin() + static_cast<std::ptrdiff_t>((y * kWide + kMiddle - 8) * kChannels);
		return std::vector<std::uint8_t>(first, first + 16 * kChannels);
	};
	stage->state.unseen = true;
	const auto empty = stage->shown(kStart);
	PT_CHECK(rowOf(held, kHat) != rowOf(empty, kHat) && rowOf(held, kShoes) == rowOf(empty, kShoes));
}

// The Pastoria Gym's water switches (zone 122): the level's own is pressed in, and a press turns all of them over 28
// frames, that one in and the others out (tools/harness/moving_props.py switch).
void switchesTurn(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &base) {
	constexpr std::size_t kFrames = 15;
	constexpr std::uint32_t kHigh = 0xEF, kMiddle = 0xF0, kLow = 0xF1;
	const auto frames = [&](std::uint8_t level, const std::optional<script::WaterMove> &press) {
		return std::array{apps::switchFrame(kLow, level, press, kFrames), apps::switchFrame(kMiddle, level, press, kFrames),
						  apps::switchFrame(kHigh, level, press, kFrames)};
	};
	PT_CHECK((frames(1, {}) == std::array<std::size_t, 3>{0, 14, 0} && frames(2, {}) == std::array<std::size_t, 3>{0, 0, 14}));
	PT_CHECK((frames(0, script::WaterMove{1, 2}) == std::array<std::size_t, 3>{1, 13, 13}));
	PT_CHECK((frames(0, script::WaterMove{1, 27}) == std::array<std::size_t, 3>{13, 1, 1}));
	PT_CHECK((frames(0, script::WaterMove{1, 90}) == std::array<std::size_t, 3>{14, 0, 0}));
	auto stage = stageAt(image, tree, base, 122, {17, 11});  // below the middle level's switch
	if (!stage) {
		return;
	}
	const auto shown = [&](std::uint8_t level, const std::optional<script::WaterMove> &press) {
		stage->drawing->showSwitches(level, press);
		return stage->shown(kStart);
	};
	const auto in = shown(1, {}), out = shown(0, {});
	PT_CHECK(in != out && shown(0, script::WaterMove{1, 90}) == out && shown(0, script::WaterMove{1, 0}) == in);
}

// The Pastoria Gym (zone 122): its water moves a pose every 2 frames, 121 to a round.
void gymWater(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &base) {
	auto stage = stageAt(image, tree, base, 122, {13, 30});
	if (!stage) {
		return;
	}
	constexpr std::int32_t kMiddleLevel = 0x20000;
	constexpr std::uint64_t kRound = 242;
	const auto dry = stage->shown(kStart);
	stage->drawing->showGymWater(kMiddleLevel);
	const auto first = stage->shown(kStart), same = stage->shown(kStart + 1), next = stage->shown(kStart + 2);
	PT_CHECK(!first.empty() && first != dry && same == first && next != first);
	PT_CHECK(stage->shown(kStart + kRound) == first);
	// In 16 frames the lines move 2 pixels left and 2 down, as in the game's pictures.
	const auto later = stage->shown(kStart + 16);
	constexpr std::size_t kWide = 256, kLeft = 2, kDown = 2;
	int same16 = 0, all = 0;
	for (std::size_t y = 68; y < 104; ++y) {
		for (std::size_t x = 152; x < 208; ++x, ++all) {
			const std::size_t from = (y * kWide + x) * 4, to = ((y + kDown) * kWide + x - kLeft) * 4;
			same16 += std::abs(first[from] - later[to]) <= 24 ? 1 : 0;
		}
	}
	PT_CHECK(same16 * 10 > all * 9);
}

// Running down that slope, two tiles high: the player's height follows the ground within a step, and the camera has it
// 12 frames later, though its place at once (tools/harness/zone_camera_late.py).
void slopeHeights(const rom::Image &image, const apps::PlayOptions &base) {
	apps::PlayOptions options = base;
	options.zone = 356;
	options.at = {553, 677};
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	constexpr std::int32_t kTile = sim::FieldWorld::kTileUnits, kFoot = 681 * kTile, kTop = 679 * kTile, kFine = 1 << 8;
	constexpr int kFrames = 110;
	std::vector<std::int32_t> heights;
	std::size_t within = 0, wrong = 0;
	for (int f = 0; f < kFrames; ++f) {
		PT_CHECK((*game)->step({.dz = 1}).has_value());
		const sim::FieldState &state = (*game)->state();
		const auto at = sim::position(state), camera = sim::cameraPosition(state);
		const std::int32_t ground = std::clamp(kFoot - at[2], 0, kFoot - kTop);
		wrong += std::abs(at[1] - ground) > kFine;
		within += at[1] % kTile != 0;
		heights.push_back(at[1]);
		const std::size_t before = heights.size() - 1;
		wrong += camera[1] != heights[before - std::min(before, sim::CameraHeights::kLate)] || camera[2] != at[2];
		auto kept = sim::load(sim::save(state));
		wrong += !kept || !(*kept == state);
	}
	PT_CHECK(wrong == 0 && within > 4 && heights.front() == 2 * kTile && heights.back() == 0);
}

// 191's climb of eight tiles in zone 469 (tools/harness/ride_heights.py): from the first frame the ride is on the
// wall before the player, facing up it.
void climbRides(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 469;
	auto stage = stageAt(image, tree, base, kZone, {705, 340});
	if (!stage) {
		return;
	}
	stage->state.facing = sim::Facing::Up;
	const auto before = stage->shown(kStart);
	sim::FieldState &state = stage->state;
	state.climb = sim::Climb{0, sim::kClimbFirst, false, 5 * sim::FieldWorld::kTileUnits / 2};
	// The ride lies on the wall in the player's full view: about 250 pixels in the game.
	const auto ridden = stage->shown(kStart);
	std::size_t seen = 0;
	for (std::size_t i = 0; i < std::min(before.size(), ridden.size()); i += render::kRgbaBytes) {
		seen += before[i] != ridden[i] || before[i + 1] != ridden[i + 1] || before[i + 2] != ridden[i + 2];
	}
	PT_CHECK(seen > 200 && seen < 500);
	const auto [on, first] = sim::climbMove(*state.climb);
	PT_CHECK(on == sim::ClimbPart::On && first == 0);
}

// Behind the Distortion World (tools/harness/distortion_backdrop.py): its picture shows where the map has nothing, its
// sprites move a step each 2 frames and back when the frames go back, and it is darker higher up.
void behindTheWorld(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &base) {
	using Backdrop = apps::DistortionBackdrop;
	constexpr std::uint16_t kZone = 582, kUpper = 573;
	PT_CHECK(Backdrop::level(kUpper, {289, 1}) == 12 && Backdrop::level(580, {115, 6}) == 2);
	PT_CHECK(Backdrop::level(kZone, {1, 9}) == 0 && Backdrop::level(kZone, {1, 13}) == 12);
	PT_CHECK((Backdrop::speeds(kZone, {1, 9}) == std::array{0.5f, 0.75f, 1.0f, 1.25f}));
	PT_CHECK((Backdrop::speeds(kZone, {1, 11}) == std::array{1.0f, 2.25f, 4.0f, 6.25f}));
	PT_CHECK((Backdrop::speeds(kZone, {1, 13}) == std::array{-1.5f, -3.75f, -6.0f, -11.25f}));
	PT_CHECK(Backdrop::speeds(kUpper, {1, 13}) == Backdrop::speeds(kZone, {1, 9}));
	auto stage = stageAt(image, tree, base, kZone, {15, 25});
	if (!stage) {
		return;
	}
	const auto light = [](const std::vector<std::uint8_t> &picture) {
		std::size_t all = 0;
		for (std::size_t i = 0; i < picture.size(); ++i) {
			all += i % render::kRgbaBytes == render::kAlpha ? std::size_t{0} : std::size_t{picture[i]};
		}
		return all;
	};
	const auto differ = [](const std::vector<std::uint8_t> &a, const std::vector<std::uint8_t> &b) {
		std::size_t count = 0;
		for (std::size_t i = 0; i < std::min(a.size(), b.size()); i += render::kRgbaBytes) {
			count += !std::equal(a.begin() + static_cast<std::ptrdiff_t>(i),
								 a.begin() + static_cast<std::ptrdiff_t>(i + render::kRgbaBytes),
								 b.begin() + static_cast<std::ptrdiff_t>(i));
		}
		return count;
	};
	const auto without = stage->shown(kStart);
	stage->drawing->showBackdrop(Backdrop::Look{1, 9});
	const auto first = stage->shown(kStart), same = stage->shown(kStart + 1), later = stage->shown(kStart + 40);
	const auto back = stage->shown(kStart);
	PT_CHECK(first.size() == without.size() && first[2] > 100 && without[2] == 0);  // the blue of the first pixel
	PT_CHECK(first == same && differ(first, later) > 2000 && differ(first, back) < 100);
	stage->drawing->showBackdrop(Backdrop::Look{289, 9});
	PT_CHECK(light(stage->shown(kStart)) * 4 < light(first) * 3);
	stage->drawing->showBackdrop(std::nullopt);
	PT_CHECK(stage->shown(kStart) == without);
}

// The rod out on the water west of Twinleaf Town's bank: the look changes 11 frames into the cast, for the girl too.
void rodShows(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &base) {
	constexpr std::uint16_t kGirl = 97;
	for (const std::uint16_t look : {std::uint16_t{0}, kGirl}) {
		apps::PlayOptions options = base;
		options.look = look;
		auto stage = stageAt(image, tree, options, 411, {111, 894});
		if (!stage) {
			return;
		}
		stage->state.ride = sim::Ride::Surf;
		stage->state.facing = sim::Facing::Left;
		const auto usual = stage->shown(kStart);
		std::vector<std::vector<std::uint8_t>> pictures;
		for (const std::uint16_t frame : std::array<std::uint16_t, 5>{10, 11, 17, 25, 33}) {
			stage->drawing->showCast(sim::fishing::Cast{.frames = frame, .hooked = {}});
			pictures.push_back(stage->shown(kStart));
		}
		PT_CHECK(pictures[0] == usual);
		for (std::size_t i = 1; i < pictures.size(); ++i) {
			PT_CHECK(pictures[i] != pictures[i - 1]);
		}
	}
}

}  // namespace

// The picture of a boulder that fills a hole (boulder-holes.md): it slides a tile, 0x2000 with each of the first 8 drops,
// until the boulder is on it; then it is up and down a pixel by turns from frame 27 to 40.
void boulderSettles() {
	for (std::uint16_t at = 0; at < 90; ++at) {
		const int slid = at < 3 || at >= 25 ? 0 : std::min((at - 1) / 2, 8);
		const int up = at < 27 || at >= 41 ? 0 : (at - 27) / 2 % 2 == 0 ? 0x1000 : -0x1000;
		PT_CHECK((apps::fallShift({.kind = sim::FallKind::Fill, .value = 8, .elapsed = at}) ==
				  apps::FallShift{slid * 0x2000, up}));
		PT_CHECK(apps::fallShift({.kind = sim::FallKind::Sink, .elapsed = at}) == apps::FallShift{} &&
				 apps::fallShift({.kind = sim::FallKind::Through, .elapsed = at}) == apps::FallShift{});
	}
}

void modelsMove(const rom::Image &image, const apps::PlayOptions &base) {
	const fs::Tree tree(image);
	lampsAndScreens(image, tree, base);
	honeyTreeShakes(image, tree, base);
	slopePlays(image, tree, base);
	slopeHeights(image, base);
	climbRides(image, tree, base);
	behindTheWorld(image, tree, base);
	rodShows(image, tree, base);
	sunkInMud(image, tree, base);
	switchesTurn(image, tree, base);
	gymWater(image, tree, base);
}

}  // namespace pt::play_test
