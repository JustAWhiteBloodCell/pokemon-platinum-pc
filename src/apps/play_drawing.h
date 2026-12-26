#pragma once

#include <set>

#include "apps/distortion_backdrop.h"
#include "apps/play_grass.h"
#include "apps/play_prints.h"
#include "apps/play_shadow.h"
#include "apps/play_traces.h"
#include "apps/play_message.h"
#include "apps/play_types.h"
#include "assets/field_light.h"
#include "assets/zone_animations.h"
#include "convert/model.h"
#include "sim/berries.h"
#include "sim/berries_watering.h"
#include "sim/distortion.h"
#include "sim/map_block.h"

// The zone drawn around the player: breaks, surf and bike looks, reflections, and PlayDrawing (play.md).
namespace pt::apps {

// 670's break (docs/design/field-moves.md, Break): the archive of its models, and which frame of a posed break of
// `frames` frames shows `elapsed` frames after 670; none before the first or after the last.
inline constexpr const char *kBreakArchive = "graphic/hiden_effect.narc";
inline constexpr std::uint16_t kBreakFirstStep = 5;
[[nodiscard]] std::optional<std::size_t> breakFrame(std::uint16_t elapsed, std::size_t frames);

// The surfing player (docs/design/field-moves.md, Surf): the seated look for each walking look, the model of what the
// player rides, how high the seated player and the ride stand over the water `frames` steps in, and how high a hop
// lifts the player on its `frame`th frame.
// A walking look and the look it rides with.
struct RideLook {
	std::uint16_t walking = 0, riding = 0;
};
// The boy's 0, and the girl's 97 and 263, which name the same texture set (re/field-moves.md, Surfing).
inline constexpr std::array<RideLook, 3> kSurfLooks{{{0, 178}, {97, 179}, {263, 179}}};
[[nodiscard]] std::optional<std::uint16_t> surfLookOf(std::uint16_t walking);
// The picture a movement action under way has a body show, of a look with `pictures` (docs/design/overworld-view.md,
// At a Pokémon Center): the player's hands with the Pokémon, in the look for it, and a nurse's bow. None otherwise.
[[nodiscard]] std::optional<std::size_t> handOverPicture(std::span<const sim::Scripted> moves);
[[nodiscard]] std::optional<std::size_t> bowPicture(std::span<const sim::Scripted> moves, std::int32_t person,
													std::size_t pictures);
// On the bike: the boy's 21, the girl's 98 (re/field-movement.md, The bicycle).
inline constexpr std::array<RideLook, 3> kBikeLooks{{{0, 21}, {97, 98}, {263, 98}}};
[[nodiscard]] std::optional<std::uint16_t> bikeLookOf(std::uint16_t walking);
inline constexpr const char *kSurfArchive = "data/mmodel/fldeff.narc";
inline constexpr std::uint32_t kSurfRide = 81, kClimbRide = 82;
// The seated look is drawn this much lower than the rise, and the ride this far south of the player.
inline constexpr float kSurfSeat = 8;
inline constexpr float kSurfRideSouth = 4;
[[nodiscard]] float surfRise(std::uint64_t frames);
// The "!" over a trainer that saw the player (re/trainer-sight.md, The mark): model kMarkModel of fldeff.narc wearing
// texture set kMarkTextures, kMarkAbove over the trainer's feet and kMarkNearer south, lifted by markHop.
inline constexpr std::uint32_t kMarkModel = 85, kMarkTextures = 4;
inline constexpr float kMarkAbove = 32, kMarkNearer = 1;
// Its hop, in pixels, a height every kMarkHopEvery frames from sim::kEmoteFrom; 0 after.
inline constexpr std::array<float, 7> kMarkHop{6, 10, 12, 12, 10, 6, 0};
inline constexpr std::uint32_t kMarkHopEvery = 2;
[[nodiscard]] float markHop(std::uint32_t elapsed);
// A hidden trainer's cover (sim::coverOf): model kFirstCoverModel + its kind of fldeff.narc, on the trainer's tile.
inline constexpr std::uint32_t kFirstCoverModel = 103;
// A snowball of the Snowpoint Gym (docs/re/ice-and-snow.md, Snowballs), and the pattern animation it breaks with, of
// fldeff.narc.
inline constexpr std::uint32_t kSnowballModel = 78, kSnowballBreaking = 165;
// A patch of the Poké Radar's shaking grass (re/encounters.md, The Poké Radar): a model of fldeff.narc and, by
// sim::radar::Shake, its pattern animation and its textures. It lies a little south of the tile's middle.
inline constexpr std::uint32_t kPatchModel = 0x54;
inline constexpr std::array<std::array<std::uint32_t, 2>, 3> kPatchLooks{{{0xAB, 1}, {0xAC, 2}, {0xAD, 3}}};
inline constexpr std::array<float, 3> kPatchPlace{0, 0, 1};
[[nodiscard]] float hopHeight(std::uint16_t frame);
// A ledge's jump: the player's height in pixels on frame `frame` of the jump (field-movement.md, Ledges).
[[nodiscard]] float jumpHeight(std::uint16_t frame);
// The same for the hop over 0x5A-0x5D (Motion::Leap; distortion-world.md, The hop on 0x5A-0x5D).
[[nodiscard]] float leapHeight(std::uint16_t frame);
// The frame of its animation a water switch of the Pastoria Gym shows, of `frames`: the level's own is pressed in, at the
// last. A press plays it there and all others back from there (docs/re/moving-models.md, The water switches).
[[nodiscard]] std::size_t switchFrame(std::uint32_t model, std::uint8_t level, const std::optional<script::WaterMove> &press,
									  std::size_t frames);
// How far below the ground a person standing on a tile of `behaviour` is drawn: in mud and deep snow (field-movement.md,
// Sunk in mud and snow). `isFree`: the presses freed them from deep mud.
[[nodiscard]] float sunkBy(std::uint8_t behaviour, bool isFree);

// A person's reflection (re/field-moves.md, Reflections): the person's own picture hung upside down below a
// reflective tile, darker, a little north of the feet, by the kind the tile's behaviour gives.
enum class Reflection : std::uint8_t { Ripple, Water, Still };
struct ReflectiveTile {
	std::uint8_t behaviour = 0;
	Reflection kind = Reflection::Water;
};
inline constexpr std::array<ReflectiveTile, 4> kReflectiveTiles{
	{{0x10, Reflection::Water}, {0x16, Reflection::Ripple}, {0x1D, Reflection::Still}, {0x2C, Reflection::Still}}};
struct ReflectionLook {
	float drop = 0;     // below the person's feet, in units
	bool wobbles = false;  // its width swings, or stays
};
inline constexpr std::array<ReflectionLook, 3> kReflectionLooks{{{12, true}, {16, true}, {12, false}}};  // by kind
inline constexpr float kReflectionBack = 7;  // north of the feet
// Its colors are this many 31sts of the person's.
inline constexpr std::uint8_t kReflectionShade = 25, kShadeFull = 31;
[[nodiscard]] std::optional<Reflection> reflectionOn(std::uint8_t behaviour);
// The reflection's width, 1 the person's, `frames` steps in: from 1 up to 1.125, down to 0.875 and back, 1/64 every
// second frame; 1 for a kind that does not wobble.
[[nodiscard]] float reflectionWidth(Reflection kind, std::uint64_t frames);

// The player's place in model units (a tile is 16), from sim::position, drawn shifted by 107's `drawShift`.
std::array<float, 3> focusOf(const sim::FieldState &state);
std::array<float, 3> focusOf(const sim::Person &person);
// The axes of a camera that looks from `offset` at the origin, for what faces it.
[[nodiscard]] convert::ViewAxes viewFrom(const std::array<float, 3> &offset);

// The zone around the player and its characters, made ready for one renderer. The cells near the player, and the
// characters their people wear, are made on a worker thread ahead of need: when the player nears the edge of what is
// loaded, and when the player stands near a warp to another grid, for its far side. Drawing never changes the state.
// The zone below a zone, and from its places to that zone's, in units.
struct ZoneBelow {
	std::uint16_t zone = 0;
	std::array<float, 3> by{};
	bool operator==(const ZoneBelow &) const = default;
};

class PlayDrawing {
	// A key only the class can make: its factory constructs through make_unique, which needs a public constructor.
	struct Made {
		explicit Made() = default;
	};

public:
	PlayDrawing(Made, render::Renderer &renderer, const rom::Image &image, const fs::Tree &tree, cache::Store *store)
		: renderer_(renderer), image_(image), tree_(tree), store_(store) {}
	// The renderer, ROM, tree and store must outlive this. The store is used by one thread at a time.
	[[nodiscard]] static rom::Result<std::unique_ptr<PlayDrawing>> create(render::Renderer &renderer, const rom::Image &image,
																		   const fs::Tree &tree, cache::Store *store,
																		   const PlayOptions &options);
	PlayDrawing(const PlayDrawing &) = delete;
	PlayDrawing &operator=(const PlayDrawing &) = delete;
	~PlayDrawing();

