#include <gtest/gtest.h>
#include "Core/Loaders/TilemapFile.h"
#include <zlib.h>
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <random>

using namespace Scion::Core::Loaders;
namespace fs = std::filesystem;

namespace
{
uint32_t Bits( float f )
{
	return std::bit_cast<uint32_t>( f );
}

bool SameOverride( const TileOverride& a, const TileOverride& b )
{
	return a.layer == b.layer && a.paletteIndex == b.paletteIndex && Bits( a.positionX ) == Bits( b.positionX ) &&
		   Bits( a.positionY ) == Bits( b.positionY );
}

bool SameMap( const TilemapData& a, const TilemapData& b )
{
	if ( a.tileWidth != b.tileWidth || a.tileHeight != b.tileHeight || a.chunkSize != b.chunkSize ||
		 a.bIsometric != b.bIsometric || a.bCompressed != b.bCompressed )
		return false;

	if ( a.palette != b.palette || a.layers.size() != b.layers.size() || a.overrides.size() != b.overrides.size() )
		return false;

	for ( size_t i = 0; i < a.layers.size(); ++i )
	{
		const auto& la = a.layers[ i ];
		const auto& lb = b.layers[ i ];
		if ( la.layer != lb.layer || la.chunks.size() != lb.chunks.size() )
			return false;

		for ( size_t c = 0; c < la.chunks.size(); ++c )
		{
			if ( la.chunks[ c ].chunkX != lb.chunks[ c ].chunkX || la.chunks[ c ].chunkY != lb.chunks[ c ].chunkY ||
				 la.chunks[ c ].cells != lb.chunks[ c ].cells )
				return false;
		}
	}

	for ( size_t i = 0; i < a.overrides.size(); ++i )
	{
		if ( !SameOverride( a.overrides[ i ], b.overrides[ i ] ) )
			return false;
	}

	return true;
}

TilePaletteEntry MakeEntry( int index, bool bAnimated = false )
{
	TilePaletteEntry entry;
	entry.sTexture = "tex_" + std::to_string( index % 7 );
	entry.width = 16.f;
	entry.height = 16.f;
	entry.startX = index % 40;
	entry.startY = index / 40;
	entry.u = static_cast<float>( entry.startX ) * 16.f / 640.f + 0.5f / 640.f;
	entry.v = static_cast<float>( entry.startY ) * 16.f / 640.f + 0.5f / 640.f;
	entry.uvWidth = 16.f / 640.f;
	entry.uvHeight = 16.f / 640.f;
	entry.color = 0xFFFFFFFFu - static_cast<uint32_t>( index );
	if ( bAnimated )
		entry.animation = TileAnimation{ static_cast<uint16_t>( 2 + index % 5 ),
										 static_cast<uint16_t>( 4 + index % 3 ),
										 ( index % 2 ) == 0,
										 ( index % 3 ) != 0 };

	return entry;
}

TileChunk MakeChunk( int32_t x, int32_t y, uint16_t chunkSize, std::mt19937& rng, uint32_t paletteCount,
					 int fillPercent )
{
	TileChunk chunk;
	chunk.chunkX = x;
	chunk.chunkY = y;
	chunk.cells.assign( static_cast<size_t>( chunkSize ) * chunkSize, 0 );
	for ( auto& cell : chunk.cells )
	{
		if ( static_cast<int>( rng() % 100 ) < fillPercent )
			cell = 1 + rng() % paletteCount;
	}

	chunk.cells[ rng() % chunk.cells.size() ] = 1 + rng() % paletteCount;
	return chunk;
}

TilemapData MakeMap( uint32_t seed, int layerCount, int chunksW, int chunksH, uint32_t paletteCount, int fillPercent )
{
	std::mt19937 rng{ seed };
	TilemapData data;
	for ( uint32_t i = 0; i < paletteCount; ++i )
		data.palette.push_back( MakeEntry( static_cast<int>( i ), ( i % 5 ) == 0 ) );

	for ( int l = 0; l < layerCount; ++l )
	{
		TileLayerData layer;
		layer.layer = l * 10;
		for ( int y = 0; y < chunksH; ++y )
		{
			for ( int x = 0; x < chunksW; ++x )
				layer.chunks.push_back(
					MakeChunk( x - chunksW / 2, y - chunksH / 2, data.chunkSize, rng, paletteCount, fillPercent ) );
		}

		data.layers.push_back( std::move( layer ) );
	}

	return data;
}

std::vector<uint8_t> ToBytes( const TilemapData& data )
{
	std::vector<uint8_t> bytes;
	TilemapFileDiagnostics diag;
	EXPECT_TRUE( TilemapFile::Serialize( data, bytes, &diag ) ) << diag.sError;
	return bytes;
}

void FixCrc( std::vector<uint8_t>& bytes )
{
	const size_t body = bytes.size() - 4;
	const uint32_t crc = static_cast<uint32_t>( crc32( 0L, bytes.data(), static_cast<uInt>( body ) ) );
	for ( int i = 0; i < 4; ++i )
		bytes[ body + i ] = static_cast<uint8_t>( crc >> ( 8 * i ) );
}

void Patch16( std::vector<uint8_t>& bytes, size_t offset, uint16_t v )
{
	bytes[ offset ] = static_cast<uint8_t>( v );
	bytes[ offset + 1 ] = static_cast<uint8_t>( v >> 8 );
}

void Patch32( std::vector<uint8_t>& bytes, size_t offset, uint32_t v )
{
	for ( int i = 0; i < 4; ++i )
		bytes[ offset + i ] = static_cast<uint8_t>( v >> ( 8 * i ) );
}

bool ErrorContains( const TilemapFileDiagnostics& diag, const char* pText )
{
	return diag.sError.find( pText ) != std::string::npos;
}

class TilemapFileFiles : public ::testing::Test
{
  protected:
	void SetUp() override
	{
		m_Dir = fs::temp_directory_path() / ( "scion_stm_tests_" + std::to_string( std::random_device{}() ) );
		fs::create_directories( m_Dir );
	}

