// pt_play's screens before the field: the title and main menu, and Rowan's talk with the naming screens; a new game's
// save; and the audio device.

#include <bit>
#include <deque>
#include <functional>

#include "apps/intro_screen.h"
#include "apps/naming_screen.h"
#include "apps/pt_play_parts.h"
#include "platform/pacing.h"
#include "sim/new_game.h"

namespace pt::play {

rom::Result<std::vector<std::uint8_t>> newGameChip(const fs::Tree &tree, std::span<const std::uint16_t> name,
												   std::span<const std::uint16_t> rival, bool girl,
												   const apps::PlayOptions &options, std::uint32_t frames) {
	namespace ng = sim::new_game;
	auto tables = ng::readRomTables(tree);
	if (!tables) {
		return std::unexpected(tables.error());
	}
	ng::NewGame g;
	g.name.fill(0xFFFF);
	std::ranges::copy(name, g.name.begin());
	g.rivalName.fill(0xFFFF);
	std::ranges::copy(rival, g.rivalName.begin());
	g.gender = girl ? 1 : 0;
	ng::Clock clock{options.date[0], options.date[1], options.date[2], 0, options.hour, 0, 0};
	const auto days = ng::dayCount(clock);
	if (!days) {
		return std::unexpected(rom::Error{"the game clock's date is not one the game takes"});
	}
	clock.weekday = static_cast<std::uint8_t>((6 + *days) % 7);  // 2000-01-01 was a Saturday
	g.start = g.afterIntro = clock;
	g.startFrames = g.section12Frames = g.afterIntroFrames = frames;
	auto blocks = ng::newGameBlocks(*tables, g);
	if (!blocks) {
		return std::unexpected(blocks.error());
	}
	const std::vector<std::uint8_t> chip = ng::firstSaveChip(*blocks);
	auto save = formats::readSave(chip);
	if (!save) {
		return std::unexpected(save.error());
	}
	const auto word = [&](std::size_t at) {
		return static_cast<std::uint16_t>(tables->start[at] | tables->start[at + 1] << 8);
	};
	save->x = word(8);
	save->y = word(12);
	return formats::writeSave(chip, *save);
}

namespace {

// A screen of pictures in the window: `step` runs once a DS frame with the presses since the last and says whether
// the screen is done; `picture` draws it. With `typed`, typing goes to it and the keys that type (one character, or
// Space) are not the controls'. Returns false when the player quits.
template <class Step, class Draw>
rom::Result<bool> runScreen(platform::Window &window, input::Controls &controls, const render::Settings &settings,
							Step step, Draw picture, const std::function<void(std::string_view)> &typed = {}) {
	auto renderer = render::Renderer::create(window.device(), settings);
	if (!renderer) {
		return std::unexpected(rom::Error{renderer.error().message});
	}
	const std::array<render::Vertex, 4> vertices{{{{-1, -1, 0.5f}, {255, 255, 255, 255}, {0, 0}},
												  {{1, -1, 0.5f}, {255, 255, 255, 255}, {1, 0}},
												  {{1, 1, 0.5f}, {255, 255, 255, 255}, {1, 1}},
												  {{-1, 1, 0.5f}, {255, 255, 255, 255}, {0, 1}}}};
	const std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
	// The picture drawn now and the two before it, which the device may still be reading.
	std::deque<render::Texture> textures;
	render::Picture shown;
	platform::Pacer pacer(platform::Window::now());
	for (;;) {
		for (const platform::Event &event : window.events()) {
			if (event.kind == platform::Event::Kind::Quit) {
				return false;
			}
			const bool key = event.kind == platform::Event::Kind::KeyDown || event.kind == platform::Event::Kind::KeyUp;
			if (event.kind == platform::Event::Kind::FocusLost) {
				controls.releaseAll();
			} else if (event.kind == platform::Event::Kind::Text && typed) {
				typed(event.key);
			} else if (typed && key && (event.key.size() == 1 || event.key == "Space")) {
				continue;
			} else if (const auto change = platform::change(event)) {
				controls.apply(*change);
			}
		}
		input::Actions pressed = controls.takePressed();
		if (input::has(pressed, input::Action::Quit)) {
			return false;
		}
		if (input::has(pressed, input::Action::Fullscreen)) {
			window.toggleFullscreen();
		}
		for (std::uint64_t due = pacer.due(platform::Window::now()); due > 0; --due) {
			if (step(std::exchange(pressed, {}))) {
				return true;
			}
		}
		render::Picture drawn = picture();
		if (textures.empty() || drawn.rgba != shown.rgba) {
			auto texture = renderer->makeTexture(drawn, {render::Filter::Nearest, true});
			if (!texture) {
				return std::unexpected(rom::Error{texture.error().message});
			}
			textures.push_back(std::move(*texture));
			shown = std::move(drawn);
		}
		const std::array<render::Batch, 1> batches{{{0, 6, {&textures.back(), render::Blend::None}}}};
		render::Scene scene{vertices, indices, {batches}, {}};
		if (auto ok = renderer->draw(scene); !ok) {
			return std::unexpected(rom::Error{ok.error().message});
		}
		if (auto presented = window.present(*renderer); !presented) {
			return std::unexpected(rom::Error{presented.error().message});
		}
		if (auto ended = renderer->endPicture(); !ended) {
			return std::unexpected(rom::Error{ended.error().message});
		}
		while (textures.size() > 3) {
			textures.pop_front();
		}
	}
}

}  // namespace

rom::Result<std::optional<TitleChoice>> runTitle(platform::Window &window, input::Controls &controls, const fs::Tree &tree,
												 const std::optional<formats::Save> &save, const render::Settings &settings) {
	auto title = apps::readTitleArt(tree);
	auto menu = apps::readMainMenuArt(tree);
	if (!title || !menu) {
		return std::unexpected(!title ? title.error() : menu.error());
	}
	apps::TitleFlow flow;
	if (save) {
		apps::ContinueInfo info{{}, save->gender == 1, save->playHours, save->playMinutes,
								static_cast<std::uint8_t>(std::popcount(save->badges))};
		for (const std::uint16_t code : save->name) {
			if (code == 0xFFFF) {
				break;
			}
			info.player.push_back(code);
		}
		flow.menu.save = std::move(info);
	}
	apps::MainMenuChoice choice{};
	auto ran = runScreen(
		window, controls, settings,
		[&](input::Actions pressed) {
			choice = apps::stepTitleFlow(flow, pressed);
			return choice == apps::MainMenuChoice::Continue || choice == apps::MainMenuChoice::NewGame;
		},
		[&] { return apps::titleFlowPicture(*title, *menu, flow); });
	if (!ran) {
		return std::unexpected(ran.error());
	}
	return *ran ? std::optional(TitleChoice{choice, flow.frames}) : std::nullopt;
}

Speaker::Speaker(const fs::Tree &tree, bool mute) {
	if (mute) {
		return;
	}
	auto made = apps::GameAudio::create(tree);
	const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, static_cast<int>(audio::kSampleRate)};
	if (!made) {
		std::fprintf(stderr, "pt_play: no audio: %s\n", made.error().message.c_str());
	} else if (!SDL_InitSubSystem(SDL_INIT_AUDIO) ||
			   (out_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr)) == nullptr) {
		std::fprintf(stderr, "pt_play: no audio device: %s\n", SDL_GetError());
	} else {
		audio_ = std::move(*made);
		SDL_ResumeAudioStreamDevice(out_);
	}
}

