#include <gtest/gtest.h>
#include "ScionFilesystem/Utilities/AssetPackFile.h"
#include "ScionUtilities/ByteIO.h"
#include "ScionUtilities/ScionUtilities.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <random>
#include <sstream>
#include <zlib.h>

using namespace Scion::Filesystem;
using Scion::Utilities::AssetType;
using Scion::Utilities::ByteWriter;
namespace fs = std::filesystem;

namespace
{
std::vector<uint8_t> Bytes( std::string_view s )
{
	return std::vector<uint8_t>{ s.begin(), s.end() };
}

std::vector<uint8_t> RandomBytes( size_t size, uint32_t seed )
{
	std::mt19937 rng{ seed };
	std::vector<uint8_t> bytes( size );
	for ( auto& b : bytes )
		b = static_cast<uint8_t>( rng() );

	return bytes;
}

/*
 * Builds pack bytes by hand with no checks, so a test can make a pack that the writer would refuse.
 * The bytes always end with a correct footer. To edit them directly, call Unseal, edit, then Reseal.
 */
struct RawPack
{
	std::vector<uint8_t> bytes;

	RawPack( uint16_t version, uint8_t type, uint32_t count )
	{
		ByteWriter w{ bytes };
		w.Bytes( ASSET_PACK_MAGIC.data(), ASSET_PACK_MAGIC.size() );
		w.U16( version );
		w.U8( type );
		w.U32( count );
		for ( int i = 0; i < 5; ++i )
			w.U8( 0 );

		Reseal();
	}

	void Unseal() { bytes.resize( bytes.size() - ASSET_PACK_FOOTER_SIZE ); }

	void Reseal()
	{
		ByteWriter w{ bytes };
		w.U32( AssetPackFile::Crc32( bytes.data(), bytes.size() ) );
	}

	RawPack& Entry( const std::string& name, const std::vector<uint8_t>& meta, const std::vector<uint8_t>& data )
	{
		Unseal();
		ByteWriter w{ bytes };
		w.U16( static_cast<uint16_t>( name.size() ) );
		w.Bytes( reinterpret_cast<const uint8_t*>( name.data() ), name.size() );
		w.U32( static_cast<uint32_t>( meta.size() ) );
		w.U32( static_cast<uint32_t>( data.size() ) );
		w.Bytes( meta.data(), meta.size() );
		w.Bytes( data.data(), data.size() );
		Reseal();
		return *this;
	}

	RawPack& EntryRawSizes( const std::string& name, uint32_t metaSize, uint32_t dataSize )
	{
		Unseal();
		ByteWriter w{ bytes };
		w.U16( static_cast<uint16_t>( name.size() ) );
		w.Bytes( reinterpret_cast<const uint8_t*>( name.data() ), name.size() );
		w.U32( metaSize );
		w.U32( dataSize );
		Reseal();
		return *this;
	}
};

/* Drops the footer, appends the bytes, and writes a new correct footer. */
std::vector<uint8_t> WithBodyChange( std::vector<uint8_t> pack, const std::function<void( std::vector<uint8_t>& )>& fn )
{
	pack.resize( pack.size() - ASSET_PACK_FOOTER_SIZE );
	fn( pack );
	ByteWriter w{ pack };
	w.U32( AssetPackFile::Crc32( pack.data(), pack.size() ) );
	return pack;
}

std::vector<uint8_t> FontMetaBytes( float f )
{
	return AssetPackFile::EncodeFontMeta( f );
}

std::vector<PackBuildEntry> MixedEntries()
{
	return { { "a", AssetPackFile::EncodeTextureMeta( true ), Bytes( "hello" ) },
			 { "b", AssetPackFile::EncodeTextureMeta( false ), RandomBytes( 33, 1 ) },
			 { "c", AssetPackFile::EncodeTextureMeta( true ), {} } };
}

class TempDir
{
  public:
	TempDir()
	{
		static int counter{ 0 };
		m_Path = fs::temp_directory_path() /
				 ( "scion_pack_test_" + std::to_string( ++counter ) + "_" + std::to_string( std::random_device{}() ) );
		fs::create_directories( m_Path );
	}

	~TempDir()
	{
		std::error_code ec;
		fs::remove_all( m_Path, ec );
	}

	fs::path File( const std::string& name ) const { return m_Path / name; }

	fs::path Write( const std::string& name, const std::vector<uint8_t>& data ) const
	{
		const fs::path p = File( name );
		std::ofstream out{ p, std::ios::binary };
		out.write( reinterpret_cast<const char*>( data.data() ), static_cast<std::streamsize>( data.size() ) );
		return p;
	}

  private:
	fs::path m_Path;
};
} // namespace