	void TearDown() override
	{
		std::error_code ec;
		fs::remove_all( m_Dir, ec );
	}

	fs::path m_Dir;
};

constexpr size_t OFF_VERSION{ 4 };
constexpr size_t OFF_FLAGS{ 6 };
constexpr size_t OFF_PALETTE_COUNT{ 14 };
constexpr size_t OFF_FIRST_ENTRY{ 26 };
constexpr size_t OFF_ENTRY_FLAGS{ OFF_FIRST_ENTRY + 50 };
constexpr size_t OFF_ANIM_FRAMES{ OFF_ENTRY_FLAGS + 1 };
constexpr size_t OFF_ANIM_RATE{ OFF_ANIM_FRAMES + 2 };
} // namespace

TEST( TilemapFileTest, EmptyMapRoundTrip )
{
	TilemapData data;
	auto bytes = ToBytes( data );
	auto result = TilemapFile::Deserialize( bytes.data(), bytes.size() );
	ASSERT_TRUE( result.has_value() );
	EXPECT_TRUE( SameMap( data, *result ) );
}

TEST( TilemapFileTest, ZeroBytesIsEmptyMap )
{
	auto result = TilemapFile::Deserialize( nullptr, 0 );
	ASSERT_TRUE( result.has_value() );
	EXPECT_TRUE( result->layers.empty() );
	EXPECT_TRUE( result->palette.empty() );
}

TEST_F( TilemapFileFiles, ZeroByteFileIsEmptyMap )
{
	const fs::path path = m_Dir / "empty.stm";
	std::ofstream{ path, std::ios::binary };
	auto result = TilemapFile::Read( path );
	ASSERT_TRUE( result.has_value() );
	EXPECT_TRUE( result->layers.empty() );
}

TEST_F( TilemapFileFiles, MissingFileGivesError )
{
	TilemapFileDiagnostics diag;
	auto result = TilemapFile::Read( m_Dir / "nope.stm", &diag );
	EXPECT_FALSE( result.has_value() );
	EXPECT_FALSE( diag.sError.empty() );
}

