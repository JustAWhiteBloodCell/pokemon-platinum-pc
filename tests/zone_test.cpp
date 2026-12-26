// A zone's scene: where blocks go, which texture set a material's names are found in, how instances are merged into
// one scene, and the cameras. Synthetic meshes and texture sets, made here; with PT_ROM, every zone of the player's ROM.
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "assets/zone.h"
#include "assets/zone_animations.h"
#include "assets/zone_join.h"
#include "assets/model_parts.h"
#include "assets/posed_model.h"
#include "assets/zone_camera.h"
#include "formats/encounters.h"
#include "model_fixture.h"

using namespace pt;
using test::Blob;

namespace {

bool near(float a, float b, float tolerance = 1e-3f) { return std::fabs(a - b) <= tolerance; }

// A BTX0 file with an 8x8 four-color texture `texture` and, if given, a palette `palette`.
Blob textureFile(const std::string &texture, const std::string &palette) {
	std::vector<std::tuple<std::string, bool, std::vector<std::uint16_t>>> palettes;
	if (!palette.empty())
		palettes.emplace_back(palette, true, std::vector<std::uint16_t>{0x001F, 0x03E0, 0x7C00, 0x7FFF});
	return test::container("BTX0", 1, {test::block("TEX0", test::texturePayload({{texture, 2, 0, 0, false, Blob(16, 0x1B)}}, palettes))});
}

// One node at rest, a triangle with texture `texture` (none if empty) and one without.
convert::Mesh twoTriangles(const std::string &texture) {
	convert::Mesh mesh;
	mesh.vertices = {{{0, 0, 0}, {0, 0}}, {{8, 0, 0}, {8, 0}}, {{0, 0, 8}, {0, 8}},
					 {{0, 1, 0}, {}}, {{1, 1, 0}, {}}, {{0, 1, 1}, {}}};
	mesh.indices = {0, 1, 2, 3, 4, 5};
	mesh.materials = {{texture, texture.empty() ? "" : "pal"}, {}};
	mesh.batches = {{0, 3, 0}, {3, 3, 1}};
	mesh.links = {{0, 0}};
	mesh.rest = {formats::Transform{}};
	return mesh;
}

// A model with a texture set among its members wears that set and not its own. The set comes from the ROM: a cut one is
// refused, and one without the model's texture leaves it bare, with a note.
void otherTextures() {
	using assets::PosedModel;
	const auto dressed = [](std::vector<PosedModel::MemberFile> members) {
		return PosedModel::of(nullptr, {1, test::syntheticModelFile()}, std::move(members));
	};
	const auto scene = [](const PosedModel &model) {
		assets::ZoneBuilder builder(nullptr);
		PT_CHECK(model.addTo(builder, {}).has_value());
		return builder.finish();
	};
	const auto own = dressed({});
	PT_CHECK(own && own->frames().empty() && scene(*own).images.size() == 1 && scene(*own).notes.empty());
	const Blob set = textureFile("tex", "pal");
	const auto other = dressed({{2, set}});
	PT_CHECK(other && other->frames().empty() && scene(*other).images.size() == 1 && scene(*other).notes.empty());
	PT_CHECK(own && other && scene(*own).images[0].image.rgba != scene(*other).images[0].image.rgba);
	const auto lacking = dressed({{2, textureFile("else", "pal")}});
	PT_CHECK(lacking && scene(*lacking).images.empty() && scene(*lacking).notes.size() == 1);
	// Pictures of the set, by a list of keys. A place past the set is refused, but for a last key, which ends the round
	// (frames 0, 3 and 5: textures 0, 1 and 1 of one).
	const Blob keys{3, 0, 0, 0, /* frames */ 0, 0, 3, 0, 5, 0, /* textures */ 0, 1, 1, /* palettes */ 0, 0, 0};
	const Blob ended{2, 0, 0, 0, /* frames */ 0, 0, 3, 0, /* textures */ 0, 1, /* palettes */ 0, 0};
	const auto pictured = dressed({{2, set}, {3, keys}});
	PT_CHECK(pictured && pictured->frames() == std::vector<std::uint16_t>{6});
	if (pictured) {
		assets::ZoneBuilder builder(nullptr);
		constexpr std::array<std::uint32_t, 1> kFirst{2}, kSecond{3};
		PT_CHECK(pictured->addTo(builder, kFirst).has_value() && !pictured->addTo(builder, kSecond).has_value());
		const auto round = dressed({{2, set}, {3, ended}});
		PT_CHECK(round && round->addTo(builder, kSecond).has_value());
	}
	for (std::size_t size = 0; size < keys.size(); ++size) {
		PT_CHECK(!dressed({{3, Blob(keys.begin(), keys.begin() + static_cast<std::ptrdiff_t>(size))}}));
	}
	for (const Blob &bad : {Blob{0, 0, 0, 0}, Blob{2, 0, 0, 0, 1, 0, 3, 0, 0, 0, 0, 0}, Blob{2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
							Blob{0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0}}) {
		PT_CHECK(!dressed({{3, bad}}));
	}
	for (std::size_t size = 0; size < set.size(); ++size) {
		PT_CHECK(!dressed({{2, Blob(set.begin(), set.begin() + static_cast<std::ptrdiff_t>(size))}}));
	}
}

void places() {
	const auto a = assets::blockCentre(0, 0), b = assets::blockCentre(2, 1);
	PT_CHECK(a[0] == 256 && a[1] == 0 && a[2] == 256);
	PT_CHECK(b[0] == 1280 && b[1] == 0 && b[2] == 768);
}

void looksUp() {
	const Blob withoutPalette = textureFile("tex", ""), both = textureFile("tex", "pal"), other = textureFile("else", "pal");
	auto a = formats::TextureSet::readFile(withoutPalette), b = formats::TextureSet::readFile(both),
		 c = formats::TextureSet::readFile(other);
	PT_CHECK(a && b && c);
	if (!a || !b || !c)
		return;
	const std::vector<const formats::TextureSet *> sets{&*a, &*c, &*b};
	const auto found = assets::lookUp(sets, {"tex", "pal"});
	PT_CHECK(found && *found == 2);  // the first with the texture lacks the palette
	PT_CHECK(!assets::lookUp(sets, {"missing", "pal"}));
	PT_CHECK(!assets::lookUp(std::vector<const formats::TextureSet *>{&*a}, {"tex", "pal"}));
}

void builds() {
	const Blob file = textureFile("tex", "pal");
	auto set = formats::TextureSet::readFile(file);
	PT_CHECK(set.has_value());
	if (!set)
		return;
	const std::vector<const formats::TextureSet *> sets{&*set};
	const std::vector<std::string> sources{"synthetic"};
	assets::ZoneBuilder builder(nullptr);
	PT_CHECK(builder.add(twoTriangles("tex"), {100, 0, -50}, sets, sources).has_value());
	PT_CHECK(builder.add(twoTriangles("tex"), {0, 10, 0}, sets, sources).has_value());
	PT_CHECK(builder.add(twoTriangles("gone"), {0, 0, 0}, sets, sources).has_value());
	const assets::ZoneScene scene = builder.finish();
	PT_CHECK(scene.vertices.size() == 18);
	PT_CHECK(scene.images.size() == 1);  // made once for both instances
	PT_CHECK(scene.images.size() == 1 && scene.images[0].image.width == 8 && scene.images[0].clampS && scene.images[0].clampT);
	// Opaque first: untextured triangles of all three, and the one whose texture was not found; then the textured.
	PT_CHECK(scene.batches.size() == 2);
	if (scene.batches.size() == 2) {
		PT_CHECK(!scene.batches[0].blend && !scene.batches[0].image && scene.batches[0].count == 12);
		PT_CHECK(scene.batches[1].blend && scene.batches[1].image == 0u && scene.batches[1].count == 6);
		PT_CHECK(scene.batches[1].first == 12);
	}
	PT_CHECK(scene.indices.size() == 18);
	PT_CHECK(near(scene.vertices[1].position[0], 108) && near(scene.vertices[1].position[2], -50));
	PT_CHECK(near(scene.vertices[1].uv[0], 1) && near(scene.vertices[2].uv[1], 1));  // texels over the image's size
	PT_CHECK(near(scene.vertices[7].position[1], 10));
	PT_CHECK(near(scene.low[0], 0) && near(scene.high[0], 108) && near(scene.low[2], -50) && near(scene.high[1], 11));
	PT_CHECK(scene.notes.size() == 1 && scene.notes[0] == "texture not found: gone");
	const assets::ZoneScene empty = builder.finish();
	PT_CHECK(empty.vertices.empty() && empty.batches.empty() && empty.images.empty());
}

// Translucent polygons after the opaque, as the DS draws them: a shadow of alpha 9 without a texture comes after a
// textured triangle whose texels are all clear or opaque (overworld-view.md, Translucent parts last).
void translucentLast() {
	const Blob file = textureFile("tex", "pal");
	auto set = formats::TextureSet::readFile(file);
	PT_CHECK(set.has_value());
	if (!set)
		return;
	const std::vector<const formats::TextureSet *> sets{&*set};
	const std::vector<std::string> sources{"synthetic"};
	constexpr std::uint8_t kShadowAlpha = 9;
	convert::Mesh mesh = twoTriangles("tex");
	mesh.materials[1].alpha = kShadowAlpha;
	assets::ZoneBuilder builder(nullptr);
	PT_CHECK(builder.add(mesh, {0, 0, 0}, sets, sources).has_value());
	const assets::ZoneScene scene = builder.finish();
	PT_CHECK(scene.batches.size() == 2);
	if (scene.batches.size() == 2) {
		PT_CHECK(scene.batches[0].image == 0u && scene.batches[0].first == 0);
		PT_CHECK(!scene.batches[1].image && scene.batches[1].blend && scene.batches[1].first == 3);
	}
}

std::array<float, 3> project(const assets::ClipMatrix &m, std::array<float, 3> p) {
	std::array<float, 4> out{};
	for (std::size_t r = 0; r < 4; ++r)
		out[r] = m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2] + m[12 + r];
	return {out[0] / out[3], out[1] / out[3], out[2] / out[3]};
}

// A second zone under the first: its corners moved, its batches on its own pictures, what is translucent last.
void joined() {
	assets::ZoneScene a, b;
	a.vertices = {{{0, 0, 0}}, {{1, 2, 0}}, {{0, 1, 1}}};
	a.indices = {0, 1, 2, 2, 1, 0};
	a.high = {1, 2, 1};
	a.images.resize(2);
	a.batches.resize(2);
	a.batches[0].count = a.batches[1].count = a.batches[1].first = 3;
	a.batches[0].image = 0, a.batches[1].image = 1;
	a.batches[1].translucent = true;
	b = a;
	b.moving = {{1, {}, {0, 1}}};
	b.movers = {{nullptr, {5, 0, 0}}};
	assets::join(a, std::move(b), {10, -512, 0});
	PT_CHECK(a.vertices.size() == 6 && a.vertices[4].position == (std::array<float, 3>{11, -510, 0}));
	PT_CHECK((std::vector(a.indices.begin() + 6, a.indices.end()) == std::vector<std::uint32_t>{3, 4, 5, 5, 4, 3}));
	PT_CHECK(a.batches.size() == 4 && a.images.size() == 4);
	PT_CHECK(a.batches[1].first == 6 && a.batches[1].image == 2u && !a.batches[1].translucent);
	PT_CHECK(a.batches[2].first == 3 && a.batches[2].translucent && a.batches[3].first == 9 && a.batches[3].image == 3u);
	PT_CHECK(a.moving.at(0).image == 3 && a.moving[0].images == (std::vector<std::uint32_t>{2, 3}));
	PT_CHECK(a.movers.at(0).at == (std::array<float, 3>{15, -512, 0}));
	PT_CHECK(a.low == (std::array<float, 3>{0, -512, 0}) && a.high == (std::array<float, 3>{11, 2, 1}));
}

void cameras() {
	const assets::FieldCamera camera;
	const std::array<float, 3> focus{1000, 20, 3000};
	const auto m = assets::fieldView(camera, focus, 4.0f / 3);
	const auto centre = project(m, focus), north = project(m, {1000, 20, 2950}), east = project(m, {1050, 20, 3000});
	PT_CHECK(near(centre[0], 0) && near(centre[1], 0) && centre[2] > 0 && centre[2] < 1);
	PT_CHECK(north[1] < centre[1]);  // up the picture: clip y runs down
	PT_CHECK(east[0] > centre[0]);
	// A tile at the point looked at is about a sixteenth of the picture's width, as in play.
	const auto tile = project(m, {1016, 20, 3000});
	PT_CHECK(tile[0] > 2.0f / 24 && tile[0] < 2.0f / 10);
	// The game's own block gives the same view as the field camera made from the same values.
	assets::GameCamera game{{1000 * 4096, 20 * 4096 + 2340897, 3000 * 4096 + 1404538}, {1000 * 4096, 20 * 4096, 3000 * 4096},
							576, 4055, 5461, 150 * 4096, 900 * 4096};
	const auto g = assets::gameView(game);
	for (std::size_t k = 0; k < 16; ++k)
		PT_CHECK(near(g[k], m[k], 1e-3f * std::max(1.0f, std::fabs(m[k]))));
	const auto top = assets::overview({0, -5, 0}, {1024, 30, 512}, 2);
	const auto corner = project(top, {0, 0, 0}), far = project(top, {1024, 0, 512});
	PT_CHECK(near(corner[0], -1) && near(corner[1], -1) && near(far[0], 1) && near(far[1], 1));
	PT_CHECK(corner[2] > 0 && corner[2] < 1);
}

// Every zone of the player's ROM, when PT_ROM names it: each is drawn or refused with a reason, and none is empty.
// Every pose of every model that moves, put together from what differs from its first, is the pose made whole.
void wholePoses(const fs::Tree &tree) {
	constexpr std::uint32_t kModels = 590, kStillJoints = 496;
	assets::PoseCache cache;
	std::size_t compared = 0, wrong = 0, most = 0;
	for (std::uint32_t model = 0; model < kModels; ++model) {
		const auto plays = assets::playsOf(tree, model);
		if (!plays) {
			continue;
		}
		auto file = tree.member("fielddata/build_model/build_model.narc", model);
		PT_CHECK(file.has_value());
		if (!file) {
			continue;
		}
		const std::vector<std::uint8_t> body(file->begin(), file->end());
		const auto mesh = assets::meshOf(nullptr, body, false);
		assets::Set own;
		const auto read = assets::readSet(own, body);
		PT_CHECK(mesh.has_value());
		if (!mesh) {
			continue;
		}
		std::vector<const formats::TextureSet *> sets;
		std::vector<std::string> sources;
		if (read && own.set) {
			sets.push_back(&*own.set);
			sources.push_back(own.source);
		}
		const auto poses = assets::posesOf(tree, nullptr, cache, model, *plays, *mesh, sets, sources);
		std::vector<std::vector<std::uint8_t>> bytes;
		const auto animations = assets::buildingAnimations(tree, model, bytes);
		PT_CHECK(poses && animations);
		if (!poses || !animations) {
			continue;
		}
		most = std::max(most, (*poses)->bytes());
		assets::ZoneBuilder whole(nullptr);
		for (std::size_t r = 0; r < (*poses)->rounds.size(); ++r) {
			const auto round = (*poses)->rounds[r];
			for (std::uint32_t f = 0; f < round.count; ++f) {
				const formats::JointAnimation *joints = nullptr;
				assets::PoseOptions more;
				for (std::size_t a = 0; a < animations->size(); ++a) {
					if ((*poses)->rounds.size() > 1 && a + 1 != r) {
						continue;  // a round of its own
					}
					const assets::BuildingAnimation &one = (*animations)[a];
					joints = one.joints ? &*one.joints : joints;
					more.srt = one.srt ? &*one.srt : more.srt;
					more.pattern = one.pattern ? &*one.pattern : more.pattern;
				}
				more.srtFrame = more.patternFrame = f;
				PT_CHECK(whole.add(*mesh, {0, 0, 0}, sets, sources, joints, model == kStillJoints ? 0 : f, std::nullopt, more).has_value());
				const assets::ZoneScene full = whole.shape();
				const assets::ZonePoses::Pose &pose = (*poses)->poses.at(round.first + f);
				std::vector<assets::ZoneVertex> together;
				(*poses)->eachVertex(pose, [&](const assets::ZoneVertex &v) { together.push_back(v); });
				const assets::ZonePoses::Shape &shape = (*poses)->shapes.at(pose.shape);
				wrong += together != full.vertices || shape.indices != full.indices || shape.batches != full.batches ? 1u : 0u;
				++compared;
			}
		}
	}
	PT_CHECK(wrong == 0 && compared > 0 && cache.held().empty());
	std::printf("zone_test: %zu poses put together, %zu wrong; the largest model takes %.2f MB\n", compared, wrong, static_cast<double>(most) / 1e6);
}

// The models that move (docs/re/moving-models.md): 75 play by themselves by the list, less the Pastoria Gym's three
// switches; and the honey tree and two slopes, which have a round for each animation after the pose at rest.
void movingModels(const rom::Image &image, const fs::Tree &tree) {
	constexpr std::uint32_t kModels = 590, kMoving = 72, kSwitch = 239, kTree = 26, kSlope = 303, kTunnelSlope = 304;
	std::uint32_t moving = 0;
	for (std::uint32_t model = 0; model < kModels; ++model) {
		moving += assets::playsOf(tree, model) == assets::Plays::Always ? 1u : 0u;
	}
	PT_CHECK(moving == kMoving && assets::playsOf(tree, kSwitch) == assets::Plays::Switch && !assets::playsOf(tree, kModels) && !assets::playsOf(tree, 0));
	PT_CHECK(assets::playsOf(tree, kTree) == assets::Plays::Tree && assets::playsOf(tree, kSlope) == assets::Plays::Slope &&
			 assets::playsOf(tree, kTunnelSlope) == assets::Plays::Slope);
	PT_CHECK(assets::playsOf(tree, 31) == assets::Plays::Bridge && assets::playsOf(tree, 32) == assets::Plays::Bridge);
	// Jubilife City: the same buildings with and without, the moving ones apart, each model's poses made once.
	constexpr std::uint16_t kCity = 3;
	assets::PoseCache cache;
	assets::ZoneOptions options;
	options.poses = &cache;
	{
		const auto left = assets::loadZone(image, tree, nullptr, kCity, options);
		PT_CHECK(left && !cache.held().empty());
	}
	PT_CHECK(cache.held().empty());  // gone with the last scene that has them
	const auto still = assets::loadZone(image, tree, nullptr, kCity);
	const auto city = assets::loadZone(image, tree, nullptr, kCity, options);
	const auto again = assets::loadZone(image, tree, nullptr, kCity, options);
	PT_CHECK(still && city && again && !city->movers.empty());
	if (!still || !city || !again || city->movers.empty()) {
		return;
	}
	PT_CHECK(still->movers.empty() && still->buildings == city->buildings && city->notes == still->notes);
	PT_CHECK(still->vertices.size() > city->vertices.size() && again->movers.front().poses == city->movers.front().poses);
	std::size_t vertices = 0;
	for (const assets::ZoneMover &m : city->movers) {
		const assets::ZonePoses &poses = *m.poses;
		vertices += poses.vertices.size();
		PT_CHECK(poses.changes.size() < poses.poses.size() * poses.vertices.size());
		for (const assets::ZonePoses::Pose &pose : poses.poses) {
			PT_CHECK(pose.shape < poses.shapes.size() && pose.first + pose.count <= poses.changes.size());
		}
		for (const assets::ZonePoses::Shape &shape : poses.shapes) {
			PT_CHECK(std::ranges::all_of(shape.indices, [&](std::uint32_t i) { return i < poses.vertices.size(); }));
		}
	}
	PT_CHECK(vertices == still->vertices.size() - city->vertices.size());
	// Route 207 (zone 353): a tree and a slope.
	constexpr std::uint16_t kRoute = 353;
	constexpr std::size_t kShake = 25, kSlide = 21;
	const auto route = assets::loadZone(image, tree, nullptr, kRoute, options);
	PT_CHECK(route.has_value());
	const auto roundsOf = [&](assets::Plays plays) {
		std::vector<std::size_t> out;
		if (route) {
			for (const assets::ZoneMover &m : route->movers) {
				if (m.poses->plays == plays) {
					out.clear();
					std::ranges::transform(m.poses->rounds, std::back_inserter(out), &assets::ZonePoses::Round::count);
				}
			}
		}
		return out;
	};
	PT_CHECK((roundsOf(assets::Plays::Tree) == std::vector<std::size_t>{1, kShake, kShake, kShake, 0}));
	PT_CHECK((roundsOf(assets::Plays::Slope) == std::vector<std::size_t>{1, kSlide, kSlide, 0, 0}));
	std::printf("zone_test: %u models move by themselves; Jubilife places %zu\n", moving, city->movers.size());
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("zone_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	const auto cameras = assets::readCameras(*image);
	PT_CHECK(cameras && cameras->of(342).offset[1] > 571 && cameras->of(415).flat);  // Route 201, and the bedroom
	movingModels(*image, fs::Tree(*image));
	wholePoses(fs::Tree(*image));
	const fs::Tree tree(*image);
	// Every zone takes about a minute under the sanitizers; by default a sample, and the zones docs/design/overworld-view.md
	// names. PT_ZONE_TEST_ALL=1 draws them all.
	const bool all = std::getenv("PT_ZONE_TEST_ALL") != nullptr;
	std::size_t drawn = 0, refused = 0, empty = 0, blocks = 0, buildings = 0, triangles = 0, notes = 0, most = 0;
	std::uint16_t largest = 0;
	for (std::uint16_t zone = 0; zone < formats::zoneCount; ++zone) {
		if (!all && zone % 16 != 0 && zone != 3 && zone != 342 && zone != 411)
			continue;
		auto scene = assets::loadZone(*image, tree, nullptr, zone);
		if (!scene) {
			++refused;
			std::printf("zone_test: zone %u: %s\n", zone, scene.error().message.c_str());
			continue;
		}
		++drawn;
		empty += scene->blocks == 0;
		blocks += scene->blocks;
		buildings += scene->buildings;
		triangles += scene->indices.size() / 3;
		if (scene->indices.size() / 3 > most) {
			most = scene->indices.size() / 3;
			largest = zone;
		}
		notes += scene->notes.size();
	}
	// Twinleaf's house door (model 67, the door 360 finds at (105, 875); O79): batches of its own, and eight frames
	// each of its open and close animations, the last open frame not the first.
	assets::ZoneOptions withDoors;
	withDoors.doors = {67};
	auto town = assets::loadZone(*image, tree, nullptr, 411, withDoors);
	PT_CHECK(town.has_value());
	if (town) {
		const auto door = std::ranges::find_if(town->doors, [](const assets::ZoneDoor &d) {
			return d.x >= 104 && d.x <= 107 && d.z >= 875 && d.z <= 876;
		});
		PT_CHECK(door != town->doors.end());
		if (door != town->doors.end()) {
			std::printf("zone_test: Twinleaf's house door at (%d, %d), %zu open and %zu close frames\n", door->x, door->z,
						door->poses[0].size(), door->poses[1].size());
			PT_CHECK(door->poses[0].size() == 8 && door->poses[1].size() == 8);
			PT_CHECK(door->poses[0].size() == 8 && door->poses[0][0].vertices.size() == door->poses[0][7].vertices.size());
			bool moved = false;
			for (std::size_t i = 0; door->poses[0].size() == 8 && i < door->poses[0][0].vertices.size(); ++i) {
				moved = moved || door->poses[0][0].vertices[i].position != door->poses[0][7].vertices[i].position;
			}
			PT_CHECK(moved);
			const auto index = static_cast<std::uint32_t>(door - town->doors.begin());
			PT_CHECK(std::ranges::any_of(town->batches, [&](const assets::ZoneBatch &b) { return b.group == index; }));
		}
	}
	// 602's room (zone 187, script-commands/600-699.md, Command 602): the machine's place, and the ball alone with its
	// texture pattern animation's frames, each wearing other images than the ball at rest.
	assets::ZoneOptions league;
	league.anchors = {0x1FB};
	league.props = league.posed = {0x205};
	auto room = assets::loadZone(*image, tree, nullptr, 187, league);
	PT_CHECK(room && room->anchors.size() == 1 && room->props.size() == 1);
	if (room && room->anchors.size() == 1 && room->props.size() == 1) {
		const auto &poses = room->props[0].scene;
		const auto &at = room->anchors[0].at;
		std::printf("zone_test: 602's machine at (%.1f, %.1f, %.1f), its ball at rest and %zu frames\n", at[0], at[1],
					at[2], poses.size() - 1);
		constexpr std::size_t kGlowFrames = 68;  // four rounds of four pictures, four frames each, and the rest again
		PT_CHECK(poses.size() == 1 + kGlowFrames && std::ranges::any_of(poses, [&](const assets::ZoneScene &p) {
			const auto rgba = [](const assets::ZoneImage &i) { return i.image.rgba; };
			return !std::ranges::equal(p.images, poses[0].images, {}, rgba, rgba);
		}));
	}
	PT_CHECK(refused == 0);
	std::printf("zone_test: player's ROM (%s): %zu zones drawn, %zu refused, %zu without blocks; %zu blocks, %zu buildings, "
				"%zu triangles, %zu notes; the largest, zone %u, has %zu triangles\n",
				all ? "every zone" : "a sample", drawn, refused, empty, blocks, buildings, triangles, notes, largest, most);
}

// A lit vertex: each light on adds its 32nds of the diffuse color, dropping the fraction, as far as it faces the
// normal, and of the ambient color; at most full. Lights off add nothing; alpha is kept.
void lights() {
	assets::ZoneVertex v;
	v.lights = 1;
	v.diffuse = {10, 10, 25};
	v.ambient = {4, 4, 25};
	v.color[3] = 128;
	constexpr std::array<float, 3> kUp{0, 1, 0};
	std::array<assets::Light, 4> shine{};
	shine[0] = {{0, -0.5f, 0}, {31, 31, 31}};  // half facing the normal
	shine[1] = {{0, -1, 0}, {31, 31, 31}};     // off for this vertex
	// Red: 10 x 31 >> 5 = 9, half of it 4, plus 4 x 31 >> 5 = 3: 7 of 31. Blue: past full.
	PT_CHECK((assets::lit(v, kUp, shine) == std::array<std::uint8_t, 4>{58, 58, 255, 128}));
	// Facing away: the ambient alone, 25 x 31 >> 5 = 24 of 31.
	shine[0].direction = {0, 1, 0};
	PT_CHECK((assets::lit(v, kUp, shine) == std::array<std::uint8_t, 4>{25, 25, 197, 128}));
}

// A move of a texture, made up: the picture goes along s as the shift does, and along t against it (animations-3d.md,
// Texture SRT animation).
void textureMoves() {
	const std::array<float, 2> at{0.25f, 0.5f};
	PT_CHECK(assets::moveTexture({}, at) == at);
	formats::TextureMove along;
	along.translateS = 0.125f;
	PT_CHECK((assets::moveTexture(along, at) == std::array{0.125f, 0.5f}));
	formats::TextureMove down;
	down.translateT = 0.125f;
	PT_CHECK((assets::moveTexture(down, at) == std::array{0.25f, 0.625f}));
	// The scale is of the shift too.
	along.translateT = 0.125f;
	along.scaleS = 2, along.scaleT = 4;
	PT_CHECK((assets::moveTexture(along, at) == std::array{0.25f, 2.5f}));
}

// A material's own texture matrix moves its texture, unless an animation that names the material does.
void ownTextureMoves() {
	const Blob file = textureFile("tex", "pal"), srtFile = test::syntheticSrtAnimationFile();
	const auto set = formats::TextureSet::readFile(file);
	const auto srt = formats::TextureSrtAnimation::readFile(srtFile);
	PT_CHECK(set && srt);
	if (!set || !srt) {
		return;
	}
	const std::vector<const formats::TextureSet *> sets{&*set};
	const std::vector<std::string> sources{"synthetic"};
	formats::TextureMove own;
	own.scaleS = 3;
	const auto uvOf = [&](const std::string &name, const formats::TextureSrtAnimation *moved) {
		convert::Mesh mesh = twoTriangles("tex");
		mesh.materials[0].name = name;
		mesh.materials[0].move = own;
		assets::PoseOptions more;
		more.srt = moved;
		assets::ZoneBuilder builder(nullptr);
		PT_CHECK(builder.add(mesh, {}, sets, sources, nullptr, 0, std::nullopt, more).has_value());
		return builder.finish().vertices.at(1).uv;
	};
	const std::array<float, 2> corner{1, 0};  // of the second vertex, without a matrix
	const auto animated = srt->sample("mat0", 0);
	PT_CHECK(uvOf("mat0", nullptr) == assets::moveTexture(own, corner));
	PT_CHECK(animated && uvOf("mat0", &*srt) == assets::moveTexture(*animated, corner));
	PT_CHECK(uvOf("other", &*srt) == assets::moveTexture(own, corner));
}

}  // namespace

// The camera settings of a synthetic table: row 0 Route 201's numbers and row 4 the insides', as the game's camera blocks
// hold them (tools/harness/field_cameras.py), and what is refused.
void cameraTable() {
	std::vector<std::uint8_t> table;
	const auto row = [](std::uint32_t distance, std::uint16_t pitch, std::uint16_t half, std::uint8_t flat, std::uint32_t far) {
		Blob b;
		for (const auto &[value, size] : {std::pair{distance, 4U}, {std::uint32_t{pitch}, 2U}, {0U, 4U}, {0U, 2U}, {std::uint32_t{flat}, 2U},
										 {std::uint32_t{half}, 2U}, {150U << 12, 4U}, {far << 12, 4U}}) {
			for (unsigned k = 0; k < size; ++k) {
				b.push_back(static_cast<std::uint8_t>(value >> (8 * k)));
			}
		}
		return b;
	};
	for (std::size_t k = 0; k < assets::kCameraSettings; ++k) {
		const Blob b = k == 4 ? row(6404251, 0xDC62, 0x281, 1, 1735) : row(2731713, 0xD602, 0x5C1, 0, 900);
		table.insert(table.end(), b.begin(), b.end());
	}
	const auto settings = assets::parseCameras(table);
	PT_CHECK(settings && settings->size() == assets::kCameraSettings);
	if (!settings) {
		return;
	}
	const assets::FieldCamera route = (*settings)[0], inside = (*settings)[4], usual;
	PT_CHECK(near(route.offset[1], usual.offset[1]) && near(route.offset[2], usual.offset[2]) && route.sin == usual.sin &&
			 route.cos == usual.cos && route.near == usual.near && route.far == usual.far && !route.flat);
	PT_CHECK(near(inside.offset[1], 4906382 / 4096.0f, 0.01f) && near(inside.offset[2], 4108977 / 4096.0f, 0.01f));
	PT_CHECK(inside.sin == 251 / 4096.0f && inside.cos == 4088 / 4096.0f && inside.flat && inside.far == 1735);
	// Flat: the picture is 192 units high, a pixel each, and what is farther away is as large.
	const std::array<float, 3> focus{100, 0, 300};
	const auto m = assets::fieldView(inside, focus, 4.0f / 3);
	const auto wide = [&](float z) { return project(m, {116, 0, z})[0] - project(m, {100, 0, z})[0]; };
	PT_CHECK(near(wide(300), 32 / 256.0f) && near(wide(100), wide(300)));
	const auto centre = project(m, focus), north = project(m, {100, 0, 200}), above = project(m, {100, 50, 300});
	PT_CHECK(near(centre[0], 0) && near(centre[1], 0) && north[1] < 0 && above[1] < 0);
	PT_CHECK(centre[2] > 0 && above[2] < centre[2] && centre[2] < north[2] && north[2] < 1);

	assets::FieldCameras cameras{*settings, std::vector<std::uint8_t>(formats::zoneCount, 0)};
	cameras.byZone[3] = 4;
	PT_CHECK(cameras.of(3) == inside && cameras.of(2) == route && cameras.of(60000) == route);
	PT_CHECK(cameras.of(assets::kCanalaveGym).near == assets::kCanalaveNear && cameras.of(assets::kCanalaveGym).far == assets::kCanalaveFar);
	// As tools/harness/distortion_camera.py reads them, whatever the zones' headers name.
	cameras.byZone[573] = cameras.byZone[582] = 4;
	const assets::FieldCamera torn = cameras.of(573), narrow = cameras.of(582);
	PT_CHECK(torn.sin == 651 / 4096.0f && torn.cos == 4044 / 4096.0f && torn.far == 1700 && !torn.flat);
	PT_CHECK(torn.offset == route.offset && torn.near == route.near && cameras.of(583) == torn);
	PT_CHECK(narrow.sin == route.sin && narrow.cos == route.cos && narrow.far == 1700 && !narrow.flat);
	PT_CHECK(cameras.of(584) == route);

	PT_CHECK(!assets::parseCameras(std::span(table).first(table.size() - 1)));
	const auto refused = [&](std::size_t at, std::initializer_list<std::uint8_t> bytes) {
		auto bad = table;
		std::ranges::copy(bytes, bad.begin() + static_cast<std::ptrdiff_t>(at));
		return !assets::parseCameras(bad);
	};
	PT_CHECK(refused(0, {0, 0, 0, 0}) && refused(3, {0x80}) && refused(6, {1}) && refused(8, {1}));
	PT_CHECK(refused(0x0E, {0, 0}) && refused(0x0E, {0, 0x40}) && refused(0x10, {0, 0, 0, 0}) && refused(0x14, {0, 0, 0, 0}));
}

int main() {
	otherTextures();
	places();
	looksUp();
	builds();
	translucentLast();
	joined();
	cameras();
	cameraTable();
	lights();
	textureMoves();
	ownTextureMoves();
	playersRom();
	return test::finish("zone_test");
}
