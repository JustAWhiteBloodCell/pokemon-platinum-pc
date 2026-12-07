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
	target_compile_options(pt_options INTERFACE -fsanitize=address,undefined -fno-sanitize-recover=all)
	target_link_options(pt_options INTERFACE -fsanitize=address,undefined)
endif()
enable_testing()

# The player's ROM: the cartridge image, its file tree and archives (docs/re/rom.md, archives.md).
add_library(pt_rom STATIC src/rom/rom.cpp)
target_include_directories(pt_rom PUBLIC src)
target_link_libraries(pt_rom PUBLIC pt_options)
# Game formats parsed into plain values: models, texture sets, joint animation, 2D files (docs/re/models.md and beside it).
add_library(pt_formats STATIC src/formats/model_container.cpp src/formats/model_texture.cpp src/formats/model.cpp
	src/formats/model_animation.cpp src/formats/g2d.cpp)
target_link_libraries(pt_formats PUBLIC pt_rom)
foreach(name model texture g2d)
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
add_library(pt_map STATIC src/formats/map.cpp)
target_link_libraries(pt_map PUBLIC pt_rom)
add_executable(map_test tests/map_test.cpp)
target_link_libraries(map_test PRIVATE pt_map pt_fs)
add_test(NAME map COMMAND map_test)
# Encounter records, the zone table and species data (docs/re/encounter-tables.md, species.md).
add_library(pt_species STATIC src/formats/encounters.cpp src/formats/species.cpp)
target_link_libraries(pt_species PUBLIC pt_rom)
add_executable(encounters_test tests/encounters_test.cpp)
target_link_libraries(encounters_test PRIVATE pt_species pt_fs)
add_test(NAME encounters COMMAND encounters_test)
add_executable(species_test tests/species_test.cpp)
target_link_libraries(species_test PRIVATE pt_species pt_fs)
add_test(NAME species COMMAND species_test)
# Zone events and the game's scripts (docs/re/events.md, game-scripts.md).
add_library(pt_events STATIC src/formats/event.cpp src/formats/gamescript.cpp)
target_link_libraries(pt_events PUBLIC pt_rom)
add_executable(event_test tests/event_test.cpp)
target_link_libraries(event_test PRIVATE pt_events pt_fs)
add_test(NAME event COMMAND event_test)
add_executable(gamescript_test tests/gamescript_test.cpp)
target_link_libraries(gamescript_test PRIVATE pt_events pt_fs)
add_test(NAME gamescript COMMAND gamescript_test)
# Running the game's scripts: contexts, variables, flags and command meanings (docs/design/script-runner.md).
add_library(pt_script STATIC src/script/state.cpp src/script/runner.cpp src/script/commands.cpp src/script/shop.cpp)
target_link_libraries(pt_script PUBLIC pt_events pt_sound pt_battledata)
add_executable(script_test tests/script_test.cpp)
target_link_libraries(script_test PRIVATE pt_script pt_fs)
add_test(NAME script COMMAND script_test)

# Moves, items, the type table, trainers and their parties, and battle scripts (docs/re/moves.md, items.md,
# trainers.md, battle-scripts.md).
add_library(pt_battledata STATIC src/formats/move.cpp src/formats/item.cpp src/formats/trainer.cpp
	src/formats/battlescript.cpp)
target_link_libraries(pt_battledata PUBLIC pt_rom)
add_executable(battledata_test tests/battledata_test.cpp)
target_link_libraries(battledata_test PRIVATE pt_battledata pt_fs)
add_test(NAME battledata COMMAND battledata_test)
# The game's battery save: blocks, footers, checksums, block 0's fields and party entries (docs/re/saves.md).
# Set PT_SAVE to a .dsv the game wrote to read it as well.
add_library(pt_save STATIC src/formats/save.cpp)
target_link_libraries(pt_save PUBLIC pt_rom)
add_executable(save_test tests/save_test.cpp)
target_link_libraries(save_test PRIVATE pt_save)
add_test(NAME save COMMAND save_test)
# Edits a battery save and writes it as the game would (src/apps/pt_save_edit.cpp).
add_executable(pt_save_edit src/apps/pt_save_edit.cpp)
target_link_libraries(pt_save_edit PRIVATE pt_save)
# The sound archive, and the offline sequence player (docs/re/sound.md). Set PT_ROM to read and play all of it.
add_library(pt_sound STATIC src/formats/sound.cpp)
target_link_libraries(pt_sound PUBLIC pt_rom)
add_library(pt_audio STATIC src/audio/player.cpp)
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
foreach(shader color.vert color.frag)
	set(source ${CMAKE_SOURCE_DIR}/src/render/shaders/${shader})
	add_custom_command(OUTPUT ${shader_dir}/${shader}.inc
		COMMAND Vulkan::glslc --target-env=vulkan1.3 -O -mfmt=c ${source} -o ${shader_dir}/${shader}.inc
		DEPENDS ${source} VERBATIM)
	list(APPEND shader_outputs ${shader_dir}/${shader}.inc)
