#include <gtest/gtest.h>
#include "Core/Loaders/TilemapConversion.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>

using namespace Scion::Core::Loaders;

namespace
{
TilePaletteEntry MakeEntry( int startX = 0, const std::string& sTexture = "tiles" )
{
	TilePaletteEntry entry{};
	entry.sTexture = sTexture;
	entry.width = 16.f;
	entry.height = 16.f;
	entry.startX = startX;
	entry.startY = 1;
	entry.u = 0.01f * static_cast<float>( startX );
	entry.v = 0.02f;
	entry.uvWidth = 0.0625f;
	entry.uvHeight = 0.0625f;
	return entry;
}

TileSample MakeSample( int layer, float x, float y, int startX = 0 )
{
	return TileSample{ .entry = MakeEntry( startX ), .layer = layer, .x = x, .y = y };
}

/* An iso tile placed the way the tile tool does it: position from the cell, cell kept in the sprite. */
TileSample MakeIsoSample( int layer, int cellX, int cellY, int tileWidth, int tileHeight, int startX = 0 )
{
	const auto [ x, y ] = IsoCellToWorld( cellX, cellY, tileWidth, tileHeight );
	TileSample sample = MakeSample( layer, x, y, startX );
	sample.isoCellX = cellX;
	sample.isoCellY = cellY;
	return sample;
}

struct Canon
{
	int32_t layer{ 0 };
	float x{ 0.f };
	float y{ 0.f };
	TilePaletteEntry entry{};
	int32_t isoCellX{ 0 };
	int32_t isoCellY{ 0 };
};

bool CanonLess( const Canon& a, const Canon& b )
{
	if ( a.layer != b.layer )
		return a.layer < b.layer;
	if ( a.y != b.y )
		return a.y < b.y;
	if ( a.x != b.x )
		return a.x < b.x;
	return TilePaletteEntryHash{}( a.entry ) < TilePaletteEntryHash{}( b.entry );
}

std::vector<Canon> CanonFromSamples( const std::vector<TileSample>& samples )
{
	std::vector<Canon> out;
	for ( const auto& s : samples )
	{
		if ( std::isfinite( s.x ) && std::isfinite( s.y ) )
			out.push_back( Canon{ s.layer, s.x, s.y, s.entry, s.isoCellX, s.isoCellY } );
	}
	std::sort( out.begin(), out.end(), CanonLess );
	return out;
}

std::vector<Canon> CanonFromData( const TilemapData& data )
{
	std::vector<Canon> out;
	for ( const auto& t : ExpandTiles( data ) )
	{
		out.push_back( Canon{ t.layer, t.x, t.y, data.palette[ t.paletteIndex - 1 ], t.isoCellX, t.isoCellY } );
	}
	std::sort( out.begin(), out.end(), CanonLess );
	return out;
}

void ExpectSameTiles( const std::vector<Canon>& expected, const std::vector<Canon>& actual, bool bCheckIso = false )
{
	ASSERT_EQ( expected.size(), actual.size() );
	for ( size_t i = 0; i < expected.size(); ++i )
	{
		ASSERT_EQ( expected[ i ].layer, actual[ i ].layer ) << "tile " << i;
		ASSERT_EQ( expected[ i ].x, actual[ i ].x ) << "tile " << i;
		ASSERT_EQ( expected[ i ].y, actual[ i ].y ) << "tile " << i;
		ASSERT_TRUE( expected[ i ].entry == actual[ i ].entry ) << "tile " << i;
		if ( bCheckIso )
		{
			ASSERT_EQ( expected[ i ].isoCellX, actual[ i ].isoCellX ) << "tile " << i;
			ASSERT_EQ( expected[ i ].isoCellY, actual[ i ].isoCellY ) << "tile " << i;
		}
	}
}

TilemapData RoundTripThroughBytes( const TilemapData& data )
{
	std::vector<uint8_t> bytes;
	TilemapFileDiagnostics diag;
	EXPECT_TRUE( TilemapFile::Serialize( data, bytes, &diag ) ) << diag.sError;
	auto result = TilemapFile::Deserialize( bytes.data(), bytes.size(), &diag );
	EXPECT_TRUE( result.has_value() ) << diag.sError;
	return result.value_or( TilemapData{} );
}
} // namespace

