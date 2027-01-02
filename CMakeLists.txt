cmake_minimum_required(VERSION 3.25)
project(pokemon_platinum_pc LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(PT_SANITIZE "Build with address and undefined-behaviour sanitizers" OFF)
# Every worktree compiles the same sources, so one ccache serves them all: paths are taken relative to the source tree,
# and the build directory is not hashed. Its folder comes from CCACHE_DIR, which tools/build_env.sh shares.
find_program(PT_CCACHE ccache)
if(PT_CCACHE)
	set(CMAKE_CXX_COMPILER_LAUNCHER "${PT_CCACHE}" "base_dir=${CMAKE_SOURCE_DIR}" "hash_dir=false")
endif()

add_library(pt_options INTERFACE)
target_compile_options(pt_options INTERFACE
	-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Werror)
if(PT_SANITIZE)
	# -O1: without it the sanitized programs are nearly three times the size, slow to link, and the tests take about three
	# times as long. Frame pointers keep the sanitizers' stacks whole.
	target_compile_options(pt_options INTERFACE -O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all)
	target_link_options(pt_options INTERFACE -fsanitize=address,undefined)
endif()
enable_testing()

# The player's ROM: the cartridge image, its file tree and archives (docs/re/rom.md, archives.md).
add_library(pt_rom STATIC src/rom/rom.cpp)
target_include_directories(pt_rom PUBLIC src)
target_link_libraries(pt_rom PUBLIC pt_options)
# Game formats parsed into plain values: models, texture sets, joint animation, 2D files (docs/re/models.md and beside it).
add_library(pt_formats STATIC src/formats/model_container.cpp src/formats/model_texture.cpp src/formats/moving_texture.cpp src/formats/model.cpp
	src/formats/model_animation.cpp src/formats/picture_keys.cpp src/formats/g2d.cpp src/formats/particles.cpp)
target_link_libraries(pt_formats PUBLIC pt_rom)
foreach(name model texture moving_texture g2d)
	add_executable(${name}_test tests/${name}_test.cpp)
	target_link_libraries(${name}_test PRIVATE pt_convert pt_fs)
	add_test(NAME ${name} COMMAND ${name}_test)
endforeach()

# Converted assets: models as triangles posed by their nodes, textures and 2D files as RGBA (docs/re/models.md,
# textures.md, graphics-2d.md).
add_library(pt_convert STATIC src/convert/model.cpp src/convert/texture.cpp src/convert/g2d.cpp)
target_link_libraries(pt_convert PUBLIC pt_formats pt_cache)

# Where the player's files live, and converted assets kept between runs (docs/architecture.md D16, D17).
add_library(pt_user STATIC src/user/directories.cpp)
target_include_directories(pt_user PUBLIC src)
target_link_libraries(pt_user PUBLIC pt_options)
add_library(pt_cache STATIC src/cache/sha256.cpp src/cache/store.cpp)
target_include_directories(pt_cache PUBLIC src)
target_link_libraries(pt_cache PUBLIC pt_options)
add_executable(user_test tests/user_test.cpp)
target_link_libraries(user_test PRIVATE pt_user)
add_test(NAME user COMMAND user_test)
add_executable(cache_test tests/cache_test.cpp)
target_link_libraries(cache_test PRIVATE pt_cache)
add_test(NAME cache COMMAND cache_test)
add_library(pt_fs STATIC src/fs/archive.cpp src/fs/tree.cpp)
target_link_libraries(pt_fs PUBLIC pt_rom)
add_executable(rom_test tests/rom_test.cpp)
target_link_libraries(rom_test PRIVATE pt_rom)
add_test(NAME rom COMMAND rom_test)
# Set PT_ROM to the player's ROM to have fs_test read every archive of it as well.
add_executable(fs_test tests/fs_test.cpp)
target_link_libraries(fs_test PRIVATE pt_fs)
add_test(NAME fs COMMAND fs_test)
# Message banks and the font (docs/re/text.md).
add_library(pt_text STATIC src/formats/text.cpp)
target_link_libraries(pt_text PUBLIC pt_rom)
add_executable(text_test tests/text_test.cpp)
target_link_libraries(text_test PRIVATE pt_text pt_fs)
add_test(NAME text COMMAND text_test)
# Map blocks, grids and areas (docs/re/maps.md).
add_library(pt_map STATIC src/formats/map.cpp src/formats/area_light.cpp)
target_link_libraries(pt_map PUBLIC pt_rom)
add_executable(map_test tests/map_test.cpp)
target_link_libraries(map_test PRIVATE pt_map pt_fs)
add_test(NAME map COMMAND map_test)
add_executable(field_light_test tests/field_light_test.cpp)
target_link_libraries(field_light_test PRIVATE pt_assets)
add_test(NAME field_light COMMAND field_light_test)
# Encounter records, the zone table and species data (docs/re/encounter-tables.md, species.md).
add_library(pt_species STATIC src/formats/encounters.cpp src/formats/meeting_days.cpp src/formats/roamer_ways.cpp
	src/formats/species.cpp)
target_link_libraries(pt_species PUBLIC pt_rom)
add_executable(encounters_test tests/encounters_test.cpp)
target_link_libraries(encounters_test PRIVATE pt_species pt_fs)
add_test(NAME encounters COMMAND encounters_test)
add_executable(species_test tests/species_test.cpp)
target_link_libraries(species_test PRIVATE pt_species pt_fs)
add_test(NAME species COMMAND species_test)
# The Pokédex's lists and what its screen lists (docs/re/pokedex.md).
add_library(pt_dex STATIC src/formats/dex.cpp)
target_link_libraries(pt_dex PUBLIC pt_rom)
add_library(pt_dex_list STATIC src/sim/dex.cpp)
target_link_libraries(pt_dex_list PUBLIC pt_dex)
add_executable(dex_test tests/dex_test.cpp)
target_link_libraries(dex_test PRIVATE pt_dex_list pt_fs)
add_test(NAME dex COMMAND dex_test)
# Zone events and the game's scripts (docs/re/events.md, game-scripts.md).
add_library(pt_events STATIC src/formats/event.cpp src/formats/gamescript.cpp)
target_link_libraries(pt_events PUBLIC pt_rom)
add_executable(event_test tests/event_test.cpp)
target_link_libraries(event_test PRIVATE pt_events pt_fs)
add_test(NAME event COMMAND event_test)
add_executable(gamescript_test tests/gamescript_test.cpp)
target_link_libraries(gamescript_test PRIVATE pt_events pt_fs)
add_test(NAME gamescript COMMAND gamescript_test)
# The Distortion World's field data (docs/re/distortion-world.md).
add_library(pt_tornworld STATIC src/formats/tornworld.cpp)
target_link_libraries(pt_tornworld PUBLIC pt_rom)
add_executable(tornworld_test tests/tornworld_test.cpp)
target_link_libraries(tornworld_test PRIVATE pt_tornworld pt_fs)
add_test(NAME tornworld COMMAND tornworld_test)
# The Battle Frontier's scripts and scenes (docs/re/frontier-scripts.md).
add_library(pt_frontier_formats STATIC src/formats/frontier_script.cpp src/formats/frontier_sets.cpp)
target_link_libraries(pt_frontier_formats PUBLIC pt_rom)
add_executable(frontier_script_test tests/frontier_script_test.cpp)
target_link_libraries(frontier_script_test PRIVATE pt_frontier_formats pt_fs)
add_test(NAME frontier_script COMMAND frontier_script_test)
add_executable(frontier_sets_test tests/frontier_sets_test.cpp)
target_link_libraries(frontier_sets_test PRIVATE pt_frontier_formats pt_fs)
add_test(NAME frontier_sets COMMAND frontier_sets_test)
add_executable(frontier_tower_test tests/frontier_tower_test.cpp)
target_link_libraries(frontier_tower_test PRIVATE pt_frontier)
add_test(NAME frontier_tower COMMAND frontier_tower_test)
add_executable(frontier_factory_test tests/frontier_factory_test.cpp)
target_link_libraries(frontier_factory_test PRIVATE pt_frontier pt_fs)
add_test(NAME frontier_factory COMMAND frontier_factory_test)
add_executable(frontier_castle_test tests/frontier_castle_test.cpp)
target_link_libraries(frontier_castle_test PRIVATE pt_frontier pt_fs)
add_test(NAME frontier_castle COMMAND frontier_castle_test)
add_executable(frontier_arcade_test tests/frontier_arcade_test.cpp)
target_link_libraries(frontier_arcade_test PRIVATE pt_frontier pt_fs)
add_test(NAME frontier_arcade COMMAND frontier_arcade_test)
add_executable(frontier_text_test tests/frontier_text_test.cpp)
target_link_libraries(frontier_text_test PRIVATE pt_frontier)
add_test(NAME frontier_text COMMAND frontier_text_test)
add_executable(frontier_effects_test tests/frontier_effects_test.cpp)
target_link_libraries(frontier_effects_test PRIVATE pt_frontier)
add_test(NAME frontier_effects COMMAND frontier_effects_test)
add_executable(frontier_screen_test tests/frontier_screen_test.cpp)
target_link_libraries(frontier_screen_test PRIVATE pt_frontier)
add_test(NAME frontier_screen COMMAND frontier_screen_test)
# The honey trees (docs/re/script-commands/200-299.md, Commands 295-298).
add_library(pt_honey STATIC src/sim/honey.cpp)
target_link_libraries(pt_honey PUBLIC pt_rom pt_fs)
add_executable(honey_test tests/honey_test.cpp)
target_link_libraries(honey_test PRIVATE pt_honey)
add_test(NAME honey COMMAND honey_test)
# What the player's journal keeps (docs/re/saves.md, The journal).
add_library(pt_journal STATIC src/script/journal.cpp)
target_link_libraries(pt_journal PUBLIC pt_rom)
add_executable(journal_test tests/journal_test.cpp)
target_link_libraries(journal_test PRIVATE pt_journal)
add_test(NAME journal COMMAND journal_test)
# Running the game's scripts: contexts, variables, flags and command meanings (docs/design/script-runner.md).
add_library(pt_script STATIC src/script/state.cpp src/script/state_contexts.cpp src/script/state_frontier.cpp src/script/state_castle.cpp src/script/state_arcade.cpp src/script/state_facility_battle.cpp src/script/state_items.cpp
	src/script/state_screens.cpp src/script/state_ribbons.cpp src/script/state_records.cpp src/script/runner.cpp src/script/command_parts.cpp
	src/script/commands.cpp src/script/commands_sound.cpp src/script/commands_text.cpp src/script/commands_menu.cpp
	src/script/commands_buffer.cpp src/script/commands_money.cpp src/script/commands_people.cpp
	src/script/commands_field.cpp src/script/commands_party.cpp src/script/commands_save.cpp
	src/script/commands_day_care.cpp
	src/script/commands_frontier.cpp src/script/commands_facilities.cpp src/script/commands_points.cpp src/script/commands_tower.cpp src/script/tower_records.cpp src/script/tower_team.cpp src/script/commands_records.cpp src/script/commands_berries.cpp src/script/commands_ribbons.cpp src/script/commands_tutors.cpp src/script/sizes.cpp
	src/script/commands_gifts.cpp src/script/commands_shops.cpp src/script/commands_keys.cpp src/script/commands_map.cpp src/script/map_block_bytes.cpp
	src/script/commands_tv.cpp src/script/commands_groups.cpp src/script/commands_link.cpp src/script/commands_chatot.cpp src/script/commands_tv_set.cpp src/script/commands_underground.cpp src/script/commands_dex.cpp src/script/phrase_words.cpp src/script/tram.cpp src/script/sail.cpp src/script/interview.cpp src/script/state_mail.cpp src/script/state_capsules.cpp
	src/script/commands_battle.cpp src/script/commands_honey.cpp src/script/shop.cpp src/script/score.cpp src/script/looks.cpp
	src/script/contest.cpp src/script/commands_contest.cpp)
target_link_libraries(pt_script PUBLIC pt_journal pt_events pt_sound pt_battledata pt_frontier_formats pt_watch)
# The Battle Frontier's script engine (docs/re/frontier-scripts.md).
add_library(pt_frontier STATIC src/frontier/engine.cpp src/frontier/facility.cpp src/frontier/castle.cpp src/frontier/castle_screens.cpp
	src/frontier/arcade.cpp src/frontier/arcade_board.cpp src/frontier/commands_arcade.cpp
	src/frontier/commands_castle.cpp src/frontier/commands_flow.cpp src/frontier/commands_scene.cpp
	src/frontier/animations.cpp src/frontier/commands_tower.cpp src/frontier/commands_factory.cpp src/frontier/factory.cpp
	src/frontier/commands_text.cpp src/frontier/commands_effects.cpp
	src/frontier/factory_screen.cpp src/frontier/commands_saves.cpp)
target_link_libraries(pt_frontier PUBLIC pt_script pt_frontier_formats pt_formats pt_fs pt_player_options)
add_executable(frontier_engine_test tests/frontier_engine_test.cpp)
target_link_libraries(frontier_engine_test PRIVATE pt_frontier pt_fs)
add_test(NAME frontier_engine COMMAND frontier_engine_test)
add_executable(script_test tests/script_test.cpp tests/script_test_flow1.cpp tests/script_test_flow2.cpp
	tests/script_test_flow3.cpp tests/script_test_flow4.cpp tests/script_test_flow5.cpp tests/script_test_flow6.cpp tests/script_test_tv.cpp tests/script_test_link.cpp
	tests/script_test_bag1.cpp tests/script_test_bag2.cpp tests/script_test_bag3.cpp tests/script_test_bag4.cpp tests/script_test_bag5.cpp tests/script_test_bag6.cpp tests/script_test_bag7.cpp tests/script_test_facilities.cpp
	tests/script_test_rom.cpp)
target_link_libraries(script_test PRIVATE pt_script pt_fs pt_trade)
add_test(NAME script COMMAND script_test)
add_executable(script_world_test tests/script_world_test.cpp)
target_link_libraries(script_world_test PRIVATE pt_script pt_fs pt_trade)
add_test(NAME script_world COMMAND script_world_test)

# Moves, items, the type table, trainers and their parties, and battle scripts (docs/re/moves.md, items.md,
# trainers.md, battle-scripts.md), and the move animations' sounds (move-animations.md).
add_library(pt_battledata STATIC src/formats/move.cpp src/formats/item.cpp src/formats/trainer.cpp
	src/formats/battlescript.cpp src/formats/move_animation.cpp)
target_link_libraries(pt_battledata PUBLIC pt_rom)
add_executable(battledata_test tests/battledata_test.cpp)
target_link_libraries(battledata_test PRIVATE pt_battledata pt_fs)
add_test(NAME battledata COMMAND battledata_test)
# The particle files' reader (docs/re/particles.md).
add_executable(particles_test tests/particles_test.cpp)
target_link_libraries(particles_test PRIVATE pt_formats pt_fs)
add_test(NAME particles COMMAND particles_test)
# The pictures of the move animations (docs/design/move-pictures.md).
add_library(pt_move_pictures STATIC src/apps/move_pictures.cpp src/apps/move_pictures_background.cpp
	src/apps/move_pictures_copies.cpp src/apps/move_pictures_doubles.cpp src/apps/move_pictures_emitters.cpp
	src/apps/move_pictures_flat.cpp src/apps/move_pictures_flat_signs.cpp src/apps/move_pictures_tasks.cpp
	src/apps/move_pictures_motion.cpp src/apps/move_pictures_particles.cpp src/apps/move_pictures_poses.cpp src/apps/move_pictures_tables.cpp
	src/apps/move_pictures_water.cpp)
target_link_libraries(pt_move_pictures PUBLIC pt_battledata pt_formats)
add_executable(move_pictures_test tests/move_pictures_test.cpp)
target_link_libraries(move_pictures_test PRIVATE pt_move_pictures pt_fs)
add_test(NAME move_pictures COMMAND move_pictures_test)
add_executable(move_pictures_motion_test tests/move_pictures_motion_test.cpp)
target_link_libraries(move_pictures_motion_test PRIVATE pt_move_pictures pt_fs)
add_test(NAME move_pictures_motion COMMAND move_pictures_motion_test)
add_executable(move_pictures_flat_test tests/move_pictures_flat_test.cpp)
target_link_libraries(move_pictures_flat_test PRIVATE pt_move_pictures pt_fs)
add_test(NAME move_pictures_flat COMMAND move_pictures_flat_test)
add_executable(move_pictures_copies_test tests/move_pictures_copies_test.cpp)
target_link_libraries(move_pictures_copies_test PRIVATE pt_move_pictures pt_fs)
add_test(NAME move_pictures_copies COMMAND move_pictures_copies_test)
# The in-game trades' records and swap (docs/re/trade.md).
# The PC's boxes and the box app's rules (docs/re/boxes.md).
add_library(pt_boxes STATIC src/sim/boxes.cpp src/sim/boxes_items.cpp)
target_link_libraries(pt_boxes PUBLIC pt_battle)
add_executable(boxes_test tests/boxes_test.cpp)
target_link_libraries(boxes_test PRIVATE pt_boxes)
add_test(NAME boxes COMMAND boxes_test)
add_library(pt_eggs STATIC src/sim/eggs.cpp src/sim/field_poison.cpp)
target_link_libraries(pt_eggs PUBLIC pt_wild)
add_executable(eggs_test tests/eggs_test.cpp)
target_link_libraries(eggs_test PRIVATE pt_eggs)
add_test(NAME eggs COMMAND eggs_test)
add_executable(field_poison_test tests/field_test_poison.cpp)
target_link_libraries(field_poison_test PRIVATE pt_eggs)
add_test(NAME field_poison COMMAND field_poison_test)
add_library(pt_watch STATIC src/script/watch.cpp src/script/watch_section.cpp)
target_include_directories(pt_watch PUBLIC src)
add_executable(watch_test tests/watch_test.cpp)
target_link_libraries(watch_test PRIVATE pt_watch)
add_test(NAME watch COMMAND watch_test)

# The contest's stage (docs/design/contest.md).
add_library(pt_contest STATIC src/sim/contest.cpp src/sim/contest_acting.cpp src/sim/contest_choice.cpp
			src/sim/contest_dance.cpp src/sim/contest_stage.cpp)
target_link_libraries(pt_contest PUBLIC pt_rom)
add_executable(contest_test tests/contest_test.cpp)
target_link_libraries(contest_test PRIVATE pt_contest)
add_test(NAME contest COMMAND contest_test)
add_executable(contest_acting_test tests/contest_acting_test.cpp)
target_link_libraries(contest_acting_test PRIVATE pt_contest)
add_test(NAME contest_acting COMMAND contest_acting_test)
add_executable(contest_choice_test tests/contest_choice_test.cpp)
target_link_libraries(contest_choice_test PRIVATE pt_contest)
add_test(NAME contest_choice COMMAND contest_choice_test)
add_executable(contest_dance_test tests/contest_dance_test.cpp)
target_link_libraries(contest_dance_test PRIVATE pt_contest)
add_test(NAME contest_dance COMMAND contest_dance_test)
add_executable(contest_stage_test tests/contest_stage_test.cpp)
target_link_libraries(contest_stage_test PRIVATE pt_contest)
add_test(NAME contest_stage COMMAND contest_stage_test)

# The berry patches (docs/design/berries.md).
add_library(pt_berries STATIC src/formats/berries.cpp src/sim/berries.cpp src/sim/clock.cpp)
target_link_libraries(pt_berries PUBLIC pt_rom pt_fs)
add_executable(berries_test tests/berries_test.cpp)
target_link_libraries(berries_test PRIVATE pt_berries)
add_test(NAME berries COMMAND berries_test)
add_executable(clock_test tests/clock_test.cpp)
target_link_libraries(clock_test PRIVATE pt_berries)
add_test(NAME clock COMMAND clock_test)
add_library(pt_trade STATIC src/formats/trade.cpp src/sim/trade.cpp src/script/tv.cpp)
target_link_libraries(pt_trade PUBLIC pt_rom pt_fs pt_wild)
add_executable(trade_test tests/trade_test.cpp)
target_link_libraries(trade_test PRIVATE pt_trade)
add_test(NAME trade COMMAND trade_test)
# The trade demo's logic (docs/design/trade.md).
add_library(pt_trade_screen STATIC src/apps/trade_screen.cpp src/apps/trade_screen_ball.cpp
			src/apps/trade_screen_flight.cpp)
target_link_libraries(pt_trade_screen PUBLIC pt_rom)
add_library(pt_trade_view STATIC src/apps/trade_screen_view.cpp src/apps/trade_screen_path.cpp
			src/apps/trade_screen_sky.cpp)
target_link_libraries(pt_trade_view PUBLIC pt_trade_screen pt_menu_draw pt_assets)
add_executable(trade_screen_test tests/trade_screen_test.cpp)
target_link_libraries(trade_screen_test PRIVATE pt_trade_play pt_trade)
target_compile_definitions(trade_screen_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME trade_screen COMMAND trade_screen_test)
set_tests_properties(trade_screen PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1;LIBGL_ALWAYS_SOFTWARE=1")
# The game's battery save: blocks, footers, checksums, block 0's fields and party entries (docs/re/saves.md).
# Set PT_SAVE to a .dsv the game wrote to read it as well.
add_library(pt_save STATIC src/formats/save.cpp src/formats/save_daycare.cpp src/formats/save_daily.cpp src/formats/save_extra.cpp src/formats/save_fame.cpp src/formats/save_halves.cpp src/formats/save_journal.cpp src/formats/save_parts.cpp src/formats/mail.cpp src/formats/save_watch.cpp
	src/formats/save_boxes.cpp)
target_link_libraries(pt_save PUBLIC pt_rom)
add_executable(save_test tests/save_test.cpp)
target_link_libraries(save_test PRIVATE pt_save)
add_test(NAME save COMMAND save_test)
add_executable(save_halves_test tests/save_halves_test.cpp)
target_link_libraries(save_halves_test PRIVATE pt_save)
add_test(NAME save_halves COMMAND save_halves_test)
add_executable(save_sections_test tests/save_sections_test.cpp)
target_link_libraries(save_sections_test PRIVATE pt_save)
add_test(NAME save_sections COMMAND save_sections_test)
add_executable(boxes_save_test tests/boxes_save_test.cpp)
target_link_libraries(boxes_save_test PRIVATE pt_save)
add_test(NAME boxes_save COMMAND boxes_save_test)
# Edits a battery save and writes it as the game would (src/apps/pt_save_edit.cpp).
add_executable(pt_save_edit src/apps/pt_save_edit.cpp)
target_link_libraries(pt_save_edit PRIVATE pt_save)
# The sound archive, and the offline sequence player (docs/re/sound.md). Set PT_ROM to read and play all of it.
add_library(pt_sound STATIC src/formats/sound.cpp)
target_link_libraries(pt_sound PUBLIC pt_rom)
add_library(pt_audio STATIC src/audio/player.cpp src/audio/recording.cpp)
target_link_libraries(pt_audio PUBLIC pt_sound)
add_executable(sound_test tests/sound_test.cpp)
target_link_libraries(sound_test PRIVATE pt_sound pt_fs)
add_test(NAME sound COMMAND sound_test)
add_executable(audio_test tests/audio_test.cpp)
target_link_libraries(audio_test PRIVATE pt_audio pt_fs)
add_test(NAME audio COMMAND audio_test)

# Graphics: Vulkan 1.3 and OpenGL 3.3, one renderer (docs/design/pc.md R4).
find_package(Vulkan REQUIRED COMPONENTS glslc)
find_package(SDL3 REQUIRED)
# Drawing without a window, for tests and the benchmark, goes through EGL.
find_package(OpenGL REQUIRED COMPONENTS EGL)
set(shader_dir ${CMAKE_BINARY_DIR}/shaders)
file(MAKE_DIRECTORY ${shader_dir})
set(shader_outputs)
foreach(shader color.vert color.frag edge.vert edge.frag)
	set(source ${CMAKE_SOURCE_DIR}/src/render/shaders/${shader})
	add_custom_command(OUTPUT ${shader_dir}/${shader}.inc
		COMMAND Vulkan::glslc --target-env=vulkan1.3 -O -mfmt=c ${source} -o ${shader_dir}/${shader}.inc
		DEPENDS ${source} VERBATIM)
	list(APPEND shader_outputs ${shader_dir}/${shader}.inc)
endforeach()
add_library(pt_render STATIC src/render/gl.cpp src/render/renderer.cpp src/render/vulkan.cpp
	src/render/vulkan_renderer.cpp src/render/vulkan_renderer_pipelines.cpp src/render/vulkan_renderer_copy.cpp ${shader_outputs})
target_include_directories(pt_render PUBLIC src PRIVATE ${shader_dir})
target_link_libraries(pt_render PUBLIC pt_options Vulkan::Vulkan PRIVATE OpenGL::EGL)

# The player's controls: actions, bindings and their file, held and pressed actions (docs/design/controls.md).
add_library(pt_input STATIC src/input/controls.cpp)
target_include_directories(pt_input PUBLIC src)
target_link_libraries(pt_input PUBLIC pt_options)
add_executable(pt_controls src/apps/pt_controls.cpp)
target_link_libraries(pt_controls PRIVATE pt_input pt_user)

add_library(pt_platform STATIC src/platform/letterbox.cpp src/platform/pacing.cpp src/platform/window.cpp
	src/platform/window_gl.cpp src/platform/window_vulkan.cpp)
target_link_libraries(pt_platform PUBLIC pt_render pt_input SDL3::SDL3)

# The stand-in simulation: a test pattern of our own until the game runs.
add_library(pt_pattern STATIC src/apps/pattern.cpp)
target_link_libraries(pt_pattern PUBLIC pt_render)


add_executable(render_test tests/render_test.cpp)
target_link_libraries(render_test PRIVATE pt_pattern pt_platform)
add_test(NAME render COMMAND render_test)
# A driver that is unloaded before the leak check makes its own lasting allocations look lost.
set_tests_properties(render PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1;LIBGL_ALWAYS_SOFTWARE=1")
add_executable(pacing_test tests/pacing_test.cpp)
target_link_libraries(pacing_test PRIVATE pt_pattern pt_platform)
add_test(NAME pacing COMMAND pacing_test)

# One model of the player's ROM at a time, converted through the cache (docs/re/models.md).
add_executable(pt_model src/apps/pt_model.cpp)
target_link_libraries(pt_model PRIVATE pt_convert pt_fs pt_user pt_platform)
# One 2D file of the player's ROM at a time: tiles, screens, cells and their animations (docs/re/graphics-2d.md).
add_executable(pt_g2d src/apps/pt_g2d.cpp)
target_link_libraries(pt_g2d PRIVATE pt_convert pt_fs pt_user pt_platform)
# A zone of the overworld as one scene, and its viewer (docs/design/overworld-view.md).
add_library(pt_assets STATIC src/assets/zone.cpp src/assets/zone_join.cpp src/assets/zone_animations.cpp src/assets/field_light.cpp src/assets/zone_camera.cpp src/assets/zone_people.cpp
            src/assets/model_parts.cpp src/assets/posed_model.cpp src/assets/battle_art.cpp)
target_link_libraries(pt_assets PUBLIC pt_convert pt_fs pt_map pt_species pt_events)
add_library(pt_zone_draw STATIC src/apps/pt_zone_draw.cpp)
target_link_libraries(pt_zone_draw PUBLIC pt_assets pt_render)
add_executable(pt_zone src/apps/pt_zone.cpp)
target_link_libraries(pt_zone PRIVATE pt_zone_draw pt_user pt_platform)
add_executable(zone_test tests/zone_test.cpp)
target_link_libraries(zone_test PRIVATE pt_assets)
add_test(NAME zone COMMAND zone_test)

# One sequence of the player's sound archive, to a WAV file or the audio device (docs/re/sound.md).
add_executable(pt_listen src/apps/pt_listen.cpp)
target_link_libraries(pt_listen PRIVATE pt_audio pt_fs SDL3::SDL3)

# Rules in Lua (docs/design/scripting.md), against Lua 5.4 and LuaJIT while the two are compared. Both come from pinned
# archives (cmake/sources.cmake); they cannot be linked into one program, so each has its own pt_lua.
include(cmake/unpack.cmake)
file(GLOB lua54_sources ${PT_SOURCE_lua}/src/*.c)
list(FILTER lua54_sources EXCLUDE REGEX "/(lua|luac)\\.c$")
add_library(pt_lua54_core STATIC ${lua54_sources})
target_include_directories(pt_lua54_core SYSTEM PUBLIC ${PT_SOURCE_lua}/src)
target_compile_options(pt_lua54_core PRIVATE -O2 -w)
include(ExternalProject)
set(luajit_library ${PT_SOURCE_luajit}/src/libluajit.a)
ExternalProject_Add(luajit_build SOURCE_DIR ${PT_SOURCE_luajit} BUILD_IN_SOURCE TRUE CONFIGURE_COMMAND ""
	BUILD_COMMAND make -C src -j4 libluajit.a BUILDMODE=static "CFLAGS=-O2"
	INSTALL_COMMAND "" BUILD_BYPRODUCTS ${luajit_library})
add_library(pt_luajit_core STATIC IMPORTED)
set_target_properties(pt_luajit_core PROPERTIES IMPORTED_LOCATION ${luajit_library})
target_include_directories(pt_luajit_core SYSTEM INTERFACE ${PT_SOURCE_luajit}/src)
target_link_libraries(pt_luajit_core INTERFACE m dl)
add_dependencies(pt_luajit_core luajit_build)
foreach(engine lua54 luajit)
	add_library(pt_${engine} STATIC src/lua/rules.cpp)
	target_include_directories(pt_${engine} PUBLIC src)
	target_link_libraries(pt_${engine} PUBLIC pt_options PRIVATE pt_${engine}_core)
	target_compile_definitions(pt_${engine} PRIVATE PT_LUAJIT=$<STREQUAL:${engine},luajit>)
	add_library(pt_pattern_rules_${engine} STATIC src/apps/pattern_rules.cpp)
	target_link_libraries(pt_pattern_rules_${engine} PUBLIC pt_pattern pt_${engine})
	add_executable(pt_bench_${engine} src/apps/pt_bench.cpp)
	target_link_libraries(pt_bench_${engine} PRIVATE pt_pattern_rules_${engine} pt_render pt_zone_draw pt_user)
	add_executable(pt_view_${engine} src/apps/pt_view.cpp)
	target_link_libraries(pt_view_${engine} PRIVATE pt_pattern_rules_${engine} pt_platform pt_user)
	add_executable(lua_test_${engine} tests/lua_test.cpp)
	target_link_libraries(lua_test_${engine} PRIVATE pt_pattern_rules_${engine})
	target_compile_definitions(lua_test_${engine} PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
	add_test(NAME lua_${engine} COMMAND lua_test_${engine})
endforeach()

# The field: the player's state and its step, the rules in Lua 5.4 (docs/re/field-movement.md).
add_library(pt_sim STATIC src/sim/field.cpp src/sim/field_save.cpp src/sim/field_rom.cpp src/sim/field_world.cpp
	src/sim/field_place.cpp src/sim/field_use.cpp src/sim/field_move.cpp src/sim/field_sight.cpp src/sim/field_holes.cpp
	src/sim/field_approach.cpp src/sim/field_own_movement.cpp src/sim/daily.cpp src/sim/field_passage.cpp src/sim/distortion.cpp src/sim/distortion_sequence.cpp
	src/sim/distortion_rom.cpp src/sim/distortion_lift.cpp src/sim/distortion_floors.cpp src/sim/map_block.cpp
	src/sim/map_block_bags.cpp src/sim/map_block_push.cpp src/sim/map_block_dark.cpp src/sim/legend_scene.cpp
	src/sim/scratch_cards.cpp src/sim/berries_watering.cpp)
target_link_libraries(pt_sim PUBLIC pt_honey pt_lua54 pt_map pt_events pt_species pt_fs pt_script pt_tornworld)
add_executable(distortion_test tests/distortion_test.cpp)
target_link_libraries(distortion_test PRIVATE pt_sim)
add_test(NAME distortion COMMAND distortion_test)
add_executable(distortion_floors_test tests/distortion_floors_test.cpp)
target_link_libraries(distortion_floors_test PRIVATE pt_sim)
add_test(NAME distortion_floors COMMAND distortion_floors_test)
add_executable(map_block_test tests/map_block_test.cpp)
target_link_libraries(map_block_test PRIVATE pt_sim)
add_test(NAME map_block COMMAND map_block_test)
add_executable(field_test tests/field_test.cpp tests/field_test_world.cpp tests/field_test_rom.cpp
	tests/field_test_moves.cpp tests/field_test_uses.cpp tests/field_test_sight.cpp tests/field_test_bridges.cpp)
target_link_libraries(field_test PRIVATE pt_sim)
add_executable(daily_test tests/daily_test.cpp)
target_link_libraries(daily_test PRIVATE pt_sim)
add_test(NAME daily COMMAND daily_test)
target_compile_definitions(field_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME field COMMAND field_test)
add_executable(field_own_movement_test tests/field_test_own_movement.cpp)
target_link_libraries(field_own_movement_test PRIVATE pt_sim)
target_compile_definitions(field_own_movement_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME field_own_movement COMMAND field_own_movement_test)
# The battle engine, by module (docs/design/battle-engine.md; docs/re/battle.md).
add_library(pt_battle STATIC src/sim/battle/state.cpp src/sim/battle/state_battler.cpp src/sim/battle/data.cpp src/sim/battle/damage.cpp
	src/sim/battle/play_on.cpp
	src/sim/battle/party.cpp src/sim/battle/effects.cpp src/sim/battle/effects_status.cpp
	src/sim/battle/effects_field.cpp src/sim/battle/effects_hit.cpp src/sim/battle/effects_touch.cpp src/sim/battle/effects_told.cpp src/sim/battle/effects_power.cpp
	src/sim/battle/effects_damage.cpp src/sim/battle/effects_conditions.cpp src/sim/battle/ai_items.cpp src/sim/battle/effects_copying.cpp
	src/sim/battle/effects_other.cpp src/sim/battle/effects_charge.cpp src/sim/battle/effects_switching.cpp src/sim/battle/effects_table.cpp
	src/sim/battle/ai.cpp src/sim/battle/ai_estimate.cpp src/sim/battle/ai_switch.cpp
	src/sim/battle/ai_measured.cpp src/sim/battle/ai_basic.cpp src/sim/battle/ai_guess.cpp
    src/sim/battle/ai_expert.cpp src/sim/battle/ai_expert_turns.cpp
	src/sim/battle/ai_expert_moves.cpp
	src/sim/battle/ai_expert_bench.cpp
	src/sim/battle/effects_turned.cpp
	src/sim/battle/ai_doubles.cpp src/sim/battle/ai_score.cpp src/sim/battle/turn.cpp
	src/sim/battle/turn_end.cpp src/sim/battle/cures.cpp src/sim/battle/held_items.cpp src/sim/battle/held_acts.cpp src/sim/battle/turn_other.cpp src/sim/battle/balls.cpp)
target_link_libraries(pt_battle PUBLIC pt_battledata pt_species pt_dex pt_fs)
foreach(module state damage party effects ai turn)
	add_executable(battle_${module}_test tests/battle_${module}_test.cpp)
	target_link_libraries(battle_${module}_test PRIVATE pt_battle pt_fs)
	add_test(NAME battle_${module} COMMAND battle_${module}_test)
endforeach()
target_sources(battle_effects_test PRIVATE tests/battle_effects_moves_test.cpp tests/battle_effects_ends_test.cpp tests/battle_effects_cures_test.cpp tests/battle_effects_halts_test.cpp tests/battle_effects_kept_test.cpp tests/battle_effects_held_test.cpp tests/battle_effects_walks_test.cpp tests/battle_effects_isles_test.cpp tests/battle_effects_guard_test.cpp
	tests/battle_effects_chances_test.cpp)
target_sources(battle_turn_test PRIVATE tests/battle_turn_actions_test.cpp tests/battle_turn_record_test.cpp)
# A double battle against a trainer (docs/re/battle-doubles.md, Double battles).
add_executable(battle_doubles_test tests/battle_doubles_test.cpp tests/battle_doubles_moves1_test.cpp
	tests/battle_doubles_moves2_test.cpp tests/battle_doubles_moves3_test.cpp tests/battle_doubles_walks_test.cpp tests/battle_doubles_record_test.cpp)
target_link_libraries(battle_doubles_test PRIVATE pt_battle)
add_test(NAME battle_doubles COMMAND battle_doubles_test)
# The grass encounter rule over the field's generator (docs/re/encounters.md).
add_library(pt_encounter STATIC src/sim/encounter.cpp src/sim/fishing.cpp src/sim/radar.cpp)
target_link_libraries(pt_encounter PUBLIC pt_species)
add_executable(rng_test tests/rng_test.cpp)
target_link_libraries(rng_test PRIVATE pt_encounter pt_fs)
add_test(NAME rng COMMAND rng_test)
add_executable(fishing_test tests/fishing_test.cpp)
target_link_libraries(fishing_test PRIVATE pt_encounter pt_battle)
add_test(NAME fishing COMMAND fishing_test)
add_library(pt_wild STATIC src/sim/wild.cpp src/sim/wild_begin.cpp src/sim/wild_choose.cpp src/sim/wild_learn.cpp src/sim/wild_save.cpp
	src/sim/bag.cpp src/sim/mailbox.cpp src/sim/ball_capsules.cpp src/sim/medicine.cpp src/sim/battle_medicine.cpp src/sim/machine.cpp src/sim/form.cpp
	src/sim/evolution.cpp src/sim/roamers.cpp
	src/sim/wild_radar.cpp)
target_link_libraries(pt_wild PUBLIC pt_battle pt_boxes pt_encounter pt_fs pt_save)
add_executable(wild_test tests/wild_test.cpp tests/wild_learn_test.cpp tests/wild_items_test.cpp tests/wild_kinds_test.cpp
	tests/wild_radar_test.cpp)
target_link_libraries(wild_test PRIVATE pt_wild)
add_test(NAME wild COMMAND wild_test)
add_executable(roamers_test tests/roamers_test.cpp)
target_link_libraries(roamers_test PRIVATE pt_wild)
add_test(NAME roamers COMMAND roamers_test)
add_executable(radar_test tests/radar_test.cpp)
target_link_libraries(radar_test PRIVATE pt_encounter)
add_test(NAME radar COMMAND radar_test)
add_executable(battle_play_on_test tests/battle_play_on_test.cpp)
target_link_libraries(battle_play_on_test PRIVATE pt_wild)
add_test(NAME battle_play_on COMMAND battle_play_on_test)
add_executable(frontier_battle_test tests/frontier_battle_test.cpp)
target_link_libraries(frontier_battle_test PRIVATE pt_wild pt_frontier)
add_test(NAME frontier_battle COMMAND frontier_battle_test)
# What play refuses, place by place in the story's order (docs/re/story-order.md).
add_executable(pt_story src/apps/pt_story.cpp src/apps/story_frontier.cpp)
target_link_libraries(pt_story PRIVATE pt_wild pt_events pt_script pt_sim pt_frontier)
add_executable(bag_test tests/bag_test.cpp)
target_link_libraries(bag_test PRIVATE pt_wild)
add_test(NAME bag COMMAND bag_test)
add_executable(legend_scene_test tests/legend_scene_test.cpp)
target_link_libraries(legend_scene_test PRIVATE pt_sim)
add_test(NAME legend_scene COMMAND legend_scene_test)
add_executable(scratch_cards_test tests/scratch_cards_test.cpp)
target_link_libraries(scratch_cards_test PRIVATE pt_sim)
add_test(NAME scratch_cards COMMAND scratch_cards_test)
add_executable(medicine_test tests/medicine_test.cpp)
target_link_libraries(medicine_test PRIVATE pt_wild)
add_test(NAME medicine COMMAND medicine_test)
add_executable(machine_test tests/machine_test.cpp)
target_link_libraries(machine_test PRIVATE pt_wild)
add_test(NAME machine COMMAND machine_test)
add_executable(form_test tests/form_test.cpp)
target_link_libraries(form_test PRIVATE pt_wild)
add_test(NAME form COMMAND form_test)
# Evolution after a battle (docs/re/evolution.md).
add_executable(evolution_test tests/evolution_test.cpp)
target_link_libraries(evolution_test PRIVATE pt_wild)
add_test(NAME evolution COMMAND evolution_test)
# The ROM remembered for a run without --rom (docs/design/release.md, The ROM).
add_executable(rom_pick_test tests/rom_pick_test.cpp src/apps/rom_pick.cpp)
target_include_directories(rom_pick_test PRIVATE src)
target_link_libraries(rom_pick_test PRIVATE SDL3::SDL3 pt_rom)
add_test(NAME rom_pick COMMAND rom_pick_test)
# The Day Care's slots, their experience and the egg's roll (script-commands/400-499.md, The Day Care).
add_library(pt_day_care STATIC src/sim/day_care.cpp src/sim/day_care_egg.cpp)
target_link_libraries(pt_day_care PUBLIC pt_battle)
add_executable(day_care_test tests/day_care_test.cpp)
target_link_libraries(day_care_test PRIVATE pt_day_care)
add_test(NAME day_care COMMAND day_care_test)

# The first playable build: the field, the zone around the player and the player (docs/design/play.md).
add_library(pt_play_core STATIC src/apps/play.cpp src/apps/play_zone_music.cpp src/apps/play_actions.cpp src/apps/play_battle.cpp
	src/apps/play_drawing.cpp src/apps/play_drawing_field.cpp src/apps/play_drawing_league.cpp src/apps/play_drawing_center.cpp src/apps/play_drawing_marks.cpp
	src/apps/play_drawing_grass.cpp src/apps/play_grass.cpp src/apps/play_drawing_shadow.cpp src/apps/play_drawing_dark.cpp
	src/apps/play_drawing_plants.cpp src/apps/play_drawing_prints.cpp src/apps/play_prints.cpp
	src/apps/play_drawing_traces.cpp src/apps/play_traces.cpp
	src/apps/play_drawing_water.cpp src/apps/play_drawing_movers.cpp src/apps/play_drawing_bags.cpp src/apps/play_drawing_floating.cpp src/apps/distortion_backdrop.cpp src/apps/play_drawing_canalave.cpp src/apps/play_sail.cpp src/apps/play_message.cpp
	src/apps/play_berries.cpp src/apps/play_roamers.cpp src/apps/play_party.cpp src/apps/play_contest.cpp
	src/apps/play_save.cpp src/apps/play_watch.cpp src/apps/play_script.cpp src/apps/play_state.cpp src/apps/play_step.cpp src/apps/play_step_end.cpp src/apps/play_tv.cpp src/apps/play_heard.cpp src/apps/play_mud.cpp src/apps/play_drop.cpp src/apps/play_fishing.cpp src/apps/play_radar.cpp src/apps/play_journal.cpp
	src/apps/play_day_care.cpp src/apps/evolution_game.cpp src/apps/play_boxes.cpp src/apps/play_mail.cpp src/apps/box_screen.cpp
	src/apps/play_distortion.cpp src/apps/play_map_block.cpp src/apps/play_start.cpp src/apps/play_frontier.cpp src/apps/play_facility.cpp)
target_link_libraries(pt_play_core PUBLIC pt_frontier pt_contest pt_berries pt_sim pt_wild pt_eggs pt_day_care pt_mart pt_assets pt_render pt_save pt_text pt_player_options pt_new_game pt_trade)
# One step of play in the window, without the window.
add_library(pt_play_steps STATIC src/apps/pt_play_steps.cpp src/apps/pt_play_hear.cpp src/apps/incident_replay.cpp
	src/apps/time_machine_memory.cpp)
target_link_libraries(pt_play_steps PUBLIC pt_battle_screen pt_evolution_play pt_field_menu pt_game_audio pt_input pt_play_core
	pt_play_notice pt_poketch_view pt_records_screen pt_shop_screen pt_starter_screen pt_time_machine pt_trade_play)
add_executable(pt_play src/apps/pt_play.cpp src/apps/pt_play_args.cpp src/apps/pt_play_still.cpp src/apps/pt_play_title.cpp
	src/apps/pt_play_incident.cpp src/apps/pt_play_window.cpp src/apps/rom_pick.cpp)
target_link_libraries(pt_play PRIVATE pt_play_steps pt_new_game pt_poketch_view pt_cut_in pt_intro_screen pt_naming_screen pt_title_screen pt_starter_screen pt_swirl_screen pt_legend_view pt_battle_screen pt_field_menu pt_shop_screen pt_records_screen pt_frontier_view pt_trade_play pt_evolution_play pt_game_audio pt_play_core pt_play_notice pt_time_machine_play pt_controls_screen pt_input pt_user pt_platform pt_rom)
# A new game's save as play writes it, for tools/harness/save_new_game_load.py (docs/re/new-game.md).
add_executable(pt_new_save src/apps/pt_new_save.cpp)
target_link_libraries(pt_new_save PRIVATE pt_play_core pt_new_game pt_rom)
# Walks the Distortion World in play from the way in to Giratina (docs/design/distortion-world.md, The walk).
add_executable(pt_walk_distortion src/apps/pt_walk_distortion.cpp)
target_link_libraries(pt_walk_distortion PRIVATE pt_play_core)
# Plays the story through by a list of goals (docs/design/story-walk.md).
add_library(pt_story_walk_core STATIC src/apps/story_walk.cpp src/apps/story_walk_fight.cpp src/apps/story_walk_ways.cpp
	src/apps/story_goals.cpp)
target_link_libraries(pt_story_walk_core PUBLIC pt_play_core pt_new_game)
add_executable(pt_walk_story src/apps/pt_walk_story.cpp)
target_link_libraries(pt_walk_story PRIVATE pt_story_walk_core pt_rom)
add_executable(story_walk_test tests/story_walk_test.cpp)
target_link_libraries(story_walk_test PRIVATE pt_story_walk_core)
target_compile_definitions(story_walk_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME story_walk COMMAND story_walk_test)
# What a mart, and command 53 with none, leave of the message box (docs/design/play.md).
add_executable(mart_box_test tests/mart_box_test.cpp)
target_link_libraries(mart_box_test PRIVATE pt_play_core)
target_compile_definitions(mart_box_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME mart_box COMMAND mart_box_test)
# The field beside the game's, with the same keys and the same generator (docs/design/story-walk.md).
add_executable(field_match_test tests/field_match_test.cpp)
target_link_libraries(field_match_test PRIVATE pt_play_core pt_new_game)
target_compile_definitions(field_match_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME field_match COMMAND field_match_test)
add_executable(play_test tests/play_test.cpp tests/play_movers_test.cpp tests/play_battle_test.cpp tests/play_berries_test.cpp tests/play_field_test.cpp tests/play_passage_test.cpp tests/play_companion_test.cpp
	tests/play_saves_test.cpp
	tests/play_screens_test.cpp tests/play_day_care_test.cpp tests/play_scripts_test.cpp tests/play_served_test.cpp tests/play_interview_test.cpp tests/play_mail_test.cpp tests/play_letters_test.cpp tests/play_hall_test.cpp tests/play_talk_test.cpp tests/play_distortion_test.cpp tests/play_capsules_test.cpp
	tests/play_map_block_test.cpp tests/play_place_test.cpp tests/play_boxes_test.cpp tests/play_frontier_test.cpp tests/play_drop_test.cpp tests/play_radar_test.cpp
	tests/play_grass_test.cpp tests/play_shadow_test.cpp tests/play_dark_test.cpp
	tests/play_prints_test.cpp tests/play_traces_test.cpp tests/play_center_test.cpp tests/play_sail_test.cpp tests/play_colors_test.cpp)
target_link_libraries(play_test PRIVATE pt_play_core pt_play_notice pt_field_menu pt_game_audio pt_swirl_screen pt_poketch_view)
target_compile_definitions(play_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
# The longest test by far, so its cases run in parts side by side. It draws on a software device too.
set(PT_PLAY_PARTS 6)
math(EXPR last_part "${PT_PLAY_PARTS} - 1")
foreach(part RANGE ${last_part})
	add_test(NAME play_${part} COMMAND play_test ${part}/${PT_PLAY_PARTS})
	set_tests_properties(play_${part} PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1;LIBGL_ALWAYS_SOFTWARE=1")
endforeach()
# A battle drawn on one screen (docs/design/battle-view.md).
add_library(pt_battle_view_core STATIC src/apps/battle_view.cpp)
target_link_libraries(pt_battle_view_core PUBLIC pt_assets pt_render pt_text)
add_library(pt_battle_screen STATIC src/apps/battle_ball.cpp src/apps/battle_opening.cpp src/apps/battle_way_in.cpp src/apps/battle_learn.cpp src/apps/battle_screen.cpp src/apps/battle_screen_next.cpp src/apps/battle_screen_double.cpp
	src/apps/battle_screen_bag.cpp src/apps/battle_screen_draw.cpp src/apps/battle_screen_play.cpp src/apps/battle_screen_trainer.cpp
	src/apps/battle_screen_turn.cpp src/apps/battle_screen_end.cpp src/apps/battle_screen_stages.cpp
	src/apps/battle_screen_halts.cpp src/apps/battle_screen_held.cpp src/apps/battle_screen_statuses.cpp src/apps/battle_screen_begins.cpp src/apps/battle_screen_aids.cpp
	src/apps/battle_screen_arrivals.cpp src/apps/battle_screen_letters.cpp src/apps/battle_screen_moves.cpp src/apps/battle_screen_doll.cpp)
target_link_libraries(pt_battle_screen PUBLIC pt_battle_view_core pt_move_pictures pt_play_core pt_pocket_screen pt_input)
target_link_libraries(pt_battle_screen PRIVATE pt_field_menu)  # trainerFront; the two libraries use each other
target_link_libraries(pt_battle_screen PRIVATE pt_game_audio)  # wildBattleMusic, by which a legend's way in is known
add_executable(battle_screen_test tests/battle_screen_test.cpp tests/battle_screen_doubles_test.cpp tests/battle_screen_rom_test.cpp
	tests/battle_screen_turn_test.cpp tests/battle_screen_forms_test.cpp tests/battle_screen_newcomer_test.cpp
	tests/battle_screen_end_test.cpp tests/battle_screen_opening_test.cpp tests/battle_screen_stages_test.cpp
	tests/battle_screen_halts_test.cpp tests/battle_screen_held_test.cpp tests/battle_screen_statuses_test.cpp tests/battle_screen_begins_test.cpp tests/battle_screen_aids_test.cpp
	tests/battle_screen_arrivals_test.cpp tests/battle_screen_letters_test.cpp tests/move_pictures_battle_test.cpp)
target_link_libraries(battle_screen_test PRIVATE pt_battle_screen)
target_compile_definitions(battle_screen_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME battle_screen COMMAND battle_screen_test)
set_tests_properties(battle_screen PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1;LIBGL_ALWAYS_SOFTWARE=1")
add_executable(battle_way_in_test tests/battle_way_in_test.cpp)
target_link_libraries(battle_way_in_test PRIVATE pt_battle_screen)
add_test(NAME battle_way_in COMMAND battle_way_in_test)
set_tests_properties(battle_way_in PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1")  # as render's
add_executable(pt_battle_view src/apps/pt_battle_view.cpp)
target_link_libraries(pt_battle_view PRIVATE pt_battle_screen)
add_executable(battle_view_test tests/battle_view_test.cpp)
target_link_libraries(battle_view_test PRIVATE pt_battle_view_core pt_text)
add_library(pt_menu_draw STATIC src/apps/menu_draw.cpp src/apps/menu_window.cpp)
target_link_libraries(pt_menu_draw PUBLIC pt_play_core)
add_library(pt_town_map STATIC src/apps/town_map.cpp)
target_link_libraries(pt_town_map PUBLIC pt_menu_draw pt_play_core pt_input)
add_executable(town_map_test tests/town_map_test.cpp)
target_link_libraries(town_map_test PRIVATE pt_town_map)
add_test(NAME town_map COMMAND town_map_test)
add_library(pt_field_menu STATIC src/apps/hall_records.cpp src/apps/hall_records_menus.cpp src/apps/ball_capsules_view.cpp src/apps/ball_capsules_screen.cpp src/apps/ball_capsules_menus.cpp src/apps/mailbox_menu.cpp src/apps/mailbox_view.cpp src/apps/mail_writer.cpp src/apps/mail_take.cpp src/apps/mail_menus.cpp
	src/apps/pointing_script.cpp src/apps/field_menu.cpp src/apps/field_menu_items.cpp src/apps/field_menu_overlays.cpp src/apps/field_menu_step.cpp src/apps/field_menu_geonet.cpp src/apps/field_menu_record.cpp src/apps/field_menu_legend.cpp src/apps/legend_shot.cpp src/apps/field_menu_scratch.cpp
	src/apps/field_menu_windows.cpp src/apps/hatch_screen.cpp src/apps/move_learn_screen.cpp src/apps/move_learn_view.cpp src/apps/contest_screen.cpp src/apps/contest_view.cpp src/apps/field_menu_contest.cpp src/apps/field_menu_team.cpp src/apps/fame_screen.cpp src/apps/fame_screen_save.cpp src/apps/credits_screen.cpp src/apps/party_screen.cpp src/apps/party_screen_contest.cpp src/apps/party_screen_team.cpp src/apps/party_give.cpp src/apps/party_member.cpp src/apps/field_menu_member.cpp
						  src/apps/party_medicine.cpp src/apps/party_machine.cpp src/apps/box_view.cpp)
target_link_libraries(pt_field_menu PUBLIC pt_town_map pt_menu_draw pt_naming_screen pt_phrase_screen pt_autograph_screen pt_scratch_screen pt_pocket_screen pt_dex_screen pt_card_screen pt_options_screen pt_play_core pt_battle_screen pt_battle_view_core pt_input)
add_library(pt_game_audio STATIC src/apps/game_audio.cpp src/apps/game_audio_speaker.cpp)
target_link_libraries(pt_game_audio PUBLIC pt_play_core pt_audio SDL3::SDL3)
add_executable(game_audio_test tests/game_audio_test.cpp)
target_link_libraries(game_audio_test PRIVATE pt_game_audio)
add_test(NAME game_audio COMMAND game_audio_test)
add_executable(game_audio_play_test tests/game_audio_play_test.cpp)
target_link_libraries(game_audio_play_test PRIVATE pt_game_audio)
target_compile_definitions(game_audio_play_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME game_audio_play COMMAND game_audio_play_test)
add_library(pt_frontier_view STATIC src/apps/play_frontier_view.cpp)
target_link_libraries(pt_frontier_view PUBLIC pt_menu_draw pt_play_core)
add_executable(pt_frontier_room src/apps/pt_frontier_room.cpp)
target_link_libraries(pt_frontier_room PRIVATE pt_frontier_view)
add_executable(frontier_view_test tests/frontier_view_test.cpp)
target_link_libraries(frontier_view_test PRIVATE pt_frontier_view)
add_test(NAME frontier_view COMMAND frontier_view_test)
add_executable(pt_menu src/apps/pt_menu.cpp src/apps/pt_menu_scenes.cpp src/apps/pt_menu_stage.cpp)
target_link_libraries(pt_menu PRIVATE pt_field_menu pt_pocket_screen pt_shop_screen pt_records_screen pt_swirl_screen)
add_executable(field_menu_test tests/field_menu_test.cpp tests/field_menu_items_test.cpp tests/field_menu_play_test.cpp
	tests/field_menu_screens_test.cpp tests/field_menu_contest_test.cpp tests/field_menu_scratch_test.cpp tests/field_menu_member_test.cpp)
target_link_libraries(field_menu_test PRIVATE pt_field_menu)
target_compile_definitions(field_menu_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME field_menu COMMAND field_menu_test)
set_tests_properties(field_menu PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1;LIBGL_ALWAYS_SOFTWARE=1")
add_library(pt_pocket_screen STATIC src/apps/pocket_screen.cpp src/apps/pocket_screen_menu.cpp)
target_link_libraries(pt_pocket_screen PUBLIC pt_menu_draw pt_input pt_wild)
add_executable(pocket_screen_test tests/pocket_screen_test.cpp)
target_link_libraries(pocket_screen_test PRIVATE pt_pocket_screen)
add_test(NAME pocket_screen COMMAND pocket_screen_test)
add_library(pt_player_options STATIC src/sim/options.cpp)
target_link_libraries(pt_player_options PUBLIC pt_rom)
add_executable(options_test tests/options_test.cpp)
target_link_libraries(options_test PRIVATE pt_player_options)
add_test(NAME options COMMAND options_test)
add_library(pt_card STATIC src/sim/card.cpp)
target_link_libraries(pt_card PUBLIC pt_save pt_dex)
add_executable(card_test tests/card_test.cpp)
target_link_libraries(card_test PRIVATE pt_card)
add_test(NAME card COMMAND card_test)
add_library(pt_card_screen STATIC src/apps/card_screen.cpp)
target_link_libraries(pt_card_screen PUBLIC pt_card pt_menu_draw pt_input pt_fs pt_text)
add_executable(card_screen_view src/apps/card_screen_view.cpp)
target_link_libraries(card_screen_view PRIVATE pt_card_screen pt_species)
add_executable(pointing_test tests/pointing_test.cpp)
target_link_libraries(pointing_test PRIVATE pt_field_menu)
add_test(NAME pointing COMMAND pointing_test)
add_executable(card_screen_test tests/card_screen_test.cpp)
target_link_libraries(card_screen_test PRIVATE pt_card_screen)
add_test(NAME card_screen COMMAND card_screen_test)
add_library(pt_options_screen STATIC src/apps/options_screen.cpp)
target_link_libraries(pt_options_screen PUBLIC pt_player_options pt_menu_draw pt_play_core)
add_executable(options_screen_view src/apps/options_screen_view.cpp)
target_link_libraries(options_screen_view PRIVATE pt_options_screen)
add_executable(options_screen_test tests/options_screen_test.cpp)
target_link_libraries(options_screen_test PRIVATE pt_options_screen pt_naming_screen)
add_test(NAME options_screen COMMAND options_screen_test)
add_library(pt_dex_screen STATIC src/apps/dex_screen.cpp src/apps/dex_screen_entry.cpp src/apps/dex_screen_area.cpp src/apps/dex_screen_size.cpp src/apps/dex_screen_weight.cpp src/apps/dex_screen_cry.cpp src/apps/dex_screen_forms.cpp)
target_link_libraries(pt_dex_screen PUBLIC pt_menu_draw pt_input pt_dex_list pt_species pt_fs)
add_executable(dex_screen_view src/apps/dex_screen_view.cpp)
target_link_libraries(dex_screen_view PRIVATE pt_dex_screen pt_assets pt_field_menu)
add_executable(dex_screen_test tests/dex_screen_test.cpp)
target_link_libraries(dex_screen_test PRIVATE pt_dex_screen)
add_test(NAME dex_screen COMMAND dex_screen_test)
add_library(pt_mart STATIC src/sim/mart.cpp)
target_link_libraries(pt_mart PUBLIC pt_wild)
add_executable(mart_test tests/mart_test.cpp)
target_link_libraries(mart_test PRIVATE pt_mart)
add_test(NAME mart COMMAND mart_test)
add_library(pt_new_game STATIC src/sim/new_game.cpp)
target_link_libraries(pt_new_game PUBLIC pt_save pt_fs pt_text)
add_executable(new_game_test tests/new_game_test.cpp)
target_link_libraries(new_game_test PRIVATE pt_new_game)
add_test(NAME new_game COMMAND new_game_test)
add_library(pt_title_screen STATIC src/apps/title_screen.cpp)
target_link_libraries(pt_title_screen PUBLIC pt_menu_draw pt_naming_screen pt_save)
add_executable(pt_title src/apps/pt_title.cpp)
target_link_libraries(pt_title PRIVATE pt_title_screen)
add_executable(title_screen_test tests/title_screen_test.cpp)
target_link_libraries(title_screen_test PRIVATE pt_title_screen)
add_test(NAME title_screen COMMAND title_screen_test)
add_library(pt_naming_screen STATIC src/apps/naming_screen.cpp)
target_link_libraries(pt_naming_screen PUBLIC pt_menu_draw pt_play_core)
# What the player is told after an error in play (docs/design/play.md, After an error).
add_library(pt_play_notice STATIC src/apps/pt_play_notice.cpp)
target_link_libraries(pt_play_notice PUBLIC pt_naming_screen)
# The time machine (docs/design/time-machine.md): its moments and incidents, then its screen in play.
add_library(pt_time_machine STATIC src/apps/time_machine.cpp src/apps/incident.cpp src/apps/incident_running.cpp)
target_link_libraries(pt_time_machine PUBLIC pt_input pt_rom pt_cache)
add_executable(time_machine_test tests/time_machine_test.cpp)
target_link_libraries(time_machine_test PRIVATE pt_time_machine_play)
add_test(NAME time_machine COMMAND time_machine_test)
add_executable(incident_test tests/incident_test.cpp)
target_link_libraries(incident_test PRIVATE pt_time_machine)
add_test(NAME incident COMMAND incident_test)
add_executable(incident_running_test tests/incident_running_test.cpp)
target_link_libraries(incident_running_test PRIVATE pt_time_machine_play)
add_test(NAME incident_running COMMAND incident_running_test)
add_library(pt_time_machine_play STATIC src/apps/time_machine_play.cpp src/apps/time_machine_screen.cpp src/apps/incident_keeper.cpp)
target_link_libraries(pt_time_machine_play PUBLIC pt_time_machine pt_battle_screen pt_field_menu pt_play_core)
add_executable(time_machine_play_test tests/time_machine_play_test.cpp)
target_link_libraries(time_machine_play_test PRIVATE pt_time_machine_play)
target_compile_definitions(time_machine_play_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME time_machine_play COMMAND time_machine_play_test)
add_executable(time_machine_replay_test tests/time_machine_replay_test.cpp)
target_link_libraries(time_machine_replay_test PRIVATE pt_play_steps pt_time_machine_play)
target_compile_definitions(time_machine_replay_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME time_machine_replay COMMAND time_machine_replay_test)
set_tests_properties(time_machine_play PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1;LIBGL_ALWAYS_SOFTWARE=1")
# Which commit an incident comes from: -DPT_COMMIT, or git's, as the build was configured.
if(NOT PT_COMMIT)
	execute_process(COMMAND git -C ${CMAKE_SOURCE_DIR} rev-parse --short=12 HEAD OUTPUT_VARIABLE PT_COMMIT
		OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
if(PT_COMMIT)
	set_source_files_properties(src/apps/time_machine_play.cpp PROPERTIES COMPILE_DEFINITIONS PT_COMMIT="${PT_COMMIT}")
endif()
add_library(pt_controls_screen STATIC src/apps/controls_screen.cpp)
target_link_libraries(pt_controls_screen PUBLIC pt_naming_screen pt_input pt_user)
add_executable(controls_screen_test tests/controls_screen_test.cpp)
target_link_libraries(controls_screen_test PRIVATE pt_controls_screen)
add_library(pt_poketch_screen STATIC src/apps/poketch_screen.cpp src/apps/poketch_faces.cpp src/apps/poketch_tools.cpp src/apps/poketch_finders.cpp src/apps/poketch_map.cpp)
target_link_libraries(pt_poketch_screen PUBLIC pt_naming_screen pt_input pt_watch pt_poketch_art)
add_library(pt_poketch_view STATIC src/apps/poketch_view.cpp)
target_link_libraries(pt_poketch_view PUBLIC pt_poketch_screen pt_play_core)
add_library(pt_poketch_art STATIC src/apps/poketch_art.cpp src/apps/poketch_places.cpp)
target_link_libraries(pt_poketch_art PUBLIC pt_formats pt_fs)
add_executable(poketch_art_test tests/poketch_art_test.cpp)
target_link_libraries(poketch_art_test PRIVATE pt_poketch_art)
add_test(NAME poketch_art COMMAND poketch_art_test)
add_executable(poketch_screen_test tests/poketch_screen_test.cpp)
target_link_libraries(poketch_screen_test PRIVATE pt_poketch_screen)
add_test(NAME poketch_screen COMMAND poketch_screen_test)
add_test(NAME controls_screen COMMAND controls_screen_test)
add_executable(naming_screen_test tests/naming_screen_test.cpp)
target_link_libraries(naming_screen_test PRIVATE pt_naming_screen)
add_test(NAME naming_screen COMMAND naming_screen_test)
add_library(pt_intro_screen STATIC src/apps/intro_screen.cpp src/apps/intro_screen_draw.cpp)
target_link_libraries(pt_intro_screen PUBLIC pt_naming_screen PRIVATE pt_assets)
add_executable(intro_test tests/intro_test.cpp)
target_link_libraries(intro_test PRIVATE pt_intro_screen)
add_test(NAME intro COMMAND intro_test)
# The cut-in command 197 shows (docs/design/field-moves.md).
add_library(pt_cut_in STATIC src/apps/cut_in.cpp)
target_link_libraries(pt_cut_in PUBLIC pt_menu_draw pt_assets)
add_executable(cut_in_test tests/cut_in_test.cpp)
target_link_libraries(cut_in_test PRIVATE pt_cut_in)
add_test(NAME cut_in COMMAND cut_in_test)
add_executable(field_effect_test tests/field_effect_test.cpp)
target_link_libraries(field_effect_test PRIVATE pt_play_core)
add_test(NAME field_effect COMMAND field_effect_test)
# Command 782's phrase screen (docs/design/field-menus.md, The phrase screen).
add_library(pt_phrase_screen STATIC src/apps/phrase_screen.cpp src/apps/phrase_view.cpp src/apps/phrase_view_draw.cpp)
target_link_libraries(pt_phrase_screen PUBLIC pt_menu_draw pt_play_core pt_input)
add_executable(phrase_screen_test tests/phrase_screen_test.cpp)
target_link_libraries(phrase_screen_test PRIVATE pt_phrase_screen)
add_test(NAME phrase_screen COMMAND phrase_screen_test)
add_executable(ball_capsules_test tests/ball_capsules_test.cpp)
target_link_libraries(ball_capsules_test PRIVATE pt_field_menu)
add_test(NAME ball_capsules COMMAND ball_capsules_test)
add_executable(mailbox_test tests/mailbox_test.cpp)
target_link_libraries(mailbox_test PRIVATE pt_field_menu)
add_test(NAME mailbox COMMAND mailbox_test)
add_library(pt_touch_answers STATIC src/apps/touch_answers.cpp)
target_link_libraries(pt_touch_answers PUBLIC pt_menu_draw)
add_library(pt_scratch_screen STATIC src/apps/scratch_screen.cpp src/apps/scratch_view.cpp)
target_link_libraries(pt_scratch_screen PUBLIC pt_touch_answers pt_play_core pt_sim pt_input)
add_executable(scratch_screen_test tests/scratch_screen_test.cpp)
target_link_libraries(scratch_screen_test PRIVATE pt_scratch_screen)
add_test(NAME scratch_screen COMMAND scratch_screen_test)
add_library(pt_autograph_screen STATIC src/apps/autograph_screen.cpp src/apps/autograph_view.cpp)
target_link_libraries(pt_autograph_screen PUBLIC pt_touch_answers pt_menu_draw pt_play_core pt_input)
add_executable(hall_records_test tests/hall_records_test.cpp)
target_link_libraries(hall_records_test PRIVATE pt_field_menu)
add_test(NAME hall_records COMMAND hall_records_test)
add_executable(autograph_screen_test tests/autograph_screen_test.cpp)
target_link_libraries(autograph_screen_test PRIVATE pt_autograph_screen)
add_test(NAME autograph_screen COMMAND autograph_screen_test)
# Command 800's swirl (docs/design/field-menus.md, The swirl).
# The PC's box screen (docs/design/boxes.md).
add_executable(box_screen_test tests/box_screen_test.cpp)
target_link_libraries(box_screen_test PRIVATE pt_play_core pt_field_menu)
add_test(NAME box_screen COMMAND box_screen_test)
add_executable(hatch_screen_test tests/hatch_screen_test.cpp)
target_link_libraries(hatch_screen_test PRIVATE pt_field_menu)
add_test(NAME hatch_screen COMMAND hatch_screen_test)
add_executable(move_learn_test tests/move_learn_test.cpp)
target_link_libraries(move_learn_test PRIVATE pt_field_menu)
add_test(NAME move_learn COMMAND move_learn_test)
add_executable(fame_screen_test tests/fame_screen_test.cpp)
target_link_libraries(fame_screen_test PRIVATE pt_field_menu)
add_test(NAME fame_screen COMMAND fame_screen_test)
add_executable(credits_screen_test tests/credits_screen_test.cpp)
target_link_libraries(credits_screen_test PRIVATE pt_field_menu)
add_test(NAME credits_screen COMMAND credits_screen_test)

# Command 763's Spear Pillar scene (docs/design/field-menus.md, The Spear Pillar scene).
add_library(pt_legend_view STATIC src/apps/legend_drawing.cpp src/apps/weather_view.cpp src/apps/place_sign.cpp)
target_link_libraries(pt_legend_view PUBLIC pt_field_menu pt_play_core)
add_executable(legend_view_test tests/legend_view_test.cpp)
target_link_libraries(legend_view_test PRIVATE pt_legend_view)
add_test(NAME legend_view COMMAND legend_view_test)
set_tests_properties(legend_view PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1;LIBGL_ALWAYS_SOFTWARE=1")
add_executable(place_sign_test tests/place_sign_test.cpp)
target_link_libraries(place_sign_test PRIVATE pt_legend_view)
add_test(NAME place_sign COMMAND place_sign_test)
add_executable(weather_view_test tests/weather_view_test.cpp)
target_link_libraries(weather_view_test PRIVATE pt_legend_view)
target_compile_definitions(weather_view_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME weather_view COMMAND weather_view_test)
set_tests_properties(weather_view PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1;LIBGL_ALWAYS_SOFTWARE=1")
add_library(pt_swirl_screen STATIC src/apps/swirl_screen.cpp)
target_link_libraries(pt_swirl_screen PUBLIC pt_field_menu pt_play_core)
add_executable(swirl_screen_test tests/swirl_screen_test.cpp)
target_link_libraries(swirl_screen_test PRIVATE pt_swirl_screen)
add_test(NAME swirl_screen COMMAND swirl_screen_test)
set_tests_properties(swirl_screen PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1;LIBGL_ALWAYS_SOFTWARE=1")
# The starter screen command 180 opens (docs/design/starter-screen.md).
add_library(pt_starter_screen STATIC src/apps/starter_screen.cpp)
target_link_libraries(pt_starter_screen PUBLIC pt_field_menu pt_menu_draw pt_play_core pt_input)
add_executable(starter_screen_test tests/starter_screen_test.cpp)
target_link_libraries(starter_screen_test PRIVATE pt_starter_screen)
add_test(NAME starter_screen COMMAND starter_screen_test)
set_tests_properties(starter_screen PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1;LIBGL_ALWAYS_SOFTWARE=1")
add_library(pt_trade_play STATIC src/apps/trade_screen_play.cpp src/apps/trade_screen_drawing.cpp)
target_link_libraries(pt_trade_play PUBLIC pt_trade_view pt_play_core)
add_library(pt_evolution_play STATIC src/apps/evolution_play.cpp src/apps/evolution_screen.cpp src/apps/evolution_view.cpp)
target_link_libraries(pt_evolution_play PUBLIC pt_play_core pt_battle_screen pt_menu_draw pt_assets)
add_executable(evolution_play_test tests/evolution_play_test.cpp)
target_link_libraries(evolution_play_test PRIVATE pt_evolution_play)
target_compile_definitions(evolution_play_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME evolution_play COMMAND evolution_play_test)
add_library(pt_shop_screen STATIC src/apps/shop_screen.cpp)
target_link_libraries(pt_shop_screen PUBLIC pt_pocket_screen pt_mart pt_field_menu pt_menu_draw pt_play_core)
add_executable(shop_screen_test tests/shop_screen_test.cpp)
target_link_libraries(shop_screen_test PRIVATE pt_shop_screen)
target_compile_definitions(shop_screen_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME shop_screen COMMAND shop_screen_test)
add_library(pt_records_screen STATIC src/apps/records_screen.cpp src/apps/records_screen_tower.cpp
			src/apps/records_screen_frontier.cpp)
target_link_libraries(pt_records_screen PUBLIC pt_field_menu pt_menu_draw pt_play_core)
add_executable(records_screen_test tests/records_screen_test.cpp)
target_link_libraries(records_screen_test PRIVATE pt_records_screen)
target_compile_definitions(records_screen_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME records_screen COMMAND records_screen_test)
add_test(NAME battle_view COMMAND battle_view_test)
add_executable(controls_test tests/controls_test.cpp)
target_link_libraries(controls_test PRIVATE pt_input pt_sim pt_platform)
add_test(NAME controls COMMAND controls_test)