Speaker::~Speaker() {
	if (out_ != nullptr) {
		SDL_DestroyAudioStream(out_);
	}
}

void Speaker::hear(const apps::AudioCue &cue) {
	if (audio_) {
		if (auto heard = audio_->hear(cue); !heard) {
			failed(heard.error());
		}
	}
}

void Speaker::feed() {
	constexpr int kAhead = static_cast<int>(audio::kSampleRate / 20) * 4;
	while (audio_ && SDL_GetAudioStreamQueued(out_) < kAhead) {
		if (auto rendered = audio_->render(chunk_); !rendered) {
			failed(rendered.error());
		}
		SDL_PutAudioStreamData(out_, chunk_.data(), static_cast<int>(chunk_.size() * sizeof(std::int16_t)));
	}
}

void Speaker::failed(const rom::Error &e) {
	if (e.message != error_) {
		error_ = e.message;
		std::fprintf(stderr, "pt_play: audio: %s\n", e.message.c_str());
	}
}

rom::Result<std::optional<Names>> runIntro(platform::Window &window, input::Controls &controls, const fs::Tree &tree,
										   const render::Settings &settings, Speaker &speaker) {
	auto art = apps::readIntroArt(tree);
	if (!art) {
		return std::unexpected(art.error());
	}
	Names names;
	apps::IntroTalk talk = apps::startTalk();
	std::string pending;  // typed since the last frame
	window.setTextInput(true);
	auto ran = runScreen(
		window, controls, settings,
		[&](input::Actions pressed) {
			++names.frames;
			for (const char c : std::exchange(pending, {})) {
				const auto code = apps::typedCode(static_cast<unsigned char>(c));
				if (code && talk.naming) {
					apps::typeNaming(talk.namingScreen, *code);
				}
			}
			apps::stepTalk(talk, pressed, *art, controls.held());
			speaker.hear(apps::talkCue(talk));
			speaker.feed();
			return talk.done;
		},
		[&] { return apps::talkPicture(*art, talk); }, [&](std::string_view text) { pending += text; });
	window.setTextInput(false);
	if (!ran || !*ran) {
		return ran ? rom::Result<std::optional<Names>>(std::nullopt) : std::unexpected(ran.error());
	}
	names.player = std::move(talk.player);
	names.rival = std::move(talk.rival);
	names.girl = talk.girl;
	return names;
}

}  // namespace pt::play