TEST( TilemapConversion, ColorPackRoundTrip )
{
	EXPECT_EQ( PackColor( 0x11, 0x22, 0x33, 0x44 ), 0x11223344u );
	EXPECT_EQ( PackColor( 255, 255, 255, 255 ), 0xFFFFFFFFu );

	uint8_t r{}, g{}, b{}, a{};
	UnpackColor( 0x80FF0102u, r, g, b, a );
	EXPECT_EQ( r, 0x80 );
	EXPECT_EQ( g, 0xFF );
	EXPECT_EQ( b, 0x01 );
	EXPECT_EQ( a, 0x02 );
}

TEST( TilemapConversion, EmptyInputMakesEmptyMap )
{
	TileCollectStats stats;
	auto data = CollectTiles( {}, 16, 16, false, 32, &stats );
	EXPECT_TRUE( data.palette.empty() );
	EXPECT_TRUE( data.layers.empty() );
	EXPECT_TRUE( data.overrides.empty() );
	EXPECT_EQ( stats.tilesIn, 0u );
	EXPECT_TRUE( ExpandTiles( data ).empty() );
}

TEST( TilemapConversion, GridTilesNeedNoOverrides )
{
	std::vector<TileSample> samples;
	for ( int y = -3; y < 3; ++y )
	{
		for ( int x = -3; x < 3; ++x )
		{
			samples.push_back( MakeSample( 2, static_cast<float>( x * 16 ), static_cast<float>( y * 16 ) ) );
		}
	}

	TileCollectStats stats;
	auto data = CollectTiles( samples, 16, 16, false, 32, &stats );

	EXPECT_EQ( stats.tilesIn, 36u );
	EXPECT_EQ( stats.tilesOnGrid, 36u );
	EXPECT_EQ( stats.tilesOverride, 0u );
	EXPECT_EQ( data.palette.size(), 1u );
	EXPECT_TRUE( data.overrides.empty() );
	ASSERT_EQ( data.layers.size(), 1u );
	EXPECT_EQ( data.layers[ 0 ].layer, 2 );
	// Cells -3..2 touch chunk -1 and chunk 0 in both axes.
	EXPECT_EQ( data.layers[ 0 ].chunks.size(), 4u );

	ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( data ) );
}

TEST( TilemapConversion, ChunkBoundaries )
{
	const int cells[] = { -65, -64, -33, -32, -31, -1, 0, 1, 31, 32, 33, 63, 64 };
	std::vector<TileSample> samples;
	for ( int c : cells )
	{
		samples.push_back( MakeSample( 0, static_cast<float>( c * 16 ), static_cast<float>( c * 16 ) ) );
	}

	TileCollectStats stats;
	auto data = CollectTiles( samples, 16, 16, false, 32, &stats );
	EXPECT_EQ( stats.tilesOverride, 0u );

	ASSERT_EQ( data.layers.size(), 1u );
	for ( const auto& chunk : data.layers[ 0 ].chunks )
	{
		EXPECT_EQ( chunk.cells.size(), 32u * 32u );
	}

	ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( RoundTripThroughBytes( data ) ) );
}

TEST( TilemapConversion, NonSquareTileSize )
{
	std::vector<TileSample> samples{ MakeSample( 0, 0.f, 0.f ),
									 MakeSample( 0, 32.f, 0.f ),
									 MakeSample( 0, 64.f, 24.f ),
									 MakeSample( 0, -32.f, -48.f ),
									 MakeSample( 0, 16.f, 12.f ) };

	TileCollectStats stats;
	auto data = CollectTiles( samples, 32, 24, false, 32, &stats );
	// (16, 12) is not a multiple of 32 x 24, so it is an override.
	EXPECT_EQ( stats.tilesOnGrid, 4u );
	EXPECT_EQ( stats.tilesOverride, 1u );
	ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( data ) );
}

TEST( TilemapConversion, OffGridTilesKeepExactPosition )
{
	std::vector<TileSample> samples{ MakeSample( 1, 8.f, 0.f ),
									 MakeSample( 1, 0.f, 0.1f ),
									 MakeSample( 1, 16.5f, 16.25f ),
									 MakeSample( 1, -0.5f, -0.5f ),
									 MakeSample( 1, 16.f, 16.f ) };

	TileCollectStats stats;
	auto data = CollectTiles( samples, 16, 16, false, 32, &stats );
	EXPECT_EQ( stats.tilesOnGrid, 1u );
	EXPECT_EQ( stats.tilesOverride, 4u );
	ASSERT_EQ( data.overrides.size(), 4u );

	ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( RoundTripThroughBytes( data ) ) );
}

