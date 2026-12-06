// Shows one model of the player's ROM at a time, with its textures, posed by a joint animation (docs/re/models.md,
// textures.md, animations-3d.md). Models and textures are converted through the cache (docs/architecture.md D17).
//
// usage: pt_model [--rom ROM] --model FILE[:INDEX] [--textures FILE[:INDEX]] [--animation FILE[:INDEX]]
//                 [--api vulkan|opengl] [--mode accurate|enhanced] [--frame N] [--picture OUT.ppm] [--software]
//   FILE        a path in the ROM's file tree; INDEX a member of it when it is an archive
//   --rom       the player's ROM; PT_ROM by default
//   --textures  the texture set (BTX0) for a model without its own, as the overworld characters are. A texture the
//               model names that the set does not have is replaced by the set's frame N (--texture-frame, named
//               "NAME.N"), in the set's first palette: how the game chooses is for later work
//   --texture-frame N  1 by default
//   --animation a joint animation (BCA0), played at one frame a DS frame
//   --picture   draws frame N (--frame) without a window, writes it as a PPM picture, and quits
// Keys: Left and Right turn the model, Up and Down tilt it, = and - zoom, N and P the next and previous member of the
// model's archive, T the next texture frame, Space pauses the animation, Escape quits.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "cache/sha256.h"
#include "cache/store.h"
#include "convert/model.h"
#include "convert/texture.h"
#include "fs/tree.h"
#include "platform/pacing.h"
#include "platform/window.h"
#include "render/renderer.h"
#include "user/directories.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_model: %s\n", message.c_str());
	return 1;
}

struct Source {
	std::string path;
	std::optional<std::size_t> index;
};

Source parseSource(std::string_view text) {
	const auto colon = text.rfind(':');
	if (colon == std::string_view::npos) {
		return {std::string(text), std::nullopt};
	}
	return {std::string(text.substr(0, colon)), std::strtoull(std::string(text.substr(colon + 1)).c_str(), nullptr, 10)};
}

std::string describe(const Source &source) {
	return source.path + (source.index ? ":" + std::to_string(*source.index) : "");
}

rom::Result<std::vector<std::uint8_t>> read(const fs::Tree &tree, const Source &source) {
	if (source.index) {
		return tree.member(source.path, *source.index);
	}
	auto file = tree.file(source.path);
	if (!file) {
		return std::unexpected(file.error());
	}
	return std::vector<std::uint8_t>(file->begin(), file->end());
}

// Map blocks hold their model after other data (models.md); everything else starts with it.
std::optional<std::size_t> modelAt(const std::vector<std::uint8_t> &bytes) {
	const std::string_view all(reinterpret_cast<const char *>(bytes.data()), bytes.size());
	const auto at = all.find("BMD0\xFF\xFE");
	return at == std::string_view::npos ? std::nullopt : std::optional(at);
}

// What is shown: the files, and what is read from them. The parsed values point into the bytes, so this does not move.
struct Shown {
	std::string name;
	std::vector<std::uint8_t> modelBytes, textureBytes, animationBytes;
	convert::Mesh mesh;
	std::optional<formats::TextureSet> textures;
	std::optional<formats::JointAnimation> animation;
	std::array<float, 3> centre{}, size{1, 1, 1};
};

