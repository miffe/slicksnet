cmake_minimum_required(VERSION 3.20)

# Slicks 'N' Slide - DJGPP (32-bit protected mode DOS) port of the reconstructed source.
# Configure with a preset:  cmake --preset djgpp_release && cmake --build --preset djgpp_release
# (or ./build.sh). Run with ./run.sh (DOSBox-X, needs CWSDPMI.EXE next to the game, copied automatically).
project(slicks C)

if(NOT DJGPP)
    message(FATAL_ERROR "Use the DJGPP toolchain: cmake --preset djgpp_release (cmake/toolchain-djgpp.cmake)")
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Game modules (same layout as src/watcom; see re/port/modules.tsv). xlib is C here (no 16-bit asm).
set(SLICKS_SOURCES
    dosx.c startup.c cpu.c xlib.c
    main.c controls.c loadgfx.c track.c top10.c savegame.c
    race.c ai.c weapons.c hud.c
    tracklist.c profiles.c mainmenu.c config.c tuning.c
    sound.c music.c blaster.c
    font.c palette.c spriteio.c image.c vesa.c screenshot.c
    sprite.c xms.c xmsimg.c
    kbd.c joymouse.c timer.c syslib.c mathutil.c resfile.c
    help.c ui.c lang.c
)

add_executable(slicks ${SLICKS_SOURCES})
set_target_properties(slicks PROPERTIES OUTPUT_NAME "SLICKS")

# -fwrapv: signed overflow wraps like the original 16-bit code (no UB-based optimisation)
# -fno-strict-aliasing: the code reinterprets byte buffers freely, like the original
target_compile_options(slicks PRIVATE
    -march=i386 -mtune=i486 -fwrapv -fno-strict-aliasing
    -Wall -Wno-unused-but-set-variable -Wno-pointer-sign
    $<$<CONFIG:Release>:-O2>
    $<$<CONFIG:Debug>:-O0 -g>
)
target_include_directories(slicks PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# CWSDPMI (DPMI host) next to the executable
add_custom_command(TARGET slicks POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/csdpmi7b/bin/CWSDPMI.EXE" "$<TARGET_FILE_DIR:slicks>")

# Compile-only check of a subset of modules while porting: cmake --build ... --target check_<module>
foreach(src ${SLICKS_SOURCES})
    get_filename_component(mod ${src} NAME_WE)
    add_library(check_${mod} OBJECT EXCLUDE_FROM_ALL ${src})
    target_compile_options(check_${mod} PRIVATE -march=i386 -mtune=i486 -fwrapv -fno-strict-aliasing
        -Wall -Wno-unused-but-set-variable -Wno-pointer-sign -O2)
endforeach()
