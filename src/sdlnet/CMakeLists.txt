cmake_minimum_required(VERSION 3.24)

# Slicks 'N' Slide - SDL3 port of the reconstructed source (src/djgpp + an SDL3 platform layer).
# Targets: DOS (DJGPP + SDL3's DOS backend), the host (Linux), 64-bit Windows (MinGW-w64) and the web
# (Emscripten/WebAssembly).
#   cmake --preset host_release   && cmake --build --preset host_release     (or ./build.sh)
#   cmake --preset djgpp_release  && cmake --build --preset djgpp_release    (./build.sh djgpp)
#   cmake --preset mingw_release  && cmake --build --preset mingw_release    (./build.sh mingw)
#   cmake --preset web_release    && cmake --build --preset web_release      (./build.sh web)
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
# Game modules (same layout as src/watcom / src/djgpp; see re/port/modules.tsv) + the platform layer.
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
    netgame.c netui.c
)
set(SLICKS_PLAT_SOURCES
    plat.c plat_vga.c plat_con.c plat_main.c plat_net.c
    netproto.c netauth.c netclient.c
)

# ---- Watt-32 (DOS TCP/IP over a packet driver) -------------------------------------------------------
# Fetched at a pinned commit and built with its own cross makefile. A cross build can't generate the
# errno tables for DJGPP's libc (util/errnos.c must run on the target): they are committed in
# thirdparty/watt32/ (regenerate with tools/gen_watt_errno.sh).
if(DJGPP)
    include(FetchContent)
    set(SLICKS_WATT32_GIT_TAG "9dab1c237f5e3b2c3139aaf4248236cb6dec570c" CACHE STRING "Watt-32 commit")
    FetchContent_Declare(watt32
        GIT_REPOSITORY https://github.com/gvanem/Watt-32.git
        GIT_TAG        ${SLICKS_WATT32_GIT_TAG}
        GIT_SHALLOW    FALSE
        SOURCE_DIR     ${CMAKE_CURRENT_SOURCE_DIR}/build/_watt32-src
        SOURCE_SUBDIR  none             # no CMake project: only download
    )
    FetchContent_MakeAvailable(watt32)
    set(WATT_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/build/_watt32-src)
    add_custom_command(OUTPUT ${WATT_ROOT}/lib/libwatt.a
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/watt32/djgpp.err ${WATT_ROOT}/inc/sys/djgpp.err
        COMMAND ${CMAKE_COMMAND} -E make_directory ${WATT_ROOT}/src/build/djgpp
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/watt32/syserr.c ${WATT_ROOT}/src/build/djgpp/syserr.c
        COMMAND ${CMAKE_COMMAND} -E env WATT_ROOT=${WATT_ROOT} sh configur.sh djgpp
        COMMAND ${CMAKE_COMMAND} -E env WATT_ROOT=${WATT_ROOT} make -f djgpp.mak -j8
        WORKING_DIRECTORY ${WATT_ROOT}/src
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/watt32/djgpp.err ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/watt32/syserr.c
        COMMENT "Building Watt-32")
    add_custom_target(watt32_build DEPENDS ${WATT_ROOT}/lib/libwatt.a)
    add_library(watt32 STATIC IMPORTED)
    set_target_properties(watt32 PROPERTIES IMPORTED_LOCATION ${WATT_ROOT}/lib/libwatt.a
        INTERFACE_INCLUDE_DIRECTORIES ${WATT_ROOT}/inc)
    add_dependencies(watt32 watt32_build)
    set(SLICKS_NET_LIBS watt32)
elseif(WIN32)
    set(SLICKS_NET_LIBS ws2_32)
else()
    set(SLICKS_NET_LIBS "")
endif()

set(SLICKS_C_FLAGS
    -fwrapv -fno-strict-aliasing
    -Wall -Wno-unused-but-set-variable -Wno-pointer-sign
)
if(DJGPP)
    list(APPEND SLICKS_C_FLAGS -march=i386 -mtune=i486)
endif()

if(WIN32)
    # program icon of the .exe (res/slicks.ico, generated by tools/gen_icon.sh)
    enable_language(RC)
    list(APPEND SLICKS_PLAT_SOURCES res/slicks.rc)
