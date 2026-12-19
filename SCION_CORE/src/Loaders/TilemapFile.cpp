#include "Core/Loaders/TilemapFile.h"
#include "ScionUtilities/ByteIO.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <zlib.h>

namespace fs = std::filesystem;

using Scion::Utilities::ByteReader;
using Scion::Utilities::ByteWriter;

namespace Scion::Core::Loaders
{
namespace
{
constexpr std::array<uint8_t, 4> MAGIC{ 'S', 'T', 'M', 'P' };

constexpr uint16_t FLAG_COMPRESSED{ 1u << 0 };
constexpr uint16_t FLAG_ISOMETRIC{ 1u << 1 };
constexpr uint16_t FLAG_WIDE_INDICES{ 1u << 2 };
constexpr uint16_t KNOWN_FILE_FLAGS{ FLAG_COMPRESSED | FLAG_ISOMETRIC | FLAG_WIDE_INDICES };

constexpr uint8_t ENTRY_HIDDEN{ 1u << 0 };
constexpr uint8_t ENTRY_ISO{ 1u << 1 };
constexpr uint8_t ENTRY_FLIP_X{ 1u << 2 };
constexpr uint8_t ENTRY_FLIP_Y{ 1u << 3 };
constexpr uint8_t ENTRY_ANIMATED{ 1u << 4 };
constexpr uint8_t KNOWN_ENTRY_FLAGS{ ENTRY_HIDDEN | ENTRY_ISO | ENTRY_FLIP_X | ENTRY_FLIP_Y | ENTRY_ANIMATED };

constexpr uint8_t ANIM_VERTICAL{ 1u << 0 };
constexpr uint8_t ANIM_LOOPED{ 1u << 1 };
constexpr uint8_t KNOWN_ANIM_FLAGS{ ANIM_VERTICAL | ANIM_LOOPED };

constexpr size_t HEADER_SIZE{ 26 };
constexpr size_t FOOTER_SIZE{ 4 };
constexpr size_t PALETTE_ENTRY_MIN_SIZE{ 51 };
constexpr size_t LAYER_ENTRY_SIZE{ 8 };
constexpr size_t CHUNK_HEADER_SIZE{ 12 };
constexpr size_t OVERRIDE_SIZE{ 16 };
constexpr size_t MAX_FILE_SIZE{ 1024ull * 1024ull * 1024ull };
constexpr int32_t PROJECT_MIN_LAYER{ 0 };
constexpr int32_t PROJECT_MAX_LAYER{ 255 };

bool SetError( TilemapFileDiagnostics* pDiag, std::string sError )
{
	if ( pDiag )
		pDiag->sError = std::move( sError );

	return false;
}

void AddWarning( TilemapFileDiagnostics* pDiag, std::string sWarning )
{
	if ( pDiag )
		pDiag->warnings.push_back( std::move( sWarning ) );
}

uint32_t FloatBits( float f )
{
	return std::bit_cast<uint32_t>( f );
}

bool IsEmptyChunk( const TileChunk& chunk )
{
	return std::all_of( chunk.cells.begin(), chunk.cells.end(), []( uint32_t c ) { return c == 0; } );
}

bool AllFinite( std::initializer_list<float> values )
{
	return std::all_of( values.begin(), values.end(), []( float f ) { return std::isfinite( f ); } );
}

uint64_t ChunkKey( int32_t x, int32_t y )
{
	return ( static_cast<uint64_t>( static_cast<uint32_t>( x ) ) << 32 ) | static_cast<uint32_t>( y );
}

} // namespace

bool TilePaletteEntry::operator==( const TilePaletteEntry& other ) const
{
	return sTexture == other.sTexture && FloatBits( width ) == FloatBits( other.width ) &&
		   FloatBits( height ) == FloatBits( other.height ) && startX == other.startX && startY == other.startY &&
		   FloatBits( u ) == FloatBits( other.u ) && FloatBits( v ) == FloatBits( other.v ) &&
		   FloatBits( uvWidth ) == FloatBits( other.uvWidth ) && FloatBits( uvHeight ) == FloatBits( other.uvHeight ) &&
		   FloatBits( scaleX ) == FloatBits( other.scaleX ) && FloatBits( scaleY ) == FloatBits( other.scaleY ) &&
		   FloatBits( rotation ) == FloatBits( other.rotation ) && color == other.color && bHidden == other.bHidden &&
		   bIsoMetric == other.bIsoMetric && bFlipX == other.bFlipX && bFlipY == other.bFlipY &&
		   animation == other.animation;
}

size_t TilePaletteEntryHash::operator()( const TilePaletteEntry& entry ) const
{
	uint64_t hash = 1469598103934665603ull;
	auto mix = [ &hash ]( uint64_t value ) {
		hash ^= value;
		hash *= 1099511628211ull;
	};

	mix( std::hash<std::string>{}( entry.sTexture ) );
	mix( FloatBits( entry.width ) );
	mix( FloatBits( entry.height ) );
	mix( static_cast<uint32_t>( entry.startX ) );
	mix( static_cast<uint32_t>( entry.startY ) );
	mix( FloatBits( entry.u ) );
	mix( FloatBits( entry.v ) );
	mix( FloatBits( entry.uvWidth ) );
	mix( FloatBits( entry.uvHeight ) );
	mix( FloatBits( entry.scaleX ) );
	mix( FloatBits( entry.scaleY ) );
	mix( FloatBits( entry.rotation ) );
	mix( entry.color );
	mix( static_cast<uint64_t>( entry.bHidden ) | ( static_cast<uint64_t>( entry.bIsoMetric ) << 1 ) |
		 ( static_cast<uint64_t>( entry.bFlipX ) << 2 ) | ( static_cast<uint64_t>( entry.bFlipY ) << 3 ) );

	if ( entry.animation )
	{
		mix( 1 );
		mix( entry.animation->numFrames );
		mix( entry.animation->frameRate );
		mix( static_cast<uint64_t>( entry.animation->bVertical ) |
			 ( static_cast<uint64_t>( entry.animation->bLooped ) << 1 ) );
	}

	return static_cast<size_t>( hash );
}

bool TilemapFile::Serialize( const TilemapData& data, std::vector<uint8_t>& outBytes, TilemapFileDiagnostics* pDiag )
{
	if ( data.tileWidth == 0 || data.tileHeight == 0 )
		return SetError( pDiag, "Tile width and height must not be 0" );

	if ( data.chunkSize == 0 || data.chunkSize > MAX_CHUNK_SIZE )
		return SetError( pDiag, "Chunk size must be between 1 and " + std::to_string( MAX_CHUNK_SIZE ) );

	const size_t paletteCount = data.palette.size();
	if ( paletteCount >= 0xFFFFFFFEull )
		return SetError( pDiag, "Too many palette entries" );

	std::vector<std::string> textures;
	std::unordered_map<std::string, uint16_t> textureIndices;
	std::vector<uint16_t> entryTextureIndex;
	entryTextureIndex.reserve( paletteCount );

	for ( size_t i = 0; i < paletteCount; ++i )
	{
		const auto& entry = data.palette[ i ];
		const std::string sIndex = std::to_string( i + 1 );

		if ( entry.sTexture.size() > 0xFFFF )
			return SetError( pDiag, "Palette entry " + sIndex + " has a texture name that is too long" );

		if ( !AllFinite( { entry.width,
						   entry.height,
						   entry.u,
						   entry.v,
						   entry.uvWidth,
						   entry.uvHeight,
						   entry.scaleX,
						   entry.scaleY,
						   entry.rotation } ) )
		{
			return SetError( pDiag, "Palette entry " + sIndex + " has a value that is not finite" );
		}

		if ( entry.animation && ( entry.animation->numFrames < 1 || entry.animation->frameRate == 0 ) )
			return SetError( pDiag, "Palette entry " + sIndex + " has an invalid animation" );

		auto it = textureIndices.find( entry.sTexture );
		if ( it == textureIndices.end() )
		{
			if ( textures.size() >= 0xFFFF )
				return SetError( pDiag, "Too many distinct textures" );

			it = textureIndices.emplace( entry.sTexture, static_cast<uint16_t>( textures.size() ) ).first;
			textures.push_back( entry.sTexture );
		}

		entryTextureIndex.push_back( it->second );
	}

	const size_t cellCount = static_cast<size_t>( data.chunkSize ) * data.chunkSize;
	const bool bWide = paletteCount > 0xFFFF;
	const size_t indexSize = bWide ? 4 : 2;
	const size_t rawChunkSize = cellCount * indexSize;

	std::vector<const TileLayerData*> layers;
	std::vector<std::vector<const TileChunk*>> layerChunks;
	{
		std::vector<const TileLayerData*> sortedLayers;
		sortedLayers.reserve( data.layers.size() );
		for ( const auto& layer : data.layers )
			sortedLayers.push_back( &layer );

		std::stable_sort( sortedLayers.begin(),
						  sortedLayers.end(),
						  []( const TileLayerData* a, const TileLayerData* b ) { return a->layer < b->layer; } );

		for ( const TileLayerData* pLayer : sortedLayers )
		{
			std::vector<const TileChunk*> chunks;
			for ( const auto& chunk : pLayer->chunks )
			{
				if ( chunk.cells.size() != cellCount )
					return SetError( pDiag,
									 "Layer " + std::to_string( pLayer->layer ) + " has a chunk with " +
										 std::to_string( chunk.cells.size() ) + " cells, expected " +
										 std::to_string( cellCount ) );

				for ( uint32_t cell : chunk.cells )
				{
					if ( cell > paletteCount )
						return SetError( pDiag,
										 "Layer " + std::to_string( pLayer->layer ) +
											 " has a tile with palette index " + std::to_string( cell ) +
											 " but the palette has " + std::to_string( paletteCount ) + " entries" );
				}

				if ( !IsEmptyChunk( chunk ) )
					chunks.push_back( &chunk );
			}

			if ( chunks.empty() )
				continue;

			std::stable_sort( chunks.begin(), chunks.end(), []( const TileChunk* a, const TileChunk* b ) {
				return a->chunkY != b->chunkY ? a->chunkY < b->chunkY : a->chunkX < b->chunkX;
			} );

			for ( size_t i = 1; i < chunks.size(); ++i )
			{
				if ( chunks[ i ]->chunkX == chunks[ i - 1 ]->chunkX && chunks[ i ]->chunkY == chunks[ i - 1 ]->chunkY )
					return SetError( pDiag,
									 "Layer " + std::to_string( pLayer->layer ) + " has two chunks at (" +
										 std::to_string( chunks[ i ]->chunkX ) + ", " +
										 std::to_string( chunks[ i ]->chunkY ) + ")" );
			}

			if ( !layers.empty() && layers.back()->layer == pLayer->layer )
				return SetError( pDiag, "Layer " + std::to_string( pLayer->layer ) + " appears twice" );

			layers.push_back( pLayer );
			layerChunks.push_back( std::move( chunks ) );
		}
	}

	for ( const auto& tileOverride : data.overrides )
	{
		if ( tileOverride.paletteIndex == 0 || tileOverride.paletteIndex > paletteCount )
			return SetError( pDiag,
							 "An override has palette index " + std::to_string( tileOverride.paletteIndex ) +
								 " but the palette has " + std::to_string( paletteCount ) + " entries" );

		if ( !AllFinite( { tileOverride.positionX, tileOverride.positionY } ) )
			return SetError( pDiag, "An override has a position that is not finite" );
	}

	uint32_t flags = 0;
	if ( data.bCompressed )
		flags |= FLAG_COMPRESSED;
	if ( data.bIsometric )
		flags |= FLAG_ISOMETRIC;
	if ( bWide )
		flags |= FLAG_WIDE_INDICES;

	outBytes.clear();
	outBytes.reserve( HEADER_SIZE + paletteCount * 56 + data.overrides.size() * OVERRIDE_SIZE + 4096 );
	ByteWriter writer{ outBytes };

	writer.Bytes( MAGIC.data(), MAGIC.size() );
	writer.U16( FORMAT_VERSION );
	writer.U16( static_cast<uint16_t>( flags ) );
	writer.U16( data.tileWidth );
	writer.U16( data.tileHeight );
	writer.U16( data.chunkSize );
	writer.U32( static_cast<uint32_t>( paletteCount ) );
	writer.U32( static_cast<uint32_t>( layers.size() ) );
	writer.U32( static_cast<uint32_t>( data.overrides.size() ) );

	for ( size_t i = 0; i < paletteCount; ++i )
	{
		const auto& entry = data.palette[ i ];
		writer.U16( entryTextureIndex[ i ] );
		writer.F32( entry.width );
		writer.F32( entry.height );
		writer.I32( entry.startX );
		writer.I32( entry.startY );
		writer.F32( entry.u );
		writer.F32( entry.v );
		writer.F32( entry.uvWidth );
		writer.F32( entry.uvHeight );
		writer.F32( entry.scaleX );
		writer.F32( entry.scaleY );
		writer.F32( entry.rotation );
		writer.U32( entry.color );

		uint32_t entryFlags = 0;
		if ( entry.bHidden )
			entryFlags |= ENTRY_HIDDEN;
		if ( entry.bIsoMetric )
			entryFlags |= ENTRY_ISO;
		if ( entry.bFlipX )
			entryFlags |= ENTRY_FLIP_X;
		if ( entry.bFlipY )
			entryFlags |= ENTRY_FLIP_Y;
		if ( entry.animation )
			entryFlags |= ENTRY_ANIMATED;

		writer.U8( static_cast<uint8_t>( entryFlags ) );

		if ( entry.animation )
		{
			writer.U16( entry.animation->numFrames );
			writer.U16( entry.animation->frameRate );
			uint32_t animFlags = 0;
			if ( entry.animation->bVertical )
				animFlags |= ANIM_VERTICAL;
			if ( entry.animation->bLooped )
				animFlags |= ANIM_LOOPED;

			writer.U8( static_cast<uint8_t>( animFlags ) );
		}
	}

	writer.U16( static_cast<uint16_t>( textures.size() ) );
	for ( const auto& sTexture : textures )
		writer.String16( sTexture );

	for ( size_t i = 0; i < layers.size(); ++i )
	{
		writer.I32( layers[ i ]->layer );
		writer.U32( static_cast<uint32_t>( layerChunks[ i ].size() ) );
	}

	std::vector<uint8_t> raw( rawChunkSize );
	std::vector<uint8_t> packed;
	for ( size_t i = 0; i < layers.size(); ++i )
	{
		for ( const TileChunk* pChunk : layerChunks[ i ] )
		{
			uint8_t* pOut = raw.data();
			for ( uint32_t cell : pChunk->cells )
			{
				*pOut++ = static_cast<uint8_t>( cell );
				*pOut++ = static_cast<uint8_t>( cell >> 8 );
				if ( bWide )
				{
					*pOut++ = static_cast<uint8_t>( cell >> 16 );
					*pOut++ = static_cast<uint8_t>( cell >> 24 );
				}
			}

			writer.I32( pChunk->chunkX );
			writer.I32( pChunk->chunkY );

			if ( data.bCompressed )
			{
				uLongf packedSize = compressBound( static_cast<uLong>( rawChunkSize ) );
				packed.resize( packedSize );
				if ( compress2( packed.data(),
								&packedSize,
								raw.data(),
								static_cast<uLong>( rawChunkSize ),
								Z_DEFAULT_COMPRESSION ) != Z_OK )
				{
					return SetError( pDiag, "Failed to compress a chunk" );
				}

				writer.U32( static_cast<uint32_t>( packedSize ) );
				writer.Bytes( packed.data(), packedSize );
			}
			else
			{
				writer.U32( static_cast<uint32_t>( rawChunkSize ) );
				writer.Bytes( raw.data(), rawChunkSize );
			}
		}
	}

	for ( const auto& tileOverride : data.overrides )
	{
		writer.I32( tileOverride.layer );
		writer.U32( tileOverride.paletteIndex );
		writer.F32( tileOverride.positionX );
		writer.F32( tileOverride.positionY );
	}

	if ( outBytes.size() > MAX_FILE_SIZE )
		return SetError( pDiag, "Tilemap is too large to write" );

	const uint32_t crc = static_cast<uint32_t>( crc32( 0L, outBytes.data(), static_cast<uInt>( outBytes.size() ) ) );
	writer.U32( crc );
	return true;
}

std::optional<TilemapData> TilemapFile::Deserialize( const uint8_t* pBytes, size_t size, TilemapFileDiagnostics* pDiag )
{
	if ( size == 0 )
		return TilemapData{};

	if ( !pBytes )
	{
		SetError( pDiag, "No data to read" );
		return std::nullopt;
	}

	if ( size > MAX_FILE_SIZE )
	{
		SetError( pDiag, "File is too large" );
		return std::nullopt;
	}

	if ( size < HEADER_SIZE + FOOTER_SIZE )
	{
		SetError( pDiag, "File is too small to be a tilemap" );
		return std::nullopt;
	}

	if ( std::memcmp( pBytes, MAGIC.data(), MAGIC.size() ) != 0 )
	{
		SetError( pDiag, "Not a tilemap file (bad magic)" );
		return std::nullopt;
	}

	const size_t bodySize = size - FOOTER_SIZE;
	ByteReader reader{ pBytes, bodySize };
	reader.Take( MAGIC.size() );

	const uint16_t version = reader.U16();
	if ( version != FORMAT_VERSION )
	{
		SetError( pDiag,
				  "Unsupported tilemap version " + std::to_string( version ) + ", expected " +
					  std::to_string( FORMAT_VERSION ) );
		return std::nullopt;
	}

	{
		ByteReader footer{ pBytes + bodySize, FOOTER_SIZE };
		const uint32_t storedCrc = footer.U32();
		const uint32_t actualCrc = static_cast<uint32_t>( crc32( 0L, pBytes, static_cast<uInt>( bodySize ) ) );
		if ( storedCrc != actualCrc )
		{
			SetError( pDiag, "Tilemap checksum does not match, the file is corrupt" );
			return std::nullopt;
		}
	}

	const uint16_t flags = reader.U16();
	if ( ( flags & ~KNOWN_FILE_FLAGS ) != 0 )
	{
		SetError( pDiag, "Tilemap has unknown flags" );
		return std::nullopt;
	}

	TilemapData data;
	data.bCompressed = ( flags & FLAG_COMPRESSED ) != 0;
	data.bIsometric = ( flags & FLAG_ISOMETRIC ) != 0;
	const bool bWide = ( flags & FLAG_WIDE_INDICES ) != 0;
	data.tileWidth = reader.U16();
	data.tileHeight = reader.U16();
	data.chunkSize = reader.U16();
	const uint32_t paletteCount = reader.U32();
	const uint32_t layerCount = reader.U32();
	const uint32_t overrideCount = reader.U32();

	if ( data.tileWidth == 0 || data.tileHeight == 0 )
	{
		SetError( pDiag, "Tile width and height must not be 0" );
		return std::nullopt;
	}

	if ( data.chunkSize == 0 || data.chunkSize > MAX_CHUNK_SIZE )
	{
		SetError( pDiag, "Invalid chunk size " + std::to_string( data.chunkSize ) );
		return std::nullopt;
	}

	if ( !bWide && paletteCount > 0xFFFF )
	{
		SetError( pDiag, "Palette is too large for 16 bit indices" );
		return std::nullopt;
	}

	if ( static_cast<uint64_t>( paletteCount ) * PALETTE_ENTRY_MIN_SIZE > reader.Remaining() ||
		 static_cast<uint64_t>( layerCount ) * LAYER_ENTRY_SIZE > reader.Remaining() ||
		 static_cast<uint64_t>( overrideCount ) * OVERRIDE_SIZE > reader.Remaining() )
	{
		SetError( pDiag, "Tilemap counts do not fit in the file" );
		return std::nullopt;
	}

	data.palette.reserve( paletteCount );
	std::vector<uint16_t> entryTextureIndex;
	entryTextureIndex.reserve( paletteCount );

	for ( uint32_t i = 0; i < paletteCount; ++i )
	{
		const std::string sIndex = std::to_string( i + 1 );
		TilePaletteEntry entry;
		entryTextureIndex.push_back( reader.U16() );
		entry.width = reader.F32();
		entry.height = reader.F32();
		entry.startX = reader.I32();
		entry.startY = reader.I32();
		entry.u = reader.F32();
		entry.v = reader.F32();
		entry.uvWidth = reader.F32();
		entry.uvHeight = reader.F32();
		entry.scaleX = reader.F32();
		entry.scaleY = reader.F32();
		entry.rotation = reader.F32();
		entry.color = reader.U32();
		const uint8_t entryFlags = reader.U8();

		if ( reader.Failed() )
		{
			SetError( pDiag, "Palette entry " + sIndex + " is cut off by the end of the file" );
			return std::nullopt;
		}

		if ( ( entryFlags & ~KNOWN_ENTRY_FLAGS ) != 0 )
		{
			SetError( pDiag, "Palette entry " + sIndex + " has unknown flags" );
			return std::nullopt;
		}

		if ( !AllFinite( { entry.width,
						   entry.height,
						   entry.u,
						   entry.v,
						   entry.uvWidth,
						   entry.uvHeight,
						   entry.scaleX,
						   entry.scaleY,
						   entry.rotation } ) )
		{
			SetError( pDiag, "Palette entry " + sIndex + " has a value that is not finite" );
			return std::nullopt;
		}

		entry.bHidden = ( entryFlags & ENTRY_HIDDEN ) != 0;
		entry.bIsoMetric = ( entryFlags & ENTRY_ISO ) != 0;
		entry.bFlipX = ( entryFlags & ENTRY_FLIP_X ) != 0;
		entry.bFlipY = ( entryFlags & ENTRY_FLIP_Y ) != 0;

		if ( entryFlags & ENTRY_ANIMATED )
		{
			TileAnimation animation;
			animation.numFrames = reader.U16();
			animation.frameRate = reader.U16();
			const uint8_t animFlags = reader.U8();

			if ( reader.Failed() )
			{
				SetError( pDiag, "Animation block of palette entry " + sIndex + " is cut off by the end of the file" );
				return std::nullopt;
			}

			if ( animation.numFrames < 1 || animation.frameRate == 0 || ( animFlags & ~KNOWN_ANIM_FLAGS ) != 0 )
			{
				SetError( pDiag, "Palette entry " + sIndex + " has an invalid animation block" );
				return std::nullopt;
			}

			animation.bVertical = ( animFlags & ANIM_VERTICAL ) != 0;
			animation.bLooped = ( animFlags & ANIM_LOOPED ) != 0;
			entry.animation = animation;
		}

		data.palette.push_back( std::move( entry ) );
	}

	const uint16_t textureCount = reader.U16();
	std::vector<std::string> textures;
	textures.reserve( textureCount );
	for ( uint16_t i = 0; i < textureCount; ++i )
	{
		std::string sTexture;
		if ( !reader.String16( sTexture ) )
		{
			SetError( pDiag, "Texture table is cut off by the end of the file" );
			return std::nullopt;
		}

		textures.push_back( std::move( sTexture ) );
	}

	for ( uint32_t i = 0; i < paletteCount; ++i )
	{
		if ( entryTextureIndex[ i ] >= textures.size() )
		{
			SetError( pDiag, "Palette entry " + std::to_string( i + 1 ) + " refers to a texture that does not exist" );
			return std::nullopt;
		}

		data.palette[ i ].sTexture = textures[ entryTextureIndex[ i ] ];
	}

	struct LayerHeader
	{
		int32_t layer;
		uint32_t chunkCount;
	};

	std::vector<LayerHeader> layerHeaders;
	layerHeaders.reserve( layerCount );
	uint64_t totalChunks = 0;
	std::unordered_set<int32_t> seenLayers;
	std::set<int32_t> warnedLayers;

	for ( uint32_t i = 0; i < layerCount; ++i )
	{
		LayerHeader header{ reader.I32(), reader.U32() };
		if ( reader.Failed() )
		{
			SetError( pDiag, "Layer table is cut off by the end of the file" );
			return std::nullopt;
		}

		if ( !seenLayers.insert( header.layer ).second )
		{
			SetError( pDiag, "Layer " + std::to_string( header.layer ) + " appears twice" );
			return std::nullopt;
		}

		if ( header.layer < PROJECT_MIN_LAYER || header.layer > PROJECT_MAX_LAYER )
		{
			warnedLayers.insert( header.layer );
			AddWarning( pDiag,
						"Layer " + std::to_string( header.layer ) + " is outside the project range " +
							std::to_string( PROJECT_MIN_LAYER ) + " to " + std::to_string( PROJECT_MAX_LAYER ) );
		}

		totalChunks += header.chunkCount;
		layerHeaders.push_back( header );
	}

	if ( totalChunks * CHUNK_HEADER_SIZE > reader.Remaining() )
	{
		SetError( pDiag, "Chunk counts do not fit in the file" );
		return std::nullopt;
	}

	const size_t cellCount = static_cast<size_t>( data.chunkSize ) * data.chunkSize;
	const size_t indexSize = bWide ? 4 : 2;
	const size_t rawChunkSize = cellCount * indexSize;
	std::vector<uint8_t> raw( rawChunkSize );

	data.layers.reserve( layerCount );
	for ( const auto& header : layerHeaders )
	{
		TileLayerData layerData;
		layerData.layer = header.layer;
		layerData.chunks.reserve( header.chunkCount );
		std::unordered_set<uint64_t> seenChunks;

		for ( uint32_t c = 0; c < header.chunkCount; ++c )
		{
			TileChunk chunk;
			chunk.chunkX = reader.I32();
			chunk.chunkY = reader.I32();
			const uint32_t dataSize = reader.U32();
			const uint8_t* pChunkData = reader.Take( dataSize );

			if ( reader.Failed() )
			{
				SetError( pDiag,
						  "Chunk data of layer " + std::to_string( header.layer ) +
							  " is cut off by the end of the file" );
				return std::nullopt;
			}

			if ( !seenChunks.insert( ChunkKey( chunk.chunkX, chunk.chunkY ) ).second )
			{
				SetError( pDiag,
						  "Layer " + std::to_string( header.layer ) + " has two chunks at (" +
							  std::to_string( chunk.chunkX ) + ", " + std::to_string( chunk.chunkY ) + ")" );
				return std::nullopt;
			}

			const uint8_t* pRaw = pChunkData;
			if ( data.bCompressed )
			{
				uLongf rawSize = static_cast<uLongf>( rawChunkSize );
				if ( uncompress( raw.data(), &rawSize, pChunkData, static_cast<uLong>( dataSize ) ) != Z_OK ||
					 rawSize != rawChunkSize )
				{
					SetError( pDiag,
							  "A chunk of layer " + std::to_string( header.layer ) +
								  " failed to decompress or has the wrong size" );
					return std::nullopt;
				}

				pRaw = raw.data();
			}
			else if ( dataSize != rawChunkSize )
			{
				SetError( pDiag, "A chunk of layer " + std::to_string( header.layer ) + " has the wrong size" );
				return std::nullopt;
			}

			chunk.cells.resize( cellCount );
			for ( size_t i = 0; i < cellCount; ++i )
			{
				uint32_t cell = pRaw[ 0 ] | ( static_cast<uint32_t>( pRaw[ 1 ] ) << 8 );
				if ( bWide )
					cell |= ( static_cast<uint32_t>( pRaw[ 2 ] ) << 16 ) | ( static_cast<uint32_t>( pRaw[ 3 ] ) << 24 );

				pRaw += indexSize;

				if ( cell > paletteCount )
				{
					SetError( pDiag,
							  "A tile in layer " + std::to_string( header.layer ) + " has palette index " +
								  std::to_string( cell ) + " but the palette has " + std::to_string( paletteCount ) +
								  " entries" );
					return std::nullopt;
				}

				chunk.cells[ i ] = cell;
			}

			layerData.chunks.push_back( std::move( chunk ) );
		}

		data.layers.push_back( std::move( layerData ) );
	}

	data.overrides.reserve( overrideCount );
	for ( uint32_t i = 0; i < overrideCount; ++i )
	{
		TileOverride tileOverride;
		tileOverride.layer = reader.I32();
		tileOverride.paletteIndex = reader.U32();
		tileOverride.positionX = reader.F32();
		tileOverride.positionY = reader.F32();

		if ( reader.Failed() )
		{
			SetError( pDiag, "Override list is cut off by the end of the file" );
			return std::nullopt;
		}

		if ( tileOverride.paletteIndex == 0 || tileOverride.paletteIndex > paletteCount ||
			 !AllFinite( { tileOverride.positionX, tileOverride.positionY } ) )
		{
			SetError( pDiag, "Override " + std::to_string( i ) + " is invalid" );
			return std::nullopt;
		}

		if ( ( tileOverride.layer < PROJECT_MIN_LAYER || tileOverride.layer > PROJECT_MAX_LAYER ) &&
			 warnedLayers.insert( tileOverride.layer ).second )
		{
			AddWarning( pDiag,
						"Layer " + std::to_string( tileOverride.layer ) + " is outside the project range " +
							std::to_string( PROJECT_MIN_LAYER ) + " to " + std::to_string( PROJECT_MAX_LAYER ) );
		}

		data.overrides.push_back( tileOverride );
	}

	if ( reader.Position() != bodySize )
	{
		SetError( pDiag, "Tilemap has unexpected data before the footer" );
		return std::nullopt;
	}

	return data;
}

bool TilemapFile::Write( const TilemapData& data, const fs::path& path, TilemapFileDiagnostics* pDiag )
{
	std::vector<uint8_t> bytes;
	if ( !Serialize( data, bytes, pDiag ) )
		return false;

	fs::path tempPath = path;
	tempPath += ".tmp";

	{
		std::ofstream file{ tempPath, std::ios::binary | std::ios::trunc };
		if ( !file.is_open() )
			return SetError( pDiag, "Failed to open [" + tempPath.string() + "] for writing" );

		file.write( reinterpret_cast<const char*>( bytes.data() ), static_cast<std::streamsize>( bytes.size() ) );
		file.flush();
		if ( !file.good() )
		{
			file.close();
			std::error_code ec;
			fs::remove( tempPath, ec );
			return SetError( pDiag, "Failed to write [" + tempPath.string() + "]" );
		}
	}

	std::error_code ec;
	fs::rename( tempPath, path, ec );
	if ( ec )
	{
		std::error_code removeEc;
		fs::remove( tempPath, removeEc );
		return SetError( pDiag, "Failed to replace [" + path.string() + "]: " + ec.message() );
	}

	return true;
}

std::optional<TilemapData> TilemapFile::Read( const fs::path& path, TilemapFileDiagnostics* pDiag )
{
	std::error_code ec;
	const auto fileSize = fs::file_size( path, ec );
	if ( ec )
	{
		SetError( pDiag, "Failed to get the size of [" + path.string() + "]: " + ec.message() );
		return std::nullopt;
	}

	if ( fileSize == 0 )
		return TilemapData{};

	if ( fileSize > MAX_FILE_SIZE )
	{
		SetError( pDiag, "File [" + path.string() + "] is too large" );
		return std::nullopt;
	}

	std::ifstream file{ path, std::ios::binary };
	if ( !file.is_open() )
	{
		SetError( pDiag, "Failed to open [" + path.string() + "]" );
		return std::nullopt;
	}

	std::vector<uint8_t> bytes( static_cast<size_t>( fileSize ) );
	file.read( reinterpret_cast<char*>( bytes.data() ), static_cast<std::streamsize>( bytes.size() ) );
	if ( static_cast<size_t>( file.gcount() ) != bytes.size() )
	{
		SetError( pDiag, "Failed to read [" + path.string() + "]" );
		return std::nullopt;
	}

	return Deserialize( bytes.data(), bytes.size(), pDiag );
}

} // namespace Scion::Core::Loaders