rom::Result<std::unique_ptr<Shown>> load(const fs::Tree &tree, cache::Store *store, const Source &model,
										 const std::optional<Source> &textures, const std::optional<Source> &animation) {
	auto shown = std::make_unique<Shown>();
	auto bytes = read(tree, model);
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	shown->modelBytes = std::move(*bytes);
	const auto at = modelAt(shown->modelBytes);
	if (!at) {
		return std::unexpected(rom::Error{describe(model) + " holds no model (BMD0)"});
	}
	const auto file = std::span<const std::uint8_t>(shown->modelBytes).subspan(*at);
	const std::string source = cache::hex(cache::sha256(file));
	const auto build = [&]() -> rom::Result<std::vector<std::uint8_t>> {
		auto parsed = formats::Model::readFile(file, *at > 0);
		if (!parsed) {
			return std::unexpected(parsed.error());
		}
		shown->name = parsed->name;
		auto mesh = convert::toMesh(*parsed);
		if (!mesh) {
			return std::unexpected(mesh.error());
		}
		return convert::save(*mesh);
	};
	const cache::Key key{source, convert::kMeshConverter, ""};
	auto saved = store != nullptr ? store->getOrBuild(key, build) : build();
	if (!saved) {
		return std::unexpected(saved.error());
	}
	auto mesh = convert::loadMesh(*saved);
	if (!mesh) {
		return std::unexpected(mesh.error());
	}
	shown->mesh = std::move(*mesh);
	if (shown->name.empty()) {
		shown->name = describe(model);
	}

	if (textures) {
		auto t = read(tree, *textures);
		if (!t) {
			return std::unexpected(t.error());
		}
		shown->textureBytes = std::move(*t);
	} else if (file[0] == 'B' && *at == 0) {
		shown->textureBytes = shown->modelBytes;  // its own, if it has one
	}
	if (!shown->textureBytes.empty()) {
		auto set = formats::TextureSet::readFile(shown->textureBytes);
		if (set) {
			shown->textures = std::move(*set);
		} else if (textures) {
			return std::unexpected(set.error());
		}
	}
	if (animation) {
		auto a = read(tree, *animation);
		if (!a) {
			return std::unexpected(a.error());
		}
		shown->animationBytes = std::move(*a);
		auto parsed = formats::JointAnimation::readFile(shown->animationBytes);
		if (!parsed) {
			return std::unexpected(parsed.error());
		}
		shown->animation = std::move(*parsed);
	}

	// Where the model is at rest, to look at it.
	auto world = convert::pose(shown->mesh, nullptr, 0);
	if (!world) {
		return std::unexpected(world.error());
	}
	std::array<float, 3> lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
	for (const convert::MeshVertex &v : shown->mesh.vertices) {
		const auto &m = (*world)[v.node];
		for (std::size_t k = 0; k < 3; ++k) {
			const float p = m[k] * v.position[0] + m[4 + k] * v.position[1] + m[8 + k] * v.position[2] + m[12 + k];
			lo[k] = std::min(lo[k], p);
			hi[k] = std::max(hi[k], p);
		}
	}
	for (std::size_t k = 0; k < 3 && !shown->mesh.vertices.empty(); ++k) {
		shown->centre[k] = (lo[k] + hi[k]) / 2;
		shown->size[k] = std::max(hi[k] - lo[k], 1e-3f);
	}
	return shown;
}

// The textures of a shown model on one renderer, by material; a material without one draws vertex colors.
struct Textures {
	std::vector<std::optional<render::Texture>> byMaterial;
	std::vector<std::array<float, 2>> sizes;
};

// The texture and palette drawn for a material: its own, or frame N of a set given for a model without its own.
std::pair<std::string, std::string> resolve(const formats::TextureSet &set, const convert::MeshMaterial &m, unsigned frame) {
	if (set.texture(m.texture) != nullptr) {
		return {m.texture, m.palette};
	}
	const std::string suffix = "." + std::to_string(frame);
	std::string texture = set.textures().empty() ? "" : set.textures()[0].name;
	for (const formats::Texture &t : set.textures()) {
		if (t.name.ends_with(suffix)) {
			texture = t.name;
			break;
		}
	}
	return {texture, set.palettes().empty() ? "" : set.palettes()[0].name};
}