TEST_F( TilemapFileFiles, FileRoundTripLeavesNoTempFile )
{
	auto data = MakeMap( 1, 2, 3, 3, 40, 60 );
	data.bIsometric = true;
	const fs::path path = m_Dir / "map.stm";
	TilemapFileDiagnostics diag;
	ASSERT_TRUE( TilemapFile::Write( data, path, &diag ) ) << diag.sError;
	EXPECT_FALSE( fs::exists( m_Dir / "map.stm.tmp" ) );

	auto result = TilemapFile::Read( path, &diag );
	ASSERT_TRUE( result.has_value() ) << diag.sError;
	EXPECT_TRUE( SameMap( data, *result ) );

	data.palette.push_back( MakeEntry( 999 ) );
	ASSERT_TRUE( TilemapFile::Write( data, path, &diag ) ) << diag.sError;
	result = TilemapFile::Read( path, &diag );
	ASSERT_TRUE( result.has_value() );
	EXPECT_EQ( result->palette.size(), 41u );
}

TEST_F( TilemapFileFiles, WriteToMissingFolderFails )
{
	TilemapFileDiagnostics diag;
	EXPECT_FALSE( TilemapFile::Write( TilemapData{}, m_Dir / "no_such_dir" / "map.stm", &diag ) );
	EXPECT_FALSE( diag.sError.empty() );
}

TEST( TilemapFileTest, NegativeChunksAndOneTile )
{
	TilemapData data;
	data.palette.push_back( MakeEntry( 0 ) );
	TileLayerData layer;
	layer.layer = 3;
	TileChunk chunk;
	chunk.chunkX = -7;
	chunk.chunkY = -1000000;
	chunk.cells.assign( 1024, 0 );
	chunk.cells[ 1023 ] = 1;
	layer.chunks.push_back( chunk );
	data.layers.push_back( layer );

	auto bytes = ToBytes( data );
	auto result = TilemapFile::Deserialize( bytes.data(), bytes.size() );
	ASSERT_TRUE( result.has_value() );
	EXPECT_TRUE( SameMap( data, *result ) );
}

TEST( TilemapFileTest, OverridesRoundTrip )
{
	auto data = MakeMap( 2, 1, 1, 1, 5, 50 );
	data.overrides.push_back( { 0, 1, -13.5f, 7.25f } );
	data.overrides.push_back( { 0, 5, 100000.f, -100000.f } );
	data.overrides.push_back( { 255, 2, 0.f, 0.f } );

	auto bytes = ToBytes( data );
	auto result = TilemapFile::Deserialize( bytes.data(), bytes.size() );
	ASSERT_TRUE( result.has_value() );
	EXPECT_TRUE( SameMap( data, *result ) );
}

TEST( TilemapFileTest, LayerNumbersWithGapsAnd255 )
{
	auto data = MakeMap( 3, 1, 1, 1, 4, 50 );
	data.layers.clear();
	for ( int32_t value : { 0, 10, 20, 255 } )
	{
		std::mt19937 rng{ static_cast<uint32_t>( value ) };
		TileLayerData layer;
		layer.layer = value;
		layer.chunks.push_back( MakeChunk( 0, 0, data.chunkSize, rng, 4, 30 ) );
		data.layers.push_back( layer );
	}

	TilemapFileDiagnostics diag;
	auto bytes = ToBytes( data );
	auto result = TilemapFile::Deserialize( bytes.data(), bytes.size(), &diag );
	ASSERT_TRUE( result.has_value() );
	EXPECT_TRUE( SameMap( data, *result ) );
	EXPECT_TRUE( diag.warnings.empty() );
}

TEST( TilemapFileTest, LayerOutsideProjectRangeLoadsWithWarning )
{
	auto data = MakeMap( 4, 1, 1, 1, 4, 50 );
	std::mt19937 rng{ 9 };
	TileLayerData high;
	high.layer = 300;
	high.chunks.push_back( MakeChunk( 0, 0, data.chunkSize, rng, 4, 30 ) );
	TileLayerData low;
	low.layer = -5;
	low.chunks.push_back( MakeChunk( 0, 0, data.chunkSize, rng, 4, 30 ) );
	data.layers.insert( data.layers.begin(), low );
	data.layers.push_back( high );
	data.overrides.push_back( { 1000, 1, 1.f, 2.f } );

	TilemapFileDiagnostics diag;
	auto bytes = ToBytes( data );
	auto result = TilemapFile::Deserialize( bytes.data(), bytes.size(), &diag );
	ASSERT_TRUE( result.has_value() ) << diag.sError;
	EXPECT_TRUE( SameMap( data, *result ) );
	EXPECT_EQ( diag.warnings.size(), 3u );
}

