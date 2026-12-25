// Models and joint animations on synthetic data; truncated and corrupt files; and, when PT_ROM names the player's ROM,
// every model and animation of it, every frame sampled (docs/re/models.md, animations-3d.md).
#include <algorithm>
#include <cstdlib>

#include "convert/model.h"
#include "formats/model.h"
#include "formats/model_animation.h"
#include "formats/model_texture.h"
#include "model_fixture.h"

using namespace pt;
using test::Blob;

namespace {

void reads() {
	auto model = formats::Model::readFile(test::syntheticModelFile());
	PT_CHECK(model.has_value());
	if (!model) {
		std::fprintf(stderr, "%s\n", model.error().message.c_str());
		return;
	}
	PT_CHECK(model->name == "model" && model->positionScale == 0x2000 && !model->skinned);
	PT_CHECK(model->vertices == 7 && model->triangles == 1 && model->quads == 1);
	PT_CHECK(model->nodes.size() == 1 && model->nodes[0].name == "root");
	const formats::Transform &rest = model->nodes[0].rest;
	PT_CHECK((rest.translation == std::array<std::int32_t, 3>{0x1000, 0x2000, -0x1000}));
	PT_CHECK((rest.rotation == std::array<std::int32_t, 9>{0, 0, 0x1000, 0, 0x1000, 0, -0x1000, 0, 0}));
	PT_CHECK((rest.scale == std::array<std::int32_t, 3>{0x1000, 0x1000, 0x1000}));
	PT_CHECK(model->commands.size() == 6 && model->commands.back().op == formats::render_op::kEnd);
	PT_CHECK(model->commands[0].op == 0x06 && model->commands[0].params.size() == 3);
	PT_CHECK(model->materials.size() == 1 && model->materials[0].texture == "tex" && model->materials[0].palette == "pal");
	PT_CHECK(model->materials[0].alpha() == 31 && model->materials[0].repeatS() && model->materials[0].repeatT() &&
			 !model->materials[0].mirrorS());
	PT_CHECK(model->shapes.size() == 1 && model->shapes[0].flags == 6);
	std::size_t vertices = 0;
	for (const auto &c : model->shapes[0].commands)
		vertices += c.op >= 0x23 && c.op <= 0x28;
	PT_CHECK(vertices == 7);

	const Blob file = test::syntheticModelFile();
	auto textures = formats::TextureSet::readFile(file);
	PT_CHECK(textures && textures->texture("tex") && textures->palette("pal"));

	// Inside a map block: other data follows the model.
	Blob embedded = test::syntheticModelFile();
	embedded.insert(embedded.end(), 40, 0xAB);
	PT_CHECK(!formats::Model::readFile(embedded));
	PT_CHECK(formats::Model::readFile(embedded, true).has_value());
}

void pivots() {
	// Each position of the ±1, with no flips: rotations of determinant 1 for A = 1, B = 0, as the ROM's are.
	for (unsigned i = 0; i < 9; ++i) {
		const auto m = formats::pivotRotation(i, false, false, false, formats::kOne, 0);
		PT_CHECK(m[i] == formats::kOne);
		int nonzero = 0;
		for (auto v : m)
			nonzero += v != 0;
		PT_CHECK(nonzero == 3);
	}
	const auto negative = formats::pivotRotation(8, true, false, true, formats::kOne, 0);
	PT_CHECK((negative == std::array<std::int32_t, 9>{formats::kOne, 0, 0, 0, -formats::kOne, 0, 0, 0, -formats::kOne}));
}

void animation() {
	const Blob file = test::syntheticAnimationFile();  // the animation points into it
	auto anim = formats::JointAnimation::readFile(file);
	PT_CHECK(anim.has_value());
	if (!anim) {
		std::fprintf(stderr, "%s\n", anim.error().message.c_str());
		return;
	}
	PT_CHECK(anim->name() == "walk" && anim->frames() == 3 && anim->joints() == 1);
	for (std::uint32_t frame = 0; frame < 4; ++frame) {
		auto t = anim->sample(0, frame);
		PT_CHECK(t && t->has_value());
		if (!t || !*t)
			continue;
		const std::int32_t x = 0x100 * static_cast<std::int32_t>(frame % 3 + 1);
		PT_CHECK(((*t)->translation == std::array<std::int32_t, 3>{x, 0x2000, -0x2000}));
		PT_CHECK((*t)->scale == formats::Transform().scale);
		const auto quarter = std::array<std::int32_t, 9>{formats::kOne, 0, 0, 0, 0, formats::kOne, 0, -formats::kOne, 0};
		const auto nearIdentity = std::array<std::int32_t, 9>{4095, 0, 0, 0, 4095, 0, 0, 0, 4094};  // 4095 * 4095 / 4096
		PT_CHECK((*t)->rotation == (frame % 3 == 1 ? nearIdentity : quarter));
	}
	auto missing = anim->sample(5, 0);
	PT_CHECK(missing && !missing->has_value());
}

void materialAnimations() {
	const Blob materialFile = test::syntheticMaterialAnimationFile();
	auto material = formats::MaterialAnimation::readFile(materialFile);
	PT_CHECK(material.has_value());
	if (material) {
		PT_CHECK(material->frames() == 3 && !material->sample("other", 0));
		const std::array<std::uint8_t, 3> alphas{0, 16, 31};
		for (std::uint32_t f = 0; f < 4; ++f) {
			const auto look = material->sample("mat0", f);
			PT_CHECK(look && *look == (formats::MaterialLook{0x1234, static_cast<std::uint16_t>(f % 3 + 1), 0x7FFF, 0, alphas[f % 3]}));
		}
	} else {
		std::fprintf(stderr, "%s\n", material.error().message.c_str());
	}
	const Blob srtFile = test::syntheticSrtAnimationFile();
	auto srt = formats::TextureSrtAnimation::readFile(srtFile);
	PT_CHECK(srt.has_value());
	if (srt) {
		PT_CHECK(srt->frames() == 2);
		PT_CHECK(srt->sample("mat0", 0) == (formats::TextureMove{2, 1, 1, 0, -1, 0}));
		PT_CHECK(srt->sample("mat0", 3) == (formats::TextureMove{2, 0.5f, 0, 1, 0.25f, 0}));
	} else {
		std::fprintf(stderr, "%s\n", srt.error().message.c_str());
	}
	const Blob patternFile = test::syntheticPatternAnimationFile();
	auto pattern = formats::TexturePatternAnimation::readFile(patternFile);
	PT_CHECK(pattern.has_value());
	if (pattern) {
		PT_CHECK(pattern->frames() == 4 && !pattern->sample("other", 0));
		for (std::uint32_t f = 0; f < 5; ++f)
			PT_CHECK(pattern->sample("mat0", f) == (formats::TexturePick{f % 4 < 2 ? "t0" : "t1", "p0"}));
	} else {
		std::fprintf(stderr, "%s\n", pattern.error().message.c_str());
	}
	// Cut short or flipped, they fail or read: never past the end.
	for (const Blob &good : {materialFile, srtFile, patternFile}) {
		const auto parse = [&](const Blob &b) {
			const std::string_view tag(reinterpret_cast<const char *>(b.data()), std::min<std::size_t>(b.size(), 4));
			if (tag == "BMA0") {
				auto a = formats::MaterialAnimation::readFile(b);
				return a && a->sample("mat0", 1).has_value();
			}
			if (tag == "BTA0") {
				auto a = formats::TextureSrtAnimation::readFile(b);
				return a && a->sample("mat0", 1).has_value();
			}
			auto a = formats::TexturePatternAnimation::readFile(b);
			return a && a->sample("mat0", 1).has_value();
		};
		PT_CHECK(parse(good));
		for (std::size_t n = 0; n < good.size(); ++n)
			PT_CHECK(!parse(Blob(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n))));
		for (std::size_t at = 0; at < good.size(); ++at)
			for (std::uint8_t x : {std::uint8_t{0x01}, std::uint8_t{0x10}, std::uint8_t{0x80}, std::uint8_t{0xFF}}) {
				Blob bad = good;
				bad[at] ^= x;
				(void)parse(bad);
			}
	}
}

