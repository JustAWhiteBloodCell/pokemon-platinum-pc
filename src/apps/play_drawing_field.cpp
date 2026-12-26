// PlayDrawing's field: walkways, breaking rocks, surf, reflections, and the scene each frame.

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

#include "apps/play_dark.h"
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
#include "apps/play_parts.h"

namespace pt::apps {

using rom::Error;
using rom::Result;
using namespace parts;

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

convert::ViewAxes viewFrom(const std::array<float, 3> &o) {
	const float length = std::hypot(o[1], o[2]), distance = std::hypot(o[0], o[1], o[2]);
	convert::ViewAxes view;
	view.back = {o[0] / distance, o[1] / distance, o[2] / distance};
	view.up = {0, o[2] / length, -o[1] / length};
	view.right = {view.up[1] * view.back[2] - view.up[2] * view.back[1], view.up[2] * view.back[0] - view.up[0] * view.back[2],
				  view.up[0] * view.back[1] - view.up[1] * view.back[0]};
	return view;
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
		const convert::ViewAxes view = viewFrom(camera_.offset);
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
	bringNearer(at);
	const Frame &pose = frames[*frame];
	const auto base = static_cast<std::uint32_t>(vertices_.size());
	const auto first = static_cast<std::uint32_t>(indices_.size());
	for (render::Vertex v : shown(pose)) {
		for (std::size_t k = 0; k < 3; ++k) {
			v.position[k] += at[k];
		}
		vertices_.push_back(v);
	}
	for (const std::uint32_t i : pose.indices) {
		indices_.push_back(base + i);
	}
	for (const Frame::Part &part : pose.parts) {
		batches_.push_back({first + part.first, part.count,
							{part.texture.get(), part.blend ? render::Blend::Mix : render::Blend::None, part.polygonId, part.fogged}});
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

float sunkBy(std::uint8_t behaviour, bool isFree) {
	constexpr float kShallow = 12, kDeep = 14, kDeepest = 16;
	switch (behaviour) {
	case 0xA1:  // snow
	case 0xA4:  // mud
	case 0xA6: return kShallow;
	case 0xA2: return kDeep;  // snow
	case 0xA3: return kDeepest;
	case 0xA5:  // mud that holds the player
	case 0xA7: return isFree ? 0 : kDeep;
	default: return 0;
	}
}

rom::Result<float> PlayDrawing::sunkAt(std::uint16_t zone, std::int32_t x, std::int32_t z, bool isFree) {
	constexpr std::int64_t kBehaviourMask = 0xFF;
	auto permission = tiles_->permission(zone, x, z);
	if (!permission) {
		return std::unexpected(permission.error());
	}
	return *permission == sim::FieldWorld::none ? 0 : sunkBy(static_cast<std::uint8_t>(*permission & kBehaviourMask), isFree);
}

void PlayDrawing::addFrame(const Frame &frame, const std::function<render::Vertex(render::Vertex)> &place,
						   std::vector<render::Batch> &batches, std::optional<bool> fogged) {
	const auto base = static_cast<std::uint32_t>(vertices_.size());
	const auto first = static_cast<std::uint32_t>(indices_.size());
	for (const render::Vertex &v : shown(frame)) {
		vertices_.push_back(place(v));
	}
	for (const std::uint32_t i : frame.indices) {
		indices_.push_back(base + i);
	}
	for (const Frame::Part &part : frame.parts) {
		batches.push_back({first + part.first, part.count,
						   {part.texture.get(), part.blend ? render::Blend::Mix : render::Blend::None, part.polygonId,
							fogged.value_or(part.fogged)}});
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

namespace {

constexpr std::array<std::array<float, 2>, 4> kWays{{{0, -1}, {0, 1}, {-1, 0}, {1, 0}}};  // by Facing

// How far the fishing look stands from the player's place: the first two pictures of a way, then the last two.
std::array<float, 3> rodShift(sim::Facing facing, std::size_t picture) {
	constexpr std::array<std::array<std::array<float, 3>, 2>, 4> kShifts{{{},
																		  {{{0, 0, 0}, {0, 0, 6}}},
																		  {{{1, 0, 0}, {-5, 0, 0}}},
																		  {{{-1, 0, 0}, {5, 0, 0}}}}};
	return kShifts[static_cast<std::size_t>(facing) & 3][picture / 2];
}

}  // namespace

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
	auto at = *rideAt_;
	at[1] += surfRise(state.frames);
	at[2] += kSurfRideSouth;
	return drawRide(surfRide_, kSurfRide, at, state.facing);
}

rom::Result<void> PlayDrawing::drawClimb(const sim::FieldState &state) {
	if (!state.climb) {
		return {};
	}
	constexpr float kTile = 16, kFixed = 1 << 12;
	const auto part = sim::climbMove(*state.climb).first;
	const auto [dx, dz] = kWays[static_cast<std::size_t>(state.facing) & 3];
	auto at = focusOf(state);
	if (part != sim::ClimbPart::Wall) {
		const float along = part == sim::ClimbPart::On ? 1 : 0;
		at = {(static_cast<float>(state.x) + 0.5f + along * dx) * kTile,
			  static_cast<float>(part == sim::ClimbPart::On ? state.climb->foot : state.y) / kFixed,
			  (static_cast<float>(state.z) + 0.5f + along * dz) * kTile};
	}
	bringNearer(at);
	const auto back = static_cast<sim::Facing>(static_cast<std::uint8_t>(state.facing) ^ 1);  // it faces down at rest
	return drawRide(climbRide_, kClimbRide, at, back);
}

rom::Result<void> PlayDrawing::drawRide(std::optional<std::vector<Frame>> &kept, std::uint32_t model,
										std::array<float, 3> at, sim::Facing facing) {
	if (!kept) {
		auto scene = assets::loadPosedModel(tree_, store_, kSurfArchive, model);
		if (!scene) {
			return std::unexpected(Error{std::string("the ride: ") + scene.error().message});
		}
		auto frames = framesOfGroups(*scene);
		if (!frames || frames->empty()) {
			return std::unexpected(frames ? Error{"the ride has no frame"} : frames.error());
		}
		kept = std::move(*frames);
	}
	const auto [fx, fz] = kWays[static_cast<std::size_t>(facing) & 3];
	const Frame &pose = kept->front();
	const auto base = static_cast<std::uint32_t>(vertices_.size());
	const auto first = static_cast<std::uint32_t>(indices_.size());
	for (render::Vertex v : shown(pose)) {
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
		batches_.push_back({first + part.first, part.count,
							{part.texture.get(), part.blend ? render::Blend::Mix : render::Blend::None, part.polygonId, part.fogged}});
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

rom::Result<render::Scene> PlayDrawing::scene(const sim::FieldState &state, float aspect) {
	const auto began = std::chrono::steady_clock::now();
	const auto focus = units(sim::cameraPosition(state));
	camera_ = cameras_.of(state.cameraZone);
	auto grid = grids_->gridOf(state.zone);
	if (!grid) {
		return std::unexpected(grid.error());
	}
	startField(state, *grid);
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

	// Before a load ahead starts: the worker and this share the store, so a look waits for a load to end.
	if (auto taken = takePresentLooks(state); !taken) {
		return std::unexpected(taken.error());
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
	const float away = std::hypot(camera_.offset[0], camera_.offset[1], camera_.offset[2]);
	light_ = lights_.of(state.zone, time_, {-camera_.offset[0] / away, -camera_.offset[1] / away, -camera_.offset[2] / away});
	lightZone();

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
	constexpr std::uint64_t kSwayFrames = 64;  // a plant shows each of its two pictures so long
	const auto draw = [&](std::uint16_t look, const auto &s, std::array<float, 3> shift = {}) {
		// Fog covers people whatever their models say, but not the player in a dark room.
		constexpr bool isPlayer = std::is_same_v<std::remove_cvref_t<decltype(s)>, sim::FieldState>;
		const auto found = characters_.find(look);
		if (found == characters_.end() || found->second.empty()) {
			return;
		}
		const std::vector<Frame> &frames = found->second;
		std::optional<std::size_t> gesture;
		if constexpr (isPlayer) {
			gesture = look == handOverLook_ ? handOverPicture(state.scripted) : std::nullopt;
		} else {
			gesture = bowPicture(state.scripted, s.index, frames.size());
		}
		const std::size_t picture = sim::berries::isPlant(look) ? static_cast<std::size_t>(state.frames / kSwayFrames % 2)
									: isPlayer && canPicture_ && look == wateringLook_ ? *canPicture_
									: isPlayer && rodPicture_ && look == fishingLook_
										? static_cast<std::size_t>(s.facing) * sim::fishing::kRodPictures + *rodPicture_
									: gesture								   ? *gesture
																					 : characterFrame(s, frames.size());
		const Frame &frame = frames[std::min(picture, frames.size() - 1)];
		auto feet = focusOf(s);
		for (std::size_t i = 0; i < 3; ++i) {
			feet[i] += shift[i];
		}
		const auto sunk = sunkAt(state.zone, s.x, s.z, isPlayer && state.mud == 0 && state.motion != sim::Motion::Struggle);
		if (!sunk) {
			failed = sunk.error();
			return;
		}
		feet[1] -= *sunk;
		if (const auto board = boards_.find(look); board != boards_.end()) {
			for (std::size_t i = 0; i < 3; ++i) {
				feet[i] += board->second.offset[i];
			}
		} else {
			feet[2] += kCharacterForward;
			for (std::size_t i = 0; i < 3; ++i) {
				feet[i] += toward[i] * kCharacterNearer;
			}
		}
		addFrame(frame, [&](render::Vertex v) {
			const auto [x, y, z] = v.position;
			v.position = frame.billboard ? std::array<float, 3>{feet[0] + x + up[0] * y, feet[1] + up[1] * y, feet[2] + up[2] * y}
										 : std::array<float, 3>{feet[0] + x, feet[1] + y, feet[2] + z};
			return v;
		}, batches_, !(isPlayer && isDarkRoom(state.zone)));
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
	if (auto prints = drawPrints(state, focus, kRadius); !prints) {
		return std::unexpected(prints.error());
	}
	if (auto shadows = drawShadows(state, focus, kRadius); !shadows) {
		return std::unexpected(shadows.error());
	}
	if (auto soils = drawSoils(state, focus, kRadius); !soils) {
		return std::unexpected(soils.error());
	}
	for (const sim::Person &person : state.people) {
		if (sim::drawn(person) && from(focusOf(person)) <= kRadius) {
			// 617's shake moves only the sprite (script-commands/600-699.md, Command 617).
			const bool shaken = shownShake_ && sim::namedBy(person, shownShake_->person);
			const auto [x, z] = shaken ? script::shakeOffset(*shownShake_) : std::array<std::int32_t, 2>{};
			const auto [fellX, fellY, fellZ] = fallenFrom(state, person);
			draw(shownLook(person), person, units({x + fellX, sim::riseOf(state, person) + fellY, z + fellZ}));
		}
	}
	if (failed) {
		return std::unexpected(*failed);
	}
	if (auto marked = drawMarks(state, up); !marked) {
		return std::unexpected(marked.error());
	}
	if (auto covered = drawCovers(state, focus, kRadius); !covered) {
		return std::unexpected(covered.error());
	}
	if (auto traces = drawTraces(state, focus, kRadius); !traces) {
		return std::unexpected(traces.error());
	}
	if (auto grass = drawGrass(state, focus, kRadius); !grass) {
		return std::unexpected(grass.error());
	}
	if (auto patches = drawPatches(state); !patches) {
		return std::unexpected(patches.error());
	}
	if (auto balls = drawSnowballs(state, focus, kRadius); !balls) {
		return std::unexpected(balls.error());
	}
	if (auto bags = drawBags(state, focus, kRadius); !bags) {
		return std::unexpected(bags.error());
	}
	if (auto floating = drawFloating(state, focus, kRadius); !floating) {
		return std::unexpected(floating.error());
	}
	if (auto drawn = drawSurf(state); !drawn) {
		return std::unexpected(drawn.error());
	}
	if (auto drawn = drawClimb(state); !drawn) {
		return std::unexpected(drawn.error());
	}
	if (state.unseen || sim::hiddenInWarp(state)) {
		// Not drawn: a script hides the player, or the door is not open yet.
	} else if (rodPicture_ && fishingLook_) {
		auto shift = rodShift(state.facing, *rodPicture_);
		shift[1] += state.ride == sim::Ride::Surf ? surfRise(state.frames) - kSurfSeat : 0;
		draw(*fishingLook_, state, shift);
	} else if (handsOver_ && handOverLook_) {
		draw(*handOverLook_, state);
	} else if (state.motion == sim::Motion::Hop || state.motion == sim::Motion::Struggle) {
		draw(playerLook_, state, {0, hopHeight(state.frame), 0});
	} else if (state.climb && sim::climbMove(*state.climb).first != sim::ClimbPart::Wall) {
		draw(playerLook_, state, {0, hopHeight(sim::climbMove(*state.climb).second), 0});
	} else if (const bool leaps = state.motion == sim::Motion::Leap; leaps || state.motion == sim::Motion::Jump) {
		const float raised = leaps ? leapHeight(state.frame) : jumpHeight(state.frame);
		draw(state.ride == sim::Ride::Bike && bikeLook_ ? *bikeLook_ : playerLook_, state, {0, raised, 0});
	} else if (state.ride == sim::Ride::Surf && surfLook_) {
		draw(*surfLook_, state, {0, surfRise(state.frames) - kSurfSeat, 0});
	} else if (state.ride == sim::Ride::Bike && bikeLook_) {
		draw(*bikeLook_, state);
	} else {
		draw(canPicture_ && wateringLook_ ? *wateringLook_
			 : saving_ && savingLook_ ? *savingLook_
									  : playerLook_,
			 state);
	}
	if (failed) {
		return std::unexpected(*failed);
	}
	// A door or prop a script animates: its still copy is hidden and its pose drawn, held on its last frame.
	for (std::size_t i = 0; i < zoneBatches_; ++i) {
		batches_[i].count = batchCount_[i];
	}
	for (const Moving &m : moving_) {
		batches_[m.batch].material.texture = m.pictures[m.turns.pictureAt(state.frames - started_)];
	}
	const auto pose = [&](std::size_t d, const Frame &frame) {
		for (std::size_t i = 0; i < zoneBatches_; ++i) {
			if (batchDoor_[i] == d) {
				batches_[i].count = 0;
			}
		}
		const auto base = static_cast<std::uint32_t>(vertices_.size());
		const auto first = static_cast<std::uint32_t>(indices_.size());
		const auto lit = shown(frame);
		vertices_.insert(vertices_.end(), lit.begin(), lit.end());
		for (const std::uint32_t i : frame.indices) {
			indices_.push_back(base + i);
		}
		for (const Frame::Part &part : frame.parts) {
			batches_.push_back({first + part.first, part.count,
								{part.texture.get(), part.blend ? render::Blend::Mix : render::Blend::None, part.polygonId, part.fogged}});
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
	// The door the player goes in at (sim::Passage), on the tile ahead until they walk: its first two animations.
	if (const auto &p = state.passage; p && !p->arriving && p->door) {
		const std::uint16_t moves = sim::doorMoves(*p->door), shuts = static_cast<std::uint16_t>(moves + sim::kDoorWalkFrames);
		const bool closing = p->elapsed >= shuts;
		const std::int32_t doorZ = closing ? state.z : state.z - 1;
		for (std::size_t d = 0; d < sceneDoors_.size() && d < doorFrames_.size(); ++d) {
			const assets::ZoneDoor &placed = sceneDoors_[d];
			const auto &poses = doorFrames_[d][closing ? 1 : 0];
			if (placed.model == *p->door && placed.x >= state.x - 1 && placed.x <= state.x + 2 && placed.z >= doorZ &&
				placed.z <= doorZ + 1 && !poses.empty()) {
				const std::uint32_t elapsed = p->elapsed - (closing ? shuts : 0u);
				pose(d, poses[std::min<std::size_t>((elapsed + 1u) / 2, poses.size() - 1)]);
				break;
			}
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
	// The healing machine's monitor, through its poses once with the balls' animation.
	if (const auto glow = shownHeal_ ? script::healGlowFrame(*shownHeal_) : std::nullopt) {
		const std::size_t step = *glow / kPropPoseFrames;
		for (std::size_t d = 0; d < sceneDoors_.size() && d < doorFrames_.size(); ++d) {
			if (sceneDoors_[d].model == kHealMonitorModel && step < doorFrames_[d][0].size()) {
				pose(d, doorFrames_[d][0][step]);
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
	if (auto drawn = drawLeagueBalls(state.zone); !drawn) {
		return std::unexpected(drawn.error());
	}
	if (auto drawn = drawWalkways(state.zone); !drawn) {
		return std::unexpected(drawn.error());
	}
	if (auto drawn = drawGymModels(state.zone); !drawn) {
		return std::unexpected(drawn.error());
	}
	if (auto drawn = drawGymWater(state); !drawn) {
		return std::unexpected(drawn.error());
	}
	if (auto drawn = drawBreak(state); !drawn) {
		return std::unexpected(drawn.error());
	}
	if (auto beams = drawBeams(state, focus, kRadius); !beams) {
		return std::unexpected(beams.error());
	}
	const render::Matrix view = assets::fieldView(camera_, focus, aspect);
	if (auto drawn = drawMovers(state, view); !drawn) {
		return std::unexpected(drawn.error());
	}
	if (auto drawn = drawBehind(view, state); !drawn) {
		return std::unexpected(drawn.error());
	}
	// Reflections are opaque and lie under the water: drawn first, as the DS draws opaque polygons before
	// translucent ones, the water's surface mixes over them.
	batches_.insert(batches_.begin(), reflections_.begin(), reflections_.end());
	return render::Scene{
		vertices_, indices_, {batches_, view, {0, 0, 0, 1}, kFieldEdges,
							weatherFog_ ? weatherFog_ : zoneFog(state.zone, badges_), {},
							std::span<const render::Batch>(batches_).first(backdrops_), shownPoison_}, {}};
}

}  // namespace pt::apps
