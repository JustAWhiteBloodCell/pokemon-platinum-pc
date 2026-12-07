#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "assets/zone.h"
#include "assets/zone_camera.h"
#include "assets/zone_people.h"
#include "cache/store.h"
#include "formats/event.h"
#include "formats/save.h"
#include "fs/tree.h"
#include "render/renderer.h"
#include "rom/rom.h"
#include "script/state.h"
#include "sim/field.h"

// The first playable build (docs/design/play.md): the field's step, the zone drawn around the player through the
// field camera, the player's character, and the zone's people standing as placed. Shared by pt_play's window, its
// pictures and its benchmark, so that R1 measures what is played.
namespace pt::apps {

struct PlayOptions {
	std::filesystem::path rules = "scripts/field";
	std::uint16_t zone = 0;
	std::optional<std::array<std::int32_t, 2>> at;  // a tile; by default the zone's first warp
	std::uint16_t look = 0;  // the player's character, by the look table: 0 the boy, 263 the girl
	sim::Facing facing = sim::Facing::Down;
	// The flags and variables people are placed by: a new game's (none set, all 0) unless a save gives them.
	script::ScriptState scripts;
};

// Where a battery save's player stands and its flags and variables (docs/re/saves.md), into `options`: the zone,
// the tile the game starts the player on when the save is continued, and the facing. The rest of `options` is kept.
[[nodiscard]] rom::Result<void> startFromSave(const formats::Save &save, PlayOptions &options);

// The simulation: the field's state and its step. Knows nothing of drawing.
class Game {
public:
	[[nodiscard]] static rom::Result<std::unique_ptr<Game>> create(const rom::Image &image, const PlayOptions &options);
	Game(const Game &) = delete;
	Game &operator=(const Game &) = delete;

	// On an error the state is unchanged.
	[[nodiscard]] rom::Result<void> step(const sim::FieldInput &input);
	// The rules again from their folder; on an error the old rules stay.
	[[nodiscard]] rom::Result<void> reload();

	const sim::FieldState &state() const { return state_; }
	const script::ScriptState &scripts() const { return scripts_; }
	// The whole simulation state, the field's and the scripts', as bytes; load() takes them back whole or not at all.
	[[nodiscard]] std::vector<std::uint8_t> save() const;
	[[nodiscard]] rom::Result<void> load(std::span<const std::uint8_t> bytes);
	const std::filesystem::path &rules() const { return rules_; }

private:
	Game(std::unique_ptr<sim::FieldWorld> world, std::filesystem::path rules)
		: world_(std::move(world)), rules_(std::move(rules)) {}

	std::unique_ptr<sim::FieldWorld> world_;  // before the field, which asks it
	std::optional<sim::Field> field_;
	std::filesystem::path rules_;
	sim::FieldState state_;
	script::ScriptState scripts_;
};

// Which of a character's `frames` shows the state, from 0. Sets of 16 frames or more: four a facing, in the order up,
// down, left, right, the running ones from 16 (`likely`); the walk cycle is a `guess`. Sets of 4 to 15: one a facing.
// Fewer: the first.
std::size_t characterFrame(const sim::FieldState &state, std::size_t frames = 32);
std::size_t characterFrame(const sim::Person &person, std::size_t frames = 32);

// A fixed walk for measuring and for pictures, running: a direction held until the player bumps into something or 256
// steps have gone, then another from a fixed sequence. The same states give the same walk.
class Tour {
public:
	sim::FieldInput next(const sim::FieldState &state);

private:
	std::uint32_t seed_ = 1;
	std::uint32_t way_ = 0;
	std::uint64_t held_ = 0;
};

// The player's place in model units (a tile is 16), from sim::position.
std::array<float, 3> focusOf(const sim::FieldState &state);
std::array<float, 3> focusOf(const sim::Person &person);

// The zone around the player and its characters, made ready for one renderer. The cells near the player, and the
// characters their people wear, are made on a worker thread ahead of need: when the player nears the edge of what is
// loaded, and when the player stands near a warp to another grid, for its far side. Drawing never changes the state.
class PlayDrawing {
public:
	// The renderer, ROM, tree and store must outlive this. The store is used by one thread at a time.
	[[nodiscard]] static rom::Result<std::unique_ptr<PlayDrawing>> create(render::Renderer &renderer, const rom::Image &image,
																		   const fs::Tree &tree, cache::Store *store,
																		   const PlayOptions &options);
	PlayDrawing(const PlayDrawing &) = delete;
	PlayDrawing &operator=(const PlayDrawing &) = delete;
	~PlayDrawing();

	// The state's picture with the player and the state's people. It views this object until the next call.
	[[nodiscard]] rom::Result<render::Scene> at(const sim::FieldState &state, float aspect);

