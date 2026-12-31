find_package(GTest CONFIG REQUIRED)
find_package(ZLIB REQUIRED)
find_package(glm CONFIG REQUIRED)

file(GLOB CORE_TEST_SRC ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)

add_executable(CoreTests
	${CORE_TEST_SRC}
)

target_include_directories(CoreTests PRIVATE
	${CMAKE_SOURCE_DIR}/SCION_CORE/include
	${CMAKE_SOURCE_DIR}/SCION_FILESYSTEM/include
	${CMAKE_SOURCE_DIR}/SCION_UTILITIES/include
	${CMAKE_SOURCE_DIR}/SCION_RENDERING/include
)

# The tests link the whole core library, so a test can use any core class without listing its source file.
target_link_libraries(CoreTests PRIVATE
	SCION_CORE
	rapidjson
	GTest::gtest
	GTest::gtest_main
	ZLIB::ZLIB
	glm::glm
	glad::glad
	SDL3::SDL3
)

target_compile_options(CoreTests PRIVATE $<$<COMPILE_LANGUAGE:CXX>:${CXX_COMPILE_FLAGS}>)

set_target_properties(CoreTests PROPERTIES FOLDER "Tests")

include(GoogleTest)
gtest_discover_tests(CoreTests)