TEST( TilemapFileTest, MixedAnimatedAndPlainEntriesWithAnimatedLast )
{
	TilemapData data;
	data.palette.push_back( MakeEntry( 0, false ) );
	data.palette.push_back( MakeEntry( 1, true ) );
	data.palette.push_back( MakeEntry( 2, false ) );
	data.palette.push_back( MakeEntry( 3, true ) );
	data.palette.back().animation = TileAnimation{ 65535, 65535, true, true };

	auto bytes = ToBytes( data );
	auto result = TilemapFile::Deserialize( bytes.data(), bytes.size() );
	ASSERT_TRUE( result.has_value() );
	EXPECT_TRUE( SameMap( data, *result ) );
	EXPECT_FALSE( result->palette[ 0 ].animation.has_value() );
	ASSERT_TRUE( result->palette[ 3 ].animation.has_value() );
	EXPECT_EQ( result->palette[ 3 ].animation->numFrames, 65535 );
}

TEST( TilemapFileTest, BadAnimationBlocksAreErrors )
{
	TilemapData data;
	data.palette.push_back( MakeEntry( 0, true ) );
	const auto good = ToBytes( data );
	TilemapFileDiagnostics diag;

	auto zeroFrames = good;
	Patch16( zeroFrames, OFF_ANIM_FRAMES, 0 );
	FixCrc( zeroFrames );
	EXPECT_FALSE( TilemapFile::Deserialize( zeroFrames.data(), zeroFrames.size(), &diag ).has_value() );
	EXPECT_TRUE( ErrorContains( diag, "animation" ) ) << diag.sError;

	auto zeroRate = good;
	Patch16( zeroRate, OFF_ANIM_RATE, 0 );
	FixCrc( zeroRate );
	EXPECT_FALSE( TilemapFile::Deserialize( zeroRate.data(), zeroRate.size(), &diag ).has_value() );
	EXPECT_TRUE( ErrorContains( diag, "animation" ) ) << diag.sError;

	std::vector<uint8_t> cut( good.begin(), good.begin() + OFF_ANIM_FRAMES + 2 );
	cut.insert( cut.end(), 4, 0 );
	FixCrc( cut );
	EXPECT_FALSE( TilemapFile::Deserialize( cut.data(), cut.size(), &diag ).has_value() );
	EXPECT_TRUE( ErrorContains( diag, "cut off" ) ) << diag.sError;
}

TEST( TilemapFileTest, WriterRejectsInvalidAnimation )
{
	TilemapData data;
	data.palette.push_back( MakeEntry( 0, true ) );
	data.palette[ 0 ].animation->numFrames = 0;
	std::vector<uint8_t> bytes;
	TilemapFileDiagnostics diag;
	EXPECT_FALSE( TilemapFile::Serialize( data, bytes, &diag ) );

	data.palette[ 0 ].animation->numFrames = 4;
	data.palette[ 0 ].animation->frameRate = 0;
	EXPECT_FALSE( TilemapFile::Serialize( data, bytes, &diag ) );
}

TEST( TilemapFileTest, UvsRoundTripBitForBit )
{
	TilemapData data;
	const float values[] = {
		0.f, -0.f, 1.f / 3.f, 0.0078125f, 16.f / 640.f, 0.5f / 640.f + 16.f / 640.f, 1.0e-40f, 123456.789f, -2.5f };
	for ( float value : values )
	{
		auto entry = MakeEntry( static_cast<int>( data.palette.size() ) );
		entry.u = value;
		entry.v = -value;
		entry.uvWidth = value;
		entry.uvHeight = value * 2.f;
		entry.scaleX = value;
		entry.rotation = value;
		data.palette.push_back( entry );
	}

	auto bytes = ToBytes( data );
	auto result = TilemapFile::Deserialize( bytes.data(), bytes.size() );
	ASSERT_TRUE( result.has_value() );
	ASSERT_EQ( result->palette.size(), data.palette.size() );
	for ( size_t i = 0; i < data.palette.size(); ++i )
	{
		EXPECT_EQ( Bits( result->palette[ i ].u ), Bits( data.palette[ i ].u ) );
		EXPECT_EQ( Bits( result->palette[ i ].v ), Bits( data.palette[ i ].v ) );
		EXPECT_EQ( Bits( result->palette[ i ].uvWidth ), Bits( data.palette[ i ].uvWidth ) );
		EXPECT_EQ( Bits( result->palette[ i ].uvHeight ), Bits( data.palette[ i ].uvHeight ) );
	}
}