void visibilityAnimations() {
	const Blob file = test::syntheticVisibilityAnimationFile();
	auto shown = formats::VisibilityAnimation::readFile(file);
	PT_CHECK(shown && shown->frames() == 4 && shown->nodes() == 3);
	if (!shown) {
		std::fprintf(stderr, "%s\n", shown.error().message.c_str());
		return;
	}
	for (std::uint32_t f = 0; f < 8; ++f) {
		for (std::size_t node = 0; node < 3; ++node) {
			PT_CHECK(shown->visible(node, f) == (f % 4 == 3 || node == f % 4));
		}
		PT_CHECK(shown->visible(3, f));  // past the animation's nodes
	}
	constexpr std::size_t kPadding = 2;
	for (std::size_t n = 0; n + kPadding < file.size(); ++n) {
		PT_CHECK(!formats::VisibilityAnimation::readFile(Blob(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(n))));
	}
	for (std::size_t at = 0; at < file.size(); ++at) {
		for (const std::uint8_t x : {std::uint8_t{0x01}, std::uint8_t{0x80}, std::uint8_t{0xFF}}) {
			Blob bad = file;
			bad[at] ^= x;
			if (auto read = formats::VisibilityAnimation::readFile(bad)) {
				(void)read->visible(0, 1);
			}
		}
	}
}

