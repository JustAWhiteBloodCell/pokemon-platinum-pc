// Shows one 2D file of the player's ROM at a time: tiles, a screen, a cell, or a cell animation played
// (docs/re/graphics-2d.md). Images are converted through the cache (docs/architecture.md D17).
//
// usage: pt_g2d [--rom ROM] --file FILE[:INDEX] [--tiles FILE[:INDEX]] [--palette FILE[:INDEX]] [--cells FILE[:INDEX]]
//               [--row N] [--cell N] [--sequence N] [--frame N] [--picture OUT.ppm] [--api vulkan|opengl] [--software]
//   FILE       a path in the ROM's file tree; INDEX a member of it when it is an archive
//   --tiles, --palette, --cells  what the file is drawn with. When not given, the nearest member of that kind in the
//              file's own archive is taken, looking back first: archives keep a set's files side by side (a guess
//              that is often right, not the game's own choice)
//   --row      the palette row for 4-bit tiles drawn alone (0 by default)
//   --cell     the cell of a cell file; --sequence the sequence of an animation; --frame the DS frame it is at
//   --picture  draws without a window, writes a PPM picture, and quits
// Keys: N and P the next and previous member of the file's archive, R the next palette row, C the next cell or
// sequence, Space pauses an animation, Escape quits.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "cache/sha256.h"
#include "cache/store.h"
#include "convert/g2d.h"
#include "convert/texture.h"
#include "fs/tree.h"
#include "platform/pacing.h"
#include "platform/window.h"
#include "render/renderer.h"
#include "user/directories.h"

using namespace pt;
namespace g2d = formats::g2d;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_g2d: %s\n", message.c_str());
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

std::string describe(const Source &s) { return s.path + (s.index ? ":" + std::to_string(*s.index) : ""); }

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

// The member of `kind` nearest to the source in its archive, looking back first.
std::optional<Source> nearest(const fs::Tree &tree, const Source &from, g2d::Kind kind) {
	if (!from.index) {
		return std::nullopt;
	}
	auto archive = tree.archive(from.path);
	if (!archive) {
		return std::nullopt;
	}
	const auto n = static_cast<std::ptrdiff_t>(archive->size());
	const auto at = static_cast<std::ptrdiff_t>(*from.index);
	for (std::ptrdiff_t d = 1; d < n; ++d) {
		for (std::ptrdiff_t i : {at - d, at + d}) {
			if (i < 0 || i >= n) {
				continue;
			}
			auto m = tree.member(from.path, static_cast<std::size_t>(i));
			if (m && g2d::kindOf(*m) == kind) {
				return Source{from.path, static_cast<std::size_t>(i)};
			}
		}
	}
	return std::nullopt;
}

struct Options {
	std::optional<Source> tiles, palette, cells;
	unsigned row = 0;
	std::size_t cell = 0, sequence = 0;
};

// One file and what it is drawn with, read.
struct Shown {
	Source file;
	g2d::Kind kind = g2d::Kind::Tiles;
	std::vector<std::uint8_t> bytes, tileBytes, paletteBytes, cellBytes;
	std::optional<g2d::Tiles> tiles;
	std::optional<g2d::Palettes> palettes;
	std::optional<g2d::Screen> screen;
	std::optional<g2d::Cells> cells;
	std::optional<g2d::Animations> animations;
	std::string note;
};

rom::Result<g2d::Tiles> loadTiles(const Source &source, rom::Bytes bytes) {
	auto t = g2d::readTiles(bytes);
	if (!t) {
		return t;
	}
	// Sprite tiles of the scrambling archives are stored scrambled when they are stored row by row.
	if (const auto backward = g2d::scrambledBackward(source.path); backward && t->rows && t->bits == 4) {
		return g2d::unscramble(std::move(*t), *backward);
	}
	return t;
}

