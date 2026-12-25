// PlayDrawing: the zone's scene loaded, prepared and swapped, people's frames, and the camera.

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
#include "assets/zone_join.h"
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
#include "sim/field_parts.h"
#include "apps/play_parts.h"

namespace pt::apps {

using rom::Error;
using rom::Result;
using namespace parts;

namespace {

std::array<float, 3> tileMiddle(std::int32_t x, std::int32_t z, float y = 0) {
	return {static_cast<float>(x) * 16 + 8, y, static_cast<float>(z) * 16 + 8};
}

// A made texture nothing draws or keeps: only the map of made ones holds it.
constexpr auto unused = [](const auto &entry) { return entry.second.use_count() == 1; };

}  // namespace

std::array<float, 3> focusOf(const sim::FieldState &state) {
	std::array<std::int32_t, 3> at = sim::position(state);
	for (std::size_t k = 0; k < at.size(); ++k) {
		at[k] += state.drawShift[k];
	}
	return units(at);
}

std::array<float, 3> focusOf(const sim::Person &person) {
	return units(sim::position(person));
}

FallShift fallShift(const sim::Fall &fall) {
	constexpr std::int32_t kFillSlide = 0x2000, kSettleShake = 0x1000;  // an update
	constexpr std::uint32_t kSettleShakes = 7;                          // updates
	if (fall.kind != sim::FallKind::Fill || fall.elapsed < sim::kFallFrom) {
		return {};
	}
	const std::uint32_t done = static_cast<std::uint32_t>(fall.elapsed - sim::kFallFrom) / sim::kFallEvery + 1;
	const std::uint32_t drops = sim::updatesOf(sim::kFillStages);
	if (done < drops) {
		return {.along = static_cast<std::int32_t>(std::min<std::uint32_t>(done, sim::kFillStages[0].updates)) * kFillSlide};
	}
	const std::uint32_t settled = done - drops;
	if (settled == 0 || settled > kSettleShakes) {
		return {};
	}
	return {.up = settled % 2 == 1 ? kSettleShake : -kSettleShake};
}

std::array<std::int32_t, 3> fallenFrom(const sim::FieldState &state, const sim::Person &person) {
	if (!state.fall || state.fall->person != person.index) {
		return {};
	}
	const FallShift fell = fallShift(*state.fall);
	const auto [dx, dz] = sim::field_parts::ahead(person.facing);
	return {dx * fell.along, fell.up, dz * fell.along};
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

std::uint64_t PlayDrawing::keyOf(const assets::ZoneImage &image) {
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
	auto cameras = assets::readCameras(image);
	if (!cameras) {
		return std::unexpected(cameras.error());
	}
	out->cameras_ = std::move(*cameras);
	auto lights = assets::readFieldLights(image, tree);
	if (!lights) {
		return std::unexpected(lights.error());
	}
	out->lights_ = std::move(*lights);
	auto looks = assets::readLooks(image, tree);
	if (!looks) {
		return std::unexpected(looks.error());
	}
	out->looks_ = std::move(*looks);
	auto shadowless = assets::readShadowless(image);
	if (!shadowless) {
		return std::unexpected(shadowless.error());
	}
	out->shadowless_ = std::move(*shadowless);
	auto printLooks = assets::readPrints(image);
	if (!printLooks) {
		return std::unexpected(printLooks.error());
	}
	out->printLooks_ = std::move(*printLooks);
	auto boards = assets::readBoards(image, tree);
	if (!boards) {
		return std::unexpected(boards.error());
	}
	out->boards_ = std::move(*boards);
	auto models = assets::readLookModels(image, tree);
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
	auto player = assets::loadLook(tree, store, options.look, out->looks_, out->models_);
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
	// The boy's looks of each act (looks.md, The player's looks); the girl's are each the next one.
	constexpr std::uint16_t kBoy = 0, kSaving = 198, kFishing = 188, kWatering = 180, kHandingOver = 200;
	constexpr std::array<std::uint16_t, 2> kGirl{97, 263};
	const bool girl = std::ranges::contains(kGirl, options.look);
	if (options.look == kBoy || girl) {
		for (const auto &[boys, wears] : {std::pair{kSaving, &out->savingLook_}, {kFishing, &out->fishingLook_},
										  {kWatering, &out->wateringLook_}, {kHandingOver, &out->handOverLook_}}) {
			const auto look = static_cast<std::uint16_t>(boys + (girl ? 1 : 0));
			auto loaded = assets::loadLook(tree, store, look, out->looks_, out->models_);
			auto worn = loaded ? out->framesOf(*loaded) : std::unexpected(loaded.error());
			if (!worn || worn->empty()) {
				return std::unexpected(Error{std::format("the player's look {}: {}", look,
														 worn ? std::string("no frames") : worn.error().message)});
			}
			out->characters_[look] = std::move(*worn);
			*wears = look;
		}
	}
	if (const auto seatedLook = surfLookOf(options.look)) {
		auto surfing = assets::loadLook(tree, store, *seatedLook, out->looks_, out->models_);
		auto surfingFrames = surfing ? out->framesOf(*surfing) : std::unexpected(surfing.error());
		if (!surfingFrames || surfingFrames->empty()) {
			return std::unexpected(Error{"the surfing look: " + (surfingFrames ? std::string("no frames") : surfingFrames.error().message)});
		}
		out->characters_[*seatedLook] = std::move(*surfingFrames);
		out->surfLook_ = seatedLook;
	}
	if (const auto bikeLook = bikeLookOf(options.look)) {
		auto bike = assets::loadLook(tree, store, *bikeLook, out->looks_, out->models_);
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
		auto frame = frameOf(scene, !character.facesCamera);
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
	if (std::ranges::any_of(scene.vertices, assets::isLit)) {
		frame.lit = scene.vertices;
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
			{b.first, b.count, b.image ? textures.at(*b.image) : nullptr, frame.billboard || b.blend, b.polygonId, b.fogged});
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
		frame.billboard = false;
		const Frame::Part &part = whole->parts[i];
		const auto first = static_cast<std::uint32_t>(frame.indices.size());
		// Only the vertices the part draws, or each frame would hold every frame's.
		std::map<std::uint32_t, std::uint32_t> kept;
		for (std::uint32_t k = part.first; k < part.first + part.count; ++k) {
			const std::uint32_t from = whole->indices[k];
			const auto [at, added] = kept.try_emplace(from, static_cast<std::uint32_t>(frame.vertices.size()));
			if (added) {
				frame.vertices.push_back(whole->vertices[from]);
				if (!whole->lit.empty()) {
					frame.lit.push_back(whole->lit[from]);
				}
			}
			frame.indices.push_back(at->second);
		}
		frame.parts.push_back({first, part.count, part.texture, part.blend, part.polygonId, part.fogged});
	}
	return frames;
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
		if (!characters_.contains(p.look) && !sim::namesVariable(p.look)) {
			looks.insert(p.look);
		}
	}
	return std::vector<std::uint16_t>(looks.begin(), looks.end());
}

assets::Character PlayDrawing::characterOf(std::uint16_t look, std::vector<std::string> &notes) const {
	if (look == sim::kSnowballLook || look == sim::map_block::kBagLook || look == sim::berries::kPatchLook) {
		return {};  // drawSnowballs or drawBags draws it; a berry patch is drawn as its plant, if it has one
	}
	const auto board = boards_.find(look);
	if (!looks_.contains(look) && board == boards_.end()) {
		notes.push_back(std::format("look {}: not in the look table; not drawn", look));
		return {};
	}
	auto character = board != boards_.end()
						 ? assets::loadCharacter(tree_, store_, assets::kBoardArchive, board->second.member, board->second.member)
						 : assets::loadLook(tree_, store_, look, looks_, models_);
	if (!character) {
		notes.push_back(std::format("look {}: {}; not drawn", look, character.error().message));
		return {};
	}
	return std::move(*character);
}

rom::Result<void> PlayDrawing::takePresentLooks(const sim::FieldState &state) {
	for (const sim::Person &person : state.people) {
		const std::uint16_t look = shownLook(person);
		if (working_ || characters_.contains(look) || !sim::drawn(person)) {
			continue;
		}
		const assets::Character character = characterOf(look, notes_);
		std::vector<Frame> frames;
		for (const assets::ZoneScene &scene : character.frames) {
			auto frame = frameOf(scene, boards_.contains(look) || !character.facesCamera);
			if (!frame) {
				return std::unexpected(frame.error());
			}
			frames.push_back(std::move(*frame));
		}
		characters_.emplace(look, std::move(frames));
	}
	return {};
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
	options.doors.push_back(kHealMonitorModel);
	options.anchors = {kLeagueMachineModel, kHealMachineModel};
	options.poses = &poseCache_;
	auto scene = assets::loadZone(image_, tree_, store_, zone, options);
	if (!scene) {
		return std::unexpected(Error{"zone " + std::to_string(zone) + ": " + scene.error().message});
	}
	out.scene = std::move(*scene);
	if (const auto below = below_.find(zone); below != below_.end()) {
		const auto &[number, by] = below->second;
		assets::ZoneOptions far;
		far.around = std::array<float, 2>{around[0] - by[0], around[2] - by[2]};
		far.radius = kRadius;
		far.poses = &poseCache_;
		auto under = assets::loadZone(image_, tree_, store_, number, far);
		if (!under) {
			return std::unexpected(Error{"zone " + std::to_string(number) + ": " + under.error().message});
		}
		assets::join(out.scene, std::move(*under), by);
	}
	for (const assets::ZoneImage &image : out.scene.images) {
		out.keys.push_back(keyOf(image));
	}
	for (const assets::ZoneMover &mover : out.scene.movers) {
		if (std::ranges::contains(out.movers, mover.poses, &MoverModel::poses)) {
			continue;
		}
		out.movers.push_back({mover.poses, {}});
		std::vector<std::uint64_t> &keys = out.moverKeys.emplace_back();
		std::ranges::transform(mover.poses->images, std::back_inserter(keys), keyOf);
	}
	for (const std::uint16_t look : looks) {
		out.characters.emplace(look, characterOf(look, out.scene.notes));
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

rom::Result<std::shared_ptr<const render::Texture>> PlayDrawing::textureOf(std::uint64_t key,
																		   const assets::ZoneImage &image) {
	if (const auto found = made_.find(key); found != made_.end()) {
		return found->second;
	}
	auto texture = renderer_.makeTexture({{image.image.width, image.image.height}, image.image.rgba},
										 {render::Filter::Nearest, image.clampS && image.clampT});
	if (!texture) {
		return std::unexpected(Error{texture.error().message});
	}
	return made_.emplace(key, std::make_shared<const render::Texture>(std::move(*texture))).first->second;
}

rom::Result<bool> PlayDrawing::upload(Prepared &prepared, std::optional<std::chrono::steady_clock::time_point> until) {
	const auto spent = [&] { return until && std::chrono::steady_clock::now() >= *until; };
	while (prepared.textures.size() < prepared.keys.size()) {
		if (spent()) {
			return false;
		}
		const std::size_t i = prepared.textures.size();
		const std::uint64_t key = prepared.keys[i];
		auto texture = textureOf(key, prepared.scene.images[i]);
		if (!texture) {
			return std::unexpected(texture.error());
		}
		prepared.textures.push_back(std::move(*texture));
	}
	for (std::size_t m = 0; m < prepared.movers.size(); ++m) {
		MoverModel &model = prepared.movers[m];
		while (model.textures.size() < prepared.moverKeys[m].size()) {
			if (spent()) {
				return false;
			}
			const std::size_t i = model.textures.size();
			auto texture = textureOf(prepared.moverKeys[m][i], model.poses->images[i]);
			if (!texture) {
				return std::unexpected(texture.error());
			}
			model.textures.push_back(std::move(*texture));
		}
	}
	// A frame at a time: a character may have 32, each a texture.
	for (const auto &[look, character] : prepared.characters) {
		std::vector<Frame> &frames = prepared.frames[look];
		while (frames.size() < character.frames.size()) {
			if (spent()) {
				return false;
			}
			auto frame = frameOf(character.frames[frames.size()], boards_.contains(look) || !character.facesCamera);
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
				frame->litBy = LitBy::Zone;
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
	ready_.push_back({prepared.grid, prepared.around, prepared.scene, prepared.keys, {}, prepared.textures, {}, prepared.doors,
					  prepared.movers, prepared.moverKeys});
	if (ready_.size() > kReadyKept) {
		ready_.erase(ready_.begin());
	}
	for (auto &[look, frames] : prepared.frames) {
		characters_.try_emplace(look, std::move(frames));
	}
	assets::ZoneScene &scene = prepared.scene;
	vertices_.clear();
	litVertices_.clear();
	zoneLight_.reset();
	for (const assets::ZoneVertex &v : scene.vertices) {
		if (assets::isLit(v)) {
			litVertices_.emplace_back(vertices_.size(), v);
		}
		vertices_.push_back({v.position, v.color, v.uv});
	}
	indices_ = std::move(scene.indices);
	batches_.clear();
	moving_.clear();
	reflections_.clear();
	batchDoor_.clear();
	batchCount_.clear();
	for (const assets::ZoneBatch &b : scene.batches) {
		const render::Texture *texture = b.image ? prepared.textures[*b.image].get() : nullptr;
		batches_.push_back({b.first, b.count, {texture, b.blend ? render::Blend::Mix : render::Blend::None, b.polygonId, b.fogged}});
		const auto turns = b.image ? std::ranges::find(scene.moving, *b.image, &assets::ZoneMoving::image) : scene.moving.end();
		if (turns != scene.moving.end()) {
			Moving &moving = moving_.emplace_back(Moving{batches_.size() - 1, turns->turns, {}});
			std::ranges::transform(turns->images, std::back_inserter(moving.pictures),
								   [&](std::uint32_t i) { return prepared.textures[i].get(); });
		}
		batchDoor_.push_back(b.group);
		batchCount_.push_back(b.count);
	}
	sceneDoors_ = std::move(scene.doors);
	sceneAnchors_ = std::move(scene.anchors);
	const std::vector<Mover> before = std::exchange(movers_, {});
	for (const assets::ZoneMover &mover : scene.movers) {
		const auto model = std::ranges::find(prepared.movers, mover.poses, &MoverModel::poses);
		// One that was there goes on with what it does.
		const auto same = std::ranges::find_if(before, [&](const Mover &m) {
			return m.at == mover.at && moverModels_[m.model].poses == mover.poses && prepared.grid == grid_;
		});
		Mover &added = movers_.emplace_back(same != before.end() ? *same : Mover{});
		added.model = static_cast<std::size_t>(model - prepared.movers.begin());
		added.at = mover.at;
	}
	moverModels_ = std::move(prepared.movers);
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

void PlayDrawing::setTime(std::uint8_t hour, std::uint8_t minute, std::uint8_t second) {
	constexpr std::uint32_t kMinute = 60, kHour = 60 * kMinute, kStep = 2;
	time_ = (hour * kHour + minute * kMinute + second) / kStep;
}

std::vector<render::Vertex> PlayDrawing::shown(const Frame &frame) const {
	std::vector<render::Vertex> out = frame.vertices;
	const bool replaced = frame.litBy == LitBy::Field || (frame.litBy == LitBy::Zone && light_.onZone);
	for (std::size_t i = 0; i < frame.lit.size(); ++i) {
		if (assets::isLit(frame.lit[i])) {
			const assets::ZoneVertex &v = frame.lit[i];
			out[i].color = assets::lit(frame.billboard ? assets::facingCamera(v, light_) : v, light_, replaced);
		}
	}
	return out;
}

void PlayDrawing::lightZone() {
	if (zoneLight_ == light_) {
		return;
	}
	for (const auto &[at, vertex] : litVertices_) {
		vertices_[at].color = assets::lit(vertex, light_, light_.onZone);
	}
	zoneLight_ = light_;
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
										   std::span<const Overlay> overlays, std::span<const Overlay> under) {
	const auto began = std::chrono::steady_clock::now();
	auto made = scene(state, aspect);
	constexpr std::array<float, 2> kWhole{256, 192};
	left_ = std::ranges::contains(overlays, kWhole, &Overlay::size);
	over_.clear();
	if (made) {
		for (const Overlay &o : under) {
			if (auto drawn = drawQuad(*made, o.at[0], o.at[1], o.size[0], o.size[1], o.texture, o.blend); !drawn) {
				return std::unexpected(drawn.error());
			}
		}
		if (auto drawn = drawBox(box, *made); !drawn) {
			return std::unexpected(drawn.error());
		}
		for (const Overlay &o : overlays) {
			if (auto drawn = drawQuad(*made, o.at[0], o.at[1], o.size[0], o.size[1], o.texture, o.blend); !drawn) {
				return std::unexpected(drawn.error());
			}
		}
	}
	if (calls_++ > 0) {
		longestCallMs_ = std::max(longestCallMs_, msSince(began));
	}
	return made;
}

}  // namespace pt::apps
