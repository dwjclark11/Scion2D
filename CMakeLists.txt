cmake_minimum_required(VERSION 3.26)

if(DEFINED ENV{VCPKG_ROOT} AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE
        "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake"
        CACHE STRING "")
endif()

project(Scion2D)

if(PROJECT_BINARY_DIR STREQUAL PROJECT_SOURCE_DIR)
    message(
        FATAL_ERROR
        "In-source builds not allowed. Please make a new directory (called a build directory) and run CMake from there.")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -D_DEBUG")

# OpenGL realtime debugger settings
set( SCION_OPENGL_DEBUG_CALLBACK					ON	)
set( SCION_OPENGL_DEBUG_FORWARD_COMPATIBILITY		ON	)

# Force discrete GPU on laptops fitted with Optimus / dual GPUs technology
set( SCION_OPENGL_FORCE_DISCRETE_GPU	OFF	)

# Enable tracy profiling
option(SCION_ENABLE_TRACY "Enable Tracy profiler" ON)

include(cmake/CompilerSettings.cmake)
include(cmake/Options.cmake)

set(BUILD_SHARED_LIBS OFF)

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib") # .lib, .a
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib") # .dll, .so
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin") # .exe

# Precompiled header location
set(PCH_DIR ${CMAKE_SOURCE_DIR}/shared_pch/pch)

if(WIN32)
    add_definitions(-DNOMINMAX)
	set(APP_ICON_RESOURCE "${CMAKE_CURRENT_SOURCE_DIR}/resources/scion2d.rc")
endif()

if(UNIX)
    add_compile_definitions(_FILE_OFFSET_BITS=64)
endif()

add_compile_definitions(SOL_ALL_SAFETIES_ON=1)
add_compile_definitions(SOL_EXCEPTIONS_ALWAYS_UNSAFE=1)

add_definitions(-DSDL_IMAGE_STATIC=ON)
add_definitions(-DSDL_STATIC=ON)
set(SDLMIXER_VENDORED OFF CACHE BOOL "Do not use vendored libraries" FORCE)

find_package(glad CONFIG REQUIRED)
find_package(soil2 CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
find_package(SDL3_image CONFIG REQUIRED)
find_package(EnTT CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(Lua REQUIRED)
find_package(sol2 CONFIG REQUIRED)
find_package(RapidJSON CONFIG REQUIRED)
find_package(libzippp CONFIG REQUIRED)
find_package(ZLIB REQUIRED)

add_subdirectory(shared_pch)
# Register pch.hpp as a precompiled header
target_precompile_headers(PCH PUBLIC ${PCH_DIR}/pch.hpp)

include(cmake/SDL3_mixer.cmake)

add_subdirectory(SCION_LOGGER)
add_subdirectory(SCION_UTILITIES)
add_subdirectory(SCION_PHYSICS)
add_subdirectory(SCION_RENDERING)
add_subdirectory(SCION_FILESYSTEM)
add_subdirectory(SCION_SOUNDS)
add_subdirectory(SCION_WINDOW)
add_subdirectory(SCION_CORE)
set_target_properties(
    SCION_LOGGER
	SCION_UTILITIES
	SCION_PHYSICS
    SCION_RENDERING
	SCION_FILESYSTEM
	SCION_SOUNDS
	SCION_WINDOW
	SCION_CORE
    PROPERTIES FOLDER "Engine")


add_subdirectory(SCION_ENGINE)

include(cmake/AddResources.cmake)
include(cmake/imgui.cmake)
add_subdirectory(SCION_EDITOR)
add_subdirectory(crash_reporter)

option(SCION_BUILD_TESTS "Build the Scion unit tests" ON)
if(SCION_BUILD_TESTS)
	enable_testing()
	add_subdirectory(tests/CoreTests)
endif()

