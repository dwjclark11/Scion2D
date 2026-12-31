#include "editor/scene/SceneManager.h"
#include "editor/scene/SceneObject.h"
#include "ScionUtilities/ScionUtilities.h"
#include "editor/tools/ToolManager.h"
#include "editor/tools/TileTool.h"
#include "editor/tools/gizmos/Gizmo.h"
#include "editor/commands/CommandManager.h"
#include "editor/loaders/ProjectLoader.h"

#include "Core/Events/EventDispatcher.h"
#include "Core/ECS/Components/AllComponents.h"
#include "Core/ECS/MainRegistry.h"
#include "Core/CoreUtilities/ProjectInfo.h"
#include "Core/CoreUtilities/CoreUtilities.h"
#include "Core/Scene/SceneAmbient.h"
#include <tuple>

#include "Logger/Logger.h"

using namespace Scion::Core::ECS;

namespace Scion::Editor
{
EditorSceneManager& EditorSceneManager::GetInstance()
{
	static EditorSceneManager instance{};
	return instance;
}

bool EditorSceneManager::AddScene( const std::string& sSceneName, Scion::Core::EMapType eType )
{
	if ( m_mapScenes.contains( sSceneName ) )
	{
		SCION_ERROR( "Failed to add new scene object - [{}] already exists.", sSceneName );
		return false;
	}

	auto [ itr, bSuccess ] =
		m_mapScenes.emplace( sSceneName, std::move( std::make_shared<SceneObject>( sSceneName, eType ) ) );
	return bSuccess;
}

bool EditorSceneManager::AddSceneObject( const std::string& sSceneName, const std::string& sSceneData )
{
	if ( m_mapScenes.contains( sSceneName ) )
	{
		SCION_ERROR( "Failed to add new scene object - [{}] already exists.", sSceneName );
		return false;
	}

	auto [ itr, bSuccess ] =
		m_mapScenes.emplace( sSceneName, std::move( std::make_shared<SceneObject>( sSceneName, sSceneData ) ) );

	return bSuccess;
}

bool EditorSceneManager::DeleteScene( const std::string& sSceneName )
{
	auto sceneItr = m_mapScenes.find( sSceneName );
	if ( sceneItr == m_mapScenes.end() )
	{
		SCION_ERROR( "Failed to delete scene [{}] - Does not exist in the scene manager.", sSceneName );
		return false;
	}

	// Check to see if the scene is loaded. We do not want to delete a loaded scene.
	if ( sceneItr->second->IsLoaded() )
	{
		SCION_ERROR( "Failed to delete scene [{}] - Loaded scenes cannot be delete. Please unload the scene if you "
					 "want to delete it.",
					 sSceneName );
		return false;
	}

	const std::string& sDataPath{ sceneItr->second->GetSceneDataPath() };
	fs::path dataPath{ sDataPath };

	if ( fs::exists( dataPath.parent_path() ) && fs::is_directory( dataPath.parent_path() ) )
	{
		if ( dataPath.parent_path().stem().string() == sSceneName )
		{
			std::error_code ec;
			if ( !fs::remove_all( dataPath.parent_path(), ec ) )
			{
				SCION_ERROR( "Failed to delete scene [{}] and remove files.", sSceneName, ec.message() );
				return false;
			}
		}
	}

	// Recheck if the path exists
	if ( fs::exists( dataPath.parent_path() ) )
	{
		SCION_ERROR( "Failed to delete scene [{}] and remove files.", sSceneName );
		return false;
	}

	if ( m_mapScenes.erase( sSceneName ) > 0 )
	{
		auto& pProjectInfo = MAIN_REGISTRY().GetContext<Scion::Core::ProjectInfoPtr>();
		SCION_ASSERT( pProjectInfo && "Project Info must exist!" );
		// Save entire project
		ProjectLoader pl{};
		if ( !pl.SaveLoadedProject( *pProjectInfo ) )
		{
			auto optProjectFilePath = pProjectInfo->GetProjectFilePath();
			SCION_ASSERT( optProjectFilePath && "Project file path not set correctly in project info." );
			SCION_ERROR( "Failed to save project [{}] at file [{}] after deleting scene. Please ensure the scene files "
						 "have been removed.",
						 pProjectInfo->GetProjectName(),
						 optProjectFilePath->string() );

			return false;
		}
	}

	return true;
}

ToolManager& EditorSceneManager::GetToolManager()
{
	if ( !m_pToolManager )
		m_pToolManager = std::make_unique<ToolManager>();

	SCION_ASSERT( m_pToolManager && "Tool manager must be valid" );

	return *m_pToolManager;
}

CommandManager& EditorSceneManager::GetCommandManager()
{
	if ( !m_pCommandManager )
		m_pCommandManager = std::make_unique<CommandManager>();

	SCION_ASSERT( m_pCommandManager && "Command manager must be valid" );

	return *m_pCommandManager;
}

Scion::Core::Events::EventDispatcher& EditorSceneManager::GetDispatcher()
{
	if ( !m_pSceneDispatcher )
		m_pSceneDispatcher = std::make_unique<Scion::Core::Events::EventDispatcher>();

	SCION_ASSERT( m_pSceneDispatcher && "Event Dispatcher must be valid" );

	return *m_pSceneDispatcher;
}

void EditorSceneManager::SetTileset( const std::string& sTileset )
{
	m_sCurrentTileset = sTileset;

	if ( !m_pToolManager )
		return;

	m_pToolManager->SetToolsCurrentTileset( sTileset );
}

SceneObject* EditorSceneManager::GetCurrentSceneObject()
{
	if ( auto pCurrentScene = dynamic_cast<SceneObject*>( GetCurrentScene() ) )
		return pCurrentScene;

	return nullptr;
}

bool EditorSceneManager::SaveAllScenes()
{
	bool bSuccess{ true };
	for ( const auto& [ sName, pScene ] : m_mapScenes )
	{
		if ( !pScene->SaveScene() )
		{
			SCION_ERROR( "Failed to save scene [{}]", sName );
			bSuccess = false;
		}
	}

	return bSuccess;
}

void EditorSceneManager::ClearProject()
{
	// Tools and commands hold pointers into the scenes. Release them before the scenes are destroyed.
	if ( m_pToolManager )
	{
		m_pToolManager->ClearProjectState();
	}

	if ( m_pCommandManager )
	{
		m_pCommandManager->Clear();
	}

	for ( auto& [ sName, pScene ] : m_mapScenes )
	{
		if ( !pScene )
			continue;

		if ( pScene->IsLoaded() )
		{
			pScene->UnloadScene( false );
		}

		if ( auto* pSceneObject = dynamic_cast<SceneObject*>( pScene.get() ) )
		{
			pSceneObject->ClearRuntimeScene();
		}
	}

	m_mapScenes.clear();
	m_sCurrentScene.clear();
	m_sCurrentTileset.clear();
}

bool EditorSceneManager::CheckTagName( const std::string& sTagName )
{
	if ( auto pScene = GetCurrentScene() )
	{
		auto pSceneObject = dynamic_cast<SceneObject*>( pScene );
		return pSceneObject->CheckTagName( sTagName );
	}

	return false;
}

void EditorSceneManager::UpdateScenes()
{
	if ( auto pCurrentScene = GetCurrentSceneObject() )
	{
		Scion::Core::UpdateDirtyEntities( pCurrentScene->GetRegistry() );
		Scion::Core::UpdateDirtyEntities( pCurrentScene->GetRuntimeRegistry() );
	}
}

std::string EditorSceneManager::GetSceneFilepath( const std::string& sSceneName )
{
	auto itr = m_mapScenes.find( sSceneName );
	return itr != m_mapScenes.end() ? itr->second->GetFilepath() : std::string{};
}

EditorSceneManager::EditorSceneManager()
	: Scion::Core::SceneManager()
	, m_pToolManager{ nullptr }
	, m_pCommandManager{ nullptr }
	, m_pSceneDispatcher{ nullptr }
{
}

EditorSceneManager::~EditorSceneManager() = default;

void EditorSceneManager::CreateSceneManagerLuaBind( sol::state& lua )
{
	auto& sceneManager = SCENE_MANAGER();

	// clang-format off
	lua.new_usertype<EditorSceneManager>(
		"SceneManager",
		sol::no_constructor,
		"changeScene",
		[ & ]( const std::string& sSceneName ) {
			auto pCurrentScene = sceneManager.GetCurrentSceneObject();
			if ( !pCurrentScene )
			{
				SCION_ERROR( "Failed to change to scene [{}] - Current scene is invalid.", sSceneName );
				return false;
			}

			auto* pRuntimeData = pCurrentScene->GetRuntimeData();
			SCION_ASSERT(pRuntimeData && "Runtime Data was not initialized.");
			if ( pRuntimeData->sSceneName == sSceneName )
			{
				SCION_ERROR( "Failed to load scene [{}] - Scene has already been loaded.", sSceneName );
				return false;
			}

			auto pScene = sceneManager.GetScene( sSceneName );
			if ( !pScene )
			{
				SCION_ERROR( "Failed to change to scene [{}] - Scene [{}] is invalid.", sSceneName, sSceneName );
				return false;
			}

			if ( !pScene->IsLoaded() )
			{
				pScene->LoadScene();
			}

			auto pSceneObject = dynamic_cast<SceneObject*>( pScene );
			if ( pSceneObject && pSceneObject->IsTilemapUpgradePending() )
			{
				SCION_ERROR( "Failed to change to scene [{}] - Its old tilemap has tile colliders that need a choice. "
							 "Open the scene once in the editor to upgrade it.",
							 sSceneName );
				pSceneObject->CancelLegacyTilemapUpgrade();
				return false;
			}

			SCION_ASSERT( pSceneObject && "Scene Must be a valid Scene Object If run in the editor!" );
			if ( !pSceneObject )
			{
				SCION_ERROR( "Failed to load scene [{}] - Scene is not a valid SceneObject.", sSceneName );
				return false;
			}

			pCurrentScene->CopySceneToRuntime( *pSceneObject );
			return true;
		},
		"getCanvas", // Returns the canvas of the current scene or an empty canvas object.
		[ & ] {
			if ( auto pCurrentScene = sceneManager.GetCurrentSceneObject() )
			{
				auto* pRuntimeData = pCurrentScene->GetRuntimeData();
				return pRuntimeData ? pRuntimeData->canvas : Scion::Core::Canvas{};
			}

			return Scion::Core::Canvas{};
		},
		"getDefaultMusic",
		[ & ] {
			if ( auto pCurrentScene = sceneManager.GetCurrentSceneObject() )
			{
				auto* pRuntimeData = pCurrentScene->GetRuntimeData();
				return pRuntimeData ? pRuntimeData->sDefaultMusic : "";
			}

			return std::string{  };
		},
		"getCurrentSceneName", [ & ]
		{
			if (auto pCurrentScene = sceneManager.GetCurrentSceneObject())
			{
				auto* pRuntimeData = pCurrentScene->GetRuntimeData();
				return pRuntimeData ? pRuntimeData->sSceneName : "";
			}

			return std::string{ };
		},
		"getAmbient", // Returns r, g, b of the current scene ambient light.
		[ & ]
		{
			if ( auto pCurrentScene = sceneManager.GetCurrentSceneObject() )
			{
				if ( auto* pRuntimeData = pCurrentScene->GetRuntimeData() )
				{
					return std::make_tuple( pRuntimeData->ambient.r, pRuntimeData->ambient.g, pRuntimeData->ambient.b );
				}
			}

			return std::make_tuple( 1.f, 1.f, 1.f );
		},
		"setAmbient", // Channels are clamped to 0 to 16.
		[ & ]( float r, float g, float b )
		{
			if ( auto pCurrentScene = sceneManager.GetCurrentSceneObject() )
			{
				if ( auto* pRuntimeData = pCurrentScene->GetRuntimeData() )
				{
					pRuntimeData->ambient = Scion::Core::SceneAmbient::Clamp( glm::vec3{ r, g, b } );
				}
			}
		}
	);
	// clang-format on
}

} // namespace Scion::Editor