rom::Result<Textures> makeTextures(render::Renderer &renderer, cache::Store *store, const Shown &shown, unsigned frame) {
	Textures out;
	const std::string source = shown.textures ? cache::hex(cache::sha256(shown.textureBytes)) : "";
	for (const convert::MeshMaterial &m : shown.mesh.materials) {
		out.byMaterial.emplace_back();
		out.sizes.push_back({1, 1});
		if (!shown.textures || m.texture.empty()) {
			continue;
		}
		const auto [name, palette] = resolve(*shown.textures, m, frame);
		const std::string options = "texture=" + name + ";palette=" + palette + ";mirror=" + (m.mirrorS ? "s" : "") +
									(m.mirrorT ? "t" : "");
		const auto build = [&]() -> rom::Result<std::vector<std::uint8_t>> {
			auto image = convert::toImage(*shown.textures, name, palette, m.mirrorS, m.mirrorT);
			if (!image) {
				return std::unexpected(image.error());
			}
			return convert::save(*image);
		};
		const cache::Key key{source, convert::kTextureConverter, options};
		auto saved = store != nullptr ? store->getOrBuild(key, build) : build();
		if (!saved) {
			std::fprintf(stderr, "pt_model: material drawn without its texture: %s\n", saved.error().message.c_str());
			continue;
		}
		auto image = convert::loadImage(*saved);
		if (!image) {
			return std::unexpected(image.error());
		}
		auto texture = renderer.makeTexture(render::Picture{{image->width, image->height}, std::move(image->rgba)},
											{render::Filter::Nearest, !(m.repeatS || m.mirrorS) && !(m.repeatT || m.mirrorT)});
		if (!texture) {
			return std::unexpected(rom::Error{texture.error().message});
		}
		out.byMaterial.back() = std::move(*texture);
		out.sizes.back() = {static_cast<float>(image->width), static_cast<float>(image->height)};
	}
	return out;
}

struct Camera {
	float yaw = 0.6f, pitch = 0.35f, distance = 2.5f;  // distance in sizes of the model
};

