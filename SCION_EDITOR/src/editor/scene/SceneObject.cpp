#include "editor/scene/SceneObject.h"

#include "Core/ECS/Components/AllComponents.h"
#include "Core/ECS/MetaUtilities.h"
#include "Core/ECS/MainRegistry.h"
#include "Core/Loaders/TilemapLoader.h"
#include "Core/Events/EventDispatcher.h"

#include "Core/CoreUtilities/ProjectInfo.h"
#include "Core/CoreUtilities/CoreEngineData.h"
#include "Rendering/Core/Camera2D.h"

#include "editor/events/EditorEventTypes.h"
#include "editor/commands/CommandManager.h"

#include "ScionUtilities/ScionUtilities.h"
#include "ScionFilesystem/Serializers/JSONSerializer.h"
#include "ScionFilesystem/Serializers/LuaSerializer.h"

#include "editor/scene/SceneManager.h"

#include <rapidjson/document.h>
#include <rapidjson/error/en.h>

namespace fs = std::filesystem;

using namespace Scion::Filesystem;
using namespace Scion::Core;
using namespace Scion::Core::ECS;
using namespace Scion::Core::Loaders;
using namespace entt::literals;

namespace Scion::Editor
{

SceneObject::SceneObject( const std::string& sceneName, Scion::Core::EMapType eType )
	: Scene( sceneName, eType )
	, m_RuntimeRegistry{}
	, m_pRuntimeData{ nullptr }
{
	ADD_EVENT_HANDLER( Scion::Editor::Events::NameChangeEvent, &SceneObject::OnEntityNameChanges, *this );
}

SceneObject::SceneObject( const std::string& sceneName, const std::string& sceneData )
	: m_RuntimeRegistry{}
{
	m_sSceneName = sceneName;
	m_sSceneDataPath = sceneData;

	// We need to load the scene data from the json file!
	if ( !LoadSceneData() )
	{
		SCION_ERROR( "Failed to load scene data" );
		return;
	}

	// Verify that the tilemap and objectmap files exist.
	if ( !fs::exists( fs::path{ m_sTilemapPath } ) )
	{
		SCION_WARN( "Tilemap file [{}] does not exist.", m_sTilemapPath );
	}

	if ( !fs::exists( fs::path{ m_sObjectPath } ) )
	{
		SCION_WARN( "Object file [{}] does not exist.", m_sObjectPath );
	}

	ADD_EVENT_HANDLER( Scion::Editor::Events::NameChangeEvent, &SceneObject::OnEntityNameChanges, *this );
}

SceneObject::~SceneObject()
{
	EVENT_DISPATCHER().RemoveHandler<Scion::Editor::Events::NameChangeEvent, &SceneObject::OnEntityNameChanges>(
		*this );
}

void SceneObject::CopySceneToRuntime()
{
	if ( !m_pRuntimeData )
	{
		m_pRuntimeData = std::make_unique<SceneRuntimeData>();
	}

	// Setup runtime data
	m_pRuntimeData->canvas = m_Canvas;
	m_pRuntimeData->sDefaultMusic = m_sDefaultMusic;
	m_pRuntimeData->sSceneName = m_sSceneName;

	auto& registryToCopy = m_Registry.GetRegistry();

	for ( auto entityToCopy : registryToCopy.view<entt::entity>( entt::exclude<ScriptComponent, UneditableComponent> ) )
	{
		entt::entity newEntity = m_RuntimeRegistry.CreateEntity();

		// Copy the components of the entity to the new entity
		for ( auto&& [ id, storage ] : registryToCopy.storage() )
		{
			if ( !storage.contains( entityToCopy ) )
				continue;

			Scion::Core::Utils::InvokeMetaFunction(
				id, "copy_component"_hs, Entity{ &m_Registry, entityToCopy }, Entity{ &m_RuntimeRegistry, newEntity } );
		}
	}

	if ( m_bUsePlayerStart )
	{
		m_PlayerStart.CreatePlayer( m_RuntimeRegistry );
	}
}

void SceneObject::CopySceneToRuntime( SceneObject& sceneToCopy )
{
	if ( !m_pRuntimeData )
	{
		m_pRuntimeData = std::make_unique<SceneRuntimeData>();
	}

	// Setup runtime data
	m_pRuntimeData->canvas = sceneToCopy.GetCanvas();
	m_pRuntimeData->sDefaultMusic = sceneToCopy.GetDefaultMusicName();
	m_pRuntimeData->sSceneName = sceneToCopy.GetName();

	auto& registry = sceneToCopy.GetRegistry();
	auto& registryToCopy = registry.GetRegistry();

	m_RuntimeRegistry.DestroyEntities<PersistentComponent, UIComponent>();

	for ( auto entityToCopy : registryToCopy.view<entt::entity>( entt::exclude<UneditableComponent> ) )
	{
		entt::entity newEntity = m_RuntimeRegistry.CreateEntity();

		// Copy the components of the entity to the new entity
		for ( auto&& [ id, storage ] : registryToCopy.storage() )
		{
			if ( !storage.contains( entityToCopy ) )
				continue;

			Scion::Core::Utils::InvokeMetaFunction(
				id, "copy_component"_hs, Entity{ &registry, entityToCopy }, Entity{ &m_RuntimeRegistry, newEntity } );
		}
	}

	// We want to copy the player start from the new scene.
	if ( sceneToCopy.IsPlayerStartEnabled() )
	{
		sceneToCopy.CopyPlayerStartToRuntimeRegistry( m_RuntimeRegistry );
	}

	auto& pPhysicsWorld = m_RuntimeRegistry.GetContext<Scion::Physics::PhysicsWorld>();

	auto physicsEntities =
		m_RuntimeRegistry.GetRegistry().view<PhysicsComponent>( /*entt::exclude<PersistentComponent> */ );

	auto& pCamera = m_RuntimeRegistry.GetContext<std::unique_ptr<Scion::Rendering::Camera2D>>();

	for ( auto entity : physicsEntities )
	{
		Entity ent{ &m_RuntimeRegistry, entity };

		const bool bBoxCollider{ ent.HasComponent<BoxColliderComponent>() };
		const bool bCircleCollider{ ent.HasComponent<CircleColliderComponent>() };

		if ( !bBoxCollider && !bCircleCollider )
		{
			SCION_ERROR( "Entity must have a box or circle collider component to initialize physics on it." );
			continue;
		}

		auto& physics = ent.GetComponent<PhysicsComponent>();
		auto& physicsAttributes = physics.GetChangableAttributes();

		if ( bBoxCollider )
		{
			const auto& boxCollider = ent.GetComponent<BoxColliderComponent>();
			physicsAttributes.boxSize = glm::vec2{ boxCollider.width, boxCollider.height };
			physicsAttributes.offset = boxCollider.offset;
		}
		else
		{
			const auto& circleCollider = ent.GetComponent<CircleColliderComponent>();
			physicsAttributes.radius = circleCollider.radius;
			physicsAttributes.offset = circleCollider.offset;
		}

		const auto& transform = ent.GetComponent<TransformComponent>();
		physicsAttributes.position = transform.position;
		physicsAttributes.scale = transform.scale;
		physicsAttributes.objectData.entityID = static_cast<std::int32_t>( entity );

		physics.Init( pPhysicsWorld, pCamera->GetWidth(), pCamera->GetHeight() );

		if ( physics.UseFilters() )
		{
			physics.SetFilterCategory();
			physics.SetFilterMask();
			physics.SetGroupIndex();
		}
	}
}

void SceneObject::CopyPlayerStartToRuntimeRegistry( Scion::Core::ECS::Registry& runtimeRegistry )
{
	if ( !m_bUsePlayerStart )
	{
		SCION_ERROR( "Failed to copy player to runtime. Not enabled." );
		return;
	}

	m_PlayerStart.CreatePlayer( runtimeRegistry );
}

void SceneObject::ClearRuntimeScene()
{
	m_RuntimeRegistry.ClearRegistry();
	m_pRuntimeData.reset();
}

void SceneObject::AddNewLayer()
{
	bool bCheckLayer{ true };
	size_t currentLayer{ 0 };
	while ( bCheckLayer )
	{
		auto hasLayerItr = std::ranges::find_if( m_LayerParams, [ & ]( const auto& layerParam ) {
			return layerParam.sLayerName == fmt::format( "NewLayer_{}", currentLayer );
		} );

		if ( hasLayerItr != m_LayerParams.end() )
		{
			++currentLayer;
		}
		else
		{
			bCheckLayer = false;
		}
	}

	const Scion::Utilities::SpriteLayerParams spriteLayerParams{
		.sLayerName = fmt::format( "NewLayer_{}", currentLayer ), .layer = static_cast<int>( m_LayerParams.size() ) };

	m_LayerParams.emplace_back( spriteLayerParams );

	auto addTileLayerCmd =
		UndoableCommands{ AddTileLayerCmd{ .pSceneObject = this, .spriteLayerParams = spriteLayerParams } };

	COMMAND_MANAGER().Execute( addTileLayerCmd );
}

bool SceneObject::DeleteLayer( int layer )
{
	SCION_ASSERT( !m_LayerParams.empty() && "Layer params should not be empty." );
	SCION_ASSERT( m_LayerParams.size() > layer && "Layer is outside of the range." );

	auto copySpriteLayer = m_LayerParams[ layer ];

	m_LayerParams.erase( m_LayerParams.begin() + layer );

	// Drop all layers above removed layer down by 1
	for ( auto& spriteLayer : m_LayerParams )
	{
		if ( spriteLayer.layer > layer )
		{
			spriteLayer.layer -= 1;
		}
	}

	std::vector<Tile> removedTiles{};
	auto view = m_Registry.GetRegistry().view<TileComponent, SpriteComponent>();
	for ( auto entity : view )
	{
		Entity ent{ &m_Registry, entity };
		auto& sprite = ent.GetComponent<SpriteComponent>();
		if ( sprite.layer == layer )
		{
			Tile removedTile{};
			removedTile.transform = ent.GetComponent<TransformComponent>();
			removedTile.sprite = ent.GetComponent<SpriteComponent>();

			if ( auto* boxCollider = ent.TryGetComponent<BoxColliderComponent>() )
			{
				removedTile.bCollider = true;
				removedTile.boxCollider = *boxCollider;
			}

			if ( auto* circleCollider = ent.TryGetComponent<CircleColliderComponent>() )
			{
				removedTile.bCircle = true;
				removedTile.circleCollider = *circleCollider;
			}

			if ( auto* animation = ent.TryGetComponent<AnimationComponent>() )
			{
				removedTile.bAnimation = true;
				removedTile.animation = *animation;
			}

			if ( auto* physics = ent.TryGetComponent<PhysicsComponent>() )
			{
				removedTile.bPhysics = true;
				removedTile.physics = *physics;
			}

			ent.Destroy();
			removedTiles.push_back( removedTile );
		}
		else if ( sprite.layer > layer ) // Drop the layer down if greater.
		{
			sprite.layer -= 1;
		}
	}

	auto removeTileLayerCmd = UndoableCommands{ RemoveTileLayerCmd{
		.pSceneObject = this, .tilesRemoved = removedTiles, .spriteLayerParams = copySpriteLayer } };

	COMMAND_MANAGER().Execute( removeTileLayerCmd );

	return true;
}

bool SceneObject::AddGameObject()
{
	Entity newObject{ &m_Registry, "", "" };
	newObject.AddComponent<TransformComponent>();
	std::string sTag{ "GameObject" };

	auto objItr = m_mapTagToEntity.find( sTag );
	if ( objItr != m_mapTagToEntity.end() )
	{
		size_t objIndex{ 1 };
		sTag = "GameObject1";
		objItr = m_mapTagToEntity.find( sTag );
		while ( objItr != m_mapTagToEntity.end() )
		{
			++objIndex;
			sTag = fmt::format( "GameObject{}", objIndex );
			objItr = m_mapTagToEntity.find( sTag );
		}
	}

	newObject.ChangeName( sTag );
	m_mapTagToEntity.emplace( sTag, newObject.GetHandle() );

	return true;
}

bool SceneObject::AddGameObjectByTag( const std::string& sTag, entt::entity entity )
{
	SCION_ASSERT( entity != entt::null && "The entity passed in must be valid." );

	if ( m_mapTagToEntity.contains( sTag ) )
	{
		SCION_ERROR( "Failed to add entity with tag [{}] - Already Exists!", sTag );
		return false;
	}

	m_mapTagToEntity.emplace( sTag, entity );

	return true;
}

bool SceneObject::DuplicateGameObject( entt::entity entity )
{
	auto objItr = m_mapTagToEntity.begin();
	for ( ; objItr != m_mapTagToEntity.end(); ++objItr )
	{
		if ( objItr->second == entity )
			break;
	}

	if ( objItr == m_mapTagToEntity.end() )
	{
		SCION_ERROR( "Failed to duplicate game object with id [{}]. Does not exist or was not mapped correctly.",
					 static_cast<uint32_t>( entity ) );
		return false;
	}

	auto newestEntity = RelationshipUtils::DuplicateRecursive( m_Registry.GetRegistry(), entity );

	auto checkTagName = [ & ]( entt::entity entity, Registry* reg ) {
		Entity ent{ reg, entity };
		const std::string& sTag{ ent.GetName() };
		if ( m_mapTagToEntity.contains( sTag ) )
		{
			size_t tagNum{ 1 };
			while ( m_mapTagToEntity.contains( fmt::format( "{}_{}", sTag, tagNum ) ) )
			{
				++tagNum;
			}

			ent.ChangeName( fmt::format( "{}_{}", sTag, tagNum ) );
		}

		m_mapTagToEntity.emplace( ent.GetName(), entity );
	};

	RelationshipUtils::ApplyFunctionToHierarchy( m_Registry.GetRegistry(), newestEntity, checkTagName, &m_Registry );

	return true;
}

bool SceneObject::DeleteGameObjectByTag( const std::string& sTag )
{
	auto objItr = m_mapTagToEntity.find( sTag );
	if ( objItr == m_mapTagToEntity.end() )
	{
		SCION_ERROR( "Failed to delete game object with tag [{}]. Does not exist or was not mapped correctly.", sTag );
		return false;
	}

	std::vector<std::string> removedEntities;
	Entity ent{ &m_Registry, objItr->second };

	RelationshipUtils::RemoveAndDelete( ent, removedEntities );

	for ( const auto& sEntityTag : removedEntities )
	{
		m_mapTagToEntity.erase( sEntityTag );
		m_FolderManager.OnEntityDeleted( sEntityTag );
	}

	return true;
}

bool SceneObject::DeleteGameObjectById( entt::entity entity )
{
	auto objItr = m_mapTagToEntity.begin();
	for ( ; objItr != m_mapTagToEntity.end(); ++objItr )
	{
		if ( objItr->second == entity )
			break;
	}

	if ( objItr == m_mapTagToEntity.end() )
	{
		SCION_ERROR( "Failed to delete game object with id [{}]. Does not exist or was not mapped correctly.",
					 static_cast<uint32_t>( entity ) );
		return false;
	}

	std::vector<std::string> removedEntities;
	Entity ent{ &m_Registry, objItr->second };

	RelationshipUtils::RemoveAndDelete( ent, removedEntities );

	for ( const auto& sTag : removedEntities )
	{
		m_mapTagToEntity.erase( sTag );
		m_FolderManager.OnEntityDeleted( sTag );
	}

	return true;
}

bool SceneObject::LoadScene()
{
	bool bSceneLoaded = Scene::LoadScene();

	// Map the entities
	auto view = m_Registry.GetRegistry().view<entt::entity>( entt::exclude<TileComponent> );
	for ( auto entity : view )
	{
		Entity ent{ &m_Registry, entity };
		AddGameObjectByTag( ent.GetName(), entity );
	}

	return bSceneLoaded;
}

bool SceneObject::UnloadScene( bool bSaveScene )
{
	bool bSuccess = Scene::UnloadScene( bSaveScene );
	m_mapTagToEntity.clear();
	return bSuccess;
}

SceneExportFiles SceneObject::ExportSceneToLua( const std::string& sSceneName, const std::string& sExportPath,
												Scion::Core::ECS::Registry& registry )
{
	// Get the scene data and load the scene into a separate registry
	if ( !fs::exists( m_sSceneDataPath ) )
	{
		SCION_ERROR( "Failed to export scene. Scene data does not exist." );
		return {};
	}

	std::ifstream sceneDataFile;
	sceneDataFile.open( m_sSceneDataPath );

	if ( !sceneDataFile.is_open() )
	{
		SCION_ERROR( "Failed to open scene data file. [{}]", m_sSceneDataPath );
		return {};
	}

	if ( sceneDataFile.peek() == std::ifstream::traits_type::eof() )
	{
		return {};
	}

	std::stringstream ss;
	ss << sceneDataFile.rdbuf();
	std::string contents = ss.str();

	rapidjson::StringStream jsonStr{ contents.c_str() };

	rapidjson::Document doc;
	doc.ParseStream( jsonStr );

	if ( doc.HasParseError() || !doc.IsObject() )
	{
		SCION_ERROR( "Failed to export scene data. File: [{}] is not valid json. - {} - {}",
					 m_sSceneDataPath,
					 rapidjson::GetParseError_En( doc.GetParseError() ),
					 doc.GetErrorOffset() );

		return {};
	}

	SCION_ASSERT( doc.HasMember( "scene_data" ) && "scene_data member is necessary." );

	const rapidjson::Value& sceneData = doc[ "scene_data" ];

	auto& pProjectInfo = MAIN_REGISTRY().GetContext<ProjectInfoPtr>();
	auto optScenesPath = pProjectInfo->TryGetFolderPath( EProjectFolderType::Scenes );

	SCION_ASSERT( optScenesPath && "Scenes folder must exist." );

	if ( m_sTilemapPath.empty() )
	{
		m_sTilemapPath = fs::path{ *optScenesPath / sceneData[ "tilemapPath" ].GetString() }.string();
	}

	if ( m_sObjectPath.empty() )
	{
		m_sObjectPath = fs::path{ *optScenesPath / sceneData[ "objectmapPath" ].GetString() }.string();
	}

	if ( sceneData.HasMember( "canvas" ) )
	{
		const rapidjson::Value& canvas = sceneData[ "canvas" ];
		m_Canvas.width = canvas[ "width" ].GetInt();
		m_Canvas.height = canvas[ "height" ].GetInt();
		m_Canvas.tileWidth = canvas[ "tileWidth" ].GetInt();
		m_Canvas.tileHeight = canvas[ "tileHeight" ].GetInt();
	}

	if ( sceneData.HasMember( "mapType" ) )
	{
		std::string sMapType = sceneData[ "mapType" ].GetString();
		if ( sMapType == "grid" )
		{
			m_eMapType = Scion::Core::EMapType::Grid;
		}
		else if ( sMapType == "iso" )
		{
			m_eMapType = Scion::Core::EMapType::IsoGrid;
		}
	}

	auto pTilemapLoader = std::make_unique<TilemapLoader>();
	if ( !pTilemapLoader->LoadTilemap( registry, m_sTilemapPath, true ) )
	{
		SCION_ERROR( "Failed to load tilemap [{}]", m_sTilemapPath );
		return {};
	}

	if ( !pTilemapLoader->LoadGameObjects( registry, m_sObjectPath, true ) )
	{
		SCION_ERROR( "Failed to load game object map [{}]", m_sObjectPath );
		return {};
	}

	if ( IsPlayerStartEnabled() )
	{
		CopyPlayerStartToRuntimeRegistry( registry );
	}

	fs::path exportPath{ sExportPath };
	if ( !fs::exists( exportPath ) )
	{
		SCION_ERROR( "Failed to export scene [{}] to lua. Export path [{}] does not exist.", sSceneName, sExportPath );
		return {};
	}

	fs::path tilemapLua{ exportPath };
	tilemapLua /= sSceneName + "_tilemap.lua";

	if ( !pTilemapLoader->SaveTilemap( registry, tilemapLua.string(), false ) )
	{
		SCION_ERROR( "Failed to export scene [{}] to lua.", sSceneName );
		return {};
	}

	fs::path objectLua{ exportPath };
	objectLua /= sSceneName + "_objects.lua";

	if ( !pTilemapLoader->SaveGameObjects( registry, objectLua.string(), false ) )
	{
		SCION_ERROR( "Failed to export scene [{}] to lua.", sSceneName );
		return {};
	}

	// Export Scene Data
	std::unique_ptr<Scion::Filesystem::LuaSerializer> pSerializer{ nullptr };

	fs::path sceneDataPath{ exportPath };
	sceneDataPath /= sSceneName + "_data.lua";

	try
	{
		pSerializer = std::make_unique<LuaSerializer>( sceneDataPath.string() );
	}
	catch ( const std::exception& ex )
	{
		SCION_ERROR( "Failed to save tilemap [{}] - [{}]", sceneDataPath.string(), ex.what() );
		return {};
	}

	if ( m_sDefaultMusic.empty() && sceneData.HasMember( "defaultMusic" ) )
	{
		m_sDefaultMusic = sceneData[ "defaultMusic" ].GetString();
	}

	pSerializer->StartNewTable( sSceneName + "_data" )
		.AddKeyValuePair( "default_music", m_sDefaultMusic, true, false, false, true )
		.AddKeyValuePair( "scene_name", m_sSceneName, true, false, false, true )
		.StartNewTable( "canvas" )
		.AddKeyValuePair( "width", m_Canvas.width )
		.AddKeyValuePair( "height", m_Canvas.height )
		.AddKeyValuePair( "tileWidth", m_Canvas.tileWidth )
		.AddKeyValuePair( "tileHeight", m_Canvas.tileHeight, true, true )
		.EndTable()	 // canvas
		.EndTable(); // _data
	pSerializer->FinishStream();

	return { tilemapLua.string(), objectLua.string(), sceneDataPath.string() };
}

bool SceneObject::CheckTagName( const std::string& sTagName )
{
	return m_mapTagToEntity.contains( sTagName );
}

const entt::entity* SceneObject::GetHandleByTag( const std::string& tag ) const
{
	auto it = m_mapTagToEntity.find( tag );
	return it != m_mapTagToEntity.end() ? &( it->second ) : nullptr;
}

bool SceneObject::LoadSceneData()
{
	std::error_code ec;
	if ( !fs::exists( m_sSceneDataPath, ec ) )
	{
		SCION_ERROR( "Failed to load scene data. Error: {}", ec.message() );
		return false;
	}

	std::ifstream sceneDataFile;
	sceneDataFile.open( m_sSceneDataPath );

	if ( !sceneDataFile.is_open() )
	{
		SCION_ERROR( "Failed to open tilemap file [{}]", m_sSceneDataPath );
		return false;
	}

	// The sceneData file could be empty if just created
	if ( sceneDataFile.peek() == std::ifstream::traits_type::eof() )
	{
		// If the sceneData is an empty file, return true. must not have made any changes yet.
		return true;
	}

	std::stringstream ss;
	ss << sceneDataFile.rdbuf();
	std::string contents = ss.str();
	rapidjson::StringStream jsonStr{ contents.c_str() };

	rapidjson::Document doc;
	doc.ParseStream( jsonStr );

	if ( doc.HasParseError() || !doc.IsObject() )
	{
		SCION_ERROR( "Failed to load tilemap: File: [{}] is not valid JSON. - {} - {}",
					 m_sSceneDataPath,
					 rapidjson::GetParseError_En( doc.GetParseError() ),
					 doc.GetErrorOffset() );
		return false;
	}

	SCION_ASSERT( doc.HasMember( "scene_data" ) && "scene_data member is necessary." );

	const rapidjson::Value& sceneData = doc[ "scene_data" ];

	auto& pProjectInfo = MAIN_REGISTRY().GetContext<ProjectInfoPtr>();
	auto optScenesPath = pProjectInfo->TryGetFolderPath( EProjectFolderType::Scenes );
	SCION_ASSERT( optScenesPath && "Scenes folder path must exist." );

	if ( m_sTilemapPath.empty() )
	{
		const std::string sRelativeTilemap = sceneData[ "tilemapPath" ].GetString();
		fs::path tilemapPath = *optScenesPath / sRelativeTilemap;
		if ( !fs::exists( tilemapPath ) )
		{
			SCION_ERROR( "Failed to set tilemap path: [{}] does not exist.", tilemapPath.string() );
			return false;
		}

		m_sTilemapPath = tilemapPath.string();
	}

	if ( m_sObjectPath.empty() )
	{
		const std::string sRelativeObjectPath = sceneData[ "objectmapPath" ].GetString();
		fs::path objectPath = *optScenesPath / sRelativeObjectPath;
		if ( !fs::exists( objectPath ) )
		{
			SCION_ERROR( "Failed to set tilemap path: [{}] does not exist.", objectPath.string() );
			return false;
		}
		m_sObjectPath = objectPath.string();
	}

	if ( sceneData.HasMember( "canvas" ) )
	{
		const rapidjson::Value& canvas = sceneData[ "canvas" ];

		m_Canvas.width = canvas[ "width" ].GetInt();
		m_Canvas.height = canvas[ "height" ].GetInt();
		m_Canvas.tileWidth = canvas[ "tileWidth" ].GetInt();
		m_Canvas.tileHeight = canvas[ "tileHeight" ].GetInt();
	}

	if ( sceneData.HasMember( "mapType" ) )
	{
		std::string sMapType = sceneData[ "mapType" ].GetString();
		if ( sMapType == "grid" )
		{
			m_eMapType = Scion::Core::EMapType::Grid;
		}
		else if ( sMapType == "iso" )
		{
			m_eMapType = Scion::Core::EMapType::IsoGrid;
			SetCanvasOffset();
		}
	}

	if ( sceneData.HasMember( "playerStart" ) )
	{
		const rapidjson::Value& playerStart = sceneData[ "playerStart" ];
		if ( playerStart.HasMember( "enabled" ) )
		{
			m_bUsePlayerStart = playerStart[ "enabled" ].GetBool();
		}
		else
		{
			m_bUsePlayerStart = false;
		}

		std::string sPlayerStartPrefab = sceneData[ "playerStart" ][ "character" ].GetString();
		if ( sPlayerStartPrefab != "default" )
		{
			m_PlayerStart.Load( sPlayerStartPrefab );
		}

		if ( m_bUsePlayerStart && !m_PlayerStart.IsPlayerStartCreated() )
		{
			m_PlayerStart.LoadVisualEntity();
		}

		// Do not set the position if we are not using the player start.
		if ( m_bUsePlayerStart )
		{
			m_PlayerStart.SetPosition( glm::vec2{ sceneData[ "playerStart" ][ "position" ][ "x" ].GetFloat(),
												  sceneData[ "playerStart" ][ "position" ][ "y" ].GetFloat() } );
		}
	}

	if ( sceneData.HasMember( "defaultMusic" ) )
	{
		m_sDefaultMusic = sceneData[ "defaultMusic" ].GetString();
	}

	SCION_ASSERT( sceneData.HasMember( "sprite_layers" ) && "Sprite layers must be a part of scene data" );
	const rapidjson::Value& spriteLayers = sceneData[ "sprite_layers" ];
	for ( const auto& layer : spriteLayers.GetArray() )
	{
		std::string sLayerName = layer[ "layerName" ].GetString();
		bool bVisible = layer[ "bVisible" ].GetBool();

		AddLayer( sLayerName, bVisible );
	}

	if ( sceneData.HasMember( "sceneFolders" ) )
	{
		m_FolderManager.LoadFromJSON( sceneData[ "sceneFolders" ] );
	}

	return true;
}

bool SceneObject::SaveSceneData( bool bOverride )
{
	/*
	 * Scenes that have not been loaded do not need to be re-saved. They would have been
	 * saved when unloading the scene previously. Only save loaded scenes.
	 */
	if ( !m_bSceneLoaded && !bOverride )
	{
		return true;
	}

	// Check to see if the scene data exists
	fs::path tilemapPath{ m_sSceneDataPath };
	if ( !fs::exists( tilemapPath ) )
	{
		SCION_ERROR( "Failed to save scene data - Filepath does not exist [{}]", m_sSceneDataPath );
		return false;
	}

	std::unique_ptr<JSONSerializer> pSerializer{ nullptr };

	try
	{
		pSerializer = std::make_unique<JSONSerializer>( m_sSceneDataPath );
	}
	catch ( const std::exception& ex )
	{
		SCION_ERROR( "Failed to save scene data [{}] - [{}]", m_sSceneDataPath, ex.what() );
		return false;
	}

	pSerializer->StartDocument();
	pSerializer->StartNewObject( "scene_data" );

	std::string sTilemapPath = m_sTilemapPath.substr( m_sTilemapPath.find( m_sSceneName ) );
	std::string sObjectPath = m_sObjectPath.substr( m_sObjectPath.find( m_sSceneName ) );

	glm::vec2 playerStartPosition = m_bUsePlayerStart ? m_PlayerStart.GetPosition() : glm::vec2{ 0.f };

	pSerializer->AddKeyValuePair( "name", m_sSceneName )
		.AddKeyValuePair( "tilemapPath", sTilemapPath )
		.AddKeyValuePair( "objectmapPath", sObjectPath )
		.AddKeyValuePair( "defaultMusic", m_sDefaultMusic )
		.StartNewObject( "canvas" )
		.AddKeyValuePair( "width", m_Canvas.width )
		.AddKeyValuePair( "height", m_Canvas.height )
		.AddKeyValuePair( "tileWidth", m_Canvas.tileWidth )
		.AddKeyValuePair( "tileHeight", m_Canvas.tileHeight )
		.EndObject(); // Canvas

	pSerializer
		->AddKeyValuePair(
			"mapType", ( m_eMapType == Scion::Core::EMapType::Grid ? std::string{ "grid" } : std::string{ "iso" } ) )
		.StartNewObject( "playerStart" )
		.AddKeyValuePair( "enabled", m_bUsePlayerStart )
		.AddKeyValuePair( "character", m_bUsePlayerStart ? m_PlayerStart.GetCharacterName() : std::string{ "default" } )
		.StartNewObject( "position" )
		.AddKeyValuePair( "x", playerStartPosition.x )
		.AddKeyValuePair( "y", playerStartPosition.y )
		.EndObject() // Player start position
		.EndObject() // Player Start
		.StartNewArray( "sprite_layers" );

	for ( const auto& layer : m_LayerParams )
	{
		pSerializer->StartNewObject()
			.AddKeyValuePair( "layerName", layer.sLayerName )
			.AddKeyValuePair( "bVisible", layer.bVisible )
			.EndObject();
	}

	pSerializer->EndArray(); // Sprite Layers

	m_FolderManager.SaveToJSON( *pSerializer );

	pSerializer->EndObject(); // Scene data

	bool bSuccess{ true };
	if ( !pSerializer->EndDocument() )
	{
		bSuccess = false;
	}

	// Try to Save the tilemap
	auto pTilemapLoader = std::make_unique<TilemapLoader>();
	if ( !pTilemapLoader->SaveTilemap( m_Registry, m_sTilemapPath, true ) )
	{
		bSuccess = false;
	}

	// Try to Save scene game objects
	if ( !pTilemapLoader->SaveGameObjects( m_Registry, m_sObjectPath, true ) )
	{
		bSuccess = false;
	}

	return bSuccess;
}

void SceneObject::OnEntityNameChanges( Scion::Editor::Events::NameChangeEvent& nameChange )
{
	if ( nameChange.sNewName.empty() || nameChange.sOldName.empty() || !nameChange.pEntity )
		return;

	auto objItr = m_mapTagToEntity.find( nameChange.sOldName );
	if ( objItr == m_mapTagToEntity.end() )
		return;

	// If the map already contains that name, don't change the name
	if ( m_mapTagToEntity.contains( nameChange.sNewName ) )
	{
		nameChange.pEntity->ChangeName( nameChange.sOldName );
		SCION_ERROR( "Failed to change entity name. [{}] already exists.", nameChange.sNewName );
		return;
	}

	if ( nameChange.pEntity->GetHandle() != objItr->second )
		return;

	if ( !Scion::Utilities::KeyChange( m_mapTagToEntity, nameChange.sOldName, nameChange.sNewName ) )
	{
		SCION_ERROR( "Failed to change entity name." );
		return;
	}
}

} // namespace Scion::Editor
