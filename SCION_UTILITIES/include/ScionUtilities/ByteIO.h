#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/*
 * Little endian byte IO for every Scion binary format (tilemaps, game objects, asset packs, config).
 * Header only, standard library only. Never memcpy a struct to disk, write each field.
 * Each format owns its own magic, version and layout. Only the primitives live here.
 */
namespace Scion::Utilities
{

/* Appends little endian values to a byte vector. */
class ByteWriter
{
  public:
	explicit ByteWriter( std::vector<uint8_t>& bytes )
		: m_Bytes{ bytes }
	{
	}

	void U8( uint8_t v ) { m_Bytes.push_back( v ); }

	void U16( uint16_t v )
	{
		m_Bytes.push_back( static_cast<uint8_t>( v ) );
		m_Bytes.push_back( static_cast<uint8_t>( v >> 8 ) );
	}

	void U32( uint32_t v )
	{
		m_Bytes.push_back( static_cast<uint8_t>( v ) );
		m_Bytes.push_back( static_cast<uint8_t>( v >> 8 ) );
		m_Bytes.push_back( static_cast<uint8_t>( v >> 16 ) );
		m_Bytes.push_back( static_cast<uint8_t>( v >> 24 ) );
	}

	void I32( int32_t v ) { U32( static_cast<uint32_t>( v ) ); }
	void F32( float v ) { U32( std::bit_cast<uint32_t>( v ) ); }

	void Bytes( const uint8_t* pData, size_t size )
	{
		if ( size > 0 )
			m_Bytes.insert( m_Bytes.end(), pData, pData + size );
	}

	/* Writes a uint16 length then the bytes. Returns false and writes nothing if the string is too long. */
	bool String16( const std::string& s )
	{
		if ( s.size() > 0xFFFF )
			return false;

		U16( static_cast<uint16_t>( s.size() ) );
		Bytes( reinterpret_cast<const uint8_t*>( s.data() ), s.size() );
		return true;
	}

	size_t Size() const { return m_Bytes.size(); }

  private:
	std::vector<uint8_t>& m_Bytes;
};

/*
 * Bounds checked reader over a byte range. A read past the end returns 0, sets the failed flag and
 * stays failed, so a caller can read a group of fields and check Failed() once.
 */
class ByteReader
{
  public:
	ByteReader( const uint8_t* pData, size_t size )
		: m_pData{ pData }
		, m_Size{ size }
	{
	}

	size_t Remaining() const { return m_Size - m_Pos; }
	size_t Position() const { return m_Pos; }
	bool Failed() const { return m_bFailed; }

	uint8_t U8()
	{
		if ( !Need( 1 ) )
			return 0;

		return m_pData[ m_Pos++ ];
	}

	uint16_t U16()
	{
		if ( !Need( 2 ) )
			return 0;

		const uint16_t v = static_cast<uint16_t>( m_pData[ m_Pos ] | ( m_pData[ m_Pos + 1 ] << 8 ) );
		m_Pos += 2;
		return v;
	}

	uint32_t U32()
	{
		if ( !Need( 4 ) )
			return 0;

		const uint32_t v = static_cast<uint32_t>( m_pData[ m_Pos ] ) |
						   ( static_cast<uint32_t>( m_pData[ m_Pos + 1 ] ) << 8 ) |
						   ( static_cast<uint32_t>( m_pData[ m_Pos + 2 ] ) << 16 ) |
						   ( static_cast<uint32_t>( m_pData[ m_Pos + 3 ] ) << 24 );
		m_Pos += 4;
		return v;
	}

	int32_t I32() { return static_cast<int32_t>( U32() ); }
	float F32() { return std::bit_cast<float>( U32() ); }

	/* Returns a pointer into the buffer and skips size bytes, or nullptr and fails if they are not there. */
	const uint8_t* Take( size_t size )
	{
		if ( !Need( size ) )
			return nullptr;

		const uint8_t* p = m_pData + m_Pos;
		m_Pos += size;
		return p;
	}

	/* Reads a uint16 length then the bytes. Returns false and fails if the data is cut off. */
	bool String16( std::string& out )
	{
		const uint16_t length = U16();
		const uint8_t* pBytes = Take( length );
		if ( m_bFailed )
			return false;

		out.assign( reinterpret_cast<const char*>( pBytes ), length );
		return true;
	}

  private:
	bool Need( size_t size )
	{
		if ( m_bFailed || size > Remaining() )
		{
			m_bFailed = true;
			return false;
		}

		return true;
	}

	const uint8_t* m_pData;
	size_t m_Size;
	size_t m_Pos{ 0 };
	bool m_bFailed{ false };
};

} // namespace Scion::Utilities