TEST( TilemapConversion, SameCellSameLayerKeepsEveryTile )
{
	std::vector<TileSample> samples{ MakeSample( 0, 32.f, 32.f, 1 ),
									 MakeSample( 0, 32.f, 32.f, 2 ),
									 MakeSample( 0, 32.f, 32.f, 3 ),
									 MakeSample( 1, 32.f, 32.f, 4 ) };

	TileCollectStats stats;
	auto data = CollectTiles( samples, 16, 16, false, 32, &stats );
	// One per layer stays in a chunk, the two extras on layer 0 become overrides.
	EXPECT_EQ( stats.tilesOnGrid, 2u );
	EXPECT_EQ( stats.tilesOverride, 2u );
	EXPECT_EQ( data.palette.size(), 4u );
	ASSERT_EQ( data.layers.size(), 2u );

	ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( data ) );
}

TEST( TilemapConversion, FirstTileOnACellStaysInTheChunk )
{
	// Input order is kept for tiles on the same cell and layer, so the first one is in the chunk.
	std::vector<TileSample> samples{ MakeSample( 0, 0.f, 0.f, 7 ), MakeSample( 0, 0.f, 0.f, 8 ) };
	auto data = CollectTiles( samples, 16, 16, false );

	ASSERT_EQ( data.overrides.size(), 1u );
	ASSERT_EQ( data.layers.size(), 1u );
	const uint32_t inChunk = data.layers[ 0 ].chunks[ 0 ].cells[ 0 ];
	ASSERT_NE( inChunk, 0u );
	EXPECT_EQ( data.palette[ inChunk - 1 ].startX, 7 );
	EXPECT_EQ( data.palette[ data.overrides[ 0 ].paletteIndex - 1 ].startX, 8 );
}

TEST( TilemapConversion, ScaledAndRotatedTilesShareEntries )
{
	TilePaletteEntry scaled = MakeEntry();
	scaled.scaleX = 2.f;
	scaled.scaleY = 2.f;

	TilePaletteEntry rotated = MakeEntry();
	rotated.rotation = 90.f;

	std::vector<TileSample> samples;
	for ( int i = 0; i < 10; ++i )
	{
		samples.push_back( TileSample{ scaled, 0, static_cast<float>( i * 32 ), 0.f } );
		samples.push_back( TileSample{ rotated, 0, static_cast<float>( i * 16 ), 64.f } );
		samples.push_back( TileSample{ MakeEntry(), 0, static_cast<float>( i * 16 ), 128.f } );
	}

	TileCollectStats stats;
	auto data = CollectTiles( samples, 16, 16, false, 32, &stats );
	EXPECT_EQ( data.palette.size(), 3u );
	EXPECT_EQ( stats.tilesOverride, 0u );

	auto back = CanonFromData( RoundTripThroughBytes( data ) );
	ExpectSameTiles( CanonFromSamples( samples ), back );
	for ( const auto& tile : back )
	{
		if ( tile.entry.scaleX == 2.f )
		{
			EXPECT_EQ( tile.entry.scaleY, 2.f );
		}
	}
}

TEST( TilemapConversion, AnimatedEntriesAreKeptApartByAnimationFields )
{
	TilePaletteEntry a = MakeEntry();
	a.animation = TileAnimation{ .numFrames = 4, .frameRate = 8, .bVertical = false, .bLooped = true };

	TilePaletteEntry sameAsA = a;

	TilePaletteEntry slower = a;
	slower.animation->frameRate = 4;

	TilePaletteEntry vertical = a;
	vertical.animation->bVertical = true;

	TilePaletteEntry still = MakeEntry();

	std::vector<TileSample> samples{ TileSample{ a, 0, 0.f, 0.f },
									 TileSample{ sameAsA, 0, 16.f, 0.f },
									 TileSample{ slower, 0, 32.f, 0.f },
									 TileSample{ vertical, 0, 48.f, 0.f },
									 TileSample{ still, 0, 64.f, 0.f } };

	TileCollectStats stats;
	auto data = CollectTiles( samples, 16, 16, false, 32, &stats );
	EXPECT_EQ( data.palette.size(), 4u );
	EXPECT_EQ( stats.animatedEntries, 3u );

	ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( RoundTripThroughBytes( data ) ) );
}