	// A picture drawn over the field, after the message box: its top left and size in the DS screen's pixels, and its
	// texture, which the caller keeps until the picture that draws it has ended. Clear pixels show the field.
	struct Overlay {
		std::array<float, 2> at{}, size{};
		const render::Texture *texture = nullptr;
		render::Blend blend = render::Blend::Mix;
	};
	// The state's picture with the player, the state's people, the pictures `under`, the message box and the overlays in
	// order. It views this object until the next call.
	[[nodiscard]] rom::Result<render::Scene> at(const sim::FieldState &state, float aspect, const MessageBox &box = {},
												std::span<const Overlay> overlays = {},
												std::span<const Overlay> under = {});

	// The game's time of day, which the field's light follows; noon until it is set.
	void setTime(std::uint8_t hour, std::uint8_t minute, std::uint8_t second);
	// The light of a zone at that time, for a scene that keeps the field's; `sight` how it is looked at, a unit vector.
	assets::SeenLight lightIn(std::uint16_t zone, const std::array<float, 3> &sight) const { return lights_.of(zone, time_, sight); }

	// The weather's part of the field's own picture, from the next at(): its fog, and a texture the screen's size behind
	// the zone, where nothing else is drawn. The caller keeps the texture as an overlay's.
	void setWeather(const std::optional<render::Fog> &fog, const render::Texture *behind) {
		weatherFog_ = fog;
		behind_ = behind;
	}

