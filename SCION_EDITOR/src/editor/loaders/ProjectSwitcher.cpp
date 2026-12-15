#include "editor/loaders/ProjectSwitcher.h"
#include "editor/loaders/ProjectLoader.h"
#include "editor/displays/IDisplay.h"
#include "editor/hub/RecentProjects.h"
#include "editor/scene/SceneManager.h"
#include "editor/utilities/EditorState.h"
#include "editor/utilities/EditorUtilities.h"

#include "Core/ECS/MainRegistry.h"
#include "Core/Resources/AssetManager.h"
#include "Core/CoreUtilities/CoreEngineData.h"
#include "Core/CoreUtilities/ProjectInfo.h"

#include "Logger/Logger.h"
#include "Logger/CrashLogger.h"
#include "ScionUtilities/HelperUtilities.h"

#include <rapidjson/document.h>

namespace Scion::Editor
{

namespace
{
ProjectSwitchResult Fail( const std::string& sError )
{
	SCION_ERROR( "Project switch failed: {}", sError );
	return ProjectSwitchResult{ .bSuccess = false, .sError = sError };
}
} // namespace

ProjectSwitchResult ProjectSwitcher::CreateProject( const std::string& sProjectName, const std::string& sLocation )
{
	if ( auto result = ValidateCreate( sProjectName, sLocation ); !result.bSuccess )
	{
		return result;
	}

	return Switch( [ & ]() { return ProjectLoader{}.CreateNewProject( sProjectName, sLocation ); },
				   "Failed to create the project." );
}

ProjectSwitchResult ProjectSwitcher::OpenProject( const std::string& sProjectFile )
{
	if ( auto result = ValidateOpen( sProjectFile ); !result.bSuccess )
	{
		return result;
	}

	return Switch( [ & ]() { return ProjectLoader{}.LoadProject( sProjectFile ); }, "Failed to load the project." );
}

ProjectSwitchResult ProjectSwitcher::ValidateCreate( const std::string& sProjectName,
													 const std::string& sLocation ) const
{
	if ( sProjectName.empty() )
	{
		return Fail( "The project name is empty." );
	}

	if ( sProjectName.find_first_of( "/\\:*?\"<>|" ) != std::string::npos )
	{
		return Fail( "The project name contains characters that are not allowed." );
	}

	if ( sLocation.empty() )
	{
		return Fail( "The project location is empty." );
	}

	const fs::path location{ sLocation };
	if ( IsReservedPathOrFile( location ) )
	{
		return Fail( "The location [" + sLocation + "] is reserved. Please choose a different location." );
	}

	std::error_code ec{};
	const fs::path gamePath{ location / sProjectName / "SCION_2D" };
	if ( fs::exists( gamePath, ec ) )
	{
		return Fail( "A project named [" + sProjectName + "] already exists at that location." );
	}

	if ( IsAnyDisplayBusy() )
	{
		return Fail( "The editor is busy. Wait for the current operation to finish." );
	}

	return ProjectSwitchResult{ .bSuccess = true };
}

ProjectSwitchResult ProjectSwitcher::ValidateOpen( const std::string& sProjectFile ) const
{
	if ( sProjectFile.empty() )
	{
		return Fail( "No project file was selected." );
	}

	const fs::path projectFile{ sProjectFile };
	std::error_code ec{};
	if ( !fs::is_regular_file( projectFile, ec ) )
	{
		return Fail( "File not found: " + sProjectFile );
	}

	if ( projectFile.extension().string() != std::string{ S2D_PRJ_FILE_EXT } )
	{
		return Fail( "The file is not a Scion2D project file (.s2dprj)." );
	}

	std::ifstream file{ sProjectFile };
	if ( !file.is_open() )
	{
		return Fail( "Failed to open the project file." );
	}

	std::stringstream ss;
	ss << file.rdbuf();
	const std::string sContents{ ss.str() };

	rapidjson::Document doc;
	doc.Parse( sContents.c_str() );
	if ( doc.HasParseError() || !doc.IsObject() )
	{
		return Fail( "The project file is not valid JSON." );
	}

	// The assets are stored inside of project_data
	if ( !doc.HasMember( "project_data" ) || !doc[ "project_data" ].IsObject() ||
		 !doc[ "project_data" ].HasMember( "assets" ) )
	{
		return Fail( "The project file is missing its project data." );
	}

	if ( IsAnyDisplayBusy() )
	{
		return Fail( "The editor is busy. Wait for the current operation to finish." );
	}

	return ProjectSwitchResult{ .bSuccess = true };
}

ProjectSwitchResult ProjectSwitcher::Switch( const std::function<bool()>& loadNewProject,
											 const std::string& sLoadError )
{
	auto& pProjectInfo = MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>();

	const bool bHadProject{ HasLoadedProject() };
	std::string sPreviousProjectFile{};
	if ( bHadProject )
	{
		sPreviousProjectFile = pProjectInfo->GetProjectFilePath()->string();

		// Stops anything that is running and releases pointers into the project
		NotifyClosing();

		// Save first so a failed save leaves the open project untouched
		std::string sSaveError{};
		if ( !SaveCurrentProject( sSaveError ) )
		{
			NotifyChanged();
			return Fail( sSaveError );
		}
	}

	ClearCurrentProject();

	if ( !loadNewProject() )
	{
		// Whatever was partially loaded is removed, then the previous project is brought back
		ClearCurrentProject();

		if ( !sPreviousProjectFile.empty() )
		{
			if ( ProjectLoader{}.LoadProject( sPreviousProjectFile ) )
			{
				ApplyProject( sPreviousProjectFile );
				return Fail( sLoadError + " The previous project was restored." );
			}

			ClearCurrentProject();
			return Fail( sLoadError + " The previous project could not be restored either." );
		}

		return Fail( sLoadError );
	}

	const auto optProjectFile = pProjectInfo->GetProjectFilePath();
	ApplyProject( optProjectFile ? optProjectFile->string() : std::string{} );

	SCION_LOG( "Switched to project [{}]", pProjectInfo->GetProjectName() );
	return ProjectSwitchResult{ .bSuccess = true };
}

bool ProjectSwitcher::IsAnyDisplayBusy() const
{
	auto& pDisplayHolder = MAIN_REGISTRY().GetContext<std::unique_ptr<DisplayHolder>>();
	return std::ranges::any_of( pDisplayHolder->displays, []( const auto& pDisplay ) { return pDisplay->IsBusy(); } );
}

bool ProjectSwitcher::HasLoadedProject() const
{
	auto& pProjectInfo = MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>();
	return pProjectInfo->GetProjectFilePath() && pProjectInfo->GetMainLuaScriptPath();
}

void ProjectSwitcher::NotifyClosing() const
{
	auto& pDisplayHolder = MAIN_REGISTRY().GetContext<std::unique_ptr<DisplayHolder>>();
	for ( const auto& pDisplay : pDisplayHolder->displays )
	{
		pDisplay->OnProjectClosing();
	}
}

void ProjectSwitcher::NotifyChanged() const
{
	auto& pDisplayHolder = MAIN_REGISTRY().GetContext<std::unique_ptr<DisplayHolder>>();
	for ( const auto& pDisplay : pDisplayHolder->displays )
	{
		pDisplay->OnProjectChanged();
	}
}

bool ProjectSwitcher::SaveCurrentProject( std::string& sError ) const
{
	auto& pProjectInfo = MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>();
	auto& pEditorState = MAIN_REGISTRY().GetContext<EditorStatePtr>();

	if ( !SCENE_MANAGER().SaveAllScenes() )
	{
		sError = "Failed to save the scenes of the current project. Nothing was closed.";
		return false;
	}

	if ( !ProjectLoader{}.SaveLoadedProject( *pProjectInfo ) )
	{
		sError = "Failed to save the current project. Nothing was closed.";
		return false;
	}

	if ( !pEditorState->Save( *pProjectInfo ) )
	{
		sError = "Failed to save the editor state of the current project. Nothing was closed.";
		return false;
	}

	return true;
}

void ProjectSwitcher::ClearCurrentProject() const
{
	auto& pProjectInfo = MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>();
	auto& pEditorState = MAIN_REGISTRY().GetContext<EditorStatePtr>();

	// Scenes first, they reference assets
	SCENE_MANAGER().ClearProject();
	ASSET_MANAGER().ClearAssets();

	// These objects are referenced by the displays, so they are reset in place
	pProjectInfo->Reset();
	CORE_GLOBALS().ResetProjectSettings();
	*pEditorState = EditorState{};
}

void ProjectSwitcher::ApplyProject( const std::string& sProjectFile ) const
{
	auto& pProjectInfo = MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>();
	SCION_CRASH_LOGGER().SetProjectPath( pProjectInfo->GetProjectPath().string() );

	if ( !sProjectFile.empty() )
	{
		RecentProjects recents{};
		recents.Load();
		recents.AddOrUpdate( sProjectFile );
	}

	NotifyChanged();
}

} // namespace Scion::Editor