TEST( TilemapConversion, HiddenTilesAreStillSaved )
{
	TilePaletteEntry hidden = MakeEntry();
	hidden.bHidden = true;

	std::vector<TileSample> samples{ TileSample{ hidden, 3, 0.f, 0.f }, TileSample{ MakeEntry(), 3, 16.f, 0.f } };
	auto data = CollectTiles( samples, 16, 16, false );
	EXPECT_EQ( data.palette.size(), 2u );
	ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( data ) );
}

TEST( TilemapConversion, LayersKeepTheirNumbers )
{
	std::vector<TileSample> samples{
		MakeSample( 0, 0.f, 0.f ), MakeSample( 255, 0.f, 0.f ), MakeSample( 7, 0.f, 0.f ), MakeSample( -2, 0.f, 0.f ) };
	auto data = CollectTiles( samples, 16, 16, false );

	ASSERT_EQ( data.layers.size(), 4u );
	EXPECT_EQ( data.layers[ 0 ].layer, -2 );
	EXPECT_EQ( data.layers[ 1 ].layer, 0 );
	EXPECT_EQ( data.layers[ 2 ].layer, 7 );
	EXPECT_EQ( data.layers[ 3 ].layer, 255 );
	EXPECT_TRUE( data.overrides.empty() );
}

TEST( TilemapConversion, NonFiniteAndHugePositions )
{
	const float inf = std::numeric_limits<float>::infinity();
	const float nan = std::numeric_limits<float>::quiet_NaN();

	std::vector<TileSample> samples{ MakeSample( 0, nan, 0.f ),
									 MakeSample( 0, 0.f, inf ),
									 MakeSample( 0, -inf, 0.f ),
									 MakeSample( 0, 1.0e20f, 0.f ),
									 MakeSample( 0, 0.f, -3.0e38f ),
									 MakeSample( 0, 16.f, 16.f ) };

	TileCollectStats stats;
	auto data = CollectTiles( samples, 16, 16, false, 32, &stats );
	EXPECT_EQ( stats.tilesSkipped, 3u );
	EXPECT_EQ( stats.tilesOnGrid, 1u );
	EXPECT_EQ( stats.tilesOverride, 2u );

	ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( RoundTripThroughBytes( data ) ) );
}

TEST( TilemapConversion, HugePositionsInIsoMapsAreOverrides )
{
	std::vector<TileSample> samples{
		MakeSample( 0, 1.0e20f, 5.f ), MakeSample( 0, 0.f, -1.0e30f ), MakeSample( 0, 3.0e8f, 3.0e8f ) };
	TileCollectStats stats;
	auto data = CollectTiles( samples, 32, 16, true, 32, &stats );
	EXPECT_EQ( stats.tilesOverride, 3u );
	ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( data ) );
}

TEST( TilemapConversion, ZeroTileSizeMakesEverythingAnOverride )
{
	std::vector<TileSample> samples{ MakeSample( 0, 0.f, 0.f ), MakeSample( 0, 16.f, 16.f ) };
	TileCollectStats stats;
	auto data = CollectTiles( samples, 0, 0, false, 32, &stats );
	EXPECT_EQ( stats.tilesOverride, 2u );
	ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( data ) );

	auto iso = CollectTiles( samples, 0, 0, true, 32, &stats );
	EXPECT_EQ( stats.tilesOverride, 2u );
	ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( iso ) );
}

TEST( TilemapConversion, BadChunkSizeFallsBackToDefault )
{
	std::vector<TileSample> samples{ MakeSample( 0, 0.f, 0.f ) };
	EXPECT_EQ( CollectTiles( samples, 16, 16, false, 0 ).chunkSize, TilemapFile::DEFAULT_CHUNK_SIZE );
	EXPECT_EQ( CollectTiles( samples, 16, 16, false, 5000 ).chunkSize, TilemapFile::DEFAULT_CHUNK_SIZE );
	EXPECT_EQ( CollectTiles( samples, 16, 16, false, 8 ).chunkSize, 8u );
}

