# Capabilities

Several sessions work on this project at once, each in its own worktree. One capability has one session at a time:
whoever takes it, with `tools/claim.py`, before researching, planning or writing anything in it.

    tools/claim.py board                           who holds what
    tools/claim.py take NAME "what you will do"    refused if another holds it, or the goal is about what another holds
    tools/claim.py share NAME BRANCH PATH...       the holder lets another branch change these files
    tools/claim.py unshare NAME BRANCH             and takes that back
    tools/claim.py release NAME                    once the work is on main, or with --abandon
    tools/claim.py guard                           whether your changes are in what you hold

- **Refused?** Do not build it under another name. Ask the holder for what you need, and do something else.
- **Need a few of another's files?** Ask the holder to `share` them with your branch. They stay theirs; a guest's
  changes pass `guard` only for the files shared. The holder's `release` ends the sharing too.
- **Nothing fits?** Add a row first, on main if you can, so that others see it. A file belongs to one capability.
- A holder is a branch. Claims are in the shared git directory, so every worktree sees them at once; they are not committed.
- The gate and, in Claude Code, a hook after each command run `guard`. Only with more than one worktree: a lone clone
  needs no claims. Files that a merge brings in do not count.
- `tools/claim.py break NAME "the user's words"` ends another's claim. Only the user decides that. It is logged.

Words: a goal is about a capability if it has all the words of one of its entries, each as the start of a word.
Paths: `*` matches anything. Files under `shared` need no claim: change few lines, and expect conflicts when you rebase.