// Header

TEST( AssetPackFileHeader, EmptyPackIsTheHeaderAndTheFooter )
{
	auto pack = AssetPackFile::BuildPack( EPackAssetType::TEXTURE, {} );
	ASSERT_TRUE( pack.has_value() );
	EXPECT_EQ( ASSET_PACK_HEADER_SIZE, 20u );
	EXPECT_EQ( ASSET_PACK_FOOTER_SIZE, 4u );
	ASSERT_EQ( pack->size(), 24u );

	const uint8_t expectedHeader[ 20 ]{ 'S', 'C', 'N', 'P', 'A', 'C', 'K', 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
	EXPECT_TRUE( std::equal( expectedHeader, expectedHeader + 20, pack->begin() ) );

	const uint32_t crc = static_cast<uint32_t>( crc32( 0L, pack->data(), 20 ) );
	const uint8_t expectedFooter[ 4 ]{ static_cast<uint8_t>( crc ),
									   static_cast<uint8_t>( crc >> 8 ),
									   static_cast<uint8_t>( crc >> 16 ),
									   static_cast<uint8_t>( crc >> 24 ) };
	EXPECT_TRUE( std::equal( expectedFooter, expectedFooter + 4, pack->begin() + 20 ) );
}

TEST( AssetPackFileHeader, Crc32MatchesTheStandardCheckValue )
{
	const std::string check{ "123456789" };
	EXPECT_EQ( AssetPackFile::Crc32( reinterpret_cast<const uint8_t*>( check.data() ), check.size() ), 0xCBF43926u );

	const auto data = RandomBytes( 100000, 5 );
	const uint32_t whole = AssetPackFile::Crc32( data.data(), data.size() );
	EXPECT_EQ( whole, static_cast<uint32_t>( crc32( 0L, data.data(), static_cast<uInt>( data.size() ) ) ) );

	uint32_t pieces = AssetPackFile::Crc32( data.data(), 777 );
	pieces = AssetPackFile::Crc32( data.data() + 777, data.size() - 777, pieces );
	EXPECT_EQ( whole, pieces );
}

TEST( AssetPackFileHeader, RoundTripEveryType )
{
	for ( uint8_t t = 0; t <= static_cast<uint8_t>( EPackAssetType::SHADER ); ++t )
	{
		const auto eType = static_cast<EPackAssetType>( t );
		auto pack = AssetPackFile::BuildPack( eType, {} );
		ASSERT_TRUE( pack.has_value() ) << int( t );

		auto view = AssetPackFile::Parse( *pack );
		ASSERT_TRUE( view.has_value() ) << int( t );
		EXPECT_EQ( view->eType, eType );
		EXPECT_TRUE( view->entries.empty() );
	}
}

TEST( AssetPackFileHeader, TypeValuesMatchJadeite )
{
	EXPECT_EQ( static_cast<uint8_t>( EPackAssetType::TEXTURE ), 0 );
	EXPECT_EQ( static_cast<uint8_t>( EPackAssetType::SOUNDFX ), 1 );
	EXPECT_EQ( static_cast<uint8_t>( EPackAssetType::MUSIC ), 2 );
	EXPECT_EQ( static_cast<uint8_t>( EPackAssetType::FONT ), 3 );
	EXPECT_EQ( static_cast<uint8_t>( EPackAssetType::SHADER ), 4 );
}

TEST( AssetPackFileHeader, WrongMagicRejected )
{
	RawPack raw{ 1, 0, 0 };
	for ( size_t i = 0; i < 8; ++i )
	{
		auto bytes = raw.bytes;
		bytes[ i ] ^= 0x01;
		PackDiagnostics diag;
		EXPECT_FALSE( AssetPackFile::Parse( bytes, &diag ).has_value() ) << i;
		EXPECT_FALSE( diag.sError.empty() );
	}
}

TEST( AssetPackFileHeader, WrongVersionRejected )
{
	for ( uint16_t version : { uint16_t{ 0 }, uint16_t{ 2 }, uint16_t{ 0xFFFF } } )
	{
		RawPack raw{ version, 0, 0 };
		PackDiagnostics diag;
		EXPECT_FALSE( AssetPackFile::Parse( raw.bytes, &diag ).has_value() ) << version;
		EXPECT_NE( diag.sError.find( "version" ), std::string::npos );
	}
}

TEST( AssetPackFileHeader, UnknownTypeRejected )
{
	for ( uint8_t type : { uint8_t{ 5 }, uint8_t{ 6 }, uint8_t{ 0x7F }, uint8_t{ 0xFF } } )
	{
		RawPack raw{ 1, type, 0 };
		EXPECT_FALSE( AssetPackFile::Parse( raw.bytes ).has_value() ) << int( type );
	}
}

TEST( AssetPackFileHeader, ShortFileRejected )
{
	RawPack raw{ 1, 0, 0 };
	for ( size_t len = 0; len < ASSET_PACK_HEADER_SIZE; ++len )
	{
		PackDiagnostics diag;
		EXPECT_FALSE( AssetPackFile::Parse( raw.bytes.data(), len, &diag ).has_value() ) << len;
	}

	EXPECT_FALSE( AssetPackFile::Parse( nullptr, 0 ).has_value() );
	EXPECT_FALSE( AssetPackFile::Parse( nullptr, 100 ).has_value() );
}

TEST( AssetPackFileHeader, ReservedBytesAreIgnored )
{
	RawPack raw{ 1, 0, 0 };
	raw.Unseal();
	for ( size_t i = 15; i < 20; ++i )
		raw.bytes[ i ] = 0xAB;

	raw.Reseal();
	EXPECT_TRUE( AssetPackFile::Parse( raw.bytes ).has_value() );
}

// Entries

TEST( AssetPackFileEntries, OneOfEachType )
{
	struct Case
	{
		EPackAssetType eType;
		std::vector<uint8_t> meta;
	};

	const std::vector<Case> cases{ { EPackAssetType::TEXTURE, AssetPackFile::EncodeTextureMeta( true ) },
								   { EPackAssetType::SOUNDFX, {} },
								   { EPackAssetType::MUSIC, {} },
								   { EPackAssetType::FONT, FontMetaBytes( 24.f ) } };

	for ( const auto& c : cases )
	{
		const auto data = RandomBytes( 100, 7 );
		auto pack = AssetPackFile::BuildPack( c.eType, { { "asset", c.meta, data } } );
		ASSERT_TRUE( pack.has_value() );

		auto view = AssetPackFile::Parse( *pack );
		ASSERT_TRUE( view.has_value() );
		ASSERT_EQ( view->entries.size(), 1u );
		EXPECT_EQ( view->entries[ 0 ].sName, "asset" );
		EXPECT_TRUE( std::equal(
			c.meta.begin(), c.meta.end(), view->entries[ 0 ].meta.begin(), view->entries[ 0 ].meta.end() ) );
		EXPECT_TRUE(
			std::equal( data.begin(), data.end(), view->entries[ 0 ].data.begin(), view->entries[ 0 ].data.end() ) );
	}
}

TEST( AssetPackFileEntries, ThousandEntries )
{
	std::vector<PackBuildEntry> entries;
	for ( int i = 0; i < 1000; ++i )
	{
		entries.push_back( { "music_" + std::to_string( i ),
							 {},
							 RandomBytes( static_cast<size_t>( i % 50 ), static_cast<uint32_t>( i ) ) } );
	}

	auto pack = AssetPackFile::BuildPack( EPackAssetType::MUSIC, entries );
	ASSERT_TRUE( pack.has_value() );

	auto view = AssetPackFile::Parse( *pack );
	ASSERT_TRUE( view.has_value() );
	ASSERT_EQ( view->entries.size(), 1000u );

	for ( size_t i = 0; i < entries.size(); ++i )
	{
		EXPECT_EQ( view->entries[ i ].sName, entries[ i ].sName );
		EXPECT_TRUE( std::equal( entries[ i ].data.begin(),
								 entries[ i ].data.end(),
								 view->entries[ i ].data.begin(),
								 view->entries[ i ].data.end() ) );
	}
}

TEST( AssetPackFileEntries, ZeroByteAsset )
{
	auto pack = AssetPackFile::BuildPack( EPackAssetType::SOUNDFX, { { "empty", {}, {} } } );
	ASSERT_TRUE( pack.has_value() );

	auto view = AssetPackFile::Parse( *pack );
	ASSERT_TRUE( view.has_value() );
	ASSERT_EQ( view->entries.size(), 1u );
	EXPECT_TRUE( view->entries[ 0 ].data.empty() );
}

TEST( AssetPackFileEntries, LongestNameRoundTrips )
{
	const std::string name( 65535, 'n' );
	auto pack = AssetPackFile::BuildPack( EPackAssetType::SOUNDFX, { { name, {}, Bytes( "x" ) } } );
	ASSERT_TRUE( pack.has_value() );

	auto view = AssetPackFile::Parse( *pack );
	ASSERT_TRUE( view.has_value() );
	EXPECT_EQ( view->entries[ 0 ].sName, name );
}

TEST( AssetPackFileEntries, NameTooLongRejectedByWriter )
{
	PackDiagnostics diag;
	const std::string name( 65536, 'n' );
	EXPECT_FALSE( AssetPackFile::BuildPack( EPackAssetType::SOUNDFX, { { name, {}, {} } }, &diag ).has_value() );
	EXPECT_FALSE( diag.sError.empty() );
}

TEST( AssetPackFileEntries, EmptyNameRejected )
{
	PackDiagnostics diag;
	EXPECT_FALSE( AssetPackFile::BuildPack( EPackAssetType::SOUNDFX, { { "", {}, {} } }, &diag ).has_value() );

	RawPack raw{ 1, 1, 1 };
	raw.Entry( "", {}, {} );
	PackDiagnostics readDiag;
	EXPECT_FALSE( AssetPackFile::Parse( raw.bytes, &readDiag ).has_value() );
	EXPECT_NE( readDiag.sError.find( "empty name" ), std::string::npos );
}

TEST( AssetPackFileEntries, DuplicateNameRejected )
{
	PackDiagnostics diag;
	EXPECT_FALSE( AssetPackFile::BuildPack( EPackAssetType::SOUNDFX, { { "same", {}, {} }, { "same", {}, {} } }, &diag )
					  .has_value() );
	EXPECT_NE( diag.sError.find( "same" ), std::string::npos );

	RawPack raw{ 1, 1, 2 };
	raw.Entry( "same", {}, {} ).Entry( "same", {}, {} );
	EXPECT_FALSE( AssetPackFile::Parse( raw.bytes ).has_value() );
}

TEST( AssetPackFileEntries, Utf8NameRoundTrips )
{
	const std::string name{ "caf\xC3\xA9_\xE3\x83\x86\xE3\x82\xB9\xE3\x83\x88" };
	auto pack = AssetPackFile::BuildPack( EPackAssetType::MUSIC, { { name, {}, Bytes( "x" ) } } );
	ASSERT_TRUE( pack.has_value() );

	auto view = AssetPackFile::Parse( *pack );
	ASSERT_TRUE( view.has_value() );
	EXPECT_EQ( view->entries[ 0 ].sName, name );
}

// Metadata

TEST( AssetPackFileMeta, TextureFlagRoundTrips )
{
	for ( bool bPixelArt : { true, false } )
	{
		auto pack = AssetPackFile::BuildPack(
			EPackAssetType::TEXTURE, { { "tex", AssetPackFile::EncodeTextureMeta( bPixelArt ), Bytes( "png" ) } } );
		ASSERT_TRUE( pack.has_value() );

		auto view = AssetPackFile::Parse( *pack );
		ASSERT_TRUE( view.has_value() );

		auto meta = TextureMeta::Decode( view->entries[ 0 ].meta );
		ASSERT_TRUE( meta.has_value() );
		EXPECT_EQ( meta->bPixelArt, bPixelArt );
	}
}

TEST( AssetPackFileMeta, FontSizeRoundTripsBitForBit )
{
	for ( float f : { 1.f, 12.5f, 32.f, 0.1f, 1e-30f, 3.4e38f, std::numeric_limits<float>::denorm_min() } )
	{
		auto pack =
			AssetPackFile::BuildPack( EPackAssetType::FONT, { { "font", FontMetaBytes( f ), Bytes( "ttf" ) } } );
		ASSERT_TRUE( pack.has_value() ) << f;

		auto view = AssetPackFile::Parse( *pack );
		ASSERT_TRUE( view.has_value() ) << f;

		auto meta = FontMeta::Decode( view->entries[ 0 ].meta );
		ASSERT_TRUE( meta.has_value() );
		EXPECT_EQ( std::bit_cast<uint32_t>( meta->fontSize ), std::bit_cast<uint32_t>( f ) );
	}
}

TEST( AssetPackFileMeta, BadFontSizeRejected )
{
	const float bad[]{ 0.f,
					   -0.f,
					   -1.f,
					   -32.f,
					   std::numeric_limits<float>::quiet_NaN(),
					   std::numeric_limits<float>::infinity(),
					   -std::numeric_limits<float>::infinity() };

	for ( float f : bad )
	{
		PackDiagnostics diag;
		EXPECT_FALSE( AssetPackFile::BuildPack( EPackAssetType::FONT, { { "font", FontMetaBytes( f ), {} } }, &diag )
						  .has_value() );

		RawPack raw{ 1, 3, 1 };
		raw.Entry( "font", FontMetaBytes( f ), Bytes( "ttf" ) );
		PackDiagnostics readDiag;
		EXPECT_FALSE( AssetPackFile::Parse( raw.bytes, &readDiag ).has_value() );
		EXPECT_NE( readDiag.sError.find( "font" ), std::string::npos );
	}
}

TEST( AssetPackFileMeta, ShortMetadataRejected )
{
	{
		RawPack raw{ 1, 0, 1 };
		raw.Entry( "tex", {}, Bytes( "png" ) );
		EXPECT_FALSE( AssetPackFile::Parse( raw.bytes ).has_value() );
	}

	for ( size_t len = 0; len < 4; ++len )
	{
		RawPack raw{ 1, 3, 1 };
		raw.Entry( "font", std::vector<uint8_t>( len, 0x41 ), Bytes( "ttf" ) );
		EXPECT_FALSE( AssetPackFile::Parse( raw.bytes ).has_value() ) << len;
	}
}

TEST( AssetPackFileMeta, LongerMetadataIsAcceptedAndExtraIgnored )
{
	auto fontMeta = FontMetaBytes( 18.f );
	fontMeta.push_back( 1 );
	fontMeta.push_back( 99 );

	RawPack font{ 1, 3, 1 };
	font.Entry( "font", fontMeta, Bytes( "ttf" ) );
	auto fontView = AssetPackFile::Parse( font.bytes );
	ASSERT_TRUE( fontView.has_value() );
	auto decoded = FontMeta::Decode( fontView->entries[ 0 ].meta );
	ASSERT_TRUE( decoded.has_value() );
	EXPECT_EQ( decoded->fontSize, 18.f );

	RawPack tex{ 1, 0, 1 };
	tex.Entry( "tex", { 0, 7, 7, 7 }, Bytes( "png" ) );
	auto texView = AssetPackFile::Parse( tex.bytes );
	ASSERT_TRUE( texView.has_value() );
	EXPECT_FALSE( TextureMeta::Decode( texView->entries[ 0 ].meta )->bPixelArt );
}

TEST( AssetPackFileMeta, AudioMetadataIsIgnored )
{
	RawPack raw{ 1, 2, 1 };
	raw.Entry( "song", { 1, 2, 3 }, Bytes( "ogg" ) );
	EXPECT_TRUE( AssetPackFile::Parse( raw.bytes ).has_value() );
}

// Safety

TEST( AssetPackFileSafety, EveryTruncationIsAnError )
{
	auto pack = AssetPackFile::BuildPack( EPackAssetType::TEXTURE, MixedEntries() );
	ASSERT_TRUE( pack.has_value() );
	ASSERT_TRUE( AssetPackFile::Parse( *pack ).has_value() );

	for ( size_t len = 0; len < pack->size(); ++len )
	{
		EXPECT_FALSE( AssetPackFile::Parse( pack->data(), len ).has_value() ) << len;
	}
}

TEST( AssetPackFileSafety, HugeAssetCountIsAnError )
{
	for ( uint32_t count : { 1u, 1000u, 0x7FFFFFFFu, 0xFFFFFFFFu } )
	{
		RawPack raw{ 1, 0, count };
		PackDiagnostics diag;
		EXPECT_FALSE( AssetPackFile::Parse( raw.bytes, &diag ).has_value() ) << count;
		EXPECT_NE( diag.sError.find( "count" ), std::string::npos );
	}
}

TEST( AssetPackFileSafety, HugeSizesAreAnError )
{
	const uint32_t sizes[]{ 1u, 0x10000u, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFF0u, 0xFFFFFFFFu };
	for ( uint32_t big : sizes )
	{
		{
			RawPack raw{ 1, 1, 1 };
			raw.EntryRawSizes( "x", big, 0 );
			EXPECT_FALSE( AssetPackFile::Parse( raw.bytes ).has_value() ) << "meta " << big;
		}
		{
			RawPack raw{ 1, 1, 1 };
			raw.EntryRawSizes( "x", 0, big );
			EXPECT_FALSE( AssetPackFile::Parse( raw.bytes ).has_value() ) << "data " << big;
		}
		{
			RawPack raw{ 1, 1, 1 };
			raw.EntryRawSizes( "x", big, big );
			EXPECT_FALSE( AssetPackFile::Parse( raw.bytes ).has_value() ) << "both " << big;
		}
	}
}

TEST( AssetPackFileSafety, TrailingBytesAreAnError )
{
	auto pack = AssetPackFile::BuildPack( EPackAssetType::TEXTURE, MixedEntries() );
	ASSERT_TRUE( pack.has_value() );

	const auto withTrailing = WithBodyChange( *pack, []( std::vector<uint8_t>& body ) { body.push_back( 0 ); } );
	PackDiagnostics diag;
	EXPECT_FALSE( AssetPackFile::Parse( withTrailing, &diag ).has_value() );
	EXPECT_NE( diag.sError.find( "after the last entry" ), std::string::npos );

	// A byte added after the footer is not a footer any more.
	auto afterFooter = *pack;
	afterFooter.push_back( 0 );
	PackDiagnostics footerDiag;
	EXPECT_FALSE( AssetPackFile::Parse( afterFooter, &footerDiag ).has_value() );
	EXPECT_NE( footerDiag.sError.find( "checksum" ), std::string::npos );
}

TEST( AssetPackFileSafety, EmptyPackWithTrailingBytesIsAnError )
{
	RawPack raw{ 1, 0, 0 };
	raw.Unseal();
	raw.bytes.push_back( 0 );
	raw.Reseal();
	EXPECT_FALSE( AssetPackFile::Parse( raw.bytes ).has_value() );
}

TEST( AssetPackFileSafety, ChangingAnyOneByteIsAnError )
{
	auto texPack = AssetPackFile::BuildPack( EPackAssetType::TEXTURE, MixedEntries() );
	auto fontPack =
		AssetPackFile::BuildPack( EPackAssetType::FONT, { { "f", FontMetaBytes( 16.f ), RandomBytes( 30, 5 ) } } );
	ASSERT_TRUE( texPack.has_value() );
	ASSERT_TRUE( fontPack.has_value() );

	for ( const auto* pPack : { &*texPack, &*fontPack } )
	{
		for ( size_t i = 0; i < pPack->size(); ++i )
		{
			for ( uint8_t mask : { uint8_t{ 0x01 }, uint8_t{ 0x80 }, uint8_t{ 0xFF } } )
			{
				auto copy = *pPack;
				copy[ i ] ^= mask;
				EXPECT_FALSE( AssetPackFile::Parse( copy ).has_value() ) << i;
			}
		}
	}
}

TEST( AssetPackFileSafety, DamagedDataGivesAChecksumError )
{
	auto pack = AssetPackFile::BuildPack( EPackAssetType::MUSIC, { { "song", {}, RandomBytes( 1000, 8 ) } } );
	ASSERT_TRUE( pack.has_value() );
	( *pack )[ 500 ] ^= 0x10;

	PackDiagnostics diag;
	EXPECT_FALSE( AssetPackFile::Parse( *pack, &diag ).has_value() );
	EXPECT_NE( diag.sError.find( "checksum" ), std::string::npos );
}

TEST( AssetPackFileSafety, ChangingOneByteWithAGoodChecksumNeverCrashes )
{
	// The checksum is fixed after each change, so the entry parser sees the changed bytes.
	std::vector<PackBuildEntry> entries{ { "tex", AssetPackFile::EncodeTextureMeta( true ), RandomBytes( 20, 3 ) },
										 { "tex2", AssetPackFile::EncodeTextureMeta( false ), RandomBytes( 5, 4 ) } };
	auto texPack = AssetPackFile::BuildPack( EPackAssetType::TEXTURE, entries );
	auto fontPack =
		AssetPackFile::BuildPack( EPackAssetType::FONT, { { "f", FontMetaBytes( 16.f ), RandomBytes( 30, 5 ) } } );
	ASSERT_TRUE( texPack.has_value() );
	ASSERT_TRUE( fontPack.has_value() );

	for ( const auto* pPack : { &*texPack, &*fontPack } )
	{
		for ( size_t i = 0; i + ASSET_PACK_FOOTER_SIZE < pPack->size(); ++i )
		{
			for ( uint8_t mask : { uint8_t{ 0x01 }, uint8_t{ 0x80 }, uint8_t{ 0xFF } } )
			{
				const auto copy = WithBodyChange( *pPack, [ & ]( std::vector<uint8_t>& body ) { body[ i ] ^= mask; } );

				// Any answer is fine. It must not crash, and a view must stay inside the buffer.
				auto view = AssetPackFile::Parse( copy );
				if ( !view )
					continue;

				const uint8_t* pBegin = copy.data();
				const uint8_t* pEnd = copy.data() + copy.size();
				for ( const auto& entry : view->entries )
				{
					if ( !entry.data.empty() )
					{
						EXPECT_GE( entry.data.data(), pBegin );
						EXPECT_LE( entry.data.data() + entry.data.size(), pEnd );
					}
				}
			}
		}
	}
}

// Writer

TEST( AssetPackWriter, StreamedFileMatchesInMemoryPack )
{
	TempDir dir;
	const auto big = RandomBytes( 2 * 1024 * 1024 + 37, 11 );
	const auto small = RandomBytes( 10, 12 );
	const auto pBig = dir.Write( "big.bin", big );
	const auto pSmall = dir.Write( "small.bin", small );
	const auto pEmpty = dir.Write( "empty.bin", {} );

	for ( size_t block : { size_t{ 1 }, size_t{ 4096 }, ASSET_PACK_COPY_BLOCK_SIZE, size_t{ 100 * 1024 * 1024 } } )
	{
		if ( block == 1 )
			continue; // 2 MiB one byte at a time is slow, the small file below covers it

		std::ostringstream out{ std::ios::binary };
		AssetPackWriter writer{ out, EPackAssetType::MUSIC, 3, block };
		PackDiagnostics diag;
		ASSERT_TRUE( writer.AddEntry( "big", {}, pBig, &diag ) ) << diag.sError;
		ASSERT_TRUE( writer.AddEntry( "small", {}, pSmall, &diag ) ) << diag.sError;
		ASSERT_TRUE( writer.AddEntry( "empty", {}, pEmpty, &diag ) ) << diag.sError;
		ASSERT_TRUE( writer.Finish( &diag ) ) << diag.sError;

		auto expected = AssetPackFile::BuildPack( EPackAssetType::MUSIC,
												  { { "big", {}, big }, { "small", {}, small }, { "empty", {}, {} } } );
		ASSERT_TRUE( expected.has_value() );

		const std::string sOut = out.str();
		EXPECT_EQ( sOut.size(), expected->size() );
		EXPECT_TRUE( std::equal( sOut.begin(), sOut.end(), expected->begin(), expected->end(), []( char a, uint8_t b ) {
			return static_cast<uint8_t>( a ) == b;
		} ) );
	}
}

TEST( AssetPackWriter, OneByteBlocksOnSmallFile )
{
	TempDir dir;
	const auto data = RandomBytes( 5000, 21 );
	const auto path = dir.Write( "a.bin", data );

	std::ostringstream out{ std::ios::binary };
	AssetPackWriter writer{ out, EPackAssetType::SOUNDFX, 1, 1 };
	ASSERT_TRUE( writer.AddEntry( "a", {}, path ) );
	ASSERT_TRUE( writer.Finish() );

	const std::string sOut = out.str();
	auto view = AssetPackFile::Parse( reinterpret_cast<const uint8_t*>( sOut.data() ), sOut.size() );
	ASSERT_TRUE( view.has_value() );
	EXPECT_TRUE(
		std::equal( data.begin(), data.end(), view->entries[ 0 ].data.begin(), view->entries[ 0 ].data.end() ) );
}

TEST( AssetPackWriter, CountMismatchFailsFinish )
{
	{
		std::ostringstream out{ std::ios::binary };
		AssetPackWriter writer{ out, EPackAssetType::SOUNDFX, 2 };
		ASSERT_TRUE( writer.AddEntryBytes( "a", {}, Bytes( "x" ) ) );
		PackDiagnostics diag;
		EXPECT_FALSE( writer.Finish( &diag ) );
		EXPECT_NE( diag.sError.find( "expected 2" ), std::string::npos );
	}
	{
		std::ostringstream out{ std::ios::binary };
		AssetPackWriter writer{ out, EPackAssetType::SOUNDFX, 1 };
		ASSERT_TRUE( writer.AddEntryBytes( "a", {}, Bytes( "x" ) ) );
		EXPECT_FALSE( writer.AddEntryBytes( "b", {}, Bytes( "y" ) ) );
		EXPECT_FALSE( writer.Finish() );
	}
}

TEST( AssetPackWriter, MissingFileGivesErrorWithName )
{
	TempDir dir;
	std::ostringstream out{ std::ios::binary };
	AssetPackWriter writer{ out, EPackAssetType::MUSIC, 1 };

	PackDiagnostics diag;
	EXPECT_FALSE( writer.AddEntry( "lost_track", {}, dir.File( "missing.ogg" ), &diag ) );
	EXPECT_NE( diag.sError.find( "lost_track" ), std::string::npos );
	EXPECT_NE( diag.sError.find( "missing.ogg" ), std::string::npos );
	EXPECT_FALSE( writer.Finish() );
}

TEST( AssetPackWriter, FailureIsSticky )
{
	std::ostringstream out{ std::ios::binary };
	AssetPackWriter writer{ out, EPackAssetType::MUSIC, 2 };
	EXPECT_FALSE( writer.AddEntryBytes( "", {}, {} ) );
	EXPECT_FALSE( writer.AddEntryBytes( "fine", {}, Bytes( "x" ) ) );
	EXPECT_FALSE( writer.Finish() );
}

TEST( AssetPackWriter, InvalidTypeFails )
{
	std::ostringstream out{ std::ios::binary };
	AssetPackWriter writer{ out, EPackAssetType::INVALID, 0 };
	EXPECT_FALSE( writer.Finish() );
}

TEST( AssetPackWriter, BadStreamFailsFinish )
{
	std::ostringstream out{ std::ios::binary };
	out.setstate( std::ios::badbit );
	AssetPackWriter writer{ out, EPackAssetType::MUSIC, 0 };
	EXPECT_FALSE( writer.Finish() );
}

TEST( AssetPackWriter, WriterRefusesBadMetadata )
{
	std::ostringstream out{ std::ios::binary };
	AssetPackWriter writer{ out, EPackAssetType::FONT, 1 };
	EXPECT_FALSE( writer.AddEntryBytes( "f", AssetPackFile::EncodeFontMeta( 0.f ), Bytes( "x" ) ) );
}

TEST( AssetPackWriter, LargeFileRoundTrips )
{
	if ( !std::getenv( "SCION_LARGE_TESTS" ) )
		GTEST_SKIP() << "Set SCION_LARGE_TESTS to run the 64 MB test.";

	TempDir dir;
	const auto data = RandomBytes( 64 * 1024 * 1024, 99 );
	const auto path = dir.Write( "large.bin", data );
	const auto packPath = dir.File( "large.s2dpack" );

	{
		std::ofstream out{ packPath, std::ios::binary };
		AssetPackWriter writer{ out, EPackAssetType::MUSIC, 1 };
		PackDiagnostics diag;
		ASSERT_TRUE( writer.AddEntry( "large", {}, path, &diag ) ) << diag.sError;
		ASSERT_TRUE( writer.Finish( &diag ) ) << diag.sError;
	}

	std::ifstream in{ packPath, std::ios::binary };
	std::vector<uint8_t> packBytes{ std::istreambuf_iterator<char>{ in }, std::istreambuf_iterator<char>{} };
	auto view = AssetPackFile::Parse( packBytes );
	ASSERT_TRUE( view.has_value() );
	EXPECT_TRUE(
		std::equal( data.begin(), data.end(), view->entries[ 0 ].data.begin(), view->entries[ 0 ].data.end() ) );
}

TEST( AssetPackFileSize, EstimateIsAtLeastTheRealSize )
{
	const auto entries = MixedEntries();
	uint64_t rawBytes{ 0 };
	uint64_t nameBytes{ 0 };
	for ( const auto& e : entries )
	{
		rawBytes += e.data.size();
		nameBytes += e.sName.size();
	}

	auto pack = AssetPackFile::BuildPack( EPackAssetType::TEXTURE, entries );
	ASSERT_TRUE( pack.has_value() );
	EXPECT_GE( AssetPackFile::EstimateSize( rawBytes, nameBytes, entries.size() ), pack->size() );
}

// Type conversion

static_assert( static_cast<int>( AssetType::NO_TYPE ) == 7,
			   "A new Scion AssetType was added. Decide if it is packable and update ToPackAssetType and this test." );

TEST( AssetPackFileTypes, PackableTypesRoundTrip )
{
	for ( AssetType eType : { AssetType::TEXTURE, AssetType::FONT, AssetType::SOUNDFX, AssetType::MUSIC } )
	{
		const auto ePack = ToPackAssetType( eType );
		EXPECT_NE( ePack, EPackAssetType::INVALID );
		EXPECT_EQ( FromPackAssetType( ePack ), eType );
	}
}

TEST( AssetPackFileTypes, ExpectedMapping )
{
	EXPECT_EQ( ToPackAssetType( AssetType::TEXTURE ), EPackAssetType::TEXTURE );
	EXPECT_EQ( ToPackAssetType( AssetType::SOUNDFX ), EPackAssetType::SOUNDFX );
	EXPECT_EQ( ToPackAssetType( AssetType::MUSIC ), EPackAssetType::MUSIC );
	EXPECT_EQ( ToPackAssetType( AssetType::FONT ), EPackAssetType::FONT );
}

TEST( AssetPackFileTypes, NotPackableTypesAreInvalid )
{
	for ( AssetType eType : { AssetType::SCENE, AssetType::SHADER, AssetType::PREFAB, AssetType::NO_TYPE } )
	{
		EXPECT_EQ( ToPackAssetType( eType ), EPackAssetType::INVALID );
	}

	EXPECT_EQ( FromPackAssetType( EPackAssetType::SHADER ), AssetType::NO_TYPE );
	EXPECT_EQ( FromPackAssetType( EPackAssetType::INVALID ), AssetType::NO_TYPE );
}

TEST( AssetPackFileTypes, TheTwoEnumsAreNotTheSameNumbers )
{
	EXPECT_NE( static_cast<int>( ToPackAssetType( AssetType::FONT ) ), static_cast<int>( AssetType::FONT ) );
	EXPECT_NE( static_cast<int>( ToPackAssetType( AssetType::SOUNDFX ) ), static_cast<int>( AssetType::SOUNDFX ) );
}