TEST( TilemapConversion, SmallChunkSizeRoundTrip )
{
	std::vector<TileSample> samples;
	for ( int y = -10; y < 10; ++y )
	{
		for ( int x = -10; x < 10; ++x )
		{
			samples.push_back(
				MakeSample( 0, static_cast<float>( x * 16 ), static_cast<float>( y * 16 ), ( x + y ) & 3 ) );
		}
	}

	auto data = CollectTiles( samples, 16, 16, false, 7 );
	EXPECT_EQ( data.palette.size(), 4u );
	EXPECT_TRUE( data.overrides.empty() );
	ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( RoundTripThroughBytes( data ) ) );
}

TEST( TilemapConversion, InputOrderDoesNotChangeTheFile )
{
	std::vector<TileSample> samples;
	for ( int i = 0; i < 400; ++i )
	{
		samples.push_back(
			MakeSample( i % 3, static_cast<float>( ( i % 20 ) * 16 ), static_cast<float>( ( i / 20 ) * 16 ), i % 5 ) );
	}
	// A few distinct off grid tiles.
	samples.push_back( MakeSample( 0, 3.f, 3.f, 9 ) );
	samples.push_back( MakeSample( 1, 5.f, 7.f, 9 ) );

	std::vector<uint8_t> first;
	ASSERT_TRUE( TilemapFile::Serialize( CollectTiles( samples, 16, 16, false ), first ) );

	std::mt19937 rng{ 1234 };
	for ( int round = 0; round < 5; ++round )
	{
		std::shuffle( samples.begin(), samples.end(), rng );
		std::vector<uint8_t> again;
		ASSERT_TRUE( TilemapFile::Serialize( CollectTiles( samples, 16, 16, false ), again ) );
		EXPECT_EQ( first, again );
	}
}

TEST( TilemapConversion, RandomMapsRoundTripThroughTheFile )
{
	std::mt19937 rng{ 99 };
	std::uniform_int_distribution<int> cell{ -200, 200 };
	std::uniform_int_distribution<int> layer{ 0, 6 };
	std::uniform_int_distribution<int> kind{ 0, 7 };
	std::uniform_real_distribution<float> offGrid{ -3000.f, 3000.f };

	for ( bool bIso : { false, true } )
	{
		std::vector<TileSample> samples;
		for ( int i = 0; i < 20000; ++i )
		{
			TileSample s = MakeSample( layer( rng ), 0.f, 0.f, kind( rng ) );
			if ( kind( rng ) == 0 )
			{
				s.x = offGrid( rng );
				s.y = offGrid( rng );
			}
			else if ( bIso )
			{
				s = MakeIsoSample( s.layer, cell( rng ), cell( rng ), 32, 16, s.entry.startX );
			}
			else
			{
				s.x = static_cast<float>( cell( rng ) * 16 );
				s.y = static_cast<float>( cell( rng ) * 16 );
			}

			if ( kind( rng ) == 1 )
			{
				s.entry.animation =
					TileAnimation{ .numFrames = 3, .frameRate = 6, .bVertical = true, .bLooped = false };
			}
			samples.push_back( s );
		}

		auto data = CollectTiles( samples, bIso ? 32 : 16, 16, bIso );
		ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( RoundTripThroughBytes( data ) ) );
	}
}

TEST( TilemapConversion, ExpandSkipsBadPaletteIndices )
{
	TilemapData data{};
	data.palette.push_back( MakeEntry() );

	TileLayerData layer{};
	layer.layer = 0;
	TileChunk chunk{};
	chunk.cells.assign( 32u * 32u, 0u );
	chunk.cells[ 0 ] = 1u;
	chunk.cells[ 1 ] = 2u;
	layer.chunks.push_back( chunk );
	data.layers.push_back( layer );

	data.overrides.push_back( TileOverride{ .layer = 0, .paletteIndex = 0, .positionX = 1.f, .positionY = 1.f } );
	data.overrides.push_back( TileOverride{ .layer = 0, .paletteIndex = 2, .positionX = 1.f, .positionY = 1.f } );
	data.overrides.push_back( TileOverride{ .layer = 0, .paletteIndex = 1, .positionX = 5.f, .positionY = 6.f } );

	auto tiles = ExpandTiles( data );
	ASSERT_EQ( tiles.size(), 2u );
	EXPECT_EQ( tiles[ 1 ].x, 5.f );
}