TEST( TilemapFileTest, AllEntryFieldsRoundTrip )
{
	TilemapData data;
	TilePaletteEntry entry;
	entry.sTexture = "a texture with spaces.png";
	entry.width = 32.f;
	entry.height = 48.f;
	entry.startX = -3;
	entry.startY = 2000000000;
	entry.u = 0.25f;
	entry.v = 0.5f;
	entry.uvWidth = 0.125f;
	entry.uvHeight = 0.0625f;
	entry.scaleX = 2.f;
	entry.scaleY = -2.f;
	entry.rotation = 90.f;
	entry.color = 0x11223344u;
	entry.bHidden = true;
	entry.bIsoMetric = true;
	entry.bFlipX = true;
	entry.bFlipY = true;
	data.palette.push_back( entry );
	data.tileWidth = 64;
	data.tileHeight = 32;
	data.bIsometric = true;

	auto bytes = ToBytes( data );
	auto result = TilemapFile::Deserialize( bytes.data(), bytes.size() );
	ASSERT_TRUE( result.has_value() );
	EXPECT_TRUE( SameMap( data, *result ) );
	EXPECT_EQ( result->palette[ 0 ].sTexture, entry.sTexture );
}

TEST( TilemapFileTest, WidePaletteIndices )
{
	TilemapData data;
	for ( int i = 0; i < 70000; ++i )
	{
		TilePaletteEntry entry = MakeEntry( i % 50 );
		entry.startX = i;
		data.palette.push_back( entry );
	}

	TileLayerData layer;
	layer.layer = 1;
	TileChunk chunk;
	chunk.cells.assign( 1024, 0 );
	chunk.cells[ 0 ] = 70000;
	chunk.cells[ 1 ] = 65536;
	chunk.cells[ 2 ] = 1;
	layer.chunks.push_back( chunk );
	data.layers.push_back( layer );

	auto bytes = ToBytes( data );
	EXPECT_NE( bytes[ OFF_FLAGS ] & 4, 0 );
	auto result = TilemapFile::Deserialize( bytes.data(), bytes.size() );
	ASSERT_TRUE( result.has_value() );
	EXPECT_TRUE( SameMap( data, *result ) );

	data.palette.resize( 65535 );
	data.layers[ 0 ].chunks[ 0 ].cells[ 0 ] = 65535;
	data.layers[ 0 ].chunks[ 0 ].cells[ 1 ] = 2;
	bytes = ToBytes( data );
	EXPECT_EQ( bytes[ OFF_FLAGS ] & 4, 0 );
	result = TilemapFile::Deserialize( bytes.data(), bytes.size() );
	ASSERT_TRUE( result.has_value() );
	EXPECT_TRUE( SameMap( data, *result ) );
}

TEST( TilemapFileTest, UncompressedAndOddChunkSizes )
{
	for ( uint16_t chunkSize : { uint16_t{ 1 }, uint16_t{ 8 }, uint16_t{ 256 } } )
	{
		TilemapData data = MakeMap( 5, 1, 2, 2, 6, 40 );
		data.layers.clear();
		data.chunkSize = chunkSize;
		std::mt19937 rng{ chunkSize };
		TileLayerData layer;
		layer.layer = 2;
		layer.chunks.push_back( MakeChunk( 0, 0, chunkSize, rng, 6, 50 ) );
		layer.chunks.push_back( MakeChunk( 1, 0, chunkSize, rng, 6, 50 ) );
		data.layers.push_back( layer );

		for ( bool bCompressed : { true, false } )
		{
			data.bCompressed = bCompressed;
			auto bytes = ToBytes( data );
			auto result = TilemapFile::Deserialize( bytes.data(), bytes.size() );
			ASSERT_TRUE( result.has_value() ) << "chunkSize " << chunkSize;
			EXPECT_TRUE( SameMap( data, *result ) ) << "chunkSize " << chunkSize;
		}
	}
}

