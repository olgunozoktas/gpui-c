cmake_minimum_required(VERSION 3.25)
project(gpui_c_android LANGUAGES C)
set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(GPUI_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(GPUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GPUI_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(GPUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GPUI_ENABLE_X11 OFF CACHE BOOL "" FORCE)
set(GPUI_ENABLE_WAYLAND OFF CACHE BOOL "" FORCE)
set(GPUI_ENABLE_VULKAN OFF CACHE BOOL "" FORCE)

add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../.." "${CMAKE_CURRENT_BINARY_DIR}/gpui-c")

add_library(gpui_android_app SHARED
    app/src/main/cpp/jni_bridge.c
    "${CMAKE_CURRENT_SOURCE_DIR}/../../examples/account.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../examples/animated_dashboard_scene.c"
)
target_include_directories(gpui_android_app PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../include"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../examples"
)
target_link_libraries(gpui_android_app PRIVATE gpui_c_static android log)
target_link_options(gpui_android_app PRIVATE -Wl,-z,max-page-size=16384)
