
if(WIN32)
	set(FILE_PROCESSOR_PATH "src/FileProcessor_Win.cpp")
else()
	set(FILE_PROCESSOR_PATH "src/FileProcessor_Unix.cpp")
endif()

add_library(SCION_FILESYSTEM
	# Dialogs
	"src/FileDialog.cpp"

	# Serializers
	"src/JSONSerializer.cpp"
	"src/LuaSerializer.cpp"

	# Process
	${FILE_PROCESSOR_PATH}

	# Utilities
	"src/AssetPackFile.cpp"
	"src/DirectoryWatcher.cpp"
	"src/FilesystemUtilities.cpp"
)

target_include_directories(
	SCION_FILESYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(
	SCION_FILESYSTEM PRIVATE SCION_LOGGER SDL3::SDL3 rapidjson SCION_UTILITIES
)

target_compile_options(
	SCION_FILESYSTEM PRIVATE $<$<COMPILE_LANGUAGE:CXX>:${CXX_COMPILE_FLAGS}>
)

target_precompile_headers(SCION_FILESYSTEM REUSE_FROM PCH)