rom::Result<Shown> load(const fs::Tree &tree, const Source &file, const Options &options) {
	Shown s;
	s.file = file;
	auto bytes = read(tree, file);
	if (!bytes) {
		return std::unexpected(bytes.error());
	}
	s.bytes = std::move(*bytes);
	const auto kind = g2d::kindOf(s.bytes);
	if (!kind) {
		return std::unexpected(rom::Error{describe(file) + " is not a 2D file"});
	}
	s.kind = *kind;
	if (s.kind == g2d::Kind::Palettes) {
		return std::unexpected(rom::Error{describe(file) + " is a palette: show the tiles that use it, with --palette"});
	}
	auto pick = [&](const std::optional<Source> &given, g2d::Kind want) -> rom::Result<std::pair<Source, std::vector<std::uint8_t>>> {
		const std::optional<Source> source = given ? given : nearest(tree, file, want);
		if (!source) {
			return std::unexpected(rom::Error{"nothing to draw " + describe(file) + " with: give it"});
		}
		auto b = read(tree, *source);
		if (!b) {
			return std::unexpected(b.error());
		}
		return std::pair{*source, std::move(*b)};
	};
	Source tileSource = file;
	if (s.kind == g2d::Kind::Tiles) {
		s.tileBytes = s.bytes;
	} else {
		auto t = pick(options.tiles, g2d::Kind::Tiles);
		if (!t) {
			return std::unexpected(t.error());
		}
		tileSource = t->first;
		s.tileBytes = std::move(t->second);
		s.note += " tiles " + describe(t->first);
	}
	auto tiles = loadTiles(tileSource, s.tileBytes);
	if (!tiles) {
		return std::unexpected(tiles.error());
	}
	s.tiles = std::move(*tiles);
	auto p = pick(options.palette, g2d::Kind::Palettes);
	if (!p) {
		return std::unexpected(p.error());
	}
	s.paletteBytes = std::move(p->second);
	s.note += " palette " + describe(p->first);
	auto palettes = g2d::readPalettes(s.paletteBytes);
	if (!palettes) {
		return std::unexpected(palettes.error());
	}
	s.palettes = std::move(*palettes);
	if (s.kind == g2d::Kind::Screen) {
		auto screen = g2d::readScreen(s.bytes);
		if (!screen) {
			return std::unexpected(screen.error());
		}
		s.screen = std::move(*screen);
	} else if (s.kind == g2d::Kind::Cells || s.kind == g2d::Kind::Animations) {
		if (s.kind == g2d::Kind::Cells) {
			s.cellBytes = s.bytes;
		} else {
			auto c = pick(options.cells, g2d::Kind::Cells);
			if (!c) {
				return std::unexpected(c.error());
			}
			s.cellBytes = std::move(c->second);
			s.note += " cells " + describe(c->first);
			auto animations = g2d::readAnimations(s.bytes);
			if (!animations) {
				return std::unexpected(animations.error());
			}
			s.animations = std::move(*animations);
		}
		auto cells = g2d::readCells(s.cellBytes);
		if (!cells) {
			return std::unexpected(cells.error());
		}
		s.cells = std::move(*cells);
	}
	return s;
}

// What is drawn now: the cell and its offset for animations, else the whole file.
struct Pose {
	std::size_t cell = 0;
	std::int32_t dx = 0, dy = 0;
};

Pose poseAt(const Shown &s, const Options &o, std::uint32_t frame) {
	if (!s.animations || s.animations->sequences.empty()) {
		return {o.cell, 0, 0};
	}
	const g2d::Sequence &q = s.animations->sequences[o.sequence % s.animations->sequences.size()];
	std::uint32_t total = 0;
	for (const g2d::Frame &f : q.frames) {
		total += std::max<std::uint32_t>(f.duration, 1);
	}
	if (total == 0) {
		return {};
	}
	// Mode 2 loops from the loop frame (guess); the rest stop on the last frame.
	std::uint32_t t = frame;
	if (t >= total) {
		std::uint32_t head = 0;
		for (std::size_t i = 0; i < q.loop && i < q.frames.size(); ++i) {
			head += std::max<std::uint32_t>(q.frames[i].duration, 1);
		}
		t = q.mode == 2 && total > head ? head + (t - head) % (total - head) : total - 1;
	}
	for (const g2d::Frame &f : q.frames) {
		const std::uint32_t d = std::max<std::uint32_t>(f.duration, 1);
		if (t < d) {
			return {f.element.cell, f.element.x, f.element.y};
		}
		t -= d;
	}
	return {};
}

rom::Result<formats::Image> image(cache::Store *store, const Shown &s, const Options &o, const Pose &pose) {
	std::vector<std::uint8_t> all = s.bytes;
	for (const auto *part : {&s.tileBytes, &s.paletteBytes, &s.cellBytes}) {
		all.insert(all.end(), part->begin(), part->end());
	}
	const std::string source = cache::hex(cache::sha256(all));
	const std::string options = "kind=" + std::to_string(static_cast<int>(s.kind)) + ";row=" + std::to_string(o.row) +
								";cell=" + std::to_string(pose.cell) + ";at=" + std::to_string(pose.dx) + "," +
								std::to_string(pose.dy) + ";unscramble=" +
								(g2d::scrambledBackward(s.file.path) ? "yes" : "no");
	const auto build = [&]() -> rom::Result<std::vector<std::uint8_t>> {
		rom::Result<formats::Image> made = std::unexpected(rom::Error{"nothing to draw"});
		if (s.screen) {
			made = convert::screenImage(*s.screen, *s.tiles, *s.palettes);
		} else if (s.cells) {
			made = convert::cellImage(*s.cells, pose.cell, *s.tiles, *s.palettes, {pose.dx, pose.dy, 128});
		} else {
			made = convert::tilesImage(*s.tiles, *s.palettes, o.row);
		}
		if (!made) {
			return std::unexpected(made.error());
		}
		return convert::save(*made);
	};
	const cache::Key key{source, convert::kG2dConverter, options};
	auto saved = store != nullptr ? store->getOrBuild(key, build) : build();
	if (!saved) {
		return std::unexpected(saved.error());
	}
	return convert::loadImage(*saved);
}