endforeach()
add_library(pt_render STATIC src/render/gl.cpp src/render/renderer.cpp src/render/vulkan.cpp
	src/render/vulkan_renderer.cpp ${shader_outputs})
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
add_library(pt_assets STATIC src/assets/zone.cpp src/assets/zone_camera.cpp src/assets/zone_people.cpp
            src/assets/battle_art.cpp)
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
add_library(pt_sim STATIC src/sim/field.cpp)
target_link_libraries(pt_sim PUBLIC pt_lua54 pt_map pt_events pt_species pt_fs pt_script)
add_executable(field_test tests/field_test.cpp)
target_link_libraries(field_test PRIVATE pt_sim)
target_compile_definitions(field_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME field COMMAND field_test)
# A single battle, turn by turn (docs/re/battle.md).
add_library(pt_battle STATIC src/sim/battle.cpp)
target_link_libraries(pt_battle PUBLIC pt_battledata pt_species pt_fs)
add_executable(battle_test tests/battle_test.cpp)
target_link_libraries(battle_test PRIVATE pt_battle)
add_test(NAME battle COMMAND battle_test)
# The grass encounter rule over the field's generator (docs/re/encounters.md).
add_library(pt_encounter STATIC src/sim/encounter.cpp)
target_link_libraries(pt_encounter PUBLIC pt_species)
add_executable(rng_test tests/rng_test.cpp)
target_link_libraries(rng_test PRIVATE pt_encounter pt_fs)
add_test(NAME rng COMMAND rng_test)
add_library(pt_wild STATIC src/sim/wild.cpp src/sim/bag.cpp)
target_link_libraries(pt_wild PUBLIC pt_battle pt_encounter pt_fs pt_save)
add_executable(wild_test tests/wild_test.cpp)
target_link_libraries(wild_test PRIVATE pt_wild)
add_test(NAME wild COMMAND wild_test)
add_executable(bag_test tests/bag_test.cpp)
target_link_libraries(bag_test PRIVATE pt_wild)
add_test(NAME bag COMMAND bag_test)
# The first playable build: the field, the zone around the player and the player (docs/design/play.md).
add_library(pt_play_core STATIC src/apps/play.cpp)
target_link_libraries(pt_play_core PUBLIC pt_sim pt_wild pt_assets pt_render pt_save pt_text)
add_executable(pt_play src/apps/pt_play.cpp)
target_link_libraries(pt_play PRIVATE pt_battle_screen pt_field_menu pt_game_audio pt_play_core pt_input pt_user pt_platform)
add_executable(play_test tests/play_test.cpp)
target_link_libraries(play_test PRIVATE pt_play_core)
target_compile_definitions(play_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME play COMMAND play_test)
# play_test draws on a software device too.
set_tests_properties(play PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1;LIBGL_ALWAYS_SOFTWARE=1")
# A battle drawn on one screen (docs/design/battle-view.md).
add_library(pt_battle_view_core STATIC src/apps/battle_view.cpp)
target_link_libraries(pt_battle_view_core PUBLIC pt_assets pt_render pt_text)
add_library(pt_battle_screen STATIC src/apps/battle_screen.cpp)
target_link_libraries(pt_battle_screen PUBLIC pt_battle_view_core pt_play_core pt_pocket_screen pt_input)
add_executable(battle_screen_test tests/battle_screen_test.cpp)
target_link_libraries(battle_screen_test PRIVATE pt_battle_screen)
target_compile_definitions(battle_screen_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME battle_screen COMMAND battle_screen_test)
set_tests_properties(battle_screen PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1;LIBGL_ALWAYS_SOFTWARE=1")
add_executable(pt_battle_view src/apps/pt_battle_view.cpp)
target_link_libraries(pt_battle_view PRIVATE pt_battle_screen)
add_executable(battle_view_test tests/battle_view_test.cpp)
target_link_libraries(battle_view_test PRIVATE pt_battle_view_core pt_text)
add_library(pt_menu_draw STATIC src/apps/menu_draw.cpp)
target_link_libraries(pt_menu_draw PUBLIC pt_play_core)
add_library(pt_field_menu STATIC src/apps/field_menu.cpp src/apps/party_screen.cpp)
target_link_libraries(pt_field_menu PUBLIC pt_menu_draw pt_pocket_screen pt_play_core pt_battle_screen pt_battle_view_core pt_input)
add_library(pt_game_audio STATIC src/apps/game_audio.cpp)
target_link_libraries(pt_game_audio PUBLIC pt_play_core pt_audio)
add_executable(game_audio_test tests/game_audio_test.cpp)
target_link_libraries(game_audio_test PRIVATE pt_game_audio)
add_test(NAME game_audio COMMAND game_audio_test)
add_executable(pt_menu src/apps/pt_menu.cpp)
target_link_libraries(pt_menu PRIVATE pt_field_menu pt_pocket_screen)
add_executable(field_menu_test tests/field_menu_test.cpp)
target_link_libraries(field_menu_test PRIVATE pt_field_menu)
target_compile_definitions(field_menu_test PRIVATE PT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME field_menu COMMAND field_menu_test)
set_tests_properties(field_menu PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1;LIBGL_ALWAYS_SOFTWARE=1")
add_library(pt_pocket_screen STATIC src/apps/pocket_screen.cpp)
target_link_libraries(pt_pocket_screen PUBLIC pt_menu_draw pt_input pt_wild)
add_executable(pocket_screen_test tests/pocket_screen_test.cpp)
target_link_libraries(pocket_screen_test PRIVATE pt_pocket_screen)
add_test(NAME pocket_screen COMMAND pocket_screen_test)
add_test(NAME battle_view COMMAND battle_view_test)
add_executable(controls_test tests/controls_test.cpp)
target_link_libraries(controls_test PRIVATE pt_input pt_sim pt_platform)
add_test(NAME controls COMMAND controls_test)