TEST( TilemapFileTest, WriterDropsEmptyChunksAndSortsForStableBytes )
{
	auto data = MakeMap( 6, 3, 3, 2, 10, 50 );
	auto bytes = ToBytes( data );

	auto shuffled = data;
	std::reverse( shuffled.layers.begin(), shuffled.layers.end() );
	for ( auto& layer : shuffled.layers )
		std::reverse( layer.chunks.begin(), layer.chunks.end() );

	TileChunk empty;
	empty.chunkX = 50;
	empty.chunkY = 50;
	empty.cells.assign( 1024, 0 );
	shuffled.layers[ 0 ].chunks.push_back( empty );
	TileLayerData emptyLayer;
	emptyLayer.layer = 77;
	emptyLayer.chunks.push_back( empty );
	shuffled.layers.push_back( emptyLayer );

	EXPECT_EQ( ToBytes( shuffled ), bytes );
}

TEST( TilemapFileTest, WriterRejectsBadData )
{
	std::vector<uint8_t> bytes;
	TilemapFileDiagnostics diag;
	auto good = MakeMap( 7, 1, 1, 1, 4, 50 );

	auto duplicateLayer = good;
	duplicateLayer.layers.push_back( good.layers[ 0 ] );
	EXPECT_FALSE( TilemapFile::Serialize( duplicateLayer, bytes, &diag ) );

	auto duplicateChunk = good;
	duplicateChunk.layers[ 0 ].chunks.push_back( good.layers[ 0 ].chunks[ 0 ] );
	EXPECT_FALSE( TilemapFile::Serialize( duplicateChunk, bytes, &diag ) );

	auto badCell = good;
	badCell.layers[ 0 ].chunks[ 0 ].cells[ 0 ] = 99;
	EXPECT_FALSE( TilemapFile::Serialize( badCell, bytes, &diag ) );

	auto badSize = good;
	badSize.layers[ 0 ].chunks[ 0 ].cells.pop_back();
	EXPECT_FALSE( TilemapFile::Serialize( badSize, bytes, &diag ) );

	auto badOverride = good;
	badOverride.overrides.push_back( { 0, 0, 0.f, 0.f } );
	EXPECT_FALSE( TilemapFile::Serialize( badOverride, bytes, &diag ) );

	auto nanOverride = good;
	nanOverride.overrides.push_back( { 0, 1, std::numeric_limits<float>::quiet_NaN(), 0.f } );
	EXPECT_FALSE( TilemapFile::Serialize( nanOverride, bytes, &diag ) );

	auto badChunkSize = good;
	badChunkSize.chunkSize = 0;
	EXPECT_FALSE( TilemapFile::Serialize( badChunkSize, bytes, &diag ) );
	badChunkSize.chunkSize = 257;
	EXPECT_FALSE( TilemapFile::Serialize( badChunkSize, bytes, &diag ) );

	auto badTile = good;
	badTile.tileWidth = 0;
	EXPECT_FALSE( TilemapFile::Serialize( badTile, bytes, &diag ) );
}

TEST( TilemapFileTest, BadMagicAndVersion )
{
	auto bytes = ToBytes( MakeMap( 8, 1, 1, 1, 4, 50 ) );
	TilemapFileDiagnostics diag;

	auto badMagic = bytes;
	badMagic[ 0 ] = 'X';
	EXPECT_FALSE( TilemapFile::Deserialize( badMagic.data(), badMagic.size(), &diag ).has_value() );
	EXPECT_TRUE( ErrorContains( diag, "magic" ) ) << diag.sError;

	for ( uint16_t version : { uint16_t{ 0 }, uint16_t{ 2 }, uint16_t{ 65535 } } )
	{
		auto wrong = bytes;
		Patch16( wrong, OFF_VERSION, version );
		FixCrc( wrong );
		EXPECT_FALSE( TilemapFile::Deserialize( wrong.data(), wrong.size(), &diag ).has_value() );
		EXPECT_TRUE( ErrorContains( diag, "version" ) ) << diag.sError;
	}
}