render::Matrix viewProjection(const Shown &shown, const Camera &camera) {
	const float size = std::max({shown.size[0], shown.size[1], shown.size[2]});
	const float d = camera.distance * size;
	const std::array<float, 3> eye{shown.centre[0] + d * std::cos(camera.pitch) * std::sin(camera.yaw),
								   shown.centre[1] + d * std::sin(camera.pitch),
								   shown.centre[2] + d * std::cos(camera.pitch) * std::cos(camera.yaw)};
	std::array<float, 3> f{shown.centre[0] - eye[0], shown.centre[1] - eye[1], shown.centre[2] - eye[2]};
	const auto normalize = [](std::array<float, 3> v) {
		const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
		return std::array<float, 3>{v[0] / n, v[1] / n, v[2] / n};
	};
	const auto cross = [](std::array<float, 3> a, std::array<float, 3> b) {
		return std::array<float, 3>{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
	};
	f = normalize(f);
	const auto s = normalize(cross(f, {0, 1, 0}));
	const auto u = cross(s, f);
	const auto dot = [](std::array<float, 3> a, std::array<float, 3> b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
	const convert::Matrix view{s[0], u[0], -f[0], 0, s[1], u[1], -f[1], 0, s[2], u[2], -f[2], 0, -dot(s, eye), -dot(u, eye), dot(f, eye), 1};
	// Vulkan's clip space, as render::Matrix asks: y down, depth 0 to 1. The DS's screen is 4:3.
	const float near = d / 100, far = d * 10, fy = 1 / std::tan(0.5f), fx = fy * 3 / 4;
	const convert::Matrix projection{fx, 0, 0, 0, 0, -fy, 0, 0, 0, 0, far / (near - far), -1, 0, 0, near * far / (near - far), 0};
	return convert::multiply(projection, view);
}

// The scene of the shown model at a frame: posed on the host, then placed by the screen's transform.
struct Scene {
	std::vector<render::Vertex> vertices;
	std::vector<render::Batch> batches;

	rom::Result<render::Scene> build(const Shown &shown, const Textures &textures, std::uint32_t frame, const Camera &camera) {
		auto world = convert::pose(shown.mesh, shown.animation ? &*shown.animation : nullptr, frame);
		if (!world) {
			return std::unexpected(world.error());
		}
		vertices.clear();
		batches.clear();
		std::vector<float> uScale(shown.mesh.vertices.size(), 1), vScale(shown.mesh.vertices.size(), 1);
		for (const convert::MeshBatch &b : shown.mesh.batches) {
			for (std::uint32_t i = b.first; i < b.first + b.count; ++i) {
				uScale[shown.mesh.indices[i]] = 1 / textures.sizes[b.material][0];
				vScale[shown.mesh.indices[i]] = 1 / textures.sizes[b.material][1];
			}
			const auto &m = shown.mesh.materials[b.material];
			const render::Texture *texture = textures.byMaterial[b.material] ? &*textures.byMaterial[b.material] : nullptr;
			// Textured or translucent materials blend: their texels may be transparent, and there is no alpha test yet.
			batches.push_back({b.first, b.count, {texture, texture != nullptr || m.alpha < 31 ? render::Blend::Mix : render::Blend::None}});
		}
		for (std::size_t i = 0; i < shown.mesh.vertices.size(); ++i) {
			const convert::MeshVertex &v = shown.mesh.vertices[i];
			const auto &m = (*world)[v.node];
			render::Vertex out{};
			for (std::size_t k = 0; k < 3; ++k) {
				out.position[k] = m[k] * v.position[0] + m[4 + k] * v.position[1] + m[8 + k] * v.position[2] + m[12 + k];
			}
			out.color = v.color;
			out.uv = {v.uv[0] * uScale[i], v.uv[1] * vScale[i]};
			vertices.push_back(out);
		}
		render::Scene scene{vertices, shown.mesh.indices, {batches, viewProjection(shown, camera), {0.25f, 0.3f, 0.35f, 1}}, {}};
		return scene;
	}
};

bool writePpm(const std::string &path, const render::Picture &picture) {
	std::ofstream out(path, std::ios::binary);
	out << "P6\n" << picture.extent.width << " " << picture.extent.height << "\n255\n";
	for (std::size_t i = 0; i < picture.rgba.size(); i += 4) {
		out.write(reinterpret_cast<const char *>(&picture.rgba[i]), 3);
	}
	return static_cast<bool>(out);
}

}  // namespace

int main(int argc, char **argv) {
	const char *fromEnvironment = std::getenv("PT_ROM");
	std::string romPath = fromEnvironment != nullptr ? fromEnvironment : "";
	std::optional<Source> model, textures, animation;
	render::Api api = render::Api::Automatic;
	render::Settings settings = render::Settings::accurate();
	std::uint32_t frame = 0;
	unsigned textureFrame = 1;
	std::string picture;
	bool software = false;
	for (int i = 1; i < argc; ++i) {
		const std::string_view arg = argv[i];
		if (arg == "--software") {
			software = true;
			continue;
		}
		if (i + 1 >= argc) {
			return fail("an argument without its value: " + std::string(arg));
		}
		const std::string_view value = argv[++i];
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--model") {
			model = parseSource(value);
		} else if (arg == "--textures") {
			textures = parseSource(value);
		} else if (arg == "--animation") {
			animation = parseSource(value);
		} else if (arg == "--api") {
			api = value == "opengl" ? render::Api::OpenGl : render::Api::Vulkan;
		} else if (arg == "--mode") {
			settings = value == "enhanced" ? render::Settings::enhanced() : render::Settings::accurate();
		} else if (arg == "--frame") {
			frame = static_cast<std::uint32_t>(std::strtoul(std::string(value).c_str(), nullptr, 10));
		} else if (arg == "--texture-frame") {
			textureFrame = static_cast<unsigned>(std::strtoul(std::string(value).c_str(), nullptr, 10));
		} else if (arg == "--picture") {
			picture = value;
		} else {
			return fail("unknown argument: " + std::string(arg));
		}
	}
	if (romPath.empty() || !model) {
		return fail("give the ROM (--rom or PT_ROM) and a model (--model FILE[:INDEX])");
	}
	auto image = rom::Image::load(romPath);
	if (!image) {
		return fail(image.error().message);
	}
	const fs::Tree tree(*image);
	// Without a cache folder, or with one that cannot be used, everything is converted each time.
	std::optional<cache::Store> store;
	if (auto folder = user::cacheDirectory(user::processEnvironment())) {
		if (auto opened = cache::Store::open(*folder / "assets")) {
			store = std::move(*opened);
		}
	}
	auto shown = load(tree, store ? &*store : nullptr, *model, textures, animation);
	if (!shown) {
		return fail(shown.error().message);
	}
	Camera camera;
	Scene scene;

	if (!picture.empty()) {
		auto device = render::Device::create({api, software});
		if (!device) {
			return fail(device.error().message);
		}
		auto renderer = render::Renderer::create(**device, settings);
		if (!renderer) {
			return fail(renderer.error().message);
		}
		auto made = makeTextures(*renderer, store ? &*store : nullptr, **shown, textureFrame);
		if (!made) {
			return fail(made.error().message);
		}
		auto built = scene.build(**shown, *made, frame, camera);
		if (!built) {
			return fail(built.error().message);
		}
		auto drawn = renderer->render(*built);
		if (!drawn) {
			return fail(drawn.error().message);
		}
		if (!writePpm(picture, *drawn)) {
			return fail("cannot write " + picture);
		}
		std::printf("%s: %zu vertices, %zu triangles, frame %u, written to %s\n", (*shown)->name.c_str(),
					(*shown)->mesh.vertices.size(), (*shown)->mesh.indices.size() / 3, frame, picture.c_str());
		return 0;
	}

	auto window = platform::Window::create("pt_model", {1024, 768}, api);
	if (!window) {
		return fail(window.error().message);
	}
	auto renderer = render::Renderer::create((*window)->device(), settings);
	if (!renderer) {
		return fail(renderer.error().message);
	}
	auto made = makeTextures(*renderer, store ? &*store : nullptr, **shown, textureFrame);
	if (!made) {
		return fail(made.error().message);
	}
	platform::Pacer pacer(platform::Window::now(), 1);
	bool paused = false, left = false, right = false, up = false, down = false, closer = false, farther = false;
	for (bool running = true; running;) {
		std::optional<std::ptrdiff_t> step;
		for (const platform::Event &event : (*window)->events()) {
			if (event.kind == platform::Event::Kind::Quit) {
				running = false;
			}
			const bool held = event.kind == platform::Event::Kind::KeyDown;
			for (auto &[name, flag] : {std::pair<const char *, bool &>{"Left", left}, {"Right", right}, {"Up", up}, {"Down", down},
									   {"=", closer}, {"-", farther}}) {
				if (event.key == name && event.kind != platform::Event::Kind::Quit) {
					flag = held;
				}
			}
			if (!held || event.repeat) {
				continue;
			}
			if (event.key == "Escape") {
				running = false;
			} else if (event.key == "Space") {
				paused = !paused;
			} else if ((event.key == "N" || event.key == "P") && model->index) {
				step = event.key == "N" ? 1 : -1;
			} else if (event.key == "T") {
				textureFrame = textureFrame % 16 + 1;
				step = 0;
			}
		}
		if (step && (!model->index || *model->index > 0 || *step >= 0)) {
			Source next = *model;
			if (model->index) {
				next.index = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(*model->index) + *step);
			}
			auto loaded = load(tree, store ? &*store : nullptr, next, textures, animation);
			if (!loaded) {
				std::fprintf(stderr, "pt_model: %s: %s\n", describe(next).c_str(), loaded.error().message.c_str());
			} else if (auto waited = renderer->wait(); !waited) {
				return fail(waited.error().message);  // nothing drawn may still use the textures that go
			} else if (auto remade = makeTextures(*renderer, store ? &*store : nullptr, **loaded, textureFrame)) {
				made = std::move(*remade);  // the old textures go before the model they belong to
				shown = std::move(loaded);
				model = next;
			} else {
				std::fprintf(stderr, "pt_model: %s\n", remade.error().message.c_str());
			}
		}
		const std::uint64_t due = pacer.due(platform::Window::now());
		const float turn = 0.02f * static_cast<float>(due);
		camera.yaw += (right ? turn : 0) - (left ? turn : 0);
		camera.pitch = std::clamp(camera.pitch + (up ? turn : 0) - (down ? turn : 0), -1.5f, 1.5f);
		camera.distance *= std::pow(1.02f, static_cast<float>(due) * ((farther ? 1.0f : 0.0f) - (closer ? 1.0f : 0.0f)));
		if (!paused) {
			frame += static_cast<std::uint32_t>(due);
		}
		auto built = scene.build(**shown, *made, frame, camera);
		if (!built) {
			return fail(built.error().message);
		}
		if (auto drawn = renderer->draw(*built); !drawn) {
			return fail(drawn.error().message);
		}
		if (auto presented = (*window)->present(*renderer); !presented) {
			return fail(presented.error().message);
		}
		(*window)->setTitle("pt_model  " + describe(*model) + "  " + (*shown)->name + "  " +
							std::to_string((*shown)->mesh.vertices.size()) + " vertices  frame " +
							std::to_string((*shown)->animation ? frame % (*shown)->animation->frames() : 0));
	}
	return 0;
}
