#include <gtest/gtest.h>
#include "ScionUtilities/ByteIO.h"
#include <limits>

using namespace Scion::Utilities;

TEST( ByteIOTest, ValuesAreLittleEndian )
{
	std::vector<uint8_t> bytes;
	ByteWriter writer{ bytes };
	writer.U8( 0xAB );
	writer.U16( 0x1234 );
	writer.U32( 0x01020304u );
	writer.I32( -2 );

	const std::vector<uint8_t> expected{ 0xAB, 0x34, 0x12, 0x04, 0x03, 0x02, 0x01, 0xFE, 0xFF, 0xFF, 0xFF };
	EXPECT_EQ( bytes, expected );
	EXPECT_EQ( writer.Size(), expected.size() );
}

TEST( ByteIOTest, FloatBitsAreExact )
{
	std::vector<uint8_t> bytes;
	ByteWriter writer{ bytes };
	const float values[] = { 0.f, -0.f, 1.f / 3.f, 1.0e-40f, std::numeric_limits<float>::infinity(), -2.5f };
	for ( float v : values )
		writer.F32( v );

	writer.F32( 1.f );
	EXPECT_EQ( std::vector<uint8_t>( bytes.end() - 4, bytes.end() ),
			   ( std::vector<uint8_t>{ 0x00, 0x00, 0x80, 0x3F } ) );

	ByteReader reader{ bytes.data(), bytes.size() };
	for ( float v : values )
		EXPECT_EQ( std::bit_cast<uint32_t>( reader.F32() ), std::bit_cast<uint32_t>( v ) );

	EXPECT_FALSE( reader.Failed() );
}

TEST( ByteIOTest, RoundTripAllTypes )
{
	std::vector<uint8_t> bytes;
	ByteWriter writer{ bytes };
	writer.U8( 7 );
	writer.U16( 65535 );
	writer.U32( 4000000000u );
	writer.I32( std::numeric_limits<int32_t>::min() );
	ASSERT_TRUE( writer.String16( "hello" ) );
	ASSERT_TRUE( writer.String16( "" ) );

	ByteReader reader{ bytes.data(), bytes.size() };
	EXPECT_EQ( reader.U8(), 7 );
	EXPECT_EQ( reader.U16(), 65535 );
	EXPECT_EQ( reader.U32(), 4000000000u );
	EXPECT_EQ( reader.I32(), std::numeric_limits<int32_t>::min() );
	std::string a, b;
	EXPECT_TRUE( reader.String16( a ) );
	EXPECT_TRUE( reader.String16( b ) );
	EXPECT_EQ( a, "hello" );
	EXPECT_EQ( b, "" );
	EXPECT_EQ( reader.Remaining(), 0u );
	EXPECT_FALSE( reader.Failed() );
}

TEST( ByteIOTest, ReadPastTheEndFailsAndStaysFailed )
{
	const uint8_t data[] = { 1, 2, 3 };
	ByteReader reader{ data, sizeof( data ) };
	EXPECT_EQ( reader.U16(), 0x0201 );
	EXPECT_EQ( reader.U32(), 0u );
	EXPECT_TRUE( reader.Failed() );
	EXPECT_EQ( reader.U8(), 0 );
	EXPECT_EQ( reader.Take( 0 ), nullptr );
}

TEST( ByteIOTest, TakeAndStringBoundsAreChecked )
{
	const uint8_t data[] = { 5, 0, 'a', 'b' };
	ByteReader reader{ data, sizeof( data ) };
	std::string s;
	EXPECT_FALSE( reader.String16( s ) );
	EXPECT_TRUE( reader.Failed() );

	ByteReader other{ data, sizeof( data ) };
	EXPECT_EQ( other.Take( 5 ), nullptr );
	EXPECT_TRUE( other.Failed() );

	ByteReader empty{ nullptr, 0 };
	EXPECT_NE( empty.Take( 0 ), reinterpret_cast<const uint8_t*>( 1 ) );
	EXPECT_FALSE( empty.Failed() );
}

TEST( ByteIOTest, StringTooLongIsRefused )
{
	std::vector<uint8_t> bytes;
	ByteWriter writer{ bytes };
	EXPECT_FALSE( writer.String16( std::string( 65536, 'x' ) ) );
	EXPECT_TRUE( bytes.empty() );
	EXPECT_TRUE( writer.String16( std::string( 65535, 'x' ) ) );
	EXPECT_EQ( bytes.size(), 65537u );
}



