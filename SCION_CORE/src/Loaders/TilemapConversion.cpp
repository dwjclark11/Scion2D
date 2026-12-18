#include "Core/Loaders/TilemapConversion.h"
#include "ScionUtilities/MathUtilities.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_map>

namespace Scion::Core::Loaders
{
namespace
{
/* Cells and chunk coordinates stay far from the int32 limits so the math below cannot overflow. */
constexpr float MAX_CELL_FLOAT{ 1.0e9f };
constexpr int64_t MAX_CELL{ 1000000000 };
/* World positions beyond this are always overrides. Keeps the iso float to int conversion defined. */
constexpr float MAX_ISO_WORLD{ 1.0e8f };

int32_t FloorDiv( int32_t value, int32_t divisor )
{
	int32_t quotient = value / divisor;
	if ( ( value % divisor != 0 ) && ( ( value < 0 ) != ( divisor < 0 ) ) )
		--quotient;

	return quotient;
}

float GridToWorld( int32_t cell, uint16_t tileSize )
{
	return static_cast<float>( cell ) * static_cast<float>( tileSize );
}

bool GridCell( float position, uint16_t tileSize, int32_t& cell )
{
	if ( tileSize == 0 )
		return false;

	const float fCell = std::floor( position / static_cast<float>( tileSize ) );
	if ( !( fCell > -MAX_CELL_FLOAT && fCell < MAX_CELL_FLOAT ) )
		return false;

	cell = static_cast<int32_t>( fCell );
	return position == GridToWorld( cell, tileSize );
}

bool IsoOnGrid( const TileSample& tile, uint16_t tileWidth, uint16_t tileHeight )
{
	if ( tileWidth == 0 || tileHeight == 0 )
		return false;

	if ( tile.isoCellX <= -MAX_CELL || tile.isoCellX >= MAX_CELL || tile.isoCellY <= -MAX_CELL ||
		 tile.isoCellY >= MAX_CELL )
	{
		return false;
	}

	const auto [ wx, wy ] = IsoCellToWorld( tile.isoCellX, tile.isoCellY, tileWidth, tileHeight );
	return wx == tile.x && wy == tile.y;
}

/* Cell for an override tile that has no stored cell. Safe for any float. */
std::pair<int32_t, int32_t> DeriveIsoCell( float x, float y, uint16_t tileWidth, uint16_t tileHeight )
{
	if ( tileWidth == 0 || tileHeight == 0 )
		return { 0, 0 };

	if ( !( std::fabs( x ) < MAX_ISO_WORLD && std::fabs( y ) < MAX_ISO_WORLD ) )
		return { 0, 0 };

	return IsoWorldToCell( x, y, tileWidth, tileHeight );
}

struct ChunkKey
{
	int32_t layer{ 0 };
	int32_t chunkX{ 0 };
	int32_t chunkY{ 0 };

