cmake_minimum_required(VERSION 3.25)

project(gpui-c
    VERSION 0.1.0
    DESCRIPTION "High-performance ISO C23 native cross-platform GUI framework inspired by GPUI and GPUI-Kit"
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

# Options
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
option(GPUI_ENABLE_VULKAN "Enable Vulkan rendering backend when headers/loader are present" ON)
option(GPUI_ENABLE_X11 "Enable X11 Linux platform backend when headers are present" ON)
option(GPUI_WARNINGS_AS_ERRORS "Treat warnings as errors" ON)

# Dependencies via pkg-config
find_package(PkgConfig QUIET)
find_package(Threads REQUIRED)

set(GPUI_DEP_LIBS Threads::Threads m dl)
set(GPUI_DEP_INCS "")
set(GPUI_DEP_DEFS "")

if(PkgConfig_FOUND)
    pkg_check_modules(FREETYPE2 QUIET freetype2)
    pkg_check_modules(HARFBUZZ QUIET harfbuzz)
    pkg_check_modules(FRIBIDI QUIET fribidi)
    pkg_check_modules(FONTCONFIG QUIET fontconfig)
    pkg_check_modules(LIBPNG QUIET libpng)
    if(GPUI_ENABLE_X11)
        pkg_check_modules(X11 QUIET x11)
    endif()
endif()

if(FREETYPE2_FOUND)
    list(APPEND GPUI_DEP_LIBS ${FREETYPE2_LINK_LIBRARIES})
    list(APPEND GPUI_DEP_INCS ${FREETYPE2_INCLUDE_DIRS})
    list(APPEND GPUI_DEP_DEFS GPUI_HAS_FREETYPE=1)
endif()

if(HARFBUZZ_FOUND)
    list(APPEND GPUI_DEP_LIBS ${HARFBUZZ_LINK_LIBRARIES})
    list(APPEND GPUI_DEP_INCS ${HARFBUZZ_INCLUDE_DIRS})
    list(APPEND GPUI_DEP_DEFS GPUI_HAS_HARFBUZZ=1)
endif()

if(FRIBIDI_FOUND)
    list(APPEND GPUI_DEP_LIBS ${FRIBIDI_LINK_LIBRARIES})
    list(APPEND GPUI_DEP_INCS ${FRIBIDI_INCLUDE_DIRS})
    list(APPEND GPUI_DEP_DEFS GPUI_HAS_FRIBIDI=1)
endif()

if(FONTCONFIG_FOUND)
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

if(GPUI_ENABLE_VULKAN)
    find_path(VULKAN_INCLUDE_DIR vulkan/vulkan.h)
    if(VULKAN_INCLUDE_DIR)
        list(APPEND GPUI_DEP_INCS ${VULKAN_INCLUDE_DIR})
        list(APPEND GPUI_DEP_DEFS GPUI_HAS_VULKAN=1)
    endif()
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
    -fvisibility=hidden
    -ffunction-sections
    -fdata-sections
)
set(GPUI_COMMON_LINK_FLAGS
    -Wl,--gc-sections
)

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

# Core sources
set(GPUI_CORE_SOURCES
    src/core/error.c
    src/core/memory.c
    src/core/handle.c
    src/core/collections.c
    src/core/intern.c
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
    src/app/app.c
    src/app/event.c
    src/app/animation.c
    src/kit/theme.c
    src/kit/widgets.c
    src/kit/virtual_list.c
    src/kit/table.c
    src/kit/editor.c
    src/kit/dock.c
    src/kit/a11y.c
)

# Architecture-specific SIMD translation units with isolated ISA flags
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    list(APPEND GPUI_CORE_SOURCES
        src/simd/simd_sse42.c
        src/simd/simd_avx2.c
        src/simd/simd_avx512.c
    )
    set_source_files_properties(src/simd/simd_sse42.c PROPERTIES COMPILE_OPTIONS "-msse4.2")
    set_source_files_properties(src/simd/simd_avx2.c PROPERTIES COMPILE_OPTIONS "-mavx2;-mfma")
    set_source_files_properties(src/simd/simd_avx512.c PROPERTIES COMPILE_OPTIONS "-mavx512f;-mavx512dq;-mavx512bw;-mavx512vl")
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
target_compile_definitions(gpui_c_obj
    PRIVATE
        GPUI_BUILDING_LIBRARY=1
        ${GPUI_DEP_DEFS}
)
target_compile_options(gpui_c_obj PRIVATE ${GPUI_COMMON_COMPILE_FLAGS})

if(GPUI_BUILD_STATIC)
    add_library(gpui_c_static STATIC $<TARGET_OBJECTS:gpui_c_obj>)
    set_target_properties(gpui_c_static PROPERTIES OUTPUT_NAME gpui_c)
    target_compile_features(gpui_c_static PUBLIC c_std_23)
    target_compile_definitions(gpui_c_static PUBLIC GPUI_STATIC=1)
    target_include_directories(gpui_c_static
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )
    target_link_libraries(gpui_c_static PUBLIC ${GPUI_DEP_LIBS})
endif()

if(GPUI_BUILD_SHARED)
    add_library(gpui_c SHARED $<TARGET_OBJECTS:gpui_c_obj>)
    set_target_properties(gpui_c PROPERTIES
        VERSION ${PROJECT_VERSION}
        SOVERSION ${PROJECT_VERSION_MAJOR}
        C_VISIBILITY_PRESET hidden
    )
    target_compile_features(gpui_c PUBLIC c_std_23)
    target_include_directories(gpui_c
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )
    target_link_libraries(gpui_c PRIVATE ${GPUI_DEP_LIBS})
    target_link_options(gpui_c PRIVATE ${GPUI_COMMON_LINK_FLAGS})
endif()

set(GPUI_LINK_TARGET gpui_c_static)
if(NOT GPUI_BUILD_STATIC)
    set(GPUI_LINK_TARGET gpui_c)
endif()

# Helper function for executables
function(gpui_add_executable name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE ${GPUI_LINK_TARGET})
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${GPUI_DEP_INCS})
    target_compile_definitions(${name} PRIVATE ${GPUI_DEP_DEFS})
    target_compile_options(${name} PRIVATE ${GPUI_COMMON_COMPILE_FLAGS})
    target_link_options(${name} PRIVATE ${GPUI_COMMON_LINK_FLAGS})
endfunction()

# Tests
if(GPUI_BUILD_TESTS AND BUILD_TESTING)
    set(GPUI_TESTS
        test_memory
        test_handle_tla_conformance
        test_collections
        test_simd
        test_reactive
        test_layout
        test_text
        test_scene_renderer
        test_concurrency
        test_widgets_e2e
        test_property_fuzz
    )
    foreach(t ${GPUI_TESTS})
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/${t}.c")
            gpui_add_executable(${t} "tests/${t}.c")
            add_test(NAME ${t} COMMAND ${t})
        endif()
    endforeach()
endif()

# Benchmarks
if(GPUI_BUILD_BENCHMARKS)
    set(GPUI_BENCHMARKS
        bench_allocators
        bench_simd
        bench_layout
        bench_text
        bench_renderer
        bench_virtual_list
    )
    foreach(b ${GPUI_BENCHMARKS})
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/${b}.c")
            gpui_add_executable(${b} "benchmarks/${b}.c")
        endif()
    endforeach()
endif()

# Examples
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
endif()

# Installation & pkg-config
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

install(DIRECTORY include/gpui DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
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