TEST( TilemapFileTest, EveryTruncationIsAnError )
{
	auto bytes = ToBytes( MakeMap( 9, 2, 2, 1, 12, 50 ) );
	for ( size_t length = 1; length < bytes.size(); ++length )
	{
		TilemapFileDiagnostics diag;
		auto result = TilemapFile::Deserialize( bytes.data(), length, &diag );
		EXPECT_FALSE( result.has_value() ) << "length " << length;
		EXPECT_FALSE( diag.sError.empty() ) << "length " << length;
	}
}

TEST( TilemapFileTest, EveryTruncationWithValidCrcIsAnError )
{
	auto bytes = ToBytes( MakeMap( 10, 2, 2, 1, 12, 50 ) );
	for ( size_t length = 30; length < bytes.size(); ++length )
	{
		std::vector<uint8_t> cut( bytes.begin(), bytes.begin() + length );
		FixCrc( cut );
		EXPECT_FALSE( TilemapFile::Deserialize( cut.data(), cut.size() ).has_value() ) << "length " << length;
	}
}

TEST( TilemapFileTest, EverySingleBitFlipIsCaughtByCrc )
{
	auto bytes = ToBytes( MakeMap( 11, 1, 1, 1, 6, 50 ) );
	for ( size_t i = 0; i < bytes.size(); ++i )
	{
		auto flipped = bytes;
		flipped[ i ] ^= 0x10;
		EXPECT_FALSE( TilemapFile::Deserialize( flipped.data(), flipped.size() ).has_value() ) << "byte " << i;
	}
}

TEST( TilemapFileTest, HostileFilesWithValidCrcNeverCrash )
{
	auto data = MakeMap( 12, 2, 2, 2, 12, 50 );
	data.overrides.push_back( { 0, 3, 5.f, 6.f } );
	const auto bytes = ToBytes( data );
	std::mt19937 rng{ 1234 };

	for ( size_t i = 0; i < bytes.size() - 4; ++i )
	{
		for ( int attempt = 0; attempt < 6; ++attempt )
		{
			auto hostile = bytes;
			hostile[ i ] = static_cast<uint8_t>( rng() );
			FixCrc( hostile );
			TilemapFileDiagnostics diag;
			auto result = TilemapFile::Deserialize( hostile.data(), hostile.size(), &diag );
			if ( !result )
			{
				EXPECT_FALSE( diag.sError.empty() );
			}
		}
	}

	auto hugeCount = bytes;
	Patch32( hugeCount, OFF_PALETTE_COUNT, 0xFFFFFFFFu );
	FixCrc( hugeCount );
	TilemapFileDiagnostics diag;
	EXPECT_FALSE( TilemapFile::Deserialize( hugeCount.data(), hugeCount.size(), &diag ).has_value() );

	std::vector<uint8_t> noise( 4096 );
	for ( auto& b : noise )
		b = static_cast<uint8_t>( rng() );
	EXPECT_FALSE( TilemapFile::Deserialize( noise.data(), noise.size() ).has_value() );
}

TEST( TilemapFileTest, UnknownFlagsAreRejected )
{
	auto bytes = ToBytes( MakeMap( 13, 1, 1, 1, 4, 50 ) );
	bytes[ OFF_FLAGS ] |= 0x80;
	FixCrc( bytes );
	TilemapFileDiagnostics diag;
	EXPECT_FALSE( TilemapFile::Deserialize( bytes.data(), bytes.size(), &diag ).has_value() );
}

TEST( TilemapFileTest, PaletteEntryEqualityAndHash )
{
	TilePaletteEntryHash hasher;
	auto a = MakeEntry( 5, true );
	auto b = MakeEntry( 5, true );
	EXPECT_EQ( a, b );
	EXPECT_EQ( hasher( a ), hasher( b ) );

	b.u += 0.001f;
	EXPECT_NE( a, b );

	b = a;
	b.animation->frameRate += 1;
	EXPECT_NE( a, b );

	b = a;
	b.animation.reset();
	EXPECT_NE( a, b );

	b = a;
	b.bFlipX = true;
	EXPECT_NE( a, b );

	b = a;
	a.rotation = -0.f;
	b.rotation = 0.f;
	EXPECT_NE( a, b );
}

