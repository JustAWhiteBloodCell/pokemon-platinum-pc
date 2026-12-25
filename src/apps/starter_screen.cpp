#include "apps/starter_screen.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>

#include "apps/menu_draw.h"
#include "script/state.h"

namespace pt::apps {

namespace {

using rom::Error;
template <typename T> using Result = rom::Result<T>;

// The timeline in the game's ticks (starter-screen.md, Timeline).
constexpr std::uint32_t kFirstTick = 23;     // the screen's first tick, a DS frame from 180
constexpr std::uint32_t kFadeSteps = 6;      // in and out
constexpr std::uint32_t kOpeningTicks = 9;   // the fade in from the third
constexpr std::uint32_t kWaitTicks = 38;     // the case shut
constexpr std::uint32_t kCaseTicks = 41;     // its opening's frames
constexpr std::uint32_t kCameraSteps = 7;    // then as many still
constexpr std::uint32_t kZoomTicks = 10;     // the cry at 6, the question at 7
constexpr std::uint32_t kZoomBackTicks = 4;
constexpr std::uint32_t kClosingTicks = 9;   // the fade out from the third
constexpr std::uint8_t kBallFrames = 73;     // the balls' animations
constexpr std::uint16_t kHandStep = 0x800;   // a bob in 32 ticks

// Black over the screen after `done` of the fade's steps, as fadeLevel steps it.
std::uint8_t faded(std::uint32_t done, bool in) {
	if (done >= kFadeSteps) {
		return in ? 0 : 16;
	}
	const std::uint32_t share = done * (4096 / kFadeSteps);
	return static_cast<std::uint8_t>((in ? 4096 - share : share) >> 8);
}

void show(StarterScreen &s, std::uint16_t message) {
	s.message = message;
	s.page = 0;
}

// The message's last page is shown and it does not wait for A, or A was pressed on it: true when it is done.
bool turnPage(StarterScreen &s, bool confirm, const StarterText &text) {
	const std::uint16_t m = s.message.value_or(0);
	const std::uint16_t pages = m < text.pages.size() ? text.pages[m] : 1;
	const bool waits = m < text.waitsAtEnd.size() && text.waitsAtEnd[m];
	if (s.page + 1 < pages) {
		if (confirm) {
			++s.page;
			s.sounds.push_back(kStarterMoveSound);
		}
		return false;
	}
	if (!waits) {
		return true;
	}
	if (confirm) {
		s.sounds.push_back(kStarterMoveSound);
	}
	return confirm;
}

void enter(StarterScreen &s, StarterStage stage) {
	s.stage = stage;
	s.ticks = 0;
}

StarterText textOf(const std::vector<formats::Message> &messages) {
	StarterText out;
	for (std::size_t m = 0; m < out.pages.size() && m < messages.size(); ++m) {
		out.pages[m] = pagesOf(messages[m]);
	}
	// Entry 0 waits for A at its end; entry 7 leaves the choice open; the questions wait for the YES/NO.
	out.waitsAtEnd[kStarterIntro] = true;
	return out;
}

}  // namespace

Result<StarterText> readStarterText(const fs::Tree &tree) {
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	auto banks = font ? tree.archive("msgdata/pl_msg.narc") : std::unexpected(font.error());
	auto file = banks ? banks->member(kStarterBank) : std::unexpected(banks.error());
	auto messages = file ? formats::readBank(*file, font->glyphs.size()) : std::unexpected(file.error());
	if (!messages) {
		return std::unexpected(Error{"the starter screen's text: " + messages.error().message});
	}
	return textOf(*messages);
}

void stepStarter(StarterScreen &s, input::Actions pressed, const StarterText &text) {
	s.sounds.clear();
	s.cry.reset();
	s.kept |= pressed;
	const std::uint32_t frame = s.frame++;
	if (s.stage == StarterStage::Done || frame < kFirstTick || (frame - kFirstTick) % 2 != 0) {
		return;
	}
	const input::Actions keys = std::exchange(s.kept, {});
	const std::uint32_t t = s.ticks++;
	if (s.stage >= StarterStage::Choose) {
		s.ballFrame = static_cast<std::uint8_t>((s.ballFrame + 1) % kBallFrames);
		s.hand = static_cast<std::uint16_t>(s.hand + kHandStep);
	}
	switch (s.stage) {
	case StarterStage::Opening:
		if (t >= 2 && t < 2 + kFadeSteps) {
			s.fade = faded(t - 1, true);
		}
		if (t + 1 == kOpeningTicks) {
			enter(s, StarterStage::Wait);
		}
		break;
	case StarterStage::Wait:
		if (t + 1 == kWaitTicks) {
			enter(s, StarterStage::Case);
		}
		break;
	case StarterStage::Case:
		if (t == 0) {
			s.sounds.push_back(kCaseOpenSound);
		}
		s.caseFrame = static_cast<std::uint8_t>(t);
		if (t + 1 == kCaseTicks) {
			enter(s, StarterStage::Camera);
		}
		break;
	case StarterStage::Camera:
		s.camera = static_cast<std::uint8_t>(std::min(t, kCameraSteps));
		if (t == 2 * kCameraSteps) {
			enter(s, StarterStage::Intro);
		}
		break;
	case StarterStage::Intro:
		if (t == 0) {
			show(s, kStarterIntro);
			break;
		}
		if (turnPage(s, input::has(keys, input::Action::Confirm), text)) {
			if (s.message == kStarterIntro) {
				show(s, kStarterChoose);
			} else {
				enter(s, StarterStage::Choose);
			}
		}
		break;
	case StarterStage::Choose:
		if (input::has(keys, input::Action::Left) && s.cursor > 0) {
			--s.cursor;
			s.ballFrame = 0;
			s.sounds.push_back(kStarterMoveSound);
		} else if (input::has(keys, input::Action::Right) && s.cursor < 2) {
			++s.cursor;
			s.ballFrame = 0;
			s.sounds.push_back(kStarterMoveSound);
		} else if (input::has(keys, input::Action::Confirm)) {
			s.sounds.push_back(kStarterMoveSound);
			enter(s, StarterStage::Zoom);
		}
		break;
	case StarterStage::Zoom:
		if (t == 6) {
			s.cry = script::kStarters[s.cursor];
		} else if (t == 7) {
			show(s, static_cast<std::uint16_t>(kStarterAsk + s.cursor));
		} else if (t == kZoomTicks) {
			s.yesNo = true;
			s.yesNoCursor = 0;
			enter(s, StarterStage::Ask);
		}
		break;
	case StarterStage::Ask:
		if (input::has(keys, input::Action::Up) && s.yesNoCursor != 0) {
			s.yesNoCursor = 0;
			s.sounds.push_back(kStarterMoveSound);
		} else if (input::has(keys, input::Action::Down) && s.yesNoCursor == 0) {
			s.yesNoCursor = 1;
			s.sounds.push_back(kStarterMoveSound);
		} else if (input::has(keys, input::Action::Confirm) || input::has(keys, input::Action::Cancel)) {
			s.sounds.push_back(kStarterMoveSound);
			const bool yes = input::has(keys, input::Action::Confirm) && s.yesNoCursor == 0;
			s.yesNo = false;
			if (yes) {
				enter(s, StarterStage::Closing);
			} else {
				show(s, kStarterChoose);
				enter(s, StarterStage::ZoomBack);
			}
		}
		break;
	case StarterStage::ZoomBack:
		if (t + 1 == kZoomBackTicks) {
			enter(s, StarterStage::Choose);
		}
		break;
	case StarterStage::Closing:
		if (t >= 2 && t < 2 + kFadeSteps) {
			s.fade = faded(t - 1, false);
		}
		if (t + 1 == kClosingTicks) {
			enter(s, StarterStage::Done);
		}
		break;
	case StarterStage::Done:
		break;
	}
}

assets::FieldCamera starterCamera(const StarterScreen &screen, std::array<float, 3> &target) {
	// From pitch 0xEAAB, distance 300 and target z 0 to 0xDC72, 200 and 36 in seven even steps (starter-screen.md).
	const float k = static_cast<float>(std::min<std::uint32_t>(screen.camera, kCameraSteps)) / kCameraSteps;
	const float pitch = (static_cast<float>(0xEAAB) + (static_cast<float>(0xDC72) - static_cast<float>(0xEAAB)) * k - 65536) *
						2 * std::numbers::pi_v<float> / 65536;
	const float distance = 300 + (200 - 300) * k;
	target = {0, 0, 36 * k};
	const float half = static_cast<float>(0xFA4) * 2 * std::numbers::pi_v<float> / 65536;
	assets::FieldCamera camera;
	camera.offset = {0, -std::sin(pitch) * distance, std::cos(pitch) * distance};
	camera.sin = std::sin(half);
	camera.cos = std::cos(half);
	camera.near = 16;
	camera.far = 1024;
	return camera;
}

namespace {

// ev_pokeselect.narc's members (starter-screen.md, Files).
constexpr const char *kArchive = "graphic/ev_pokeselect.narc";
constexpr std::uint32_t kCaseOpening = 0, kCaseShut = 1, kCaseOpen = 8, kSurface = 9;
constexpr std::array<std::uint32_t, 3> kBalls{3, 5, 7}, kBallAnimations{2, 4, 6};
constexpr std::array<std::array<float, 3>, 3> kBallsAt{{{-44, -4, 32}, {0, -4, 62}, {38, -4, 26}}};
constexpr std::uint16_t kBackdrop = 0x08C3;
constexpr std::uint32_t kHandTiles = 10, kHandColors = 11, kHandCells = 12;

}  // namespace

Result<std::unique_ptr<StarterDrawing>> StarterDrawing::create(render::Renderer &renderer, const fs::Tree &tree,
															   cache::Store *store) {
	auto out = std::make_unique<StarterDrawing>(Made{}, renderer);
	const auto load = [&](std::uint32_t model, std::optional<std::uint32_t> animation, std::array<float, 3> at,
						  std::array<float, 3> scale, bool turned) -> Result<Model> {
		auto scene = assets::loadPosedModel(tree, store, kArchive, model, animation);
		if (!scene) {
			return std::unexpected(Error{std::string("the starter screen's ") + kArchive + ": " + scene.error().message});
		}
		return out->upload(*scene, at, scale, turned);
	};
	auto shut = load(kCaseShut, kCaseOpening, {0, 0, 0}, {1, 1, 1}, false);
	auto open = shut ? load(kCaseOpen, std::nullopt, {0, 0, 0}, {1, 1, 1}, false) : std::unexpected(shut.error());
	auto surface = open ? load(kSurface, std::nullopt, {0, -28, 40}, {3.5f, 1, 3.5f}, true) : std::unexpected(open.error());
	if (!surface) {
		return std::unexpected(surface.error());
	}
	out->shut_ = std::move(*shut);
	out->open_ = std::move(*open);
	out->surface_ = std::move(*surface);
	for (std::size_t i = 0; i < 3; ++i) {
		auto ball = load(kBalls[i], kBallAnimations[i], kBallsAt[i], {1, 1, 1}, false);
		if (!ball) {
			return std::unexpected(ball.error());
		}
		out->balls_[i] = std::move(*ball);
	}
	auto archive = tree.archive(kArchive);
	auto handTiles = archive ? archive->member(kHandTiles) : std::unexpected(archive.error());
	auto tiles = handTiles ? formats::g2d::readTiles(*handTiles) : std::unexpected(Error{handTiles.error().message});
	auto handColors = tiles ? archive->member(kHandColors) : std::unexpected(Error{tiles.error().message});
	auto colors = handColors ? formats::g2d::readPalettes(*handColors) : std::unexpected(Error{handColors.error().message});
	auto handCells = colors ? archive->member(kHandCells) : std::unexpected(Error{colors.error().message});
	auto cells = handCells ? formats::g2d::readCells(*handCells) : std::unexpected(Error{handCells.error().message});
	if (!cells || cells->cells.empty()) {
		return std::unexpected(Error{"the starter screen's hand: " + (cells ? std::string("no cell") : cells.error().message)});
	}
	out->handTiles_ = std::move(*tiles);
	out->handColors_ = std::move(*colors);
	out->handCells_ = std::move(*cells);
	// The overlay's quad, placed each picture.
	const auto quad = static_cast<std::uint32_t>(out->vertices_.size());
	out->vertices_.resize(out->vertices_.size() + 4);
	for (const std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) {
		out->indices_.push_back(quad + i);
	}

	auto fonts = tree.archive("graphic/pl_font.narc");
	auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	auto art = font ? readMessageArt(tree) : std::unexpected(font.error());
	auto menu = art ? readMenuArt(tree) : std::unexpected(art.error());
	auto banks = menu ? tree.archive("msgdata/pl_msg.narc") : std::unexpected(menu.error());
	auto bankFile = banks ? banks->member(kStarterBank) : std::unexpected(banks.error());
	auto bank = bankFile ? formats::readBank(*bankFile, font->glyphs.size()) : std::unexpected(bankFile.error());
	auto yesNoFile = bank ? banks->member(kYesNoBank) : std::unexpected(bank.error());
	auto yesNo = yesNoFile ? formats::readBank(*yesNoFile, font->glyphs.size()) : std::unexpected(yesNoFile.error());
	if (!yesNo) {
		return std::unexpected(Error{"the starter screen's text: " + yesNo.error().message});
	}
	if (bank->size() < out->text_.pages.size() || yesNo->size() <= kNoEntry) {
		return std::unexpected(Error{"the starter screen's text: bank " + std::to_string(kStarterBank) + " or " +
									 std::to_string(kYesNoBank) + " has too few entries"});
	}
	out->font_ = std::move(*font);
	out->art_ = std::move(*art);
	out->menu_ = std::move(*menu);
	out->yes_ = characters((*yesNo)[kYesEntry]);
	out->no_ = characters((*yesNo)[kNoEntry]);
	out->messages_ = std::move(*bank);
	out->text_ = textOf(out->messages_);
	return out;
}

Result<StarterDrawing::Model> StarterDrawing::upload(const assets::ZoneScene &scene, std::array<float, 3> at,
													 std::array<float, 3> scale, bool turned) {
	Model model;
	std::vector<std::shared_ptr<const render::Texture>> textures;
	for (const assets::ZoneImage &picture : scene.images) {
		auto texture = renderer_.makeTexture({{picture.image.width, picture.image.height}, picture.image.rgba},
											 {render::Filter::Nearest, picture.clampS && picture.clampT});
		if (!texture) {
			return std::unexpected(Error{texture.error().message});
		}
		textures.push_back(std::make_shared<const render::Texture>(std::move(*texture)));
	}
	const auto base = static_cast<std::uint32_t>(vertices_.size());
	const auto first = static_cast<std::uint32_t>(indices_.size());
	for (const assets::ZoneVertex &v : scene.vertices) {
		const float x = turned ? -v.position[0] : v.position[0], z = turned ? -v.position[2] : v.position[2];
		vertices_.push_back(
			{{at[0] + x * scale[0], at[1] + v.position[1] * scale[1], at[2] + z * scale[2]}, v.color, v.uv});
	}
	for (const std::uint32_t i : scene.indices) {
		indices_.push_back(base + i);
	}
	for (const assets::ZoneBatch &b : scene.batches) {
		const std::uint32_t group = b.group.value_or(0);
		model.parts.push_back({first + b.first, b.count, group, b.image ? textures.at(*b.image) : nullptr, b.blend});
		model.lastGroup = std::max(model.lastGroup, group);
	}
	return model;
}

void StarterDrawing::add(const Model &model, std::uint32_t group) {
	const std::uint32_t g = std::min(group, model.lastGroup);
	for (const Model::Part &part : model.parts) {
		if (part.group == g) {
			batches_.push_back({part.first, part.count,
								{part.texture.get(), part.blend ? render::Blend::Mix : render::Blend::None}});
		}
	}
}

Result<void> StarterDrawing::drawOverlay(const StarterScreen &screen, render::Scene &scene) {
	const bool hand = screen.stage == StarterStage::Choose;
	const bool handMoved = hand && (drawn_.stage != StarterStage::Choose || screen.cursor != drawn_.cursor ||
									screen.hand != drawn_.hand);
	const bool changed = !overlayDrawn_ || screen.message != drawn_.message || screen.page != drawn_.page ||
						 screen.yesNo != drawn_.yesNo || screen.yesNoCursor != drawn_.yesNoCursor ||
						 screen.fade != drawn_.fade || handMoved || (!hand && drawn_.stage == StarterStage::Choose);
	if (changed) {
		render::Picture picture{render::kDsScreen, std::vector<std::uint8_t>(256 * 192 * 4)};
		const auto over = [&](const render::Picture &p, std::int64_t left, std::int64_t top) {
			for (std::uint32_t y = 0; y < p.extent.height; ++y) {
				for (std::uint32_t x = 0; x < p.extent.width; ++x) {
					const std::int64_t px = left + x, py = top + y;
					const std::uint8_t *c = &p.rgba[(std::size_t{y} * p.extent.width + x) * 4];
					if (c[3] != 0 && px >= 0 && py >= 0 && px < 256 && py < 192) {
						std::copy_n(c, 4, &picture.rgba[(static_cast<std::size_t>(py) * 256 + static_cast<std::size_t>(px)) * 4]);
					}
				}
			}
		};
		if (hand) {
			const auto [x, y] = kStarterHandAt[std::min<std::size_t>(screen.cursor, 2)];
			const double bob = std::floor(8 * std::sin(screen.hand * 2 * std::numbers::pi / 65536));
			drawCellAt(picture, handCells_, 0, handTiles_, handColors_, x, y + static_cast<std::int32_t>(bob));
		}
		if (screen.message && *screen.message < messages_.size()) {
			over(messagePicture(messages_[*screen.message], screen.page, font_, art_, {}, kStarterWindow),
				 kMessageBoxAt[0], kMessageBoxAt[1]);
		}
		if (screen.yesNo) {
			over(yesNoPicture(menu_, font_, yes_, no_, screen.yesNoCursor, kStarterYesNoColumns), kStarterYesNoAt[0], kStarterYesNoAt[1]);
		}
		if (screen.fade > 0) {
			// Black at the fade's share over what is drawn, as fadePicture mixes it.
			const auto alpha = static_cast<std::uint8_t>((std::min<std::uint32_t>(screen.fade, 16) * 255 + 8) / 16);
			for (std::size_t i = 0; i < picture.rgba.size(); i += 4) {
				const std::uint32_t a = picture.rgba[i + 3];
				for (std::size_t c = 0; c < 3; ++c) {
					picture.rgba[i + c] = static_cast<std::uint8_t>(picture.rgba[i + c] * (255u - alpha) / 255u);
				}
				picture.rgba[i + 3] = static_cast<std::uint8_t>(a + (255u - a) * alpha / 255u);
			}
		}
		auto texture = renderer_.makeTexture(picture, {render::Filter::Nearest, true});
		if (!texture) {
			return std::unexpected(Error{"the starter screen's overlay: " + texture.error().message});
		}
		if (overlay_) {
			leaving_.push_back(std::move(overlay_));
		}
		overlay_ = std::make_shared<const render::Texture>(std::move(*texture));
		drawn_ = screen;
		overlayDrawn_ = true;
	}
	const auto undo = inverse(scene.main.transform);
	if (!undo) {
		return std::unexpected(Error{"the starter screen's overlay: the view has no inverse"});
	}
	// From the DS screen's pixels to clip space (y down, nearest depth), then back through the view.
	const auto place = [&](float px, float py) {
		const std::array<float, 4> clip{px / 128 - 1, py / 96 - 1, 0.001f, 1};
		std::array<float, 4> p{};
		for (std::size_t r = 0; r < 4; ++r) {
			for (std::size_t c = 0; c < 4; ++c) {
				p[r] += (*undo)[c * 4 + r] * clip[c];
			}
		}
		return std::array<float, 3>{p[0] / p[3], p[1] / p[3], p[2] / p[3]};
	};
	const std::size_t quad = vertices_.size() - 4;
	vertices_[quad + 0] = {place(0, 0), {255, 255, 255, 255}, {0, 0}};
	vertices_[quad + 1] = {place(256, 0), {255, 255, 255, 255}, {1, 0}};
	vertices_[quad + 2] = {place(256, 192), {255, 255, 255, 255}, {1, 1}};
	vertices_[quad + 3] = {place(0, 192), {255, 255, 255, 255}, {0, 1}};
	batches_.push_back({static_cast<std::uint32_t>(indices_.size() - 6), 6, {overlay_.get(), render::Blend::Mix}});
	return {};
}

Result<render::Scene> StarterDrawing::scene(const StarterScreen &screen, float aspect) {
	batches_.clear();
	add(surface_, 0);
	if (screen.stage < StarterStage::Case) {
		add(shut_, 0);
	} else if (screen.stage == StarterStage::Case) {
		add(shut_, screen.caseFrame);
	} else {
		add(open_, 0);
	}
	if (screen.stage >= StarterStage::Case) {
		for (std::uint8_t i = 0; i < 3; ++i) {
			add(balls_[i], i == screen.cursor && screen.stage >= StarterStage::Choose ? screen.ballFrame : 0);
		}
	}
	std::array<float, 3> target{};
	const assets::FieldCamera camera = starterCamera(screen, target);
	const std::array<std::uint8_t, 4> backdrop = rgbaOf15(kBackdrop);
	render::Scene out{vertices_, indices_,
					  {{}, assets::fieldView(camera, target, aspect),
					   {backdrop[0] / 255.0f, backdrop[1] / 255.0f, backdrop[2] / 255.0f, 1}},
					  {}};
	if (auto drawn = drawOverlay(screen, out); !drawn) {
		return std::unexpected(drawn.error());
	}
	out.vertices = vertices_;
	out.indices = indices_;
	out.main.batches = batches_;
	return out;
}

void StarterDrawing::pictureEnded() {
	gone_ = std::exchange(leaving_, {});
}

}  // namespace pt::apps