	std::size_t triangles() const { return zoneIndices_ / 3; }
	// The camera a zone is seen by.
	assets::FieldCamera cameraOf(std::uint16_t zone) const { return cameras_.of(zone); }
	std::size_t loads() const { return loads_; }
	// How many times at() had to make scenery on the spot, after the first, and the longest of those.
	std::size_t stalls() const { return stalls_; }
	double longestStallMs() const { return longestStallMs_; }
	// The longest a call to at() took after the first, waits and installing new scenery included.
	double longestCallMs() const { return longestCallMs_; }
	// Draws the player in the saving look (script-commands/600-699.md, Commands 600 and 601) while `saving`, from
	// ScriptState::savingLook; not on the bike, whose look stays.
	void wearSavingLook(bool saving) { saving_ = saving; }
	// The rod out, for the player's look, on the bike and the water too, and the "!" over them (field-movement.md,
	// Fishing).
	void showCast(const std::optional<sim::fishing::Cast> &cast) {
		rodPicture_ = cast ? sim::fishing::rodPicture(*cast) : std::nullopt;
		bite_ = cast ? sim::fishing::marked(*cast) : std::nullopt;
	}
	// The watering can out, for the player's look (docs/design/berries.md, Watering).
	void showWatering(const std::optional<script::Watering> &can) {
		canPicture_ = can ? sim::berries::canPicture(*can) : std::nullopt;
	}
	// The Poké Radar's patches, drawn from now on while they shake.
	void showRadar(const sim::radar::Radar &radar) { radar_ = radar; }
	// The player's badges, a bit each: the Hearthome Gym's dark is thinner with its own (play_dark.h).
	void showBadges(std::uint8_t badges) { badges_ = badges; }
	// The Pastoria Gym's water level and the press under way, which its switches show.
	void showSwitches(std::optional<std::uint8_t> level, const std::optional<script::WaterMove> &press) {
		switchLevel_ = level;
		switchPress_ = press;
	}
	// The honey trees that shake (Game::shakingTrees), looked at as the field or the tree's block loads,
	// but one of kind 0 stands still at once.
	void showTrees(const TreeShakes &trees) { trees_ = trees; }
	// The berry patches as play keeps them: nothing grows in one without them.
	void showGarden(const sim::berries::Patches &patches) { patches_ = patches; }
	// Draws the doors scripts open and shut (ScriptState::doors; O79) from now on.
	void showDoors(std::span<const script::Door> doors) { shownDoors_.assign(doors.begin(), doors.end()); }
	// Draws the animation 572 started on the zone's prop of kAnimatedPropModel (ScriptState::propAnimation), from now on.
	void showPropAnimation(std::optional<script::PropAnimation> shown) { shownProp_ = shown; }
	// Draws 602's balls on the zone's machine of kLeagueMachineModel (ScriptState::leagueProp), from now on.
	void showLeagueProp(std::optional<script::LeagueProp> shown) { shownLeague_ = shown; }
	// Draws 571's balls and the machine's monitor (ScriptState::healMachine), and the player's look of handing over the
	// Pokémon (ScriptState::handingOver), from now on.
	void showHealing(std::optional<script::HealMachine> machine, bool handingOver) {
		shownHeal_ = machine;
		handsOver_ = handingOver;
	}
	// Draws the Sunyshore Gym's walkway props (ScriptState::walkways) at rest at their rotation, from now on; none draws
	// none (field-movement.md, Walkways).
	void showWalkways(std::optional<script::Walkways> shown) { shownWalkways_ = shown; }
	// Draws the Pastoria Gym's water at this height (script::waterHeight), from now on; none draws none.
	void showGymWater(std::optional<std::int32_t> shown) { shownWater_ = shown; }
	// The Canalave Gym's floors and lifts to draw, or the Great Marsh's tram (Game::gymModels); none elsewhere.
	void showGymModels(std::vector<sim::map_block::GymModel> shown) { shownModels_ = std::move(shown); }
	// The Distortion World's floating floors and lifts to draw (Game::floating); none elsewhere.
	void showFloating(std::vector<sim::distortion::Floating> shown) { shownFloating_ = std::move(shown); }
	// The zones that show the one below them too, moved to its place (Game::zonesBelow). Set before the first at(): a
	// zone made ahead by the worker reads it.
	void setBelow(std::map<std::uint16_t, ZoneBelow> below) {
		below_ = std::move(below);
	}
	// What is behind the Distortion World (Game::backdrop); none elsewhere.
	void showBackdrop(std::optional<DistortionBackdrop::Look> shown) { shownBackdrop_ = shown; }
	// Moves the field's picture in bands, as on a step where poison hurts (Game::poisonShake).
	void showPoison(render::Shake shown) { shownPoison_ = shown; }
	// Draws the lift of 603 and 604 (sim::FieldState::lift) at its height, from now on; none leaves it where the map
	// places it (field-movement.md, Lifts).
	void showLift(std::optional<sim::LiftRide> shown) { shownLift_ = shown; }
	// Draws the ship or the boat of 573's trip (ScriptState::sail) where it is by now.
	void showSail(std::optional<script::Sail> shown) { shownSail_ = shown; }
	// Draws 670's break of a tree or rock (ScriptState::breakEffect) on the tile the player faces, from now on; none
	// draws nothing (docs/design/field-moves.md, Break).
	void showBreak(std::optional<script::Break> shown) { shownBreak_ = shown; }
	// Draws 617's shake (ScriptState::personShake) on the person its id names, from now on; none draws none.
	void showShake(std::optional<script::PersonShake> shown) { shownShake_ = shown; }
	// Tells the drawing that something else has the screen, so the field starts again when it is next drawn: what moves by
	// itself then starts over (docs/re/moving-models.md). A picture over the whole field does the same, and so does a warp.
	void fieldLeft() { left_ = true; }
	// The models that move by themselves in the scene drawn last: placed, and in view.
	// The memory of the moving models' poses, of all scenes kept.
	std::size_t poseBytes() const;
	std::array<std::size_t, 2> movers() const { return {movers_.size(), moversInView_}; }
	// Tells the drawing a picture has ended (Renderer::endPicture): textures nothing has drawn since the picture
	// before it ended can go, for the device is done with them.
	void pictureEnded();
	const std::vector<std::string> &notes() const { return notes_; }
	// The grass before people's legs in the last picture.
	const std::vector<GrassCard> &grass() const { return grass_.cards(); }
	// The prints in sand and snow in the last picture.
	const std::vector<Print> &prints() const { return prints_.all(); }
	const std::vector<TraceLeft> &traces() const { return traces_.all(); }

