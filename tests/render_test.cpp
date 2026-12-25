// Pixels drawn by both backends on software drivers (lavapipe and llvmpipe), so no graphics card is needed.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>

#include "apps/pattern.h"
#include "platform/window.h"

using namespace pt;
using render::Picture;
using render::Vertex;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

using Color = std::array<std::uint8_t, 4>;
constexpr Color kRed{255, 0, 0, 255}, kGreen{0, 255, 0, 255}, kBlue{0, 0, 255, 255}, kWhite{255, 255, 255, 255},
	kBlack{0, 0, 0, 255};

Color pixel(const Picture &p, std::uint32_t x, std::uint32_t y) {
	if (x >= p.extent.width || y >= p.extent.height) {
		return {};
	}
	const std::size_t i = 4 * (std::size_t{y} * p.extent.width + x);
	return {p.rgba[i], p.rgba[i + 1], p.rgba[i + 2], p.rgba[i + 3]};
}

bool near(Color a, Color b, int by) {
	for (std::size_t i = 0; i < 4; ++i) {
		if (std::abs(int{a[i]} - int{b[i]}) > by) {
			return false;
		}
	}
	return true;
}

// A rectangle in clip coordinates, -1 to 1, y down.
void quad(std::vector<Vertex> &vertices, std::vector<std::uint32_t> &indices, float x0, float y0, float x1, float y1,
		  float z, Color c, std::array<float, 2> uv1 = {}) {
	const auto base = static_cast<std::uint32_t>(vertices.size());
	vertices.insert(vertices.end(), {{{x0, y0, z}, c, {0, 0}},
									 {{x1, y0, z}, c, {uv1[0], 0}},
									 {{x1, y1, z}, c, {uv1[0], uv1[1]}},
									 {{x0, y1, z}, c, {0, uv1[1]}}});
	for (const std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) {
		indices.push_back(base + i);
	}
}

void testLetterbox() {
	check(platform::letterbox({1024, 768}, {256, 192}) == platform::Rect{0, 0, 1024, 768}, "letterbox: same shape");
	check(platform::letterbox({1920, 1080}, {256, 192}) == platform::Rect{240, 0, 1440, 1080}, "letterbox: wide");
	check(platform::letterbox({800, 1000}, {256, 192}) == platform::Rect{0, 200, 800, 600}, "letterbox: tall");
	check(platform::letterbox({1024, 768}, {256, 384}) == platform::Rect{256, 0, 512, 768}, "letterbox: both screens");
	check(platform::letterbox({0, 0}, {256, 192}) == platform::Rect{0, 0, 0, 0}, "letterbox: no window");
}

void testSettings() {
	check(render::extentOf(render::Settings::accurate()) == render::Extent{256, 192}, "Accurate is the DS's size");
	check(render::extentOf(render::Settings::enhanced()) == render::Extent{1024, 768}, "Enhanced is four times it");
	check(render::extentOf({.scale = 2, .layout = render::Layout::Both}) == render::Extent{512, 768},
		  "both screens are one above the other");
	check(render::Settings{}.layout == render::Layout::One, "one screen by default");
}

void say(const char *text) { setenv("PT_RENDERER", text, 1); }

void testChoice() {
	say("vulkan");
	check(render::apiOfEnvironment() == render::Api::Vulkan, "PT_RENDERER vulkan");
	say("opengl");
	check(render::apiOfEnvironment() == render::Api::OpenGl, "PT_RENDERER opengl");
	say("directx");
	check(!render::apiOfEnvironment() && !render::Device::create({}), "PT_RENDERER with no such interface");
	say("");
	check(render::apiOfEnvironment() == render::Api::Automatic, "PT_RENDERER empty");
	unsetenv("PT_RENDERER");
}

void testChecks() {
	const std::vector<Vertex> vertices(3, Vertex{{0, 0, 0}, kWhite});
	const std::vector<std::uint32_t> good{0, 1, 2}, past{0, 1, 3}, partial{0, 1};
	const std::vector<render::Batch> fine{{0, 3, {}}}, beyond{{0, 6, {}}}, broken{{1, 2, {}}};
	check(render::checkScene({vertices, good, {fine}, {}}).has_value(), "a scene that is whole");
	check(!render::checkScene({vertices, past, {fine}, {}}), "an index past the vertices");
	check(!render::checkScene({vertices, partial, {}, {}}), "indices that are not triangles");
	check(!render::checkScene({vertices, good, {beyond}, {}}), "a batch past the indices");
	check(!render::checkScene({vertices, good, {}, {broken}}), "a batch of the other screen that is not triangles");
}