// A material's own texture matrix: each part only where its flag does not say it has none, and refused when cut short.
void ownMoves() {
	Blob material(44, 0);
	const auto withFlags = [&](std::uint32_t flags, std::initializer_list<std::uint32_t> parts) {
		Blob out = material;
		test::put16(out, 30, flags);
		for (const std::uint32_t part : parts) {
			test::append(out, test::word(part));
		}
		return formats::ownTextureMove(out);
	};
	const auto none = withFlags(0x1FCE, {});
	PT_CHECK(none && !*none);
	const auto scaled = withFlags(0x1FCD, {0x2000, 0x1000});
	PT_CHECK(scaled && *scaled == (formats::TextureMove{2, 1, 0, 1, 0, 0}));
	const auto turned = withFlags(0x1FCB, {0x1000});  // sine 1, cosine 0
	PT_CHECK(turned && *turned == (formats::TextureMove{1, 1, 1, 0, 0, 0}));
	const auto whole = withFlags(0x1FC1, {0x2000, 0x1000, 0x10000000, 0xFFFFF000, 0x800});
	PT_CHECK(whole && *whole == (formats::TextureMove{2, 1, 0, 1, -1, 0.5f}));
	PT_CHECK(!withFlags(0x1FC1, {0x2000, 0x1000, 0x10000000, 0xFFFFF000}));
	PT_CHECK(!withFlags(0x1FCB, {}));
	PT_CHECK(!formats::ownTextureMove(std::span(material).first(31)));
}

void truncatedAndCorrupt() {
	for (const Blob &good : {test::syntheticModelFile(), test::syntheticAnimationFile()}) {
		const bool isModel = good[1] == 'M';
		const auto parse = [&](const Blob &b) {
			if (isModel)
				return formats::Model::readFile(b).has_value();
			auto anim = formats::JointAnimation::readFile(b);
			if (anim)
				for (std::uint32_t f = 0; f < anim->frames(); ++f)
					for (std::size_t j = 0; j < anim->joints() + 1; ++j)
						(void)anim->sample(j, f);
			return anim.has_value();
		};
		PT_CHECK(parse(good));
		for (std::size_t n = 0; n < good.size(); ++n)
			PT_CHECK(!parse(Blob(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n))));
		for (std::size_t at = 0; at < good.size(); ++at)
			for (std::uint8_t x : {std::uint8_t{0x01}, std::uint8_t{0x10}, std::uint8_t{0x80}, std::uint8_t{0xFF}}) {
				Blob bad = good;
				bad[at] ^= x;
				(void)parse(bad);
			}
	}
}