| Capability | Words | Paths |
|---|---|---|
| shared | | README.md AGENTS.md CLAUDE.md docs/architecture.md docs/open-items.md docs/capabilities.md docs/re/README.md docs/design/pc.md docs/design/scripting.md docs/backlog.md LICENSE CMakeLists.txt tools/size_limits.txt |
| tooling | gate, hook, claim, commit message, style lint | tools/check.py tools/command_refs.py tools/test_command_refs.py tools/style.py tools/style_baseline.json tools/commit_msg.py tools/claim.py tools/build_env.sh tools/fetch.py cmake/* tools/test_*.py .githooks/* .claude/settings.json .gitignore .clang-format |
| harness | harness, emulator, desmume, melonds | docs/harness.md tools/harness/bootstrap.sh tools/harness/run.sh tools/harness/pin.env tools/harness/nds.py tools/harness/test_nds.py tools/harness/smoke.py tools/harness/speed.py tools/harness/make_states.py tools/harness/compare_zone.py tools/harness/zone_camera.py tools/harness/patches/* |
| rom | rom header, file table, overlay, archive | docs/re/rom.md docs/re/archives.md docs/re/files.md src/rom/* src/fs/* tests/rom_test.cpp tests/fs_test.cpp tests/rom_fixture.h tools/re/ndsfs.py tools/re/test_ndsfs.py tools/re/check_rom.py tools/re/check_archives.py tools/re/check_compression.py tools/re/survey_files.py |
| rng | rng, random, encounter rate, seed | docs/re/rng.md docs/re/encounters.md src/sim/rng.* src/sim/encounter.* tools/harness/rng_* tests/rng_test.cpp |
| renderer | vulkan, opengl, renderer, shader, screen layout, window, pacing, speed | src/render/* src/platform/* src/apps/pattern* src/apps/pt_view* src/apps/pt_bench* src/apps/pt_model* tests/render_test.cpp tests/pacing_test.cpp tools/bench.py |
| controls | keyboard, gamepad, controls, touch, Pokétch | src/input/* src/apps/pointing* tests/pointing* src/apps/pt_controls* src/apps/controls_screen* tests/controls_test.cpp tests/controls_screen_test.cpp docs/design/controls.md docs/design/poketch.md src/sim/watch* src/apps/poketch* tests/watch_test.cpp tests/poketch* tools/re/check_poketch.py tools/harness/poketch_checks.py tools/harness/lower_screen_prompts.py tools/harness/poketch_colours.py tools/harness/poketch_places.py tools/harness/poketch_given.py docs/re/poketch-art.md |
| scripting | lua, script reload, scenario | src/lua/* scripts/pattern/* scripts/busy/* tests/scenarios/* tests/lua_test.cpp tools/scenario.py |
| evolution | evolution, evolve, evolves | docs/re/evolution.md src/sim/evolution* src/apps/evolution* tests/evolution* tools/harness/evolution_* |
| encounters | encounter table, species data, base stats | docs/re/encounter-tables.md docs/re/species.md tools/re/check_encounters.py tools/re/check_species.py src/formats/encounters.* src/formats/species.* tests/encounters_test.cpp tests/species_test.cpp |
| cache | cache, user directory, settings | src/user/* src/cache/* tests/cache_test.cpp tests/user_test.cpp |
| models | model, texture, 3d animation, nitro | docs/re/models.md docs/re/textures.md docs/re/animations-3d.md src/formats/model* src/convert/model* src/convert/texture* tests/model_test.cpp tests/texture_test.cpp tests/model_fixture.h tools/re/check_models.py tools/re/check_textures.py tools/harness/model_* |
| text | text, message, character encoding | docs/re/text.md src/formats/text* tests/text_test.cpp tools/re/check_text.py tools/re/dump_text.py |
| maps | map, world grid, terrain, collision, height | docs/re/maps.md src/formats/map* tests/map_test.cpp tools/re/check_maps.py |
| events | event data, game script, script command, flags, variables | docs/re/events.md docs/re/game-scripts.md docs/re/script-commands/* src/formats/event* src/formats/gamescript* tests/event_test.cpp tests/gamescript_test.cpp tools/re/check_events.py tools/re/check_game_scripts.py tools/re/survey_script_commands.py tools/re/rank_refused.py |
| graphics-2d | tiles, palette, screen, cell, sprite, 2d animation | src/apps/pt_g2d* docs/re/graphics-2d.md src/formats/g2d* src/convert/g2d* tests/g2d_test.cpp tools/re/check_g2d.py |
| sound | sound, sequence, music, wave, bank | docs/re/sound.md src/formats/sound* src/audio/* tests/sound_* tests/audio_test.cpp src/apps/pt_listen* tools/re/check_sound.py |
| overworld-view | draw a zone, overworld scene, field camera | src/assets/zone* src/apps/pt_zone* src/apps/play* tests/zone_test.cpp tests/play*_test.cpp tests/play.h docs/design/overworld-view.md docs/design/play.md tools/harness/character_looks.py tools/harness/character_frames.py tools/harness/character_cycle.py tools/harness/message_pages.py tools/harness/message_frame.py tools/harness/message_names.py docs/re/looks.md |
| battle-data | moves, items, trainers, type chart, battle script | docs/re/moves.md docs/re/move-animations.md tools/re/check_move_animation.py docs/re/items.md docs/re/trainers.md docs/re/battle-scripts.md src/formats/move* src/formats/item* src/formats/trainer* src/formats/battlescript* tests/battledata_test.cpp tools/re/check_battle_data.py tools/re/check_battle_scripts.py |
| battle | battle state, enemy choice, force enemy, damage, turn order, wild battle hand-off | docs/re/battle.md docs/re/battle-moves.md docs/re/battle-moves-2.md docs/re/battle-doubles.md tools/harness/battle_* tools/harness/test_battle_replay.py src/sim/battle* src/sim/wild* tests/battle_state_test.cpp tests/battle_damage_test.cpp tests/battle_party_test.cpp tests/battle_effects* tests/battle_ai_test.cpp tests/battle_play_on_test.cpp tests/battle_turn* tests/battle_fixture.h tests/record_format.h tests/battle_doubles* docs/design/battle-engine.md tests/wild_* |
| time-machine | time machine, rewind, incident, input record, replay an incident | docs/design/time-machine.md src/apps/time_machine* src/apps/incident* tests/time_machine_test.cpp tests/incident_test.cpp |
| battle-view | draw a battle, battle screen, battle menu, hp bar, battle sprite | docs/design/battle-view.md src/assets/battle_* src/apps/battle_view* src/apps/battle_screen* src/apps/pt_battle* src/apps/pt_play* tests/battle_view_test.cpp tests/battle_screen* tools/harness/view_battle_* |
| field-menus | yes/no menu, signboard, field menu, party screen | docs/design/field-menus.md src/apps/field_menu* src/apps/menu_draw* src/apps/menu_window* src/apps/party_screen* src/apps/party_give* src/apps/party_medicine* src/apps/swirl_screen* src/apps/phrase_screen* src/apps/phrase_view* src/apps/autograph_* src/apps/scratch_* src/apps/touch_answers* src/sim/scratch_cards* tests/scratch_* src/apps/hatch_screen* tests/hatch_screen_test.cpp src/apps/move_learn* tests/move_learn* src/apps/fame_screen* src/apps/credits_screen* tests/fame_screen_test.cpp tests/credits_screen_test.cpp tests/phrase_screen_test.cpp tests/autograph_screen_test.cpp src/sim/medicine* src/sim/machine* src/sim/legend_scene* tests/legend_scene_test.cpp src/apps/party_machine* tools/harness/bag_tm_friendship.py tests/machine_test.cpp tests/swirl_screen_test.cpp src/apps/pt_menu* tests/field_menu* tests/medicine_test.cpp tools/harness/menu_* tools/harness/party_give* tools/harness/bag_use* |
| honey-trees | the honey trees (commands 295-298) | src/sim/honey* tests/honey* tools/harness/honey_* |
| pocket-screen | pocket screen, pocket list | docs/design/pocket-screen.md src/apps/pocket_screen* tests/pocket_screen_test.cpp tools/harness/pockets_* |
| shop-screen | mart screen, shop screen, buy and sell | docs/design/shop-screen.md src/apps/shop_screen* src/sim/mart* tests/shop_screen_test.cpp tests/mart_test.cpp tools/harness/shop_* |
| starter-screen | starter screen, starter choice, briefcase | docs/design/starter-screen.md src/apps/starter_screen* src/apps/pt_starter* tests/starter_screen_test.cpp tools/harness/starter_* |
| pokedex-view | pokedex screen, dex page, list page, entry page | docs/design/pokedex-screen.md src/apps/dex_screen* tests/dex_screen_test.cpp tools/harness/dexscreen_* |
| trainer-card | trainer card, card screen, badges case, signature | docs/design/trainer-card.md docs/re/trainer-card.md src/apps/card_screen* src/sim/card* tests/card_screen_test.cpp tests/card_test.cpp tools/harness/card_* |
| records-screen | records screen, frontier record, tower record | docs/design/records-screen.md src/apps/records_screen* tests/records_screen_test.cpp tools/harness/records_* |
| options | options menu, its settings and what each changes | docs/design/options.md docs/re/options.md src/apps/options_screen* src/sim/options* tests/options_screen_test.cpp tests/options_test.cpp tools/harness/options_* |
| title-screen | title screen, main menu, continue, new game's name and gender options | docs/design/title-screen.md src/apps/title_screen* src/apps/pt_title* tests/title_screen_test.cpp tools/harness/title_* |
| intro | intro, professor's talk, naming screen, name entry | docs/re/intro.md docs/design/intro.md src/apps/naming_screen* src/apps/intro* tests/naming_screen_test.cpp tests/intro_test.cpp tools/harness/intro_* |
| play-audio | audio in play, audio device, jingle | docs/design/play-audio.md src/apps/game_audio* tests/game_audio* tools/harness/audio_* |
| saves | battery save, save file, checksum, party, bag | docs/re/saves.md src/formats/save* tests/save_test.cpp tests/save_halves_test.cpp tests/save_sections_test.cpp tests/save_fixture.h tools/harness/save_* src/sim/bag* tests/bag_test.cpp src/apps/pt_save_edit.cpp docs/re/new-game.md src/sim/new_game* src/apps/pt_new_game* src/apps/pt_new_save* tests/new_game_test.cpp src/sim/form* tests/form_test.cpp |
| berries | berry patch, berry growth, game clock, state clock, day and night | docs/design/berries.md src/sim/berries* src/sim/clock* src/formats/berries* tests/berries_test.cpp tests/clock_test.cpp tools/harness/berry_* tools/re/check_berries.py |
| field-move-view | cut-in, field move picture, tree break, rock break, surfing player, reflection | docs/design/field-moves.md docs/re/field-moves.md src/apps/cut_in* src/apps/field_effect* tests/cut_in_test.cpp tests/field_effect_test.cpp tools/harness/cutin_* tools/harness/break_* tools/harness/surf_* tools/harness/reflect* |
| field-sim | field simulation, player movement, walk, warp, tile collision, trainer sight | docs/re/field-movement.md docs/re/trainer-sight.md docs/re/boulder-holes.md docs/re/ice-and-snow.md docs/re/talking.md docs/re/map-load.md docs/re/movement-kinds.md src/sim/field* src/sim/eggs* scripts/field/* tests/field_test* tests/field_fixture.h tests/eggs_test.cpp tools/harness/field_* tools/harness/person_heights.py tools/harness/entry_moves.py tools/harness/warp_shared_tile.py |
| script-runner | run game script, script interpreter, script flow, the Day Care | src/script/* src/sim/day_care* tests/day_care* tools/harness/day_care_* scripts/events/* tests/script_test* tests/script_world_test.cpp tests/script_fixture.h docs/design/script-runner.md tools/harness/script_* |
| contest-sim | contest, contest stage, dressing, visual, dance, acting, judging, contest results | docs/design/contest.md docs/re/contest* src/sim/contest* tests/contest* tools/harness/contest_* src/apps/contest* |
| pokedex | pokedex, dex entry, dex order, national dex, seen and caught | docs/re/pokedex.md src/formats/dex* src/sim/dex* tests/dex_test.cpp tools/re/check_dex.py tools/harness/dex_* |
| trade | in-game trade, trade record, trade demo | docs/re/trade.md docs/design/trade.md src/formats/trade* src/sim/trade* src/apps/trade_screen* tests/trade_test.cpp tests/trade_screen_test.cpp tools/re/check_trade.py tools/harness/trade_* |
| town-map | town map, fly destination | docs/re/town-map.md docs/design/town-map.md src/apps/town_map* src/formats/town_map* tests/town_map_test.cpp tools/harness/town_map_* tools/re/check_town_map.py |
| packaging | release build, flatpak, bundle, steam deck | packaging/* tools/package.py tools/packaging/* .github/workflows/* docs/design/release.md src/apps/rom_pick* tests/rom_pick_test.cpp |
| frontier | battle frontier, frontier script, frontier facility | docs/re/frontier* docs/design/frontier* src/formats/frontier* src/frontier/* tests/frontier* tools/re/check_frontier* tools/harness/frontier_* src/apps/story_frontier* src/apps/pt_frontier* |
| distortion-world | distortion world, torn world, plane change | docs/re/distortion-world* docs/design/distortion-world* src/formats/tornworld* src/sim/distortion* tests/distortion* tests/tornworld* tools/re/check_tornworld* tools/harness/distortion_* src/apps/pt_walk_distortion* |
| map-blocks | map-block kind, gym puzzle, Canalave lifts, Hearthome dark rooms, Veilstone bags | docs/re/map-blocks* docs/design/map-blocks* src/sim/map_block* tests/map_block* tools/harness/map_block_* |
| story-report | story order, refusal report by place | src/apps/pt_story* docs/re/story-order.md tools/harness/story_* |
| boxes | pc box, box storage, deposit, withdraw, release a Pokémon | docs/re/boxes* docs/design/boxes* src/sim/boxes* src/apps/box_screen* src/apps/box_view* tests/boxes* tests/box_screen* tools/harness/box_* |