// The image as one quad, as large as fits the screen in whole steps of its pixels, over a grey that shows its edges.
struct Scene {
	std::vector<render::Vertex> vertices;
	std::vector<std::uint32_t> indices{0, 1, 2, 2, 1, 3};
	std::vector<render::Batch> batches;

	render::Scene build(const render::Texture &texture, std::uint32_t width, std::uint32_t height) {
		const float scale = std::max(1.0f, static_cast<float>(std::min(256u / std::max(width, 1u), 192u / std::max(height, 1u))));
		const float fit = std::min({1.0f, 256.0f / static_cast<float>(width), 192.0f / static_cast<float>(height)});
		const float w = static_cast<float>(width) * scale * fit / 128.0f, h = static_cast<float>(height) * scale * fit / 96.0f;
		vertices.clear();
		for (auto [x, y] : {std::pair{0, 0}, std::pair{1, 0}, std::pair{0, 1}, std::pair{1, 1}}) {
			vertices.push_back({{-w / 2 + w * static_cast<float>(x), -h / 2 + h * static_cast<float>(y), 0.5f},
								{255, 255, 255, 255}, {static_cast<float>(x), static_cast<float>(y)}});
		}
		batches = {{0, 6, {&texture, render::Blend::Mix}}};
		return {vertices, indices, {batches, render::kIdentity, {0.35f, 0.35f, 0.38f, 1}}, {}};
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

std::size_t choices(const Shown &s) {
	if (s.animations) {
		return s.animations->sequences.size();
	}
	return s.cells ? s.cells->cells.size() : 1;
}

}  // namespace

int main(int argc, char **argv) {
	const char *fromEnvironment = std::getenv("PT_ROM");
	std::string romPath = fromEnvironment != nullptr ? fromEnvironment : "";
	std::optional<Source> file;
	Options options;
	render::Api api = render::Api::Automatic;
	std::uint32_t frame = 0;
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
		const auto number = [&] { return std::strtoul(std::string(value).c_str(), nullptr, 10); };
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--file") {
			file = parseSource(value);
		} else if (arg == "--tiles") {
			options.tiles = parseSource(value);
		} else if (arg == "--palette") {
			options.palette = parseSource(value);
		} else if (arg == "--cells") {
			options.cells = parseSource(value);
		} else if (arg == "--row") {
			options.row = static_cast<unsigned>(number());
		} else if (arg == "--cell") {
			options.cell = number();
		} else if (arg == "--sequence") {
			options.sequence = number();
		} else if (arg == "--frame") {
			frame = static_cast<std::uint32_t>(number());
		} else if (arg == "--api") {
			api = value == "opengl" ? render::Api::OpenGl : render::Api::Vulkan;
		} else if (arg == "--picture") {
			picture = value;
		} else {
			return fail("unknown argument: " + std::string(arg));
		}
	}
	if (romPath.empty() || !file) {
		return fail("give the ROM (--rom or PT_ROM) and a file (--file FILE[:INDEX])");
	}
	auto rom = rom::Image::load(romPath);
	if (!rom) {
		return fail(rom.error().message);
	}
	const fs::Tree tree(*rom);
	std::optional<cache::Store> store;
	if (auto folder = user::cacheDirectory(user::processEnvironment())) {
		if (auto opened = cache::Store::open(*folder / "assets")) {
			store = std::move(*opened);
		}
	}
	cache::Store *cache = store ? &*store : nullptr;
	auto shown = load(tree, *file, options);
	if (!shown) {
		return fail(shown.error().message);
	}
	Scene scene;

	if (!picture.empty()) {
		auto device = render::Device::create({api, software});
		if (!device) {
			return fail(device.error().message);
		}
		auto renderer = render::Renderer::create(**device, render::Settings::accurate());
		if (!renderer) {
			return fail(renderer.error().message);
		}
		const Pose pose = poseAt(*shown, options, frame);
		auto img = image(cache, *shown, options, pose);
		if (!img) {
			return fail(img.error().message);
		}
		const std::uint32_t w = img->width, h = img->height;
		auto texture = renderer->makeTexture({{w, h}, std::move(img->rgba)}, {render::Filter::Nearest, true});
		if (!texture) {
			return fail(texture.error().message);
		}
		auto drawn = renderer->render(scene.build(*texture, w, h));
		if (!drawn) {
			return fail(drawn.error().message);
		}
		if (!writePpm(picture, *drawn)) {
			return fail("cannot write " + picture);
		}
		std::printf("%s:%s, %u x %u, written to %s\n", describe(*file).c_str(), shown->note.c_str(), w, h, picture.c_str());
		return 0;
	}

	auto window = platform::Window::create("pt_g2d", {1024, 768}, api);
	if (!window) {
		return fail(window.error().message);
	}
	auto renderer = render::Renderer::create((*window)->device(), render::Settings::accurate());
	if (!renderer) {
		return fail(renderer.error().message);
	}
	platform::Pacer pacer(platform::Window::now(), 1);
	std::optional<render::Texture> texture;
	std::uint32_t width = 1, height = 1;
	std::optional<std::string> drawnKey;
	bool paused = false;
	for (bool running = true; running;) {
		std::optional<std::ptrdiff_t> step;
		for (const platform::Event &event : (*window)->events()) {
			if (event.kind == platform::Event::Kind::Quit) {
				running = false;
			}
			if (event.kind != platform::Event::Kind::KeyDown || event.repeat) {
				continue;
			}
			if (event.key == "Escape") {
				running = false;
			} else if (event.key == "Space") {
				paused = !paused;
			} else if (event.key == "R") {
				options.row = (options.row + 1) % 16;
			} else if (event.key == "C") {
				const std::size_t n = choices(*shown);
				(shown->animations ? options.sequence : options.cell) =
					((shown->animations ? options.sequence : options.cell) + 1) % std::max<std::size_t>(n, 1);
				frame = 0;
			} else if ((event.key == "N" || event.key == "P") && file->index) {
				step = event.key == "N" ? 1 : -1;
			}
		}
		// Moving through an archive skips what cannot be drawn alone, up to its ends.
		if (step && file->index) {
			auto archive = tree.archive(file->path);
			const auto count = archive ? static_cast<std::ptrdiff_t>(archive->size()) : 0;
			for (auto i = static_cast<std::ptrdiff_t>(*file->index) + *step; i >= 0 && i < count; i += *step) {
				const Source next{file->path, static_cast<std::size_t>(i)};
				// Tiles, palette and cells given on the command line stay; the rest are looked for again.
				auto loaded = load(tree, next, options);
				if (loaded) {
					shown = std::move(loaded);
					file = next;
					options.cell = options.sequence = 0;
					frame = 0;
					break;
				}
				std::fprintf(stderr, "pt_g2d: %s: %s\n", describe(next).c_str(), loaded.error().message.c_str());
			}
		}
		const std::uint64_t due = pacer.due(platform::Window::now());
		if (!paused) {
			frame += static_cast<std::uint32_t>(due);
		}
		const Pose pose = poseAt(*shown, options, frame);
		const std::string key = describe(*file) + ";" + std::to_string(options.row) + ";" + std::to_string(pose.cell) +
								";" + std::to_string(pose.dx) + "," + std::to_string(pose.dy);
		if (key != drawnKey) {
			auto img = image(cache, *shown, options, pose);
			if (!img) {
				std::fprintf(stderr, "pt_g2d: %s\n", img.error().message.c_str());
				img = formats::Image{1, 1, {0, 0, 0, 0}};
			}
			if (auto waited = renderer->wait(); !waited) {
				return fail(waited.error().message);  // nothing drawn may still use the texture that goes
			}
			width = img->width;
			height = img->height;
			auto made = renderer->makeTexture({{width, height}, std::move(img->rgba)}, {render::Filter::Nearest, true});
			if (!made) {
				return fail(made.error().message);
			}
			texture = std::move(*made);
			drawnKey = key;
		}
		if (auto drawn = renderer->draw(scene.build(*texture, width, height)); !drawn) {
			return fail(drawn.error().message);
		}
		if (auto presented = (*window)->present(*renderer); !presented) {
			return fail(presented.error().message);
		}
		(*window)->setTitle("pt_g2d  " + describe(*file) + " " + shown->note + "  row " + std::to_string(options.row) +
							"  cell " + std::to_string(pose.cell) +
							(shown->animations ? "  sequence " + std::to_string(options.sequence) : ""));
	}
	return 0;
}
