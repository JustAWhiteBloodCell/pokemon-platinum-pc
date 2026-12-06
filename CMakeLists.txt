cmake_minimum_required(VERSION 3.25)
project(pokemon_platinum_pc LANGUAGES CXX)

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
add_library(pt_fs STATIC src/fs/archive.cpp src/fs/tree.cpp)
target_link_libraries(pt_fs PUBLIC pt_rom)
add_executable(rom_test tests/rom_test.cpp)
target_link_libraries(rom_test PRIVATE pt_rom)
add_test(NAME rom COMMAND rom_test)
# Set PT_ROM to the player's ROM to have fs_test read every archive of it as well.
add_executable(fs_test tests/fs_test.cpp)
target_link_libraries(fs_test PRIVATE pt_fs)
add_test(NAME fs COMMAND fs_test)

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

add_library(pt_platform STATIC src/platform/letterbox.cpp src/platform/pacing.cpp src/platform/window.cpp
	src/platform/window_gl.cpp src/platform/window_vulkan.cpp)
target_link_libraries(pt_platform PUBLIC pt_render SDL3::SDL3)

# The stand-in simulation: a test pattern of our own until the game runs.
add_library(pt_pattern STATIC src/apps/pattern.cpp)
target_link_libraries(pt_pattern PUBLIC pt_render)

add_executable(pt_view src/apps/pt_view.cpp)
target_link_libraries(pt_view PRIVATE pt_pattern pt_platform)
add_executable(pt_bench src/apps/pt_bench.cpp)
target_link_libraries(pt_bench PRIVATE pt_pattern pt_render)

add_executable(render_test tests/render_test.cpp)
target_link_libraries(render_test PRIVATE pt_pattern pt_platform)
add_test(NAME render COMMAND render_test)
# A driver that is unloaded before the leak check makes its own lasting allocations look lost.
set_tests_properties(render PROPERTIES ENVIRONMENT "VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING=1;LIBGL_ALWAYS_SOFTWARE=1")
add_executable(pacing_test tests/pacing_test.cpp)
target_link_libraries(pacing_test PRIVATE pt_pattern pt_platform)
add_test(NAME pacing COMMAND pacing_test)
