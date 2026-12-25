#include "apps/weather_view.h"

#include <algorithm>
#include <cmath>

#include "apps/menu_draw.h"

namespace pt::apps {

namespace {

using Look = WeatherLook;

constexpr float kScreenWide = 256, kScreenTall = 192;

// The kinds' looks, from the game's table in overlay 5 (docs/re/field-weather.md). The slow closing of
// 16's dark, 20's light and 24's and 25's breath are not made (O95).
constexpr std::array<Look, kWeathers> kLooks{{
	{},
	{.layer = WeatherLayer{.art = 5, .share = 4, .frames = 8}},
	{.fog = WeatherFog{3, 0x726F, 0x6B5A, 1}, .fall = WeatherFall{0, {1, 8}, {4, 0}, 1, 1, 1, 20}},
	{.fog = WeatherFog{3, 0x6F6F, 0x6B5A, 1}, .fall = WeatherFall{5, {1, 15}, {10, 0}, 3, 2, 1, 20}},
	{.fog = WeatherFog{3, 0x6F6F, 0x6B5A, 1}, .fall = WeatherFall{5, {1, 15}, {10, 0}, 3, 2, 1, 20},
	 .glow = WeatherGlow::Lightning},
	{.fog = WeatherFog{3, 0x726F, 0x6B5A, 1, 2}, .fall = WeatherFall{3, {1, 24}, {1, 14}, 5, 1, 0, 20}},
	{.fog = WeatherFog{3, 0x6D6F, 0x6318, 2}, .fall = WeatherFall{1, {1, 30}, {6, 3}, 5, 2, 1, 20}},
	{.fog = WeatherFog{3, 0x6B6F, 0x6318, 1},
	 .layer = WeatherLayer{.art = 0, .share = 8, .frames = 8, .scroll = {24, -12}},
	 .fall = WeatherFall{9, {1, 30}, {10, 1}, 4, 2, 3, 48}},
	{.fog = WeatherFog{5, 0x7A0F, 0x7FFF, 2}, .layer = WeatherLayer{.art = 6, .share = 16, .frames = 30, .behind = true}},
	{.fog = WeatherFog{3, 0x6F2F, 0x3A94, 1},
	 .layer = WeatherLayer{.art = 3, .share = 8, .frames = 8, .scroll = {0, -0.25f}, .ground = true},
	 .fall = WeatherFall{6, {1, 12}, {1, 6}, 1, 4, 0, 20}},
	{.fog = WeatherFog{3, 0x6EEF, 0x169A, 1},
	 .layer = WeatherLayer{.art = 1, .share = 8, .frames = 8, .scroll = {12, -6}, .ground = true},
	 .fall = WeatherFall{2, {1, 15}, {8, 1}, 2, 4, 2, 24}},
	{.fog = WeatherFog{3, 0x716F, 0x6B5A, 1}, .fall = WeatherFall{4, {2, 16}, {20, 2}, 2, 4, 2, 20}},
	{.fall = WeatherFall{7, {1, 35}, {4, 15}, 2, 5, 1, 16}},
	{.layer = WeatherLayer{.art = 8, .share = 16, .frames = 8, .behind = true}},
	{.fog = WeatherFog{6, 0x7555, 0x7FFF, 1}, .layer = WeatherLayer{.art = 6, .share = 9, .frames = 30}},
	{.fog = WeatherFog{7, 0x764F, 0, 1}, .layer = WeatherLayer{.art = 6, .share = 9, .frames = 30}},
	{.layer = WeatherLayer{.art = 7, .share = 16, .frames = 30}},
	{.glow = WeatherGlow::Lightning},
	{.fog = WeatherFog{3, 0x716F, 0x6B5A, 2}},
	{.fog = WeatherFog{3, 0x658F, 0x6B5A, 2}},
	{},
	{.fog = WeatherFog{3, 0x6F6F, 0x6318, 2}, .fall = WeatherFall{1, {1, 30}, {6, 3}, 5, 2, 1, 20}},
	{.fall = WeatherFall{2, {1, 15}, {8, 1}, 2, 4, 2, 24}},
	{.fog = WeatherFog{3, 0x692F, 0x7FFF, 1}, .layer = WeatherLayer{.art = 9, .share = 7, .frames = 8, .ground = true}},
	{.fog = WeatherFog{5, 0x6FAF, 0, 1}},
	{.fog = WeatherFog{5, 0x6FAF, 0, 1}},
	{.fog = WeatherFog{3, 0x65EF, 0x1842, 1}},
	{.fog = WeatherFog{2, 0x672F, 0x7B2D, 1}},
	{.fog = WeatherFog{2, 0x672F, 0x0014, 1}},
	{.fog = WeatherFog{2, 0x672F, 0x5000, 1}},
	{.fog = WeatherFog{1, 0x4B6F, 0x0421, 1}},
}};

// The archive's members by row: each sprite's tiles, colors and cells, each layer's colors, tiles and screen.
constexpr std::array<std::array<std::uint32_t, 3>, 10> kSpriteArt{
	{{6, 7, 5}, {20, 21, 19}, {34, 35, 33}, {28, 21, 27}, {24, 25, 23},
	 {13, 7, 12}, {41, 42, 40}, {2, 3, 1}, {16, 17, 15}, {28, 21, 27}}};
constexpr std::array<std::array<std::uint32_t, 3>, 11> kLayerArt{
	{{21, 36, 38}, {37, 36, 38}, {9, 8, 10}, {42, 44, 43}, {30, 29, 31}, {46, 45, 47},
	 {51, 45, 47}, {52, 53, 54}, {49, 48, 50}, {55, 56, 57}, {58, 59, 60}}};

// Each kind's making and moving of a sprite. The sprites stay over the ground but the blizzard's.
using Make = WeatherSprite (*)(WeatherShow &);
using Move = void (*)(WeatherSprite &, const WeatherShow &);

std::uint32_t draw(WeatherShow &show, std::uint32_t below) { return show.rng.next() % below; }
float f(std::uint32_t v) { return static_cast<float>(v); }

WeatherSprite drop(WeatherShow &show) {
	const std::uint32_t r = draw(show, 65536), k = r % 3;
	WeatherSprite out;
	const float size = f(k + 1), more = k == 2 ? 1 : 0;
	out.dx = -10 * (size + more) - f(r % 7);
	out.dy = 20 * (size + more) + 2 * f(r % 20);
	out.x = f(r % 270 + 15 * k);
	out.y = -96;
	out.picture = static_cast<std::uint8_t>(k);
	out.splashes = draw(show, 10) < 3;
	// It lands anywhere down the screen, not at once: enough frames to cross to its place.
	out.life = static_cast<std::uint16_t>(1 + (96 + draw(show, 192)) / static_cast<std::uint32_t>(out.dy));
	return out;
}
WeatherSprite heavyDrop(WeatherShow &show) {
	constexpr std::array<std::uint8_t, 5> kGusts{1, 1, 2, 1, 3};
	const std::uint32_t r = draw(show, 65536), k = r % 3;
	const float speed = 48 * f(k + 1) * f(kGusts[show.frame / 60 % kGusts.size()]);
	WeatherSprite out;
	out.dx = -speed;
	out.dy = speed;
	out.x = f(r % 512);
	out.y = -80 + f(r % 48);
	out.picture = static_cast<std::uint8_t>(k);
	out.splashes = draw(show, 2) == 0;
	out.life = static_cast<std::uint16_t>(1 + (80 + draw(show, 192)) / static_cast<std::uint32_t>(speed));
	return out;
}
WeatherSprite lightFlake(WeatherShow &show) {
	WeatherSprite out;
	out.x = -32 + f(draw(show, 414));
	out.y = -8 - f(draw(show, 20));
	out.dy = draw(show, 2) == 0 ? 1 : 0.5f;
	out.dx = draw(show, 2) == 0 ? 0.2f : -0.2f;
	out.picture = static_cast<std::uint8_t>(draw(show, 4));
	out.life = 500;
	return out;
}
WeatherSprite flake(WeatherShow &show) {
	WeatherSprite out;
	out.life = static_cast<std::uint16_t>(4 + draw(show, 42));
	const std::uint32_t k = static_cast<std::uint32_t>(out.life - 4) / 15;
	out.dx = -f(k + 1);
	out.dy = 2 * f(k + 1);
	out.x = f(draw(show, 420) + 20 * k) - 20;
	out.y = -8;
	out.picture = static_cast<std::uint8_t>(k);
	out.life = static_cast<std::uint16_t>(out.life * 2);
	return out;
}
WeatherSprite blizzardFlake(WeatherShow &show) {
	constexpr std::array<std::array<std::int8_t, 2>, 4> kSpells{{{-4, 2}, {-6, 4}, {-8, 2}, {-10, 4}}};
	const std::uint32_t k = draw(show, 4);
	const float size = k == 3 ? 5 : f(k + 1);
	const auto &spell = kSpells[show.made / 512 % kSpells.size()];
	WeatherSprite out;
	out.dx = spell[0] * size;
	out.dy = spell[1] * size;
	out.x = 256 + f(draw(show, 24));
	out.y = -32 + f(draw(show, 168));
	out.picture = static_cast<std::uint8_t>(k);
	out.life = static_cast<std::uint16_t>(18 + draw(show, 6));
	return out;
}
WeatherSprite ash(WeatherShow &show) {
	WeatherSprite out = lightFlake(show);
	out.dx = 0;
	out.dy = 1;
	return out;
}
WeatherSprite sand(WeatherShow &show) {
	WeatherSprite out;
	out.life = static_cast<std::uint16_t>(15 + draw(show, 20));
	const std::uint32_t k = 2 - std::min<std::uint32_t>((out.life - 15u) / 7, 2);
	out.dx = -6 * f(k + 1);
	out.dy = 2 * f(k + 1);
	out.x = 262 + f(draw(show, 24));
	out.y = -64 + f(draw(show, 192));
	out.picture = static_cast<std::uint8_t>(k);
	return out;
}
WeatherSprite glitter(WeatherShow &show) {
	WeatherSprite out;
	out.x = f(draw(show, 256));
	out.y = f(draw(show, 192));
	out.life = static_cast<std::uint16_t>(7 + draw(show, 5));
	return out;
}
WeatherSprite mote(WeatherShow &show) {
	WeatherSprite out;
	out.x = f(draw(show, 256));
	out.y = 96 + f(draw(show, 110));
	out.life = 90;
	return out;
}

void fly(WeatherSprite &s, const WeatherShow &) {
	s.x += s.dx;
	s.y += s.dy;
}
void gather(WeatherSprite &s, const WeatherShow &show) {  // speeds up on its way across
	fly(s, show);
	constexpr std::uint16_t kEvery = 5;
	if (s.age % kEvery == 0) {
		s.dx *= 1.0f + 1.0f / (1.0f + f(s.age) / kEvery);
	}
}
void rise(WeatherSprite &s, const WeatherShow &) {
	s.dy = std::max(s.dy - 0.03f, -3.0f);
	s.y += s.dy;
	s.x += s.age / 4 % 2 == 0 ? 0.5f : -0.5f;
}

struct Sprites {
	Make make = nullptr;
	Move move = fly;
	std::uint8_t each = 1;  // sprites a making's number stands for
	bool ground = true;
};
constexpr std::array<Sprites, kWeathers> kSprites = [] {
	std::array<Sprites, kWeathers> out{};
	out[2] = {drop};
	out[3] = out[4] = {heavyDrop};
	out[5] = {lightFlake};
	out[6] = out[21] = {flake};
	out[7] = {blizzardFlake, gather, 4, false};
	out[9] = {ash};
	out[10] = out[22] = {sand, gather};
	out[11] = {glitter};
	out[12] = {mote, rise};
	return out;
}();
constexpr std::uint8_t kSplash = 3;  // the picture
constexpr std::uint16_t kSplashFrames = 5;

void make(WeatherShow &show, std::uint32_t number) {
	const Sprites &kind = kSprites.at(show.shown);
	for (std::uint32_t i = 0; i < number * kind.each && show.sprites.size() < kMostWeatherSprites; ++i) {
		show.sprites.push_back(kind.make(show));
	}
	++show.made;
}

void moveSprites(WeatherShow &show) {
	const Sprites &kind = kSprites.at(show.shown);
	for (WeatherSprite &s : show.sprites) {
		++s.age;
		if (s.age < s.life) {
			kind.move(s, show);
		} else if (s.splashes && s.age == s.life) {
			s.picture = kSplash;
		}
		constexpr float kLeft = -64, kWide = 384, kTop = -100, kBottom = 256;
		s.x = s.x < kLeft ? s.x + kWide : s.x >= kLeft + kWide ? s.x - kWide : s.x;
		if (s.y > kBottom || s.y < kTop) {
			s.life = 0;
			s.splashes = false;
		}
	}
	std::erase_if(show.sprites, [](const WeatherSprite &s) {
		return s.age >= s.life + (s.splashes ? kSplashFrames : 0);
	});
}

// The makings: thicker each time while coming, thinner while going.
void stepMakings(WeatherShow &show, const WeatherFall &fall) {
	if (show.wait > 0) {
		--show.wait;
		return;
	}
	if (show.pace.number == 0) {
		return;
	}
	make(show, show.pace.number);
	const bool turn = show.made % fall.makings == 0;
	if (show.going) {
		show.pace.gap = static_cast<std::uint8_t>(std::min(show.pace.gap + fall.gapStep, int{fall.first.gap}));
		const int less = std::max<int>(fall.numberStep, 1);
		if (turn) {
			show.pace.number = static_cast<std::uint8_t>(std::max(show.pace.number - less, 0));
		}
	} else {
		show.pace.gap = static_cast<std::uint8_t>(std::max(show.pace.gap - fall.gapStep, int{fall.full.gap}));
		if (turn) {
			show.pace.number = static_cast<std::uint8_t>(std::min(show.pace.number + fall.numberStep, int{fall.full.number}));
		}
	}
	show.wait = show.pace.gap;
}

void strike(WeatherShow &show) {
	constexpr std::int32_t kLeast = 200, kSpread = 480, kSlowFall = 36, kFastFall = 200;
	constexpr std::uint32_t kKinds = 3;  // two of them slow
	WeatherFlash &flash = show.flash;
	flash.rise = kLeast + static_cast<std::int32_t>(draw(show, kSpread));
	flash.rising = kFlashRise;
	flash.fall = draw(show, kKinds) < kKinds - 1 ? kSlowFall : kFastFall;
	flash.wait = flash.fall == kFastFall ? draw(show, 15)
										 : static_cast<std::uint32_t>(flash.rise) / 2 + draw(show, 120);
}

void stepFlash(WeatherShow &show) {
	WeatherFlash &flash = show.flash;
	if (flash.rising > 0) {
		--flash.rising;
		flash.strength += flash.rise;
	} else if (flash.strength > 0) {
		flash.strength = std::max(flash.strength - flash.fall, 0);
	} else if (flash.wait > 0) {
		--flash.wait;
	} else if (!show.going) {
		strike(show);
	}
}

void start(WeatherShow &show, std::uint16_t word) {
	show.shown = word;
	show.going = false;
	show.level = kNoFog;
	show.layer = 0;
	show.frame = show.wait = show.made = 0;
	show.loading = 0;
	show.sprites.clear();
	show.flash = {};
	show.pace = weatherLook(word).fall ? weatherLook(word).fall->first : WeatherPace{};
}

bool over(const WeatherShow &show) {
	const Look &look = weatherLook(show.shown);
	return (!look.fog || show.level >= kNoFog) && show.layer <= 0 && show.sprites.empty() &&
		   show.flash.strength <= 0 && show.flash.rising == 0;
}

}  // namespace

const WeatherLook &weatherLook(std::uint16_t weather) {
	static constexpr Look kNothing{};
	return weather < kLooks.size() ? kLooks[weather] : kNothing;
}

render::Fog fogOf(const WeatherFog &fog, std::int32_t level) {
	constexpr std::int32_t kRise = 4;
	render::Fog out{.offset = fog.offset, .slope = fog.slope, .color = rgbaOf15(fog.color)};
	for (std::size_t i = 0; i < out.density.size(); ++i) {
		out.density[i] = static_cast<std::uint8_t>(std::max(kRise * (static_cast<std::int32_t>(i) - level / kRise), 0));
	}
	return out;
}

void begin(WeatherShow &show, std::uint16_t word) {
	show.wanted = word;
	start(show, word < kWeathers ? word : std::uint16_t{0});
	const Look &look = weatherLook(show.shown);
	show.level = look.fog ? 0 : kNoFog;
	show.layer = look.layer ? 1 : 0;
	if (look.fall) {
		show.pace = look.fall->full;
		// Spread out, by running them ahead.
		constexpr int kAhead = 64;
		for (int i = 0; i < kAhead; ++i) {
			stepMakings(show, *look.fall);
			moveSprites(show);
		}
	}
}

void moveGround(WeatherShow &show, std::array<float, 2> ground) {
	const Look &look = weatherLook(show.shown);
	if (look.layer && look.layer->ground) {
		show.scrolled[0] -= ground[0];
		show.scrolled[1] -= ground[1];
	}
	if (kSprites.at(show.shown).ground) {
		for (WeatherSprite &s : show.sprites) {
			s.x += ground[0];
			s.y += ground[1];
		}
	}
}

void step(WeatherShow &show, std::uint16_t word) {
	show.wanted = word < kWeathers ? word : std::uint16_t{0};
	if (show.wanted != show.shown) {
		show.going = true;
		if (over(show)) {
			start(show, show.wanted);
			show.loading = show.wanted != 0 ? kWeatherLoadSteps : std::uint8_t{0};
		}
	}
	if (show.loading > 0) {
		--show.loading;
		return;
	}
	++show.frame;
	const Look &look = weatherLook(show.shown);
	if (look.fog && show.frame % (show.going ? look.fog->out : look.fog->every) == 0) {
		show.level = std::clamp(show.level + (show.going ? 1 : -1), 0, kNoFog);
	}
	if (look.layer) {
		const float part = 1.0f / look.layer->frames;
		show.layer = std::clamp(show.layer + (show.going ? -part : part), 0.0f, 1.0f);
		for (std::size_t k = 0; k < show.scrolled.size(); ++k) {
			show.scrolled[k] += look.layer->scroll[k];
		}
	}
	if (look.glow == WeatherGlow::Lightning) {
		stepFlash(show);
	}
	if (look.fall) {
		stepMakings(show, *look.fall);
		moveSprites(show);
	}
}

rom::Result<std::unique_ptr<WeatherView>> WeatherView::create(const fs::Tree &tree) {
	auto archive = tree.archive(kWeatherArchive);
	if (!archive) {
		return std::unexpected(rom::Error{std::string("the weather's art: ") + archive.error().message});
	}
	return std::make_unique<WeatherView>(Made{}, tree);
}

rom::Result<WeatherView::Sheet> WeatherView::read(std::uint32_t tiles, std::uint32_t colors) const {
	auto tileFile = tree_.member(kWeatherArchive, tiles);
	auto made = tileFile ? formats::g2d::readTiles(*tileFile) : std::unexpected(tileFile.error());
	auto colorFile = made ? tree_.member(kWeatherArchive, colors) : std::unexpected(made.error());
	auto palettes = colorFile ? formats::g2d::readPalettes(*colorFile) : std::unexpected(colorFile.error());
	if (!palettes) {
		return std::unexpected(rom::Error{"the weather's art: " + palettes.error().message});
	}
	return Sheet{std::move(*made), std::move(*palettes), std::nullopt, std::nullopt};
}

rom::Result<const WeatherView::Sheet *> WeatherView::sprites(std::uint8_t art) {
	std::optional<Sheet> &kept = sprites_.at(art);
	if (!kept) {
		const auto [tiles, colors, cells] = kSpriteArt.at(art);
		auto sheet = read(tiles, colors);
		auto file = sheet ? tree_.member(kWeatherArchive, cells) : std::unexpected(sheet.error());
		auto shapes = file ? formats::g2d::readCells(*file) : std::unexpected(file.error());
		if (!shapes) {
			return std::unexpected(rom::Error{"the weather's sprites: " + shapes.error().message});
		}
		sheet->cells = std::move(*shapes);
		kept = std::move(*sheet);
	}
	return &*kept;
}

rom::Result<const render::Picture *> WeatherView::layer(std::uint8_t art) {
	std::optional<render::Picture> &kept = layers_.at(art);
	if (!kept) {
		const auto [colors, tiles, map] = kLayerArt.at(art);
		auto sheet = read(tiles, colors);
		auto file = sheet ? tree_.member(kWeatherArchive, map) : std::unexpected(sheet.error());
		auto screen = file ? formats::g2d::readScreen(*file) : std::unexpected(file.error());
		if (!screen) {
			return std::unexpected(rom::Error{"the weather's layer: " + screen.error().message});
		}
		constexpr std::uint32_t kSide = 256;
		render::Picture whole{{kSide, kSide}, std::vector<std::uint8_t>(std::size_t{kSide} * kSide * render::kRgbaBytes)};
		drawLayer(whole, *screen, sheet->tiles, sheet->colors.colors);
		kept = std::move(whole);
	}
	return &*kept;
}

namespace {

// `share` of the color over the pixel, whose alpha is what it covers of the field already.
void mix(std::uint8_t *pixel, const std::array<std::uint8_t, 4> &color, float share) {
	const float under = static_cast<float>(pixel[render::kAlpha]) / render::kOpaque * (1 - share), alpha = under + share;
	if (alpha <= 0) {
		return;
	}
	for (std::size_t c = 0; c < render::kColorChannels; ++c) {
		const float mixed = static_cast<float>(pixel[c]) * under + static_cast<float>(color[c]) * share;
		pixel[c] = static_cast<std::uint8_t>(mixed / alpha);
	}
	pixel[render::kAlpha] = static_cast<std::uint8_t>(alpha * render::kOpaque);
}

}  // namespace

std::optional<render::Fog> WeatherView::fog() const {
	const WeatherLook &look = weatherLook(show_.shown);
	return look.fog && show_.level < kNoFog ? std::optional(fogOf(*look.fog, show_.level)) : std::nullopt;
}

rom::Result<void> WeatherView::makeBehind(render::Renderer &renderer) {
	constexpr float kSixteenths = 16;
	const WeatherLook &look = weatherLook(show_.shown);
	const bool wanted = look.layer && look.layer->behind && show_.layer > 0;
	std::array<std::uint8_t, 2> now{};
	if (wanted) {
		now = {look.layer->art, static_cast<std::uint8_t>(show_.layer * kSixteenths)};
	}
	if (wanted == (behind_ != nullptr) && now == behindMade_) {
		return {};
	}
	if (behind_) {
		leaving_.push_back(std::move(behind_));
	}
	behindMade_ = now;
	if (!wanted) {
		return {};
	}
	auto whole = layer(look.layer->art);
	if (!whole) {
		return std::unexpected(whole.error());
	}
	render::Picture out{render::kDsScreen, {}};
	const std::size_t row = std::size_t{(*whole)->extent.width} * render::kRgbaBytes;
	const auto from = (*whole)->rgba.begin();
	out.rgba.assign(from, from + static_cast<std::ptrdiff_t>(row * render::kDsScreen.height));
	for (std::size_t i = 0; i < out.rgba.size(); ++i) {
		out.rgba[i] = i % render::kRgbaBytes == render::kAlpha
						  ? render::kOpaque
						  : static_cast<std::uint8_t>(out.rgba[i] * now[1] / static_cast<std::uint32_t>(kSixteenths));
	}
	auto texture = renderer.makeTexture(out, {render::Filter::Nearest, true});
	if (!texture) {
		return std::unexpected(rom::Error{"the weather behind the zone: " + texture.error().message});
	}
	behind_ = std::make_shared<const render::Texture>(std::move(*texture));
	return {};
}

std::optional<PlayDrawing::Overlay> WeatherView::light() const {
	return light_ ? std::optional(PlayDrawing::Overlay{{0, 0}, {kScreenWide, kScreenTall}, light_.get(), render::Blend::Add})
				  : std::nullopt;
}

rom::Result<void> WeatherView::makeLight(render::Renderer &renderer) {
	constexpr std::int32_t kSixteenths = 16, kHundredths = 100;
	const auto now = static_cast<std::uint8_t>(std::min(show_.flash.strength / kHundredths, kSixteenths));
	if (now == lightMade_) {
		return {};
	}
	lightMade_ = now;
	if (light_) {
		leaving_.push_back(std::move(light_));
	}
	if (now == 0) {
		return {};
	}
	auto whole = layer(kLightningArt);
	if (!whole) {
		return std::unexpected(whole.error());
	}
	const std::size_t bytes = std::size_t{render::kDsScreen.width} * render::kDsScreen.height * render::kRgbaBytes;
	const auto from = (*whole)->rgba.begin();
	render::Picture out{render::kDsScreen, {from, from + static_cast<std::ptrdiff_t>(bytes)}};
	for (std::size_t i = render::kAlpha; i < out.rgba.size(); i += render::kRgbaBytes) {
		out.rgba[i] = static_cast<std::uint8_t>(out.rgba[i] * now / kSixteenths);
	}
	auto texture = renderer.makeTexture(out, {render::Filter::Nearest, true});
	if (!texture) {
		return std::unexpected(rom::Error{"the lightning: " + texture.error().message});
	}
	light_ = std::make_shared<const render::Texture>(std::move(*texture));
	return {};
}

rom::Result<std::optional<PlayDrawing::Overlay>> WeatherView::overlay(render::Renderer &renderer, std::uint16_t word,
																	  std::uint64_t frame,
																	  const assets::FieldCamera &camera,
																	  std::array<float, 3> focus) {
	constexpr float kJump = 128;  // units, eight tiles: no step or ride moves so far in a picture
	if (!focus_ || std::max(std::fabs((*focus_)[0] - focus[0]), std::fabs((*focus_)[2] - focus[2])) > kJump) {
		begin(show_, word);
		focus_ = focus;
		frame_ = frame;
	}
	// A unit of the ground is a pixel at the focus in the outdoors' setting, and as high as the camera looks down.
	const float distance = std::hypot(camera.offset[1], camera.offset[2]);
	const float pixels = kScreenTall / 2 * camera.cos / (camera.sin * distance);
	const std::array<float, 2> ground{((*focus_)[0] - focus[0]) * pixels,
									  ((*focus_)[2] - focus[2]) * pixels * camera.offset[1] / distance};
	if (frame > frame_) {
		moveGround(show_, ground);
	}
	constexpr std::uint64_t kMostSteps = 4;
	const std::uint64_t now = frame / kWeatherStepFrames, before = frame_ / kWeatherStepFrames;
	for (std::uint64_t steps = std::min(now > before ? now - before : 0, kMostSteps); steps > 0; --steps) {
		step(show_, word);
	}
	if (frame != frame_) {
		focus_ = focus;
		frame_ = frame;
	}
	const WeatherLook &look = weatherLook(show_.shown);
	if (auto made = makeBehind(renderer); !made) {
		return std::unexpected(made.error());
	}
	if (auto made = makeLight(renderer); !made) {
		return std::unexpected(made.error());
	}
	const bool layered = look.layer && !look.layer->behind && show_.layer > 0;
	if (!layered && show_.sprites.empty()) {
		return std::nullopt;
	}
	constexpr std::uint32_t kWide = render::kDsScreen.width, kTall = render::kDsScreen.height;
	render::Picture out{render::kDsScreen, std::vector<std::uint8_t>(std::size_t{kWide} * kTall * render::kRgbaBytes)};
	if (layered) {
		auto whole = layer(look.layer->art);
		if (!whole) {
			return std::unexpected(whole.error());
		}
		constexpr float kSixteenths = 16;
		const float share = show_.layer * look.layer->share / kSixteenths;
		const std::uint32_t side = (*whole)->extent.width;
		const auto left = static_cast<std::int64_t>(std::floor(show_.scrolled[0]));
		const auto top = static_cast<std::int64_t>(std::floor(show_.scrolled[1]));
		for (std::uint32_t y = 0; y < kTall; ++y) {
			for (std::uint32_t x = 0; x < kWide; ++x) {
				const std::size_t row = static_cast<std::size_t>(y + top) % side, column = static_cast<std::size_t>(x + left) % side;
				const std::size_t from = row * side + column;
				const std::uint8_t *p = &(*whole)->rgba[from * render::kRgbaBytes];
				if (p[render::kAlpha] != 0) {
					mix(&out.rgba[(std::size_t{y} * kWide + x) * render::kRgbaBytes], {p[0], p[1], p[2], p[3]}, share);
				}
			}
		}
	}
	if (look.fall && !show_.sprites.empty()) {
		auto sheet = sprites(look.fall->art);
		if (!sheet) {
			return std::unexpected(sheet.error());
		}
		const std::size_t cells = (*sheet)->cells->cells.size();
		for (const WeatherSprite &s : show_.sprites) {
			if (cells > 0) {
				drawCellAt(out, *(*sheet)->cells, std::min<std::size_t>(s.picture, cells - 1), (*sheet)->tiles,
						   (*sheet)->colors, static_cast<std::int32_t>(s.x), static_cast<std::int32_t>(s.y));
			}
		}
	}
	auto texture = renderer.makeTexture(out, {render::Filter::Nearest, true});
	if (!texture) {
		return std::unexpected(rom::Error{"the weather: " + texture.error().message});
	}
	if (texture_) {
		leaving_.push_back(std::move(texture_));
	}
	texture_ = std::make_shared<const render::Texture>(std::move(*texture));
	return PlayDrawing::Overlay{{0, 0}, {kScreenWide, kScreenTall}, texture_.get()};
}

}  // namespace pt::apps