std::expected<Picture, render::Error> draw(render::Renderer &renderer, const std::vector<Vertex> &vertices,
										   const std::vector<std::uint32_t> &indices, const render::Material &material = {},
										   std::array<float, 4> clear = {0, 0, 0, 1}) {
	const render::Batch batch{0, static_cast<std::uint32_t>(indices.size()), material};
	return renderer.render({vertices, indices, {{&batch, 1}, render::kIdentity, clear}, {}});
}

void testBasics(const render::Device &device, const render::Settings &settings, const std::string &name) {
	auto renderer = render::Renderer::create(device, settings);
	check(renderer.has_value(), name + ": a renderer");
	if (!renderer) {
		std::fprintf(stderr, "%s\n", renderer.error().message.c_str());
		return;
	}
	// Of one screen: what is drawn here is on the main one, the uppermost.
	const std::uint32_t width = renderer->extent().width, height = render::kDsScreen.height * settings.scale;
	check(renderer->extent() == render::extentOf(settings), name + ": its size");
	check(!renderer->backend().read(), name + ": nothing to read before drawing");

	// The upper left quarter red: the first rows are the uppermost, in both interfaces.
	std::vector<Vertex> vertices;
	std::vector<std::uint32_t> indices;
	quad(vertices, indices, -1, -1, 0, 0, 0.5f, kRed);
	auto p = draw(*renderer, vertices, indices, {}, {0, 0, 1, 1});
	check(p && p->extent == renderer->extent(), name + ": a picture of its size");
	if (p) {
		check(pixel(*p, 0, 0) == kRed && pixel(*p, width / 2 - 1, height / 2 - 1) == kRed, name + ": upper left");
		check(pixel(*p, width / 2, 0) == kBlue && pixel(*p, 0, height / 2) == kBlue &&
				  pixel(*p, width - 1, height - 1) == kBlue,
			  name + ": the rest cleared");
	}

	// Nearer is drawn over farther, whatever the order.
	vertices.clear();
	indices.clear();
	quad(vertices, indices, -1, -1, 1, 1, 0.3f, kGreen);
	quad(vertices, indices, -1, -1, 1, 1, 0.6f, kRed);
	p = draw(*renderer, vertices, indices);
	check(p && pixel(*p, width / 2, height / 2) == kGreen, name + ": depth");

	// Half of white over black.
	vertices.clear();
	indices.clear();
	quad(vertices, indices, -1, -1, 1, 1, 0.5f, {255, 255, 255, 128});
	p = draw(*renderer, vertices, indices, {.blend = render::Blend::Mix});
	check(p && near(pixel(*p, 1, 1), {128, 128, 128, 255}, 1), name + ": blended, the picture's alpha kept");

	// Half of (99, 206, 0) added to (49, 206, 24), colors of 5 bits, up to white, then a mixed quad: each batch has its
	// own blend.
	vertices.clear();
	indices.clear();
	quad(vertices, indices, -1, -1, 1, 1, 0.5f, {49, 206, 24, 255});
	quad(vertices, indices, -1, -1, 1, 1, 0.4f, {99, 206, 0, 128});
	quad(vertices, indices, 0, -1, 1, 1, 0.3f, {255, 255, 255, 128});
	const std::array blends{render::Batch{0, 6, {}}, render::Batch{6, 6, {.blend = render::Blend::Add}},
							render::Batch{12, 6, {.blend = render::Blend::Mix}}};
	p = renderer->render({vertices, indices, {blends}, {}});
	check(p && near(pixel(*p, 1, 1), {99, 255, 24, 255}, 1), name + ": added");
	check(p && near(pixel(*p, width - 2, 1), {177, 255, 140, 255}, 2), name + ": mixed over an added one");

	// Textures: red, green over blue, white; nearest keeps them, linear mixes them in the middle.
	const Picture four{{2, 2}, {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255}};
	auto nearest = renderer->makeTexture(four, {render::Filter::Nearest, true});
	auto linear = renderer->makeTexture(four, {render::Filter::Linear, true});
	check(nearest && linear, name + ": textures");
	check(!renderer->makeTexture({{2, 2}, {1, 2, 3}}, {}), name + ": a texture of the wrong size");
	if (nearest && linear) {
		vertices.clear();
		indices.clear();
		quad(vertices, indices, -1, -1, 1, 1, 0.5f, kWhite, {1, 1});
		p = draw(*renderer, vertices, indices, {.texture = &*nearest});
		check(p && pixel(*p, 0, 0) == kRed && pixel(*p, width - 1, 0) == kGreen && pixel(*p, 0, height - 1) == kBlue &&
				  pixel(*p, width - 1, height - 1) == kWhite,
			  name + ": nearest texture");
		p = draw(*renderer, vertices, indices, {.texture = &*linear});
		check(p && near(pixel(*p, width / 2, height / 2), {128, 128, 128, 255}, 8), name + ": linear texture");
	}

	// The DS's modulation (O21): texture (20, 10, 31) times vertex color (16, 31, 1), 5 bits each, as 6-bit values
	// ((t + 1)(v + 1) - 1) / 64 = (22, 21, 3), shown at 5 bits, (11, 10, 1); an 8-bit product would be (84, 82, 8).
	const auto expand = [](std::uint8_t five) { return static_cast<std::uint8_t>(five << 3 | five >> 2); };
	auto tint = renderer->makeTexture({{1, 1}, {expand(20), expand(10), expand(31), 255}}, {});
	check(tint.has_value(), name + ": a tinted texture");
	if (tint) {
		vertices.clear();
		indices.clear();
		quad(vertices, indices, -1, -1, 1, 1, 0.5f, {expand(16), expand(31), expand(1), 255}, {1, 1});
		p = draw(*renderer, vertices, indices, {.texture = &*tint});
		check(p && pixel(*p, 1, 1) == Color{expand(11), expand(10), expand(1), 255}, name + ": the DS's modulation");
	}

	// Edge marking: a nearer quad of polygon ID 8 over one of ID 0 takes ID 8's color (group 1), mixed half and half
	// in 5 bits with the farther quad's, on its outer pixels, a DS pixel wide; the farther quad, its inside and a screen
	// without marking keep their colors. The edge color's group is the ID / 8 (kIdsPerEdgeColor).
	{
		vertices.clear();
		indices.clear();
		quad(vertices, indices, -1, -1, 1, 1, 0.6f, kRed);
		quad(vertices, indices, -0.5f, -0.5f, 0.5f, 0.5f, 0.3f, kGreen);
		constexpr std::uint8_t kFront = 8;
		const std::array<render::Batch, 2> batches{render::Batch{0, 6, {}}, render::Batch{6, 6, {.polygonId = kFront}}};
		render::EdgeMarking edges;
		edges.colors[1] = kWhite;
		p = renderer->render({vertices, indices, {batches, render::kIdentity, {0, 0, 1, 1}, edges}, {}});
		const std::uint32_t s = settings.scale, left = width / 4, middle = height / 2;
		const Color marked{expand(31), expand(15), expand(15), 255};  // white (31, 31, 31) and red (31, 0, 0), halved
		check(p && pixel(*p, left, middle) == marked && pixel(*p, left + s - 1, middle) == marked &&
				  pixel(*p, left + s, middle) == kGreen && pixel(*p, left - 1, middle) == kRed &&
				  pixel(*p, width / 2, middle) == kGreen,
			  name + ": edge marking");
		p = renderer->render({vertices, indices, {batches, render::kIdentity, {0, 0, 1, 1}}, {}});
		check(p && pixel(*p, left, middle) == kGreen, name + ": no edge marking unless asked");
		// With fog, the edge has the nearer quad's and what is behind it its own, before they mix.
		for (const bool front : {false, true}) {
			std::array<render::Batch, 2> under = batches;
			under[front ? 1 : 0].material.fogged = true;
			render::Fog fog;  // black, and all of the color
			fog.density.fill(127);
			p = renderer->render({vertices, indices, {under, render::kIdentity, {0, 0, 1, 1}, edges, fog}, {}});
			const Color half = front ? Color{expand(15), 0, 0, 255} : Color{expand(15), expand(15), expand(15), 255};
			check(p && pixel(*p, left, middle) == half, name + ": an edge's two fogs");
		}
	}

	// A picture over the finished one: half of white over fogged ground is half of white over what the fog leaves, and so
	// at an edge between two IDs; drawn in order, whatever its depth.
	{
		vertices.clear();
		indices.clear();
		quad(vertices, indices, -1, -1, 0, 1, 0.3f, {80, 80, 80, 255});
		quad(vertices, indices, 0, -1, 1, 1, 0.6f, {80, 80, 80, 255});
		quad(vertices, indices, -1, -1, 1, 0, 0.9f, {255, 255, 255, 128});
		quad(vertices, indices, -1, -1, -0.5f, 1, 0.95f, {255, 0, 0, 255});
		const std::array<render::Batch, 2> ground{render::Batch{0, 6, {.polygonId = 8, .fogged = true}},
												  render::Batch{6, 6, {.polygonId = 16, .fogged = true}}};
		const std::array<render::Batch, 2> over{render::Batch{12, 6, {.blend = render::Blend::Mix}},
												render::Batch{18, 6, {}}};
		render::Fog fog;
		fog.density.fill(64);
		fog.color = {0, 0, 255, 255};
		render::EdgeMarking marks;
		marks.colors.fill({0, 255, 0, 255});
		const auto finished = [&](std::span<const render::Batch> above) {
			return renderer->render({vertices, indices, {ground, render::kIdentity, {0, 0, 0, 1}, marks, fog, above}, {}});
		};
		const auto plain = finished({}), covered = finished(over);
		check(plain && covered, name + ": pictures over a finished one");
		if (plain && covered) {
			for (const std::uint32_t x : {width * 3 / 8, width / 2 - 1, width * 3 / 4}) {
				Color half = pixel(*plain, x, height / 4);
				for (std::size_t c = 0; c < 3; ++c) {
					half[c] = static_cast<std::uint8_t>((half[c] + 255) / 2);
				}
				check(near(pixel(*covered, x, height / 4), half, 2), name + ": half of white over fog and edge");
				check(pixel(*covered, x, height * 3 / 4) == pixel(*plain, x, height * 3 / 4), name + ": the rest as it was");
			}
			check(pixel(*covered, 1, 1) == Color{255, 0, 0, 255}, name + ": the last over all, at any depth");
			check(pixel(*plain, width / 2 - 1, 1) != pixel(*plain, 1, 1), name + ": the edge is marked");
		}
	}

	// Fog of 109 of 128 at every depth, color (1, 1, 1): in 6 bits a channel (25 x 19 + 3 x 109) / 128 = 6, so 12 of 31 is
	// 3. It covers what is fogged; a quad that is not opaque and not fogged takes it off what lies beneath.
	{
		vertices.clear();
		indices.clear();
		const Color ground{expand(15), expand(12), expand(7), 255};
		quad(vertices, indices, -1, -1, 0, 1, 0.6f, ground);
		quad(vertices, indices, 0, -1, 1, 1, 0.6f, ground);
		quad(vertices, indices, -1, -1, -0.5f, 1, 0.3f, {0, 0, 0, 1});  // of alpha 0 in 5 bits: only the flag is seen
		const render::Material fogged{.fogged = true};
		std::array<render::Batch, 3> batches{render::Batch{0, 6, fogged}, render::Batch{6, 6, {}},
											 render::Batch{12, 6, {.blend = render::Blend::Mix}}};
		render::Fog fog;
		fog.density.fill(109);
		fog.color = {expand(1), expand(1), expand(1), 255};
		const auto shown = [&](const std::optional<render::Fog> &with, const std::optional<render::EdgeMarking> &edges) {
			return renderer->render({vertices, indices, {batches, render::kIdentity, {0, 0, 1, 1}, edges, with}, {}});
		};
		const Color dark{expand(3), expand(3), expand(2), 255};
		const std::uint32_t y = height / 2, beneath = width / 8, open = width * 3 / 8, out = width * 3 / 4;
		p = shown(fog, {});
		check(p && pixel(*p, open, y) == dark && pixel(*p, out, y) == ground, name + ": fog, and a batch without it");
		check(p && near(pixel(*p, beneath, y), ground, 1), name + ": a see-through quad takes the fog off");
		batches[2].material.fogged = true;
		p = shown(fog, {});
		check(p && pixel(*p, beneath, y) == dark, name + ": a fogged see-through quad leaves it");
		p = shown({}, {});
		check(p && pixel(*p, open, y) == ground, name + ": no fog unless asked");
		// Without fog what the materials say of it changes nothing, to the byte, with edges and without.
		for (const auto &edges : {std::optional<render::EdgeMarking>{}, std::optional<render::EdgeMarking>{std::in_place}}) {
			const auto marked = shown({}, edges);
			const auto kept = batches;
			for (render::Batch &b : batches) {
				b.material.fogged = false;
			}
			const auto plain = shown({}, edges);
			check(marked && plain && marked->rgba == plain->rgba, name + ": a scene without fog is as it was");
			batches = kept;
		}

		// By depth: 0 up to the entry at half the depth, then 127, which is all fog.
		fog.density.fill(0);
		std::fill(fog.density.begin() + 16, fog.density.end(), std::uint8_t{127});
		fog.slope = 0;
		p = shown(fog, {});
		check(p && pixel(*p, open, y) == Color{expand(1), expand(1), expand(1), 255}, name + ": thick fog far away");
		fog.offset = 0x7000;
		p = shown(fog, {});
		check(p && pixel(*p, open, y) == ground, name + ": none before the fog's offset");
	}

	// Fog with an alpha and a shake lay the picture over what is under it (types.h, Screen); by default nothing of this
	// changes a byte.
	{
		vertices.clear();
		indices.clear();
		quad(vertices, indices, -1, -1, 1, 1, 0.9f, kBlue);
		quad(vertices, indices, -1, -1, 0, 1, 0.6f, kWhite);
		quad(vertices, indices, 0, -1, 1, 1, 0.6f, kRed);
		const std::array<render::Batch, 3> batches{render::Batch{0, 6, {}}, render::Batch{6, 6, {.fogged = true}},
												   render::Batch{12, 6, {}}};
		const std::span<const render::Batch> under = std::span(batches).first(1);
		render::Fog fog;  // black, and all of the color
		fog.density.fill(127);
		const auto shown = [&](const std::optional<render::Fog> &with, std::span<const render::Batch> beneath,
							   render::Shake shake) {
			return renderer->render(
				{vertices, indices, {batches, render::kIdentity, {0, 1, 0, 1}, {}, with, {}, beneath, shake}, {}});
		};
		const std::uint32_t s = settings.scale, y = height / 2, middle = width / 2;
		const auto plain = shown({}, {}, {}), thick = shown(fog, {}, {});
		const auto same = [](const auto &a, const auto &b) { return a && b && a->rgba == b->rgba; };
		check(same(shown({}, under, {}), plain) && same(shown(fog, under, {}), thick) &&
				  same(shown({}, under, {10, 0}), plain) && same(shown({}, under, {0, 3}), plain),
			  name + ": an opaque fog and no shake leave the picture as it was");
		fog.alpha = 16;
		p = shown(fog, under, {});
		check(p && near(pixel(*p, middle / 2, y), {0, 0, 255 * 15 / 32, 255}, 1) && pixel(*p, middle + s, y) == kRed,
			  name + ": a thin fog lets what is under the picture through");
		fog.alpha = 0;
		p = shown(fog, under, {});
		check(p && pixel(*p, middle / 2, y) == kBlue, name + ": a fog of alpha 0 shows it alone");
		p = shown(fog, {}, {});
		check(p && pixel(*p, middle / 2, y) == kGreen, name + ": and the clear color where nothing is under it");
		// Bands of 10 lines, the first to the right by 3 and the next to the left.
		p = shown({}, under, {10, 3});
		for (const std::uint32_t line : {0u, 9u, 20u, 10u, 19u, 191u}) {
			const bool right = line / 10 % 2 == 0;
			const std::uint32_t row = line * s, edge = right ? middle + 3 * s : middle - 3 * s;
			check(p && pixel(*p, edge - 1, row) == kWhite && pixel(*p, edge, row) == kRed,
				  name + ": a shaken line " + std::to_string(line));
			check(p && pixel(*p, 0, row) == (right ? kBlue : kWhite) && pixel(*p, 3 * s, row) == kWhite &&
					  pixel(*p, width - 1, row) == (right ? kRed : kBlue) && pixel(*p, width - 1 - 3 * s, row) == kRed,
				  name + ": what is under shows at the side it leaves, line " + std::to_string(line));
		}
	}

	// A texel of alpha 0 is not drawn at all, not even its depth, as on the DS: a farther quad drawn after it shows.
	auto clear = renderer->makeTexture({{1, 1}, {255, 255, 255, 0}}, {});
	check(clear.has_value(), name + ": a transparent texture");
	if (clear) {
		vertices.clear();
		indices.clear();
		quad(vertices, indices, -1, -1, 1, 1, 0.3f, kWhite, {1, 1});
		quad(vertices, indices, -1, -1, 1, 1, 0.6f, kRed);
		const std::array<render::Batch, 2> batches{
			render::Batch{0, 6, {.texture = &*clear, .blend = render::Blend::Mix}}, render::Batch{6, 6, {}}};
		p = renderer->render({vertices, indices, {batches, render::kIdentity, {0, 0, 1, 1}}, {}});
		check(p && pixel(*p, width / 2, height / 2) == kRed, name + ": a transparent texel hides nothing");
	}

	// More texture bytes than Vulkan's staging ring holds (16 MB), and one texture larger than it: each texture keeps
	// its own texels while the ring is reused under them.
	{
		const std::array<Color, 6> colors{kRed, kGreen, kBlue, kWhite, kBlack, Color{255, 255, 0, 255}};
		std::vector<render::Texture> made;
		for (std::size_t i = 0; i <= colors.size(); ++i) {
			const std::uint32_t side = i < colors.size() ? 1024 : 2100;  // 4 MB each, then 17 MB
			const Color c = colors[i % colors.size()];
			Picture solid{{side, side}, std::vector<std::uint8_t>(std::size_t{side} * side * 4)};
			for (std::size_t k = 0; k < solid.rgba.size(); k += 4) {
				std::ranges::copy(c, solid.rgba.begin() + static_cast<std::ptrdiff_t>(k));
			}
			auto texture = renderer->makeTexture(solid, {});
			check(texture.has_value(), name + ": a large texture");
			if (texture) {
				made.push_back(std::move(*texture));
			}
		}
		bool kept = made.size() == colors.size() + 1;
		for (std::size_t i = 0; kept && i < made.size(); ++i) {
			vertices.clear();
			indices.clear();
			quad(vertices, indices, -1, -1, 1, 1, 0.5f, kWhite, {1, 1});
			p = draw(*renderer, vertices, indices, {.texture = &made[i]});
			kept = p && pixel(*p, width / 2, height / 2) == colors[i % colors.size()];
		}
		check(kept, name + ": textures past the staging ring keep their texels");
	}

	// The scene's screens: with one, only the main; with both, the other below it.
	vertices.clear();
	indices.clear();
	quad(vertices, indices, -1, -1, 1, 1, 0.5f, kRed);
	quad(vertices, indices, -1, -1, 1, 1, 0.5f, kGreen);
	const render::Batch main{0, 6, {}}, other{6, 6, {}};
	p = renderer->render({vertices, indices, {{&main, 1}}, {{&other, 1}}});
	check(p.has_value(), name + ": two screens");
	if (p && settings.layout == render::Layout::Both) {
		check(pixel(*p, 0, 0) == kRed && pixel(*p, 0, height - 1) == kRed && pixel(*p, 0, height) == kGreen &&
				  pixel(*p, width - 1, 2 * height - 1) == kGreen,
			  name + ": main above, other below");
	} else if (p) {
		check(pixel(*p, 0, 0) == kRed && pixel(*p, width - 1, height - 1) == kRed && p->extent.height == height,
			  name + ": main alone");
	}
	check(renderer->render({vertices, indices, {{&other, 1}}, {}}).has_value(), name + ": a screen may draw any batch of the scene");
}