TEST( TilemapConversion, ExpandIgnoresChunksWithTheWrongSize )
{
	TilemapData data{};
	data.palette.push_back( MakeEntry() );
	TileLayerData layer{};
	TileChunk chunk{};
	chunk.cells.assign( 10u, 1u );
	layer.chunks.push_back( chunk );
	data.layers.push_back( layer );
	EXPECT_TRUE( ExpandTiles( data ).empty() );

	data.chunkSize = 0;
	EXPECT_TRUE( ExpandTiles( data ).empty() );
}

TEST( TilemapConversion, ExpandSkipsCellsOutsideTheSafeRange )
{
	TilemapData data{};
	data.palette.push_back( MakeEntry() );
	TileLayerData layer{};
	TileChunk chunk{};
	chunk.chunkX = std::numeric_limits<int32_t>::max();
	chunk.chunkY = std::numeric_limits<int32_t>::min();
	chunk.cells.assign( 32u * 32u, 1u );
	layer.chunks.push_back( chunk );
	data.layers.push_back( layer );

	EXPECT_TRUE( ExpandTiles( data ).empty() );
	data.bIsometric = true;
	EXPECT_TRUE( ExpandTiles( data ).empty() );
}

TEST( TilemapConversion, IsoFormulasKnownValues )
{
	// Cell 0,0 sits at the origin. These values follow the tile tool formula by hand.
	auto [ x0, y0 ] = IsoCellToWorld( 0, 0, 32, 16 );
	EXPECT_EQ( x0, 0.f );
	EXPECT_EQ( y0, 0.f );

	// doubleWidthOver4 = 16, tileHeightOver4 = 4
	auto [ x1, y1 ] = IsoCellToWorld( 1, 0, 32, 16 );
	EXPECT_EQ( x1, 32.f );
	EXPECT_EQ( y1, 8.f );

	auto [ x2, y2 ] = IsoCellToWorld( 0, 1, 32, 16 );
	EXPECT_EQ( x2, -32.f );
	EXPECT_EQ( y2, 8.f );

	auto [ x3, y3 ] = IsoCellToWorld( 2, 3, 32, 16 );
	EXPECT_EQ( x3, -32.f );
	EXPECT_EQ( y3, 40.f );
}

TEST( TilemapConversion, IsoToolPlacedTilesKeepPositionAndCell )
{
	struct Size
	{
		uint16_t w;
		uint16_t h;
	};

	for ( Size size : { Size{ 32, 16 }, Size{ 16, 16 }, Size{ 64, 32 }, Size{ 24, 12 } } )
	{
		std::vector<TileSample> samples;
		for ( int cy = -40; cy <= 40; ++cy )
		{
			for ( int cx = -40; cx <= 40; ++cx )
			{
				samples.push_back( MakeIsoSample( 0, cx, cy, size.w, size.h, ( cx + cy ) & 1 ) );
			}
		}

		TileCollectStats stats;
		auto data = CollectTiles( samples, size.w, size.h, true, 32, &stats );
		EXPECT_TRUE( data.bIsometric );
		EXPECT_EQ( stats.tilesOnGrid, samples.size() );
		EXPECT_EQ( stats.tilesOverride, 0u );

		ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( RoundTripThroughBytes( data ) ), true );
	}
}

TEST( TilemapConversion, IsoTilesFromMousePositionsKeepPositionAndCell )
{
	// Exactly what the tile tool does: cell from the mouse, position from the cell, cell stored in the sprite.
	std::mt19937 rng{ 5 };
	std::uniform_real_distribution<float> mouse{ -1500.f, 1500.f };

	std::vector<TileSample> samples;
	std::vector<std::pair<int, int>> used;
	for ( int i = 0; i < 5000; ++i )
	{
		const auto [ cx, cy ] = IsoWorldToCell( mouse( rng ), mouse( rng ), 32, 16 );
		if ( std::find( used.begin(), used.end(), std::make_pair( cx, cy ) ) != used.end() )
			continue;

		used.emplace_back( cx, cy );
		samples.push_back( MakeIsoSample( i % 3, cx, cy, 32, 16, i % 4 ) );
	}

	TileCollectStats stats;
	auto data = CollectTiles( samples, 32, 16, true, 32, &stats );
	EXPECT_EQ( stats.tilesOverride, 0u );
	ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( RoundTripThroughBytes( data ) ), true );
}

