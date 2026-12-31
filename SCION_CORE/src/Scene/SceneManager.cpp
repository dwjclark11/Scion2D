#include "Core/Scene/SceneManager.h"
#include "Core/Scene/Scene.h"
#include "Core/Scene/SceneAmbient.h"

#include "ScionUtilities/ScionUtilities.h"
#include "Core/ECS/Components/AllComponents.h"
#include "Core/ECS/Entity.h"
#include "Core/ECS/Registry.h"
#include "Core/Loaders/TilemapLoader.h"
#include "Physics/Box2DWrappers.h"
#include "Rendering/Core/Camera2D.h"

#include <filesystem>
#include <tuple>

using namespace Scion::Core::ECS;

namespace Scion::Core
{

namespace
{
// Same body setup as RuntimeApp::LoadPhysics, for a scene loaded at runtime
void InitScenePhysics( Registry& registry )
{
	auto* pPhysicsWorld = registry.TryGetContext<Scion::Physics::PhysicsWorld>();
	auto* pCamera = registry.TryGetContext<std::unique_ptr<Scion::Rendering::Camera2D>>();
	if ( !pPhysicsWorld || !pCamera )
	{
		return;
	}

	for ( auto entity : registry.GetRegistry().view<PhysicsComponent>() )
	{
		Entity ent{ &registry, entity };

		const bool bBoxCollider{ ent.HasComponent<BoxColliderComponent>() };
		if ( !bBoxCollider && !ent.HasComponent<CircleColliderComponent>() )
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

		physics.Init( *pPhysicsWorld, ( *pCamera )->GetWidth(), ( *pCamera )->GetHeight() );

		if ( physics.UseFilters() )
		{
			physics.SetFilterCategory();
			physics.SetFilterMask();
			physics.SetGroupIndex();
		}
	}
}
} // namespace

SceneManager::SceneManager()
	: m_mapScenes{}
	, m_sCurrentScene{}
	, m_sCurrentTileset{}
{
}

bool SceneManager::AddScene( const std::string& sSceneName, Scion::Core::EMapType eType )
{
	if ( m_mapScenes.contains( sSceneName ) )
	{
		SCION_ERROR( "Failed to add new scene object - [{}] already exists.", sSceneName );
		return false;
	}

	auto [ itr, bSuccess ] =
		m_mapScenes.emplace( sSceneName, std::move( std::make_shared<Scene>( sSceneName, eType ) ) );
	return bSuccess;
}

bool SceneManager::HasScene( const std::string& sSceneName )
{
	return m_mapScenes.contains( sSceneName );
}

Scene* SceneManager::GetScene( const std::string& sSceneName )
{
	auto sceneItr = m_mapScenes.find( sSceneName );
	if ( sceneItr == m_mapScenes.end() )
	{
		SCION_ERROR( "Failed to get scene object - [{}] does not exist.", sSceneName );
		return nullptr;
	}

	return sceneItr->second.get();
}

Scene* SceneManager::GetCurrentScene()
{
	if ( m_sCurrentScene.empty() )
		return nullptr;

	auto sceneItr = m_mapScenes.find( m_sCurrentScene );
	if ( sceneItr == m_mapScenes.end() )
	{
		SCION_ERROR( "Failed to get scene object - [{}] does not exist.", m_sCurrentScene );
		return nullptr;
	}

	return sceneItr->second.get();
}

std::vector<std::string> SceneManager::GetSceneNames() const
{
	return Scion::Utilities::GetKeys( m_mapScenes );
}

bool SceneManager::LoadCurrentScene()
{
	if ( auto pCurrentScene = GetCurrentScene() )
	{
		return pCurrentScene->LoadScene();
	}

	return false;
}

bool SceneManager::UnloadCurrentScene()
{
	if ( auto pCurrentScene = GetCurrentScene() )
	{
		return pCurrentScene->UnloadScene();
	}

	return false;
}

bool SceneManager::CheckHasScene( const std::string& sSceneName )
{
	return m_mapScenes.contains( sSceneName );
}

bool SceneManager::ChangeSceneName( const std::string& sOldName, const std::string& sNewName )
{
	return Scion::Utilities::KeyChange( m_mapScenes, sOldName, sNewName );
}

glm::vec3 ReadSceneAmbient( sol::state& lua, const std::string& sSceneName )
{
	sol::optional<sol::table> optSceneData = lua[ sSceneName + "_data" ];
	if ( !optSceneData )
		return SceneAmbient::Default();

	sol::optional<sol::table> optAmbient = ( *optSceneData )[ "ambient" ];
	if ( !optAmbient )
		return SceneAmbient::Default();

	return SceneAmbient::Clamp( glm::vec3{ ( *optAmbient )[ "r" ].get_or( 1.f ),
										   ( *optAmbient )[ "g" ].get_or( 1.f ),
										   ( *optAmbient )[ "b" ].get_or( 1.f ) } );
}

void SceneManager::CreateLuaBind( sol::state& lua, ECS::Registry& registry )
{
	lua.new_usertype<SceneManager>(
		"SceneManager",
		sol::no_constructor,
		"setCurrentScene",
		[ &registry, &lua ]( const std::string& sSceneName ) {
			auto* pSceneManagerData = registry.TryGetContext<std::unique_ptr<SceneManagerData>>();
			if ( !pSceneManagerData )
			{
				SCION_ERROR( "Scene manager data was not set correctly." );
				return;
			}

			( *pSceneManagerData )->sSceneName = sSceneName;
			( *pSceneManagerData )->ambient = ReadSceneAmbient( lua, sSceneName );
		},
		"changeScene",
		[ & ]( const std::string& sSceneName ) {
			auto* pSceneManagerData = registry.TryGetContext<std::unique_ptr<SceneManagerData>>();
			if ( !pSceneManagerData )
			{
				SCION_ERROR( "Scene manager data was not set correctly." );
				return false;
			}

			Scion::Core::Loaders::TilemapLoader tl{};

			const auto sTilemapPath = Scion::Core::Loaders::TilemapLoader::GetPackagedTilemapPath( sSceneName );
			std::error_code ec;
			if ( !std::filesystem::exists( sTilemapPath, ec ) )
			{
				SCION_ERROR(
					"Failed to change to scene [{}] - Tilemap file [{}] does not exist.", sSceneName, sTilemapPath );
				return false;
			}

			const auto sObjectPath = Scion::Core::Loaders::TilemapLoader::GetPackagedObjectPath( sSceneName );
			if ( !std::filesystem::exists( sObjectPath, ec ) )
			{
				SCION_ERROR(
					"Failed to change to scene [{}] - Game object file [{}] does not exist.", sSceneName, sObjectPath );
				return false;
			}

			( *pSceneManagerData )->sSceneName = sSceneName;
			( *pSceneManagerData )->ambient = ReadSceneAmbient( lua, sSceneName );

			sol::optional<sol::table> optSceneData = lua[ sSceneName + "_data" ];
			if ( optSceneData )
			{
				( *pSceneManagerData )->sDefaultMusic = ( *optSceneData )[ "default_music" ].get_or( std::string{} );
			}

			registry.DestroyEntities();

			tl.LoadTilemapStm( registry, sTilemapPath );
			tl.LoadGameObjectsSgo( registry, sObjectPath );
			InitScenePhysics( registry );

			return true;
		},
		"getCanvas", // Returns the canvas of the current scene or an empty canvas object.
		[ & ] {
			auto* pSceneManagerData = registry.TryGetContext<std::unique_ptr<SceneManagerData>>();
			if ( !pSceneManagerData )
			{
				SCION_ERROR( "Scene manager data was not set correctly." );
				return Scion::Core::Canvas{};
			}

			sol::optional<sol::table> optSceneData = lua[ ( *pSceneManagerData )->sSceneName + "_data" ];
			if ( optSceneData )
			{
				if ( sol::optional<sol::table> optCanvas = ( *optSceneData )[ "canvas" ] )
				{
					return Scion::Core::Canvas{ .width = ( *optCanvas )[ "width" ].get_or( 640 ),
												.height = ( *optCanvas )[ "height" ].get_or( 480 ),
												.tileWidth = ( *optCanvas )[ "tileWidth" ].get_or( 16 ),
												.tileHeight = ( *optCanvas )[ "tileHeight" ].get_or( 16 ) };
				}
			}

			return Scion::Core::Canvas{};
		},
		"getDefaultMusic",
		[ & ] {
			auto* pSceneManagerData = registry.TryGetContext<std::unique_ptr<SceneManagerData>>();
			if ( !pSceneManagerData )
			{
				SCION_ERROR( "Scene manager data was not set correctly." );
				return std::string{};
			}

			if ( ( *pSceneManagerData )->sDefaultMusic.empty() )
			{
				sol::optional<sol::table> optSceneData = lua[ ( *pSceneManagerData )->sSceneName + "_data" ];
				if ( optSceneData )
				{
					for ( const auto& [ key, value ] : *optSceneData )
					{
						std::string sKey = key.as<std::string>();
					}
					( *pSceneManagerData )->sDefaultMusic =
						( *optSceneData )[ "default_music" ].get_or( std::string{} );
				}
			}

			return ( *pSceneManagerData )->sDefaultMusic;
		},
		"getCurrentSceneName",
		[ & ] {
			auto* pSceneManagerData = registry.TryGetContext<std::unique_ptr<SceneManagerData>>();
			if ( !pSceneManagerData )
			{
				SCION_ERROR( "Scene manager data was not set correctly." );
				return std::string{};
			}

			return ( *pSceneManagerData )->sSceneName;
		},
		"getAmbient", // Returns r, g, b of the current scene ambient light.
		[ & ] {
			auto* pSceneManagerData = registry.TryGetContext<std::unique_ptr<SceneManagerData>>();
			if ( !pSceneManagerData )
			{
				SCION_ERROR( "Scene manager data was not set correctly." );
				return std::make_tuple( 1.f, 1.f, 1.f );
			}

			const glm::vec3& ambient = ( *pSceneManagerData )->ambient;
			return std::make_tuple( ambient.r, ambient.g, ambient.b );
		},
		"setAmbient", // Channels are clamped to 0 to 16.
		[ & ]( float r, float g, float b ) {
			auto* pSceneManagerData = registry.TryGetContext<std::unique_ptr<SceneManagerData>>();
			if ( !pSceneManagerData )
			{
				SCION_ERROR( "Scene manager data was not set correctly." );
				return;
			}

			( *pSceneManagerData )->ambient = SceneAmbient::Clamp( glm::vec3{ r, g, b } );
		} );
}

} // namespace Scion::Core