// The cells of the counter along the bottom of a screen whose top row is top: which are lit.
std::uint64_t counted(const Picture &p, std::uint32_t scale, std::uint32_t top) {
	std::uint64_t value = 0;
	const std::uint32_t cell = render::kDsScreen.width / apps::PatternView::kCells;
	const std::uint32_t y = top + (render::kDsScreen.height - apps::PatternView::kCellHeight / 2) * scale;
	for (std::uint32_t bit = 0; bit < apps::PatternView::kCells; ++bit) {
		if (pixel(p, (bit * cell + cell / 2) * scale, y) == apps::PatternView::kLit) {
			value |= std::uint64_t{1} << bit;
		}
	}
	return value;
}

// Every step is drawn, and the last one is what is seen; render settings do not touch the pattern.
std::optional<Picture> testPattern(const render::Device &device, const render::Settings &settings,
								   const std::string &name) {
	auto renderer = render::Renderer::create(device, settings);
	auto checker = renderer ? renderer->makeTexture(apps::PatternView::checker(), {}) : std::unexpected(renderer.error());
	check(checker.has_value(), name + ": the pattern's texture");
	if (!checker) {
		return std::nullopt;
	}
	apps::PatternState state;
	apps::PatternView view;
	for (int i = 0; i < 300; ++i) {
		state = apps::step(state, {});
		check(renderer->draw(view.scene(state, *checker)).has_value(), name + ": a step drawn");
		// Pictures end as a window shows them, at 10x: every 10 steps, and some steps drawn on fewer frames than
		// the Vulkan renderer has.
		if (i % 10 == 9 || i % 97 == 1) {
			check(renderer->endPicture().has_value(), name + ": a picture ended");
		}
	}
	check(renderer->endPicture().has_value() && renderer->endPicture().has_value(), name + ": pictures with no draws ended");
	auto p = renderer->backend().read();
	check(p.has_value(), name + ": read after steps");
	if (!p) {
		return std::nullopt;
	}
	const std::uint32_t s = settings.scale;
	check(counted(*p, s, 0) == 300, name + ": the last step counted on the main screen, " + std::to_string(counted(*p, s, 0)));
	const std::uint32_t bar = 300 % render::kDsScreen.width;
	check(pixel(*p, (bar + 1) * s, 20 * s) == apps::PatternView::kBar && pixel(*p, (bar + apps::PatternView::kBarWidth + 1) * s, 20 * s) != apps::PatternView::kBar,
		  name + ": the bar where the step puts it");
	if (settings.layout == render::Layout::Both) {
		check(counted(*p, s, render::kDsScreen.height * s) == 300, name + ": the last step counted on the other screen");
	}
	return std::move(*p);
}

