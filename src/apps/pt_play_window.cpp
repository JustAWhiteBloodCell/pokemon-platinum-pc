// pt_play's play in the window: the field, its scripts' screens and menus, battles, the audio's cues, and the keys
// that change speed, layout, the HP drain and the state in memory.

#include <algorithm>
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <span>

#include "apps/battle_screen.h"
#include "apps/controls_screen.h"
#include "apps/cut_in.h"
#include "apps/field_menu.h"
#include "apps/incident_replay.h"
#include "apps/legend_drawing.h"
#include "apps/naming_screen.h"
#include "apps/play_frontier_view.h"
#include "apps/play_parts.h"
#include "apps/poketch_view.h"
#include "apps/pt_play_steps.h"
#include "apps/pt_play_notice.h"
#include "apps/pt_play_parts.h"
#include "apps/records_screen.h"
#include "apps/records_screen_frontier.h"
#include "apps/records_screen_tower.h"
#include "apps/shop_screen.h"
#include "apps/starter_screen.h"
#include "apps/swirl_screen.h"
#include "apps/play_sail.h"
#include "script/sail.h"
#include "apps/trade_screen_play.h"
#include "apps/evolution_play.h"
#include "apps/place_sign.h"
#include "apps/weather_view.h"
#include "platform/pacing.h"