	// Cells within this distance of the player are drawn. Making the next ones starts when the player has gone a
	// quarter of it from where the loaded ones were made around; they are needed at half.
	static constexpr float kRadius = 768;
	// How near a warp, in tiles, the player must stand for its far side to be made ahead.
	static constexpr std::int32_t kWarpNear = 16;
	// A billboard stands 6 units south of its feet and 10 toward the camera along its line of sight: then lintels,
	// counters and mud hide as many rows of the sprite as in the game's pictures (play.md, O31).
	static constexpr float kCharacterForward = 6;
	static constexpr float kCharacterNearer = 10;
	// When false, every load is made on the spot, as before O30: for measuring the difference.
	bool ahead = true;

private:
	// One picture of a character: a billboard's quad, leaning back with the camera, or a model standing upright.
	// Whose colors a lit material shows (field-light.md, The row's colors): the light's, as people do; those the
	// zone's scenery shows; or its own.
	enum class LitBy : std::uint8_t { Field, Zone, Own };
	struct Frame {
		struct Part {
			std::uint32_t first = 0, count = 0;  // indices
			std::shared_ptr<const render::Texture> texture;  // none: vertex colors only
			bool blend = false;
			std::uint8_t polygonId = 0;  // for edge marking (render::Material::polygonId)
			bool fogged = false;         // render::Material::fogged
		};
		std::vector<render::Vertex> vertices;  // at rest, about the character's feet
		std::vector<assets::ZoneVertex> lit;   // the same, of a frame with lit vertices; else empty
		std::vector<std::uint32_t> indices;
		std::vector<Part> parts;
		bool billboard = true;
		LitBy litBy = LitBy::Field;
	};
	// A model that moves by itself, with its poses' textures.
	struct MoverModel {
		std::shared_ptr<const assets::ZonePoses> poses;
		std::vector<std::shared_ptr<const render::Texture>> textures;  // by image
	};
	struct Mover {
		std::size_t model = 0;  // of moverModels_
		std::array<float, 3> at{};
		// A honey tree: the way it shakes, 0 for none, looked at once after each load of the field or of the tree.
		std::optional<std::uint8_t> shakes{};
		// A slope: the round it plays, and the field's frame at which it began.
		std::size_t round = 0;
		std::uint64_t since = 0;
	};
	// Scenery and characters made on the worker, their textures uploaded a few at a time on the main thread.
	struct Prepared {
		std::uint16_t grid = 0;
		std::array<float, 3> around{};
		assets::ZoneScene scene;
		std::vector<std::uint64_t> keys;  // a hash of each image's texels, made on the worker
		std::map<std::uint16_t, assets::Character> characters;
		// Uploaded so far.
		std::vector<std::shared_ptr<const render::Texture>> textures;
		std::map<std::uint16_t, std::vector<Frame>> frames;
		std::vector<std::array<std::vector<Frame>, assets::kDoorAnimations>> doors;  // each scene door's poses
		// The models of the scene's movers, each once, their images' keys, and their textures uploaded so far.
		std::vector<MoverModel> movers;
		std::vector<std::vector<std::uint64_t>> moverKeys;
		bool uploaded() const {
			return textures.size() == keys.size() && frames.size() == characters.size() && doors.size() == scene.doors.size() &&
				   std::ranges::equal(movers, moverKeys, {}, [](const MoverModel &m) { return m.textures.size(); },
									  [](const auto &k) { return k.size(); });
		}
	};