std::size_t differing(const Picture &a, const Picture &b) {
	std::size_t count = 0;
	for (std::size_t i = 0; i < a.rgba.size() && i < b.rgba.size(); i += 4) {
		count += !near({a.rgba[i], a.rgba[i + 1], a.rgba[i + 2], a.rgba[i + 3]},
					   {b.rgba[i], b.rgba[i + 1], b.rgba[i + 2], b.rgba[i + 3]}, 2);
	}
	return count;
}

}  // namespace

int main() {
	testLetterbox();
	testSettings();
	testChoice();
	testChecks();
	std::optional<Picture> accurate[2];
	int which = 0;
	for (const auto api : {render::Api::Vulkan, render::Api::OpenGl}) {
		const std::string name = render::nameOf(api);
		auto device = render::Device::create({.api = api, .software = true});
		if (!device) {
			std::fprintf(stderr, "%s: %s\n", name.c_str(), device.error().message.c_str());
			return 1;
		}
		std::printf("device: %s\n", (*device)->name().c_str());
		check((*device)->api() == api && !(*device)->hardware(), name + ": a software device");
		check(!render::Renderer::create(**device, {.scale = 0}) && !render::Renderer::create(**device, {.scale = 9}),
			  name + ": scale 1 to 8");
		for (const auto &[settings, mode] :
			 {std::pair{render::Settings::accurate(), "accurate"}, std::pair{render::Settings::enhanced(), "enhanced"},
			  std::pair{render::Settings{.scale = 2, .layout = render::Layout::Both}, "both screens"}}) {
			testBasics(**device, settings, name + " " + mode);
			auto p = testPattern(**device, settings, name + " " + mode + " pattern");
			if (settings == render::Settings::accurate()) {
				accurate[which] = std::move(p);
			}
		}
		++which;
	}
	if (accurate[0] && accurate[1]) {
		// Edges of the turning triangle may fall to either side; all else is the same.
		const std::size_t differ = differing(*accurate[0], *accurate[1]);
		check(differ < 256, "Vulkan and OpenGL draw the pattern alike: " + std::to_string(differ) + " pixels differ");
	}
	return failures == 0 ? 0 : 1;
}
