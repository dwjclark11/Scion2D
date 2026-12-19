#include "editor/packaging/AssetPackager.h"
#include "ScionUtilities/HelperUtilities.h"
#include "ScionUtilities/ThreadPool.h"

#include "Logger/Logger.h"

#include <array>
#include <fstream>
#include <future>
#include <memory>
#include <vector>
#include <libzippp/libzippp.h>

using namespace Scion::Filesystem;
namespace fs = std::filesystem;

namespace Scion::Editor
{
namespace
{
/* The name is the key in the project file, the pack file name and the zip entry name. */
struct PackedAssetType
{
	const char* pName;
	EPackAssetType eType;
};

constexpr std::array<PackedAssetType, 4> PACKED_ASSET_TYPES{ {
	{ "textures", EPackAssetType::TEXTURE },
	{ "soundfx", EPackAssetType::SOUNDFX },
	{ "music", EPackAssetType::MUSIC },
	{ "fonts", EPackAssetType::FONT },
} };

constexpr const char* PACK_EXTENSION{ ".s2dpack" };
constexpr const char* ZIP_FOLDER{ "ScionAssets" };
} // namespace

AssetPackager::AssetPackager( const AssetPackagerParams& params, Scion::Utilities::ThreadPool& threadPool )
	: m_ThreadPool{ threadPool }
	, m_Params{ params }
{
}

AssetPackager::~AssetPackager() = default;

bool AssetPackager::PackageAssets( const rapidjson::Value& assets )
{
	try
	{
		if ( !CreateAssetPacks( assets ) )
		{
			SCION_ERROR( "Failed to create the asset packs." );
			return false;
		}

		if ( !CreateAssetsZip() )
		{
			SCION_ERROR( "Failed to archive files successfully." );
			return false;
		}
	}
	catch ( const std::exception& ex )
	{
		SCION_ERROR( "Failed to package assets: {}", ex.what() );
		return false;
	}

	return true;
}

bool AssetPackager::CreateAssetPacks( const rapidjson::Value& assets )
{
	if ( !fs::exists( fs::path{ m_Params.sTempFilepath } ) )
	{
		SCION_ERROR( "Failed to create asset packs. Temp path [{}] does not exist or is invalid.",
					 m_Params.sTempFilepath );
		return false;
	}

	const std::string sContentPath = m_Params.sProjectPath + PATH_SEPARATOR + "content";
	if ( !fs::exists( fs::path{ sContentPath } ) )
	{
		SCION_ERROR( "Failed to create asset packs. Content path [{}] does not exist or is invalid.", sContentPath );
		return false;
	}

	// One future per type. Each writes its own file, so they do not share anything.
	std::vector<std::future<AssetPackageStatus>> assetFutures;
	for ( const auto& packedType : PACKED_ASSET_TYPES )
	{
		assetFutures.emplace_back( m_ThreadPool.Enqueue(
			[ & ] { return WriteAssetPack( assets, packedType.pName, sContentPath, packedType.eType ); } ) );
	}

	bool bHasError{ false };

	for ( auto& fut : assetFutures )
	{
		try
		{
			const auto status = fut.get();
			if ( !status.bSuccess )
			{
				bHasError = true;
				SCION_ERROR( "{}", status.sError );
			}
		}
		catch ( const std::exception& ex )
		{
			bHasError = true;
			SCION_ERROR( "Failed to write an asset pack. {}", ex.what() );
		}
		catch ( ... )
		{
			bHasError = true;
			SCION_ERROR( "Failed to write an asset pack. Unknown Error." );
		}
	}

	return !bHasError;
}

AssetPackager::AssetPackageStatus AssetPackager::WriteAssetPack( const rapidjson::Value& assets,
																 const std::string& sAssetTypeName,
																 const std::string& sContentPath,
																 EPackAssetType ePackType )
{
	// A pack left in the temp folder by an earlier run must not end up in the zip.
	const fs::path packPath = fs::path{ m_Params.sTempFilepath } / ( sAssetTypeName + PACK_EXTENSION );
	std::error_code removeEc;
	fs::remove( packPath, removeEc );

	// A type that is not in the project has no pack.
	if ( !assets.HasMember( sAssetTypeName.c_str() ) )
		return { .bSuccess = true };

	const rapidjson::Value& assetArray = assets[ sAssetTypeName.c_str() ];
	if ( !assetArray.IsArray() )
	{
		return { .sError = fmt::format(
					 "Failed to write the {} pack. \"{}\" must be an array.", sAssetTypeName, sAssetTypeName ),
				 .bSuccess = false };
	}

	if ( assetArray.Empty() )
		return { .bSuccess = true };

	std::ofstream out{ packPath, std::ios::binary | std::ios::trunc };
	if ( !out.is_open() )
	{
		return { .sError = fmt::format( "Failed to open the pack file [{}] for writing.", packPath.string() ),
				 .bSuccess = false };
	}

	AssetPackWriter writer{ out, ePackType, static_cast<uint32_t>( assetArray.Size() ) };
	PackDiagnostics diag;

	uint32_t index{ 0 };
	for ( const auto& jsonValue : assetArray.GetArray() )
	{
		if ( !jsonValue.IsObject() || !jsonValue.HasMember( "name" ) || !jsonValue[ "name" ].IsString() ||
			 !jsonValue.HasMember( "path" ) || !jsonValue[ "path" ].IsString() )
		{
			return { .sError =
						 fmt::format( "Failed to write the {} pack. Asset {} needs a string \"name\" and \"path\".",
									  sAssetTypeName,
									  index ),
					 .bSuccess = false };
		}

		const std::string sName{ jsonValue[ "name" ].GetString() };
		const std::string sFilePath{ sContentPath + PATH_SEPARATOR + jsonValue[ "path" ].GetString() };

		std::vector<uint8_t> meta;

		if ( ePackType == EPackAssetType::TEXTURE )
		{
			// The project file may not have the flag. The pack always stores a value.
			bool bPixelArt{ true };
			if ( jsonValue.HasMember( "bPixelArt" ) )
			{
				if ( !jsonValue[ "bPixelArt" ].IsBool() )
				{
					return { .sError = fmt::format(
								 "Failed to write the textures pack. [{}] \"bPixelArt\" must be a bool.", sName ),
							 .bSuccess = false };
				}

				bPixelArt = jsonValue[ "bPixelArt" ].GetBool();
			}

			meta = AssetPackFile::EncodeTextureMeta( bPixelArt );
		}
		else if ( ePackType == EPackAssetType::FONT )
		{
			float fontSize{ 32.f };
			if ( jsonValue.HasMember( "fontSize" ) )
			{
				if ( !jsonValue[ "fontSize" ].IsNumber() )
				{
					return { .sError = fmt::format(
								 "Failed to write the fonts pack. [{}] \"fontSize\" must be a number.", sName ),
							 .bSuccess = false };
				}

				fontSize = jsonValue[ "fontSize" ].GetFloat();
			}

			meta = AssetPackFile::EncodeFontMeta( fontSize );
		}

		if ( !writer.AddEntry( sName, meta, fs::path{ sFilePath }, &diag ) )
		{
			return { .sError = fmt::format( "Failed to write the {} pack. {}", sAssetTypeName, diag.sError ),
					 .bSuccess = false };
		}

		++index;
	}

	if ( !writer.Finish( &diag ) )
	{
		return { .sError = fmt::format( "Failed to finish the {} pack. {}", sAssetTypeName, diag.sError ),
				 .bSuccess = false };
	}

	out.close();
	if ( out.fail() )
	{
		return { .sError = fmt::format( "Failed to close the pack file [{}].", packPath.string() ), .bSuccess = false };
	}

	return { .bSuccess = true };
}

bool AssetPackager::CreateAssetsZip()
{
	fs::path assetsDestination{ m_Params.sDestinationPath };
	if ( !fs::exists( assetsDestination ) )
	{
		std::error_code ec;
		if ( !fs::create_directories( assetsDestination, ec ) )
		{
			SCION_ERROR( "Failed to create directory [{}]", assetsDestination.string() );
			return false;
		}
	}

	assetsDestination /= "ScionAssets.zip";

	{
		libzippp::ZipArchive zip{ assetsDestination.string() };

		zip.setErrorHandlerCallback(
			[]( const std::string& message, const std::string& strerror, int zip_error_code, int system_error_code ) {
				SCION_ERROR( "Failed to archive assets: Message: [{}] - Error: [{}]", message, strerror );
			} );

		if ( !zip.open( libzippp::ZipArchive::Write ) )
		{
			SCION_ERROR( "Failed to open zip: {}", zip.getPath() );
			return false;
		}

		if ( !zip.addEntry( std::string{ ZIP_FOLDER } + "/" ) )
		{
			SCION_ERROR( "Failed to add entry to archive." );
			zip.close();
			return false;
		}

		for ( const auto& packedType : PACKED_ASSET_TYPES )
		{
			const std::string sPackFile{ std::string{ packedType.pName } + PACK_EXTENSION };
			const fs::path packPath = fs::path{ m_Params.sTempFilepath } / sPackFile;

			// A type with no assets has no pack.
			if ( !fs::exists( packPath ) )
				continue;

			if ( !zip.addFile( std::string{ ZIP_FOLDER } + "/" + sPackFile, packPath.string() ) )
			{
				SCION_ERROR( "Failed to add {} to zip.", sPackFile );
				zip.close();
				return false;
			}
		}

		// The files are read when the zip is closed, so a failure here is a failed archive.
		if ( zip.close() != 0 )
		{
			SCION_ERROR( "Failed to write the zip [{}].", assetsDestination.string() );
			return false;
		}
	}

	return VerifyAssetsZip( assetsDestination );
}

bool AssetPackager::VerifyAssetsZip( const fs::path& zipPath )
{
	libzippp::ZipArchive zip{ zipPath.string() };
	if ( !zip.open( libzippp::ZipArchive::ReadOnly ) )
	{
		SCION_ERROR( "Failed to reopen the zip [{}] to check it.", zipPath.string() );
		return false;
	}

	bool bValid{ true };

	for ( const auto& entry : zip.getEntries() )
	{
		if ( entry.isDirectory() || fs::path{ entry.getName() }.extension() != PACK_EXTENSION )
			continue;

		std::unique_ptr<uint8_t[]> pBuffer{ static_cast<uint8_t*>( entry.readAsBinary() ) };
		if ( !pBuffer )
		{
			SCION_ERROR( "Failed to read [{}] back from the zip.", entry.getName() );
			bValid = false;
			continue;
		}

		PackDiagnostics diag;
		if ( !AssetPackFile::Parse( pBuffer.get(), static_cast<size_t>( entry.getSize() ), &diag ) )
		{
			SCION_ERROR( "The pack [{}] in the zip is not valid. {}", entry.getName(), diag.sError );
			bValid = false;
		}
	}

	zip.close();
	return bValid;
}
} // namespace Scion::Editor