	// Makes the scene of `zone` around a point, with the characters of the zone's people not made yet. Reads only.
	rom::Result<Prepared> prepare(std::uint16_t zone, std::uint16_t grid, std::array<float, 3> around,
								  std::vector<std::uint16_t> looks) const;
	void start(std::uint16_t zone, std::uint16_t grid, std::array<float, 3> around);
	rom::Result<render::Scene> scene(const sim::FieldState &state, float aspect);
	// Adds the box over the scene, in screen space through the inverse of the scene's view.
	rom::Result<void> drawBox(const MessageBox &box, render::Scene &scene);
	// The weather's picture behind the zone, before every other batch.
	rom::Result<void> drawBehind(const render::Matrix &view, const sim::FieldState &state);
	rom::Result<void> drawQuad(render::Scene &scene, float x0, float y0, float width, float height,
							   const render::Texture *texture, render::Blend blend = render::Blend::Mix);
	// The worker's result, if it is done or `wait`; none if no work is under way.
	rom::Result<std::optional<Prepared>> collect(bool wait);
	// Uploads textures of `prepared` until the clock passes `until` (or all, with none); true when all are up.
	rom::Result<bool> upload(Prepared &prepared, std::optional<std::chrono::steady_clock::time_point> until);
	rom::Result<std::vector<Frame>> framesOf(const assets::Character &character);
	// One frame for each group of a posed scene (assets::loadPosedModel), its textures made once.
	rom::Result<std::vector<Frame>> framesOfGroups(const assets::ZoneScene &scene);
	// Notes a start of the field (`started_`), as fieldLeft() and warps have it.
	void startField(const sim::FieldState &state, std::uint16_t grid);
	// The scene's movers in view, each at its pose of the frame.
	// The same for the tile at x, z.
	rom::Result<float> sunkAt(std::uint16_t zone, std::int32_t x, std::int32_t z, bool isFree);
	rom::Result<void> drawMovers(const sim::FieldState &state, const render::Matrix &view);
	// A pose of a model that moves, `at` from its own origin.
	void drawPose(const MoverModel &model, std::size_t shown, const std::array<float, 3> &at);
	// The poses gone by since the field started.
	std::uint64_t movedFor(const sim::FieldState &state) const;
	// Where a mover stands: its place, or how far 573's trip has taken it.
	std::array<float, 3> placeOf(const sim::FieldState &state, const Mover &mover) const;
	// Starts the slope the player steps onto, if any.
	rom::Result<void> stepOnSlope(const sim::FieldState &state);
	// The pose of a mover to draw now.
	rom::Result<std::size_t> poseOf(const sim::FieldState &state, Mover &mover);
	// FNV-1a over an image's size, wrapping and texels: two images with the same key are the same texture.
	static std::uint64_t keyOf(const assets::ZoneImage &image);
	// The texture of an image: the one made before from the same texels, or a new one.
	rom::Result<std::shared_ptr<const render::Texture>> textureOf(std::uint64_t key, const assets::ZoneImage &image);
	// Draws the break shown, loading its frames the first time a kind is shown.
	rom::Result<void> drawBreak(const sim::FieldState &state);
	rom::Result<void> drawSurf(const sim::FieldState &state);
	// 191's ride: on the wall's first tile till the player is on it, under them, and left on the wall's last tile.
	rom::Result<void> drawClimb(const sim::FieldState &state);
	// Moves a place toward the camera as people are, so that what stands there is not behind them.
	void bringNearer(std::array<float, 3> &at) const;
	// The ride of fldeff.narc's `model`, which faces up at rest, kept in `kept`, at a place and turned the player's way.
	rom::Result<void> drawRide(std::optional<std::vector<Frame>> &kept, std::uint32_t model, std::array<float, 3> at,
							   sim::Facing facing);
	rom::Result<void> drawMark(const std::array<float, 3> &feet, float hop, const std::array<float, 3> &up);
	// Draws the "!" over each trainer whose approach shows it and over the player with a bite, loading it the first time, a billboard leaning along `up`.
	rom::Result<void> drawMarks(const sim::FieldState &state, const std::array<float, 3> &up);
	// Draws the cover over each hidden trainer near `focus`, loading each kind the first time.
	rom::Result<void> drawCovers(const sim::FieldState &state, const std::array<float, 3> &focus, float radius);
	// Draws the Poké Radar's patches as they shake (re/encounters.md, The Poké Radar).
	rom::Result<void> drawPatches(const sim::FieldState &state);
	// Draws the shadows of the people near `focus` and of the player.
	rom::Result<void> drawShadows(const sim::FieldState &state, const std::array<float, 3> &focus, float radius);
	// Draws the beams of light of a dark room's trainers near `focus` and of the player (play_dark.h).
	rom::Result<void> drawBeams(const sim::FieldState &state, const std::array<float, 3> &focus, float radius);
	// Puts the triangles of the indices from `first` on in order of nearness. A see-through model drawn so shows its near
	// side alone, as the DS draws no see-through polygon over another of its ID.
	void nearestFirst(std::size_t first);
	// Draws the grass before people's legs near `focus`, loading each kind the first time.
	rom::Result<void> drawTraces(const sim::FieldState &state, const std::array<float, 3> &focus, float radius);
	rom::Result<void> drawPrints(const sim::FieldState &state, const std::array<float, 3> &focus, float radius);
	rom::Result<void> drawGrass(const sim::FieldState &state, const std::array<float, 3> &focus, float radius);
	// Draws the snowballs near `focus`, whole and breaking, loading their model the first time.
	rom::Result<void> drawSnowballs(const sim::FieldState &state, const std::array<float, 3> &focus, float radius);
	// Draws the walkway props shown, loading their models with the zone's textures the first time.
	rom::Result<void> drawWalkways(std::uint16_t zone);
	// Draws 602's balls shown, loading their poses with the zone's textures the first time.
	rom::Result<void> drawLeagueBalls(std::uint16_t zone);
	// `shown` balls on the scene's machine of `model`: at rest, or `glow` frames into their animation.
	rom::Result<void> drawBalls(std::uint16_t zone, std::uint32_t model, std::size_t shown,
								std::optional<std::uint16_t> glow);
	// Draws the Canalave Gym's models shown, each loaded with the zone's textures the first time.
	rom::Result<void> drawGymModels(std::uint16_t zone);
	// Draws the Veilstone Gym's bags and stacks near `focus`, the one pushed and the one breaking as they are now.
	rom::Result<void> drawBags(const sim::FieldState &state, const std::array<float, 3> &focus, float radius);
	// Frame `at` of a field effects' `model` under `animations`: past the last, the last, or from the first again when it
	// `loops`. Loaded the first time, kept by the first animation.
	rom::Result<const Frame *> effectFrame(std::uint32_t model, std::span<const std::uint32_t> animations, std::size_t at,
										   bool loops = false);
	rom::Result<void> drawGymWater(const sim::FieldState &state);
	// The berry patch a person is; null for another.
	const sim::berries::Patch *patchOf(const sim::Person &person) const;
	// The look a person has now: a berry patch's is its plant's.
	std::uint16_t shownLook(const sim::Person &person) const;
	// Draws the soil of each berry patch near `focus` with something planted.
	rom::Result<void> drawSoils(const sim::FieldState &state, const std::array<float, 3> &focus, float radius);
	// Draws the floors and lifts shown, bobbing and fading by the frames since the last picture.
	rom::Result<void> drawFloating(const sim::FieldState &state, const std::array<float, 3> &focus, float radius);
	// A frame's vertices under the field's light.
	std::vector<render::Vertex> shown(const Frame &frame) const;
	// Lights the zone's lit vertices, when the light or the zone drawn is another than before.
	void lightZone();
	// Adds a frame's triangles, each vertex placed by `place`, its batches to `batches`.
	// `fogged`, if set, is in place of what its materials say of fog.
	void addFrame(const Frame &frame, const std::function<render::Vertex(render::Vertex)> &place,
				  std::vector<render::Batch> &batches, std::optional<bool> fogged = {});
	// The reflection of a person on the tile at x, z: by the tile's own behaviour, else the tile south of it.
	rom::Result<std::optional<Reflection>> reflectionAt(std::uint16_t zone, std::int32_t x, std::int32_t z);
	// Adds the reflection of a billboard `frame` whose feet are at `feet`, with the camera's `up`, to reflections_.
	void drawReflection(const Frame &frame, std::array<float, 3> feet, Reflection kind, std::uint64_t frames,
						const std::array<float, 3> &up);
	// A board is a model even when it is one quad (looks 183 and 209).
	rom::Result<Frame> frameOf(const assets::ZoneScene &scene, bool board = false);
	// Draws an uploaded scene from now on, and lets go of textures nothing holds.
	rom::Result<void> swap(Prepared prepared);
	rom::Result<const formats::Events *> eventsOf(std::uint16_t zone);
	// The character of a look, empty with a note where it cannot be drawn. Reads only.
	assets::Character characterOf(std::uint16_t look, std::vector<std::string> &notes) const;
	// Makes the frames of the looks `state`'s people have that the zone's events do not name: a variable's (looks 101-116)
	// or one a script gave. Not while the worker reads the store: the next scene after it does.
	rom::Result<void> takePresentLooks(const sim::FieldState &state);
	// The looks of a zone's people that have no frames yet.
	rom::Result<std::vector<std::uint16_t>> newLooks(std::uint16_t zone);
	// Where the nearest warp leads whose far side is neither drawn nor made: the far zone, its grid and the arrival's
	// place.
	rom::Result<std::optional<std::tuple<std::uint16_t, std::uint16_t, std::array<float, 3>>>> warpAhead(const sim::FieldState &state);

