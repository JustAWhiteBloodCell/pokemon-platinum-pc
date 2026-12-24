// pt_play's play in the window: the field, its scripts' screens and menus, battles, the audio's cues, and the keys
// that change speed, layout, the HP drain and the state in memory.

#include <cstdio>
#include <span>

#include "apps/battle_screen.h"
#include "apps/controls_screen.h"
#include "apps/cut_in.h"
#include "apps/field_menu.h"
#include "apps/legend_drawing.h"
#include "apps/naming_screen.h"
#include "apps/play_frontier_view.h"
#include "apps/play_parts.h"
#include "apps/poketch_view.h"
#include "apps/pt_play_notice.h"
#include "apps/pt_play_parts.h"
#include "apps/records_screen.h"
#include "apps/records_screen_frontier.h"
#include "apps/records_screen_tower.h"
#include "apps/shop_screen.h"
#include "apps/starter_screen.h"
#include "apps/swirl_screen.h"
#include "apps/trade_screen_play.h"
#include "apps/evolution_play.h"
#include "apps/place_sign.h"
#include "apps/weather_view.h"
#include "input/field_input.h"
#include "platform/pacing.h"

namespace pt::play {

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
	apps::Tour tour;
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
	std::optional<apps::StarterScreen> starter;  // from 180 until the pick
	auto battle = apps::BattlePlay::create(image, tree);
	if (!battle) {
		return failed(battle.error().message);
	}
	battle->setDrain(hpDrain, drainMs * 1'000'000);
	std::vector<std::uint16_t> playerName;
	for (const std::uint16_t code : options.playerName) {
		if (code == 0xFFFF) {
			break;
		}
		playerName.push_back(code);
	}
	battle->setPlayerName(playerName);
	auto menus = apps::FieldMenus::create(tree, std::move(playerName), &battle->data());
	if (!menus) {
		return failed(menus.error().message);
	}
	auto shop = apps::ShopPlay::create(tree);
	if (!shop) {
		return failed(shop.error().message);
	}
	auto records = apps::RecordsPlay::create(tree);
	if (!records) {
		return failed(records.error().message);
	}
	auto frontierRecord = apps::FrontierRecordPlay::create(tree);
	if (!frontierRecord) {
		return failed(frontierRecord.error().message);
	}
	auto tower = apps::TowerRecordPlay::create(tree);
	if (!tower) {
		return failed(tower.error().message);
	}
	auto evolution = apps::EvolutionPlay::create(tree);
	if (!evolution) {
		return failed(evolution.error().message);
	}
	auto trade = apps::TradePlay::create(tree, cache);
	if (!trade) {
		return failed(trade.error().message);
	}
	auto cutIn = apps::CutInPlay::create(image, tree);
	if (!cutIn) {
		return failed(cutIn.error().message);
	}
	auto poketch = apps::PoketchView::create(tree);
	if (!poketch) {
		return failed(poketch.error().message);
	}
	apps::FrontierScenePlay frontierScene(tree);
	auto notices = Notices::create(tree);
	if (!notices) {
		return failed(notices.error().message);
	}
	const auto makeDrawing = [&]() -> rom::Result<void> {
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

	// The field with the scripts' menus over it; the board takes the message box's place.
	const auto fieldScene = [&]() -> rom::Result<render::Scene> {
		const apps::Game &g = game;
		if (evolution->screen()) {
			return evolution->scene(*renderer);  // over whatever the battle left (evolution.md, In play)
		}
		// Both screens only the black backdrop (script-commands/300-399.md, Command 337); and the map closed by 504
		// until 161, where the game would show what the script opens next (O135).
		if (g.scripts().screensBlank || g.scripts().fieldClosed) {
			return render::Scene{};
		}
		if (starter) {
			return starterDrawing->scene(*starter, kAspect);
		}
		if (g.scripts().screen == script::Screen::Overlay121) {
			// 800's swirl has the top screen until the runner ends it (field-menus.md, The swirl).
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
		if (trade->screen()) {
			return trade->scene(*renderer);  // the trade demo has the whole screen (trade.md, In play)
		}
		drawing->wearSavingLook(g.scripts().savingLook);
		drawing->showDoors(g.scripts().doors);
		drawing->showPropAnimation(g.scripts().propAnimation);
		drawing->showLeagueProp(g.scripts().leagueProp);
		drawing->showWalkways(g.scripts().walkways);
		if (const auto level = g.scripts().waterLevel) {
			drawing->showGymWater(script::waterHeight(*level, g.scripts().waterMove));
		} else {
			drawing->showGymWater(std::nullopt);
		}
		drawing->showGymModels(g.gymModels());
		drawing->showFloating(g.floating());
		drawing->showLift(g.state().lift);
		drawing->showBreak(g.scripts().breakEffect);
		drawing->showShake(g.scripts().personShake);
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
									drawing->cameraOf(field.zone), apps::parts::units(sim::cameraPosition(field)));
		if (!sky) {
			if (auto left = leaveOut(sky.error()); !left) {
				return std::unexpected(left.error());
			}
		} else if (*sky) {
			under.push_back(**sky);
		}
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
	std::vector<std::uint8_t> saved = game.save();
	auto files = seen(game.rules());
	std::uint64_t lastLook = platform::Window::now(), steps = 0;
	auto controlsView = apps::ControlsView::forPlayer(tree);
	if (!controlsView) {
		return failed(controlsView.error().message);
	}
	menus->setControlsHint(apps::controlsHint(controls->bindings()));
	bool broken = false;  // --stop-on-error: the rules failed, and the field waits until they are fixed
	// The state as the player last stood in a field that steps and draws, for an error play cannot step past.
	std::vector<std::uint8_t> lastGood;
	std::uint64_t lastGoodStep = 0;
	const auto goBack = [&](const std::string &error) {
		notices->tell(error, WentOn::Back, platform::Window::now());
		battle->close();
		if (lastGood.empty()) {
			return;
		}
		if (auto loaded = game.load(lastGood); !loaded) {
			std::fprintf(stderr, "pt_play: the last good state: %s\n", loaded.error().message.c_str());
		}
	};
	const auto leaveBattle = [&](const std::string &error) {
		if (auto left = game.leaveBattle(); !left) {
			goBack(error + "; " + left.error().message);
			return;
		}
		battle->close();
		notices->tell(error, WentOn::LeftBattle, platform::Window::now());
	};
	// A choice the battle refuses leaves the menu up, and the battle as it was. The battle is left only when it takes
	// no other choice either.
	const auto refusedChoice = [&](const std::string &error) {
		if (args.stopOnError || !game.battleStuck()) {
			notices->tell(error, WentOn::Here, platform::Window::now());
		} else {
			leaveBattle(error);
		}
	};
	// The scene of this frame. One that cannot be made ends its battle, or puts the player back where it could.
	const auto sceneNow = [&]() -> rom::Result<render::Scene> {
		const bool fighting = battle->active(game) && battle->drawable();
		auto scene = fighting ? battle->scene(*renderer, platform::Window::now()) : fieldScene();
		if (scene || args.stopOnError) {
			return scene;
		}
		if (fighting) {
			leaveBattle(scene.error().message);
		} else {
			goBack(scene.error().message);
		}
		return render::Scene{};
	};
	bool fieldHadStep = true;  // the field had the last step: no screen covers it, so the Pokétch may step
	bool confirm = false;  // pressed, for the next step: a picture with no step keeps it
	apps::ScriptPointer scriptPointer;
	std::string scriptError;
	std::vector<std::string> menuErrors;
	using input::Action;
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
						menus->type(*code);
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
			saved = game.save();
		}
		if (input::has(pressed, Action::Load)) {
			if (auto loaded = game.load(saved); !loaded) {
				std::fprintf(stderr, "pt_play: the saved state: %s\n", loaded.error().message.c_str());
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
		if (controlsView->open()) {
			due = 0;  // the steps due while it is open are dropped: the game waits
		}
		const sim::FieldInput input = input::fieldInput(controls->held());
		input::Actions battlePressed = pressed;  // the menu takes a press once, on the picture's first step
		for (std::uint64_t i = 0; i < due && running; ++i) {
			game.countFrame();
			// The Pokétch's panel steps with the field, and has the presses while it has focus: the field then stands
			// (docs/design/poketch.md, The panel). Not while a screen over the field had the last step.
			const bool panelFocused = fieldHadStep && !starter && !battle->active(game) &&
									  poketch->step(game, i == 0 ? pressed : input::Actions{},
													i == 0 ? pointer : input::Pointer{});
			if (panelFocused) {
				battlePressed = {};
				confirm = false;
			}
			bool fieldStepped = false, menuStepped = false, battleStepped = false, shopStepped = false;
			bool recordsStepped = false, towerStepped = false, frontierStepped = false, evolutionStepped = false;
			// Opened by 180; a state loaded without it closes it.
			if (starter.has_value() != game.scripts().starterScreen) {
				starter = game.scripts().starterScreen ? std::optional<apps::StarterScreen>(apps::StarterScreen{}) : std::nullopt;
			}
			if (starter) {
				// The starter screen has the frame: the field and its scripts wait (starter-screen.md, In play).
				confirm = false;
				apps::stepStarter(*starter, std::exchange(battlePressed, {}), starterDrawing->text());
				if (starter->stage == apps::StarterStage::Done) {
					if (auto chosen = game.chooseStarter(starter->cursor); !chosen) {
						std::fprintf(stderr, "pt_play: %s\n", chosen.error().message.c_str());
					}
					starter.reset();
				}
			} else if (battle->active(game)) {
				// The battle has the frame: the field waits (pc.md R2, R3).
				confirm = false;
				battleStepped = true;
				if (auto stepped = battle->step(game, std::exchange(battlePressed, {}), platform::Window::now(),
											  std::exchange(pointer, {})); !stepped) {
					// A screen that cannot open would fail at every frame.
					if (battle->drawable()) {
						refusedChoice(stepped.error().message);
					} else if (args.stopOnError) {
						notices->tell(stepped.error().message, WentOn::Here, platform::Window::now());
					} else {
						leaveBattle(stepped.error().message);
					}
				}
			} else if (auto evolved = evolution->step(game, battlePressed, controls->held()); !evolved || *evolved) {
				// A member evolves after the battle: the field waits (evolution.md, In play).
				if (!evolved) {
					notices->tell(evolved.error().message, WentOn::Here, platform::Window::now());
				}
				battlePressed = {};
				confirm = false;
				evolutionStepped = true;
			} else if (auto shopped = shop->step(game, battlePressed); !shopped || *shopped) {
				// The mart has the frame: the field waits.
				if (!shopped) {
					std::fprintf(stderr, "pt_play: %s\n", shopped.error().message.c_str());
				}
				battlePressed = {};
				confirm = false;
				shopStepped = true;
			} else if (frontierRecord->step(game, battlePressed)) {
				// The Battle Frontier's record has the frame: the field and 712's script wait.
				battlePressed = {};
				confirm = false;
				frontierStepped = true;
			} else if (tower->step(game, battlePressed)) {
				// The Battle Tower's record has the frame: the field and 473's script wait.
				battlePressed = {};
				confirm = false;
				towerStepped = true;
			} else if (records->step(game, battlePressed)) {
				// The records screen has the frame: the field and 437's script wait.
				battlePressed = {};
				confirm = false;
				recordsStepped = true;
			} else if (apps::stepMenusInPlay(*menus, game, std::exchange(battlePressed, {}), controls->held(), menuErrors,
												  std::exchange(pointer, {}))) {
				// The field menu has the frame: the field waits.
				confirm = false;
				menuStepped = true;
				for (const std::string &e : std::exchange(menuErrors, {})) {
					std::fprintf(stderr, "pt_play: %s\n", e.c_str());
				}
			} else if (auto stepped = [&] {
						   // Y uses the registered item before the field's step, on the picture's first step.
						   if (i == 0 && !touring && !panelFocused && input::has(pressed, Action::Item)) {
							   if (auto used = game.pressItem(); !used) {
								   std::fprintf(stderr, "pt_play: Y: %s\n", used.error().message.c_str());
							   }
						   }
						   sim::FieldInput told = touring ? tour.next(game.state()) : panelFocused ? sim::FieldInput{} : input;
						   if (!touring && !panelFocused) {
							   // The mouse on the script's prompts, as the keys they take (controls.md, Text and choices).
							   scriptPointer.point(game.scripts(), menus->scriptMenuPlace(), std::exchange(pointer, {}));
							   scriptPointer.step(game.scripts(), told, confirm);
						   }
						   auto done = game.step(told, std::exchange(confirm, false),
												 !panelFocused && input::has(controls->held(), Action::Confirm));
						   if (done || args.stopOnError) {
							   return done;
						   }
						   if (game.stepPast(told)) {
							   notices->tell(done.error().message, WentOn::Here, platform::Window::now());
						   } else {
							   goBack(done.error().message);
						   }
						   return rom::Result<void>{};
					   }();
					   !stepped) {
				std::fprintf(stderr, "pt_play: the rules failed; fix them and save: %s\n", stepped.error().message.c_str());
				broken = true;
				break;
			} else {
				fieldStepped = true;
				if (game.scripts().saveAsked) {
					// The save script's 301: the file is written at once, where the game holds its loop for the write.
					auto bytes = game.saveBytes();
					auto written = bytes ? writeAtomically(savePath, *bytes) : std::unexpected(bytes.error());
					if (!written) {
						std::fprintf(stderr, "pt_play: the game was not saved: %s\n", written.error().message.c_str());
					}
					game.saveFinished(written ? std::optional(std::move(*bytes)) : std::nullopt);
				}
			}
			fieldHadStep = fieldStepped;
			// 553's demo follows the request the step left (trade.md, In play).
			auto traded = trade->step(game);
			if (!traded) {
				std::fprintf(stderr, "pt_play: %s\n", traded.error().message.c_str());
			}
			const bool tradeShown = traded && *traded;
			if (cues) {
				const script::ScriptState &told = game.scripts();
				const bool swirlSound = told.screen == script::Screen::Overlay121 &&
										told.screenFrames == apps::kSwirlSoundFrame;
				static constexpr std::array<std::uint16_t, 1> kSwirl{apps::kSwirlSound};
				const auto more = tradeShown      ? std::span<const std::uint16_t>(trade->sounds())
								  : starter       ? std::span<const std::uint16_t>(starter->sounds)
								  : swirlSound    ? std::span<const std::uint16_t>(kSwirl)
								  : menuStepped   ? std::span<const std::uint16_t>(menus->sounds())
								  : battleStepped ? std::span<const std::uint16_t>(battle->sounds())
								  : evolutionStepped ? std::span<const std::uint16_t>(evolution->sounds())
								  : shopStepped   ? std::span<const std::uint16_t>(shop->sounds())
								  : recordsStepped ? std::span<const std::uint16_t>(records->sounds())
								  : towerStepped   ? std::span<const std::uint16_t>(tower->sounds())
								  : frontierStepped ? std::span<const std::uint16_t>(frontierRecord->sounds())
												  : std::span<const std::uint16_t>();
				const auto shown = !battleStepped || !battle->active(game) ? apps::BattleShown::None
								   : battle->won()                         ? apps::BattleShown::Won
																		   : apps::BattleShown::Fighting;
				apps::AudioCue cue = cues->next(game, fieldStepped, more, shown);
				if (fieldStepped && told.legend) {
					cue.panned = apps::legendSounds(*told.legend);
				}
				if (starter && starter->cry) {
					cue.cries.push_back(*starter->cry);
				}
				if (menuStepped && menus->hatchCry()) {
					cue.cries.push_back(*menus->hatchCry());
				}
				if (menus->credits()) {
					cue.battle = apps::kCreditsMusic;
				}
				if (menus->clearSave()) {
					cue.paused = true;  // no music between the Hall of Fame's and the credits'
				}
				if (menus->fame()) {
					// The Hall of Fame's music holds the field's (field-menus.md, The Hall of Fame).
					cue.battle = apps::kFameMusic;
					if (menuStepped && menus->fameCry()) {
						cue.cries.push_back(*menus->fameCry());
					}
				}
				if (tradeShown) {
					// The demo's music holds the field's, as a battle's does.
					cue.battle = trade->screen()->music;
					cue.cries.insert(cue.cries.end(), trade->cries().begin(), trade->cries().end());
				}
				if (evolutionStepped && evolution->screen()) {
					// The scene's music holds the field's; none plays once B has stopped it.
					cue.battle = evolution->music();
					cue.paused = cue.paused || !cue.battle;
					cue.cries.insert(cue.cries.end(), evolution->cries().begin(), evolution->cries().end());
				}
				if (battleStepped) {
					apps::AudioCues::addBattleCries(game, battle->cries(), cue);
					cue.lowHp = battle->lowHp();
					cue.panned.insert(cue.panned.end(), battle->panned().begin(), battle->panned().end());
					cue.stoppedSounds.insert(cue.stoppedSounds.end(), battle->stopped().begin(), battle->stopped().end());
				}
				speaker.hear(cue);
			}
			auto scene = sceneNow();
			if (!scene) {
				return failed(scene.error().message);
			}
			if (game.scriptError() != scriptError) {
				scriptError = game.scriptError();
				notices->tell("a script was dropped: " + scriptError, WentOn::Here, platform::Window::now());
			}
			if (auto drawn = renderer->draw(notices->over(*renderer, *scene, platform::Window::now())); !drawn) {
				return failed(drawn.error().message);
			}
			constexpr std::uint64_t kLastGoodSteps = 60;
			if (fieldStepped && steps >= lastGoodStep + kLastGoodSteps && !battle->active(game) &&
				game.scripts().contexts.empty() && game.state().motion == sim::Motion::Stand && !sim::passing(game.state()) &&
				!notices->showing(platform::Window::now())) {
				lastGood = game.save();
				lastGoodStep = steps;
			}
			++steps;
			running = quitAfter == 0 || steps < quitAfter;
		}
		if (due == 0) {
			// Nothing stepped: the picture still shows where the player is, as after a reload, or the controls screen.
			auto scene = controlsView->open() ? controlsView->scene(*renderer) : sceneNow();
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