namespace pt::play {

namespace {

// Presses that change only the window, or that open the time machine: an incident's inputs go on.
constexpr input::Actions actions(std::initializer_list<input::Action> list) {
	unsigned long long bits = 0;
	for (const input::Action a : list) {
		bits |= 1ULL << static_cast<unsigned>(a);
	}
	return input::Actions(bits);
}
constexpr input::Actions kNotThePlayers =
	actions({input::Action::Quit, input::Action::Fullscreen, input::Action::Faster, input::Action::Slower,
			 input::Action::Screens, input::Action::Mode, input::Action::Controls, input::Action::Rewind});

// 0 is the game's rate, so a fast drain takes 1 ms at least.
std::uint16_t recordedDrain(std::uint64_t ms) {
	return static_cast<std::uint16_t>(std::clamp<std::uint64_t>(ms, 1, std::numeric_limits<std::uint16_t>::max()));
}

}  // namespace

Ended runWindow(InWindow in, const rom::Image &image, const fs::Tree &tree, cache::Store *cache, Args &args,
				apps::Game &game) {
	const auto failed = [](const std::string &message) {
		fail(message);
		return Ended::Failed;
	};
	platform::Window *window = &in.window;
	input::Controls *controls = &in.controls;
	Speaker &speaker = in.speaker;
	const bool padding = in.padding;
	apps::TimePlay &time = in.time;
	Replay *replay = in.replay;
	auto &settings = args.settings;
	auto &options = args.options;
	auto &savePath = args.savePath;
	auto &touring = args.touring;
	auto &speed = args.speed;
	auto &quitAfter = args.quitAfter;
	auto &hpDrain = args.hpDrain;
	auto &drainMs = args.drainMs;
	std::optional<render::Renderer> renderer;
	std::unique_ptr<apps::PlayDrawing> drawing;
	std::unique_ptr<apps::StarterDrawing> starterDrawing;
	std::unique_ptr<apps::WeatherView> weather;
	std::unique_ptr<apps::PlaceSign> sign;
	std::unique_ptr<apps::LegendDrawing> legendDrawing;  // made for 763's scene
	std::unique_ptr<apps::SwirlDrawing> swirlDrawing;  // made at 800's first picture
	std::unique_ptr<apps::SailDrawing> sailDrawing;    // made for 573's scene at sea
	std::vector<std::uint16_t> playerName;
	for (const std::uint16_t code : options.playerName) {
		if (code == 0xFFFF) {
			break;
		}
		playerName.push_back(code);
	}
	auto notices = Notices::create(tree);
	if (!notices) {
		return failed(notices.error().message);
	}
	auto stepper = PlaySteps::create(
		image, tree, cache, std::move(playerName),
		{.tell =
			 [&](const std::string &error, WentOn how) {
				 notices->tell(error, how, platform::Window::now());
				 if (how == WentOn::Back || how == WentOn::LeftBattle) {
					 time.wrong(error);
				 }
			 },
		 .write =
			 [&](std::span<const std::uint8_t> bytes) {
				 if (replay != nullptr) {
					 return rom::Result<void>{};  // written when it was played
				 }
				 auto written = writeAtomically(savePath, bytes);
				 if (written) {
					 time.saved();
				 }
				 return written;
			 },
		 .replaced = [&] { time.replaced(game); },
		 .stopOnError = args.stopOnError,
		 .touring = touring});
	if (!stepper) {
		return failed(stepper.error().message);
	}
	auto *battle = stepper->battle.get();
	auto *menus = &stepper->menus;
	auto *shop = &stepper->shop;
	auto *records = &stepper->records;
	auto *tower = &stepper->tower;
	auto *frontierRecord = &stepper->frontierRecord;
	auto *evolution = &stepper->evolution;
	auto *trade = &stepper->trade;
	auto *poketch = &stepper->poketch;
	const auto &starter = stepper->starter;
	battle->setDrain(hpDrain, drainMs * 1'000'000);
	auto cutIn = apps::CutInPlay::create(image, tree);
	if (!cutIn) {
		return failed(cutIn.error().message);
	}
	apps::FrontierScenePlay frontierScene(tree);
	const struct LetGo {
		apps::TimePlay &time;
		~LetGo() { time.forget(); }  // its textures go before the renderer, however play ends
	} letGo{time};
	const auto makeDrawing = [&]() -> rom::Result<void> {
		time.forget();
		battle->forget();
		menus->forget();
		shop->forget();
		records->forget();
		tower->forget();
		frontierRecord->forget();
		frontierScene.forget();
		trade->forget();
		evolution->forget();
		cutIn->forget();
		notices->forget();
		poketch->forget();
		drawing.reset();
		starterDrawing.reset();
		swirlDrawing.reset();
		sailDrawing.reset();
		legendDrawing.reset();
		weather.reset();
		sign.reset();
		renderer.reset();
		auto made = render::Renderer::create(window->device(), settings);
		if (!made) {
			return std::unexpected(rom::Error{made.error().message});
		}
		renderer.emplace(std::move(*made));
		auto play = apps::PlayDrawing::create(*renderer, image, tree, cache, options);
		if (!play) {
			return std::unexpected(play.error());
		}
		drawing = std::move(*play);
		auto starterMade = apps::StarterDrawing::create(*renderer, tree, cache);
		if (!starterMade) {
			return std::unexpected(starterMade.error());
		}
		starterDrawing = std::move(*starterMade);
		auto weatherMade = apps::WeatherView::create(tree);
		if (!weatherMade) {
			return std::unexpected(weatherMade.error());
		}
		weather = std::move(*weatherMade);
		auto signMade = apps::PlaceSign::create(image, tree);
		if (!signMade) {
			return std::unexpected(signMade.error());
		}
		sign = std::move(*signMade);
		return {};
	};
	if (auto made = makeDrawing(); !made) {
		return failed(made.error().message);
	}
	// A part of the picture that cannot be drawn is left out, but not with --stop-on-error.
	const auto leaveOut = [&](const rom::Error &e) -> rom::Result<void> {
		if (args.stopOnError) {
			return std::unexpected(e);
		}
		notices->tell(e.message, WentOn::LeftOut, platform::Window::now());
		return {};
	};

	// What the scripts have the field's drawing show.
	const auto showField = [&](const apps::Game &g) {
		drawing->wearSavingLook(g.scripts().savingLook);
		drawing->showCast(g.wild().cast);
		drawing->showWatering(g.scripts().watering);
		drawing->showRadar(g.wild().radar);
		drawing->showBadges(g.wild().badges);
		drawing->showTrees(g.shakingTrees());
		drawing->showSwitches(g.scripts().waterLevel, g.scripts().waterMove);
		drawing->showGarden(g.garden().patches);
		drawing->showDoors(g.scripts().doors);
		drawing->showPropAnimation(g.scripts().propAnimation);
		drawing->showLeagueProp(g.scripts().leagueProp);
		drawing->showHealing(g.scripts().healMachine, g.scripts().handingOver);
		drawing->showWalkways(g.scripts().walkways);
		if (const auto level = g.scripts().waterLevel) {
			drawing->showGymWater(script::waterHeight(*level, g.scripts().waterMove));
		} else {
			drawing->showGymWater(std::nullopt);
		}
		drawing->showGymModels(g.gymModels());
		drawing->showFloating(g.floating());
		drawing->showBackdrop(g.backdrop());
		drawing->showPoison(g.poisonShake());
		drawing->setBelow(g.zonesBelow());
		drawing->showLift(g.state().lift);
		drawing->showSail(g.scripts().sail);
		drawing->showBreak(g.scripts().breakEffect);
		drawing->showShake(g.scripts().personShake);
	};
	// The field with the scripts' menus over it; the board takes the message box's place.
	const auto fieldScene = [&]() -> rom::Result<render::Scene> {
		const apps::Game &g = game;
		if (evolution->screen()) {
			drawing->fieldLeft();
			return evolution->scene(*renderer);  // over whatever the battle left (evolution.md, In play)
		}
		// Both screens only the black backdrop (script-commands/300-399.md, Command 337); and the map closed by 504
		// until 161, where the game would show what the script opens next (O135).
		if (g.scripts().screensBlank || g.scripts().fieldClosed) {
			drawing->fieldLeft();
			return render::Scene{};
		}
		if (starter) {
			drawing->fieldLeft();
			return starterDrawing->scene(*starter, kAspect);
		}
		if (g.scripts().screen == script::Screen::Overlay121) {
			// 800's swirl has the top screen until the runner ends it (field-menus.md, The swirl).
			drawing->fieldLeft();
			const apps::SwirlShot shot = apps::swirlAt(g.scripts().screenFrames);
			if (!shot.shown) {
				return render::Scene{};
			}
			if (!swirlDrawing) {
				auto made = apps::SwirlDrawing::create(*renderer, tree, cache);
				if (!made) {
					return std::unexpected(made.error());
				}
				swirlDrawing = std::move(*made);
			}
			return swirlDrawing->scene(shot);
		}
		// 573's scene at sea has the screen between the fades around it.
		if (const auto at = g.scripts().sail ? script::sailSea(*g.scripts().sail) : std::nullopt) {
			drawing->fieldLeft();
			if (!sailDrawing) {
				sailDrawing = apps::SailDrawing::create(*renderer, tree, cache);
			}
			const std::uint8_t dark = g.scripts().fade ? apps::fadeLevel(*g.scripts().fade) : std::uint8_t{0};
			const auto light = drawing->lightIn(g.state().zone, apps::SailDrawing::sight());
			return sailDrawing->scene(g.scripts().sail->kind, *at, light, dark);
		}
		if (trade->screen()) {
			drawing->fieldLeft();
			return trade->scene(*renderer);  // the trade demo has the whole screen (trade.md, In play)
		}
		showField(g);
		if (records->open() || tower->open() || frontierRecord->open()) {
			// The records screens draw their own pictures over the field.
			auto overlays = records->open() ? records->overlays(*renderer, g)
							: tower->open() ? tower->overlays(*renderer, g)
											: frontierRecord->overlays(*renderer, g);
			if (!overlays) {
				if (auto left = leaveOut(overlays.error()); !left) {
					return std::unexpected(left.error());
				}
				return drawing->at(g.state(), kAspect);
			}
			return drawing->at(g.state(), kAspect, apps::MessageBox{}, *overlays);
		}
		if (shop->open()) {
			// The mart draws its own lines.
			auto overlays = shop->overlays(*renderer, g);
			if (!overlays) {
				if (auto left = leaveOut(overlays.error()); !left) {
					return std::unexpected(left.error());
				}
				return drawing->at(g.state(), kAspect);
			}
			return drawing->at(g.state(), kAspect, apps::MessageBox{}, *overlays);
		}
		const apps::UseFade fade = g.useFade();
		auto overlays = menus->overlays(*renderer, g.scripts(), g.box(), fade.white, fade.black, sim::passageCover(g.state()));
		if (!overlays) {
			if (auto left = leaveOut(overlays.error()); !left) {
				return std::unexpected(left.error());
			}
		}
		if (g.scripts().legend) {
			if (!legendDrawing) {
				auto made = apps::LegendDrawing::create(*renderer, tree, cache);
				if (!made) {
					return std::unexpected(made.error());
				}
				legendDrawing = std::move(*made);
			}
			auto scene = legendDrawing->scene(*g.scripts().legend, g.scripts().gender == 1, kAspect, *overlays);
			if (!scene) {
				return std::unexpected(scene.error());
			}
			if (*scene) {
				drawing->fieldLeft();
				return **scene;
			}
		} else if (legendDrawing) {
			legendDrawing->end();
		}
		const std::optional<script::CutIn> &shown = g.scripts().cutIn;
		const auto &party = g.wild().party;
		const bool female = shown && shown->slot < party.size() &&
							apps::isFemale(party[shown->slot], battle->data()).value_or(false);
		const std::uint8_t form = shown && shown->slot < party.size() ? party[shown->slot].form : std::uint8_t{0};
		auto band = cutIn->overlay(*renderer, shown, g.scripts().gender == 1, female, form);
		std::vector<apps::PlayDrawing::Overlay> all;
		if (!band) {
			if (auto left = leaveOut(band.error()); !left) {
				return std::unexpected(left.error());
			}
		} else if (*band) {
			all.push_back(**band);
		}
		if (overlays) {
			all.insert(all.end(), overlays->begin(), overlays->end());
		}
		auto panel = poketch->overlay(*renderer, g);
		if (!panel) {
			if (auto left = leaveOut(panel.error()); !left) {
				return std::unexpected(left.error());
			}
		} else if (*panel) {
			all.push_back(**panel);
		}
		// A Battle Frontier scene covers the field, under the message box (frontier-scripts.md, The pictures).
		auto scene = frontierScene.overlay(*renderer, g);
		std::vector<apps::PlayDrawing::Overlay> under;
		const sim::FieldState &field = g.state();
		auto sky = weather->overlay(*renderer, g.scripts().drawnWeather.value_or(field.weather), field.frames,
									drawing->cameraOf(field.cameraZone), apps::parts::units(sim::cameraPosition(field)));
		if (!sky) {
			if (auto left = leaveOut(sky.error()); !left) {
				return std::unexpected(left.error());
			}
		} else {
			if (auto light = weather->light()) {
				under.push_back(*light);
			}
			if (*sky) {
				under.push_back(**sky);
			}
		}
		drawing->setWeather(weather->fog(), weather->behind());
		auto named = sign->overlay(*renderer, field, !g.scripts().contexts.empty());
		if (!named) {
			if (auto left = leaveOut(named.error()); !left) {
				return std::unexpected(left.error());
			}
		} else if (*named) {
			under.push_back(**named);
		}
		if (!scene) {
			if (auto left = leaveOut(scene.error()); !left) {
				return std::unexpected(left.error());
			}
		} else if (*scene) {
			under.push_back(**scene);
		}
		const auto &now = g.clock().last;
		drawing->setTime(now.hour, now.minute, now.second);
		return drawing->at(g.state(), kAspect, apps::FieldMenus::boardShown(g.scripts(), g.box()) ? apps::MessageBox{} : g.box(),
						   all, under);
	};
	// The field's cues: the zones' music, and the trainers' classes for battles.
	std::optional<apps::AudioCues> cues;
	if (speaker.on()) {
		auto tunes = apps::zoneMusic(tree);
		auto sights = apps::readSightMusic(tree.image());
		if (tunes && sights) {
			cues.emplace(std::move(*tunes), &battle->data(), std::move(*sights));
		} else {
			std::fprintf(stderr, "pt_play: no field music: %s\n", (tunes ? sights.error() : tunes.error()).message.c_str());
		}
	}
	platform::Pacer pacer(platform::Window::now(), speed);
	// A state loaded in the middle of a battle: the screen opens at the player's choice.
	stepper->resume(game);
	if (const auto memory = time.takeMemory(); !memory.empty()) {
		if (auto known = stepper->remember(game, memory); !known) {
			std::fprintf(stderr, "pt_play: %s\n", known.error().message.c_str());
		}
	}
	if (replay != nullptr) {
		if (auto started = replay->start(game, *stepper, args.fromStep); !started) {
			return failed(started.error().message);
		}
		time.startAt(replay->step());
	}
	if (time.quick.empty()) {
		time.quick = game.save();
	}
	auto files = seen(game.rules());
	std::uint64_t lastLook = platform::Window::now(), steps = 0;
	auto controlsView = apps::ControlsView::forPlayer(tree);
	if (!controlsView) {
		return failed(controlsView.error().message);
	}
	menus->setControlsHint(apps::controlsHint(controls->bindings()));
	bool broken = false;  // --stop-on-error: the rules failed, and the field waits until they are fixed
	// The scene of this frame. One that cannot be made ends its battle, or puts the player back where it could.
	const auto sceneNow = [&]() -> rom::Result<render::Scene> {
		if (battle->wantsField()) {
			auto field = fieldScene();
			auto shown = field ? renderer->render(*field) : std::unexpected(render::Error{field.error().message});
			if (auto taken = shown ? battle->takeField(*renderer, *shown) : std::unexpected(rom::Error{shown.error().message}); !taken) {
				std::fprintf(stderr, "pt_play: %s\n", taken.error().message.c_str());
				battle->skipWayIn();
			}
		}
		const bool fighting = battle->active(game) && battle->drawable();
		if (fighting) {
			drawing->fieldLeft();
		}
		auto scene = fighting ? battle->scene(*renderer, stepper->battleClock()) : fieldScene();
		if (scene || args.stopOnError) {
			return scene;
		}
		if (fighting) {
			stepper->leaveBattle(game, scene.error().message);
		} else {
			stepper->goBack(game, scene.error().message);
		}
		return render::Scene{};
	};
	// The moment the time machine's screen has chosen, with the screen's panel over it.
	const auto timeScene = [&]() -> rom::Result<render::Scene> {
		rom::Result<render::Scene> scene = render::Scene{};
		if (auto fight = time.battleScene(*renderer)) {
			scene = std::move(*fight);
		} else if (const apps::Game *g = time.shown()) {
			showField(*g);
			scene = drawing->at(g->state(), kAspect, g->box());
		}
		return time.over(*renderer, scene ? *scene : render::Scene{});
	};
	bool confirm = false;  // pressed, for the next step: a picture with no step keeps it
	std::string scriptError;
	using input::Action;
	std::string typed;  // the letters that went to it since the last step
	bool typing = false;  // 187's naming screen is open: typing goes to it, as in the opening's
	bool menuShown = false, battleShown = false;
	if (padding) {
		std::printf("pt_play --pad: the field at poll %llu, zone %u\n", static_cast<unsigned long long>(window->polls()),
					unsigned{game.state().zone});
	}
	for (bool running = true; running;) {
		if (padding && menus->menu().has_value() != menuShown) {
			menuShown = !menuShown;
			std::printf("pt_play --pad: the field menu %s at poll %llu\n", menuShown ? "opens" : "closes",
						static_cast<unsigned long long>(window->polls()));
		}
		if (padding && battle->active(game) != battleShown) {
			battleShown = !battleShown;
			std::printf("pt_play --pad: a battle %s at poll %llu\n", battleShown ? "begins" : "ends",
						static_cast<unsigned long long>(window->polls()));
		}
		if (const bool naming = menus->naming().has_value(); naming != typing) {
			window->setTextInput(naming);
			typing = naming;
		}
		for (const platform::Event &event : window->events()) {
			const bool key = event.kind == platform::Event::Kind::KeyDown || event.kind == platform::Event::Kind::KeyUp;
			if (event.kind == platform::Event::Kind::Quit) {
				running = false;
			} else if (event.kind == platform::Event::Kind::FocusLost) {
				controls->releaseAll();
			} else if (typing && event.kind == platform::Event::Kind::Text) {
				for (const char c : event.key) {
					if (const auto code = apps::typedCode(static_cast<unsigned char>(c))) {
						typed.push_back(c);
					}
				}
			} else if (typing && key && (event.key.size() == 1 || event.key == "Space")) {
				continue;
			} else if (const auto change = platform::change(event)) {
				controls->apply(*change);
			}
		}
		input::Actions pressed = controls->takePressed();
		// The mouse over the picture, for the battle's menus; with both screens shown it is not taken (controls.md,
		// The PC interface).
		input::Pointer pointer = window->pointer();
		if (settings.layout != render::Layout::One) {
			pointer = {};
		}
		// The controls screen has the presses while it is open, and the game waits (controls.md); quit still quits.
		const bool controlsWere = controlsView->open();
		if (menus->takeControlsAsked()) {
			pressed.set(static_cast<std::size_t>(Action::Controls));  // item on the Options screen
		}
		if (controlsView->step(*controls, pressed, controls->takeLastPressed())) {
			pressed &= input::Actions{}.set(static_cast<std::size_t>(Action::Quit));
		}
		if (controlsWere && !controlsView->open()) {
			menus->setControlsHint(apps::controlsHint(controls->bindings()));
		}
		if (padding && controlsView->open() != controlsWere) {
			std::printf("pt_play --pad: the controls screen %s at poll %llu\n", controlsWere ? "closes" : "opens",
						static_cast<unsigned long long>(window->polls()));
		}
		// The time machine's screen, from anywhere in play: it has the presses, and the game waits.
		if (!controlsView->open()) {
			if (const auto did = time.step(game, pressed); did == apps::TimePlay::Did::Went) {
				speed = pacer.speed();
				hpDrain = battle->drain();
				return Ended::WentBack;
			} else if (did == apps::TimePlay::Did::Has) {
				pressed &= input::Actions{}.set(static_cast<std::size_t>(Action::Quit)).set(static_cast<std::size_t>(Action::Fullscreen));
			}
		}
		// Any press of the game's own takes over from an incident's inputs.
		const bool playersOwn = (pressed & ~kNotThePlayers).any() || pointer.clicked || !typed.empty();
		if (replay != nullptr && !time.open() && !controlsView->open() && (replay->done() || playersOwn)) {
			std::printf("pt_play: you play on from step %llu%s\n", static_cast<unsigned long long>(replay->step()),
						replay->difference() ? "; the states differ from the incident's" : "");
			replay = nullptr;
		}
		confirm = confirm || input::has(pressed, Action::Confirm);
		if (input::has(pressed, Action::Quit)) {
			running = false;
		}
		if (input::has(pressed, Action::Fullscreen)) {
			window->toggleFullscreen();
		}
		if (input::has(pressed, Action::Faster) || input::has(pressed, Action::Slower)) {
			pacer.setSpeed(pacer.speed() + (input::has(pressed, Action::Faster) ? 1 : 0) - (input::has(pressed, Action::Slower) ? 1 : 0),
						   platform::Window::now());
		}
		if (input::has(pressed, Action::Drain)) {
			// Drawing only: the battle's state is the same with either (pc.md R5).
			battle->setDrain(battle->drain() == apps::HpDrain::Fast ? apps::HpDrain::Game : apps::HpDrain::Fast, drainMs * 1'000'000);
		}
		if (input::has(pressed, Action::Save)) {
			time.quick = game.save();
		}
		if (input::has(pressed, Action::Load)) {
			if (auto loaded = game.load(time.quick); !loaded) {
				std::fprintf(stderr, "pt_play: the saved state: %s\n", loaded.error().message.c_str());
			} else {
				time.note("a saved state was loaded");
				stepper->replaced(game);
			}
		}
		if (input::has(pressed, Action::Screens) || input::has(pressed, Action::Mode)) {
			// Render settings only: the field goes on as it was.
			if (input::has(pressed, Action::Screens)) {
				settings.layout = settings.layout == render::Layout::One ? render::Layout::Both : render::Layout::One;
			}
			if (input::has(pressed, Action::Mode)) {
				const render::Layout layout = settings.layout;
				settings = settings.scale == 1 ? render::Settings::enhanced() : render::Settings::accurate();
				settings.layout = layout;
			}
			if (auto made = makeDrawing(); !made) {
				return failed(made.error().message);
			}
		}
		if (platform::Window::now() - lastLook >= 250'000'000) {
			lastLook = platform::Window::now();
			if (auto now = seen(game.rules()); now != files) {
				files = std::move(now);
				if (auto reloaded = game.reload(); !reloaded) {
					std::fprintf(stderr, "pt_play: the rules did not load; fix them and save: %s\n", reloaded.error().message.c_str());
				} else {
					std::fprintf(stderr, "pt_play: rules reloaded\n");
					broken = false;
				}
			}
		}
		// Every step is drawn, however many there are for this picture (R1).
		std::uint64_t due = broken ? 0 : pacer.due(platform::Window::now());
		if (controlsView->open() || time.open()) {
			due = 0;  // the steps due while one is open are dropped: the game waits
		}
		for (std::uint64_t i = 0; i < due && running; ++i) {
			const std::uint16_t drain = battle->drain() == apps::HpDrain::Fast ? recordedDrain(drainMs) : std::uint16_t{0};
			apps::StepInput given{controls->held(), i == 0 ? pressed : input::Actions{}, i == 0 ? pointer : input::Pointer{},
								  std::exchange(confirm, false), !stepper->fieldHadStep(),
								  static_cast<std::uint8_t>(pacer.speed()), drain, std::exchange(typed, {})};
			if (replay != nullptr) {
				const auto its = replay->input();
				if (!its) {
					break;  // it is done: the player's own from the next picture on
				}
				given = *its;
			}
			time.record(given);
			auto did = stepper->step(game, given, starterDrawing->text());
			if (!did) {
				std::fprintf(stderr, "pt_play: the rules failed; fix them and save: %s\n", did.error().message.c_str());
				broken = true;
				break;
			}
			if (replay != nullptr) {
				if (auto done = replay->stepped(game, *stepper); !done) {
					return failed(done.error().message);
				}
			}
			if (cues) {
				speaker.hear(cueOf(*cues, game, stepper->heard(), *did));
			}
			auto scene = sceneNow();
			if (!scene) {
				return failed(scene.error().message);
			}
			if (game.scriptError() != scriptError) {
				scriptError = game.scriptError();
				time.wrong(scriptError);
				notices->tell("a script was dropped: " + scriptError, WentOn::Here, platform::Window::now());
			}
			if (auto drawn = renderer->draw(notices->over(*renderer, *scene, platform::Window::now())); !drawn) {
				return failed(drawn.error().message);
			}
			time.stepped(game, stepper->whole(game, *did), [&] { return stepper->memory(game); });
			if (did->field && !notices->showing(platform::Window::now())) {
				stepper->keepGood(game);
			}
			++steps;
			running = quitAfter == 0 || steps < quitAfter;
		}
		if (due == 0) {
			// Nothing stepped: the picture still shows where the player is, as after a reload, or the controls screen.
			auto scene = controlsView->open() ? controlsView->scene(*renderer) : time.open() ? timeScene() : sceneNow();
			if (!scene) {
				return failed(scene.error().message);
			}
			if (auto drawn = renderer->draw(notices->over(*renderer, *scene, platform::Window::now())); !drawn) {
				return failed(drawn.error().message);
			}
		}
		if (auto shown = window->present(*renderer); !shown) {
			return failed(shown.error().message);
		}
		if (auto ended = renderer->endPicture(); !ended) {
			return failed(ended.error().message);
		}
		drawing->pictureEnded();
		starterDrawing->pictureEnded();
		weather->pictureEnded();
		sign->pictureEnded();
		if (legendDrawing) {
			legendDrawing->pictureEnded();
		}
		time.pictureEnded();
		poketch->pictureEnded();
		battle->pictureEnded();
		menus->pictureEnded();
		shop->pictureEnded();
		records->pictureEnded();
		tower->pictureEnded();
		frontierRecord->pictureEnded();
		frontierScene.pictureEnded();
		trade->pictureEnded();
		evolution->pictureEnded();
		cutIn->pictureEnded();
		if (menus->creditsEnded() || apps::resetToTitle(game.scripts())) {
			// The credits ended, or 477 2 reset the game after the Battle Tower's rest save: the game resets to the
			// title (field-menus.md, The credits; script-commands/400-499.md, Command 477).
			return Ended::Title;
		}
		const sim::FieldState &s = game.state();
		window->setTitle("PT Engine  zone " + std::to_string(s.zone) + "  " + std::to_string(s.x) + "," +
							std::to_string(s.z) + "  " + std::to_string(pacer.speed()) + "x  " +
							std::to_string(drawing->triangles()) + " triangles" + (battle->drain() == apps::HpDrain::Fast ? "" : "  HP drain: game") + (broken ? "  rules failed" : "") +
							(scriptError.empty() ? "" : "  script stopped: " + scriptError));
	}
	return Ended::Quit;
}

}  // namespace pt::play
