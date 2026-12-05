# Emscripten (WebAssembly): wraps the toolchain file shipped with Emscripten, found next to emcc in PATH
# (or $EMSCRIPTEN / $EMSDK/upstream/emscripten).
find_program(SLICKS_EMCC emcc HINTS "$ENV{EMSCRIPTEN}" "$ENV{EMSDK}/upstream/emscripten" REQUIRED)
get_filename_component(_em_bin "${SLICKS_EMCC}" REALPATH)
get_filename_component(_em_root "${_em_bin}" DIRECTORY)
include("${_em_root}/cmake/Modules/Platform/Emscripten.cmake")