	render::Renderer &renderer_;
	const rom::Image &image_;
	const fs::Tree &tree_;
	cache::Store *store_;
	std::unique_ptr<sim::FieldSource> grids_;
	std::unique_ptr<sim::FieldWorld> tiles_;  // for the behaviours under people, as reflections need
	std::map<std::uint16_t, std::uint32_t> looks_;
	std::set<std::uint16_t> shadowless_;  // the looks without a shadow
	std::map<std::uint16_t, assets::LookPrints> printLooks_;
	std::map<std::uint16_t, std::uint32_t> models_;  // each look's model
	std::map<std::uint16_t, assets::Board> boards_;
	std::map<std::uint16_t, formats::Events> events_;  // by zone, read as needed
	assets::FieldCameras cameras_;
	assets::FieldLights lights_;
	std::uint32_t time_ = formats::kLightDay / 2;  // of day, in steps of 2 seconds
	// The shadows' look as last drawn (drawShadows).
	struct ShownShadow {
		std::uint16_t zone = 0;
		std::uint64_t frame = 0;
		ShadowLook look;
	};
	std::optional<ShownShadow> shadow_;
	assets::SeenLight light_;                      // the field's now
	std::optional<assets::SeenLight> zoneLight_;   // what litVertices_ are drawn under
	std::vector<std::pair<std::size_t, assets::ZoneVertex>> litVertices_;  // the zone's, by their place in vertices_
	assets::FieldCamera camera_;  // the zone's drawn
	std::uint16_t playerLook_ = 0;
	std::optional<std::uint16_t> savingLook_;  // the player's look while the save script runs
	std::optional<std::uint16_t> surfLook_;    // the player's seated look while surfing
	std::optional<std::uint16_t> bikeLook_;    // the player's look on the bike
	bool saving_ = false;
	std::optional<std::uint16_t> fishingLook_;
	std::optional<std::size_t> rodPicture_;  // of `fishingLook_`'s four a way, while it shows
	std::optional<std::uint16_t> wateringLook_;
	std::optional<std::size_t> canPicture_;  // of `wateringLook_`, while the can shows
	sim::radar::Radar radar_{};
	std::uint8_t badges_ = 0;
	std::optional<render::Fog> weatherFog_;
	const render::Texture *behind_ = nullptr;
	sim::berries::Patches patches_{};
	std::optional<std::uint32_t> bite_;  // the frames since the "!" rose
	formats::Font font_;
	std::array<MessageArt, kFrameStyles> arts_;  // by frame
	std::optional<fs::Archive> banks_;  // pl_msg.narc
	MessageBox boxDrawn_;  // what boxTexture_ shows
	std::shared_ptr<const render::Texture> boxTexture_;
	// Box textures replaced: let go once the picture after the one they were replaced in has ended.
	std::vector<std::shared_ptr<const render::Texture>> boxLeaving_, boxGone_;

