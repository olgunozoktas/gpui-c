cmake_minimum_required(VERSION 3.25)

project(gpui-c
    VERSION 0.2.0
    DESCRIPTION "High-performance ISO C23 native & WebAssembly GUI framework inspired by GPUI and GPUI-Kit"
    LANGUAGES C
)

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(CheckCCompilerFlag)
include(CTest)

# Core Options
option(GPUI_WEB "Build freestanding WebAssembly target (wasm32-unknown-unknown, zero Node.js)" OFF)
option(GPUI_ENABLE_SIMD128 "Enable WebAssembly SIMD128 kernels (web target only)" OFF)
option(GPUI_GSAP_COMPACT "Shrink unused private GSAP plugin registries and isolate static symbols" ON)
option(GPUI_ENABLE_GSAP "Integrate optional GSAP-C C23 animation engine adapter (requires verified deps/src/gsap-c)" OFF)
option(GPUI_OFFLINE "Require offline verified dependencies; forbid network downloads during build" ON)
option(GPUI_BUILD_SHARED "Build shared library" ON)
option(GPUI_BUILD_STATIC "Build static library" ON)
option(GPUI_BUILD_TESTS "Build test suite" ON)
option(GPUI_BUILD_BENCHMARKS "Build benchmark suite" ON)
option(GPUI_BUILD_EXAMPLES "Build example applications" ON)
option(GPUI_ENABLE_HARDENING "Enable security hardening flags (stack-protector, FORTIFY, PIE, RELRO)" OFF)
option(GPUI_ENABLE_LTO "Enable link-time optimization" OFF)
option(GPUI_ENABLE_NATIVE "Enable -march=native -mtune=native (local target only)" OFF)
option(GPUI_ENABLE_ASAN_UBSAN "Enable AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
option(GPUI_ENABLE_TSAN "Enable ThreadSanitizer" OFF)
option(GPUI_ENABLE_COVERAGE "Enable code coverage instrumentation" OFF)
option(GPUI_ENABLE_PGO_GEN "Enable PGO profile generation" OFF)
option(GPUI_ENABLE_PGO_USE "Enable PGO profile use" OFF)
set(GPUI_PGO_DIR "${CMAKE_BINARY_DIR}/pgo_data" CACHE PATH "Directory for PGO profiles")
option(GPUI_ENABLE_VULKAN "Enable Vulkan device discovery" ON)
option(GPUI_VK_OFFSCREEN "Build optional Vulkan 1.3 opaque-quad renderer" OFF)
option(GPUI_ENABLE_X11 "Enable X11 Linux platform backend when headers are present" ON)
option(GPUI_ENABLE_WAYLAND_XKB "Use system xkbcommon for Wayland keyboard text when available" ON)
option(GPUI_ENABLE_WAYLAND "Enable native Wayland Linux platform backend when headers and xdg-shell protocol are present" ON)
option(GPUI_WARNINGS_AS_ERRORS "Treat warnings as errors" ON)
set(GPUI_DOCS_BASE_PATH "/gpui-c/" CACHE STRING "Base URL prefix for generated GitHub Pages site")

if(APPLE AND NOT GPUI_WEB)
    enable_language(OBJC)
endif()

# Auto-detect wasm32 processor from toolchain
if(CMAKE_SYSTEM_PROCESSOR STREQUAL "wasm32")
    set(GPUI_WEB ON CACHE BOOL "Build freestanding WebAssembly target" FORCE)
endif()

# Deterministic source prefix mapping for clean 2-directory reproducibility
set(GPUI_REPRO_FLAGS
    "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=."
    "-ffile-prefix-map=${CMAKE_BINARY_DIR}=build"
)

# Dependencies (strictly gated so host libraries/headers NEVER leak into cross/wasm32 builds)
set(GPUI_DEP_LIBS "")
set(GPUI_DEP_INCS "")
set(GPUI_DEP_DEFS "")
set(GPUI_WAYLAND_GENERATED_SOURCES "")

if(NOT GPUI_WEB)
    # All native builds carry the fallback, even if a system font is installed.
    configure_file(src/text/ui_font.OFL.txt ui_font.OFL.txt COPYONLY)
    install(FILES src/text/ui_font.OFL.txt DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/gpui-c")
    if(WIN32)
        list(APPEND GPUI_DEP_LIBS user32 gdi32)
        list(APPEND GPUI_DEP_DEFS GPUI_HAS_WIN32=1)
    elseif(ANDROID)
        list(APPEND GPUI_DEP_LIBS android log m)
        list(APPEND GPUI_DEP_DEFS GPUI_HAS_ANDROID=1)
    elseif(APPLE)
        # Darwin hides anonymous mmap and other extensions under strict POSIX headers.
        list(APPEND GPUI_DEP_DEFS _DARWIN_C_SOURCE=1)
        find_package(Threads REQUIRED)
        list(APPEND GPUI_DEP_LIBS Threads::Threads m)
        if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
            list(APPEND GPUI_DEP_LIBS "-framework UIKit" "-framework CoreGraphics" "-framework Foundation" "-framework QuartzCore")
            list(APPEND GPUI_DEP_DEFS GPUI_HAS_IOS=1)
        else()
            list(APPEND GPUI_DEP_LIBS "-framework Cocoa" "-framework CoreGraphics" "-framework Foundation" "-framework QuartzCore")
            list(APPEND GPUI_DEP_DEFS GPUI_HAS_MACOS=1)
        endif()
    else()
        option(GPUI_USE_SYSTEM_FONTS "Use available system text libraries instead of only the embedded atlas" ON)
        find_package(PkgConfig QUIET)
        find_package(Threads REQUIRED)
        set(GPUI_DEP_LIBS Threads::Threads m dl)

        if(PkgConfig_FOUND)
            if(GPUI_USE_SYSTEM_FONTS)
                pkg_check_modules(FREETYPE2 QUIET freetype2)
                pkg_check_modules(HARFBUZZ QUIET harfbuzz)
                pkg_check_modules(FRIBIDI QUIET fribidi)
                pkg_check_modules(FONTCONFIG QUIET fontconfig)
            endif()
            pkg_check_modules(LIBPNG QUIET libpng)
            if(GPUI_ENABLE_X11)
                pkg_check_modules(X11 QUIET x11)
            endif()
            if(GPUI_ENABLE_WAYLAND)
                pkg_check_modules(WAYLAND_CLIENT QUIET wayland-client)
                if(GPUI_ENABLE_WAYLAND_XKB)
                    pkg_check_modules(WAYLAND_XKB QUIET xkbcommon>=0.8)
                endif()
                find_program(WAYLAND_SCANNER_EXE wayland-scanner)
                find_file(XDG_SHELL_XML
                    NAMES xdg-shell.xml
                    PATHS /usr/share/wayland-protocols/stable/xdg-shell /usr/local/share/wayland-protocols/stable/xdg-shell
                )
            endif()
        endif()

        if(GPUI_USE_SYSTEM_FONTS AND FREETYPE2_FOUND)
            list(APPEND GPUI_DEP_LIBS ${FREETYPE2_LINK_LIBRARIES})
            list(APPEND GPUI_DEP_INCS ${FREETYPE2_INCLUDE_DIRS})
            list(APPEND GPUI_DEP_DEFS GPUI_HAS_FREETYPE=1)
        endif()

        if(GPUI_USE_SYSTEM_FONTS AND HARFBUZZ_FOUND)
            list(APPEND GPUI_DEP_LIBS ${HARFBUZZ_LINK_LIBRARIES})
            list(APPEND GPUI_DEP_INCS ${HARFBUZZ_INCLUDE_DIRS})
            list(APPEND GPUI_DEP_DEFS GPUI_HAS_HARFBUZZ=1)
        endif()

        if(GPUI_USE_SYSTEM_FONTS AND FRIBIDI_FOUND)
            list(APPEND GPUI_DEP_LIBS ${FRIBIDI_LINK_LIBRARIES})
            list(APPEND GPUI_DEP_INCS ${FRIBIDI_INCLUDE_DIRS})
            list(APPEND GPUI_DEP_DEFS GPUI_HAS_FRIBIDI=1)
        endif()

        if(GPUI_USE_SYSTEM_FONTS AND FONTCONFIG_FOUND)
            list(APPEND GPUI_DEP_LIBS ${FONTCONFIG_LINK_LIBRARIES})
            list(APPEND GPUI_DEP_INCS ${FONTCONFIG_INCLUDE_DIRS})
            list(APPEND GPUI_DEP_DEFS GPUI_HAS_FONTCONFIG=1)
        endif()

        if(LIBPNG_FOUND)
            list(APPEND GPUI_DEP_LIBS ${LIBPNG_LINK_LIBRARIES})
            list(APPEND GPUI_DEP_INCS ${LIBPNG_INCLUDE_DIRS})
            list(APPEND GPUI_DEP_DEFS GPUI_HAS_LIBPNG=1)
        endif()

        if(X11_FOUND AND GPUI_ENABLE_X11)
            list(APPEND GPUI_DEP_LIBS ${X11_LINK_LIBRARIES})
            list(APPEND GPUI_DEP_INCS ${X11_INCLUDE_DIRS})
            list(APPEND GPUI_DEP_DEFS GPUI_HAS_X11=1)
        endif()

        if(WAYLAND_CLIENT_FOUND AND WAYLAND_SCANNER_EXE AND XDG_SHELL_XML AND GPUI_ENABLE_WAYLAND)
            set(XDG_SHELL_H "${CMAKE_CURRENT_BINARY_DIR}/xdg-shell-client-protocol.h")
            set(XDG_SHELL_C "${CMAKE_CURRENT_BINARY_DIR}/xdg-shell-client-protocol.c")
            add_custom_command(
                OUTPUT "${XDG_SHELL_H}"
                COMMAND "${WAYLAND_SCANNER_EXE}" client-header "${XDG_SHELL_XML}" "${XDG_SHELL_H}"
                DEPENDS "${XDG_SHELL_XML}"
                COMMENT "Generating xdg-shell-client-protocol.h via wayland-scanner"
            )
            add_custom_command(
                OUTPUT "${XDG_SHELL_C}"
                COMMAND "${WAYLAND_SCANNER_EXE}" private-code "${XDG_SHELL_XML}" "${XDG_SHELL_C}"
                DEPENDS "${XDG_SHELL_XML}" "${XDG_SHELL_H}"
                COMMENT "Generating xdg-shell-client-protocol.c via wayland-scanner"
            )
            list(APPEND GPUI_WAYLAND_GENERATED_SOURCES "${XDG_SHELL_H}" "${XDG_SHELL_C}")
            list(APPEND GPUI_DEP_LIBS ${WAYLAND_CLIENT_LINK_LIBRARIES})
            list(APPEND GPUI_DEP_INCS ${WAYLAND_CLIENT_INCLUDE_DIRS} "${CMAKE_CURRENT_BINARY_DIR}")
            list(APPEND GPUI_DEP_DEFS GPUI_HAS_WAYLAND=1)
            if(GPUI_ENABLE_WAYLAND_XKB AND WAYLAND_XKB_FOUND)
                list(APPEND GPUI_DEP_LIBS ${WAYLAND_XKB_LINK_LIBRARIES})
                list(APPEND GPUI_DEP_INCS ${WAYLAND_XKB_INCLUDE_DIRS})
                list(APPEND GPUI_DEP_DEFS GPUI_HAS_WAYLAND_XKB=1)
            endif()
        endif()

        if(GPUI_ENABLE_VULKAN)
            find_path(VULKAN_INCLUDE_DIR vulkan/vulkan.h)
            if(VULKAN_INCLUDE_DIR)
                list(APPEND GPUI_DEP_INCS ${VULKAN_INCLUDE_DIR})
                list(APPEND GPUI_DEP_DEFS GPUI_HAS_VULKAN=1)
            endif()
        endif()
    endif()
else()
    # Freestanding WebAssembly: explicitly disable native desktop subsystems
    set(GPUI_BUILD_SHARED OFF CACHE BOOL "" FORCE)
    set(GPUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GPUI_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
    set(GPUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    list(APPEND GPUI_DEP_DEFS
        GPUI_WEB_BUILD=1
        GPUI_HAS_FREETYPE=0
        GPUI_HAS_HARFBUZZ=0
        GPUI_HAS_FRIBIDI=0
        GPUI_HAS_FONTCONFIG=0
        GPUI_HAS_LIBPNG=0
        GPUI_HAS_X11=0
        GPUI_HAS_VULKAN=0
    )
    list(APPEND GPUI_DEP_INCS "${CMAKE_CURRENT_SOURCE_DIR}/wasm/include")
endif()

# Optional GSAP-C private dependency (verified against deps/manifest.json before compilation!)
if(GPUI_ENABLE_GSAP)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(GPUI_GSAP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/deps/src/gsap-c")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env GPUI_REQUIRE_EXTRACTED=1
                "GPUI_MANIFEST=${CMAKE_CURRENT_SOURCE_DIR}/deps/manifest.json"
                "${CMAKE_CURRENT_SOURCE_DIR}/scripts/verify_deps.sh"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        RESULT_VARIABLE GPUI_DEPS_VERIFY_RC
    )
    if(NOT GPUI_DEPS_VERIFY_RC EQUAL 0)
        message(FATAL_ERROR
            "GPUI_ENABLE_GSAP=ON requires verified pinned deps/src/gsap-c. "
            "Run ./scripts/prepare_deps.sh (offline) and ./scripts/verify_deps.sh first.")
    endif()

    set(GPUI_GSAP_PROFILE "stock")
    if(GPUI_GSAP_COMPACT)
        file(READ "${CMAKE_CURRENT_SOURCE_DIR}/deps/manifest.json" _gsap_manifest)
        string(JSON GPUI_GSAP_PROFILE GET "${_gsap_manifest}" dependencies 0 compact_header_sha256)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/deps/manifest.json")
        set(_profile_header "${CMAKE_CURRENT_BINARY_DIR}/gpui_gsap_profile.h")
        set(_profile_tool "${CMAKE_CURRENT_SOURCE_DIR}/scripts/gsap_profile.py")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_profile_tool}")
        execute_process(COMMAND "${Python3_EXECUTABLE}" -I "${_profile_tool}" generate
            "${_profile_header}" "${GPUI_GSAP_PROFILE}" COMMAND_ERROR_IS_FATAL ANY)
    endif()

    set(GPUI_GSAP_SOURCES
        "${GPUI_GSAP_DIR}/src/gsap_verified.c"
        "${GPUI_GSAP_DIR}/src/gsap_math.c"
        "${GPUI_GSAP_DIR}/src/gsap_ease.c"
        "${GPUI_GSAP_DIR}/src/gsap_extended.c"
        "${GPUI_GSAP_DIR}/src/gsap_plugins.c"
        "${GPUI_GSAP_DIR}/src/gsap_morphsvg.c"
        "${GPUI_GSAP_DIR}/src/gsap_scrolltrigger.c"
        "${GPUI_GSAP_DIR}/src/gsap_core.c"
    )

    add_custom_target(gpui_verify_gsap_tree
        COMMAND "${CMAKE_COMMAND}" -E env GPUI_REQUIRE_EXTRACTED=1
                "GPUI_MANIFEST=${CMAKE_CURRENT_SOURCE_DIR}/deps/manifest.json"
                "${CMAKE_CURRENT_SOURCE_DIR}/scripts/verify_deps.sh"
        VERBATIM)
    add_library(gpui_gsap_private OBJECT ${GPUI_GSAP_SOURCES})
    add_dependencies(gpui_gsap_private gpui_verify_gsap_tree)
    if(GPUI_GSAP_COMPACT)
        add_custom_command(TARGET gpui_verify_gsap_tree POST_BUILD
            COMMAND "${Python3_EXECUTABLE}" -I "${_profile_tool}" verify
                "${_profile_header}" "${GPUI_GSAP_PROFILE}" VERBATIM)
        target_compile_options(gpui_gsap_private PRIVATE "-include" "${_profile_header}")
        set_property(SOURCE src/app/gsap_adapter.c APPEND PROPERTY COMPILE_OPTIONS
            "-include" "${_profile_header}")
    endif()
    set_target_properties(gpui_gsap_private PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED ON
        POSITION_INDEPENDENT_CODE ON
    )
    target_include_directories(gpui_gsap_private PRIVATE "${GPUI_GSAP_DIR}/include")
    if(GPUI_WEB)
        target_include_directories(gpui_gsap_private PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/wasm/include")
        target_compile_options(gpui_gsap_private PRIVATE
            -nostdlib
            -fvisibility=hidden
            -ffunction-sections
            -fdata-sections
            ${GPUI_REPRO_FLAGS}
        )
        if(GPUI_ENABLE_SIMD128)
            target_compile_options(gpui_gsap_private PRIVATE -msimd128)
        else()
            target_compile_options(gpui_gsap_private PRIVATE -mno-simd128)
        endif()
    else()
        target_compile_options(gpui_gsap_private PRIVATE
            -fvisibility=hidden
            -ffunction-sections
            -fdata-sections
            ${GPUI_REPRO_FLAGS}
        )
    endif()
    list(APPEND GPUI_DEP_DEFS GPUI_HAS_GSAP=1)
endif()

# Strict C23 warning flags
set(GPUI_WARN_FLAGS
    -Wall
    -Wextra
    -Wpedantic
    -Wconversion
    -Wsign-conversion
    -Wshadow
    -Wformat=2
    -Wstrict-prototypes
    -Wmissing-prototypes
    -Wundef
    -Wcast-align
    -Wdouble-promotion
    -fno-strict-overflow
)
if(GPUI_WARNINGS_AS_ERRORS)
    list(APPEND GPUI_WARN_FLAGS -Werror)
endif()

set(GPUI_COMMON_COMPILE_FLAGS
    ${GPUI_WARN_FLAGS}
    ${GPUI_REPRO_FLAGS}
    -fvisibility=hidden
    -ffunction-sections
    -fdata-sections
)
set(GPUI_COMMON_LINK_FLAGS "")
if(NOT APPLE AND NOT MSVC)
    list(APPEND GPUI_COMMON_LINK_FLAGS -Wl,--gc-sections)
endif()
if(ANDROID)
    # 16 KB page-size ELF alignment for Android 15+ devices
    list(APPEND GPUI_COMMON_LINK_FLAGS -Wl,-z,max-page-size=16384)
endif()

if(GPUI_WEB)
    list(APPEND GPUI_COMMON_COMPILE_FLAGS -nostdlib -mbulk-memory)
    if(GPUI_ENABLE_SIMD128)
        list(APPEND GPUI_COMMON_COMPILE_FLAGS -msimd128)
    else()
        list(APPEND GPUI_COMMON_COMPILE_FLAGS -mno-simd128)
    endif()
else()
    if(GPUI_ENABLE_NATIVE)
        list(APPEND GPUI_COMMON_COMPILE_FLAGS -march=native -mtune=native)
    endif()

    if(GPUI_ENABLE_HARDENING)
        list(APPEND GPUI_COMMON_COMPILE_FLAGS
            -fstack-protector-strong
            -D_FORTIFY_SOURCE=3
        )
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
            list(APPEND GPUI_COMMON_COMPILE_FLAGS -fcf-protection=full)
        endif()
        if(UNIX AND NOT APPLE)
            list(APPEND GPUI_COMMON_LINK_FLAGS
                -Wl,-z,relro
                -Wl,-z,now
                -Wl,-z,noexecstack
            )
        endif()
    endif()

    if(GPUI_ENABLE_LTO)
        if(CMAKE_C_COMPILER_ID MATCHES "Clang")
            list(APPEND GPUI_COMMON_COMPILE_FLAGS -flto=thin)
            list(APPEND GPUI_COMMON_LINK_FLAGS -flto=thin)
        else()
            list(APPEND GPUI_COMMON_COMPILE_FLAGS -flto)
            list(APPEND GPUI_COMMON_LINK_FLAGS -flto)
        endif()
    endif()

    if(GPUI_ENABLE_PGO_GEN)
        if(CMAKE_C_COMPILER_ID MATCHES "Clang")
            list(APPEND GPUI_COMMON_COMPILE_FLAGS "-fprofile-instr-generate=${GPUI_PGO_DIR}/default_%p.profraw")
            list(APPEND GPUI_COMMON_LINK_FLAGS "-fprofile-instr-generate=${GPUI_PGO_DIR}/default_%p.profraw")
        else()
            list(APPEND GPUI_COMMON_COMPILE_FLAGS "-fprofile-generate=${GPUI_PGO_DIR}")
            list(APPEND GPUI_COMMON_LINK_FLAGS "-fprofile-generate=${GPUI_PGO_DIR}")
        endif()
    endif()

    if(GPUI_ENABLE_PGO_USE)
        if(CMAKE_C_COMPILER_ID MATCHES "Clang")
            list(APPEND GPUI_COMMON_COMPILE_FLAGS "-fprofile-instr-use=${GPUI_PGO_DIR}/merged.profdata")
        else()
            list(APPEND GPUI_COMMON_COMPILE_FLAGS "-fprofile-use=${GPUI_PGO_DIR}" -fprofile-correction -Wno-error=missing-profile)
            list(APPEND GPUI_COMMON_LINK_FLAGS "-fprofile-use=${GPUI_PGO_DIR}")
        endif()
    endif()

    if(GPUI_ENABLE_ASAN_UBSAN)
        list(APPEND GPUI_COMMON_COMPILE_FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer -fno-optimize-sibling-calls)
        list(APPEND GPUI_COMMON_LINK_FLAGS -fsanitize=address,undefined)
    endif()

    if(GPUI_ENABLE_TSAN)
        list(APPEND GPUI_COMMON_COMPILE_FLAGS -fsanitize=thread -fno-omit-frame-pointer)
        list(APPEND GPUI_COMMON_LINK_FLAGS -fsanitize=thread)
    endif()

    if(GPUI_ENABLE_COVERAGE)
        list(APPEND GPUI_COMMON_COMPILE_FLAGS --coverage -O0 -g)
        list(APPEND GPUI_COMMON_LINK_FLAGS --coverage)
    endif()
endif()

# Core sources
set(GPUI_CORE_SOURCES
    src/core/error.c
    src/core/memory.c
    src/core/handle.c
    src/core/collections.c
    src/core/strbuf.c
    src/core/intern.c
    src/core/gpui_verified.c
    src/simd/simd_dispatch.c
    src/simd/simd_scalar.c
    src/reactive/entity_store.c
    src/reactive/reactive_graph.c
    src/layout/layout_engine.c
    src/text/piece_table.c
    src/text/text_engine.c
    src/scene/scene.c
    src/scene/spatial_index.c
    src/renderer/sw_renderer.c
    src/renderer/vk_renderer.c
    src/platform/scheduler.c
    src/platform/platform_headless.c
    src/platform/platform_x11.c
    src/platform/platform_wayland.c
    src/platform/platform_win32.c
    src/platform/platform_android.c
    src/platform/platform_web.c
    src/app/app.c
    src/app/event.c
    src/app/animation.c
    src/app/plugin.c
    src/kit/theme.c
    src/kit/widgets.c
    src/kit/virtual_list.c
    src/kit/table.c
    src/kit/editor.c
    src/kit/dock.c
    src/kit/a11y.c
)

if(NOT GPUI_WEB)
    list(APPEND GPUI_CORE_SOURCES src/app/agent.c src/kit/agent_controls.c)
endif()
if(APPLE AND NOT GPUI_WEB)
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        list(APPEND GPUI_CORE_SOURCES src/platform/platform_ios.m)
    else()
        list(APPEND GPUI_CORE_SOURCES src/platform/platform_macos.m)
        set_source_files_properties(src/platform/platform_macos.m PROPERTIES
            COMPILE_OPTIONS "-fno-objc-arc")
    endif()
else()
    list(APPEND GPUI_CORE_SOURCES src/platform/platform_apple_stub.c)
endif()

if(GPUI_WAYLAND_GENERATED_SOURCES)
    list(APPEND GPUI_CORE_SOURCES ${GPUI_WAYLAND_GENERATED_SOURCES})
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/xdg-shell-client-protocol.c"
        PROPERTIES COMPILE_OPTIONS "-Wno-pedantic;-Wno-conversion;-Wno-sign-conversion;-Wno-missing-prototypes;-Wno-strict-prototypes")
endif()

if(GPUI_ENABLE_GSAP)
    list(APPEND GPUI_CORE_SOURCES src/app/gsap_adapter.c)
endif()

# Apple cross-builds must select kernels for the target, not the runner.
set(GPUI_SIMD_PROCESSOR "${CMAKE_SYSTEM_PROCESSOR}")
if(APPLE AND CMAKE_OSX_ARCHITECTURES MATCHES "^(arm64|x86_64)$")
    set(GPUI_SIMD_PROCESSOR "${CMAKE_OSX_ARCHITECTURES}")
endif()
# Target-specific SIMD translation units
if(GPUI_WEB)
    if(GPUI_ENABLE_SIMD128)
        list(APPEND GPUI_CORE_SOURCES src/simd/simd_wasm.c)
    endif()
elseif(GPUI_SIMD_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    list(APPEND GPUI_CORE_SOURCES
        src/simd/simd_sse42.c
        src/simd/simd_avx2.c
        src/simd/simd_avx512.c
    )
    set_source_files_properties(src/simd/simd_sse42.c PROPERTIES COMPILE_OPTIONS "-msse4.2")
    set_source_files_properties(src/simd/simd_avx2.c PROPERTIES COMPILE_OPTIONS "-mavx2;-mfma;-ffp-contract=off")
    set_source_files_properties(src/simd/simd_avx512.c PROPERTIES COMPILE_OPTIONS "-mavx512f;-mavx512dq;-mavx512bw;-mavx512vl;-ffp-contract=off")
elseif(GPUI_SIMD_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
    list(APPEND GPUI_CORE_SOURCES src/simd/simd_neon.c)
endif()

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties(src/renderer/sw_renderer.c PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
endif()

# Object library so static & shared builds compile once
add_library(gpui_c_obj OBJECT ${GPUI_CORE_SOURCES})
set_target_properties(gpui_c_obj PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(gpui_c_obj
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${GPUI_DEP_INCS}
)
if(GPUI_ENABLE_GSAP)
    add_dependencies(gpui_c_obj gpui_verify_gsap_tree)
    target_include_directories(gpui_c_obj PRIVATE "${GPUI_GSAP_DIR}/include")
endif()
target_compile_definitions(gpui_c_obj
    PRIVATE
        GPUI_BUILDING_LIBRARY=1
        ${GPUI_DEP_DEFS}
)
target_compile_options(gpui_c_obj PRIVATE ${GPUI_COMMON_COMPILE_FLAGS})

set(GPUI_EXTRA_OBJS "")
if(GPUI_ENABLE_GSAP)
    list(APPEND GPUI_EXTRA_OBJS $<TARGET_OBJECTS:gpui_gsap_private>)
endif()

if(GPUI_BUILD_STATIC)
    add_library(gpui_c_static STATIC $<TARGET_OBJECTS:gpui_c_obj> ${GPUI_EXTRA_OBJS})
    set_target_properties(gpui_c_static PROPERTIES OUTPUT_NAME gpui_c)
    target_compile_features(gpui_c_static PUBLIC c_std_23)
    target_compile_definitions(gpui_c_static PUBLIC GPUI_STATIC=1)
    if(GPUI_ENABLE_GSAP)
        target_compile_definitions(gpui_c_static PUBLIC GPUI_HAS_GSAP=1)
    endif()
    target_include_directories(gpui_c_static
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )
    if(GPUI_DEP_LIBS)
        target_link_libraries(gpui_c_static PUBLIC ${GPUI_DEP_LIBS})
    endif()
endif()

if(GPUI_BUILD_SHARED AND NOT GPUI_WEB)
    add_library(gpui_c SHARED $<TARGET_OBJECTS:gpui_c_obj> ${GPUI_EXTRA_OBJS})
    set_target_properties(gpui_c PROPERTIES
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
        C_VISIBILITY_PRESET hidden
    )
    target_compile_features(gpui_c PUBLIC c_std_23)
    if(GPUI_ENABLE_GSAP)
        target_compile_definitions(gpui_c PUBLIC GPUI_HAS_GSAP=1)
    endif()
    target_include_directories(gpui_c
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )
    target_link_libraries(gpui_c PRIVATE ${GPUI_DEP_LIBS})
    target_link_options(gpui_c PRIVATE ${GPUI_COMMON_LINK_FLAGS})
endif()

# =========================================================================
# Freestanding WebAssembly Module & Node-Free Package/Docs Targets
# =========================================================================
if(GPUI_WEB)
    if(GPUI_ENABLE_SIMD128)
        set(GPUI_WASM_OUT_NAME "gpui-c-simd128")
    else()
        set(GPUI_WASM_OUT_NAME "gpui-c-scalar")
    endif()

    add_executable(gpui_web_module
        wasm/wasm_libc.c
        wasm/gpui_wasm_exports.c
        examples/animated_dashboard_scene.c
    )
    set_target_properties(gpui_web_module PROPERTIES
        OUTPUT_NAME "${GPUI_WASM_OUT_NAME}"
        SUFFIX ".wasm"
    )
    target_link_libraries(gpui_web_module PRIVATE gpui_c_static)
    target_include_directories(gpui_web_module PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/wasm/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/examples"
    )
    target_compile_definitions(gpui_web_module PRIVATE ${GPUI_DEP_DEFS})
    target_compile_options(gpui_web_module PRIVATE ${GPUI_COMMON_COMPILE_FLAGS})
    target_link_options(gpui_web_module PRIVATE
        -nostdlib
        -Wl,--no-entry
        -Wl,--gc-sections
        -Wl,--export-dynamic
        "-Wl,--allow-undefined-file=${CMAKE_CURRENT_SOURCE_DIR}/wasm/imports.syms"
        -Wl,--initial-memory=16777216
        -Wl,--max-memory=268435456
    )

    # Emit build metadata alongside .wasm so web_package verifies matching revision & GSAP flag
    set(GPUI_WASM_META_FILE "${CMAKE_CURRENT_BINARY_DIR}/${GPUI_WASM_OUT_NAME}.wasm.meta.json")
    if(GPUI_ENABLE_GSAP)
        set(_gsap_json "true")
    else()
        set(_gsap_json "false")
        set(GPUI_GSAP_PROFILE "disabled")
    endif()
    if(GPUI_ENABLE_SIMD128)
        set(_simd_json "true")
    else()
        set(_simd_json "false")
    endif()
    file(GENERATE OUTPUT "${GPUI_WASM_META_FILE}.in" CONTENT
"{\n  \"variant\": \"${GPUI_WASM_OUT_NAME}\",\n  \"gsap_enabled\": ${_gsap_json},\n  \"gsap_profile\": \"${GPUI_GSAP_PROFILE}\",\n  \"simd128\": ${_simd_json},\n  \"compiler\": \"${CMAKE_C_COMPILER_ID} ${CMAKE_C_COMPILER_VERSION}\"\n}\n")

    # Sample HEAD at build time. A changed stamp requires an actual link
    # before POST_BUILD may attest the new revision and binary digest.
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_custom_target(gpui_web_revision
        COMMAND "${CMAKE_COMMAND}" "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}"
            "-DSTAMP=${GPUI_WASM_META_FILE}.revision"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/web_revision.cmake"
        BYPRODUCTS "${GPUI_WASM_META_FILE}.revision"
        VERBATIM)
    add_dependencies(gpui_web_module gpui_web_revision)
    set_property(TARGET gpui_web_module APPEND PROPERTY LINK_DEPENDS
        "${GPUI_WASM_META_FILE}.in" "${GPUI_WASM_META_FILE}.revision"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/wasm_metadata.cmake")
    add_custom_command(TARGET gpui_web_module POST_BUILD
        COMMAND "${CMAKE_COMMAND}" "-DMODULE=$<TARGET_FILE:gpui_web_module>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/wasm_metadata.cmake"
        BYPRODUCTS "${GPUI_WASM_META_FILE}"
        VERBATIM)

    # Determine exact matching scalar + simd128 build dirs (NEVER silently fall back across GSAP configs!)
    if(GPUI_ENABLE_GSAP)
        set(GPUI_WEB_SCALAR_WASM "${CMAKE_CURRENT_SOURCE_DIR}/build/web-scalar-gsap/gpui-c-scalar.wasm")
        set(GPUI_WEB_SIMD_WASM "${CMAKE_CURRENT_SOURCE_DIR}/build/web-simd128-gsap/gpui-c-simd128.wasm")
        set(GPUI_WEB_DIST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/dist/web-gsap")
        set(GPUI_WEB_CANONICAL_FLAG "--canonical-reports")
        set(GPUI_WEB_EXPECT_GSAP "yes")
    else()
        set(GPUI_WEB_SCALAR_WASM "${CMAKE_CURRENT_SOURCE_DIR}/build/web-scalar/gpui-c-scalar.wasm")
        set(GPUI_WEB_SIMD_WASM "${CMAKE_CURRENT_SOURCE_DIR}/build/web-simd128/gpui-c-simd128.wasm")
        set(GPUI_WEB_DIST_DIR "${CMAKE_CURRENT_SOURCE_DIR}/dist/web")
        set(GPUI_WEB_CANONICAL_FLAG "")
        set(GPUI_WEB_EXPECT_GSAP "no")
    endif()

    add_custom_target(web_package
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/package_web.py" package
            --root "${CMAKE_CURRENT_SOURCE_DIR}"
            --scalar-wasm "${GPUI_WEB_SCALAR_WASM}"
            --simd-wasm "${GPUI_WEB_SIMD_WASM}"
            --out-dir "${GPUI_WEB_DIST_DIR}"
            ${GPUI_WEB_CANONICAL_FLAG}
        DEPENDS gpui_web_module
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Packaging verified scalar + SIMD128 WebAssembly distribution (zero Node.js)"
    )

    add_custom_target(web_verify
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/package_web.py" verify
            --root "${CMAKE_CURRENT_SOURCE_DIR}"
            --out-dir "${GPUI_WEB_DIST_DIR}"
            --expect-gsap "${GPUI_WEB_EXPECT_GSAP}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Verifying SHA-256 manifest, WASM imports/exports, SIMD128 opcodes, and GSAP isolation"
    )

    add_custom_target(web_test
        COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/scripts/test_supply_chain_failures.sh"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_wasm_package.py"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/package_web.py" verify
            --root "${CMAKE_CURRENT_SOURCE_DIR}"
            --out-dir "${GPUI_WEB_DIST_DIR}"
            --expect-gsap "${GPUI_WEB_EXPECT_GSAP}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Running Node-free web & supply-chain verification tests"
    )

    add_custom_target(docs_site
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/build_docs_site.py"
            --root "${CMAKE_CURRENT_SOURCE_DIR}"
            --web-dist "${GPUI_WEB_DIST_DIR}"
            --out-dir "${CMAKE_CURRENT_SOURCE_DIR}/_site"
            --base-path "${GPUI_DOCS_BASE_PATH}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Generating catalog-driven GitHub Pages site in _site/ (zero Node.js)"
    )

    add_custom_target(docs_verify
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/verify_docs_site.py"
            --root "${CMAKE_CURRENT_SOURCE_DIR}"
            --site-dir "${CMAKE_CURRENT_SOURCE_DIR}/_site"
            --base-path "${GPUI_DOCS_BASE_PATH}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Verifying catalog bidirectional coverage, CSP, links, and per-component demos"
    )

    add_custom_target(docs_serve
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/serve_static.py"
            --dir "${CMAKE_CURRENT_SOURCE_DIR}/_site"
            --prefix "${GPUI_DOCS_BASE_PATH}"
            --port 8787
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Serving _site/ locally under ${GPUI_DOCS_BASE_PATH} with application/wasm MIME type"
    )

    add_dependencies(docs_site web_package)
    add_dependencies(docs_verify docs_site)
    add_custom_target(pages_package
        DEPENDS docs_verify
        COMMENT "Building and verifying complete GitHub Pages artifact in _site/"
    )
endif()

# =========================================================================
# Native Executables, Tests, Benchmarks, Examples, Install
# =========================================================================
if(NOT GPUI_WEB)
    set(GPUI_LINK_TARGET gpui_c_static)
    if(NOT GPUI_BUILD_STATIC)
        set(GPUI_LINK_TARGET gpui_c)
    endif()

    function(gpui_add_executable name source)
        add_executable(${name} ${source} ${ARGN})
        target_link_libraries(${name} PRIVATE ${GPUI_LINK_TARGET})
        target_include_directories(${name} PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src
            ${CMAKE_CURRENT_SOURCE_DIR}/examples
            ${GPUI_DEP_INCS}
        )
        target_compile_definitions(${name} PRIVATE ${GPUI_DEP_DEFS})
        target_compile_options(${name} PRIVATE ${GPUI_COMMON_COMPILE_FLAGS})
        target_link_options(${name} PRIVATE ${GPUI_COMMON_LINK_FLAGS})
    endfunction()

    if(GPUI_VK_OFFSCREEN)
        find_package(Vulkan 1.3 REQUIRED)
        add_library(gpui_vk_offscreen STATIC src/renderer/vk_offscreen.c)
        target_link_libraries(gpui_vk_offscreen PUBLIC Vulkan::Vulkan ${GPUI_LINK_TARGET})
        target_compile_features(gpui_vk_offscreen PUBLIC c_std_23)
        target_compile_options(gpui_vk_offscreen PRIVATE ${GPUI_COMMON_COMPILE_FLAGS})
        if(GPUI_BUILD_TESTS AND BUILD_TESTING)
            gpui_add_executable(test_vk_offscreen tests/test_vk_offscreen.c)
            target_link_libraries(test_vk_offscreen PRIVATE gpui_vk_offscreen)
            add_test(NAME test_vk_offscreen COMMAND test_vk_offscreen)
            set_tests_properties(test_vk_offscreen PROPERTIES SKIP_RETURN_CODE 77)
        endif()
    endif()

    if(GPUI_BUILD_TESTS AND BUILD_TESTING)
        set(GPUI_TESTS
            test_memory
            test_interner
            test_handle_tla_conformance
            test_collections
            test_simd
            test_reactive
            test_layout
            test_text
            test_scene_renderer
            test_concurrency
            test_agent
            test_agent_controls
            test_control_contrast
            test_agent_oom
            test_widgets_e2e
            test_property_fuzz
        )
        if(GPUI_ENABLE_GSAP)
            list(APPEND GPUI_TESTS test_gsap_adapter)
        endif()
        foreach(t ${GPUI_TESTS})
            if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/${t}.c")
                gpui_add_executable(${t} "tests/${t}.c")
                add_test(NAME ${t} COMMAND ${t})
            endif()
        endforeach()
        if(GPUI_BUILD_STATIC AND TARGET test_interner)
            gpui_add_executable(test_interner_chunked tests/test_interner.c src/core/intern.c)
            target_compile_definitions(test_interner_chunked PRIVATE GPUI_INTERN_CHUNKED=1)
            add_test(NAME test_interner_chunked COMMAND test_interner_chunked)
        endif()
        if(TARGET test_gsap_adapter AND GPUI_GSAP_COMPACT)
            target_compile_definitions(test_gsap_adapter PRIVATE GPUI_TEST_COMPACT_GSAP=1)
        endif()
        if(GPUI_ENABLE_X11 AND X11_FOUND AND NOT CMAKE_CROSSCOMPILING)
            find_program(GPUI_XVFB_RUN xvfb-run)
            find_program(GPUI_XVFB Xvfb)
            find_program(GPUI_XAUTH xauth)
            if(GPUI_XVFB_RUN AND GPUI_XVFB AND GPUI_XAUTH)
                gpui_add_executable(test_agent_x11 tests/test_agent_controls.c)
                target_compile_definitions(test_agent_x11 PRIVATE GPUI_TEST_X11=1)
                target_link_libraries(test_agent_x11 PRIVATE ${X11_LINK_LIBRARIES})
                add_test(NAME test_agent_x11 COMMAND "${GPUI_XVFB_RUN}" -a
                    -s "-screen 0 1024x768x24" $<TARGET_FILE:test_agent_x11>)
                set_tests_properties(test_agent_x11 PROPERTIES TIMEOUT 30)
                gpui_add_executable(test_account_x11 tests/test_account_x11.c examples/account.c)
                target_include_directories(test_account_x11 PRIVATE ${X11_INCLUDE_DIRS})
                target_link_libraries(test_account_x11 PRIVATE ${X11_LINK_LIBRARIES})
                add_test(NAME test_account_x11 COMMAND "${GPUI_XVFB_RUN}" -a
                    -s "-screen 0 1024x768x24" $<TARGET_FILE:test_account_x11>)
                set_tests_properties(test_account_x11 PROPERTIES TIMEOUT 30
                    ENVIRONMENT "GPUI_TEST_XVFB=1")
            endif()
        endif()
        if(GPUI_BUILD_STATIC AND TARGET test_agent_oom)
            target_compile_definitions(test_agent_oom PRIVATE GPUI_TEST_AGENT_INTERNAL=1)
        endif()
        if(GPUI_WAYLAND_GENERATED_SOURCES AND GPUI_ENABLE_WAYLAND_XKB AND WAYLAND_XKB_FOUND)
            gpui_add_executable(test_wayland_keys tests/test_wayland_keys.c)
            target_link_libraries(test_wayland_keys PRIVATE ${WAYLAND_XKB_LINK_LIBRARIES})
            add_test(NAME test_wayland_keys COMMAND test_wayland_keys)
            # Opt-in integration test. Requires a private headless Sway instance.
            gpui_add_executable(test_account_wayland tests/test_account_wayland.c examples/account.c)
        endif()
        if(WIN32)
            gpui_add_executable(test_account_win32 tests/test_account_win32.c examples/account.c)
            add_test(NAME test_account_win32 COMMAND test_account_win32)
            set_tests_properties(test_account_win32 PROPERTIES TIMEOUT 60)
        endif()
        if(APPLE AND CMAKE_SYSTEM_NAME STREQUAL "Darwin")
            option(GPUI_TEST_APPKIT "Run the AppKit window fixture on a logged-in desktop" OFF)
            if(GPUI_TEST_APPKIT)
                gpui_add_executable(test_appkit tests/test_appkit.m)
                target_link_libraries(test_appkit PRIVATE "-framework Cocoa")
                add_test(NAME test_appkit COMMAND test_appkit)
                set_tests_properties(test_appkit PROPERTIES TIMEOUT 30)
            endif()
        endif()
        foreach(t test_macos_events test_macos_keys)
            gpui_add_executable(${t} "tests/${t}.c")
            add_test(NAME ${t} COMMAND ${t})
        endforeach()
        gpui_add_executable(test_android_account tests/test_android_account.c examples/account.c)
        add_test(NAME test_android_account COMMAND test_android_account)
        gpui_add_executable(test_ios_account tests/test_ios_account.c examples/account.c)
        add_test(NAME test_ios_account COMMAND test_ios_account)
        gpui_add_executable(test_account "tests/test_account.c" "examples/account.c")
        add_test(NAME test_account COMMAND test_account)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_platform_acceptance.c")
            gpui_add_executable(test_platform_acceptance "tests/test_platform_acceptance.c" "examples/animated_dashboard_scene.c")
            add_test(NAME test_platform_acceptance COMMAND test_platform_acceptance)
        endif()
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_extensions.c")
            gpui_add_executable(test_extensions "tests/test_extensions.c")
            add_test(NAME test_extensions COMMAND test_extensions)
        endif()
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_security_hardening.c")
            gpui_add_executable(test_security_hardening "tests/test_security_hardening.c")
            add_test(NAME test_security_hardening COMMAND test_security_hardening)
        endif()
    endif()

    if(GPUI_BUILD_BENCHMARKS)
        gpui_add_executable(bench_uniform benchmarks/bench_uniform.c)
        gpui_add_executable(bench_account benchmarks/bench_account.c examples/account.c)
        gpui_add_executable(bench_account_edit benchmarks/bench_account_edit.c examples/account.c)
        gpui_add_executable(bench_android_account benchmarks/bench_android_account.c examples/account.c)
        gpui_add_executable(bench_ios_account benchmarks/bench_ios_account.c examples/account.c)
        gpui_add_executable(bench_macos_events benchmarks/bench_macos_events.c)
        if(GPUI_ENABLE_X11 AND X11_FOUND AND GPUI_BUILD_STATIC AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
            include(CheckLinkerFlag)
            check_linker_flag(C "LINKER:--wrap=XPutImage" GPUI_CAN_WRAP_XLIB)
            if(GPUI_CAN_WRAP_XLIB)
                gpui_add_executable(bench_x11_stages tests/test_agent_controls.c)
                target_compile_definitions(bench_x11_stages PRIVATE GPUI_TEST_X11=1 GPUI_X11_PROFILE=1)
                gpui_add_executable(bench_x11_motion benchmarks/bench_x11_motion.c)
                foreach(profile bench_x11_stages bench_x11_motion)
                    target_compile_definitions(${profile} PRIVATE _POSIX_C_SOURCE=200809L)
                    target_link_libraries(${profile} PRIVATE ${X11_LINK_LIBRARIES})
                    target_link_options(${profile} PRIVATE "LINKER:--wrap=XPutImage" "LINKER:--wrap=XFlush")
                endforeach()
            endif()
        endif()
        set(GPUI_BENCHMARKS
            bench_agent
            bench_allocators
            bench_simd
            bench_layout
            bench_text
            bench_fallback
            bench_renderer
            bench_virtual_list
        )
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            list(APPEND GPUI_BENCHMARKS bench_agent_append)
        endif()
        foreach(b ${GPUI_BENCHMARKS})
            if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/${b}.c")
                gpui_add_executable(${b} "benchmarks/${b}.c")
            endif()
        endforeach()
    endif()

    if(GPUI_BUILD_EXAMPLES)
        set(GPUI_EXAMPLES
            dashboard_app
            code_editor_demo
            stress_100k
        )
        foreach(e ${GPUI_EXAMPLES})
            if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/examples/${e}.c")
                gpui_add_executable(${e} "examples/${e}.c")
            endif()
        endforeach()
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/examples/animated_dashboard.c")
            gpui_add_executable(animated_dashboard "examples/animated_dashboard.c" "examples/animated_dashboard_scene.c")
        endif()
        gpui_add_executable(account_app "examples/account_app.c" "examples/account.c")
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/examples/gui_smoke_runner.c")
            gpui_add_executable(gui_smoke_runner "examples/gui_smoke_runner.c" "examples/animated_dashboard_scene.c")
        endif()
    endif()

    # Installation & pkg-config
    if(GPUI_ENABLE_GSAP)
        set(GPUI_PC_CFLAGS " -DGPUI_HAS_GSAP=1")
    else()
        set(GPUI_PC_CFLAGS "")
    endif()
    configure_file(cmake/gpui-c.pc.in "${CMAKE_CURRENT_BINARY_DIR}/gpui-c.pc" @ONLY)
    configure_package_config_file(
        cmake/gpui-cConfig.cmake.in
        "${CMAKE_CURRENT_BINARY_DIR}/gpui-cConfig.cmake"
        INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/gpui-c"
    )
    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/gpui-cConfigVersion.cmake"
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMajorVersion
    )

    if(GPUI_ENABLE_GSAP)
        install(DIRECTORY include/gpui DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
    else()
        install(DIRECTORY include/gpui DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
            PATTERN "gsap.h" EXCLUDE
        )
    endif()
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/gpui-c.pc" DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig")
    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/gpui-cConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/gpui-cConfigVersion.cmake"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/gpui-c"
    )
    if(GPUI_BUILD_STATIC)
        install(TARGETS gpui_c_static EXPORT gpui-cTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
    endif()
    if(GPUI_BUILD_SHARED)
        install(TARGETS gpui_c EXPORT gpui-cTargets LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}")
    endif()
    install(EXPORT gpui-cTargets
        FILE gpui-cTargets.cmake
        NAMESPACE gpui::
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/gpui-c"
    )
endif()