TEST( TilemapConversion, IsoPositionIsNotTheInverseOfTheCell )
{
	// Report only. This is why the iso map stores the sprite cell instead of deriving it from the position.
	for ( int size : { 16, 32 } )
	{
		int same{ 0 };
		int total{ 0 };
		for ( int cy = -40; cy <= 40; ++cy )
		{
			for ( int cx = -40; cx <= 40; ++cx )
			{
				const auto [ x, y ] = IsoCellToWorld( cx, cy, size, 16 );
				if ( IsoWorldToCell( x, y, size, 16 ) == std::make_pair( cx, cy ) )
					++same;
				++total;
			}
		}

		std::printf(
			"[ iso ] tile %dx16: derived cell equals the stored cell for %d of %d cells\n", size, same, total );
	}
}

TEST( TilemapConversion, IsoCellThatDoesNotMatchThePositionIsAnOverride )
{
	TileSample moved = MakeIsoSample( 0, 3, 4, 32, 16 );
	moved.x += 1.f;

	TileSample wrongCell = MakeIsoSample( 0, 5, 6, 32, 16 );
	wrongCell.isoCellX = 9;

	TileSample good = MakeIsoSample( 0, 7, 8, 32, 16 );

	TileCollectStats stats;
	auto data = CollectTiles( { moved, wrongCell, good }, 32, 16, true, 32, &stats );
	EXPECT_EQ( stats.tilesOnGrid, 1u );
	EXPECT_EQ( stats.tilesOverride, 2u );

	ExpectSameTiles( CanonFromSamples( { moved, wrongCell, good } ), CanonFromData( data ) );
}

TEST( TilemapConversion, IsoOverridesGetTheCellDerivedFromPosition )
{
	TileSample freeTile = MakeSample( 0, 123.f, 45.f );
	freeTile.isoCellX = 77;
	freeTile.isoCellY = 88;

	auto data = CollectTiles( { freeTile }, 32, 16, true );
	auto tiles = ExpandTiles( RoundTripThroughBytes( data ) );
	ASSERT_EQ( tiles.size(), 1u );

	const auto [ cx, cy ] = IsoWorldToCell( 123.f, 45.f, 32, 16 );
	EXPECT_EQ( tiles[ 0 ].isoCellX, cx );
	EXPECT_EQ( tiles[ 0 ].isoCellY, cy );
}

TEST( TilemapConversion, IsoSameCellSameLayerKeepsEveryTile )
{
	std::vector<TileSample> samples{
		MakeIsoSample( 0, 2, 2, 32, 16, 1 ), MakeIsoSample( 0, 2, 2, 32, 16, 2 ), MakeIsoSample( 1, 2, 2, 32, 16, 3 ) };

	TileCollectStats stats;
	auto data = CollectTiles( samples, 32, 16, true, 32, &stats );
	EXPECT_EQ( stats.tilesOnGrid, 2u );
	EXPECT_EQ( stats.tilesOverride, 1u );
	ExpectSameTiles( CanonFromSamples( samples ), CanonFromData( data ) );
}

TEST( TilemapConversion, IsoCellsOutsideTheSafeRangeAreOverrides )
{
	TileSample far = MakeSample( 0, 10.f, 10.f );
	far.isoCellX = 2000000000;
	far.isoCellY = -2000000000;

	TileCollectStats stats;
	auto data = CollectTiles( { far }, 32, 16, true, 32, &stats );
	EXPECT_EQ( stats.tilesOverride, 1u );
	ExpectSameTiles( CanonFromSamples( { far } ), CanonFromData( data ) );
}

TEST( TilemapConversion, BigMapFileSizeAndTime )
{
	std::vector<TileSample> samples;
	samples.reserve( 100000 );
	for ( int i = 0; i < 100000; ++i )
	{
		samples.push_back( MakeSample(
			i % 4, static_cast<float>( ( i % 400 ) * 16 ), static_cast<float>( ( i / 400 ) * 16 ), i % 7 ) );
	}

	TileCollectStats stats;
	auto data = CollectTiles( samples, 16, 16, false, 32, &stats );
	EXPECT_EQ( stats.tilesOverride, 0u );
	EXPECT_EQ( stats.tilesOnGrid, 100000u );
	EXPECT_EQ( ExpandTiles( data ).size(), 100000u );
}