void converts() {
	const Blob file = test::syntheticModelFile();
	auto model = formats::Model::readFile(file);
	PT_CHECK(model.has_value());
	if (!model)
		return;
	auto mesh = convert::toMesh(*model);
	PT_CHECK(mesh.has_value());
	if (!mesh) {
		std::fprintf(stderr, "%s\n", mesh.error().message.c_str());
		return;
	}
	// A triangle and a quad: 7 vertices, 3 triangles, one batch of material 0, scaled by the position scale (2.0)
	// between commands 0x0B and 0x2B.
	PT_CHECK(mesh->vertices.size() == 7 && mesh->indices.size() == 9 && mesh->batches.size() == 1);
	PT_CHECK(mesh->batches[0].count == 9 && mesh->materials[0].texture == "tex" && mesh->materials[0].repeatS);
	PT_CHECK((mesh->vertices[0].position == std::array<float, 3>{2, 0, 0}) && (mesh->vertices[1].position == std::array<float, 3>{0, 2, 0}));
	PT_CHECK((mesh->vertices[2].position == std::array<float, 3>{0, 0, 2}));
	PT_CHECK((mesh->vertices[0].uv == std::array<float, 2>{16, 16}));  // in texels
	// The quad: a 10-bit vertex (1, 2, 3) x 64, then differences of -1 in x, -1 in y, +1 in z, in raw units.
	const float raw = 2.0f / 4096;
	PT_CHECK((mesh->vertices[3].position == std::array<float, 3>{64 * raw, 128 * raw, 192 * raw}));
	PT_CHECK((mesh->vertices[6].position == std::array<float, 3>{63 * raw, 127 * raw, 193 * raw}));
	PT_CHECK((mesh->vertices[3].color == std::array<std::uint8_t, 4>{255, 255, 255, 255}));
	PT_CHECK(mesh->links.size() == 1 && mesh->links[0].node == 0 && mesh->links[0].parent == 0);

	// Posed at rest: the root's translation and its quarter turn.
	auto world = convert::pose(*mesh, nullptr, 0);
	PT_CHECK(world && world->size() == 1);
	if (world) {
		const auto &m = (*world)[0];
		PT_CHECK(m[12] == 1 && m[13] == 2 && m[14] == -1 && m[15] == 1);
		PT_CHECK(m[0] == 0 && m[8] == -1 && m[2] == 1 && m[5] == 1);
	}

	// An animation's joint without a part has none: it does not keep the node's translation and turn.
	constexpr std::uint32_t kNoData = 0x1, kNoParts = 0x2 | 0x40 | 0x200;
	for (const std::uint32_t tag : {kNoData, kNoParts}) {
		const Blob animationFile = test::syntheticAnimationFile(tag);
		auto still = formats::JointAnimation::readFile(animationFile);
		PT_CHECK(still.has_value());
		if (!still)
			continue;
		auto posed = convert::pose(*mesh, &*still, 0);
		PT_CHECK(posed && posed->size() == 1);
		if (posed)
			PT_CHECK(((*posed)[0] == convert::Matrix{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}));
	}

	// Saved and loaded whole; any cut refused.
	mesh->materials[0].move = formats::TextureMove{2, 0.5f, 1, 0, 0.25f, -1};
	const auto bytes = convert::save(*mesh);
	auto loaded = convert::loadMesh(bytes);
	PT_CHECK(loaded && *loaded == *mesh);
	for (std::size_t n = 0; n < bytes.size(); ++n)
		PT_CHECK(!convert::loadMesh(std::span(bytes).first(n)));
	for (std::size_t at = 0; at < bytes.size(); ++at) {
		auto bad = bytes;
		bad[at] ^= 0x81;
		if (auto mesh2 = convert::loadMesh(bad))
			(void)convert::pose(*mesh2, nullptr, 0);
	}
}

// A lit shape (light 0 on, normals in its list) keeps its normals, in 512ths, and its material's colors; a vertex
// before any normal and an unlit shape keep none.
void convertsNormals() {
	auto model = formats::Model::readFile(test::syntheticModelFile());
	PT_CHECK(model.has_value());
	if (!model)
		return;
	constexpr std::uint32_t kDiffuseRed = 20, kAmbientGreen = 10, kHalf = 0x100, kMinusHalf = 0x300;
	constexpr std::uint32_t kPolygonId = 8, kPolygonIdAt = 24, kFogBit = 1 << 15;
	auto lit = *model;
	lit.materials[0].polygon |= 1;
	lit.materials[0].polygon |= kPolygonId << kPolygonIdAt | kFogBit;
	lit.materials[0].diffuseAmbient = kDiffuseRed | kAmbientGreen << 21;
	lit.materials[0].specularEmission = kDiffuseRed << 5 | kAmbientGreen << 16;
	lit.shapes[0].flags |= 1;
	auto &list = lit.shapes[0].commands;
	const auto quad = std::ranges::find_if(list, [](const formats::GeometryCommand &c) { return c.op == 0x24; });
	PT_CHECK(quad != list.end());
	if (quad == list.end())
		return;
	list.insert(quad, {0x21, {kHalf | kMinusHalf << 10}});
	auto mesh = convert::toMesh(lit);
	PT_CHECK(mesh && mesh->vertices.size() == 7);
	if (!mesh)
		return;
	PT_CHECK((mesh->vertices[2].normal == std::array<float, 3>{}));
	PT_CHECK((mesh->vertices[3].normal == std::array<float, 3>{0.5f, -0.5f, 0}));
	PT_CHECK((mesh->vertices[6].normal == std::array<float, 3>{0.5f, -0.5f, 0}));
	PT_CHECK((mesh->vertices[3].color == std::array<std::uint8_t, 4>{255, 255, 255, 255}));
	PT_CHECK(mesh->materials[0].lights == 1);
	PT_CHECK(mesh->materials[0].polygonId == kPolygonId && mesh->materials[0].fogged);
	PT_CHECK((mesh->materials[0].diffuse == std::array<std::uint8_t, 3>{20, 0, 0}));
	PT_CHECK((mesh->materials[0].ambient == std::array<std::uint8_t, 3>{0, 10, 0}));
	PT_CHECK((mesh->materials[0].specular == std::array<std::uint8_t, 3>{0, 20, 0}));
	PT_CHECK((mesh->materials[0].emission == std::array<std::uint8_t, 3>{10, 0, 0}));
	auto loaded = convert::loadMesh(convert::save(*mesh));
	PT_CHECK(loaded && *loaded == *mesh);

	auto unlit = convert::toMesh(*model);
	PT_CHECK(unlit && (unlit->vertices[3].normal == std::array<float, 3>{}));
}

