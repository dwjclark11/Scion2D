#include "ScionFilesystem/Utilities/AssetPackFile.h"
#include "ScionUtilities/ByteIO.h"
#include "ScionUtilities/ScionUtilities.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <fstream>
#include <limits>
#include <ostream>
#include <sstream>
#include <zlib.h>

namespace fs = std::filesystem;
using Scion::Utilities::ByteReader;
using Scion::Utilities::ByteWriter;

namespace Scion::Filesystem
{
namespace
{
void SetError( PackDiagnostics* pDiag, std::string sError )
{
	if ( pDiag )
		pDiag->sError = std::move( sError );
}

/* Checks the metadata of one entry against what its pack type needs. */
bool ValidateMeta( EPackAssetType eType, std::span<const uint8_t> meta, std::string& sError )
{
	switch ( eType )
	{
	case EPackAssetType::TEXTURE:
		if ( !TextureMeta::Decode( meta ) )
		{
			sError = "texture metadata is too short";
			return false;
		}
		return true;
	case EPackAssetType::FONT:
		if ( !FontMeta::Decode( meta ) )
		{
			sError = "font metadata is too short or the font size is not a finite number greater than 0";
			return false;
		}
		return true;
	case EPackAssetType::SOUNDFX:
	case EPackAssetType::MUSIC:
	case EPackAssetType::SHADER:
	case EPackAssetType::INVALID: return true;
	}

	return true;
}
} // namespace

void TextureMeta::Encode( ByteWriter& writer ) const
{
	writer.U8( bPixelArt ? 1 : 0 );
}

std::optional<TextureMeta> TextureMeta::Decode( std::span<const uint8_t> bytes )
{
	ByteReader reader{ bytes.data(), bytes.size() };
	const uint8_t flag = reader.U8();
	if ( reader.Failed() )
		return std::nullopt;

	return TextureMeta{ .bPixelArt = flag != 0 };
}

void FontMeta::Encode( ByteWriter& writer ) const
{
	writer.F32( fontSize );
}

std::optional<FontMeta> FontMeta::Decode( std::span<const uint8_t> bytes )
{
	ByteReader reader{ bytes.data(), bytes.size() };
	const float size = reader.F32();
	if ( reader.Failed() || !std::isfinite( size ) || size <= 0.f )
		return std::nullopt;

	return FontMeta{ .fontSize = size };
}

AssetPackWriter::AssetPackWriter( std::ostream& out, EPackAssetType eType, uint32_t count, size_t copyBlockSize )
	: m_Out{ out }
	, m_CopyBlockSize{ std::max<size_t>( copyBlockSize, 1 ) }
	, m_eType{ eType }
	, m_Count{ count }
{
	std::vector<uint8_t> header;
	header.reserve( ASSET_PACK_HEADER_SIZE );
	ByteWriter writer{ header };
	writer.Bytes( ASSET_PACK_MAGIC.data(), ASSET_PACK_MAGIC.size() );
	writer.U16( ASSET_PACK_VERSION );
	writer.U8( static_cast<uint8_t>( eType ) );
	writer.U32( count );
	for ( int i = 0; i < 5; ++i )
		writer.U8( 0 );

	Put( header.data(), header.size() );

	if ( !IsKnownPackAssetType( static_cast<uint8_t>( eType ) ) )
	{
		m_bFailed = true;
		m_sFirstError = "pack asset type is not valid";
	}
}

void AssetPackWriter::Put( const void* pData, size_t size )
{
	if ( size == 0 )
		return;

	m_Out.write( static_cast<const char*>( pData ), static_cast<std::streamsize>( size ) );
	m_Crc = AssetPackFile::Crc32( static_cast<const uint8_t*>( pData ), size, m_Crc );
}

bool AssetPackWriter::Fail( PackDiagnostics* pDiag, std::string sError )
{
	if ( !m_bFailed )
	{
		m_bFailed = true;
		m_sFirstError = sError;
	}

	SetError( pDiag, std::move( sError ) );
	return false;
}

bool AssetPackWriter::BeginEntry( const std::string& sName, std::span<const uint8_t> meta, uint64_t dataSize,
								  PackDiagnostics* pDiag )
{
	if ( m_bFailed )
	{
		SetError( pDiag, m_sFirstError );
		return false;
	}

	if ( m_Written >= m_Count )
		return Fail( pDiag, std::format( "asset [{}]: more entries than the count of {}", sName, m_Count ) );

	if ( sName.empty() )
		return Fail( pDiag, "asset name is empty" );

	if ( sName.size() > ASSET_PACK_MAX_NAME_SIZE )
		return Fail( pDiag,
					 std::format( "asset name is {} bytes, the most is {}", sName.size(), ASSET_PACK_MAX_NAME_SIZE ) );

	if ( !m_Names.insert( sName ).second )
		return Fail( pDiag, std::format( "asset name [{}] is used twice in the same pack", sName ) );

	if ( meta.size() > ASSET_PACK_MAX_DATA_SIZE )
		return Fail( pDiag, std::format( "asset [{}]: metadata is too large", sName ) );

	std::string sMetaError;
	if ( !ValidateMeta( m_eType, meta, sMetaError ) )
		return Fail( pDiag, std::format( "asset [{}]: {}", sName, sMetaError ) );

	if ( dataSize > ASSET_PACK_MAX_DATA_SIZE )
		return Fail(
			pDiag,
			std::format( "asset [{}]: {} bytes does not fit in a pack, the most is 4 GiB minus 1", sName, dataSize ) );

	std::vector<uint8_t> entryHeader;
	ByteWriter writer{ entryHeader };
	writer.String16( sName );
	writer.U32( static_cast<uint32_t>( meta.size() ) );
	writer.U32( static_cast<uint32_t>( dataSize ) );

	Put( entryHeader.data(), entryHeader.size() );
	Put( meta.data(), meta.size() );
	return true;
}

bool AssetPackWriter::AddEntryBytes( const std::string& sName, std::span<const uint8_t> meta,
									 std::span<const uint8_t> data, PackDiagnostics* pDiag )
{
	if ( !BeginEntry( sName, meta, data.size(), pDiag ) )
		return false;

	Put( data.data(), data.size() );
	++m_Written;
	return true;
}

bool AssetPackWriter::AddEntry( const std::string& sName, std::span<const uint8_t> meta, const fs::path& assetFile,
								PackDiagnostics* pDiag )
{
	std::error_code ec;
	const uint64_t dataSize = fs::file_size( assetFile, ec );
	if ( ec )
	{
		return Fail(
			pDiag,
			std::format(
				"asset [{}]: failed to get the size of file [{}]. {}", sName, assetFile.string(), ec.message() ) );
	}

	std::ifstream in{ assetFile, std::ios::binary };
	if ( !in.is_open() )
		return Fail( pDiag, std::format( "asset [{}]: failed to open file [{}]", sName, assetFile.string() ) );

	if ( !BeginEntry( sName, meta, dataSize, pDiag ) )
		return false;

	std::vector<char> block( static_cast<size_t>( std::min<uint64_t>( dataSize, m_CopyBlockSize ) ) );
	uint64_t remaining = dataSize;

	while ( remaining > 0 )
	{
		const size_t toRead = static_cast<size_t>( std::min<uint64_t>( remaining, block.size() ) );
		in.read( block.data(), static_cast<std::streamsize>( toRead ) );
		if ( static_cast<size_t>( in.gcount() ) != toRead )
		{
			return Fail( pDiag,
						 std::format( "asset [{}]: file [{}] ended early or changed while it was read",
									  sName,
									  assetFile.string() ) );
		}

		Put( block.data(), toRead );
		remaining -= toRead;
	}

	++m_Written;
	return true;
}

bool AssetPackWriter::Finish( PackDiagnostics* pDiag )
{
	if ( m_bFinished )
	{
		SetError( pDiag, m_sFirstError );
		return !m_bFailed;
	}

	if ( m_bFailed )
	{
		SetError( pDiag, m_sFirstError );
		return false;
	}

	if ( m_Written != m_Count )
	{
		return Fail( pDiag, std::format( "expected {} entries but {} were written", m_Count, m_Written ) );
	}

	m_bFinished = true;

	std::vector<uint8_t> footer;
	ByteWriter footerWriter{ footer };
	footerWriter.U32( m_Crc );
	m_Out.write( reinterpret_cast<const char*>( footer.data() ), static_cast<std::streamsize>( footer.size() ) );

	m_Out.flush();
	if ( !m_Out.good() )
		return Fail( pDiag, "the output stream failed while writing the pack" );

	return true;
}

std::optional<AssetPackView> AssetPackFile::Parse( std::span<const uint8_t> bytes, PackDiagnostics* pDiag )
{
	return Parse( bytes.data(), bytes.size(), pDiag );
}

std::optional<AssetPackView> AssetPackFile::Parse( const uint8_t* pData, size_t size, PackDiagnostics* pDiag )
{
	constexpr size_t MIN_PACK_SIZE = ASSET_PACK_HEADER_SIZE + ASSET_PACK_FOOTER_SIZE;
	if ( !pData || size < MIN_PACK_SIZE )
	{
		SetError(
			pDiag,
			std::format( "pack is {} bytes, the header and footer alone are {}", pData ? size : 0, MIN_PACK_SIZE ) );
		return std::nullopt;
	}

	// Magic, version and type are read first, so a file of the wrong kind gets a clear message.
	ByteReader reader{ pData, size };

	const uint8_t* pMagic = reader.Take( ASSET_PACK_MAGIC.size() );
	if ( !pMagic || std::memcmp( pMagic, ASSET_PACK_MAGIC.data(), ASSET_PACK_MAGIC.size() ) != 0 )
	{
		SetError( pDiag, "magic does not match, this is not a Scion asset pack" );
		return std::nullopt;
	}

	const uint16_t version = reader.U16();
	if ( version != ASSET_PACK_VERSION )
	{
		SetError( pDiag, std::format( "pack version {} is not supported, expected {}", version, ASSET_PACK_VERSION ) );
		return std::nullopt;
	}

	const uint8_t typeByte = reader.U8();
	if ( !IsKnownPackAssetType( typeByte ) )
	{
		SetError( pDiag, std::format( "pack asset type {} is not known", typeByte ) );
		return std::nullopt;
	}

	const uint32_t count = reader.U32();
	reader.Take( 5 );
	if ( reader.Failed() )
	{
		SetError( pDiag, "header is cut off" );
		return std::nullopt;
	}

	const size_t bodySize = size - ASSET_PACK_FOOTER_SIZE;
	ByteReader footer{ pData + bodySize, ASSET_PACK_FOOTER_SIZE };
	const uint32_t storedCrc = footer.U32();
	const uint32_t actualCrc = Crc32( pData, bodySize );
	if ( storedCrc != actualCrc )
	{
		SetError( pDiag,
				  std::format( "checksum does not match, the pack is damaged ({:08x} stored, {:08x} computed)",
							   storedCrc,
							   actualCrc ) );
		return std::nullopt;
	}

	// Everything below reads the body only. The footer is never part of an entry.
	reader = ByteReader{ pData + reader.Position(), bodySize - reader.Position() };

	if ( static_cast<uint64_t>( count ) * ASSET_PACK_MIN_ENTRY_SIZE > reader.Remaining() )
	{
		SetError(
			pDiag,
			std::format( "asset count {} cannot fit in the {} bytes after the header", count, reader.Remaining() ) );
		return std::nullopt;
	}

	AssetPackView view;
	view.eType = static_cast<EPackAssetType>( typeByte );
	view.entries.reserve( std::min<size_t>( count, 1024 ) );

	std::unordered_set<std::string> names;

	for ( uint32_t i = 0; i < count; ++i )
	{
		PackEntryView entry;
		const uint16_t nameLength = reader.U16();
		const uint8_t* pName = reader.Take( nameLength );
		const uint32_t metaSize = reader.U32();
		const uint32_t dataSize = reader.U32();
		const uint8_t* pMeta = reader.Take( metaSize );
		const uint8_t* pBody = reader.Take( dataSize );

		if ( reader.Failed() )
		{
			SetError( pDiag, std::format( "entry {} is cut off", i ) );
			return std::nullopt;
		}

		if ( nameLength == 0 )
		{
			SetError( pDiag, std::format( "entry {} has an empty name", i ) );
			return std::nullopt;
		}

		entry.sName.assign( reinterpret_cast<const char*>( pName ), nameLength );
		entry.meta = std::span<const uint8_t>{ pMeta, metaSize };
		entry.data = std::span<const uint8_t>{ pBody, dataSize };

		if ( !names.insert( entry.sName ).second )
		{
			SetError( pDiag, std::format( "entry {}: name [{}] is used twice", i, entry.sName ) );
			return std::nullopt;
		}

		std::string sMetaError;
		if ( !ValidateMeta( view.eType, entry.meta, sMetaError ) )
		{
			SetError( pDiag, std::format( "entry {} [{}]: {}", i, entry.sName, sMetaError ) );
			return std::nullopt;
		}

		view.entries.push_back( std::move( entry ) );
	}

	if ( reader.Remaining() != 0 )
	{
		SetError( pDiag, std::format( "{} unexpected bytes after the last entry", reader.Remaining() ) );
		return std::nullopt;
	}

	return view;
}

std::optional<std::vector<uint8_t>> AssetPackFile::BuildPack( EPackAssetType eType,
															  const std::vector<PackBuildEntry>& entries,
															  PackDiagnostics* pDiag )
{
	if ( entries.size() > std::numeric_limits<uint32_t>::max() )
	{
		SetError( pDiag, "too many entries for one pack" );
		return std::nullopt;
	}

	std::ostringstream out{ std::ios::binary };
	AssetPackWriter writer{ out, eType, static_cast<uint32_t>( entries.size() ) };

	for ( const auto& entry : entries )
	{
		if ( !writer.AddEntryBytes( entry.sName, entry.meta, entry.data, pDiag ) )
			return std::nullopt;
	}

	if ( !writer.Finish( pDiag ) )
		return std::nullopt;

	const std::string sBytes = out.str();
	return std::vector<uint8_t>{ sBytes.begin(), sBytes.end() };
}

uint32_t AssetPackFile::Crc32( const uint8_t* pData, size_t size, uint32_t crc )
{
	// zlib takes a 32 bit length, so a huge buffer goes in pieces.
	constexpr size_t MAX_CHUNK = size_t{ 1 } << 30;
	uLong running = crc;

	while ( size > 0 )
	{
		const size_t chunk = std::min( size, MAX_CHUNK );
		running = ::crc32( running, pData, static_cast<uInt>( chunk ) );
		pData += chunk;
		size -= chunk;
	}

	return static_cast<uint32_t>( running );
}

std::vector<uint8_t> AssetPackFile::EncodeTextureMeta( bool bPixelArt )
{
	std::vector<uint8_t> bytes;
	ByteWriter writer{ bytes };
	TextureMeta{ .bPixelArt = bPixelArt }.Encode( writer );
	return bytes;
}

std::vector<uint8_t> AssetPackFile::EncodeFontMeta( float fontSize )
{
	std::vector<uint8_t> bytes;
	ByteWriter writer{ bytes };
	FontMeta{ .fontSize = fontSize }.Encode( writer );
	return bytes;
}

uint64_t AssetPackFile::EstimateSize( uint64_t rawAssetBytes, uint64_t nameBytes, uint64_t entryCount )
{
	return ASSET_PACK_HEADER_SIZE + ASSET_PACK_FOOTER_SIZE + rawAssetBytes + nameBytes +
		   entryCount * ( ASSET_PACK_MIN_ENTRY_SIZE + 4 );
}

bool IsKnownPackAssetType( uint8_t value )
{
	return value <= static_cast<uint8_t>( EPackAssetType::SHADER );
}

const char* PackAssetTypeName( EPackAssetType eType )
{
	switch ( eType )
	{
	case EPackAssetType::TEXTURE: return "textures";
	case EPackAssetType::SOUNDFX: return "soundfx";
	case EPackAssetType::MUSIC: return "music";
	case EPackAssetType::FONT: return "fonts";
	case EPackAssetType::SHADER: return "shaders";
	case EPackAssetType::INVALID: return "invalid";
	}

	return "invalid";
}

EPackAssetType ToPackAssetType( Scion::Utilities::AssetType eType )
{
	using Scion::Utilities::AssetType;
	switch ( eType )
	{
	case AssetType::TEXTURE: return EPackAssetType::TEXTURE;
	case AssetType::SOUNDFX: return EPackAssetType::SOUNDFX;
	case AssetType::MUSIC: return EPackAssetType::MUSIC;
	case AssetType::FONT: return EPackAssetType::FONT;
	case AssetType::SCENE:
	case AssetType::SHADER:
	case AssetType::PREFAB:
	case AssetType::NO_TYPE: return EPackAssetType::INVALID;
	}

	return EPackAssetType::INVALID;
}

Scion::Utilities::AssetType FromPackAssetType( EPackAssetType eType )
{
	using Scion::Utilities::AssetType;
	switch ( eType )
	{
	case EPackAssetType::TEXTURE: return AssetType::TEXTURE;
	case EPackAssetType::SOUNDFX: return AssetType::SOUNDFX;
	case EPackAssetType::MUSIC: return AssetType::MUSIC;
	case EPackAssetType::FONT: return AssetType::FONT;
	case EPackAssetType::SHADER:
	case EPackAssetType::INVALID: return AssetType::NO_TYPE;
	}

	return AssetType::NO_TYPE;
}

} // namespace Scion::Filesystem