TEST( TilemapFileTest, TexturesAreStoredOnceAndFieldsOfSameTexturePaletteSurvive )
{
	TilemapData data;
	for ( int i = 0; i < 1000; ++i )
	{
		auto entry = MakeEntry( i );
		entry.sTexture = "one_shared_texture_name_for_all_entries";
		entry.startX = i;
		data.palette.push_back( entry );
	}

	auto bytes = ToBytes( data );
	EXPECT_LT( bytes.size(), 1000u * 56u + 26u + 2u + 2u + 40u + 4u + 1u );
	auto result = TilemapFile::Deserialize( bytes.data(), bytes.size() );
	ASSERT_TRUE( result.has_value() );
	EXPECT_TRUE( SameMap( data, *result ) );
}

TEST( TilemapFileTest, UniformChunkCompressesToAFewBytes )
{
	TilemapData data;
	data.palette.push_back( MakeEntry( 0 ) );
	TileLayerData layer;
	layer.layer = 0;
	for ( int x = 0; x < 100; ++x )
	{
		TileChunk chunk;
		chunk.chunkX = x;
		chunk.chunkY = 0;
		chunk.cells.assign( 1024, 1 );
		layer.chunks.push_back( chunk );
	}

	data.layers.push_back( layer );
	auto bytes = ToBytes( data );
	EXPECT_LT( bytes.size(), 100u * 40u + 200u );
	auto result = TilemapFile::Deserialize( bytes.data(), bytes.size() );
	ASSERT_TRUE( result.has_value() );
	EXPECT_TRUE( SameMap( data, *result ) );
}

TEST( TilemapFileTest, HundredThousandTilesRoundTrip )
{
	auto data = MakeMap( 14, 1, 10, 10, 250, 100 );
	size_t tiles = 0;
	for ( const auto& chunk : data.layers[ 0 ].chunks )
		tiles += chunk.cells.size();

	EXPECT_GE( tiles, 100000u );
	auto bytes = ToBytes( data );
	auto result = TilemapFile::Deserialize( bytes.data(), bytes.size() );
	ASSERT_TRUE( result.has_value() );
	EXPECT_TRUE( SameMap( data, *result ) );
}

TEST_F( TilemapFileFiles, SizeAndTimeReport )
{
	struct Case
	{
		const char* pName;
		int chunksW;
		int chunksH;
	};

	const Case cases[] = { { "1k", 1, 1 }, { "10k", 3, 3 }, { "100k", 10, 10 } };
	for ( const auto& c : cases )
	{
		auto data = MakeMap( 15, 1, c.chunksW, c.chunksH, 250, 100 );
		size_t tiles = 0;
		for ( const auto& chunk : data.layers[ 0 ].chunks )
			tiles += chunk.cells.size();

		const fs::path path = m_Dir / ( std::string{ c.pName } + ".stm" );
		auto t0 = std::chrono::steady_clock::now();
		ASSERT_TRUE( TilemapFile::Write( data, path ) );
		auto t1 = std::chrono::steady_clock::now();
		auto result = TilemapFile::Read( path );
		auto t2 = std::chrono::steady_clock::now();
		ASSERT_TRUE( result.has_value() );

		const auto bytes = static_cast<double>( fs::file_size( path ) );
		const double saveMs = std::chrono::duration<double, std::milli>( t1 - t0 ).count();
		const double loadMs = std::chrono::duration<double, std::milli>( t2 - t1 ).count();
		std::printf( "[ SIZE ] %-5s tiles=%zu bytes=%.0f bytes/tile=%.2f save=%.2f ms load=%.2f ms\n",
					 c.pName,
					 tiles,
					 bytes,
					 bytes / static_cast<double>( tiles ),
					 saveMs,
					 loadMs );

		EXPECT_LT( bytes / static_cast<double>( tiles ), 20.0 );
	}
}
