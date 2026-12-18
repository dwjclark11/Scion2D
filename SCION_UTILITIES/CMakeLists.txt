add_library(SCION_UTILITIES
    "src/RandomGenerator.cpp"
    "src/SDL_Wrappers.cpp"
    "src/Timer.cpp" 
	"src/ScionUtilities.cpp"
	"src/Tween.cpp"
)

target_include_directories(
    SCION_UTILITIES PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(
	SCION_UTILITIES PUBLIC
	SCION_LOGGER
	SDL3::SDL3
	SDL3_mixer::SDL3_mixer-static
)

target_compile_options(
    SCION_UTILITIES PRIVATE $<$<COMPILE_LANGUAGE:CXX>:${CXX_COMPILE_FLAGS}>)

target_precompile_headers(SCION_UTILITIES REUSE_FROM PCH)