	bool operator<( const ChunkKey& other ) const
	{
		if ( layer != other.layer )
			return layer < other.layer;
		if ( chunkX != other.chunkX )
			return chunkX < other.chunkX;
		return chunkY < other.chunkY;
	}
};
} // namespace

uint32_t PackColor( uint8_t r, uint8_t g, uint8_t b, uint8_t a )
{
	return ( static_cast<uint32_t>( r ) << 24 ) | ( static_cast<uint32_t>( g ) << 16 ) |
		   ( static_cast<uint32_t>( b ) << 8 ) | static_cast<uint32_t>( a );
}

void UnpackColor( uint32_t color, uint8_t& r, uint8_t& g, uint8_t& b, uint8_t& a )
{
	r = static_cast<uint8_t>( ( color >> 24 ) & 0xFFu );
	g = static_cast<uint8_t>( ( color >> 16 ) & 0xFFu );
	b = static_cast<uint8_t>( ( color >> 8 ) & 0xFFu );
	a = static_cast<uint8_t>( color & 0xFFu );
}

std::pair<int, int> IsoWorldToCell( float x, float y, int tileWidth, int tileHeight )
{
	// TODO: Enforce width being double height. Double width hack for now.
	float doubleWidth = static_cast<float>( tileWidth ) * 2.f;

	// Move the x position back the halfWidth of one tile.
	float xPos = x - doubleWidth * 0.5f;
	// Stretch the Y position by 2 in the negative to make the tile a square. Allows for easier rotations.
	float yPos = y * -2.f;

	// Rotate both the x and the y positions by 45 degrees
	float px = xPos * std::cos( SCION_MATH::PIOver4 ) - yPos * std::sin( SCION_MATH::PIOver4 );
	float py = xPos * std::sin( SCION_MATH::PIOver4 ) + yPos * std::cos( SCION_MATH::PIOver4 );

	float diagonal = static_cast<float>( tileHeight ) * std::sqrt( 2.f );

	int cellX = static_cast<int>( px / diagonal );
	int cellY = static_cast<int>( -py / diagonal );

	return { cellX, cellY };
}

std::pair<float, float> IsoCellToWorld( int cellX, int cellY, int tileWidth, int tileHeight )
{
	float doubleWidth = static_cast<float>( tileWidth ) * 2.f;
	float doubleWidthOver4 = doubleWidth / 4.f;
	float tileHeightOver4 = static_cast<float>( tileHeight ) / 4.f;
	const float fCellX = static_cast<float>( cellX );
	const float fCellY = static_cast<float>( cellY );

	float x = ( ( doubleWidthOver4 * fCellX ) - ( doubleWidthOver4 * fCellY ) ) * 2.f;
	float y = ( ( tileHeightOver4 * fCellX ) + ( tileHeightOver4 * fCellY ) ) * 2.f;

	return { x, y };
}

TilemapData CollectTiles( const std::vector<TileSample>& tiles, uint16_t tileWidth, uint16_t tileHeight,
						  bool bIsometric, uint16_t chunkSize, TileCollectStats* pStats )
{
	TilemapData data{};
	data.tileWidth = tileWidth;
	data.tileHeight = tileHeight;
	data.chunkSize =
		( chunkSize == 0 || chunkSize > TilemapFile::MAX_CHUNK_SIZE ) ? TilemapFile::DEFAULT_CHUNK_SIZE : chunkSize;
	data.bIsometric = bIsometric;

	TileCollectStats stats{};
	stats.tilesIn = tiles.size();

	// Sorted by layer then position so the output does not depend on the registry order.
	std::vector<size_t> order;
	order.reserve( tiles.size() );
	for ( size_t i = 0; i < tiles.size(); ++i )
	{
		if ( !std::isfinite( tiles[ i ].x ) || !std::isfinite( tiles[ i ].y ) )
		{
			++stats.tilesSkipped;
			continue;
		}

		order.push_back( i );
	}

	std::stable_sort( order.begin(), order.end(), [ & ]( size_t a, size_t b ) {
		const auto& ta = tiles[ a ];
		const auto& tb = tiles[ b ];
		if ( ta.layer != tb.layer )
			return ta.layer < tb.layer;
		if ( ta.y != tb.y )
			return ta.y < tb.y;
		return ta.x < tb.x;
	} );

	const int32_t chunkSizeI = data.chunkSize;
	const size_t cellsPerChunk = static_cast<size_t>( chunkSizeI ) * static_cast<size_t>( chunkSizeI );

	std::unordered_map<TilePaletteEntry, uint32_t, TilePaletteEntryHash> paletteLookup;
	std::map<ChunkKey, TileChunk> chunks;

	for ( size_t sampleIndex : order )
	{
		const TileSample& tile = tiles[ sampleIndex ];

		uint32_t paletteIndex{ 0 };
		if ( auto it = paletteLookup.find( tile.entry ); it != paletteLookup.end() )
		{
			paletteIndex = it->second;
		}
		else
		{
			data.palette.push_back( tile.entry );
			paletteIndex = static_cast<uint32_t>( data.palette.size() );
			paletteLookup.emplace( tile.entry, paletteIndex );
		}

		int32_t cellX{ 0 };
		int32_t cellY{ 0 };
		bool bOnGrid{ false };

		if ( bIsometric )
		{
			cellX = tile.isoCellX;
			cellY = tile.isoCellY;
			bOnGrid = IsoOnGrid( tile, tileWidth, tileHeight );
		}
		else
		{
			bOnGrid = GridCell( tile.x, tileWidth, cellX ) && GridCell( tile.y, tileHeight, cellY );
		}

		if ( bOnGrid )
		{
			const int32_t chunkX = FloorDiv( cellX, chunkSizeI );
			const int32_t chunkY = FloorDiv( cellY, chunkSizeI );
			const ChunkKey key{ .layer = tile.layer, .chunkX = chunkX, .chunkY = chunkY };

			auto [ it, bInserted ] = chunks.try_emplace( key );
			TileChunk& chunk = it->second;
			if ( bInserted )
			{
				chunk.chunkX = chunkX;
				chunk.chunkY = chunkY;
				chunk.cells.assign( cellsPerChunk, 0u );
			}

			const int32_t localX = cellX - chunkX * chunkSizeI;
			const int32_t localY = cellY - chunkY * chunkSizeI;
			uint32_t& slot = chunk.cells[ static_cast<size_t>( localY ) * chunkSizeI + localX ];

			if ( slot == 0u )
			{
				slot = paletteIndex;
				++stats.tilesOnGrid;
				continue;
			}
		}

		data.overrides.push_back( TileOverride{
			.layer = tile.layer, .paletteIndex = paletteIndex, .positionX = tile.x, .positionY = tile.y } );
		++stats.tilesOverride;
	}

	// The map is ordered by layer, then chunk, so layers come out sorted and each layer gets its chunks in order.
	for ( auto& [ key, chunk ] : chunks )
	{
		if ( data.layers.empty() || data.layers.back().layer != key.layer )
		{
			data.layers.push_back( TileLayerData{ .layer = key.layer, .chunks = {} } );
		}

		data.layers.back().chunks.push_back( std::move( chunk ) );
	}

	stats.paletteEntries = data.palette.size();
	for ( const auto& entry : data.palette )
	{
		if ( entry.animation.has_value() )
			++stats.animatedEntries;
	}

	if ( pStats )
		*pStats = stats;

	return data;
}

std::vector<TileInstance> ExpandTiles( const TilemapData& data )
{
	std::vector<TileInstance> tiles;

	const int64_t chunkSize = data.chunkSize;
	if ( chunkSize <= 0 )
		return tiles;

	const size_t cellsPerChunk = static_cast<size_t>( chunkSize * chunkSize );

	size_t count{ data.overrides.size() };
	for ( const auto& layer : data.layers )
	{
		for ( const auto& chunk : layer.chunks )
		{
			count += chunk.cells.size();
		}
	}
	tiles.reserve( count );

	for ( const auto& layer : data.layers )
	{
		for ( const auto& chunk : layer.chunks )
		{
			if ( chunk.cells.size() != cellsPerChunk )
				continue;

			for ( size_t i = 0; i < chunk.cells.size(); ++i )
			{
				const uint32_t paletteIndex = chunk.cells[ i ];
				if ( paletteIndex == 0u || paletteIndex > data.palette.size() )
					continue;

				const int64_t cellX =
					static_cast<int64_t>( chunk.chunkX ) * chunkSize + static_cast<int64_t>( i % chunkSize );
				const int64_t cellY =
					static_cast<int64_t>( chunk.chunkY ) * chunkSize + static_cast<int64_t>( i / chunkSize );
				if ( cellX <= -MAX_CELL || cellX >= MAX_CELL || cellY <= -MAX_CELL || cellY >= MAX_CELL )
					continue;

				TileInstance tile{ .paletteIndex = paletteIndex, .layer = layer.layer };
				if ( data.bIsometric )
				{
					tile.isoCellX = static_cast<int32_t>( cellX );
					tile.isoCellY = static_cast<int32_t>( cellY );
					const auto [ x, y ] = IsoCellToWorld(
						static_cast<int>( cellX ), static_cast<int>( cellY ), data.tileWidth, data.tileHeight );
					tile.x = x;
					tile.y = y;
				}
				else
				{
					tile.x = GridToWorld( static_cast<int32_t>( cellX ), data.tileWidth );
					tile.y = GridToWorld( static_cast<int32_t>( cellY ), data.tileHeight );
				}

				tiles.push_back( tile );
			}
		}
	}

	for ( const auto& tileOverride : data.overrides )
	{
		if ( tileOverride.paletteIndex == 0u || tileOverride.paletteIndex > data.palette.size() )
			continue;

		TileInstance tile{ .paletteIndex = tileOverride.paletteIndex,
						   .layer = tileOverride.layer,
						   .x = tileOverride.positionX,
						   .y = tileOverride.positionY };

		if ( data.bIsometric )
		{
			const auto [ cellX, cellY ] = DeriveIsoCell( tile.x, tile.y, data.tileWidth, data.tileHeight );
			tile.isoCellX = cellX;
			tile.isoCellY = cellY;
		}

		tiles.push_back( tile );
	}

	return tiles;
}

} // namespace Scion::Core::Loaders