	std::size_t triangles() const { return zoneIndices_ / 3; }
	std::size_t loads() const { return loads_; }
	// How many times at() had to make scenery on the spot, after the first, and the longest of those.
	std::size_t stalls() const { return stalls_; }
	double longestStallMs() const { return longestStallMs_; }
	// The longest a call to at() took after the first, waits and installing new scenery included.
	double longestCallMs() const { return longestCallMs_; }
	// Tells the drawing a picture has ended (Renderer::endPicture): textures nothing has drawn since the picture
	// before it ended can go, for the device is done with them.
	void pictureEnded();
	const std::vector<std::string> &notes() const { return notes_; }

	// Cells within this distance of the player are drawn. Making the next ones starts when the player has gone a
	// quarter of it from where the loaded ones were made around; they are needed at half.
	static constexpr float kRadius = 768;
	// How near a warp, in tiles, the player must stand for its far side to be made ahead.
	static constexpr std::int32_t kWarpNear = 16;
	// A billboard stands 6 units south of its feet and 16 toward the camera along its line of sight: in the game's
	// pictures the sprite is 5 pixels lower than on the feet, one row taller, and in front of a doorway's wall
	// (play.md, O31; the split between the two is a guess).
	static constexpr float kBillboardForward = 6;
	static constexpr float kBillboardNearer = 16;
	// When false, every load is made on the spot, as before O30: for measuring the difference.
	bool ahead = true;

private:
	// One picture of a character: a billboard's quad, leaning back with the camera, or a model standing upright.
	struct Frame {
		struct Part {
			std::uint32_t first = 0, count = 0;  // indices
			std::shared_ptr<const render::Texture> texture;  // none: vertex colors only
			bool blend = false;
		};
		std::vector<render::Vertex> vertices;  // at rest, about the character's feet
		std::vector<std::uint32_t> indices;
		std::vector<Part> parts;
		bool billboard = true;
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
		bool uploaded() const { return textures.size() == keys.size() && frames.size() == characters.size(); }
	};

	PlayDrawing(render::Renderer &renderer, const rom::Image &image, const fs::Tree &tree, cache::Store *store)
		: renderer_(renderer), image_(image), tree_(tree), store_(store) {}

	// Makes the scene of `zone` around a point, with the characters of the zone's people not made yet. Reads only.
	rom::Result<Prepared> prepare(std::uint16_t zone, std::uint16_t grid, std::array<float, 3> around,
								  std::vector<std::uint16_t> looks) const;
	void start(std::uint16_t zone, std::uint16_t grid, std::array<float, 3> around);
	rom::Result<render::Scene> scene(const sim::FieldState &state, float aspect);
	// The worker's result, if it is done or `wait`; none if no work is under way.
	rom::Result<std::optional<Prepared>> collect(bool wait);
	// Uploads textures of `prepared` until the clock passes `until` (or all, with none); true when all are up.
	rom::Result<bool> upload(Prepared &prepared, std::optional<std::chrono::steady_clock::time_point> until);
	rom::Result<std::vector<Frame>> framesOf(const assets::Character &character);
	// A board is a model even when it is one quad (looks 183 and 209).
	rom::Result<Frame> frameOf(const assets::ZoneScene &scene, bool board = false);
	// Draws an uploaded scene from now on, and lets go of textures nothing holds.
	rom::Result<void> swap(Prepared prepared);
	rom::Result<const formats::Events *> eventsOf(std::uint16_t zone);
	// The looks of a zone's people that have no frames yet.
	rom::Result<std::vector<std::uint16_t>> newLooks(std::uint16_t zone);
	// Where the nearest warp leads whose far side is neither drawn nor made: the far zone, its grid and the arrival's place.
	rom::Result<std::optional<std::tuple<std::uint16_t, std::uint16_t, std::array<float, 3>>>> warpAhead(const sim::FieldState &state);

	render::Renderer &renderer_;
	const rom::Image &image_;
	const fs::Tree &tree_;
	cache::Store *store_;
	std::unique_ptr<sim::FieldSource> grids_;
	std::map<std::uint16_t, std::uint32_t> looks_;
	std::map<std::string, std::uint32_t> models_;
	std::map<std::uint16_t, assets::Board> boards_;
	std::map<std::uint16_t, formats::Events> events_;  // by zone, read as needed
	assets::FieldCamera camera_;
	std::uint16_t playerLook_ = 0;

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
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
	std::size_t zoneVertices_ = 0, zoneIndices_ = 0, zoneBatches_ = 0;
	std::optional<std::uint16_t> grid_;
	std::array<float, 3> anchor_{};
	std::size_t loads_ = 0, stalls_ = 0, calls_ = 0;
	double longestStallMs_ = 0, longestCallMs_ = 0;
	std::vector<std::string> notes_;
	std::map<std::uint16_t, std::vector<Frame>> characters_;  // by look; empty for a look that cannot be drawn
};

}  // namespace pt::apps