	std::future<rom::Result<Prepared>> worker_;
	std::optional<std::pair<std::uint16_t, std::array<float, 3>>> working_;  // grid and point being made
	std::optional<Prepared> next_;  // the cells around the player, made, swapped in when uploaded
	// Made and not drawn: far sides of warps near the player, and scenery drawn before, for a way back. The newest last.
	std::vector<Prepared> ready_;
	static constexpr std::size_t kReadyKept = 8;
	// Textures nothing draws, kept until a picture has ended after the one they were let go in, or until there are
	// more than this; then a swap waits for the device.
	static constexpr std::size_t kUnusedKept = 256;
	std::vector<std::shared_ptr<const render::Texture>> retiring_;  // let go when the last picture ended
	// Uploading textures takes no more than this of a call, unless what is uploaded is needed now.
	static constexpr std::chrono::microseconds kUploadBudget{2000};

	// Every texture uploaded, by a hash of its texels: scenes share them. One held only here is let go at a swap.
	std::map<std::uint64_t, std::shared_ptr<const render::Texture>> made_;
	// The zone's part, then four vertices, six indices and a batch for each character.
	std::vector<std::shared_ptr<const render::Texture>> drawn_;
	std::vector<render::Vertex> vertices_;
	std::vector<render::Batch> over_;  // theirs, drawn after the field's edges and fog
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
	// The zone's batches whose texture moves: the batch, and what it draws by the frame.
	struct Moving {
		std::size_t batch = 0;
		formats::MovingTexture turns;
		std::vector<const render::Texture *> pictures;  // of drawn_
	};
	std::vector<Moving> moving_;
	// Drawn first of all, at the start of batches_ till the next scene: the reflections, and the opaque parts of what moves.
	std::vector<render::Batch> reflections_;
	std::size_t backdrops_ = 0;  // how many of them, the first, are behind the field (drawBehind)
	// The zone's models that move by themselves (play_drawing_movers.cpp).
	std::vector<MoverModel> moverModels_;
	TreeShakes trees_;
	std::optional<std::uint8_t> switchLevel_;
	std::optional<script::WaterMove> switchPress_;
	std::optional<std::array<std::int32_t, 2>> steppedOn_;  // the tile the player last stepped onto
	std::vector<Mover> movers_;
	std::size_t moversInView_ = 0;
	mutable assets::PoseCache poseCache_;
	// The field's frame when it last started, and where the player was at the last picture: what tells a warp.
	std::uint64_t started_ = 0;
	bool left_ = true;
	std::optional<std::array<std::int32_t, 2>> lastTile_;
	std::optional<std::uint16_t> lastGrid_;
	std::size_t zoneVertices_ = 0, zoneIndices_ = 0, zoneBatches_ = 0;
	std::optional<std::uint16_t> grid_;
	std::array<float, 3> anchor_{};
	std::size_t loads_ = 0, stalls_ = 0, calls_ = 0;
	double longestStallMs_ = 0, longestCallMs_ = 0;
	std::vector<std::string> notes_;
	std::map<std::uint16_t, std::vector<Frame>> characters_;  // by look; empty for a look that cannot be drawn
	std::vector<std::uint32_t> doorModels_;
	std::vector<script::Door> shownDoors_;
	std::optional<script::PropAnimation> shownProp_;
	std::optional<script::LeagueProp> shownLeague_;
	std::optional<script::HealMachine> shownHeal_;
	bool handsOver_ = false;
	std::optional<std::uint16_t> handOverLook_;
	std::vector<assets::ZoneAnchor> sceneAnchors_;  // the drawn scene's machines the balls stand on
	std::optional<std::uint16_t> leagueZone_;       // the zone whose textures leagueFrames_ wear
	std::vector<Frame> leagueFrames_;               // the ball at rest, then each frame of its animation
	std::optional<sim::LiftRide> shownLift_;
	std::optional<script::Sail> shownSail_;
	std::optional<script::Walkways> shownWalkways_;
	std::optional<sim::WalkwayRooms> walkwayRooms_;  // read when walkways are first shown
	std::optional<std::int32_t> shownWater_;
	std::optional<std::uint16_t> waterZone_;  // the zone whose textures waterModel_ wears
	std::optional<MoverModel> waterModel_;
	std::vector<sim::map_block::GymModel> shownModels_;
	std::optional<std::uint16_t> gymModelZone_;       // the zone whose textures gymModelFrames_ wear
	std::map<std::uint32_t, Frame> gymModelFrames_;  // by model
	std::optional<std::uint16_t> walkwayZone_;  // the zone whose textures walkwayFrames_ wear
	std::vector<std::pair<std::uint32_t, Frame>> walkwayFrames_;  // by model
	// The drawn scene's doors with their poses, and each zone batch's door and indices.
	std::vector<assets::ZoneDoor> sceneDoors_;
	std::vector<std::array<std::vector<Frame>, assets::kDoorAnimations>> doorFrames_;
	std::vector<std::optional<std::uint32_t>> batchDoor_;
	std::vector<std::uint32_t> batchCount_;
	std::optional<script::Break> shownBreak_;
	std::optional<script::PersonShake> shownShake_;
	Prints prints_;
	Traces traces_;
	std::map<Trace, std::vector<Frame>> traceFrames_;
	std::array<float, 3> traceCamera_{};  // the camera's offset traceFrames_ face
	GrassUnderfoot grass_;
	std::map<Grass, std::vector<Frame>> grassFrames_;
	std::array<float, 3> grassCamera_{};  // the camera's offset grassFrames_ face
	std::map<std::uint8_t, std::vector<Frame>> breakFrames_;  // by kind
	std::array<float, 3> breakCamera_{};  // the camera's offset breakFrames_ face
	std::optional<std::vector<Frame>> surfRide_;  // loaded when first needed
	std::optional<std::vector<Frame>> climbRide_;  // the same for 191's
	std::optional<std::vector<Frame>> mark_;      // loaded when first needed
	std::map<std::uint8_t, Frame> covers_;        // by kind, loaded when first needed
	std::map<std::uint32_t, std::vector<Frame>> effectFrames_;  // by the first animation, or the model at rest
	// A floating floor as it is drawn: its opacity and its place in the bobbing.
	struct Afloat {
		int opacity = 0;
		bool waits = false;  // a slow one: no change of opacity at the next step
		int halfSteps = 0;
		bool rising = false;
	};
	std::map<std::uint16_t, ZoneBelow> below_;
	std::optional<DistortionBackdrop::Look> shownBackdrop_;
	render::Shake shownPoison_;
	std::unique_ptr<DistortionBackdrop> backdrop_;  // made when first needed
	std::vector<sim::distortion::Floating> shownFloating_;
	std::vector<Afloat> afloat_;  // by shownFloating_'s order, for zone afloatZone_ at frame afloatFrame_
	std::optional<std::uint16_t> afloatZone_;
	std::uint64_t afloatFrame_ = 0;
	std::vector<Frame> snowball_;                 // its breaking, the first whole; loaded when first needed
	// Where the ride is: on the faced water through the hop onto it, under the player while surfing, left behind
	// through the hop to the bank.
	std::optional<std::array<float, 3>> rideAt_;
};

}  // namespace pt::apps
