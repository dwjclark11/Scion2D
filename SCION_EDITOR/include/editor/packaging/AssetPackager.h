#pragma once
#include "ScionFilesystem/Utilities/AssetPackFile.h"
#include <rapidjson/document.h>

namespace Scion::Utilities
{
class ThreadPool;
}

namespace Scion::Editor
{
struct AssetPackagerParams
{
	std::string sTempFilepath{};
	std::string sDestinationPath{};
	std::string sProjectPath{};
};

class AssetPackager
{
  public:
	AssetPackager( const AssetPackagerParams& params, Scion::Utilities::ThreadPool& threadPool );
	~AssetPackager();

	/* Returns false if any asset could not be packed. The reason is logged. */
	bool PackageAssets( const rapidjson::Value& assets );

  private:
	struct AssetPackageStatus
	{
		std::string sError{};
		bool bSuccess{ false };
	};

	bool CreateAssetPacks( const rapidjson::Value& assets );
	bool CreateAssetsZip();
	/* Reads every pack back out of the zip and parses it, so a bad pack fails the build and not the game. */
	bool VerifyAssetsZip( const std::filesystem::path& zipPath );

	AssetPackageStatus WriteAssetPack( const rapidjson::Value& assets, const std::string& sAssetTypeName,
									   const std::string& sContentPath, Scion::Filesystem::EPackAssetType ePackType );

  private:
	Scion::Utilities::ThreadPool& m_ThreadPool;
	AssetPackagerParams m_Params;
};

} // namespace Scion::Editor