// Counts from tools/re/check_models.py.
void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("model_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	std::size_t models = 0, embedded = 0, animations = 0, frames = 0, failed = 0, meshes = 0, refused = 0;
	std::size_t materialAnims = 0, srtAnims = 0, patternAnims = 0, visibilityAnims = 0;
	test::forEachFile(*image, [&](const std::string &place, rom::Bytes d) {
		const std::string_view tag(reinterpret_cast<const char *>(d.data()), std::min<std::size_t>(d.size(), 4));
		if (tag == "BMD0") {
			auto model = formats::Model::readFile(d);
			model ? ++models : ++failed;
			if (!model) {
				std::fprintf(stderr, "%s: %s\n", place.c_str(), model.error().message.c_str());
				return;
			}
			auto mesh = convert::toMesh(*model);
			if (!mesh) {
				++refused;
				return;
			}
			auto loaded = convert::loadMesh(convert::save(*mesh));
			loaded && *loaded == *mesh && convert::pose(*mesh, nullptr, 0) ? ++meshes : ++failed;
		} else if (tag == "BCA0") {
			auto anim = formats::JointAnimation::readFile(d);
			if (!anim) {
				++failed;
				return;
			}
			++animations;
			for (std::uint32_t f = 0; f < anim->frames(); ++f, ++frames)
				for (std::size_t j = 0; j < anim->joints(); ++j)
					if (!anim->sample(j, f))
						++failed;
		} else if (tag == "BMA0") {
			formats::MaterialAnimation::readFile(d) ? ++materialAnims : ++failed;
		} else if (tag == "BTA0") {
			formats::TextureSrtAnimation::readFile(d) ? ++srtAnims : ++failed;
		} else if (tag == "BTP0") {
			formats::TexturePatternAnimation::readFile(d) ? ++patternAnims : ++failed;
		} else if (tag == "BVA0") {
			formats::VisibilityAnimation::readFile(d) ? ++visibilityAnims : ++failed;
		} else {
			// Map blocks: a model inside, where its tag is found (models.md).
			const std::string_view all(reinterpret_cast<const char *>(d.data()), d.size());
			const auto at = all.find("BMD0\xFF\xFE");
			if (at != std::string_view::npos && at > 0) {
				auto model = formats::Model::readFile(d.subspan(at), true);
				model ? ++embedded : ++failed;
			}
		}
	});
	PT_CHECK(models == 1032 && embedded == 666 && animations == 183 && failed == 0 && meshes == 1031 && refused == 1);
	PT_CHECK(materialAnims == 24 && srtAnims == 98 && patternAnims == 72 && visibilityAnims == 3);
	std::printf("model_test: player's ROM: %zu models, %zu in map blocks, %zu animations, %zu frames sampled, %zu failed; "
				"%zu converted, saved and loaded, %zu refused (skinned); %zu material, %zu texture SRT, %zu texture pattern "
				"animations\n",
				models, embedded, animations, frames, failed, meshes, refused, materialAnims, srtAnims, patternAnims);
}

}  // namespace

int main() {
	reads();
	pivots();
	animation();
	materialAnimations();
	visibilityAnimations();
	truncatedAndCorrupt();
	ownMoves();
	converts();
	convertsNormals();
	playersRom();
	return test::finish("model_test");
}
