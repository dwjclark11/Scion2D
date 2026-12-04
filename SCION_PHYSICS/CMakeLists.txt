include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# Prefer static linking (avoids DLL issues)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

# JadeBox2D wraps Box2D 3.2 and fetches Box2D itself.
# Point SCION_JADE_B2D_SOURCE_DIR at a local checkout to use it, otherwise it is fetched from git.
set(SCION_JADE_B2D_SOURCE_DIR "" CACHE PATH "Local JadeBox2D checkout. Leave empty to fetch it.")
set(SCION_JADE_B2D_GIT_REPOSITORY "https://github.com/dwjclark11/JadeBox2D.git" CACHE STRING "JadeBox2D git repository")
set(SCION_JADE_B2D_GIT_TAG "v1.0.0" CACHE STRING "JadeBox2D git tag, branch or commit")

set(JADE_B2D_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(JADE_B2D_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(JADE_B2D_INSTALL OFF CACHE BOOL "" FORCE)

if(SCION_JADE_B2D_SOURCE_DIR)
  add_subdirectory(${SCION_JADE_B2D_SOURCE_DIR} ${CMAKE_BINARY_DIR}/_deps/jade_b2d-build)
else()
  FetchContent_Declare(
    jade_b2d
    GIT_REPOSITORY ${SCION_JADE_B2D_GIT_REPOSITORY}
    GIT_TAG        ${SCION_JADE_B2D_GIT_TAG}
  )
  FetchContent_MakeAvailable(jade_b2d)
endif()

add_library(SCION_PHYSICS
    "src/Box2DWrappers.cpp"
    "src/ContactListener.cpp"
    "src/UserData.cpp"
	"src/PhysicsUtilities.cpp"
	"src/BoxTraceCallback.cpp"
	"src/RayCastCallback.cpp"
	"src/World.cpp"
)

target_include_directories(
    SCION_PHYSICS PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(SCION_PHYSICS
    PRIVATE SCION_LOGGER
	PRIVATE SCION_UTILITIES
    PUBLIC jade_b2d::jade_b2d
)

target_compile_options(
    SCION_PHYSICS PRIVATE $<$<COMPILE_LANGUAGE:CXX>:${CXX_COMPILE_FLAGS}>)

target_precompile_headers(SCION_PHYSICS REUSE_FROM PCH)
