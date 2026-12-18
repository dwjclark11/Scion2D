#pragma once

#include "Core/Loaders/TilemapFile.h"
#include <cstdint>
#include <utility>
#include <vector>

/*
 * Engine free conversion between loose tiles and TilemapData.
 * No registry, no logger. TilemapLoader wraps this with the entity code.
 */
namespace Scion::Core::Loaders
{

/* One tile as it exists in a registry. The entry holds everything that is not position or layer. */
struct TileSample
{
	TilePaletteEntry entry{};
	int32_t layer{ 0 };
	float x{ 0.f };
	float y{ 0.f };
	/* The iso cell of the sprite. Only used on isometric maps. */
	int32_t isoCellX{ 0 };
	int32_t isoCellY{ 0 };
};

/* One tile that comes out of a TilemapData. paletteIndex is 1 based, same as in the file. */
struct TileInstance
{
	uint32_t paletteIndex{ 0 };
	int32_t layer{ 0 };
	float x{ 0.f };
	float y{ 0.f };
	/* Isometric maps only. The cell that was stored for a chunk tile, or derived from the position for an override. */
	int32_t isoCellX{ 0 };
	int32_t isoCellY{ 0 };
};

struct TileCollectStats
{
	size_t tilesIn{ 0 };
	size_t tilesOnGrid{ 0 };
	size_t tilesOverride{ 0 };
	/* Tiles that were dropped because their position is not a finite number. */
	size_t tilesSkipped{ 0 };
	size_t paletteEntries{ 0 };
	size_t animatedEntries{ 0 };
};

/* Pack and unpack the file color. Red is the top byte, alpha is the bottom byte. */
uint32_t PackColor( uint8_t r, uint8_t g, uint8_t b, uint8_t a );
void UnpackColor( uint32_t color, uint8_t& r, uint8_t& g, uint8_t& b, uint8_t& a );

/*
 * Same math as the old ConvertWorldPosToIsoCoords, which now calls this.
 * This is NOT the inverse of IsoCellToWorld. The tile tool places a tile at IsoCellToWorld( cell ) and keeps
 * that cell in the sprite, so an isometric map stores the sprite cell and never derives it from the position.
 */
std::pair<int, int> IsoWorldToCell( float x, float y, int tileWidth, int tileHeight );

/* Same math as the tile tool uses to place an iso tile from its cell. */
std::pair<float, float> IsoCellToWorld( int cellX, int cellY, int tileWidth, int tileHeight );

/**
 * @brief Turns loose tiles into TilemapData.
 */
TilemapData CollectTiles( const std::vector<TileSample>& tiles, uint16_t tileWidth, uint16_t tileHeight,
						  bool bIsometric, uint16_t chunkSize = TilemapFile::DEFAULT_CHUNK_SIZE,
						  TileCollectStats* pStats = nullptr );

/**
 * @brief Lists every tile of the map. Chunk tiles first, in layer and chunk order, then the overrides.
 * Palette indices that are out of range are skipped.
 */
std::vector<TileInstance> ExpandTiles( const TilemapData& data );

} // namespace Scion::Core::Loaders
