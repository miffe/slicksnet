cmake_minimum_required(VERSION 3.24)

# Slicks 'N' Slide - SDL3 port of the reconstructed source (src/djgpp + an SDL3 platform layer).
# Targets: DOS (DJGPP + SDL3's DOS backend), the host (Linux) and 64-bit Windows (MinGW-w64).
#   cmake --preset host_release   && cmake --build --preset host_release     (or ./build.sh)
#   cmake --preset djgpp_release  && cmake --build --preset djgpp_release    (./build.sh djgpp)
#   cmake --preset mingw_release  && cmake --build --preset mingw_release    (./build.sh mingw)
project(slicks C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

# ---- SDL3 ------------------------------------------------------------------------------------------
# USE_PLATFORM_SDL=ON: use the system's SDL3 (find_package). OFF: download SDL3 and link it statically.
# The DOS backend only exists on SDL's main branch (3.5 development), hence the pinned commit.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(_use_platform_sdl_default ON)
else()
    set(_use_platform_sdl_default OFF)
endif()
option(USE_PLATFORM_SDL "Use the system SDL3 instead of downloading and building it" ${_use_platform_sdl_default})
set(SLICKS_SDL_GIT_TAG "6d9f2a2879bd904d8ee682aba446c7e04747b363" CACHE STRING "SDL3 commit to download when USE_PLATFORM_SDL is OFF")

if(USE_PLATFORM_SDL)
    find_package(SDL3 REQUIRED CONFIG)
    set(SLICKS_SDL_TARGET SDL3::SDL3)
else()
    include(FetchContent)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
    set(SDL_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
    set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
    set(SDL_GPU OFF CACHE BOOL "" FORCE)
    set(SDL_SENSOR OFF CACHE BOOL "" FORCE)
    set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
    set(SDL_POWER OFF CACHE BOOL "" FORCE)
    set(SDL_DIALOG OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG        ${SLICKS_SDL_GIT_TAG}
        GIT_SHALLOW    FALSE
        # one download shared by all build directories
        SOURCE_DIR     ${CMAKE_CURRENT_SOURCE_DIR}/build/_sdl3-src
    )
    FetchContent_MakeAvailable(SDL3)
    set(SLICKS_SDL_TARGET SDL3::SDL3-static)
endif()

# ---- game --------------------------------------------------------------------------------------------
# Game modules (same layout as src/og / src/djgpp; see re/port/modules.tsv) + the platform layer.
set(SLICKS_GAME_SOURCES
    startup.c cpu.c xlib.c
    main.c controls.c loadgfx.c track.c top10.c savegame.c
    race.c ai.c weapons.c hud.c
    tracklist.c profiles.c mainmenu.c config.c tuning.c
    sound.c music.c blaster.c
    font.c palette.c spriteio.c image.c vesa.c screenshot.c
    sprite.c xms.c xmsimg.c
    kbd.c joymouse.c timer.c syslib.c mathutil.c resfile.c
    help.c ui.c lang.c
)
set(SLICKS_PLAT_SOURCES
    plat.c plat_vga.c plat_con.c plat_main.c
)

set(SLICKS_C_FLAGS
    -fwrapv -fno-strict-aliasing
    -Wall -Wno-unused-but-set-variable -Wno-pointer-sign
)
if(DJGPP)
    list(APPEND SLICKS_C_FLAGS -march=i386 -mtune=i486)
endif()

add_executable(slicks ${SLICKS_GAME_SOURCES} ${SLICKS_PLAT_SOURCES})
set_target_properties(slicks PROPERTIES OUTPUT_NAME "SLICKS")
target_compile_options(slicks PRIVATE ${SLICKS_C_FLAGS}
    $<$<CONFIG:Release>:-O2>
    $<$<CONFIG:Debug>:-O0 -g>
)
target_include_directories(slicks PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(slicks PRIVATE ${SLICKS_SDL_TARGET})
if(NOT DJGPP)
    target_link_libraries(slicks PRIVATE m)
endif()

# gprof build: cmake ... -DSLICKS_PROFILE=ON. plat_main.c stays uninstrumented: DJGPP's _mcount clobbers
# %ecx, which main() still needs after its stack realignment (crash at startup).
option(SLICKS_PROFILE "Build with -pg (gprof)" OFF)
if(SLICKS_PROFILE)
    set_source_files_properties(${SLICKS_GAME_SOURCES} plat.c plat_vga.c plat_con.c PROPERTIES COMPILE_OPTIONS -pg)
    target_link_options(slicks PRIVATE -pg)
endif()

if(WIN32)
    # GUI subsystem (no console window); SDL_main.h provides WinMain. Fully static exe.
    set_target_properties(slicks PROPERTIES WIN32_EXECUTABLE ON)
    target_link_options(slicks PRIVATE -static -static-libgcc)
endif()

if(DJGPP)
    # CWSDPMI (DPMI host) next to the executable
    add_custom_command(TARGET slicks POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/csdpmi7b/bin/CWSDPMI.EXE" "$<TARGET_FILE_DIR:slicks>")
endif()

# Compile-only check of single modules: cmake --build ... --target check_<module>
foreach(src ${SLICKS_GAME_SOURCES} ${SLICKS_PLAT_SOURCES})
    get_filename_component(mod ${src} NAME_WE)
    add_library(check_${mod} OBJECT EXCLUDE_FROM_ALL ${src})
    target_compile_options(check_${mod} PRIVATE ${SLICKS_C_FLAGS} -O2)
    target_include_directories(check_${mod} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(check_${mod} PRIVATE ${SLICKS_SDL_TARGET})
endforeach()
