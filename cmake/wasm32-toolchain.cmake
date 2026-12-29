# Node-free, Emscripten-free CMake Toolchain for GPUI-C WebAssembly (wasm32-unknown-unknown)
# Uses system Clang 18 + LLD (wasm-ld) with freestanding -nostdlib and deterministic prefix mapping.

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR wasm32)

# Find clang-18 or clang without invoking Node.js or Emscripten
find_program(GPUI_WASM_CLANG NAMES clang-18 clang REQUIRED)
find_program(GPUI_WASM_AR NAMES llvm-ar-18 llvm-ar ar REQUIRED)
find_program(GPUI_WASM_RANLIB NAMES llvm-ranlib-18 llvm-ranlib ranlib REQUIRED)

set(CMAKE_C_COMPILER "${GPUI_WASM_CLANG}" CACHE FILEPATH "WASM C compiler" FORCE)
set(CMAKE_C_COMPILER_TARGET "wasm32-unknown-unknown" CACHE STRING "" FORCE)
set(CMAKE_AR "${GPUI_WASM_AR}" CACHE FILEPATH "" FORCE)
set(CMAKE_RANLIB "${GPUI_WASM_RANLIB}" CACHE FILEPATH "" FORCE)

# Skip host executable link check during cross-compiler probe (freestanding wasm32 has no libc)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# Strictly prevent host headers/libraries/pkg-config from leaking into wasm32 builds
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

set(GPUI_WEB ON CACHE BOOL "Build for freestanding WebAssembly target" FORCE)
set(CMAKE_EXECUTABLE_SUFFIX ".wasm" CACHE STRING "" FORCE)
