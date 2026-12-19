find_package(GTest CONFIG REQUIRED)
find_package(ZLIB REQUIRED)

file(GLOB CORE_TEST_SRC ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)

add_executable(CoreTests
	${CORE_TEST_SRC}
	${CMAKE_SOURCE_DIR}/SCION_CORE/src/Loaders/GameObjectFile.cpp
	${CMAKE_SOURCE_DIR}/SCION_CORE/src/Loaders/TilemapFile.cpp
	${CMAKE_SOURCE_DIR}/SCION_CORE/src/Loaders/TilemapConversion.cpp
	${CMAKE_SOURCE_DIR}/SCION_FILESYSTEM/src/AssetPackFile.cpp
)

target_include_directories(CoreTests PRIVATE
	${CMAKE_SOURCE_DIR}/SCION_CORE/include
	${CMAKE_SOURCE_DIR}/SCION_FILESYSTEM/include
	${CMAKE_SOURCE_DIR}/SCION_UTILITIES/include
)

target_link_libraries(CoreTests PRIVATE
	GTest::gtest
	GTest::gtest_main
	ZLIB::ZLIB
)

target_compile_options(CoreTests PRIVATE $<$<COMPILE_LANGUAGE:CXX>:${CXX_COMPILE_FLAGS}>)

set_target_properties(CoreTests PROPERTIES FOLDER "Tests")

include(GoogleTest)
gtest_discover_tests(CoreTests)
