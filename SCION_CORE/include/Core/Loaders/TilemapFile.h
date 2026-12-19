#pragma once

#include <cstdint>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace Scion::Core::Loaders
{

/* Persistent animation settings of a tile palette entry. Runtime state is never stored. */
struct TileAnimation
{
	uint16_t numFrames{ 1 };
	uint16_t frameRate{ 1 };
	bool bVertical{ false };
	bool bLooped{ false };

	bool operator==( const TileAnimation& other ) const = default;
};

/* One distinct tile appearance. Palette index 0 is reserved for empty, entry i lives at palette[ i - 1 ]. */
struct TilePaletteEntry
{
	std::string sTexture{};
	float width{ 0.f };
	float height{ 0.f };
	int32_t startX{ 0 };
	int32_t startY{ 0 };
	float u{ 0.f };
	float v{ 0.f };
	float uvWidth{ 0.f };
	float uvHeight{ 0.f };
	float scaleX{ 1.f };
	float scaleY{ 1.f };
	float rotation{ 0.f };
	/* RGBA packed as stored in the file. */
	uint32_t color{ 0xFFFFFFFFu };
	bool bHidden{ false };
	bool bIsoMetric{ false };
	bool bFlipX{ false };
	bool bFlipY{ false };
	std::optional<TileAnimation> animation{};

	/* Bitwise comparison of floats, so 0.0 and -0.0 are different entries and NaN equals itself. */
	bool operator==( const TilePaletteEntry& other ) const;
};

struct TilePaletteEntryHash
{
	size_t operator()( const TilePaletteEntry& entry ) const;
};

/* chunkSize * chunkSize palette indices, row major. 0 means no tile. */
struct TileChunk
{
	int32_t chunkX{ 0 };
	int32_t chunkY{ 0 };
	std::vector<uint32_t> cells{};
};

struct TileLayerData
{
	/* The project sprite layer number. */
	int32_t layer{ 0 };
	std::vector<TileChunk> chunks{};
};

/* A tile that is off the grid, or an extra tile on an already used cell. */
struct TileOverride
{
	int32_t layer{ 0 };
	uint32_t paletteIndex{ 0 };
	float positionX{ 0.f };
	float positionY{ 0.f };
};

struct TilemapData
{
	uint16_t tileWidth{ 16 };
	uint16_t tileHeight{ 16 };
	uint16_t chunkSize{ 32 };
	bool bIsometric{ false };
	/* File option, not map content. Read sets it from the header, Write honors it. Off gives a debug file. */
	bool bCompressed{ true };
	std::vector<TilePaletteEntry> palette{};
	std::vector<TileLayerData> layers{};
	std::vector<TileOverride> overrides{};
};

struct TilemapFileDiagnostics
{
	std::string sError{};
	std::vector<std::string> warnings{};
};

/* Pure data file IO for the .stm tilemap format. No entities, no logger. */
class TilemapFile
{
  public:
	static constexpr uint16_t FORMAT_VERSION{ 1 };
	static constexpr uint16_t DEFAULT_CHUNK_SIZE{ 32 };
	static constexpr uint16_t MAX_CHUNK_SIZE{ 256 };

	/**
	 * @brief Writes the tilemap to a temp file, then renames it over the target.
	 * Empty chunks and layers without chunks are dropped. Layers and chunks are sorted, so the same
	 * data always gives the same bytes.
	 * @return false on invalid data or an IO failure. pDiag->sError says why.
	 */
	static bool Write( const TilemapData& data, const std::filesystem::path& path,
					   TilemapFileDiagnostics* pDiag = nullptr );

	/**
	 * @brief Reads and validates a tilemap file. A 0 byte file is an empty map.
	 * @return std::nullopt on any error. Never throws and never crashes on bad input.
	 */
	static std::optional<TilemapData> Read( const std::filesystem::path& path,
											TilemapFileDiagnostics* pDiag = nullptr );

	static bool Serialize( const TilemapData& data, std::vector<uint8_t>& outBytes,
						   TilemapFileDiagnostics* pDiag = nullptr );

	static std::optional<TilemapData> Deserialize( const uint8_t* pBytes, size_t size,
												   TilemapFileDiagnostics* pDiag = nullptr );
};

} // namespace Scion::Core::Loaders