endif()
add_executable(slicks ${SLICKS_GAME_SOURCES} ${SLICKS_PLAT_SOURCES})
set_target_properties(slicks PROPERTIES OUTPUT_NAME "SLICKS")
target_compile_options(slicks PRIVATE ${SLICKS_C_FLAGS}
    $<$<CONFIG:Release>:-O2>
    $<$<CONFIG:Debug>:-O0 -g>
)
# debug builds start in a window (release: fullscreen, see vga_init)
target_compile_definitions(slicks PRIVATE $<$<CONFIG:Debug>:SLICKS_DEBUG_BUILD>)
target_include_directories(slicks PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(slicks PRIVATE ${SLICKS_SDL_TARGET} ${SLICKS_NET_LIBS})

# plat_net test tool (native targets): udptest listen PORT | send HOST PORT TEXT | bcast PORT TEXT
if(NOT EMSCRIPTEN)
    add_executable(udptest tools/udptest.c plat_net.c)
    set_target_properties(udptest PROPERTIES OUTPUT_NAME "UDPTEST")
    target_include_directories(udptest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(udptest PRIVATE -Wall -O2)
    target_link_libraries(udptest PRIVATE ${SLICKS_NET_LIBS})
endif()
if(NOT DJGPP AND NOT EMSCRIPTEN)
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

if(EMSCRIPTEN)
    # The game is one blocking loop with busy-waits: ASYNCIFY lets plat_idle()/plat_poll() yield to the
    # browser (SDL_DelayNS -> emscripten_sleep). The game data (data/ minus the original executables,
    # but not extra/: the registration key stays out of the public build) is preloaded into the in-memory
    # file system at /, the working directory.
    set(SLICKS_WEB_DATA "${CMAKE_CURRENT_BINARY_DIR}/gamedata")
    file(GLOB _data "${CMAKE_CURRENT_SOURCE_DIR}/../../data/*")
    list(FILTER _data EXCLUDE REGEX "/(SLICKS|SETSOUND)\\.EXE$")
    set(_staged "")
    foreach(f ${_data})
        get_filename_component(n "${f}" NAME)
        add_custom_command(OUTPUT "${SLICKS_WEB_DATA}/${n}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${f}" "${SLICKS_WEB_DATA}/${n}"
            DEPENDS "${f}" VERBATIM)
        list(APPEND _staged "${SLICKS_WEB_DATA}/${n}")
    endforeach()
    add_custom_target(slicks_web_data DEPENDS ${_staged})
    add_dependencies(slicks slicks_web_data)
    # Everything to put on a web server, and nothing else, ends up in <build dir>/www
    set(SLICKS_WEB_OUT "${CMAKE_CURRENT_BINARY_DIR}/www")
    set_target_properties(slicks PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${SLICKS_WEB_OUT}")
    set_target_properties(slicks PROPERTIES SUFFIX ".html" LINK_DEPENDS "${_staged};${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html;${CMAKE_CURRENT_SOURCE_DIR}/web/net.js")
    target_link_options(slicks PRIVATE
        -sASYNCIFY -sASYNCIFY_STACK_SIZE=65536 -sSTACK_SIZE=1048576
        -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=33554432 -sEXIT_RUNTIME=1
        # SDL's software framebuffer (used when WebGL is unavailable) calls Browser.createContext
        "-sDEFAULT_LIBRARY_FUNCS_TO_INCLUDE=$Browser"
        # ?env.X= / ?file.X= in web/shell.html (testing)
        "-sEXPORTED_RUNTIME_METHODS=ENV,FS,addRunDependency,removeRunDependency"
        # network: WebRTC data channels to the master server (plat_net.c)
        "SHELL:--js-library \"${CMAKE_CURRENT_SOURCE_DIR}/web/net.js\""
        "SHELL:--shell-file \"${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html\""
        "SHELL:--preload-file \"${SLICKS_WEB_DATA}@/\"")
    # landing page (index.html -> Play -> SLICKS.html), its screenshots and the game's icon
    set(_page "")
    foreach(f index.html title.webp race.webp)
        add_custom_command(OUTPUT "${SLICKS_WEB_OUT}/${f}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/web/${f}" "${SLICKS_WEB_OUT}/${f}"
            DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/web/${f}" VERBATIM)
        list(APPEND _page "${SLICKS_WEB_OUT}/${f}")
    endforeach()
    add_custom_command(OUTPUT "${SLICKS_WEB_OUT}/favicon.ico"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/../../data/SLICKS.ICO" "${SLICKS_WEB_OUT}/favicon.ico"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../../data/SLICKS.ICO" VERBATIM)
    add_custom_target(slicks_web_page ALL DEPENDS ${_page} "${SLICKS_WEB_OUT}/favicon.ico")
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
    target_link_libraries(check_${mod} PRIVATE ${SLICKS_SDL_TARGET} ${SLICKS_NET_LIBS})
endforeach()
