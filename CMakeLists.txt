cmake_minimum_required(VERSION 3.21)
project(alien_storm C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

find_package(SDL3 REQUIRED CONFIG)

set(AS_RELEASE_VERSION "dev" CACHE STRING "Version used in release package names")

# Vendored miniz (MIT) for reading zipped ROMs
add_library(miniz STATIC third_party/miniz/miniz.c)
target_include_directories(miniz PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniz)
set_target_properties(miniz PROPERTIES C_EXTENSIONS ON)
target_compile_definitions(miniz PRIVATE _LARGEFILE64_SOURCE PUBLIC MINIZ_NO_ZLIB_COMPATIBLE_NAMES)
if(MSVC)
    set(AS_WARNINGS /W3 /utf-8)
    target_compile_options(miniz PRIVATE /w)
else()
    set(AS_WARNINGS -Wall -Wextra -Wno-unused-parameter)
    target_compile_options(miniz PRIVATE -w)
endif()

add_library(alien_storm_core STATIC
    src/rom.c
    src/config.c
    src/log.c
    src/md_bus.c
    src/md_vdp.c
    src/md_z80.c
    src/md_audio.c
    src/m68k_exec.c
    src/boot.c
    src/interrupts.c
    src/main_loop.c
    src/vdp_dma.c
    src/decompress.c
    src/input.c
    src/sound.c
    src/entities.c
    src/function_map.c
    src/widescreen.c
    src/recomp_funcs_0.c
    src/recomp_funcs_1.c
    src/recomp_funcs_2.c
    src/recomp_funcs_3.c
)

target_include_directories(alien_storm_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_options(alien_storm_core PRIVATE
    ${AS_WARNINGS}
)

target_link_libraries(alien_storm_core PRIVATE miniz)
if(NOT WIN32)
    target_link_libraries(alien_storm_core PUBLIC m)
endif()

# Recomp Achievements SDK (vendored; free for games, see its LICENSE)
add_subdirectory(third_party/rl-achievements/sdk EXCLUDE_FROM_ALL)

add_executable(alien_storm
    src/main.c
    src/achievements.c
    src/launcher.c
    src/platform_sdl.c
)

target_link_libraries(alien_storm PRIVATE
    alien_storm_core
    rl_achievements
    SDL3::SDL3
)
target_compile_definitions(alien_storm PRIVATE AS_VERSION_STRING="${AS_RELEASE_VERSION}")

target_compile_options(alien_storm PRIVATE
    ${AS_WARNINGS}
)

enable_testing()

add_executable(test_alien_storm
    tests/test_alien_storm.c
)

target_link_libraries(test_alien_storm PRIVATE
    alien_storm_core
    miniz
)

target_compile_options(test_alien_storm PRIVATE
    ${AS_WARNINGS}
)

add_test(
    NAME alien_storm_verification
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    COMMAND test_alien_storm "${CMAKE_CURRENT_SOURCE_DIR}/game/Alien Storm (World).md"
)

# Release packaging: `cmake --build build --target package` writes
# alien-storm-<version>-<System>-<arch>.tar.gz with the executable and
# recomplauncher.json side by side at the top. No game files are packaged.

# Find bundled libraries next to the program: lib/ on Linux and macOS.
if(APPLE)
    set_target_properties(alien_storm PROPERTIES INSTALL_RPATH "@executable_path/lib")
elseif(UNIX)
    set_target_properties(alien_storm PROPERTIES INSTALL_RPATH "$ORIGIN/lib")
endif()

install(TARGETS alien_storm RUNTIME DESTINATION .)

# Release builds ship SDL3 with the game (next to the .exe on Windows, lib/ elsewhere).
option(AS_BUNDLE_SDL3 "Install the SDL3 shared library with the game" OFF)
if(AS_BUNDLE_SDL3)
    install(IMPORTED_RUNTIME_ARTIFACTS SDL3::SDL3-shared
        RUNTIME DESTINATION .
        LIBRARY DESTINATION lib
    )
endif()
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/recomplauncher.json
    ${CMAKE_CURRENT_SOURCE_DIR}/README.md
    DESTINATION .
)

set(CPACK_PACKAGE_NAME "alien-storm")
set(CPACK_PACKAGE_VERSION "${AS_RELEASE_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "alien-storm-${AS_RELEASE_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
if(WIN32)
    set(CPACK_GENERATOR "ZIP")
else()
    set(CPACK_GENERATOR "TGZ")
endif()
include(CPack)
