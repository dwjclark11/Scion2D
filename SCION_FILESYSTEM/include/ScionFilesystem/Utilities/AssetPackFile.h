#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <optional>
#include <span>
#include <string>
#include <unordered_set>
#include <vector>

namespace Scion::Utilities
{
enum class AssetType;
class ByteWriter;
} // namespace Scion::Utilities

namespace Scion::Filesystem
{

/*
 * Layout, little endian: header (20 bytes), entries, footer (4 bytes).
 * Header: magic[8], version u16, assetType u8, assetCount u32, reserved[5].
 * Entry: nameLength u16, name, metaSize u32, dataSize u32, metadata, data.
 * Footer: CRC32 of every byte before it. The zip entry CRC is not checked by libzippp reads, so the pack has its own.
 */

/* Magic is "SCNPACK" and a zero byte. */
inline constexpr std::array<uint8_t, 8> ASSET_PACK_MAGIC{ 'S', 'C', 'N', 'P', 'A', 'C', 'K', 0 };
inline constexpr uint16_t ASSET_PACK_VERSION{ 1 };
inline constexpr size_t ASSET_PACK_HEADER_SIZE{ 20 };
inline constexpr size_t ASSET_PACK_FOOTER_SIZE{ 4 };
/* nameLength + metaSize + dataSize, with an empty name. */
inline constexpr size_t ASSET_PACK_MIN_ENTRY_SIZE{ 10 };
inline constexpr size_t ASSET_PACK_MAX_NAME_SIZE{ 0xFFFF };
inline constexpr uint64_t ASSET_PACK_MAX_DATA_SIZE{ 0xFFFFFFFFull };
inline constexpr size_t ASSET_PACK_COPY_BLOCK_SIZE{ 1024 * 1024 };

/* Values are written to disk and match Jadeite2D. Never reorder. Add new types before INVALID only. */
enum class EPackAssetType : uint8_t
{
	TEXTURE = 0,
	SOUNDFX = 1,
	MUSIC = 2,
	FONT = 3,
	/* Reserved. Not written or read by Scion yet. */
	SHADER = 4,

	INVALID = 0xFF
};

struct PackDiagnostics
{
	std::string sError{};
};

/* Texture metadata, 1 byte. */
struct TextureMeta
{
	bool bPixelArt{ true };

	void Encode( Scion::Utilities::ByteWriter& writer ) const;
	/* Reads the bytes it knows and ignores any extra. Fails if there are too few. */
	static std::optional<TextureMeta> Decode( std::span<const uint8_t> bytes );
};

/* Font metadata, 4 bytes. */
struct FontMeta
{
	float fontSize{ 32.f };

	void Encode( Scion::Utilities::ByteWriter& writer ) const;
	/* Fails on too few bytes, or a size that is not finite or not greater than 0. */
	static std::optional<FontMeta> Decode( std::span<const uint8_t> bytes );
};

/* Views point into the buffer that was parsed. They are only valid while that buffer lives. */
struct PackEntryView
{
	std::string sName{};
	std::span<const uint8_t> meta{};
	std::span<const uint8_t> data{};
};

struct AssetPackView
{
	EPackAssetType eType{ EPackAssetType::INVALID };
	std::vector<PackEntryView> entries{};
};

/* Entry for building a pack fully in memory. Used by tests and small tools. */
struct PackBuildEntry
{
	std::string sName{};
	std::vector<uint8_t> meta{};
	std::vector<uint8_t> data{};
};

/*
 * Streams a pack to an ostream. The data of an entry is copied from its file in blocks,
 * so a large asset is never held in memory. Any failure is sticky and Finish returns false.
 */
class AssetPackWriter
{
  public:
	AssetPackWriter( std::ostream& out, EPackAssetType eType, uint32_t count,
					 size_t copyBlockSize = ASSET_PACK_COPY_BLOCK_SIZE );

	bool AddEntry( const std::string& sName, std::span<const uint8_t> meta, const std::filesystem::path& assetFile,
				   PackDiagnostics* pDiag = nullptr );

	bool AddEntryBytes( const std::string& sName, std::span<const uint8_t> meta, std::span<const uint8_t> data,
						PackDiagnostics* pDiag = nullptr );

	/* Writes the footer. True only if exactly count entries were written and the stream is still good. */
	bool Finish( PackDiagnostics* pDiag = nullptr );

  private:
	bool Fail( PackDiagnostics* pDiag, std::string sError );
	void Put( const void* pData, size_t size );
	bool BeginEntry( const std::string& sName, std::span<const uint8_t> meta, uint64_t dataSize,
					 PackDiagnostics* pDiag );

  private:
	std::ostream& m_Out;
	std::unordered_set<std::string> m_Names;
	std::string m_sFirstError;
	size_t m_CopyBlockSize;
	EPackAssetType m_eType;
	uint32_t m_Count;
	uint32_t m_Written{ 0 };
	uint32_t m_Crc{ 0 };
	bool m_bFailed{ false };
	bool m_bFinished{ false };
};

class AssetPackFile
{
  public:
	/*
	 * Checks the whole buffer and returns the type and the entries as views, or nullopt with
	 * the reason in pDiag. Nothing is read before it is checked against the buffer size.
	 */
	static std::optional<AssetPackView> Parse( const uint8_t* pData, size_t size, PackDiagnostics* pDiag = nullptr );

	static std::optional<AssetPackView> Parse( std::span<const uint8_t> bytes, PackDiagnostics* pDiag = nullptr );

	/* Builds a complete pack in memory with the same checks as AssetPackWriter. */
	static std::optional<std::vector<uint8_t>> BuildPack( EPackAssetType eType,
														  const std::vector<PackBuildEntry>& entries,
														  PackDiagnostics* pDiag = nullptr );

	/* Raw bytes of the metadata the packager writes for a texture or a font. */
	static std::vector<uint8_t> EncodeTextureMeta( bool bPixelArt );
	static std::vector<uint8_t> EncodeFontMeta( float fontSize );

	/* CRC32 as used by the footer. Same value as zlib crc32. */
	static uint32_t Crc32( const uint8_t* pData, size_t size, uint32_t crc = 0 );

	/* Upper bound of the pack size for a given set of asset sizes and names. */
	static uint64_t EstimateSize( uint64_t rawAssetBytes, uint64_t nameBytes, uint64_t entryCount );
};

bool IsKnownPackAssetType( uint8_t value );
const char* PackAssetTypeName( EPackAssetType eType );

/* Returns INVALID for Scion types that are not packable. Never cast between the two enums. */
EPackAssetType ToPackAssetType( Scion::Utilities::AssetType eType );

/* Returns NO_TYPE for pack types that have no Scion type yet, such as SHADER. */
Scion::Utilities::AssetType FromPackAssetType( EPackAssetType eType );

} // namespace Scion::Filesystem
